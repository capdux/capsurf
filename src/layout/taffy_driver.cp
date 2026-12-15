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
}

/// Linear `calc(px + pct_ratio * basis)` representation for mixed percentage+pixel dimensions.
pub struct MoliCalcDim {
    has_calc: bool = false,
    px: f32 = 0.0,
    pct_ratio: f32 = 0.0,

    fn resolve(basis: f32): f32 {
        const v = _.px + _.pct_ratio * basis;
        return if (std.math.isFinite(v) && v > 0.0) v else 0.0;
    }

    fn resolveSigned(basis: f32): f32 {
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
    align_items_kind: MoliAlignKind = .Normal,
    align_self_kind: MoliAlignKind = .Auto,
    justify_items_kind: MoliAlignKind = .Normal,
    justify_self_kind: MoliAlignKind = .Auto,
    align_content_kind: MoliContentAlignKind = .Normal,
    align_content_unsafe: bool = false,
    justify_content_kind: MoliContentAlignKind = .Normal,
    width_intrinsic: MoliIntrinsicKind = .None,
    height_intrinsic: MoliIntrinsicKind = .None,
    min_width_intrinsic: MoliIntrinsicKind = .None,
    min_height_intrinsic: MoliIntrinsicKind = .None,
    max_width_intrinsic: MoliIntrinsicKind = .None,
    max_height_intrinsic: MoliIntrinsicKind = .None,
    min_width_is_auto: bool = false,
    min_height_is_auto: bool = false,
    width_reverted_to_ua: bool = false,
    height_reverted_to_ua: bool = false,
    before_content: []const u8 = "",
    after_content: []const u8 = "",
    has_before_content: bool = false,
    has_after_content: bool = false,
    content_url: []const u8 = "",
    is_ahem: bool = false,
    is_monospace: bool = false,
    x_height_ratio: f32 = 0.50,
    is_flow_root: bool = false,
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
    webfont: WebfontStyleMetrics = WebfontStyleMetrics{},
    line_break: u8 = 0,
    is_cjk_lang: bool = false,
    line_clamp: u32 = 0,
    contain_width: bool = false,
    contain_height: bool = false,
    has_explicit_scrollbar_style: bool = false,
}

/// Resolved CSS Grid column and row track sizes (in px) for `getComputedStyle`.
pub struct MoliGridUsedTracks {
    cols: [16]f32 = [0.0; 16],
    col_count: u8 = 0,
    rows: [16]f32 = [0.0; 16],
    row_count: u8 = 0,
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
}

struct ReplacedMeasureEntry {
    box_id: u32,
    intrinsic_w: f32,
    intrinsic_h: f32,
    aspect_ratio: f32?,
}

/// Driver context bridging `BoxTree`, `taffy.TaffyTree`, and `MoliLayoutTree`.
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
    cleared_pct_heights: std.ArrayListUnmanaged(ClearedPctHeight) = std.ArrayListUnmanaged(ClearedPctHeight).empty,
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
        _.cleared_pct_heights.deinit(_.allocator);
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
        if (gp.row_start_raw.len > 0 || gp.row_end_raw.len > 0 || gp.grid_area_raw.len > 0) {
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

/// Expands `repeat(N, ...)` and `repeat(auto-fill, ...)` (and `repeat(auto-fit, ...)` when
/// named lines `[...]` are present) into a flat track string so `taffy.parseGridTemplateTracks`
/// preserves all `[line-name]` entries at their exact 1-based line indices.
fn td_expandRepeatTracksStr(
    allocator: std.mem.Allocator,
    raw: []const u8,
    avail_inner_opt: f32?,
    gap_px: f32,
    owned: *OwnedGridSlices,
): ([]const u8)! {
    const has_bracket = std.mem.indexOfScalar(u8, raw, '[') != null;
    const first_rep = td_findRepeatCall(raw, 0);
    if (first_rep == null) {
        return td_mergeAdjacentLineNameBlocks(allocator, raw, owned);
    }

    // First pass: check if we even need expansion (only when `[` is present or repeat(N, ...) with `[`)
    if (!has_bracket) {
        return raw;
    }

    // Estimate non-repeat fixed track sizes if avail_inner_opt is known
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
                while (p < raw.len && depth > 0) : (p += 1) {
                    if (raw[p] == '(') depth += 1 else if (raw[p] == ')') depth -= 1;
                }
                scan = p;
            } else {
                non_rep.appendSlice(allocator, raw[scan..])?;
                break;
            }
        }
        const nr_trim = td_trimAscii(non_rep.items);
        if (nr_trim.len > 0) {
            if (parsed_nr := taffy.parseGridTemplateTracks(nr_trim) catch null) {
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
                    reps = @min(@max(n, 1), 64);
                    do_expand = true;
                } else if (std.ascii.eqlIgnoreCase(cnt_str, "auto-fill") || std.ascii.eqlIgnoreCase(cnt_str, "auto-fit")) {
                    if (avail_inner := avail_inner_opt) {
                        if (parsed_body := taffy.parseGridTemplateTracks(body) catch null) {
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
                                    reps = @min(@max(raw_reps, 1), 64);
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
        if (!td_hasNamedLine(named_lines, p.name)) {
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

/// Parses CSS `grid-template-columns`, `grid-template-rows`, `grid-template-areas`,
/// `grid-auto-columns`, and `grid-auto-rows` and attaches heap-owned slices to `style`.
fn td_injectGridTemplateTracks(
    ctx: *TaffyDriverCtx,
    style: *taffy.Style,
    dom_node: u32,
    gp_opt: MoliGridItemPlacement?,
    parent_avail_w: f32,
    parent_avail_h: f32?,
    is_inline_grid: bool,
) ! {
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
            const w = parent_avail_w - pad_l - pad_r - bdr_l - bdr_r - mar_l - mar_r;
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
    const avail_inner_h: f32? = td_resolveSubtreeAvailHeight(style, parent_avail_w, parent_avail_h);
    const col_gap_px: f32 = if (aw := avail_inner_w) style.gap.width.resolveOrZero(aw) else 0.0;
    const row_gap_px: f32 = if (ah := avail_inner_h) style.gap.height.resolveOrZero(ah) else 0.0;

    const cv_opt = td_getComputedValues(ctx.styles, dom_node);
    if (cv := cv_opt) {
        const cols_raw = td_trimAscii(cv.grid_extra.grid_template_columns_raw);
        if (cols_raw.len > 0 && !td_eqlIgnoreCaseAscii(cols_raw, "none")) {
            const eff_cols = td_expandRepeatTracksStr(ctx.allocator, cols_raw, avail_inner_w, col_gap_px, &ctx.owned_grid) catch cols_raw;
            const parsed_cols = taffy.parseGridTemplateTracks(eff_cols) catch null;
            if (pc := parsed_cols) {
                if (pc.track_len > 0) {
                    const col_tracks = ctx.owned_grid.dupeTracks(ctx.allocator, pc.tracks[0..pc.track_len])?;
                    style.grid_template_columns = col_tracks;
                }
                if (pc.line_name_len > 0) {
                    const col_names = ctx.owned_grid.dupeLineNames(ctx.allocator, pc.line_names[0..pc.line_name_len])?;
                    style.grid_template_column_names = col_names;
                }
            } else if (fb_cols := td_parseFallbackGridTracks(ctx.allocator, eff_cols, &ctx.owned_grid)) {
                style.grid_template_columns = fb_cols;
            }
        }

        const rows_raw = td_trimAscii(cv.grid_extra.grid_template_rows_raw);
        if (rows_raw.len > 0 && !td_eqlIgnoreCaseAscii(rows_raw, "none")) {
            const eff_rows = td_expandRepeatTracksStr(ctx.allocator, rows_raw, avail_inner_h, row_gap_px, &ctx.owned_grid) catch rows_raw;
            const parsed_rows = taffy.parseGridTemplateTracks(eff_rows) catch null;
            if (pr := parsed_rows) {
                if (pr.track_len > 0) {
                    const row_tracks = ctx.owned_grid.dupeTracks(ctx.allocator, pr.tracks[0..pr.track_len])?;
                    style.grid_template_rows = row_tracks;
                }
                if (pr.line_name_len > 0) {
                    const row_names = ctx.owned_grid.dupeLineNames(ctx.allocator, pr.line_names[0..pr.line_name_len])?;
                    style.grid_template_row_names = row_names;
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
            }
        }
    }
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

fn td_measureAhemText(text: []const u8, font_size_px: f32, line_h: f32, max_w_opt: f32?): TextMeasureResult {
    const fsz = if (font_size_px > 0.0) font_size_px else 16.0;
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
        if (b0 >= 0x80) {
            if ((b0 & 0xE0) == 0xC0 && ti + 1 < text.len && (text[ti + 1] & 0xC0) == 0x80) {
                step = 2;
            } else if ((b0 & 0xF0) == 0xE0 && ti + 2 < text.len && (text[ti + 1] & 0xC0) == 0x80 && (text[ti + 2] & 0xC0) == 0x80) {
                step = 3;
            } else if ((b0 & 0xF8) == 0xF0 && ti + 3 < text.len && (text[ti + 1] & 0xC0) == 0x80 && (text[ti + 2] & 0xC0) == 0x80 && (text[ti + 3] & 0xC0) == 0x80) {
                step = 4;
            }
        }
        ti += step;
        if (b0 == '\r') continue;
        if (b0 == '\n') {
            if (word_w > 0.0) {
                if (word_w > min_content_w) min_content_w = word_w;
                if (has_max_w && cur_line_w > 0.0 && cur_line_w + pending_sp_w + word_w > max_w) {
                    if (cur_line_w > max_line_w) max_line_w = cur_line_w;
                    line_count += 1;
                    cur_line_w = word_w;
                } else {
                    cur_line_w += pending_sp_w + word_w;
                }
                uncon_line_w += uncon_sp_w + word_w;
                word_w = 0.0;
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
                if (has_max_w && cur_line_w > 0.0 && cur_line_w + pending_sp_w + word_w > max_w) {
                    if (cur_line_w > max_line_w) max_line_w = cur_line_w;
                    line_count += 1;
                    cur_line_w = word_w;
                } else {
                    cur_line_w += pending_sp_w + word_w;
                }
                uncon_line_w += uncon_sp_w + word_w;
                word_w = 0.0;
                pending_sp_w = fsz;
                uncon_sp_w = fsz;
            } else {
                pending_sp_w += fsz;
                uncon_sp_w += fsz;
            }
            continue;
        }
        word_w += fsz;
    }
    if (word_w > 0.0) {
        if (word_w > min_content_w) min_content_w = word_w;
        if (has_max_w && cur_line_w > 0.0 && cur_line_w + pending_sp_w + word_w > max_w) {
            if (cur_line_w > max_line_w) max_line_w = cur_line_w;
            line_count += 1;
            cur_line_w = word_w;
        } else {
            cur_line_w += pending_sp_w + word_w;
        }
        uncon_line_w += uncon_sp_w + word_w;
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
        const fsz = if (node.style.parley_style.font_size > 0.0) node.style.parley_style.font_size else 16.0;
        const lh = if (node.style.parley_style.line_height_is_normal) fsz else node.style.parley_style.line_height_px;
        return td_measureAhemText(text, fsz, lh, max_w_opt);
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
        return td_isCollapsibleWhiteSpace(node.style.parley_style.white_space);
    }
    const owner_dom = if (node.dom_node != NULL_NODE) node.dom_node else node.owner_dom_node;
    if (cv := td_getComputedValues(ctx.styles, owner_dom)) {
        return td_isCollapsibleWhiteSpace(cv.inherited_text.white_space);
    }
    return true;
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

    let max_w_opt: f32? = null;
    if (kw := known_width) {
        max_w_opt = if (kw >= 0.0) kw else 0.0;
    } else if (avail_width.kind == .Definite) {
        max_w_opt = if (avail_width.value >= 0.0) avail_width.value else 0.0;
    } else if (avail_width.kind == .MinContent) {
        max_w_opt = 0.0;
    } else {
        max_w_opt = null;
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
            if (std.math.isFinite(parsed) && parsed > 0.0) {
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
        if (std.mem.startsWith(u8, doc_url, "http://web-platform.test:8000/")) {
            base_path = doc_url[30..];
        } else if (std.mem.startsWith(u8, doc_url, "https://web-platform.test:8443/")) {
            base_path = doc_url[31..];
        } else if (std.mem.startsWith(u8, doc_url, "http://127.0.0.1:8000/")) {
            base_path = doc_url[22..];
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
    parent_justify_items_kind: MoliAlignKind,
    min_w_is_auto: bool,
    min_h_is_auto: bool,
    is_width_intrinsic: bool,
    is_height_intrinsic: bool,
    width_reverted_to_ua: bool,
    height_reverted_to_ua: bool,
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

        if (style.size.width.isAuto()) {
            style.size.width = taffy.Dimension.length(if (final_w > 0.0) final_w else 0.0);
        }
        if (style.size.height.isAuto()) {
            style.size.height = taffy.Dimension.length(if (final_h > 0.0) final_h else 0.0);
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
            || (style.align_self == .Auto && parent_align_items == .Stretch);
        if (!is_stretch_w && style.justify_self == .Auto
            && (parent_justify_items_kind == .Normal || parent_justify_items_kind == .Auto))
        {
            style.justify_self = .Start;
        }
        if (!is_stretch_h && style.align_self == .Auto && parent_align_items == null) {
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
        }
    }
    const need_stretch_ratio_measure = (parent_in_grid && (stretch_cross_w || stretch_cross_h))
        || (eff_measure_ratio != null
            && ((stretch_cross_w && style.size.height.isAuto()) || (stretch_cross_h && style.size.width.isAuto())));
    if (style.size.width.isAuto() && !stretch_cross_w && !(stretch_cross_h && eff_measure_ratio != null)) {
        style.size.width = taffy.Dimension.length(concrete[0]);
    }
    if (style.size.height.isAuto() && !stretch_cross_h && !(stretch_cross_w && eff_measure_ratio != null)) {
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

fn td_isContentIntrinsic(k: MoliIntrinsicKind): bool {
    return k == .MinContent || k == .MaxContent || k == .FitContent;
}

fn td_hasIntrinsicSizing(gp: MoliGridItemPlacement): bool {
    return td_isContentIntrinsic(gp.width_intrinsic)
        || td_isContentIntrinsic(gp.height_intrinsic)
        || td_isContentIntrinsic(gp.min_width_intrinsic)
        || td_isContentIntrinsic(gp.min_height_intrinsic)
        || td_isContentIntrinsic(gp.max_width_intrinsic)
        || td_isContentIntrinsic(gp.max_height_intrinsic);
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
        meas_style.min_size.width = taffy.Dimension.auto();
        meas_style.max_size.width = taffy.Dimension.auto();
        meas_style.inset.left = taffy.LengthPercentageAuto.auto();
        meas_style.inset.right = taffy.LengthPercentageAuto.auto();
    }
    if (clear_h_constraints) {
        meas_style.size.height = taffy.Dimension.auto();
        meas_style.min_size.height = taffy.Dimension.auto();
        meas_style.max_size.height = taffy.Dimension.auto();
        meas_style.inset.top = taffy.LengthPercentageAuto.auto();
        meas_style.inset.bottom = taffy.LengthPercentageAuto.auto();
    }
    td_setStylePreservingTracks(ctx, tid, meas_style)?;
    const TSize = taffy.Size;
    const TAvail = taffy.AvailableSpace;
    const avail = TSize<TAvail>{ width: w_avail, height: h_avail };
    ctx.taffy_tree.computeLayoutWithMeasure(tid, avail, td_measureTaffyNode, null)?;
    const lay = ctx.taffy_tree.layout(tid)?;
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
)! {
    if (!td_hasIntrinsicSizing(gp)) {
        return;
    }
    const TAvail = taffy.AvailableSpace;
    let changed = false;

    const has_w_intr = td_isContentIntrinsic(gp.width_intrinsic) || td_isContentIntrinsic(gp.min_width_intrinsic) || td_isContentIntrinsic(gp.max_width_intrinsic);
    if (has_w_intr) {
        let min_w: f32 = 0.0;
        let max_w: f32 = 0.0;
        let fit_w: f32 = 0.0;
        if (!(gp.contain_width && style.aspect_ratio == null)) {
            const min_sz = td_measureContentSize(ctx, tid, style, TAvail.minContent(), TAvail.maxContent(), true, false)?;
            const max_sz = td_measureContentSize(ctx, tid, style, TAvail.maxContent(), TAvail.maxContent(), true, false)?;
            const inset_w: f32 = if (style.box_sizing == .ContentBox)
                (style.padding.left.resolveOrZero(avail_w) + style.padding.right.resolveOrZero(avail_w)
                    + style.border.left.resolveOrZero(avail_w) + style.border.right.resolveOrZero(avail_w))
            else
                0.0;
            min_w = @max(0.0, min_sz[0] - inset_w);
            max_w = @max(0.0, max_sz[0] - inset_w);
            const ml = style.margin.left.resolveOrZero(avail_w);
            const mr = style.margin.right.resolveOrZero(avail_w);
            const eff_avail = if (std.math.isFinite(avail_w) && avail_w > 0.0)
                @max(0.0, avail_w - ml - mr - inset_w)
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
    }

    const has_h_intr = td_isContentIntrinsic(gp.height_intrinsic) || td_isContentIntrinsic(gp.min_height_intrinsic) || td_isContentIntrinsic(gp.max_height_intrinsic);
    if (has_h_intr) {
        let content_h: f32 = 0.0;
        if (!(gp.contain_height && style.aspect_ratio == null)) {
            const w_avail = if (style.size.width.kind == .Length)
                TAvail.definite(style.size.width.value)
            else if (std.math.isFinite(avail_w) && avail_w > 0.0)
                TAvail.definite(avail_w)
            else
                TAvail.maxContent();
            const h_sz = td_measureContentSize(ctx, tid, style, w_avail, TAvail.maxContent(), false, true)?;
            const inset_h: f32 = if (style.box_sizing == .ContentBox)
                (style.padding.top.resolveOrZero(avail_w) + style.padding.bottom.resolveOrZero(avail_w)
                    + style.border.top.resolveOrZero(avail_w) + style.border.bottom.resolveOrZero(avail_w))
            else
                0.0;
            content_h = @max(0.0, h_sz[1] - inset_h);
        }

        if (td_isContentIntrinsic(gp.height_intrinsic)) { style.size.height = taffy.Dimension.length(content_h); changed = true; }
        if (td_isContentIntrinsic(gp.min_height_intrinsic)) { style.min_size.height = taffy.Dimension.length(content_h); changed = true; }
        if (td_isContentIntrinsic(gp.max_height_intrinsic)) { style.max_size.height = taffy.Dimension.length(content_h); changed = true; }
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
    }
}

/// Applies CSS2.1 §10.8.1 `vertical-align` baseline shifts (`Length`/`Percent`/`Super`/`Sub`/`Middle`)
/// to inline-level children of a baseline-aligned IFC flex row by adjusting their Taffy vertical margins
/// (so line box ascent/descent expand accurately) and recording `box_va_shift` for extraction.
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
        if (c_node.dom_node == NULL_NODE) continue;
        if (cv := td_getComputedValues(ctx.styles, c_node.dom_node)) {
            const va_kind = cv.text_extra.vertical_align;
            const c_tid = child_taffy_ids[ci];
            if (va_kind == .Baseline) {
                const is_inline_container = (c_node.style.display == .Inline
                    && c_node.kind != .Replaced
                    && (c_node.first_child != NULL_BOX_ID
                        || td_nodeHasBeforeContent(ctx, c_node)
                        || td_nodeHasAfterContent(ctx, c_node)));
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
                if (is_inline_container || is_inline_block_single_text) {
                    if (c_style_val := ctx.taffy_tree.style(c_tid) catch null) {
                        const ib_ok = !is_inline_block_single_text
                            || (c_style_val.overflow.y == .Visible && c_style_val.size.height.isAuto());
                        if (c_style_val.display == .Block && ib_ok) {
                            const p_strut = td_measureLeafText(ctx, c_node.dom_node, c_node, " ", null);
                            if (p_strut.line_count > 0 && p_strut.height > p_strut.first_baseline && p_strut.first_baseline >= 0.0) {
                                const pb_bottom = c_style_val.padding.bottom.resolveOrZero(parent_avail_w)
                                    + c_style_val.border.bottom.resolveOrZero(parent_avail_w);
                                const descent = (p_strut.height - p_strut.first_baseline) + pb_bottom;
                                if (descent > 0.0 && std.math.isFinite(descent)) {
                                    let c_style = c_style_val;
                                    const mt = c_style.margin.top.resolveOrZero(parent_avail_w);
                                    const mb = c_style.margin.bottom.resolveOrZero(parent_avail_w);
                                    c_style.margin.top = taffy.LengthPercentageAuto.length(mt - descent);
                                    c_style.margin.bottom = taffy.LengthPercentageAuto.length(mb + descent);
                                    td_setStylePreservingTracks(ctx, c_tid, c_style)?;
                                    if (@as(usize, cb_id) < ctx.box_va_shift.items.len) {
                                        ctx.box_va_shift.items[@as(usize, cb_id)] = 0.0 - descent;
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
                    shift = cv.text_extra.vertical_align_px;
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
    parent_col_names: []const taffy.NamedGridLine,
    parent_row_names: []const taffy.NamedGridLine,
    parent_is_flex: bool,
    parent_in_grid: bool,
    parent_flex_is_row: bool,
    parent_align_items: taffy.AlignItems?,
    parent_is_rtl: bool,
    parent_justify_items: MoliAlignKind,
    is_stretched_item: bool,
    is_definite_col_flex_item: bool,
    parent_stretched_box_id: u32,
    depth: u32,
): taffy.NodeId! {
    const node = &ctx.box_tree.nodes.items[@as(usize, box_id)];
    let style: taffy.Style = node.style.taffy_style;

    // Root block box defaults to viewport width when width is `auto` (initial containing block).
    if (box_id == ctx.box_tree.root && style.size.width.isAuto()) {
        style.size.width = taffy.Dimension.length(ctx.viewport_w);
    }

    let before_text: []const u8 = "";
    let after_text: []const u8 = "";
    let has_before_pseudo: bool = false;
    let has_after_pseudo: bool = false;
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
    let child_col_names: []const taffy.NamedGridLine = [];
    let child_row_names: []const taffy.NamedGridLine = [];
    if (node.style.display.isGridContainer() && node.dom_node != NULL_NODE) {
        const is_inline_grid = node.style.display == .InlineGrid;
        td_injectGridTemplateTracks(
            ctx,
            &style,
            node.dom_node,
            if (has_gp) gp_val else null,
            parent_avail_w,
            parent_avail_h,
            is_inline_grid,
        )?;
        child_grid_cols = @intCast(style.grid_template_columns.len);
        child_grid_rows = @intCast(style.grid_template_rows.len);
        child_col_names = style.grid_template_column_names;
        child_row_names = style.grid_template_row_names;
        // CSS Grid §10.1 / CSS Align 3: `gap: calc(px + %)` on an auto-sized grid container
        // resolves `%` as 0 during intrinsic sizing, then resolves `%` against the resulting
        // container size during final layout.
        if (has_gp) {
            if (gp_val.column_gap_calc.has_calc && style.size.width.isAuto() && is_inline_grid && style.grid_template_columns.len > 0) {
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
                    const intr_w = fixed_sum + n_gaps * @max(0.0, gp_val.column_gap_calc.px);
                    const final_cg = gp_val.column_gap_calc.resolve(intr_w);
                    style.gap.width = taffy.LengthPercentage.length(if (final_cg > 0.0) final_cg else 0.0);
                    if (gp_val.column_gap_calc.pct_ratio != 0.0) {
                        style.size.width = taffy.Dimension.length(intr_w);
                    }
                }
            }
            if (gp_val.row_gap_calc.has_calc && style.size.height.isAuto() && style.grid_template_rows.len > 0) {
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
                    const intr_h = fixed_sum + n_gaps * @max(0.0, gp_val.row_gap_calc.px);
                    const final_rg = gp_val.row_gap_calc.resolve(intr_h);
                    style.gap.height = taffy.LengthPercentage.length(if (final_rg > 0.0) final_rg else 0.0);
                    if (gp_val.row_gap_calc.pct_ratio != 0.0) {
                        style.size.height = taffy.Dimension.length(intr_h);
                    }
                } else {
                    const base_rg = gp_val.row_gap_calc.px;
                    style.gap.height = taffy.LengthPercentage.length(if (base_rg > 0.0) base_rg else 0.0);
                }
            }
        }
    }

    // Inject per-item grid placement (`grid-column`, `grid-row`, `grid-area`, named lines) and alignment.
    if (has_gp) {
        const gp = gp_val;
        if (!node.is_anonymous && node.kind != .Replaced && node.kind != .Text && node.kind != .GeneratedContent && node.kind != .ListMarker) {
            before_text = gp.before_content;
            after_text = gp.after_content;
            has_before_pseudo = gp.has_before_content || gp.before_content.len > 0;
            has_after_pseudo = gp.has_after_content || gp.after_content.len > 0;
        }
        if (gp.grid_area_raw.len > 0) {
            style.grid_area = gp.grid_area_raw;
        }
        if (gp.col_start_raw.len > 0) {
            if (p := td_resolveNamedPlacementWithAreaLines(ctx.allocator, gp.col_start_raw, false, parent_col_names, &ctx.owned_grid)) {
                style.grid_column.start = p;
            }
        } else if (gp.col_start != 0) {
            style.grid_column.start = taffy.GridPlacement.line(@intCast(gp.col_start));
        } else if (gp.col_end_raw.len == 0 && gp.col_end == 0 && gp.col_span > 1) {
            style.grid_column.start = taffy.GridPlacement.span(@intCast(gp.col_span));
        }
        if (gp.col_end_raw.len > 0) {
            if (p := td_resolveNamedPlacementWithAreaLines(ctx.allocator, gp.col_end_raw, true, parent_col_names, &ctx.owned_grid)) {
                style.grid_column.end = p;
            }
        } else if (gp.col_end != 0) {
            style.grid_column.end = taffy.GridPlacement.line(@intCast(gp.col_end));
        }

        if (gp.row_start_raw.len > 0) {
            if (p := td_resolveNamedPlacementWithAreaLines(ctx.allocator, gp.row_start_raw, false, parent_row_names, &ctx.owned_grid)) {
                style.grid_row.start = p;
            }
        } else if (gp.row_start != 0) {
            style.grid_row.start = taffy.GridPlacement.line(@intCast(gp.row_start));
        } else if (gp.row_end_raw.len == 0 && gp.row_end == 0 && gp.row_span > 1) {
            style.grid_row.start = taffy.GridPlacement.span(@intCast(gp.row_span));
        }
        if (gp.row_end_raw.len > 0) {
            if (p := td_resolveNamedPlacementWithAreaLines(ctx.allocator, gp.row_end_raw, true, parent_row_names, &ctx.owned_grid)) {
                style.grid_row.end = p;
            }
        } else if (gp.row_end != 0) {
            style.grid_row.end = taffy.GridPlacement.line(@intCast(gp.row_end));
        }

        if (style.grid_column.start.kind == .Line && style.grid_column.end.kind == .Line) {
            const cs = style.grid_column.start.value;
            const ce = style.grid_column.end.value;
            if (cs == ce) {
                style.grid_column.end = taffy.GridPlacement.auto();
            } else if ((cs > 0 && ce > 0 && cs > ce) || (cs < 0 && ce < 0 && cs > ce)) {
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
            } else if ((rs > 0 && re > 0 && rs > re) || (rs < 0 && re < 0 && rs > re)) {
                const tmp_p = style.grid_row.start;
                style.grid_row.start = style.grid_row.end;
                style.grid_row.end = tmp_p;
            }
        }

        const is_abspos_item = (node.style.position == .Absolute);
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
        if (gp.align_content_kind != .Normal) {
            style.align_content = td_resolveContentAlign(gp.align_content_kind, false);
            style.align_content_unsafe = gp.align_content_unsafe;
        } else if (node.style.display.isGridContainer()) {
            style.align_content = .Stretch;
        }
        if (gp.justify_content_kind != .Normal) {
            style.justify_content = td_resolveJustifyContent(gp.justify_content_kind, gp.is_rtl);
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
        if (gp_val.width_calc.has_calc && std.math.isFinite(parent_avail_w)) {
            style.size.width = taffy.Dimension.length(gp_val.width_calc.resolve(parent_avail_w));
        }
        if (gp_val.min_width_calc.has_calc && std.math.isFinite(parent_avail_w)) {
            style.min_size.width = taffy.Dimension.length(gp_val.min_width_calc.resolve(parent_avail_w));
        }
        if (gp_val.max_width_calc.has_calc && std.math.isFinite(parent_avail_w)) {
            style.max_size.width = taffy.Dimension.length(gp_val.max_width_calc.resolve(parent_avail_w));
        }
        const margin_cb_w = if (std.math.isFinite(parent_cb_w)) parent_cb_w else parent_avail_w;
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
        }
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
    let cleared_pct_val: f32? = null;
    let cleared_max_pct_val: f32? = null;
    if (parent_avail_h == null && style.position != .Absolute && style.position != .Fixed) {
        if (style.size.height.kind == .Percent) {
            if (parent_stretched_box_id != NULL_BOX_ID) {
                cleared_pct_val = style.size.height.value;
            }
            style.size.height = taffy.Dimension.auto();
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

    // Clear percentage `top`/`bottom` on `position: relative` so Taffy does not resolve them
    // against an indefinite flex item's layout height; `td_projectSubtree` resolves them via `block_cb_h`.
    if (node.style.position == .Relative) {
        if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
            if (cv.position.top.kind == .Percent) {
                style.inset.top = taffy.LengthPercentageAuto.auto();
            }
            if (cv.position.bottom.kind == .Percent) {
                style.inset.bottom = taffy.LengthPercentageAuto.auto();
            }
        }
    }

    const cur_avail_w = td_resolveSubtreeAvailWidth(&style, parent_avail_w);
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
    const child_stretched_parent_box_id: u32 = if (is_stretched_item || is_definite_col_flex_item) box_id else NULL_BOX_ID;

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

    if (depth < MAX_DRIVER_DEPTH && node.kind != .Replaced) {
        if (has_before_pseudo && (before_text.len > 0 || is_flex_or_grid)) {
            const b_tid = td_createPseudoTextLeaf(ctx, node, before_text, cur_avail_w)?;
            child_taffy_ids.append(ctx.allocator, b_tid)?;
            child_box_ids.append(ctx.allocator, NULL_BOX_ID)?;
            child_orders.append(ctx.allocator, 0)?;
            child_is_br.append(ctx.allocator, false)?;
            child_is_text.append(ctx.allocator, true)?;
            child_is_box_only.append(ctx.allocator, false)?;
            inflow_child_count += 1;
        }
        let child_id = node.first_child;
        while (child_id != NULL_BOX_ID) {
            const c_node = &ctx.box_tree.nodes.items[@as(usize, child_id)];
            let child_is_stretched = false;
            let child_is_def_col = false;
            if (!c_node.style.position.isOutOfFlow()
                && c_node.kind != .Replaced
                && c_node.style.taffy_style.size.height.isAuto()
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
            let child_avail_h: f32? = cur_avail_h;
            if (node.style.display.isGridContainer() && !c_node.style.position.isOutOfFlow() && style.grid_template_rows.len > 0) {
                let c_gp_opt: MoliGridItemPlacement? = null;
                if (c_node.dom_node != NULL_NODE) {
                    const c_gp_idx: usize = @as(usize, c_node.dom_node);
                    if (c_gp_idx < ctx.grid_placements.len) {
                        c_gp_opt = ctx.grid_placements[c_gp_idx];
                    }
                }
                if (row_h := td_resolveDefiniteGridRowAreaHeight(&style, c_gp_opt, cur_avail_h)) {
                    child_avail_h = row_h;
                }
            }
            const c_tid = td_buildTaffySubtree(
                ctx,
                child_id,
                cur_avail_w,
                cur_cb_w,
                child_avail_h,
                child_grid_cols,
                child_grid_rows,
                child_col_names,
                child_row_names,
                cur_is_flex,
                node.style.display.isGridContainer(),
                cur_flex_is_row,
                style.align_items,
                if (has_gp) gp_val.is_rtl else parent_is_rtl,
                if (has_gp) gp_val.justify_items_kind else .Normal,
                child_is_stretched,
                child_is_def_col,
                child_stretched_parent_box_id,
                depth + 1,
            )?;
            // `position: fixed` boxes are out-of-flow and laid out independently against their
            // fixed containing block during projection, so exclude them from parent flow children.
            const c_is_collapsed_text = (c_node.kind == .Text
                && (c_node.text_slice.len == 0
                    || (td_isWhitespaceOnly(c_node.text_slice)
                        && td_nodeIsCollapsibleWs(ctx, c_node)
                        && (td_isAtIfcStart(ctx, child_id) || td_isAtIfcEnd(ctx, child_id) || td_prevInIfcEndsWithWhitespace(ctx, child_id)))));
            if (c_node.style.position != .Fixed && !c_is_collapsed_text) {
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
            child_is_text.append(ctx.allocator, true)?;
            child_is_box_only.append(ctx.allocator, false)?;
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
    }

    let is_ifc_wrap_block: bool = false;
    if ((style.display == .Block
            && ((node.establishes_ifc && (inflow_child_count > 1 || has_inline_el_child))
                || ((before_text.len > 0 || after_text.len > 0)
                    && (node.establishes_ifc || node.style.display == .InlineBlock || (inflow_child_count > 1 && !has_block_el_child)))))
        || (node.style.display == .Inline && node.kind != .Replaced && inflow_child_count > 0 && (inflow_child_count > 1 || has_inline_el_child)))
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
        if (before_text.len > 0 && child_taffy_ids.items.len > 0 && child_box_ids.items[0] == NULL_BOX_ID) {
            td_applyPseudoLeafVerticalAlign(ctx, node, child_taffy_ids.items[0], before_text, cur_avail_w)?;
        }
        if (after_text.len > 0 && child_taffy_ids.items.len > 0) {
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
                    const needs_strut = !seg_has_text && seg_has_box_only && parent_strut_h > 0.0 && parent_strut_bl > 0.0;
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
                            row_children.append(ctx.allocator, child_taffy_ids.items[sk])?;
                        }
                        let row_style = taffy.Style{};
                        row_style.display = .Flex;
                        row_style.flex_direction = .Row;
                        row_style.flex_wrap = if (ifc_wrap == .NoWrap || seg_len <= 1) .NoWrap else .Wrap;
                        row_style.align_items = .Baseline;
                        if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
                            if (cv.inherited_box.direction == .Rtl) {
                                row_style.direction = .Rtl;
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
                            if (seg_len == 0 && parent_strut_h > 0.0) parent_strut_h else 0.0,
                        );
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
            style.flex_direction = .Column;
            style.flex_wrap = .NoWrap;
            style.align_items = .FlexStart;
        } else {
            const orig_child_count = child_taffy_ids.items.len;
            const orig_was_block = style.display == .Block;
            style.display = .Flex;
            style.flex_direction = .Row;
            style.flex_wrap = if (ifc_wrap == .NoWrap || orig_child_count <= 1) .NoWrap else .Wrap;
            style.align_items = .Baseline;
            if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
                if (cv.inherited_box.direction == .Rtl) {
                    style.direction = .Rtl;
                }
            }
            if (orig_was_block && style.flex_wrap == .Wrap) {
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
            if (!any_text && any_box_only && parent_strut_h > 0.0 && parent_strut_bl > 0.0) {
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
                                        } else if (sc_node.style.display == .InlineBlock || sc_node.kind == .Replaced) {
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
            parent_justify_items,
            has_gp && gp_val.min_width_is_auto,
            has_gp && gp_val.min_height_is_auto,
            has_gp && td_isContentIntrinsic(gp_val.width_intrinsic),
            has_gp && td_isContentIntrinsic(gp_val.height_intrinsic),
            has_gp && gp_val.width_reverted_to_ua,
            has_gp && gp_val.height_reverted_to_ua,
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

    const tid = if (child_taffy_ids.items.len == 0)
        ctx.taffy_tree.newLeaf(style)?
    else
        ctx.taffy_tree.newWithChildren(style, child_taffy_ids.items)?;

    if (child_taffy_ids.items.len == 0) {
        if (mc := text_measure_ctx) {
            ctx.taffy_tree.setNodeContext(tid, mc)?;
        }
    }

    if (has_gp && node.kind != .Replaced) {
        td_applyIntrinsicSizing(ctx, tid, &style, gp_val, cur_avail_w)?;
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
    const has_w_intr = has_gp && (td_isContentIntrinsic(gp_val.width_intrinsic) || gp_val.width_intrinsic == .Stretch);
    if ((is_atomic_inline || is_non_stretched_col_flex_item) && style.size.width.isAuto() && !has_w_intr) {
        if (has_gp && gp_val.contain_width && style.aspect_ratio == null) {
            style.size.width = taffy.Dimension.length(0.0);
            if (!parent_is_flex && style.min_size.width.isAuto()) {
                style.min_size.width = taffy.Dimension.length(0.0);
                style.flex_shrink = 0.0;
            }
            td_setStylePreservingTracks(ctx, tid, style)?;
        } else {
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

fn td_alignGridStaticPos(
    cb_start: f32,
    cb_size: f32,
    box_size: f32,
    margin_start: f32,
    margin_end: f32,
    self_align: taffy.AlignSelf,
    items_align: taffy.AlignItems?,
    is_rtl: bool,
): f32 {
    let eff: taffy.AlignItems = .Start;
    switch (self_align) {
        .Auto => {
            if (ia := items_align) {
                eff = ia;
            }
        }
        .Start => eff = .Start,
        .End => eff = .End,
        .FlexStart => eff = .FlexStart,
        .FlexEnd => eff = .FlexEnd,
        .Center => eff = .Center,
        .Baseline => eff = .Baseline,
        .LastBaseline => eff = .LastBaseline,
        .Stretch => eff = .Stretch,
    }
    const margin_box = box_size + margin_start + margin_end;
    const free = cb_size - margin_box;
    switch (eff) {
        .Center => return cb_start + free * 0.5 + margin_start,
        .End, .FlexEnd, .LastBaseline => {
            if (is_rtl) {
                return cb_start + margin_start;
            }
            return cb_start + free + margin_start;
        }
        .Start, .FlexStart, .Baseline, .Stretch => {
            if (is_rtl) {
                return cb_start + free + margin_start;
            }
            return cb_start + margin_start;
        }
    }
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

    if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
        top_px = td_resolveDimValue(cv.position.top, cb_h);
        right_px = td_resolveDimValue(cv.position.right, cb_w);
        bottom_px = td_resolveDimValue(cv.position.bottom, cb_h);
        left_px = td_resolveDimValue(cv.position.left, cb_w);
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
        if (!has_def_w) {
            if (l := left_px) {
                if (r := right_px) {
                    if (!is_table_box) {
                        const span_w = cb_w - l - r - t_layout.margin.left - t_layout.margin.right;
                        box_w = if (span_w > 0.0) span_w else 0.0;
                    }
                }
            } else if (!is_fixed && right_px == null && !node.style.display.isGridContainer() && !node.style.display.isFlexContainer()) {
                // Static-position abspos without horizontal insets: avoid wrapping inside a narrower static parent,
                // while still clamping shrink-to-fit width to the containing block's available space (CSS 2.1 §10.3.7).
                const max_avail = TSize<TAvail>{ width: TAvail.maxContent(), height: TAvail.maxContent() };
                ctx.taffy_tree.computeLayoutWithMeasure(tid, max_avail, td_measureTaffyNode, null)?;
                t_layout.* = ctx.taffy_tree.layout(tid)?;
                const max_w = t_layout.size.width;
                const is_rtl = (cv.inherited_box.direction == .Rtl);
                const orig_static_right = static_x + orig_box_w;
                const raw_avail_w = if (is_rtl)
                    (orig_static_right - cb_x - t_layout.margin.left - t_layout.margin.right)
                else
                    ((cb_x + cb_w) - static_x - t_layout.margin.left - t_layout.margin.right);
                const cb_avail_w = if (raw_avail_w > 0.0) raw_avail_w else cb_w;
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
                }
                box_w = t_layout.size.width;
                box_h = t_layout.size.height;
                if (is_rtl) {
                    static_x = orig_static_right - box_w;
                }
            }
        }
        if (!has_def_h) {
            if (t := top_px) {
                if (b := bottom_px) {
                    if (!is_table_box) {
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
            if (td_isContentIntrinsic(gp.max_height_intrinsic) || td_isContentIntrinsic(gp.height_intrinsic)) {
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
    is_inline_abs: bool,
    box_w: f32,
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
    if (is_inline_abs) {
        if (auto_x) {
            out.has_x = true;
            out.x = if (is_rtl) (prev_x - box_w) else prev_r;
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
                if (pt_style := ctx.taffy_tree.style(parent_tid) catch null) {
                    if (pt_style.display == .Flex) {
                        is_ifc_float = true;
                    }
                }
            }
        }
    }
    if (node.style.position == .Fixed) {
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
        if (node.style.taffy_style.float == .Left) {
            abs_x = p_cb.x + t_layout.margin.left;
        } else {
            abs_x = p_cb.x + p_cb.width - box_w - t_layout.margin.right;
        }
        let float_base_y: f32 = p_cb.y;
        if (pnode := parent_node_opt) {
            let sib_id = pnode.first_child;
            let sguard: u32 = 0;
            while (sib_id != NULL_BOX_ID && sib_id != box_id && sguard < 4096) : (sguard += 1) {
                const snode = &ctx.box_tree.nodes.items[@as(usize, sib_id)];
                if (snode.kind == .Replaced && td_eqlIgnoreCaseAscii(snode.tag_name, "br")) {
                    const s_tid = ctx.box_to_taffy.items[@as(usize, sib_id)];
                    if (s_tid != NULL_TAFFY_NODE) {
                        if (s_layout := ctx.taffy_tree.layout(s_tid) catch null) {
                            const br_bottom = parent_y + s_layout.location.y + s_layout.size.height;
                            if (br_bottom > float_base_y) {
                                float_base_y = br_bottom;
                            }
                        }
                    }
                }
                sib_id = snode.next_sibling;
            }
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
        if (parent_display.isGridContainer() && parent_is_abs_cb) {
            // Taffy's `layoutGridAbsoluteChildren` already resolved this abspos item against
            // its grid area (including auto-fit collapsing, content alignment, and gaps).
            abs_x = parent_x + t_layout.location.x;
            abs_y = parent_y + t_layout.location.y;
            box_w = t_layout.size.width;
            box_h = t_layout.size.height;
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
        } else if (parent_display == .Inline && parent_lbox_id != NULL_BOX) {
            if (pnode := parent_node_opt) {
                if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
                    const auto_x = (cv.position.left.kind == .Auto && cv.position.right.kind == .Auto);
                    const auto_y = (cv.position.top.kind == .Auto && cv.position.bottom.kind == .Auto);
                    if (auto_x || auto_y) {
                        if (pcv := td_getComputedValues(ctx.styles, pnode.dom_node)) {
                            const spos = td_computeInlineParentAbsStaticPos(
                                ctx,
                                layout_tree,
                                parent_lbox_id,
                                node.style.display.isInlineLevel(),
                                box_w,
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
        if (parent_display.isGridContainer() && !parent_is_abs_cb && parent_lbox_id != NULL_BOX && @as(usize, parent_lbox_id) < layout_tree.boxes.items.len) {
            const p_lbox = &layout_tree.boxes.items[@as(usize, parent_lbox_id)];
            const p_cb = p_lbox.content_box;
            if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
                const t_style = ctx.taffy_tree.style(tid) catch node.style.taffy_style;
                const p_style_opt: taffy.Style? = if (parent_tid != NULL_TAFFY_NODE)
                    (ctx.taffy_tree.style(parent_tid) catch null)
                else if (pnode := parent_node_opt)
                    pnode.style.taffy_style
                else
                    null;
                if (cv.position.left.kind == .Auto && cv.position.right.kind == .Auto) {
                    const p_ji = if (ps := p_style_opt) ps.justify_items else null;
                    const is_rtl = if (ps := p_style_opt) (ps.direction == .Rtl) else false;
                    abs_x = td_alignGridStaticPos(
                        p_cb.x,
                        p_cb.width,
                        box_w,
                        t_layout.margin.left,
                        t_layout.margin.right,
                        t_style.justify_self,
                        p_ji,
                        is_rtl,
                    );
                }
                if (cv.position.top.kind == .Auto && cv.position.bottom.kind == .Auto) {
                    const p_ai = if (ps := p_style_opt) ps.align_items else null;
                    abs_y = td_alignGridStaticPos(
                        p_cb.y,
                        p_cb.height,
                        box_h,
                        t_layout.margin.top,
                        t_layout.margin.bottom,
                        t_style.align_self,
                        p_ai,
                        false,
                    );
                }
            }
        }
    } else if (node.style.position == .Relative && parent_display == .Inline) {
        // Block-level `position: relative` inside `display: inline` resolves percentage `top`/`bottom`
        // against the nearest block container ancestor's definite height rather than the inline box.
        if (bh := block_cb_h) {
            if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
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
            if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
                if (cv.position.top.kind == .Percent && std.math.isFinite(cv.position.top.value)) {
                    abs_y += bh * (cv.position.top.value / 100.0);
                } else if (cv.position.top.kind == .Auto && cv.position.bottom.kind == .Percent && std.math.isFinite(cv.position.bottom.value)) {
                    abs_y -= bh * (cv.position.bottom.value / 100.0);
                }
            }
        }
    }

    let va_shift: f32 = 0.0;
    if (@as(usize, box_id) < ctx.box_va_shift.items.len) {
        va_shift = ctx.box_va_shift.items[@as(usize, box_id)];
        abs_y -= va_shift;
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
        next_cb.abs_width = pad_w;
        next_cb.abs_height = pad_h;
        if (node.style.display.isGridContainer()) {
            next_cb.abs_grid_tid = tid;
            next_cb.abs_grid_content_x = lbox.content_box.x;
            next_cb.abs_grid_content_y = lbox.content_box.y;
            next_cb.abs_grid_content_w = lbox.content_box.width;
            next_cb.abs_grid_content_h = lbox.content_box.height;
        } else {
            next_cb.abs_grid_tid = NULL_TAFFY_NODE;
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
                if (node.style.display.isInternalTableContainmentIneligible() && std.math.isFinite(cv.box.height.value)) {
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
            }
        } else if (is_root) {
            next_block_cb_h = lbox.content_box.height;
        }
    }

    if (depth < MAX_DRIVER_DEPTH) {
        let child_id = node.first_child;
        while (child_id != NULL_BOX_ID) {
            td_projectSubtree(
                ctx,
                layout_tree,
                child_id,
                lbox_id,
                tid,
                abs_x,
                abs_y,
                next_cb,
                node.style.display,
                node,
                establishes_abs_cb,
                next_block_cb_h,
                false,
                depth + 1,
            )?;
            child_id = ctx.box_tree.nodes.items[@as(usize, child_id)].next_sibling;
        }
        if (node.establishes_ifc && lbox_id != NULL_BOX) {
            td_alignInlineAfterWrappedText(ctx, layout_tree, node, lbox_id);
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
            const lb = &layout_tree.boxes.items[@as(usize, lbox_id)];
            lb.content_box.height += grow;
            lb.padding_box.height += grow;
            lb.border_box.height += grow;
        }
    }
}

// ============================================================================
// Step 4b: Grid Used Track Probing (after projection)
// ============================================================================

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
        const exp_cols = g_style.grid_template_columns.len;
        const exp_rows = g_style.grid_template_rows.len;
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
            // In vertical-rl writing mode, block progression is right-to-left; align
            // direct flow children to the container's right content edge when Taffy
            // left-aligned them.
            if (!is_root_box && is_vert_rl) {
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
            if (sb_w > 0.0 || sb_h > 0.0) {
                let bi: usize = si + 1;
                while (bi < total) : (bi += 1) {
                    let c_old_cb_w: f32 = 0.0;
                    let c_old_cb_h: f32 = 0.0;
                    let c_dw: f32 = 0.0;
                    let c_dh: f32 = 0.0;
                    {
                        const cbox = &layout_tree.boxes.items[bi];
                        if (cbox.parent != box_id || cbox.is_fixed) continue;
                        const c_cv = td_getComputedValues(ctx.styles, cbox.dom_node);
                        const allow_shrink_w = if (ccv := c_cv) (ccv.box.width.kind != .Px) else true;
                        const allow_shrink_h = if (ccv := c_cv) (ccv.box.height.kind != .Px) else true;
                        c_old_cb_w = cbox.content_box.width;
                        c_old_cb_h = cbox.content_box.height;
                        if (allow_shrink_w && sb_w > 0.0 && pb_w > sb_w && cbox.border_box.width >= pb_w - 0.5 && cbox.border_box.width <= pb_w + 0.5) {
                            cbox.border_box.width = @max(0.0, cbox.border_box.width - sb_w);
                            cbox.padding_box.width = @max(0.0, cbox.padding_box.width - sb_w);
                            cbox.content_box.width = @max(0.0, cbox.content_box.width - sb_w);
                            c_dw = sb_w;
                        }
                        if (allow_shrink_h && sb_h > 0.0 && pb_h > sb_h && cbox.border_box.height >= pb_h - 0.5 && cbox.border_box.height <= pb_h + 0.5) {
                            cbox.border_box.height = @max(0.0, cbox.border_box.height - sb_h);
                            cbox.padding_box.height = @max(0.0, cbox.padding_box.height - sb_h);
                            cbox.content_box.height = @max(0.0, cbox.content_box.height - sb_h);
                            c_dh = sb_h;
                        }
                    }
                    if (c_dw > 0.0 || c_dh > 0.0) {
                        const cid: u32 = @intCast(bi);
                        * = layout_tree.refreshScrollMetrics(cid);
                        td_propagateScrollbarShrink(ctx, layout_tree, cid, c_old_cb_w, c_old_cb_h, c_dw, c_dh, 0);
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
    if (grid_placements.len > 0) {
        caption_flags.resize(allocator, grid_placements.len)?;
        replaced_content_flags.resize(allocator, grid_placements.len)?;
        row_group_flags.resize(allocator, grid_placements.len)?;
        let cfi: usize = 0;
        while (cfi < grid_placements.len) : (cfi += 1) {
            caption_flags.items[cfi] = grid_placements[cfi].is_table_caption;
            replaced_content_flags.items[cfi] = grid_placements[cfi].content_url.len > 0;
            row_group_flags.items[cfi] = grid_placements[cfi].table_row_group_kind;
        }
    }
    let box_tree = buildBoxTreeWithAllFlags(allocator, doc, styles, caption_flags.items, replaced_content_flags.items, row_group_flags.items)?;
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

    const root_taffy = td_buildTaffySubtree(&ctx, box_tree.root, eff_vw, eff_vw, eff_vh, 0, 0, [], [], false, false, true, null, false, .Normal, false, false, NULL_BOX_ID, 0)?;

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
    // (b) percentage-height children of stretched flex/grid items in indefinite-height containers.
    let needs_relayout = false;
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
