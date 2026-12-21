// Source: 1:1 port from _ref/moli/moli-layout/src/{taffy_tree,taffy_tree/*,pass,intrinsic,grid}.rs | Synced: 2026-12-04
// Deep Moli Layout Pass Engine in pure CP:
//   1. Percentage height definiteness propagation & multi-pass intrinsic sizing (intrinsic.rs + taffy_tree.rs)
//   2. CSS Grid template areas, named lines, item placement & implicit track bridging (grid.rs)
//   3. Positioned scope containing-block graph & static position capture (pass.rs + positioned.rs + positioned_scope.rs)
//   4. First/last baseline propagation & 2-round auto-scrollbar convergence feedback (taffy_tree.rs + pass.rs)
//   5. Unified Moli layout pass orchestrator (`runMoliLayoutPass`)

import * as stylo from "cap:css/stylo";
import * as taffy from "taffy";
import { NULL_NODE } from "../dom/dom.cp";
import {
    LayoutDisplay,
    LayoutPosition,
    ResolvedLayoutStyle,
    ParleyTextStyle,
} from "./style_bridge.cp";
import {
    BoxTree,
    BoxNode,
    BoxKind,
    FormattingContextKind,
    NULL_BOX_ID,
} from "./box_builder.cp";
import {
    measureTextSliceWidth,
    resolveStrutMetrics,
} from "./inline_ifc.cp";
import {
    MoliLayoutTree,
    LayoutBoxNode,
    LayoutRect,
    LayoutPoint,
    LayoutSize,
    EdgeSizes,
    LayoutNodeKind,
    NULL_BOX,
    NULL_DOM_NODE,
} from "./layout_model.cp";
import {
    LogicalStaticEdge,
    HorizontalStaticEdge,
    VerticalStaticEdge,
    PhysicalStaticPosition,
    flexMainAxisStaticEdge,
    FlexCrossAxisStaticContext,
    physicalStaticPositionFromLogical,
    PositionedConstraintInput,
    PositionedSolution,
    solveAbsolutePositionedBox,
    computeRelativeOffset,
    applyRelativeOffset,
    LayoutScrollbarAxis,
    LayoutScrollbarGutter,
    ScrollbarReservation,
    scrollbarThicknessForWidth,
    computeScrollbarReservation,
    overflowClipsAxis,
    overflowEstablishesScrollContainer,
    CLASSIC_SCROLLBAR_THICKNESS,
} from "./projection.cp";

// ============================================================================
// Section 1: Constants, Configuration, Diagnostics & Low-Level Utilities
// ============================================================================

/// Sentinel for an unassigned Taffy node ID.
pub const TP_NULL_TAFFY_NODE: u32 = 0xFFFF_FFFF;

/// Maximum recursion depth for layout tree traversal to prevent stack overflow
/// on pathological DOM nesting (matches `taffy_tree.rs::validate_numeric_depth`).
pub const TP_MAX_LAYOUT_DEPTH: u32 = 256;

/// Maximum number of auto-scrollbar convergence feedback rounds after pass 1.
/// Matches CSS Overflow Level 3 / Blink two-pass convergence limit.
pub const TP_MAX_SCROLLBAR_FEEDBACK_ROUNDS: u32 = 2;

/// Fixed-point subpixels per CSS pixel matching Blink's 26.6 `LayoutUnit`
/// (`grid.rs::LAYOUT_SUBPIXELS_PER_CSS_PIXEL` and `taffy_tree.rs::CssSubpixelRoundTree`).
pub const TP_SUBPIXELS_PER_CSS_PIXEL: f32 = 64.0;

/// Minimum scrollable overflow epsilon in CSS pixels before revealing an `overflow: auto` scrollbar.
pub const TP_SCROLLBAR_OVERFLOW_EPSILON: f32 = 0.5;

/// Fallback default width for replaced elements with no intrinsic or authored width (CSS 2.1 §10.3.2).
pub const TP_DEFAULT_REPLACED_WIDTH: f32 = 300.0;

/// Fallback default height for replaced elements with no intrinsic or authored height (CSS 2.1 §10.6.2).
pub const TP_DEFAULT_REPLACED_HEIGHT: f32 = 150.0;

/// Maximum grid lines tracked in a single explicit template declaration.
pub const TP_MAX_EXPLICIT_GRID_TRACKS: u16 = 1024;

/// Classification of diagnostic warnings/events emitted during a Moli layout pass.
pub enum PassDiagnosticKind: u8 {
    MaxDepthClamped,
    InvalidGridTemplateAreas,
    NonRectangularGridArea,
    GridAreaColumnMismatch,
    ScrollbarFeedbackTriggered,
    ScrollbarFeedbackConverged,
    ScrollbarFeedbackLimitReached,
    PositionedScopeReused,
    PositionedScopeFallback,
    IntrinsicProbeClamped,
    BaselineSuppressedByOverflow,
    SubpixelRoundingApplied,
}

/// Single diagnostic event recorded during a layout pass.
pub struct PassDiagnosticEntry {
    kind: PassDiagnosticKind = .MaxDepthClamped,
    box_id: u32 = NULL_BOX_ID,
    detail_a: i32 = 0,
    detail_b: i32 = 0,
}

/// Aggregated telemetry and diagnostics for `runMoliLayoutPass`
/// (1:1 port of `pass.rs::NumericLayoutMetrics` + `taffy_tree.rs::push_layout_diagnostic`).
pub struct PassDiagnostics {
    pass_count: u32 = 0,
    taffy_nodes_built: u32 = 0,
    inline_boxes_measured: u32 = 0,
    grid_containers_resolved: u32 = 0,
    grid_areas_parsed: u32 = 0,
    intrinsic_width_probes: u32 = 0,
    intrinsic_height_probes: u32 = 0,
    positioned_boxes_solved: u32 = 0,
    positioned_scopes_reused: u32 = 0,
    baselines_propagated: u32 = 0,
    baselines_suppressed: u32 = 0,
    scrollbar_feedback_rounds: u32 = 0,
    scrollbar_containers_triggered: u32 = 0,
    scrollbar_invalidated_nodes: u32 = 0,
    overflow_containers_refreshed: u32 = 0,
    max_depth_reached: u32 = 0,
    warnings_count: u32 = 0,
    entries: std.ArrayListUnmanaged(PassDiagnosticEntry) = std.ArrayListUnmanaged(PassDiagnosticEntry).empty,

    fn deinit(*_, allocator: std.mem.Allocator) {
        _.entries.deinit(allocator);
    }

    fn record(*_, allocator: std.mem.Allocator, kind: PassDiagnosticKind, box_id: u32, detail_a: i32, detail_b: i32) {
        if (kind == .MaxDepthClamped
            || kind == .InvalidGridTemplateAreas
            || kind == .NonRectangularGridArea
            || kind == .GridAreaColumnMismatch
            || kind == .ScrollbarFeedbackLimitReached)
        {
            _.warnings_count += 1;
        }
        _.entries.append(allocator, PassDiagnosticEntry{
            kind: kind,
            box_id: box_id,
            detail_a: detail_a,
            detail_b: detail_b,
        }) catch {};
    }

    fn merge(*_, other: *const PassDiagnostics) {
        _.pass_count += other.pass_count;
        _.taffy_nodes_built += other.taffy_nodes_built;
        _.inline_boxes_measured += other.inline_boxes_measured;
        _.grid_containers_resolved += other.grid_containers_resolved;
        _.grid_areas_parsed += other.grid_areas_parsed;
        _.intrinsic_width_probes += other.intrinsic_width_probes;
        _.intrinsic_height_probes += other.intrinsic_height_probes;
        _.positioned_boxes_solved += other.positioned_boxes_solved;
        _.positioned_scopes_reused += other.positioned_scopes_reused;
        _.baselines_propagated += other.baselines_propagated;
        _.baselines_suppressed += other.baselines_suppressed;
        _.scrollbar_feedback_rounds += other.scrollbar_feedback_rounds;
        _.scrollbar_containers_triggered += other.scrollbar_containers_triggered;
        _.scrollbar_invalidated_nodes += other.scrollbar_invalidated_nodes;
        _.overflow_containers_refreshed += other.overflow_containers_refreshed;
        if (other.max_depth_reached > _.max_depth_reached) {
            _.max_depth_reached = other.max_depth_reached;
        }
        _.warnings_count += other.warnings_count;
    }
}

/// Optional configuration knobs for `runMoliLayoutPassWithConfig`.
pub struct MoliPassConfig {
    scrollbars_hidden: bool = false,
    enable_subpixel_rounding: bool = true,
    enable_scrollbar_feedback: bool = true,
    max_scrollbar_rounds: u32 = TP_MAX_SCROLLBAR_FEEDBACK_ROUNDS,
    enable_baseline_propagation: bool = true,
    enable_positioned_solver: bool = true,
    device_pixel_ratio: f32 = 1.0,
}

// ----------------------------------------------------------------------------
// Internal Numeric & ASCII Helpers
// ----------------------------------------------------------------------------

fn tp_nonNegative(v: f32): f32 {
    if (!std.math.isFinite(v) || v < 0.0) {
        return 0.0;
    }
    return v;
}

fn tp_maxF32(a: f32, b: f32): f32 {
    return if (a >= b) a else b;
}

fn tp_minF32(a: f32, b: f32): f32 {
    return if (a <= b) a else b;
}

fn tp_clampF32(v: f32, lo: f32, hi: f32): f32 {
    let out = v;
    if (out < lo) {
        out = lo;
    }
    if (out > hi) {
        out = hi;
    }
    return out;
}

fn tp_isFinitePositive(v: f32): bool {
    return std.math.isFinite(v) && v > 0.0;
}

fn tp_isAsciiSpace(ch: u8): bool {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == 0x0C;
}

fn tp_trimAscii(s: []const u8): []const u8 {
    let start: usize = 0;
    let end: usize = s.len;
    while (start < end && tp_isAsciiSpace(s[start])) : (start += 1) {}
    while (end > start && tp_isAsciiSpace(s[end - 1])) : (end -= 1) {}
    return s[start..end];
}

fn tp_toLowerAscii(ch: u8): u8 {
    if (ch >= 'A' && ch <= 'Z') {
        return ch + 32;
    }
    return ch;
}

fn tp_eqlIgnoreCaseAscii(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) {
        return false;
    }
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (tp_toLowerAscii(a[i]) != tp_toLowerAscii(b[i])) {
            return false;
        }
    }
    return true;
}

fn tp_eqlBytes(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) {
        return false;
    }
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (a[i] != b[i]) {
            return false;
        }
    }
    return true;
}

fn tp_hasSuffixBytes(haystack: []const u8, suffix: []const u8): bool {
    if (suffix.len > haystack.len) {
        return false;
    }
    return tp_eqlBytes(haystack[haystack.len - suffix.len..], suffix);
}

fn tp_parseI32Strict(s: []const u8): i32? {
    const trimmed = tp_trimAscii(s);
    if (trimmed.len == 0) {
        return null;
    }
    let idx: usize = 0;
    let neg: bool = false;
    if (trimmed[0] == '-') {
        neg = true;
        idx = 1;
    } else if (trimmed[0] == '+') {
        idx = 1;
    }
    if (idx >= trimmed.len) {
        return null;
    }
    let acc: i64 = 0;
    while (idx < trimmed.len) : (idx += 1) {
        const ch = trimmed[idx];
        if (ch < '0' || ch > '9') {
            return null;
        }
        acc = acc * 10 + @as(i64, ch - '0');
        if (acc > 2147483647) {
            return null;
        }
    }
    if (neg) {
        return @as(i32, @intCast(-acc));
    }
    return @as(i32, @intCast(acc));
}

fn tp_parseF32Simple(s: []const u8): f32? {
    const trimmed = tp_trimAscii(s);
    if (trimmed.len == 0) {
        return null;
    }
    let idx: usize = 0;
    let neg: bool = false;
    if (trimmed[0] == '-') {
        neg = true;
        idx = 1;
    } else if (trimmed[0] == '+') {
        idx = 1;
    }
    if (idx >= trimmed.len) {
        return null;
    }
    let int_part: f64 = 0.0;
    let frac_part: f64 = 0.0;
    let frac_scale: f64 = 1.0;
    let seen_dot: bool = false;
    let seen_digit: bool = false;
    while (idx < trimmed.len) : (idx += 1) {
        const ch = trimmed[idx];
        if (ch >= '0' && ch <= '9') {
            seen_digit = true;
            const digit: f64 = @floatFromInt(ch - '0');
            if (!seen_dot) {
                int_part = int_part * 10.0 + digit;
            } else {
                frac_scale *= 10.0;
                frac_part += digit / frac_scale;
            }
        } else if (ch == '.' && !seen_dot) {
            seen_dot = true;
        } else {
            return null;
        }
    }
    if (!seen_digit) {
        return null;
    }
    let combined: f64 = int_part + frac_part;
    if (neg) {
        combined = -combined;
    }
    const out: f32 = @floatCast(combined);
    return out;
}

/// Safely looks up `stylo.ComputedValues` for a DOM node ID.
fn tp_getComputedValues(styles: []const stylo.ComputedValues, dom_node: u32): (*const stylo.ComputedValues)? {
    if (dom_node == NULL_NODE) {
        return null;
    }
    const idx: usize = @as(usize, dom_node);
    if (idx >= styles.len) {
        return null;
    }
    return &styles[idx];
}

/// Extracts border widths in CSS pixels, zeroing sides whose border-style is `none` or `hidden`.
fn tp_extractBorderEdges(cv: *const stylo.ComputedValues): EdgeSizes {
    const t = if (cv.mpb.border_top_style == .None || cv.mpb.border_top_style == .Hidden) 0.0 else tp_nonNegative(cv.mpb.border_top_width_px);
    const r = if (cv.mpb.border_right_style == .None || cv.mpb.border_right_style == .Hidden) 0.0 else tp_nonNegative(cv.mpb.border_right_width_px);
    const b = if (cv.mpb.border_bottom_style == .None || cv.mpb.border_bottom_style == .Hidden) 0.0 else tp_nonNegative(cv.mpb.border_bottom_width_px);
    const l = if (cv.mpb.border_left_style == .None || cv.mpb.border_left_style == .Hidden) 0.0 else tp_nonNegative(cv.mpb.border_left_width_px);
    return EdgeSizes{ top: t, right: r, bottom: b, left: l };
}

/// Extracts padding widths in CSS pixels from `stylo.ComputedValues`.
fn tp_extractPaddingEdges(cv: *const stylo.ComputedValues): EdgeSizes {
    return EdgeSizes{
        top: tp_nonNegative(cv.mpb.padding_top_px),
        right: tp_nonNegative(cv.mpb.padding_right_px),
        bottom: tp_nonNegative(cv.mpb.padding_bottom_px),
        left: tp_nonNegative(cv.mpb.padding_left_px),
    };
}

/// Extracts resolved margin edges given a percentage basis width (CSS margins % resolve against cb width).
fn tp_extractMarginEdges(cv: *const stylo.ComputedValues, cb_width: f32): EdgeSizes {
    return EdgeSizes{
        top: tp_resolveDimValuePx(cv.mpb.margin_top, cb_width) ?? 0.0,
        right: tp_resolveDimValuePx(cv.mpb.margin_right, cb_width) ?? 0.0,
        bottom: tp_resolveDimValuePx(cv.mpb.margin_bottom, cb_width) ?? 0.0,
        left: tp_resolveDimValuePx(cv.mpb.margin_left, cb_width) ?? 0.0,
    };
}

/// Resolves a `stylo.DimValue` against an optional percentage basis.
/// Returns `null` for `Auto` or unresolvable percentages when basis is absent.
fn tp_resolveDimValuePx(dim: stylo.DimValue, percent_basis: f32?): f32? {
    switch (dim.kind) {
        .Px => {
            if (std.math.isFinite(dim.value)) {
                return dim.value;
            }
            return null;
        },
        .Percent => {
            if (basis := percent_basis) {
                if (std.math.isFinite(basis) && std.math.isFinite(dim.value)) {
                    return basis * dim.value / 100.0;
                }
            }
            return null;
        },
        else => return null,
    }
}

/// Returns true if a `stylo.DimValue` is explicitly non-auto (Px or Percent).
fn tp_dimIsSpecified(dim: stylo.DimValue): bool {
    return dim.kind == .Px || dim.kind == .Percent;
}

/// Returns true if a `stylo.DimValue` is percentage-based.
fn tp_dimIsPercent(dim: stylo.DimValue): bool {
    return dim.kind == .Percent;
}

/// Returns true if a `taffy.Dimension` is definite (length or resolvable percent).
fn tp_taffyDimResolve(dim: taffy.Dimension, basis: f32?): f32? {
    if (b := basis) {
        return dim.resolve(b);
    }
    if (dim.isAuto()) {
        return null;
    }
    // Check length without percent basis by testing against 0.0 vs 100.0.
    const r0 = dim.resolve(0.0);
    const r1 = dim.resolve(100.0);
    if (v0 := r0) {
        if (v1 := r1) {
            if (v0 == v1 && std.math.isFinite(v0)) {
                return v0;
            }
        }
    }
    return null;
}

// ============================================================================
// Section 2: Percentage Height Definiteness & Multi-Pass Intrinsic Sizing
//            (1:1 port of intrinsic.rs + taffy_tree.rs definiteness rules)
// ============================================================================

/// Intrinsic sizing measurement mode corresponding to CSS Sizing Level 3
/// and Taffy's `SizingMode` / `AvailableSpace`.
pub enum IntrinsicSizingMode: u8 {
    /// Minimum content contribution (`min-content` — break at every soft wrap opportunity).
    MinContent,
    /// Maximum content contribution (`max-content` — no soft wrapping).
    MaxContent,
    /// Shrink-to-fit / `fit-content(limit)` clamped between min-content and max-content.
    FitContent,
    /// Inherent box size honoring authored `width`/`height`/`min-*`/`max-*` and `aspect-ratio`.
    InherentSize,
    /// Pure content-driven size ignoring authored outer dimensions.
    ContentSize,
}

/// Pair of minimum and maximum intrinsic content widths (or heights) in CSS pixels.
/// Used across Block, Flex, Grid, Inline, Replaced, and Table intrinsic sizing passes.
pub struct IntrinsicSizePair {
    min_content: f32 = 0.0,
    max_content: f32 = 0.0,

    static fn zero(): IntrinsicSizePair {
        return IntrinsicSizePair{ min_content: 0.0, max_content: 0.0 };
    }

    static fn fixed(size: f32): IntrinsicSizePair {
        const s = tp_nonNegative(size);
        return IntrinsicSizePair{ min_content: s, max_content: s };
    }

    static fn fromPair(min_c: f32, max_c: f32): IntrinsicSizePair {
        const lo = tp_nonNegative(min_c);
        const hi = tp_maxF32(lo, tp_nonNegative(max_c));
        return IntrinsicSizePair{ min_content: lo, max_content: hi };
    }

    /// Combines two parallel (stacked) contributions by taking element-wise maximum
    /// (e.g., block-level siblings stacked vertically).
    fn maxWith(other: IntrinsicSizePair): IntrinsicSizePair {
        return IntrinsicSizePair{
            min_content: tp_maxF32(_.min_content, other.min_content),
            max_content: tp_maxF32(_.max_content, other.max_content),
        };
    }

    /// Combines two sequential (side-by-side) contributions by summing both axes
    /// (e.g., nowrap flex row items or inline-level items on one line).
    fn sumWith(other: IntrinsicSizePair): IntrinsicSizePair {
        return IntrinsicSizePair{
            min_content: tp_nonNegative(_.min_content + other.min_content),
            max_content: tp_nonNegative(_.max_content + other.max_content),
        };
    }

    /// Combines sequential wrapping items (e.g., wrapping flex row or inline runs):
    /// `min_content` is the largest single item, `max_content` is the sum of all items.
    fn wrapSumWith(other: IntrinsicSizePair): IntrinsicSizePair {
        return IntrinsicSizePair{
            min_content: tp_maxF32(_.min_content, other.min_content),
            max_content: tp_nonNegative(_.max_content + other.max_content),
        };
    }

    /// Adds a constant edge overhead (border + padding + margin) to both bounds.
    fn addOverhead(delta: f32): IntrinsicSizePair {
        const d = tp_nonNegative(delta);
        return IntrinsicSizePair{
            min_content: _.min_content + d,
            max_content: _.max_content + d,
        };
    }

    /// Evaluates CSS `fit-content(limit)` = `min(max_content, max(min_content, limit))`.
    fn fitContent(limit: f32): f32 {
        const avail = tp_nonNegative(limit);
        return tp_minF32(_.max_content, tp_maxF32(_.min_content, avail));
    }

    /// Clamps both `min_content` and `max_content` against optional CSS `min` and `max` bounds.
    fn clampBounds(min_bound: f32?, max_bound: f32?): IntrinsicSizePair {
        let lo = _.min_content;
        let hi = _.max_content;
        if (mx := max_bound) {
            const mx_c = tp_nonNegative(mx);
            if (lo > mx_c) {
                lo = mx_c;
            }
            if (hi > mx_c) {
                hi = mx_c;
            }
        }
        if (mn := min_bound) {
            const mn_c = tp_nonNegative(mn);
            if (lo < mn_c) {
                lo = mn_c;
            }
            if (hi < mn_c) {
                hi = mn_c;
            }
        }
        if (hi < lo) {
            hi = lo;
        }
        return IntrinsicSizePair{ min_content: lo, max_content: hi };
    }
}

/// Tracks why a box's width or height is definite for CSS 2.1 §10.5 percentage resolution.
pub enum DefiniteReason: u8 {
    Indefinite,
    ViewportInitialContainingBlock,
    ExplicitLength,
    ResolvedPercentage,
    FlexStretchedItem,
    GridFixedTrack,
    AbsoluteDualInset,
    AspectRatioTransfer,
    SizeContainment,
}

/// Propagated definite-size context for a single box during top-down sizing analysis.
/// Determines whether descendant percentage heights resolve to a concrete length or
/// fall back to `auto` per CSS 2.1 §10.5, CSS Flexbox §9.8, and CSS Grid §11.
pub struct DefiniteSizeState {
    width_definite: bool = false,
    height_definite: bool = false,
    definite_width_px: f32? = null,
    definite_height_px: f32? = null,
    width_reason: DefiniteReason = .Indefinite,
    height_reason: DefiniteReason = .Indefinite,
    /// Content-box basis available to children for resolving percentage widths.
    child_width_basis: f32? = null,
    /// Content-box basis available to children for resolving percentage heights.
    child_height_basis: f32? = null,
    /// Whether this box is stretched by a parent flex container with a definite cross size.
    flex_stretched_height: bool = false,
    /// Whether this box is placed in a grid row track with a definite fixed size.
    grid_fixed_row_height: f32? = null,
    /// Whether this box is placed in a grid column track with a definite fixed size.
    grid_fixed_col_width: f32? = null,
    /// Whether size containment overrides intrinsic content sizing on each axis.
    contain_inline_size: bool = false,
    contain_block_size: bool = false,

    static fn forViewport(viewport_w: f32, viewport_h: f32): DefiniteSizeState {
        const w = tp_nonNegative(viewport_w);
        const h = tp_nonNegative(viewport_h);
        return DefiniteSizeState{
            width_definite: true,
            height_definite: true,
            definite_width_px: w,
            definite_height_px: h,
            width_reason: .ViewportInitialContainingBlock,
            height_reason: .ViewportInitialContainingBlock,
            child_width_basis: w,
            child_height_basis: h,
        };
    }

    fn hasDefiniteWidth(): bool {
        return _.width_definite && _.definite_width_px != null;
    }

    fn hasDefiniteHeight(): bool {
        return _.height_definite && _.definite_height_px != null;
    }

    fn hasChildHeightBasis(): bool {
        return _.height_definite && _.child_height_basis != null;
    }
}

/// Converts a content-box or border-box specified length to its content-box equivalent
/// (clamped >= 0.0) so percentage bases for descendants exclude border and padding.
fn tp_toContentBoxDimension(
    specified: f32,
    box_sizing: stylo.BoxSizingKind,
    border_padding: f32,
): f32 {
    const s = tp_nonNegative(specified);
    if (box_sizing == .BorderBox) {
        return tp_nonNegative(s - border_padding);
    }
    return s;
}

/// Converts a content-box or border-box specified length to its border-box equivalent.
fn tp_toBorderBoxDimension(
    specified: f32,
    box_sizing: stylo.BoxSizingKind,
    border_padding: f32,
): f32 {
    const s = tp_nonNegative(specified);
    if (box_sizing == .BorderBox) {
        return tp_maxF32(s, border_padding);
    }
    return s + border_padding;
}

/// Transfers a definite dimension across a preferred `aspect-ratio` (`width / height`).
/// Respects `box-sizing`: for `border-box`, aspect-ratio applies to the border box;
/// for `content-box`, it applies to the content box (CSS Sizing Level 4 §6.1).
pub fn transferThroughAspectRatio(
    known_border_size: f32,
    ratio: f32,
    known_is_width: bool,
    box_sizing: stylo.BoxSizingKind,
    horiz_bp: f32,
    vert_bp: f32,
): f32? {
    if (!tp_isFinitePositive(ratio) || !std.math.isFinite(known_border_size)) {
        return null;
    }
    if (box_sizing == .BorderBox) {
        if (known_is_width) {
            const h = tp_nonNegative(known_border_size) / ratio;
            return tp_maxF32(h, vert_bp);
        }
        const w = tp_nonNegative(known_border_size) * ratio;
        return tp_maxF32(w, horiz_bp);
    }
    // content-box transfer
    if (known_is_width) {
        const content_w = tp_nonNegative(known_border_size - horiz_bp);
        const content_h = content_w / ratio;
        return content_h + vert_bp;
    }
    const content_h = tp_nonNegative(known_border_size - vert_bp);
    const content_w = content_h * ratio;
    return content_w + horiz_bp;
}

/// Resolves the definite percentage-height and percentage-width basis for `node`
/// given its parent's `DefiniteSizeState` and optional `stylo.ComputedValues`.
///
/// Implements CSS 2.1 §10.5 definite percentage-height rules:
///   1. Explicit non-auto length `height: <length>` -> definite.
///   2. Percentage `height: <pct>` when parent has a definite child height basis -> definite;
///      otherwise falls back to `auto` (indefinite).
///   3. Flex item with `align-self: stretch` (or parent `align-items: stretch`) inside a
///      single-line row flex container with definite cross-axis height -> definite (Flexbox §9.8).
///   4. Grid item placed in a definite fixed row track -> definite (Grid §11).
///   5. `position: absolute` / `fixed` with both `top` and `bottom` non-auto and definite
///      containing-block height -> definite (CSS 2.1 §10.6.4).
///   6. Definite width + `aspect-ratio` with `height: auto` -> definite via ratio transfer.
///   7. `contain: size` -> definite (intrinsic content suppressed to 0 / `contain-intrinsic-size`).
pub fn resolveDefinitePercentageBasis(
    node: *const BoxNode,
    cv_opt: (*const stylo.ComputedValues)?,
    parent_state: DefiniteSizeState,
    parent_display: LayoutDisplay,
    parent_flex_is_column: bool,
    parent_flex_is_nowrap: bool,
    parent_align_items: stylo.AlignKind,
    grid_fixed_col_width: f32?,
    grid_fixed_row_height: f32?,
    is_root_box: bool,
): DefiniteSizeState {
    let out = DefiniteSizeState{
        grid_fixed_col_width: grid_fixed_col_width,
        grid_fixed_row_height: grid_fixed_row_height,
        contain_inline_size: node.style.containment.size || node.style.containment.inline_size,
        contain_block_size: node.style.containment.size,
    };

    let border = EdgeSizes{};
    let padding = EdgeSizes{};
    let box_sizing: stylo.BoxSizingKind = .ContentBox;
    let w_dim = stylo.DimValue{};
    let h_dim = stylo.DimValue{};
    let left_dim = stylo.DimValue{};
    let right_dim = stylo.DimValue{};
    let top_dim = stylo.DimValue{};
    let bottom_dim = stylo.DimValue{};
    let align_self: stylo.AlignKind = .Auto;
    let margin_top = stylo.DimValue{};
    let margin_bottom = stylo.DimValue{};
    let margin_left = stylo.DimValue{};
    let margin_right = stylo.DimValue{};

    if (cv := cv_opt) {
        border = tp_extractBorderEdges(cv);
        padding = tp_extractPaddingEdges(cv);
        box_sizing = cv.box.box_sizing;
        w_dim = cv.box.width;
        h_dim = cv.box.height;
        left_dim = cv.position.left;
        right_dim = cv.position.right;
        top_dim = cv.position.top;
        bottom_dim = cv.position.bottom;
        align_self = cv.flex_grid.align_self;
        margin_top = cv.mpb.margin_top;
        margin_bottom = cv.mpb.margin_bottom;
        margin_left = cv.mpb.margin_left;
        margin_right = cv.mpb.margin_right;
    }

    const horiz_bp: f32 = border.horizontal() + padding.horizontal();
    const vert_bp: f32 = border.vertical() + padding.vertical();
    const is_abs_or_fixed: bool = node.style.position == .Absolute || node.style.position == .Fixed;

    // --- 1. Resolve Width Definiteness ---
    if (w_dim.kind == .Px && std.math.isFinite(w_dim.value)) {
        const bw = tp_toBorderBoxDimension(w_dim.value, box_sizing, horiz_bp);
        out.width_definite = true;
        out.definite_width_px = bw;
        out.width_reason = .ExplicitLength;
        out.child_width_basis = tp_toContentBoxDimension(w_dim.value, box_sizing, horiz_bp);
    } else if (w_dim.kind == .Percent && parent_state.child_width_basis != null) {
        const basis = parent_state.child_width_basis.?;
        const spec = basis * w_dim.value / 100.0;
        const bw = tp_toBorderBoxDimension(spec, box_sizing, horiz_bp);
        out.width_definite = true;
        out.definite_width_px = bw;
        out.width_reason = .ResolvedPercentage;
        out.child_width_basis = tp_toContentBoxDimension(spec, box_sizing, horiz_bp);
    } else if (is_abs_or_fixed && tp_dimIsSpecified(left_dim) && tp_dimIsSpecified(right_dim) && parent_state.child_width_basis != null) {
        const cb_w = parent_state.child_width_basis.?;
        const l_px = tp_resolveDimValuePx(left_dim, cb_w) ?? 0.0;
        const r_px = tp_resolveDimValuePx(right_dim, cb_w) ?? 0.0;
        const ml_px = tp_resolveDimValuePx(margin_left, cb_w) ?? 0.0;
        const mr_px = tp_resolveDimValuePx(margin_right, cb_w) ?? 0.0;
        const bw = tp_maxF32(cb_w - l_px - r_px - ml_px - mr_px, horiz_bp);
        out.width_definite = true;
        out.definite_width_px = bw;
        out.width_reason = .AbsoluteDualInset;
        out.child_width_basis = tp_nonNegative(bw - horiz_bp);
    } else if (gw := grid_fixed_col_width) {
        const bw = tp_maxF32(gw, horiz_bp);
        out.width_definite = true;
        out.definite_width_px = bw;
        out.width_reason = .GridFixedTrack;
        out.child_width_basis = tp_nonNegative(bw - horiz_bp);
    } else if (is_root_box && parent_state.child_width_basis != null) {
        const rw = parent_state.child_width_basis.?;
        out.width_definite = true;
        out.definite_width_px = rw;
        out.width_reason = .ViewportInitialContainingBlock;
        out.child_width_basis = tp_nonNegative(rw - horiz_bp);
    } else if (!node.style.out_of_flow
        && !node.style.display.isInlineLevel()
        && !parent_display.isFlexContainer()
        && !parent_display.isGridContainer()
        && parent_state.child_width_basis != null)
    {
        // Normal-flow block box with width: auto fills containing block width minus margins.
        const cb_w = parent_state.child_width_basis.?;
        const ml_px = tp_resolveDimValuePx(margin_left, cb_w) ?? 0.0;
        const mr_px = tp_resolveDimValuePx(margin_right, cb_w) ?? 0.0;
        const bw = tp_maxF32(cb_w - ml_px - mr_px, horiz_bp);
        out.width_definite = true;
        out.definite_width_px = bw;
        out.width_reason = .ResolvedPercentage;
        out.child_width_basis = tp_nonNegative(bw - horiz_bp);
    }

    // --- 2. Resolve Height Definiteness (CSS 2.1 §10.5) ---
    if (h_dim.kind == .Px && std.math.isFinite(h_dim.value)) {
        const bh = tp_toBorderBoxDimension(h_dim.value, box_sizing, vert_bp);
        out.height_definite = true;
        out.definite_height_px = bh;
        out.height_reason = .ExplicitLength;
        out.child_height_basis = tp_toContentBoxDimension(h_dim.value, box_sizing, vert_bp);
    } else if (h_dim.kind == .Percent) {
        // Percentage height ONLY resolves when parent has a definite height basis;
        // otherwise it falls back to `auto` (indefinite) per CSS 2.1 §10.5.
        if (parent_state.hasChildHeightBasis()) {
            const basis = parent_state.child_height_basis.?;
            const spec = basis * h_dim.value / 100.0;
            const bh = tp_toBorderBoxDimension(spec, box_sizing, vert_bp);
            out.height_definite = true;
            out.definite_height_px = bh;
            out.height_reason = .ResolvedPercentage;
            out.child_height_basis = tp_toContentBoxDimension(spec, box_sizing, vert_bp);
        } else if (is_root_box && parent_state.definite_height_px != null) {
            // Root element percentage height resolves against initial containing block (viewport).
            const basis = parent_state.definite_height_px.?;
            const spec = basis * h_dim.value / 100.0;
            const bh = tp_toBorderBoxDimension(spec, box_sizing, vert_bp);
            out.height_definite = true;
            out.definite_height_px = bh;
            out.height_reason = .ViewportInitialContainingBlock;
            out.child_height_basis = tp_toContentBoxDimension(spec, box_sizing, vert_bp);
        }
    } else if (is_abs_or_fixed && tp_dimIsSpecified(top_dim) && tp_dimIsSpecified(bottom_dim) && parent_state.child_height_basis != null) {
        // CSS 2.1 §10.6.4: absolutely positioned box with both `top` and `bottom` non-auto
        // has a definite height derived from its containing block.
        const cb_h = parent_state.child_height_basis.?;
        const cb_w = parent_state.child_width_basis ?? cb_h;
        const t_px = tp_resolveDimValuePx(top_dim, cb_h) ?? 0.0;
        const b_px = tp_resolveDimValuePx(bottom_dim, cb_h) ?? 0.0;
        const mt_px = tp_resolveDimValuePx(margin_top, cb_w) ?? 0.0;
        const mb_px = tp_resolveDimValuePx(margin_bottom, cb_w) ?? 0.0;
        const bh = tp_maxF32(cb_h - t_px - b_px - mt_px - mb_px, vert_bp);
        out.height_definite = true;
        out.definite_height_px = bh;
        out.height_reason = .AbsoluteDualInset;
        out.child_height_basis = tp_nonNegative(bh - vert_bp);
    } else if (gh := grid_fixed_row_height) {
        // CSS Grid §11: item in a fixed-size grid row track has a definite height.
        const bh = tp_maxF32(gh, vert_bp);
        out.height_definite = true;
        out.definite_height_px = bh;
        out.height_reason = .GridFixedTrack;
        out.child_height_basis = tp_nonNegative(bh - vert_bp);
    } else if (parent_display.isFlexContainer()
        && !parent_flex_is_column
        && parent_flex_is_nowrap
        && !node.style.out_of_flow
        && parent_state.hasChildHeightBasis())
    {
        // CSS Flexbox §9.8: single-line row flex container with definite cross size
        // makes a stretched flex item's cross-axis height definite when margins are non-auto.
        const eff_align = if (align_self == .Auto) parent_align_items else align_self;
        const stretches: bool = eff_align == .Stretch || eff_align == .Auto;
        const auto_vert_margin: bool = margin_top.kind == .Auto || margin_bottom.kind == .Auto;
        if (stretches && !auto_vert_margin) {
            const cb_h = parent_state.child_height_basis.?;
            const cb_w = parent_state.child_width_basis ?? cb_h;
            const mt_px = tp_resolveDimValuePx(margin_top, cb_w) ?? 0.0;
            const mb_px = tp_resolveDimValuePx(margin_bottom, cb_w) ?? 0.0;
            const bh = tp_maxF32(cb_h - mt_px - mb_px, vert_bp);
            out.height_definite = true;
            out.definite_height_px = bh;
            out.height_reason = .FlexStretchedItem;
            out.flex_stretched_height = true;
            out.child_height_basis = tp_nonNegative(bh - vert_bp);
        }
    }

    // --- 3. Aspect-Ratio Cross-Axis Definiteness Transfer (CSS Sizing 4 §6.1) ---
    if (ratio := node.style.preferred_aspect_ratio) {
        if (out.hasDefiniteWidth() && !out.hasDefiniteHeight()) {
            if (tr_h := transferThroughAspectRatio(out.definite_width_px.?, ratio, true, box_sizing, horiz_bp, vert_bp)) {
                out.height_definite = true;
                out.definite_height_px = tr_h;
                out.height_reason = .AspectRatioTransfer;
                out.child_height_basis = tp_nonNegative(tr_h - vert_bp);
            }
        } else if (out.hasDefiniteHeight() && !out.hasDefiniteWidth()) {
            if (tr_w := transferThroughAspectRatio(out.definite_height_px.?, ratio, false, box_sizing, horiz_bp, vert_bp)) {
                out.width_definite = true;
                out.definite_width_px = tr_w;
                out.width_reason = .AspectRatioTransfer;
                out.child_width_basis = tp_nonNegative(tr_w - horiz_bp);
            }
        }
    }

    // --- 4. Size Containment Override (intrinsic.rs::resolve_size_contained_layout) ---
    if (out.contain_block_size && !out.hasDefiniteHeight()) {
        out.height_definite = true;
        out.definite_height_px = vert_bp;
        out.height_reason = .SizeContainment;
        out.child_height_basis = 0.0;
    }
    if (out.contain_inline_size && !out.hasDefiniteWidth()) {
        out.width_definite = true;
        out.definite_width_px = horiz_bp;
        out.width_reason = .SizeContainment;
        out.child_width_basis = 0.0;
    }

    return out;
}

/// Measures a text run's min-content and max-content widths in CSS pixels.
/// - `min_content`: width of the longest unbreakable word/grapheme cluster
///   (unless `white-space: nowrap` or `pre`, in which case min_content == max_content).
/// - `max_content`: width of the longest explicit line split on `\n`.
fn tp_effectiveTabSize(style: *const ParleyTextStyle): f32 {
    if (style.tab_size_is_length) return -style.tab_size;
    if (style.tab_size > 0.0) return style.tab_size;
    return 8.0;
}

fn tp_measureTextIntrinsicWidths(
    text: []const u8,
    parley_style: *const ParleyTextStyle,
    white_space: stylo.WhiteSpaceKind,
): IntrinsicSizePair {
    if (text.len == 0) {
        return IntrinsicSizePair.zero();
    }
    const no_wrap: bool = white_space == .NoWrap || white_space == .Pre;
    const preserve_newlines: bool = white_space == .Pre || white_space == .PreWrap || white_space == .PreLine;

    let max_line_w: f32 = 0.0;
    let max_word_w: f32 = 0.0;

    let line_start: usize = 0;
    let i: usize = 0;
    while (i <= text.len) : (i += 1) {
        const at_end: bool = i == text.len;
        const is_nl: bool = !at_end && preserve_newlines && text[i] == '\n';
        if (at_end || is_nl) {
            const line = text[line_start..i];
            if (line.len > 0) {
                const eff_tab = tp_effectiveTabSize(parley_style);
                const lw = measureTextSliceWidth(line, parley_style, 0.0, eff_tab, parley_style.is_monospace);
                if (lw > max_line_w) {
                    max_line_w = lw;
                }
                if (no_wrap) {
                    if (lw > max_word_w) {
                        max_word_w = lw;
                    }
                } else {
                    // Scan whitespace-delimited words within the line for min-content.
                    let w_start: usize = 0;
                    let j: usize = 0;
                    while (j <= line.len) : (j += 1) {
                        const w_end: bool = j == line.len || tp_isAsciiSpace(line[j]);
                        if (w_end) {
                            if (j > w_start) {
                                const word_w = measureTextSliceWidth(line[w_start..j], parley_style, 0.0, eff_tab, parley_style.is_monospace);
                                if (word_w > max_word_w) {
                                    max_word_w = word_w;
                                }
                            }
                            w_start = j + 1;
                        }
                    }
                }
            }
            line_start = i + 1;
        }
    }

    if (no_wrap) {
        return IntrinsicSizePair.fromPair(max_line_w, max_line_w);
    }
    return IntrinsicSizePair.fromPair(max_word_w, max_line_w);
}

/// Measures a replaced element's intrinsic width pair (`<img>`, `<video>`, `<canvas>`,
/// `<svg>`, `<input>`, `<button>`, `<select>`, `<textarea>`, `<iframe>`).
fn tp_measureReplacedIntrinsicWidths(
    node: *const BoxNode,
    available_height: f32?,
): IntrinsicSizePair {
    let base_w: f32 = TP_DEFAULT_REPLACED_WIDTH;
    let base_h: f32 = TP_DEFAULT_REPLACED_HEIGHT;

    const tag = node.tag_name;
    if (tp_eqlIgnoreCaseAscii(tag, "hr")) {
        return IntrinsicSizePair.zero();
    } else if (tp_eqlIgnoreCaseAscii(tag, "input")) {
        base_w = 153.0;
        base_h = 21.0;
    } else if (tp_eqlIgnoreCaseAscii(tag, "button")) {
        const text_w = if (node.text_slice.len > 0)
            measureTextSliceWidth(node.text_slice, &node.style.parley_style, 0.0, tp_effectiveTabSize(&node.style.parley_style), node.style.parley_style.is_monospace)
        else
            0.0;
        base_w = tp_maxF32(text_w + 12.0, 24.0);
        base_h = tp_maxF32(node.style.line_height + 4.0, 21.0);
    } else if (tp_eqlIgnoreCaseAscii(tag, "select")) {
        base_w = 120.0;
        base_h = 21.0;
    } else if (tp_eqlIgnoreCaseAscii(tag, "textarea")) {
        base_w = 180.0;
        base_h = 40.0;
    } else if (tp_eqlIgnoreCaseAscii(tag, "progress") || tp_eqlIgnoreCaseAscii(tag, "meter")) {
        base_w = 160.0;
        base_h = 16.0;
    } else if (tp_eqlIgnoreCaseAscii(tag, "audio")) {
        base_w = 300.0;
        base_h = 54.0;
    }

    if (ratio := node.style.preferred_aspect_ratio) {
        if (tp_isFinitePositive(ratio)) {
            if (ah := available_height) {
                if (tp_isFinitePositive(ah)) {
                    base_w = ah * ratio;
                }
            } else {
                base_w = base_h * ratio;
            }
        }
    }

    return IntrinsicSizePair.fixed(base_w);
}

/// Applies authored `width`, `min-width`, `max-width`, `box-sizing`, and border+padding
/// overhead to a box's inner content intrinsic width pair.
fn tp_applyBoxSizingAndWidthClamps(
    content_pair: IntrinsicSizePair,
    node: *const BoxNode,
    available_height: f32?,
): IntrinsicSizePair {
    const t_style = node.style.taffy_style;
    const is_border_box: bool = t_style.box_sizing == .BorderBox;

    // Extract definite border + padding horizontal overhead from Taffy style.
    const bp_l: f32 = (t_style.border.left.resolve(0.0) ?? 0.0) + (t_style.padding.left.resolve(0.0) ?? 0.0);
    const bp_r: f32 = (t_style.border.right.resolve(0.0) ?? 0.0) + (t_style.padding.right.resolve(0.0) ?? 0.0);
    const horiz_bp: f32 = tp_nonNegative(bp_l) + tp_nonNegative(bp_r);

    const bp_t: f32 = (t_style.border.top.resolve(0.0) ?? 0.0) + (t_style.padding.top.resolve(0.0) ?? 0.0);
    const bp_b: f32 = (t_style.border.bottom.resolve(0.0) ?? 0.0) + (t_style.padding.bottom.resolve(0.0) ?? 0.0);
    const vert_bp: f32 = tp_nonNegative(bp_t) + tp_nonNegative(bp_b);

    let border_pair = content_pair.addOverhead(horiz_bp);

    // Size containment (`contain: size` or `contain: inline-size`) suppresses child content contribution.
    if (node.style.containment.size || node.style.containment.inline_size) {
        border_pair = IntrinsicSizePair.fixed(horiz_bp);
    }

    // Explicit definite `width` overrides content intrinsic width.
    if (fixed_w := tp_taffyDimResolve(t_style.size.width, null)) {
        const bw = if (is_border_box) tp_maxF32(fixed_w, horiz_bp) else fixed_w + horiz_bp;
        border_pair = IntrinsicSizePair.fixed(bw);
    } else if (ratio := node.style.preferred_aspect_ratio) {
        // Aspect-ratio transfer from definite height or available_height.
        let known_h: f32? = tp_taffyDimResolve(t_style.size.height, available_height);
        if (known_h == null) {
            known_h = available_height;
        }
        if (kh := known_h) {
            const box_sizing_kind: stylo.BoxSizingKind = if (is_border_box) .BorderBox else .ContentBox;
            const kh_border = if (is_border_box) tp_maxF32(kh, vert_bp) else kh + vert_bp;
            if (tr_w := transferThroughAspectRatio(kh_border, ratio, false, box_sizing_kind, horiz_bp, vert_bp)) {
                border_pair = IntrinsicSizePair.fixed(tr_w);
            }
        }
    }

    // Apply `min-width` and `max-width` clamps in border-box coordinates.
    let min_bw: f32? = null;
    if (mn := tp_taffyDimResolve(t_style.min_size.width, null)) {
        min_bw = if (is_border_box) tp_maxF32(mn, horiz_bp) else mn + horiz_bp;
    }
    let max_bw: f32? = null;
    if (mx := tp_taffyDimResolve(t_style.max_size.width, null)) {
        max_bw = if (is_border_box) tp_maxF32(mx, horiz_bp) else mx + horiz_bp;
    }

    border_pair = border_pair.clampBounds(min_bw, max_bw);

    // Ensure border-box width is never smaller than border + padding.
    return IntrinsicSizePair.fromPair(
        tp_maxF32(border_pair.min_content, horiz_bp),
        tp_maxF32(border_pair.max_content, horiz_bp),
    );
}

/// Computes the margin-box intrinsic width contribution of a child box when participating
/// in a parent formatting context.
fn tp_childMarginContribution(
    child_border_pair: IntrinsicSizePair,
    child_node: *const BoxNode,
): IntrinsicSizePair {
    const t_style = child_node.style.taffy_style;
    const ml: f32 = t_style.margin.left.resolve(0.0) ?? 0.0;
    const mr: f32 = t_style.margin.right.resolve(0.0) ?? 0.0;
    const horiz_m: f32 = ml + mr;
    return IntrinsicSizePair.fromPair(
        tp_nonNegative(child_border_pair.min_content + horiz_m),
        tp_nonNegative(child_border_pair.max_content + horiz_m),
    );
}

/// Recursive implementation of `computeBoxIntrinsicWidths` with depth guard.
fn tp_computeBoxIntrinsicWidthsRec(
    allocator: std.mem.Allocator,
    box_tree: *const BoxTree,
    box_id: u32,
    available_height: f32?,
    depth: u32,
): IntrinsicSizePair {
    if (!box_tree.isValid(box_id) || depth >= TP_MAX_LAYOUT_DEPTH) {
        return IntrinsicSizePair.zero();
    }
    const node = &box_tree.nodes.items[@as(usize, box_id)];

    // 1. Leaf cases: Text, ListMarker, GeneratedContent, Replaced
    if (node.kind == .Text || node.kind == .GeneratedContent) {
        const text_pair = tp_measureTextIntrinsicWidths(
            node.text_slice,
            &node.style.parley_style,
            node.style.parley_style.white_space,
        );
        return tp_applyBoxSizingAndWidthClamps(text_pair, node, available_height);
    }
    if (node.kind == .ListMarker) {
        const marker_w = if (node.text_slice.len > 0)
            measureTextSliceWidth(node.text_slice, &node.style.parley_style, 0.0, tp_effectiveTabSize(&node.style.parley_style), node.style.parley_style.is_monospace)
        else
            node.style.font_size * 0.6;
        return tp_applyBoxSizingAndWidthClamps(IntrinsicSizePair.fixed(marker_w), node, available_height);
    }
    if (node.kind == .Replaced) {
        const rep_pair = tp_measureReplacedIntrinsicWidths(node, available_height);
        return tp_applyBoxSizingAndWidthClamps(rep_pair, node, available_height);
    }

    // 2. Size containment short-circuit (`intrinsic.rs::measure_size_contained_box`)
    if (node.style.containment.size || node.style.containment.inline_size) {
        return tp_applyBoxSizingAndWidthClamps(IntrinsicSizePair.zero(), node, available_height);
    }

    // 3. Container formatting-context-specific aggregation
    const display = node.style.display;
    const t_style = node.style.taffy_style;
    const col_gap: f32 = tp_nonNegative(t_style.gap.width.resolve(0.0) ?? 0.0);

    let content_pair = IntrinsicSizePair.zero();

    if (display.isFlexContainer()) {
        const is_col: bool = t_style.flex_direction == .Column || t_style.flex_direction == .ColumnReverse;
        const is_wrap: bool = t_style.flex_wrap != .NoWrap;
        let in_flow_count: u32 = 0;

        let child_id = node.first_child;
        while (child_id != NULL_BOX_ID) {
            const c_node = &box_tree.nodes.items[@as(usize, child_id)];
            if (!c_node.style.out_of_flow) {
                const c_border = tp_computeBoxIntrinsicWidthsRec(allocator, box_tree, child_id, available_height, depth + 1);
                const c_margin = tp_childMarginContribution(c_border, c_node);
                if (is_col) {
                    content_pair = content_pair.maxWith(c_margin);
                } else if (is_wrap) {
                    content_pair = content_pair.wrapSumWith(c_margin);
                } else {
                    content_pair = content_pair.sumWith(c_margin);
                }
                in_flow_count += 1;
            }
            child_id = c_node.next_sibling;
        }
        if (!is_col && in_flow_count > 1 && col_gap > 0.0) {
            const total_gap: f32 = col_gap * @as(f32, @floatFromInt(in_flow_count - 1));
            if (is_wrap) {
                content_pair.max_content += total_gap;
            } else {
                content_pair.min_content += total_gap;
                content_pair.max_content += total_gap;
            }
        }
    } else if (display.isGridContainer()) {
        // Grid intrinsic width: aggregate explicit column tracks or item contributions per column.
        const explicit_cols: usize = t_style.grid_template_columns.len;
        if (explicit_cols > 0) {
            let col_mins = allocator.alloc(f32, explicit_cols) catch null;
            let col_maxs = allocator.alloc(f32, explicit_cols) catch null;
            if (col_mins != null && col_maxs != null) {
                let mins = col_mins.?;
                let maxs = col_maxs.?;
                defer allocator.free(mins);
                defer allocator.free(maxs);

                let ci: usize = 0;
                while (ci < explicit_cols) : (ci += 1) {
                    mins[ci] = 0.0;
                    maxs[ci] = 0.0;
                }

                let item_idx: usize = 0;
                let child_id = node.first_child;
                while (child_id != NULL_BOX_ID) {
                    const c_node = &box_tree.nodes.items[@as(usize, child_id)];
                    if (!c_node.style.out_of_flow) {
                        const c_border = tp_computeBoxIntrinsicWidthsRec(allocator, box_tree, child_id, available_height, depth + 1);
                        const c_margin = tp_childMarginContribution(c_border, c_node);
                        const col = item_idx % explicit_cols;
                        if (c_margin.min_content > mins[col]) {
                            mins[col] = c_margin.min_content;
                        }
                        if (c_margin.max_content > maxs[col]) {
                            maxs[col] = c_margin.max_content;
                        }
                        item_idx += 1;
                    }
                    child_id = c_node.next_sibling;
                }

                let sum_min: f32 = 0.0;
                let sum_max: f32 = 0.0;
                let k: usize = 0;
                while (k < explicit_cols) : (k += 1) {
                    sum_min += mins[k];
                    sum_max += maxs[k];
                }
                if (explicit_cols > 1 && col_gap > 0.0) {
                    const total_gap: f32 = col_gap * @as(f32, @floatFromInt(explicit_cols - 1));
                    sum_min += total_gap;
                    sum_max += total_gap;
                }
                content_pair = IntrinsicSizePair.fromPair(sum_min, sum_max);
            } else {
                if (m := col_mins) {
                    allocator.free(m);
                }
                if (x := col_maxs) {
                    allocator.free(x);
                }
            }
        } else {
            // Implicit single-column grid fallback
            let child_id = node.first_child;
            while (child_id != NULL_BOX_ID) {
                const c_node = &box_tree.nodes.items[@as(usize, child_id)];
                if (!c_node.style.out_of_flow) {
                    const c_border = tp_computeBoxIntrinsicWidthsRec(allocator, box_tree, child_id, available_height, depth + 1);
                    const c_margin = tp_childMarginContribution(c_border, c_node);
                    content_pair = content_pair.maxWith(c_margin);
                }
                child_id = c_node.next_sibling;
            }
        }
    } else if (node.establishes_ifc || display == .Inline || node.kind == .AnonymousInline) {
        // Inline formatting context: inline-level siblings flow side-by-side and wrap at soft breaks.
        let run_pair = IntrinsicSizePair.zero();
        let child_id = node.first_child;
        while (child_id != NULL_BOX_ID) {
            const c_node = &box_tree.nodes.items[@as(usize, child_id)];
            if (!c_node.style.out_of_flow) {
                const c_border = tp_computeBoxIntrinsicWidthsRec(allocator, box_tree, child_id, available_height, depth + 1);
                const c_margin = tp_childMarginContribution(c_border, c_node);
                if (c_node.isInlineInFlow()) {
                    run_pair = run_pair.wrapSumWith(c_margin);
                } else {
                    content_pair = content_pair.maxWith(run_pair);
                    run_pair = IntrinsicSizePair.zero();
                    content_pair = content_pair.maxWith(c_margin);
                }
            }
            child_id = c_node.next_sibling;
        }
        content_pair = content_pair.maxWith(run_pair);
    } else {
        // Standard Block / FlowRoot / ListItem / Table container: stack block children, wrap inline runs.
        let run_pair = IntrinsicSizePair.zero();
        let child_id = node.first_child;
        while (child_id != NULL_BOX_ID) {
            const c_node = &box_tree.nodes.items[@as(usize, child_id)];
            if (!c_node.style.out_of_flow) {
                const c_border = tp_computeBoxIntrinsicWidthsRec(allocator, box_tree, child_id, available_height, depth + 1);
                const c_margin = tp_childMarginContribution(c_border, c_node);
                if (c_node.isInlineInFlow()) {
                    run_pair = run_pair.wrapSumWith(c_margin);
                } else {
                    content_pair = content_pair.maxWith(run_pair);
                    run_pair = IntrinsicSizePair.zero();
                    content_pair = content_pair.maxWith(c_margin);
                }
            }
            child_id = c_node.next_sibling;
        }
        content_pair = content_pair.maxWith(run_pair);
    }

    return tp_applyBoxSizingAndWidthClamps(content_pair, node, available_height);
}

/// Computes the CSS intrinsic width pair `{ min_content, max_content }` in border-box CSS pixels
/// for `box_id` inside `box_tree`.
/// Handles Block, Flex, Grid, Inline, Replaced, Text, ListMarker, and size-contained boxes,
/// respecting `box-sizing: border-box` vs `content-box`, `min-width`/`max-width` clamping,
/// `aspect-ratio` transfer, and `fit-content(limit)` via `IntrinsicSizePair.fitContent(limit)`.
pub fn computeBoxIntrinsicWidths(
    allocator: std.mem.Allocator,
    box_tree: *const BoxTree,
    box_id: u32,
    available_height: f32?,
): IntrinsicSizePair {
    return tp_computeBoxIntrinsicWidthsRec(allocator, box_tree, box_id, available_height, 0);
}

/// Computes the CSS `fit-content(available_width)` border-box width for an atomic inline
/// (`inline-block`, `inline-flex`, `inline-grid`, `inline-table`, `inline-list-item`)
/// or out-of-flow shrink-to-fit box (1:1 port of `intrinsic.rs::measure_fit_content_width`
/// and `compute_atomic_inline_layout`).
pub fn computeAtomicInlineFitWidth(
    allocator: std.mem.Allocator,
    box_tree: *const BoxTree,
    box_id: u32,
    available_width: f32,
    available_height: f32?,
    horizontal_margin: f32,
): f32 {
    if (!box_tree.isValid(box_id)) {
        return 0.0;
    }
    const node = &box_tree.nodes.items[@as(usize, box_id)];
    const pair = computeBoxIntrinsicWidths(allocator, box_tree, box_id, available_height);
    const limit = tp_nonNegative(available_width - horizontal_margin);

    // If the box has a definite authored width, honor it directly.
    if (fixed_w := tp_taffyDimResolve(node.style.taffy_style.size.width, null)) {
        const bp_l = (node.style.taffy_style.border.left.resolve(0.0) ?? 0.0)
            + (node.style.taffy_style.padding.left.resolve(0.0) ?? 0.0);
        const bp_r = (node.style.taffy_style.border.right.resolve(0.0) ?? 0.0)
            + (node.style.taffy_style.padding.right.resolve(0.0) ?? 0.0);
        const horiz_bp = tp_nonNegative(bp_l) + tp_nonNegative(bp_r);
        if (node.style.taffy_style.box_sizing == .BorderBox) {
            return tp_maxF32(fixed_w, horiz_bp);
        }
        return tp_nonNegative(fixed_w) + horiz_bp;
    }
    return pair.fitContent(limit);
}

/// Estimates the intrinsic block height of a box given a resolved border-box width
/// (used for positioned shrink-to-fit height and aspect-ratio fallbacks).
pub fn computeBoxIntrinsicHeight(
    box_tree: *const BoxTree,
    box_id: u32,
    known_width: f32,
    depth: u32,
): f32 {
    if (!box_tree.isValid(box_id) || depth >= TP_MAX_LAYOUT_DEPTH) {
        return 0.0;
    }
    const node = &box_tree.nodes.items[@as(usize, box_id)];
    const t_style = node.style.taffy_style;
    const is_border_box = t_style.box_sizing == .BorderBox;

    const bp_t = (t_style.border.top.resolve(0.0) ?? 0.0) + (t_style.padding.top.resolve(0.0) ?? 0.0);
    const bp_b = (t_style.border.bottom.resolve(0.0) ?? 0.0) + (t_style.padding.bottom.resolve(0.0) ?? 0.0);
    const vert_bp = tp_nonNegative(bp_t) + tp_nonNegative(bp_b);

    const bp_l = (t_style.border.left.resolve(0.0) ?? 0.0) + (t_style.padding.left.resolve(0.0) ?? 0.0);
    const bp_r = (t_style.border.right.resolve(0.0) ?? 0.0) + (t_style.padding.right.resolve(0.0) ?? 0.0);
    const horiz_bp = tp_nonNegative(bp_l) + tp_nonNegative(bp_r);

    // Explicit definite height wins.
    if (fixed_h := tp_taffyDimResolve(t_style.size.height, null)) {
        return if (is_border_box) tp_maxF32(fixed_h, vert_bp) else tp_nonNegative(fixed_h) + vert_bp;
    }

    // Size containment collapses intrinsic content height to border + padding.
    if (node.style.containment.size) {
        return vert_bp;
    }

    // Aspect ratio transfer from known width.
    if (ratio := node.style.preferred_aspect_ratio) {
        if (tp_isFinitePositive(ratio) && tp_isFinitePositive(known_width)) {
            const bs: stylo.BoxSizingKind = if (is_border_box) .BorderBox else .ContentBox;
            if (tr_h := transferThroughAspectRatio(known_width, ratio, true, bs, horiz_bp, vert_bp)) {
                return tr_h;
            }
        }
    }

    const inner_w = tp_nonNegative(known_width - horiz_bp);

    if (node.kind == .Text || node.kind == .GeneratedContent) {
        const line_h = tp_maxF32(node.style.line_height, node.style.font_size * 1.2);
        if (node.text_slice.len == 0) {
            return vert_bp;
        }
        const single_w = measureTextSliceWidth(node.text_slice, &node.style.parley_style, 0.0, tp_effectiveTabSize(&node.style.parley_style), node.style.parley_style.is_monospace);
        if (inner_w <= 0.0 || single_w <= inner_w) {
            return line_h + vert_bp;
        }
        const lines_f = @ceil(single_w / inner_w);
        return tp_maxF32(lines_f, 1.0) * line_h + vert_bp;
    }
    if (node.kind == .ListMarker) {
        return tp_maxF32(node.style.line_height, node.style.font_size * 1.2) + vert_bp;
    }
    if (node.kind == .Replaced) {
        let rep_h: f32 = TP_DEFAULT_REPLACED_HEIGHT;
        if (tp_eqlIgnoreCaseAscii(node.tag_name, "hr")) {
            rep_h = 2.0;
        } else if (tp_eqlIgnoreCaseAscii(node.tag_name, "input") || tp_eqlIgnoreCaseAscii(node.tag_name, "select")) {
            rep_h = 21.0;
        } else if (tp_eqlIgnoreCaseAscii(node.tag_name, "button")) {
            rep_h = tp_maxF32(node.style.line_height + 4.0, 21.0);
        } else if (tp_eqlIgnoreCaseAscii(node.tag_name, "textarea")) {
            rep_h = 40.0;
        }
        return rep_h + vert_bp;
    }

    // Aggregate children height.
    let total_h: f32 = 0.0;
    let max_h: f32 = 0.0;
    const is_row_flex: bool = node.style.display.isFlexContainer()
        && (t_style.flex_direction == .Row || t_style.flex_direction == .RowReverse);
    const row_gap: f32 = tp_nonNegative(t_style.gap.height.resolve(0.0) ?? 0.0);
    let in_flow_count: u32 = 0;

    let child_id = node.first_child;
    while (child_id != NULL_BOX_ID) {
        const c_node = &box_tree.nodes.items[@as(usize, child_id)];
        if (!c_node.style.out_of_flow) {
            const ch = computeBoxIntrinsicHeight(box_tree, child_id, inner_w, depth + 1);
            const mt = c_node.style.taffy_style.margin.top.resolve(0.0) ?? 0.0;
            const mb = c_node.style.taffy_style.margin.bottom.resolve(0.0) ?? 0.0;
            const outer_h = tp_nonNegative(ch + mt + mb);
            if (is_row_flex) {
                if (outer_h > max_h) {
                    max_h = outer_h;
                }
            } else {
                total_h += outer_h;
            }
            in_flow_count += 1;
        }
        child_id = c_node.next_sibling;
    }

    let content_h = if (is_row_flex) max_h else total_h;
    if (!is_row_flex && in_flow_count > 1 && row_gap > 0.0) {
        content_h += row_gap * @as(f32, @floatFromInt(in_flow_count - 1));
    }

    let result_h = content_h + vert_bp;
    if (mx := tp_taffyDimResolve(t_style.max_size.height, null)) {
        const mx_b = if (is_border_box) tp_maxF32(mx, vert_bp) else mx + vert_bp;
        if (result_h > mx_b) {
            result_h = mx_b;
        }
    }
    if (mn := tp_taffyDimResolve(t_style.min_size.height, null)) {
        const mn_b = if (is_border_box) tp_maxF32(mn, vert_bp) else mn + vert_bp;
        if (result_h < mn_b) {
            result_h = mn_b;
        }
    }
    return tp_maxF32(result_h, vert_bp);
}

// ============================================================================
// Section 3: CSS Grid Template Areas, Named Lines & Implicit Track Bridging
//            (1:1 port of grid.rs + CSS Grid Level 1 §7.3 / §8 / §11)
// ============================================================================

/// Rectangular named grid area parsed from CSS `grid-template-areas`.
/// Line indices are 1-based CSS grid lines (`[row_start, row_end)` and `[col_start, col_end)`),
/// so a single cell at row 0, col 0 has `row_start = 1, row_end = 2, col_start = 1, col_end = 2`.
pub struct GridTemplateAreaRect {
    name: []const u8 = "",
    row_start: u16 = 1,
    row_end: u16 = 2,
    col_start: u16 = 1,
    col_end: u16 = 2,

    fn rowSpan(): u16 {
        return if (_.row_end > _.row_start) _.row_end - _.row_start else 1;
    }

    fn colSpan(): u16 {
        return if (_.col_end > _.col_start) _.col_end - _.col_start else 1;
    }
}

/// Single named grid line binding associating a CSS custom ident with a 1-based grid line index.
pub struct GridNamedLineEntry {
    name: []const u8 = "",
    line_index: u16 = 1,
}

/// Complete validated result of parsing a CSS `grid-template-areas` declaration,
/// including all rectangular named areas and synthesized `<area>-start`/`<area>-end`
/// implicit named lines on both axes.
pub struct ParsedGridTemplateAreas {
    areas: std.ArrayListUnmanaged(GridTemplateAreaRect) = std.ArrayListUnmanaged(GridTemplateAreaRect).empty,
    row_line_names: std.ArrayListUnmanaged(GridNamedLineEntry) = std.ArrayListUnmanaged(GridNamedLineEntry).empty,
    col_line_names: std.ArrayListUnmanaged(GridNamedLineEntry) = std.ArrayListUnmanaged(GridNamedLineEntry).empty,
    owned_strings: std.ArrayListUnmanaged([]u8) = std.ArrayListUnmanaged([]u8).empty,
    row_count: u16 = 0,
    col_count: u16 = 0,
    valid: bool = true,
    error_reason: PassDiagnosticKind? = null,

    fn deinit(*_, allocator: std.mem.Allocator) {
        let i: usize = 0;
        while (i < _.owned_strings.items.len) : (i += 1) {
            allocator.free(_.owned_strings.items[i]);
        }
        _.owned_strings.deinit(allocator);
        _.areas.deinit(allocator);
        _.row_line_names.deinit(allocator);
        _.col_line_names.deinit(allocator);
    }

    fn findArea(name: []const u8): GridTemplateAreaRect? {
        let i: usize = 0;
        while (i < _.areas.items.len) : (i += 1) {
            if (tp_eqlBytes(_.areas.items[i].name, name)) {
                return _.areas.items[i];
            }
        }
        return null;
    }

    fn findRowLine(name: []const u8, occurrence: u16): u16? {
        let seen: u16 = 0;
        let i: usize = 0;
        while (i < _.row_line_names.items.len) : (i += 1) {
            if (tp_eqlBytes(_.row_line_names.items[i].name, name)) {
                seen += 1;
                if (seen == occurrence) {
                    return _.row_line_names.items[i].line_index;
                }
            }
        }
        return null;
    }

    fn findColLine(name: []const u8, occurrence: u16): u16? {
        let seen: u16 = 0;
        let i: usize = 0;
        while (i < _.col_line_names.items.len) : (i += 1) {
            if (tp_eqlBytes(_.col_line_names.items[i].name, name)) {
                seen += 1;
                if (seen == occurrence) {
                    return _.col_line_names.items[i].line_index;
                }
            }
        }
        return null;
    }
}

/// Returns true if a grid-template-areas cell token is a CSS null cell token (one or more `.`).
fn tp_isNullGridCellToken(tok: []const u8): bool {
    if (tok.len == 0) {
        return false;
    }
    let i: usize = 0;
    while (i < tok.len) : (i += 1) {
        if (tok[i] != '.') {
            return false;
        }
    }
    return true;
}

/// Returns true if `ch` is a valid CSS name-code-point for a `grid-template-areas` ident token.
fn tp_isGridAreaIdentChar(ch: u8): bool {
    if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) {
        return true;
    }
    if (ch == '-' || ch == '_' || ch >= 0x80) {
        return true;
    }
    return false;
}

/// Helper to allocate `<name><suffix>` into `out.owned_strings` and return a stable slice.
fn tp_allocSuffixedLineName(
    allocator: std.mem.Allocator,
    out: *ParsedGridTemplateAreas,
    base: []const u8,
    suffix: []const u8,
): ([]const u8)! {
    const total_len = base.len + suffix.len;
    let buf = allocator.alloc(u8, total_len)?;
    errdefer allocator.free(buf);
    let i: usize = 0;
    while (i < base.len) : (i += 1) {
        buf[i] = base[i];
    }
    let j: usize = 0;
    while (j < suffix.len) : (j += 1) {
        buf[base.len + j] = suffix[j];
    }
    out.owned_strings.append(allocator, buf)?;
    return buf;
}

/// Internal per-area bounding tracker used while scanning the parsed area matrix.
struct GridAreaAccumulator {
    name: []const u8 = "",
    min_row: u16 = 0,
    max_row: u16 = 0,
    min_col: u16 = 0,
    max_col: u16 = 0,
    cell_count: u32 = 0,
}

/// Parses a CSS `grid-template-areas` declaration string such as:
///   `"header header" "nav main" "footer footer"`
///
/// Implements CSS Grid Layout Module Level 1 §7.3:
/// - Extracts all quoted row strings (`"..."` or `'...'`).
/// - Tokenizes each row into cell identifiers and null cell tokens (`.` / `...`).
/// - Validates that all rows have identical non-zero column counts.
/// - Validates that every named area forms a single contiguous non-broken rectangle
///   (bounding box area == observed cell count, and no foreign cell lies inside the rect).
/// - Synthesizes `<area>-start` and `<area>-end` implicit named grid lines for both
///   rows and columns.
pub fn parseGridTemplateAreas(
    allocator: std.mem.Allocator,
    raw: []const u8,
): ParsedGridTemplateAreas! {
    let result = ParsedGridTemplateAreas{};
    errdefer result.deinit(allocator);

    const trimmed = tp_trimAscii(raw);
    if (trimmed.len == 0 || tp_eqlIgnoreCaseAscii(trimmed, "none")) {
        return result;
    }

    // Flat matrix of cell tokens stored row-major.
    let cells = std.ArrayListUnmanaged([]const u8).empty;
    defer cells.deinit(allocator);

    let row_count: u16 = 0;
    let expected_cols: u16 = 0;
    let pos: usize = 0;

    while (pos < trimmed.len) {
        while (pos < trimmed.len && tp_isAsciiSpace(trimmed[pos])) : (pos += 1) {}
        if (pos >= trimmed.len) {
            break;
        }
        const quote = trimmed[pos];
        if (quote != '"' && quote != '\'') {
            result.valid = false;
            result.error_reason = .InvalidGridTemplateAreas;
            return result;
        }
        pos += 1;
        const str_start = pos;
        while (pos < trimmed.len && trimmed[pos] != quote) : (pos += 1) {}
        if (pos >= trimmed.len) {
            // Unterminated quoted row string.
            result.valid = false;
            result.error_reason = .InvalidGridTemplateAreas;
            return result;
        }
        const row_str = trimmed[str_start..pos];
        pos += 1; // skip closing quote

        // Tokenize row_str into whitespace-separated cell tokens (handling `.` sequences).
        let row_cols: u16 = 0;
        let rpos: usize = 0;
        while (rpos < row_str.len) {
            while (rpos < row_str.len && tp_isAsciiSpace(row_str[rpos])) : (rpos += 1) {}
            if (rpos >= row_str.len) {
                break;
            }
            const tok_start = rpos;
            if (row_str[rpos] == '.') {
                while (rpos < row_str.len && row_str[rpos] == '.') : (rpos += 1) {}
            } else if (tp_isGridAreaIdentChar(row_str[rpos])) {
                while (rpos < row_str.len && tp_isGridAreaIdentChar(row_str[rpos])) : (rpos += 1) {}
            } else {
                // Trash token invalidates the entire declaration per CSS Grid §7.3.
                result.valid = false;
                result.error_reason = .InvalidGridTemplateAreas;
                return result;
            }
            const tok = row_str[tok_start..rpos];
            cells.append(allocator, tok)?;
            row_cols += 1;
        }

        if (row_cols == 0) {
            result.valid = false;
            result.error_reason = .InvalidGridTemplateAreas;
            return result;
        }
        if (row_count == 0) {
            expected_cols = row_cols;
        } else if (row_cols != expected_cols) {
            result.valid = false;
            result.error_reason = .GridAreaColumnMismatch;
            return result;
        }
        row_count += 1;
    }

    if (row_count == 0 || expected_cols == 0) {
        result.valid = false;
        result.error_reason = .InvalidGridTemplateAreas;
        return result;
    }

    // Aggregate bounding box & cell count for each unique non-null area name.
    let accs = std.ArrayListUnmanaged(GridAreaAccumulator).empty;
    defer accs.deinit(allocator);

    let r: u16 = 0;
    while (r < row_count) : (r += 1) {
        let c: u16 = 0;
        while (c < expected_cols) : (c += 1) {
            const cell_idx: usize = @as(usize, r) * @as(usize, expected_cols) + @as(usize, c);
            const tok = cells.items[cell_idx];
            if (tp_isNullGridCellToken(tok)) {
                continue;
            }
            let found_idx: usize? = null;
            let ai: usize = 0;
            while (ai < accs.items.len) : (ai += 1) {
                if (tp_eqlBytes(accs.items[ai].name, tok)) {
                    found_idx = ai;
                    break;
                }
            }
            if (fi := found_idx) {
                let acc = *accs.items[fi];
                if (r < acc.min_row) {
                    acc.min_row = r;
                }
                if (r > acc.max_row) {
                    acc.max_row = r;
                }
                if (c < acc.min_col) {
                    acc.min_col = c;
                }
                if (c > acc.max_col) {
                    acc.max_col = c;
                }
                acc.cell_count += 1;
            } else {
                accs.append(allocator, GridAreaAccumulator{
                    name: tok,
                    min_row: r,
                    max_row: r,
                    min_col: c,
                    max_col: c,
                    cell_count: 1,
                })?;
            }
        }
    }

    // Validate rectangular contiguity for every named area:
    // 1) cell_count == (max_row - min_row + 1) * (max_col - min_col + 1)
    // 2) every cell within [min_row..=max_row] x [min_col..=max_col] equals `acc.name`
    let vi: usize = 0;
    while (vi < accs.items.len) : (vi += 1) {
        const acc = accs.items[vi];
        const expected_h: u32 = @as(u32, acc.max_row - acc.min_row + 1);
        const expected_w: u32 = @as(u32, acc.max_col - acc.min_col + 1);
        if (acc.cell_count != expected_h * expected_w) {
            result.valid = false;
            result.error_reason = .NonRectangularGridArea;
            return result;
        }
        let cr: u16 = acc.min_row;
        while (cr <= acc.max_row) : (cr += 1) {
            let cc: u16 = acc.min_col;
            while (cc <= acc.max_col) : (cc += 1) {
                const idx = @as(usize, cr) * @as(usize, expected_cols) + @as(usize, cc);
                if (!tp_eqlBytes(cells.items[idx], acc.name)) {
                    result.valid = false;
                    result.error_reason = .NonRectangularGridArea;
                    return result;
                }
            }
        }
    }

    // Populate validated areas (1-based line numbers) and synthesize `<area>-start`/`<area>-end` lines.
    result.row_count = row_count;
    result.col_count = expected_cols;

    let oi: usize = 0;
    while (oi < accs.items.len) : (oi += 1) {
        const acc = accs.items[oi];
        const row_start: u16 = acc.min_row + 1;
        const row_end: u16 = acc.max_row + 2;
        const col_start: u16 = acc.min_col + 1;
        const col_end: u16 = acc.max_col + 2;

        // Dupe area name so ParsedGridTemplateAreas owns its lifetime independently of `raw`.
        const owned_name = tp_allocSuffixedLineName(allocator, &result, acc.name, "")?;
        result.areas.append(allocator, GridTemplateAreaRect{
            name: owned_name,
            row_start: row_start,
            row_end: row_end,
            col_start: col_start,
            col_end: col_end,
        })?;

        const start_line_name = tp_allocSuffixedLineName(allocator, &result, acc.name, "-start")?;
        const end_line_name = tp_allocSuffixedLineName(allocator, &result, acc.name, "-end")?;

        result.row_line_names.append(allocator, GridNamedLineEntry{
            name: start_line_name,
            line_index: row_start,
        })?;
        result.row_line_names.append(allocator, GridNamedLineEntry{
            name: end_line_name,
            line_index: row_end,
        })?;
        result.col_line_names.append(allocator, GridNamedLineEntry{
            name: start_line_name,
            line_index: col_start,
        })?;
        result.col_line_names.append(allocator, GridNamedLineEntry{
            name: end_line_name,
            line_index: col_end,
        })?;
    }

    return result;
}

/// Classification of a single CSS `<grid-line>` placement value.
pub enum GridLinePlacementKind: u8 {
    Auto,
    Line,
    Span,
    NamedLine,
    NamedSpan,
}

/// Parsed representation of one side of `grid-column` / `grid-row` (`start` or `end`).
pub struct GridLineSpec {
    kind: GridLinePlacementKind = .Auto,
    line_num: i16 = 0,
    span_count: u16 = 1,
    ident: []const u8 = "",
}

/// Resolved grid item placement across both columns and rows in 1-based explicit/implicit line coordinates.
pub struct ResolvedGridPlacement {
    col_start: i16 = 0,
    col_end: i16 = 0,
    row_start: i16 = 0,
    row_end: i16 = 0,
    col_span: u16 = 1,
    row_span: u16 = 1,
    col_auto: bool = true,
    row_auto: bool = true,
    matched_area: []const u8 = "",

    /// Converts column placement into a `taffy.Line(taffy.GridPlacement)` pair.
    fn toTaffyColumnLine(): taffy.Line(taffy.GridPlacement) {
        let start_p = taffy.GridPlacement.auto_val;
        let end_p = taffy.GridPlacement.auto_val;
        if (!_.col_auto) {
            if (_.col_start != 0) {
                start_p = taffy.GridPlacement.line(_.col_start);
            }
            if (_.col_end != 0) {
                end_p = taffy.GridPlacement.line(_.col_end);
            } else if (_.col_span > 1) {
                end_p = taffy.GridPlacement.span(_.col_span);
            }
        } else if (_.col_span > 1) {
            start_p = taffy.GridPlacement.span(_.col_span);
        }
        const TLine = taffy.Line;
        const TPlace = taffy.GridPlacement;
        return TLine<TPlace>{ start: start_p, end: end_p };
    }

    /// Converts row placement into a `taffy.Line(taffy.GridPlacement)` pair.
    fn toTaffyRowLine(): taffy.Line(taffy.GridPlacement) {
        let start_p = taffy.GridPlacement.auto_val;
        let end_p = taffy.GridPlacement.auto_val;
        if (!_.row_auto) {
            if (_.row_start != 0) {
                start_p = taffy.GridPlacement.line(_.row_start);
            }
            if (_.row_end != 0) {
                end_p = taffy.GridPlacement.line(_.row_end);
            } else if (_.row_span > 1) {
                end_p = taffy.GridPlacement.span(_.row_span);
            }
        } else if (_.row_span > 1) {
            start_p = taffy.GridPlacement.span(_.row_span);
        }
        const TLine = taffy.Line;
        const TPlace = taffy.GridPlacement;
        return TLine<TPlace>{ start: start_p, end: end_p };
    }
}

/// Parses one CSS `<grid-line>` component (`auto`, `<integer>`, `span <integer>`,
/// `<custom-ident>`, `<integer> <custom-ident>`, `span <custom-ident>`, `span <integer> <custom-ident>`).
pub fn parseSingleGridLineSpec(raw: []const u8): GridLineSpec {
    const trimmed = tp_trimAscii(raw);
    if (trimmed.len == 0 || tp_eqlIgnoreCaseAscii(trimmed, "auto")) {
        return GridLineSpec{ kind: .Auto };
    }

    // Split into up to 3 whitespace-separated tokens.
    let tok0: []const u8 = "";
    let tok1: []const u8 = "";
    let tok2: []const u8 = "";
    let tok_count: u8 = 0;

    let pos: usize = 0;
    while (pos < trimmed.len && tok_count < 3) {
        while (pos < trimmed.len && tp_isAsciiSpace(trimmed[pos])) : (pos += 1) {}
        if (pos >= trimmed.len) {
            break;
        }
        const s = pos;
        while (pos < trimmed.len && !tp_isAsciiSpace(trimmed[pos])) : (pos += 1) {}
        const t = trimmed[s..pos];
        if (tok_count == 0) {
            tok0 = t;
        } else if (tok_count == 1) {
            tok1 = t;
        } else {
            tok2 = t;
        }
        tok_count += 1;
    }

    if (tok_count == 0) {
        return GridLineSpec{ kind: .Auto };
    }

    // Handle `span ...` forms.
    if (tp_eqlIgnoreCaseAscii(tok0, "span")) {
        if (tok_count == 1) {
            return GridLineSpec{ kind: .Auto };
        }
        if (n := tp_parseI32Strict(tok1)) {
            if (n > 0) {
                const sc: u16 = @as(u16, @intCast(if (n > 32767) 32767 else n));
                if (tok_count == 3) {
                    return GridLineSpec{ kind: .NamedSpan, span_count: sc, ident: tok2 };
                }
                return GridLineSpec{ kind: .Span, span_count: sc };
            }
            return GridLineSpec{ kind: .Auto };
        }
        // `span <ident>` or `span <ident> <int>`
        let sc: u16 = 1;
        if (tok_count == 3) {
            if (n2 := tp_parseI32Strict(tok2)) {
                if (n2 > 0) {
                    sc = @as(u16, @intCast(if (n2 > 32767) 32767 else n2));
                }
            }
        }
        return GridLineSpec{ kind: .NamedSpan, span_count: sc, ident: tok1 };
    }

    // Handle integer line number (`<int>` or `<int> <ident>`).
    if (num := tp_parseI32Strict(tok0)) {
        if (num == 0) {
            return GridLineSpec{ kind: .Auto };
        }
        const clamped_num: i16 = @as(i16, @intCast(if (num > 32767) 32767 else if (num < -32767) -32767 else num));
        if (tok_count >= 2 && !tp_eqlIgnoreCaseAscii(tok1, "span")) {
            return GridLineSpec{ kind: .NamedLine, line_num: clamped_num, ident: tok1 };
        }
        return GridLineSpec{ kind: .Line, line_num: clamped_num };
    }

    // Handle `<ident>` or `<ident> <int>` or `<ident> span`.
    if (tok_count >= 2) {
        if (tp_eqlIgnoreCaseAscii(tok1, "span")) {
            return GridLineSpec{ kind: .NamedSpan, span_count: 1, ident: tok0 };
        }
        if (num := tp_parseI32Strict(tok1)) {
            if (num != 0) {
                const clamped_num: i16 = @as(i16, @intCast(if (num > 32767) 32767 else if (num < -32767) -32767 else num));
                return GridLineSpec{ kind: .NamedLine, line_num: clamped_num, ident: tok0 };
            }
        }
    }
    return GridLineSpec{ kind: .NamedLine, line_num: 1, ident: tok0 };
}

/// Normalizes a positive or negative CSS grid line index against `explicit_tracks`
/// (line `-1` maps to `explicit_tracks + 1`).
fn tp_normalizeGridLineIndex(raw_line: i16, explicit_tracks: u16): i16 {
    if (raw_line > 0) {
        return raw_line;
    }
    if (raw_line < 0) {
        const total_lines: i32 = @as(i32, explicit_tracks) + 1;
        const resolved: i32 = total_lines + 1 + @as(i32, raw_line);
        if (resolved < 1) {
            return 1;
        }
        return @as(i16, @intCast(resolved));
    }
    return 0;
}

/// Resolves a named line against `areas` (checking exact area name, `<area>-start`, `<area>-end`).
fn tp_resolveNamedGridLine(
    ident: []const u8,
    is_col: bool,
    is_end: bool,
    areas: []const GridTemplateAreaRect,
): i16? {
    if (ident.len == 0) {
        return null;
    }
    let i: usize = 0;
    while (i < areas.len) : (i += 1) {
        const a = areas[i];
        if (tp_eqlBytes(a.name, ident)) {
            if (is_col) {
                return @as(i16, @intCast(if (is_end) a.col_end else a.col_start));
            }
            return @as(i16, @intCast(if (is_end) a.row_end else a.row_start));
        }
        // Check `<area>-start` and `<area>-end`
        if (ident.len == a.name.len + 6 && tp_eqlBytes(ident[0..a.name.len], a.name) && tp_hasSuffixBytes(ident, "-start")) {
            return @as(i16, @intCast(if (is_col) a.col_start else a.row_start));
        }
        if (ident.len == a.name.len + 4 && tp_eqlBytes(ident[0..a.name.len], a.name) && tp_hasSuffixBytes(ident, "-end")) {
            return @as(i16, @intCast(if (is_col) a.col_end else a.row_end));
        }
    }
    return null;
}

/// Internal axis pair result for `resolveGridItemPlacement`.
struct AxisPlacementResolved {
    start: i16 = 0,
    end: i16 = 0,
    span: u16 = 1,
    is_auto: bool = true,
}

/// Resolves one axis shorthand (`start / end` or single `<grid-line>`).
fn tp_resolveSingleAxisPlacement(
    raw: []const u8,
    is_col: bool,
    areas: []const GridTemplateAreaRect,
    explicit_tracks: u16,
): AxisPlacementResolved {
    const trimmed = tp_trimAscii(raw);
    if (trimmed.len == 0 || tp_eqlIgnoreCaseAscii(trimmed, "auto")) {
        return AxisPlacementResolved{ is_auto: true, span: 1 };
    }

    // Split on `/` if present.
    let slash_pos: usize? = null;
    let i: usize = 0;
    while (i < trimmed.len) : (i += 1) {
        if (trimmed[i] == '/') {
            slash_pos = i;
            break;
        }
    }

    let start_spec = GridLineSpec{};
    let end_spec = GridLineSpec{};
    if (sp := slash_pos) {
        start_spec = parseSingleGridLineSpec(trimmed[0..sp]);
        end_spec = parseSingleGridLineSpec(trimmed[sp + 1..]);
    } else {
        start_spec = parseSingleGridLineSpec(trimmed);
        // CSS Grid §8.3: if `grid-column: <custom-ident>` has no `/`, end defaults to same ident.
        if (start_spec.kind == .NamedLine) {
            end_spec = GridLineSpec{ kind: .NamedLine, line_num: start_spec.line_num, ident: start_spec.ident };
        }
    }

    let start_line: i16 = 0;
    let end_line: i16 = 0;
    let span: u16 = 1;

    // Resolve start spec.
    switch (start_spec.kind) {
        .Line => {
            start_line = tp_normalizeGridLineIndex(start_spec.line_num, explicit_tracks);
        },
        .NamedLine => {
            if (nl := tp_resolveNamedGridLine(start_spec.ident, is_col, false, areas)) {
                start_line = nl;
            }
        },
        .Span, .NamedSpan => {
            span = if (start_spec.span_count > 0) start_spec.span_count else 1;
        },
        .Auto => {},
    }

    // Resolve end spec.
    switch (end_spec.kind) {
        .Line => {
            end_line = tp_normalizeGridLineIndex(end_spec.line_num, explicit_tracks);
        },
        .NamedLine => {
            if (nl := tp_resolveNamedGridLine(end_spec.ident, is_col, true, areas)) {
                end_line = nl;
            }
        },
        .Span, .NamedSpan => {
            span = if (end_spec.span_count > 0) end_spec.span_count else 1;
        },
        .Auto => {},
    }

    // Combine start & end per CSS Grid §8.3 conflict resolution rules.
    if (start_line != 0 && end_line != 0) {
        if (start_line > end_line) {
            const tmp = start_line;
            start_line = end_line;
            end_line = tmp;
        } else if (start_line == end_line) {
            end_line = start_line + 1;
        }
        span = @as(u16, @intCast(end_line - start_line));
        return AxisPlacementResolved{
            start: start_line,
            end: end_line,
            span: span,
            is_auto: false,
        };
    }
    if (start_line != 0) {
        end_line = start_line + @as(i16, @intCast(span));
        return AxisPlacementResolved{
            start: start_line,
            end: end_line,
            span: span,
            is_auto: false,
        };
    }
    if (end_line != 0) {
        const computed_start = end_line - @as(i16, @intCast(span));
        start_line = if (computed_start < 1) 1 else computed_start;
        if (end_line <= start_line) {
            end_line = start_line + 1;
        }
        span = @as(u16, @intCast(end_line - start_line));
        return AxisPlacementResolved{
            start: start_line,
            end: end_line,
            span: span,
            is_auto: false,
        };
    }
    return AxisPlacementResolved{
        start: 0,
        end: 0,
        span: span,
        is_auto: true,
    };
}

/// Resolves a CSS Grid item's column and row placement given raw `grid-column` / `grid-row`
/// (or a named `grid-area` in `item_col_raw`), parsed template `areas`, and explicit track counts.
/// Supports:
/// - Named `grid-area` lookup (`"header"`, `"main"`, etc.)
/// - Explicit line numbers (`"1 / 3"`, `"-3 / -1"`)
/// - `span N` (`"span 2"`, `"2 / span 3"`, `"span 2 / 4"`)
/// - Named lines (`"header-start / header-end"`)
/// - `auto`
pub fn resolveGridItemPlacement(
    item_col_raw: []const u8,
    item_row_raw: []const u8,
    areas: []const GridTemplateAreaRect,
    explicit_cols: u16,
    explicit_rows: u16,
): ResolvedGridPlacement {
    const col_trim = tp_trimAscii(item_col_raw);
    const row_trim = tp_trimAscii(item_row_raw);

    // Fast path: named `grid-area` shorthand when `item_row_raw` is empty and `item_col_raw`
    // matches a named area in `areas`.
    if (row_trim.len == 0 && col_trim.len > 0) {
        let i: usize = 0;
        while (i < areas.len) : (i += 1) {
            if (tp_eqlBytes(areas[i].name, col_trim)) {
                const a = areas[i];
                return ResolvedGridPlacement{
                    col_start: @as(i16, @intCast(a.col_start)),
                    col_end: @as(i16, @intCast(a.col_end)),
                    row_start: @as(i16, @intCast(a.row_start)),
                    row_end: @as(i16, @intCast(a.row_end)),
                    col_span: a.colSpan(),
                    row_span: a.rowSpan(),
                    col_auto: false,
                    row_auto: false,
                    matched_area: a.name,
                };
            }
        }
    }

    const col_res = tp_resolveSingleAxisPlacement(col_trim, true, areas, explicit_cols);
    const row_res = tp_resolveSingleAxisPlacement(row_trim, false, areas, explicit_rows);

    return ResolvedGridPlacement{
        col_start: col_res.start,
        col_end: col_res.end,
        row_start: row_res.start,
        row_end: row_res.end,
        col_span: col_res.span,
        row_span: row_res.span,
        col_auto: col_res.is_auto,
        row_auto: row_res.is_auto,
        matched_area: "",
    };
}

/// Resolves the 1-to-4 slash-separated CSS `grid-area` shorthand:
///   `row-start / col-start / row-end / col-end` (CSS Grid §8.4).
pub fn resolveGridAreaShorthand(
    area_raw: []const u8,
    areas: []const GridTemplateAreaRect,
    explicit_cols: u16,
    explicit_rows: u16,
): ResolvedGridPlacement {
    const trimmed = tp_trimAscii(area_raw);
    if (trimmed.len == 0 || tp_eqlIgnoreCaseAscii(trimmed, "auto")) {
        return ResolvedGridPlacement{};
    }

    // Split on up to 4 `/` segments.
    let parts: [4][]const u8 = ["", "", "", ""];
    let count: usize = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i <= trimmed.len && count < 4) : (i += 1) {
        if (i == trimmed.len || trimmed[i] == '/') {
            parts[count] = tp_trimAscii(trimmed[start..i]);
            count += 1;
            start = i + 1;
        }
    }

    if (count == 1) {
        // Single token: check named area first, otherwise apply to row-start/col-start.
        return resolveGridItemPlacement(parts[0], "", areas, explicit_cols, explicit_rows);
    }

    // Build combined `row_start / row_end` and `col_start / col_end` strings in stack buffers.
    let row_buf: [128]u8 = [@as(u8, 0); 128];
    let col_buf: [128]u8 = [@as(u8, 0); 128];
    let rlen: usize = 0;
    let clen: usize = 0;

    // row-start = parts[0], row-end = parts[2] (if present)
    const rs = parts[0];
    if (rs.len < 60) {
        let k: usize = 0;
        while (k < rs.len) : (k += 1) {
            row_buf[rlen] = rs[k];
            rlen += 1;
        }
    }
    if (count >= 3 && parts[2].len > 0 && rlen + 3 + parts[2].len < 128) {
        row_buf[rlen] = ' ';
        row_buf[rlen + 1] = '/';
        row_buf[rlen + 2] = ' ';
        rlen += 3;
        let k: usize = 0;
        while (k < parts[2].len) : (k += 1) {
            row_buf[rlen] = parts[2][k];
            rlen += 1;
        }
    }

    // col-start = parts[1], col-end = parts[3] (if present)
    const cs = parts[1];
    if (cs.len < 60) {
        let k: usize = 0;
        while (k < cs.len) : (k += 1) {
            col_buf[clen] = cs[k];
            clen += 1;
        }
    }
    if (count >= 4 && parts[3].len > 0 && clen + 3 + parts[3].len < 128) {
        col_buf[clen] = ' ';
        col_buf[clen + 1] = '/';
        col_buf[clen + 2] = ' ';
        clen += 3;
        let k: usize = 0;
        while (k < parts[3].len) : (k += 1) {
            col_buf[clen] = parts[3][k];
            clen += 1;
        }
    }

    return resolveGridItemPlacement(
        col_buf[0..clen],
        row_buf[0..rlen],
        areas,
        explicit_cols,
        explicit_rows,
    );
}

/// Blink performs Grid sizing in a 26.6 fixed-point `LayoutUnit`.
/// Truncates finite non-negative used track sizes at this ownership boundary before
/// they become observable through CSSOM (`grid.rs::to_blink_layout_unit`).
pub fn toBlinkLayoutUnit(value: f32): f32? {
    if (!std.math.isFinite(value) || value < 0.0) {
        return null;
    }
    const v64: f64 = @floatCast(value);
    const scale64: f64 = @floatCast(TP_SUBPIXELS_PER_CSS_PIXEL);
    const max_i32_f64: f64 = 2147483647.0;
    let scaled: f64 = @trunc(v64 * scale64);
    if (scaled > max_i32_f64) {
        scaled = max_i32_f64;
    }
    const raw_f32: f32 = @floatCast(scaled);
    return raw_f32 / TP_SUBPIXELS_PER_CSS_PIXEL;
}

/// Resolved CSS Grid track list for one axis (rows or columns),
/// 1:1 port of `grid.rs::LayoutResolvedGridTrackList`.
pub struct ResolvedGridTrackList {
    negative_implicit_track_count: u16 = 0,
    explicit_track_count: u16 = 0,
    positive_implicit_track_count: u16 = 0,
    used_track_sizes: std.ArrayListUnmanaged(f32) = std.ArrayListUnmanaged(f32).empty,
    explicit_line_names: std.ArrayListUnmanaged(GridNamedLineEntry) = std.ArrayListUnmanaged(GridNamedLineEntry).empty,

    fn deinit(*_, allocator: std.mem.Allocator) {
        _.used_track_sizes.deinit(allocator);
        _.explicit_line_names.deinit(allocator);
    }

    fn totalTrackCount(): u32 {
        return @as(u32, _.negative_implicit_track_count)
            + @as(u32, _.explicit_track_count)
            + @as(u32, _.positive_implicit_track_count);
    }
}

/// Paired resolved rows and columns for a CSS Grid container (`grid.rs::LayoutResolvedGridTracks`).
pub struct ResolvedGridTracks {
    rows: ResolvedGridTrackList = ResolvedGridTrackList{},
    columns: ResolvedGridTrackList = ResolvedGridTrackList{},

    fn deinit(*_, allocator: std.mem.Allocator) {
        _.rows.deinit(allocator);
        _.columns.deinit(allocator);
    }
}

/// Expands and merges explicit grid line names from template components and named areas,
/// ensuring area-expanded explicit tracks extend the line-name table without altering
/// auto-repeat counts (`grid.rs::expanded_line_names`).
pub fn expandGridLineNames(
    allocator: std.mem.Allocator,
    template_names: []const taffy.NamedGridLine,
    area_names: []const GridNamedLineEntry,
    explicit_track_count: u16,
): (std.ArrayListUnmanaged(GridNamedLineEntry))! {
    let out = std.ArrayListUnmanaged(GridNamedLineEntry).empty;
    errdefer out.deinit(allocator);

    const max_line: u16 = explicit_track_count + 1;

    let i: usize = 0;
    while (i < template_names.len) : (i += 1) {
        const entry = template_names[i];
        const line_idx: u16 = if (entry.line_index > 0) @as(u16, @intCast(entry.line_index)) else 1;
        if (line_idx <= max_line && entry.name.len > 0) {
            out.append(allocator, GridNamedLineEntry{
                name: entry.name,
                line_index: line_idx,
            })?;
        }
    }

    let j: usize = 0;
    while (j < area_names.len) : (j += 1) {
        const a_entry = area_names[j];
        if (a_entry.line_index <= max_line && a_entry.name.len > 0) {
            out.append(allocator, a_entry)?;
        }
    }

    return out;
}

/// Auto-placement cursor state for CSS Grid Level 1 §8.5 (row/column, sparse/dense).
pub struct GridAutoPlacementCursor {
    row: u16 = 1,
    col: u16 = 1,
    explicit_cols: u16 = 1,
    explicit_rows: u16 = 1,
    max_col_used: u16 = 1,
    max_row_used: u16 = 1,
    column_major: bool = false,
    dense: bool = false,
}

/// Occupied cell rectangle stored during grid auto-placement.
struct GridOccupiedRect {
    row_start: u16 = 1,
    row_end: u16 = 2,
    col_start: u16 = 1,
    col_end: u16 = 2,
}

fn tp_gridRectsOverlap(a: GridOccupiedRect, b: GridOccupiedRect): bool {
    if (a.col_end <= b.col_start || b.col_end <= a.col_start) {
        return false;
    }
    if (a.row_end <= b.row_start || b.row_end <= a.row_start) {
        return false;
    }
    return true;
}

fn tp_gridSlotFree(occupied: []const GridOccupiedRect, candidate: GridOccupiedRect): bool {
    let i: usize = 0;
    while (i < occupied.len) : (i += 1) {
        if (tp_gridRectsOverlap(occupied[i], candidate)) {
            return false;
        }
    }
    return true;
}

/// Result of running CSS Grid auto-placement over all in-flow items of a grid container,
/// reporting the final explicit + implicit track counts on both axes.
pub struct GridAutoPlacementResult {
    placements: std.ArrayListUnmanaged(ResolvedGridPlacement) = std.ArrayListUnmanaged(ResolvedGridPlacement).empty,
    total_cols: u16 = 0,
    total_rows: u16 = 0,
    implicit_cols_added: u16 = 0,
    implicit_rows_added: u16 = 0,

    fn deinit(*_, allocator: std.mem.Allocator) {
        _.placements.deinit(allocator);
    }
}

/// Places definite, single-axis-definite, and fully-auto grid items according to CSS Grid §8.5,
/// computing implicit track expansion when items overflow the explicit grid.
pub fn placeImplicitGridItems(
    allocator: std.mem.Allocator,
    initial_placements: []const ResolvedGridPlacement,
    explicit_cols: u16,
    explicit_rows: u16,
    auto_flow: stylo.GridAutoFlowKind,
): GridAutoPlacementResult! {
    let res = GridAutoPlacementResult{};
    errdefer res.deinit(allocator);

    const eff_cols: u16 = if (explicit_cols > 0) explicit_cols else 1;
    const eff_rows: u16 = if (explicit_rows > 0) explicit_rows else 1;

    let cursor = GridAutoPlacementCursor{
        row: 1,
        col: 1,
        explicit_cols: eff_cols,
        explicit_rows: eff_rows,
        max_col_used: eff_cols,
        max_row_used: eff_rows,
        column_major: auto_flow == .Column || auto_flow == .ColumnDense,
        dense: auto_flow == .RowDense || auto_flow == .ColumnDense,
    };

    let occupied = std.ArrayListUnmanaged(GridOccupiedRect).empty;
    defer occupied.deinit(allocator);

    // Copy initial placements into output buffer.
    let i: usize = 0;
    while (i < initial_placements.len) : (i += 1) {
        res.placements.append(allocator, initial_placements[i])?;
    }

    // Pass 1: Lock items with definite positions on both axes.
    let p1: usize = 0;
    while (p1 < res.placements.items.len) : (p1 += 1) {
        const item = res.placements.items[p1];
        if (!item.col_auto && !item.row_auto && item.col_start > 0 && item.row_start > 0) {
            const cs: u16 = @as(u16, @intCast(item.col_start));
            const ce: u16 = if (item.col_end > item.col_start) @as(u16, @intCast(item.col_end)) else cs + item.col_span;
            const rs: u16 = @as(u16, @intCast(item.row_start));
            const re: u16 = if (item.row_end > item.row_start) @as(u16, @intCast(item.row_end)) else rs + item.row_span;
            occupied.append(allocator, GridOccupiedRect{
                row_start: rs,
                row_end: re,
                col_start: cs,
                col_end: ce,
            })?;
            if (ce - 1 > cursor.max_col_used) {
                cursor.max_col_used = ce - 1;
            }
            if (re - 1 > cursor.max_row_used) {
                cursor.max_row_used = re - 1;
            }
        }
    }

    // Pass 2: Place remaining items using sparse/dense cursor scan.
    let p2: usize = 0;
    while (p2 < res.placements.items.len) : (p2 += 1) {
        let item = *res.placements.items[p2];
        if (!item.col_auto && !item.row_auto) {
            continue;
        }
        const cspan: u16 = if (item.col_span > 0) item.col_span else 1;
        const rspan: u16 = if (item.row_span > 0) item.row_span else 1;

        if (!cursor.column_major) {
            // Row-major placement.
            let scan_r: u16 = if (cursor.dense) 1 else cursor.row;
            let scan_c: u16 = if (cursor.dense) 1 else cursor.col;
            if (!item.row_auto && item.row_start > 0) {
                scan_r = @as(u16, @intCast(item.row_start));
                scan_c = 1;
            }
            let guard: u32 = 0;
            while (guard < 4096) : (guard += 1) {
                if (!item.col_auto && item.col_start > 0) {
                    scan_c = @as(u16, @intCast(item.col_start));
                } else if (scan_c + cspan - 1 > cursor.max_col_used && scan_c > 1) {
                    scan_c = 1;
                    scan_r += 1;
                }
                const cand = GridOccupiedRect{
                    row_start: scan_r,
                    row_end: scan_r + rspan,
                    col_start: scan_c,
                    col_end: scan_c + cspan,
                };
                if (tp_gridSlotFree(occupied.items, cand)) {
                    occupied.append(allocator, cand)?;
                    item.col_start = @as(i16, @intCast(cand.col_start));
                    item.col_end = @as(i16, @intCast(cand.col_end));
                    item.row_start = @as(i16, @intCast(cand.row_start));
                    item.row_end = @as(i16, @intCast(cand.row_end));
                    item.col_auto = false;
                    item.row_auto = false;
                    if (cand.col_end - 1 > cursor.max_col_used) {
                        cursor.max_col_used = cand.col_end - 1;
                    }
                    if (cand.row_end - 1 > cursor.max_row_used) {
                        cursor.max_row_used = cand.row_end - 1;
                    }
                    if (!cursor.dense) {
                        cursor.row = cand.row_start;
                        cursor.col = cand.col_end;
                    }
                    break;
                }
                if (!item.col_auto) {
                    scan_r += 1;
                } else {
                    scan_c += 1;
                }
            }
        } else {
            // Column-major placement.
            let scan_c: u16 = if (cursor.dense) 1 else cursor.col;
            let scan_r: u16 = if (cursor.dense) 1 else cursor.row;
            if (!item.col_auto && item.col_start > 0) {
                scan_c = @as(u16, @intCast(item.col_start));
                scan_r = 1;
            }
            let guard: u32 = 0;
            while (guard < 4096) : (guard += 1) {
                if (!item.row_auto && item.row_start > 0) {
                    scan_r = @as(u16, @intCast(item.row_start));
                } else if (scan_r + rspan - 1 > cursor.max_row_used && scan_r > 1) {
                    scan_r = 1;
                    scan_c += 1;
                }
                const cand = GridOccupiedRect{
                    row_start: scan_r,
                    row_end: scan_r + rspan,
                    col_start: scan_c,
                    col_end: scan_c + cspan,
                };
                if (tp_gridSlotFree(occupied.items, cand)) {
                    occupied.append(allocator, cand)?;
                    item.col_start = @as(i16, @intCast(cand.col_start));
                    item.col_end = @as(i16, @intCast(cand.col_end));
                    item.row_start = @as(i16, @intCast(cand.row_start));
                    item.row_end = @as(i16, @intCast(cand.row_end));
                    item.col_auto = false;
                    item.row_auto = false;
                    if (cand.col_end - 1 > cursor.max_col_used) {
                        cursor.max_col_used = cand.col_end - 1;
                    }
                    if (cand.row_end - 1 > cursor.max_row_used) {
                        cursor.max_row_used = cand.row_end - 1;
                    }
                    if (!cursor.dense) {
                        cursor.col = cand.col_start;
                        cursor.row = cand.row_end;
                    }
                    break;
                }
                if (!item.row_auto) {
                    scan_c += 1;
                } else {
                    scan_r += 1;
                }
            }
        }
    }

    res.total_cols = cursor.max_col_used;
    res.total_rows = cursor.max_row_used;
    res.implicit_cols_added = if (cursor.max_col_used > explicit_cols) cursor.max_col_used - explicit_cols else 0;
    res.implicit_rows_added = if (cursor.max_row_used > explicit_rows) cursor.max_row_used - explicit_rows else 0;
    return res;
}

/// Arena storing heap-owned Taffy grid track and named-line slices for the duration of a layout pass.
pub struct OwnedGridTrackArena {
    track_slices: std.ArrayListUnmanaged([]taffy.TrackSizingFunction) = std.ArrayListUnmanaged([]taffy.TrackSizingFunction).empty,
    line_slices: std.ArrayListUnmanaged([]taffy.NamedGridLine) = std.ArrayListUnmanaged([]taffy.NamedGridLine).empty,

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
    }

    fn dupeTracks(*_, allocator: std.mem.Allocator, src: []const taffy.TrackSizingFunction): ([]const taffy.TrackSizingFunction)! {
        const dup = allocator.dupe(taffy.TrackSizingFunction, src)?;
        errdefer allocator.free(dup);
        _.track_slices.append(allocator, dup)?;
        return dup;
    }

    fn dupeLines(*_, allocator: std.mem.Allocator, src: []const taffy.NamedGridLine): ([]const taffy.NamedGridLine)! {
        const dup = allocator.dupe(taffy.NamedGridLine, src)?;
        errdefer allocator.free(dup);
        _.line_slices.append(allocator, dup)?;
        return dup;
    }
}

/// Fallback single-track parser for whitespace-delimited track strings (`auto`, `min-content`,
/// `max-content`, `Nfr`, `Npx`, `N%`).
fn tp_parseFallbackSingleTrack(tok: []const u8): taffy.TrackSizingFunction? {
    const t = tp_trimAscii(tok);
    if (t.len == 0) {
        return null;
    }
    if (tp_eqlIgnoreCaseAscii(t, "auto")) {
        return taffy.TrackSizingFunction.auto();
    }
    if (tp_eqlIgnoreCaseAscii(t, "min-content")) {
        return taffy.TrackSizingFunction.minContent();
    }
    if (tp_eqlIgnoreCaseAscii(t, "max-content")) {
        return taffy.TrackSizingFunction.maxContent();
    }
    if (t.len > 2 && tp_eqlIgnoreCaseAscii(t[t.len - 2..], "fr")) {
        if (v := tp_parseF32Simple(t[0..t.len - 2])) {
            return taffy.TrackSizingFunction.fr(tp_nonNegative(v));
        }
    }
    if (t.len > 2 && tp_eqlIgnoreCaseAscii(t[t.len - 2..], "px")) {
        if (v := tp_parseF32Simple(t[0..t.len - 2])) {
            return taffy.TrackSizingFunction.length(tp_nonNegative(v));
        }
    }
    if (t.len > 1 && t[t.len - 1] == '%') {
        if (v := tp_parseF32Simple(t[0..t.len - 1])) {
            return taffy.TrackSizingFunction.percent(tp_nonNegative(v) / 100.0);
        }
    }
    return null;
}

/// Injects `grid-template-columns`, `grid-template-rows`, and optional parsed `grid-template-areas`
/// into a `taffy.Style`, expanding explicit track arrays when areas define more rows/columns
/// than the authored track list.
pub fn injectGridTracksAndAreas(
    allocator: std.mem.Allocator,
    arena_tracks: *OwnedGridTrackArena,
    style: *taffy.Style,
    cv: *const stylo.ComputedValues,
    areas_opt: (*const ParsedGridTemplateAreas)?,
)! {
    // 1. Parse grid-template-columns
    const cols_raw = tp_trimAscii(cv.grid_extra.grid_template_columns_raw);
    if (cols_raw.len > 0 && !tp_eqlIgnoreCaseAscii(cols_raw, "none")) {
        const parsed_cols = taffy.parseGridTemplateTracks(cols_raw) catch null;
        if (pc := parsed_cols) {
            if (pc.track_len > 0) {
                style.grid_template_columns = arena_tracks.dupeTracks(allocator, pc.tracks[0..pc.track_len])?;
            }
            if (pc.line_name_len > 0) {
                style.grid_template_column_names = arena_tracks.dupeLines(allocator, pc.line_names[0..pc.line_name_len])?;
            }
        } else {
            let tmp = std.ArrayListUnmanaged(taffy.TrackSizingFunction).empty;
            defer tmp.deinit(allocator);
            let pos: usize = 0;
            while (pos < cols_raw.len) {
                while (pos < cols_raw.len && tp_isAsciiSpace(cols_raw[pos])) : (pos += 1) {}
                const s = pos;
                while (pos < cols_raw.len && !tp_isAsciiSpace(cols_raw[pos])) : (pos += 1) {}
                if (pos > s) {
                    if (tr := tp_parseFallbackSingleTrack(cols_raw[s..pos])) {
                        tmp.append(allocator, tr)?;
                    }
                }
            }
            if (tmp.items.len > 0) {
                style.grid_template_columns = arena_tracks.dupeTracks(allocator, tmp.items)?;
            }
        }
    }

    // 2. Parse grid-template-rows
    const rows_raw = tp_trimAscii(cv.grid_extra.grid_template_rows_raw);
    if (rows_raw.len > 0 && !tp_eqlIgnoreCaseAscii(rows_raw, "none")) {
        const parsed_rows = taffy.parseGridTemplateTracks(rows_raw) catch null;
        if (pr := parsed_rows) {
            if (pr.track_len > 0) {
                style.grid_template_rows = arena_tracks.dupeTracks(allocator, pr.tracks[0..pr.track_len])?;
            }
            if (pr.line_name_len > 0) {
                style.grid_template_row_names = arena_tracks.dupeLines(allocator, pr.line_names[0..pr.line_name_len])?;
            }
        } else {
            let tmp = std.ArrayListUnmanaged(taffy.TrackSizingFunction).empty;
            defer tmp.deinit(allocator);
            let pos: usize = 0;
            while (pos < rows_raw.len) {
                while (pos < rows_raw.len && tp_isAsciiSpace(rows_raw[pos])) : (pos += 1) {}
                const s = pos;
                while (pos < rows_raw.len && !tp_isAsciiSpace(rows_raw[pos])) : (pos += 1) {}
                if (pos > s) {
                    if (tr := tp_parseFallbackSingleTrack(rows_raw[s..pos])) {
                        tmp.append(allocator, tr)?;
                    }
                }
            }
            if (tmp.items.len > 0) {
                style.grid_template_rows = arena_tracks.dupeTracks(allocator, tmp.items)?;
            }
        }
    }

    // 3. Extend explicit tracks if `grid-template-areas` defines more columns/rows than authored tracks.
    if (areas := areas_opt) {
        if (areas.valid) {
            const area_cols: usize = @as(usize, areas.col_count);
            if (area_cols > style.grid_template_columns.len) {
                let ext = std.ArrayListUnmanaged(taffy.TrackSizingFunction).empty;
                defer ext.deinit(allocator);
                ext.appendSlice(allocator, style.grid_template_columns)?;
                while (ext.items.len < area_cols) {
                    ext.append(allocator, taffy.TrackSizingFunction.auto())?;
                }
                style.grid_template_columns = arena_tracks.dupeTracks(allocator, ext.items)?;
            }

            const area_rows: usize = @as(usize, areas.row_count);
            if (area_rows > style.grid_template_rows.len) {
                let ext = std.ArrayListUnmanaged(taffy.TrackSizingFunction).empty;
                defer ext.deinit(allocator);
                ext.appendSlice(allocator, style.grid_template_rows)?;
                while (ext.items.len < area_rows) {
                    ext.append(allocator, taffy.TrackSizingFunction.auto())?;
                }
                style.grid_template_rows = arena_tracks.dupeTracks(allocator, ext.items)?;
            }
        }
    }
}

// ============================================================================
// Section 4: Positioned Scope Containing-Block Graph & Static Position Capture
//            (1:1 port of taffy_tree.rs + positioned_scope.rs + pass.rs)
// ============================================================================

/// Source of the hypothetical normal-flow static position for an out-of-flow box
/// (mirrors `taffy_tree.rs::PositionedStaticSource`).
pub enum PositionedStaticKind: u8 {
    /// Block formatting context static position from preceding in-flow siblings / parent content origin.
    BlockFlow,
    /// Flex container static position computed via `justify-content` + `align-self`/`align-items`
    /// (`taffy_tree.rs::flex_static_position`).
    FlexContainer,
    /// Grid container static position from containing grid area or content box origin.
    GridContainer,
    /// Inline formatting context placeholder position captured during inline shaping
    /// (`taffy_tree.rs::finish_inline_positioned_layout`).
    InlinePlaceholder,
    /// Fixed-position box anchored to the initial containing block (viewport).
    FixedViewport,
}

/// One node in the `PositionedScopeGraph`, recording an `absolute` or `fixed` positioned box,
/// its resolved CSS containing block ancestor, its captured normal-flow static position,
/// scope reusability flags, and final solved geometry.
pub struct PositionedScopeNode {
    box_id: u32 = NULL_BOX_ID,
    lbox_id: u32 = NULL_BOX,
    dom_node: u32 = NULL_NODE,
    /// Containing block `BoxTree` node ID (`NULL_BOX_ID` means Initial Containing Block / viewport).
    containing_block_box_id: u32 = NULL_BOX_ID,
    /// Containing block `MoliLayoutTree` node ID (`NULL_BOX` means viewport).
    containing_block_lbox_id: u32 = NULL_BOX,
    /// Original normal-flow formatting parent in `BoxTree` where static position is captured.
    layout_parent_box_id: u32 = NULL_BOX_ID,
    position_kind: LayoutPosition = .Absolute,
    static_kind: PositionedStaticKind = .BlockFlow,
    /// Static position X in containing-block coordinates (CSS px).
    static_x: f32 = 0.0,
    /// Static position Y in containing-block coordinates (CSS px).
    static_y: f32 = 0.0,
    static_h_edge: HorizontalStaticEdge = .Left,
    static_v_edge: VerticalStaticEdge = .Top,
    /// Resolved containing-block rectangle in viewport coordinates.
    cb_rect: LayoutRect = LayoutRect{},
    /// Solved border-box rectangle in viewport coordinates.
    solved_rect: LayoutRect = LayoutRect{},
    /// Solved margins from `solveAbsolutePositionedBox`.
    resolved_margin: EdgeSizes = EdgeSizes{},
    /// Whether this positioned box qualifies for isolated subtree reuse (`positioned_scope.rs`).
    reusable_scope: bool = false,
    has_auto_inset: bool = true,
    has_independent_size: bool = false,
    is_inline_level: bool = false,
    /// Tree-order index for deterministic ancestor-before-descendant solving.
    order_index: u32 = 0,
    solved: bool = false,
}

/// Arena-backed graph of all `position: absolute` and `position: fixed` boxes in a layout pass.
/// Records containing-block ownership, normal-flow static positions, and subtree reuse eligibility.
pub struct PositionedScopeGraph {
    nodes: std.ArrayListUnmanaged(PositionedScopeNode) = std.ArrayListUnmanaged(PositionedScopeNode).empty,
    /// Sparse mapping `box_id -> index + 1` in `nodes` (`0` = not a positioned scope node).
    box_to_scope_plus1: std.ArrayListUnmanaged(u32) = std.ArrayListUnmanaged(u32).empty,
    viewport_rect: LayoutRect = LayoutRect{},
    allocator: std.mem.Allocator,

    static fn init(allocator: std.mem.Allocator, viewport_w: f32, viewport_h: f32): PositionedScopeGraph {
        return PositionedScopeGraph{
            nodes: std.ArrayListUnmanaged(PositionedScopeNode).empty,
            box_to_scope_plus1: std.ArrayListUnmanaged(u32).empty,
            viewport_rect: LayoutRect{
                x: 0.0,
                y: 0.0,
                width: tp_nonNegative(viewport_w),
                height: tp_nonNegative(viewport_h),
                visible: true,
            },
            allocator: allocator,
        };
    }

    fn deinit(*_) {
        _.nodes.deinit(_.allocator);
        _.box_to_scope_plus1.deinit(_.allocator);
    }

    fn clear(*_) {
        _.nodes.clearRetainingCapacity();
        _.box_to_scope_plus1.clearRetainingCapacity();
    }

    fn count(): usize {
        return _.nodes.items.len;
    }

    fn ensureCapacityForBoxCount(*_, box_count: usize)! {
        while (_.box_to_scope_plus1.items.len < box_count) {
            _.box_to_scope_plus1.append(_.allocator, 0)?;
        }
    }

    fn registerNode(*_, entry: PositionedScopeNode): usize! {
        const idx: usize = _.nodes.items.len;
        _.nodes.append(_.allocator, entry)?;
        const b_idx: usize = @as(usize, entry.box_id);
        while (_.box_to_scope_plus1.items.len <= b_idx) {
            _.box_to_scope_plus1.append(_.allocator, 0)?;
        }
        _.box_to_scope_plus1.items[b_idx] = @as(u32, @intCast(idx + 1));
        return idx;
    }

    fn findIndexForBox(box_id: u32): usize? {
        const b_idx: usize = @as(usize, box_id);
        if (b_idx >= _.box_to_scope_plus1.items.len) {
            return null;
        }
        const tag = _.box_to_scope_plus1.items[b_idx];
        if (tag == 0) {
            return null;
        }
        return @as(usize, tag - 1);
    }

    fn getForBox(box_id: u32): PositionedScopeNode? {
        if (idx := _.findIndexForBox(box_id)) {
            if (idx < _.nodes.items.len) {
                return _.nodes.items[idx];
            }
        }
        return null;
    }

    fn countChildrenOfContainingBlock(cb_box_id: u32): u32 {
        let total: u32 = 0;
        let i: usize = 0;
        while (i < _.nodes.items.len) : (i += 1) {
            if (_.nodes.items[i].containing_block_box_id == cb_box_id) {
                total += 1;
            }
        }
        return total;
    }
}

/// Walks up `box_tree` from `start_box_id` to find the nearest ancestor establishing
/// a containing block for `position: absolute` descendants
/// (1:1 port of `taffy_tree.rs::nearest_positioned_ancestor`).
pub fn nearestPositionedAncestor(
    box_tree: *const BoxTree,
    start_box_id: u32,
): u32 {
    let cur: u32 = start_box_id;
    let guard: u32 = 0;
    while (cur != NULL_BOX_ID && box_tree.isValid(cur) && guard < TP_MAX_LAYOUT_DEPTH) : (guard += 1) {
        const node = &box_tree.nodes.items[@as(usize, cur)];
        const is_doc_elem: bool = cur == box_tree.root;
        const is_css_box: bool = node.style.isCssBox();
        const containment_eligible: bool = node.style.isEligibleForPaintOrLayoutContainment();
        if (node.style.establishesAbsoluteContainingBlock(is_doc_elem, is_css_box, containment_eligible)) {
            return cur;
        }
        cur = node.parent;
    }
    return NULL_BOX_ID;
}

/// Walks up `box_tree` from `start_box_id` to find the nearest ancestor establishing
/// a containing block for `position: fixed` descendants (transform, filter on non-root,
/// paint/layout containment, or will-change)
/// (1:1 port of `taffy_tree.rs::nearest_fixed_containing_block`).
pub fn nearestFixedContainingBlock(
    box_tree: *const BoxTree,
    start_box_id: u32,
): u32 {
    let cur: u32 = start_box_id;
    let guard: u32 = 0;
    while (cur != NULL_BOX_ID && box_tree.isValid(cur) && guard < TP_MAX_LAYOUT_DEPTH) : (guard += 1) {
        const node = &box_tree.nodes.items[@as(usize, cur)];
        const is_doc_elem: bool = cur == box_tree.root;
        const is_css_box: bool = node.style.isCssBox();
        const containment_eligible: bool = node.style.isEligibleForPaintOrLayoutContainment();
        if (node.style.establishesFixedContainingBlock(is_doc_elem, is_css_box, containment_eligible)) {
            return cur;
        }
        cur = node.parent;
    }
    return NULL_BOX_ID;
}

/// Returns true if a positioned box's outer width and height can be resolved purely
/// from its containing block before measuring its children
/// (1:1 port of `positioned_scope.rs::has_independent_size`).
pub fn hasIndependentPositionedSize(style: *const taffy.Style): bool {
    const has_w: bool = !style.size.width.isAuto()
        || (!style.inset.left.isAuto() && !style.inset.right.isAuto());
    const has_h: bool = !style.size.height.isAuto()
        || (!style.inset.top.isAuto() && !style.inset.bottom.isAuto());
    return has_w && has_h;
}

/// Returns true if a positioned box has any auto inset axis.
fn tp_hasAutoInsetAxis(style: *const taffy.Style): bool {
    const horiz_auto: bool = style.inset.left.isAuto() && style.inset.right.isAuto();
    const vert_auto: bool = style.inset.top.isAuto() && style.inset.bottom.isAuto();
    return horiz_auto || vert_auto;
}

/// Returns true if `node` qualifies as a reusable positioned scope root
/// (1:1 port of `positioned_scope.rs::reusable_positioned_box`).
pub fn isReusablePositionedBox(node: *const BoxNode): bool {
    if (node.style.position != .Absolute) {
        return false;
    }
    if (tp_hasAutoInsetAxis(&node.style.taffy_style)) {
        return false;
    }
    if (!hasIndependentPositionedSize(&node.style.taffy_style)) {
        return false;
    }
    if (node.kind == .Replaced || node.kind == .Table || node.kind == .TableCell) {
        return false;
    }
    const d = node.style.display;
    return d == .Block || d == .FlowRoot || d == .Flex;
}

/// Returns true if `node` can safely participate inside an isolated positioned scope
/// without leaking layout dependencies outside the scope
/// (1:1 port of `positioned_scope.rs::supported_scope_member`).
pub fn isSupportedScopeMember(node: *const BoxNode): bool {
    if (node.style.display.isGridContainer() || node.style.display == .ListItem) {
        return false;
    }
    if (node.style.position == .Fixed) {
        return false;
    }
    if (node.style.out_of_flow && tp_hasAutoInsetAxis(&node.style.taffy_style)) {
        return false;
    }
    if (node.kind == .Table || node.kind == .TableRowGroup || node.kind == .TableRow
        || node.kind == .TableCell || node.kind == .TableCaption)
    {
        return false;
    }
    if (node.style.containment.size) {
        return false;
    }
    return true;
}

/// Determines the `PositionedStaticKind` for an out-of-flow box based on its position mode
/// and its original formatting parent in `BoxTree`.
fn tp_classifyStaticKind(box_tree: *const BoxTree, node: *const BoxNode): PositionedStaticKind {
    if (node.style.position == .Fixed) {
        return .FixedViewport;
    }
    if (node.parent == NULL_BOX_ID || !box_tree.isValid(node.parent)) {
        return .BlockFlow;
    }
    const p_node = &box_tree.nodes.items[@as(usize, node.parent)];
    if (p_node.style.display.isFlexContainer()) {
        return .FlexContainer;
    }
    if (p_node.style.display.isGridContainer()) {
        return .GridContainer;
    }
    if (p_node.establishes_ifc || p_node.style.display == .Inline || p_node.kind == .AnonymousInline) {
        return .InlinePlaceholder;
    }
    return .BlockFlow;
}

/// Recursive pre-order discovery pass collecting all `absolute` and `fixed` positioned boxes
/// into `graph` in deterministic document order.
fn tp_collectPositionedNodesRec(
    box_tree: *const BoxTree,
    box_id: u32,
    graph: *PositionedScopeGraph,
    order_counter: *u32,
    depth: u32,
)! {
    if (!box_tree.isValid(box_id) || depth >= TP_MAX_LAYOUT_DEPTH) {
        return;
    }
    const node = &box_tree.nodes.items[@as(usize, box_id)];
    const pos = node.style.position;

    if (pos == .Absolute || pos == .Fixed) {
        const cb_box_id: u32 = if (pos == .Fixed)
            nearestFixedContainingBlock(box_tree, node.parent)
        else
            nearestPositionedAncestor(box_tree, node.parent);

        const static_kind = tp_classifyStaticKind(box_tree, node);
        const auto_inset = tp_hasAutoInsetAxis(&node.style.taffy_style);
        const indep_size = hasIndependentPositionedSize(&node.style.taffy_style);
        const reusable = isReusablePositionedBox(node);

        const ord = order_counter.*;
        order_counter.* = ord + 1;

        * = graph.registerNode(PositionedScopeNode{
            box_id: box_id,
            lbox_id: NULL_BOX,
            dom_node: node.dom_node,
            containing_block_box_id: cb_box_id,
            containing_block_lbox_id: NULL_BOX,
            layout_parent_box_id: node.parent,
            position_kind: pos,
            static_kind: static_kind,
            reusable_scope: reusable,
            has_auto_inset: auto_inset,
            has_independent_size: indep_size,
            is_inline_level: node.style.display.isInlineLevel(),
            order_index: ord,
        })?;
    }

    let child_id = node.first_child;
    while (child_id != NULL_BOX_ID) {
        tp_collectPositionedNodesRec(box_tree, child_id, graph, order_counter, depth + 1)?;
        child_id = box_tree.nodes.items[@as(usize, child_id)].next_sibling;
    }
}

/// Builds the complete `PositionedScopeGraph` for `box_tree` prior to numeric layout.
pub fn buildPositionedScopeGraph(
    allocator: std.mem.Allocator,
    box_tree: *const BoxTree,
    viewport_w: f32,
    viewport_h: f32,
): PositionedScopeGraph! {
    let graph = PositionedScopeGraph.init(allocator, viewport_w, viewport_h);
    errdefer graph.deinit();

    graph.ensureCapacityForBoxCount(box_tree.nodes.items.len)?;
    if (box_tree.root != NULL_BOX_ID && box_tree.isValid(box_tree.root)) {
        let order_counter: u32 = 0;
        tp_collectPositionedNodesRec(box_tree, box_tree.root, &graph, &order_counter, 0)?;
    }
    return graph;
}

/// Captures the hypothetical block-flow static position of an out-of-flow box inside
/// its normal-flow block parent (1:1 port of `taffy_tree.rs::block_static_position`).
/// Uses the bottom margin edge of the preceding in-flow sibling if one exists,
/// otherwise the parent's content-box start edge.
pub fn captureBlockStaticPosition(
    box_tree: *const BoxTree,
    layout_tree: *const MoliLayoutTree,
    box_to_lbox: []const u32,
    child_box_id: u32,
    parent_box_id: u32,
    is_rtl: bool,
): PhysicalStaticPosition {
    let origin_x: f32 = 0.0;
    let origin_y: f32 = 0.0;
    let content_right: f32 = 0.0;

    if (parent_box_id != NULL_BOX_ID && @as(usize, parent_box_id) < box_to_lbox.len) {
        const parent_lbox_id = box_to_lbox[@as(usize, parent_box_id)];
        if (parent_lbox_id != NULL_BOX && @as(usize, parent_lbox_id) < layout_tree.boxes.items.len) {
            const pl = &layout_tree.boxes.items[@as(usize, parent_lbox_id)];
            origin_x = pl.content_box.x;
            origin_y = pl.content_box.y;
            content_right = pl.content_box.x + pl.content_box.width;
        }
    }

    // Walk backward through preceding siblings to find the last in-flow sibling.
    if (box_tree.isValid(child_box_id)) {
        let prev_id = box_tree.nodes.items[@as(usize, child_box_id)].prev_sibling;
        while (prev_id != NULL_BOX_ID && box_tree.isValid(prev_id)) {
            const prev_node = &box_tree.nodes.items[@as(usize, prev_id)];
            if (!prev_node.style.out_of_flow) {
                if (@as(usize, prev_id) < box_to_lbox.len) {
                    const prev_lbox_id = box_to_lbox[@as(usize, prev_id)];
                    if (prev_lbox_id != NULL_BOX && @as(usize, prev_lbox_id) < layout_tree.boxes.items.len) {
                        const prev_lbox = &layout_tree.boxes.items[@as(usize, prev_lbox_id)];
                        origin_y = prev_lbox.border_box.y + prev_lbox.border_box.height + prev_lbox.margin.bottom;
                    }
                }
                break;
            }
            prev_id = prev_node.prev_sibling;
        }
    }

    if (is_rtl) {
        return PhysicalStaticPosition{
            point: LayoutPoint{ x: content_right, y: origin_y },
            horizontal_edge: .Right,
            vertical_edge: .Top,
        };
    }
    return PhysicalStaticPosition{
        point: LayoutPoint{ x: origin_x, y: origin_y },
        horizontal_edge: .Left,
        vertical_edge: .Top,
    };
}

/// Captures the hypothetical flex-container static position of an out-of-flow flex child
/// using `justify-content`, `align-self`/`align-items`, and `flex-direction`
/// (1:1 port of `taffy_tree.rs::flex_static_position`).
pub fn captureFlexStaticPosition(
    box_tree: *const BoxTree,
    styles: []const stylo.ComputedValues,
    layout_tree: *const MoliLayoutTree,
    box_to_lbox: []const u32,
    child_box_id: u32,
    container_box_id: u32,
): PhysicalStaticPosition {
    let content_origin = LayoutPoint{ x: 0.0, y: 0.0 };
    let content_size = LayoutSize{ width: 0.0, height: 0.0 };

    if (container_box_id != NULL_BOX_ID && @as(usize, container_box_id) < box_to_lbox.len) {
        const c_lbox_id = box_to_lbox[@as(usize, container_box_id)];
        if (c_lbox_id != NULL_BOX && @as(usize, c_lbox_id) < layout_tree.boxes.items.len) {
            const cl = &layout_tree.boxes.items[@as(usize, c_lbox_id)];
            content_origin = LayoutPoint{ x: cl.content_box.x, y: cl.content_box.y };
            content_size = LayoutSize{ width: cl.content_box.width, height: cl.content_box.height };
        }
    }

    let flex_dir: stylo.FlexDirectionKind = .Row;
    let flex_wrap: stylo.FlexWrapKind = .NoWrap;
    let justify_content: stylo.AlignKind = .FlexStart;
    let align_items: stylo.AlignKind = .Stretch;
    let container_dir: stylo.Direction = .Ltr;

    if (box_tree.isValid(container_box_id)) {
        const c_node = &box_tree.nodes.items[@as(usize, container_box_id)];
        if (c_cv := tp_getComputedValues(styles, c_node.dom_node)) {
            flex_dir = c_cv.flex_grid.flex_direction;
            flex_wrap = c_cv.flex_grid.flex_wrap;
            justify_content = c_cv.flex_grid.justify_content;
            align_items = c_cv.flex_grid.align_items;
            container_dir = c_cv.inherited_box.direction;
        }
    }

    let align_self: stylo.AlignKind = .Auto;
    let child_dir: stylo.Direction = container_dir;
    if (box_tree.isValid(child_box_id)) {
        const ch_node = &box_tree.nodes.items[@as(usize, child_box_id)];
        if (ch_cv := tp_getComputedValues(styles, ch_node.dom_node)) {
            align_self = ch_cv.flex_grid.align_self;
            child_dir = ch_cv.inherited_box.direction;
        }
    }

    const is_column: bool = flex_dir == .Column || flex_dir == .ColumnReverse;
    const is_reverse: bool = flex_dir == .RowReverse || flex_dir == .ColumnReverse;

    const main_edge = flexMainAxisStaticEdge(justify_content, is_reverse);
    const cross_ctx = FlexCrossAxisStaticContext{
        align_self: align_self,
        align_items: align_items,
        flex_wrap: flex_wrap,
        overflows: false,
    };
    const cross_edge = cross_ctx.resolve();

    const inline_edge = if (is_column) cross_edge else main_edge;
    const block_edge = if (is_column) main_edge else cross_edge;

    return physicalStaticPositionFromLogical(
        content_origin,
        content_size,
        .HorizontalTb,
        container_dir,
        inline_edge,
        block_edge,
    );
}

/// Captures the hypothetical inline static position of an out-of-flow box inside an IFC
/// (uses the trailing inline edge of the preceding inline sibling, or the parent content origin).
pub fn captureInlineStaticPosition(
    box_tree: *const BoxTree,
    layout_tree: *const MoliLayoutTree,
    box_to_lbox: []const u32,
    child_box_id: u32,
    parent_box_id: u32,
    is_rtl: bool,
): PhysicalStaticPosition {
    let sx: f32 = 0.0;
    let sy: f32 = 0.0;

    if (parent_box_id != NULL_BOX_ID && @as(usize, parent_box_id) < box_to_lbox.len) {
        const p_lbox_id = box_to_lbox[@as(usize, parent_box_id)];
        if (p_lbox_id != NULL_BOX && @as(usize, p_lbox_id) < layout_tree.boxes.items.len) {
            const pl = &layout_tree.boxes.items[@as(usize, p_lbox_id)];
            sx = if (is_rtl) pl.content_box.x + pl.content_box.width else pl.content_box.x;
            sy = pl.content_box.y;
        }
    }

    if (box_tree.isValid(child_box_id)) {
        let prev_id = box_tree.nodes.items[@as(usize, child_box_id)].prev_sibling;
        while (prev_id != NULL_BOX_ID && box_tree.isValid(prev_id)) {
            const prev_node = &box_tree.nodes.items[@as(usize, prev_id)];
            if (!prev_node.style.out_of_flow) {
                if (@as(usize, prev_id) < box_to_lbox.len) {
                    const prev_lbox_id = box_to_lbox[@as(usize, prev_id)];
                    if (prev_lbox_id != NULL_BOX && @as(usize, prev_lbox_id) < layout_tree.boxes.items.len) {
                        const prev_lbox = &layout_tree.boxes.items[@as(usize, prev_lbox_id)];
                        if (is_rtl) {
                            sx = prev_lbox.border_box.x - prev_lbox.margin.left;
                        } else {
                            sx = prev_lbox.border_box.x + prev_lbox.border_box.width + prev_lbox.margin.right;
                        }
                        sy = prev_lbox.border_box.y;
                    }
                }
                break;
            }
            prev_id = prev_node.prev_sibling;
        }
    }

    return PhysicalStaticPosition{
        point: LayoutPoint{ x: sx, y: sy },
        horizontal_edge: if (is_rtl) .Right else .Left,
        vertical_edge: .Top,
    };
}

/// Captures the static position for an out-of-flow child of a Grid container
/// (anchored to the grid container's padding box origin).
pub fn captureGridStaticPosition(
    layout_tree: *const MoliLayoutTree,
    box_to_lbox: []const u32,
    container_box_id: u32,
    is_rtl: bool,
): PhysicalStaticPosition {
    let gx: f32 = 0.0;
    let gy: f32 = 0.0;
    if (container_box_id != NULL_BOX_ID && @as(usize, container_box_id) < box_to_lbox.len) {
        const c_lbox_id = box_to_lbox[@as(usize, container_box_id)];
        if (c_lbox_id != NULL_BOX && @as(usize, c_lbox_id) < layout_tree.boxes.items.len) {
            const cl = &layout_tree.boxes.items[@as(usize, c_lbox_id)];
            gx = if (is_rtl) cl.padding_box.x + cl.padding_box.width else cl.padding_box.x;
            gy = cl.padding_box.y;
        }
    }
    return PhysicalStaticPosition{
        point: LayoutPoint{ x: gx, y: gy },
        horizontal_edge: if (is_rtl) .Right else .Left,
        vertical_edge: .Top,
    };
}

/// Shifts a `LayoutBoxNode` and all of its descendants in `layout_tree` by `(dx, dy)`
/// without altering their dimensions.
pub fn shiftSubtreeGeometry(
    layout_tree: *MoliLayoutTree,
    lbox_id: u32,
    dx: f32,
    dy: f32,
    depth: u32,
) {
    if (lbox_id == NULL_BOX || @as(usize, lbox_id) >= layout_tree.boxes.items.len || depth >= TP_MAX_LAYOUT_DEPTH) {
        return;
    }
    if (dx == 0.0 && dy == 0.0) {
        return;
    }
    let b = *layout_tree.boxes.items[@as(usize, lbox_id)];
    b.border_box.x += dx;
    b.border_box.y += dy;
    b.padding_box.x += dx;
    b.padding_box.y += dy;
    b.content_box.x += dx;
    b.content_box.y += dy;

    let child_id = b.first_child;
    while (child_id != NULL_BOX) {
        shiftSubtreeGeometry(layout_tree, child_id, dx, dy, depth + 1);
        child_id = layout_tree.boxes.items[@as(usize, child_id)].next_sibling;
    }
}

/// Solves all `position: absolute` and `position: fixed` boxes recorded in `graph`
/// in pre-order (so ancestor containing blocks are finalized before their positioned descendants).
/// Captures each box's static position, calls `solveAbsolutePositionedBox` from `projection.cp`,
/// updates `layout_tree`, and shifts child subtrees to preserve relative offsets.
pub fn solvePositionedScopeGraph(
    allocator: std.mem.Allocator,
    box_tree: *const BoxTree,
    styles: []const stylo.ComputedValues,
    layout_tree: *MoliLayoutTree,
    box_to_lbox: []const u32,
    graph: *PositionedScopeGraph,
    diag: *PassDiagnostics,
) {
    let i: usize = 0;
    while (i < graph.nodes.items.len) : (i += 1) {
        let scope = *graph.nodes.items[i];
        const bid = scope.box_id;
        if (!box_tree.isValid(bid) || @as(usize, bid) >= box_to_lbox.len) {
            continue;
        }
        const lbox_id = box_to_lbox[@as(usize, bid)];
        if (lbox_id == NULL_BOX || @as(usize, lbox_id) >= layout_tree.boxes.items.len) {
            continue;
        }
        scope.lbox_id = lbox_id;

        // 1. Resolve containing block rectangle (padding box of CB ancestor, or viewport ICB).
        let cb_rect = graph.viewport_rect;
        if (scope.containing_block_box_id != NULL_BOX_ID
            && @as(usize, scope.containing_block_box_id) < box_to_lbox.len)
        {
            const cb_lbox_id = box_to_lbox[@as(usize, scope.containing_block_box_id)];
            if (cb_lbox_id != NULL_BOX && @as(usize, cb_lbox_id) < layout_tree.boxes.items.len) {
                scope.containing_block_lbox_id = cb_lbox_id;
                cb_rect = layout_tree.boxes.items[@as(usize, cb_lbox_id)].padding_box;
            }
        }
        scope.cb_rect = cb_rect;

        // 2. Capture normal-flow static position in viewport space, then convert to CB-local coords.
        const box_node = &box_tree.nodes.items[@as(usize, bid)];
        let is_rtl: bool = false;
        if (parent_cv := tp_getComputedValues(styles, if (box_tree.isValid(scope.layout_parent_box_id)) box_tree.nodes.items[@as(usize, scope.layout_parent_box_id)].dom_node else NULL_NODE)) {
            is_rtl = parent_cv.inherited_box.direction == .Rtl;
        }

        let static_phys = PhysicalStaticPosition{};
        switch (scope.static_kind) {
            .BlockFlow => {
                static_phys = captureBlockStaticPosition(box_tree, layout_tree, box_to_lbox, bid, scope.layout_parent_box_id, is_rtl);
            },
            .FlexContainer => {
                static_phys = captureFlexStaticPosition(box_tree, styles, layout_tree, box_to_lbox, bid, scope.layout_parent_box_id);
            },
            .GridContainer => {
                static_phys = captureGridStaticPosition(layout_tree, box_to_lbox, scope.layout_parent_box_id, is_rtl);
            },
            .InlinePlaceholder => {
                static_phys = captureInlineStaticPosition(box_tree, layout_tree, box_to_lbox, bid, scope.layout_parent_box_id, is_rtl);
            },
            .FixedViewport => {
                static_phys = captureBlockStaticPosition(box_tree, layout_tree, box_to_lbox, bid, scope.layout_parent_box_id, is_rtl);
            },
        }

        const static_in_cb_x: f32 = static_phys.point.x - cb_rect.x;
        const static_in_cb_y: f32 = static_phys.point.y - cb_rect.y;
        scope.static_x = static_in_cb_x;
        scope.static_y = static_in_cb_y;
        scope.static_h_edge = static_phys.horizontal_edge;
        scope.static_v_edge = static_phys.vertical_edge;

        // 3. Measure shrink-to-fit intrinsic width & height for auto-sized positioned boxes.
        const cur_lbox = layout_tree.boxes.items[@as(usize, lbox_id)];
        const intrinsic_pair = computeBoxIntrinsicWidths(allocator, box_tree, bid, cb_rect.height);
        diag.intrinsic_width_probes += 1;
        const intrinsic_w = if (cur_lbox.border_box.width > 0.0)
            tp_maxF32(cur_lbox.border_box.width, intrinsic_pair.fitContent(cb_rect.width))
        else
            intrinsic_pair.fitContent(cb_rect.width);
        const intrinsic_h = if (cur_lbox.border_box.height > 0.0)
            cur_lbox.border_box.height
        else
            computeBoxIntrinsicHeight(box_tree, bid, intrinsic_w, 0);

        // 4. Build PositionedConstraintInput and call `solveAbsolutePositionedBox`.
        if (cv := tp_getComputedValues(styles, box_node.dom_node)) {
            let input = PositionedConstraintInput.fromComputedValues(
                cv,
                cb_rect,
                static_in_cb_x,
                static_in_cb_y,
                intrinsic_w,
                intrinsic_h,
                box_node.kind == .Replaced,
            );
            input.static_h_edge = static_phys.horizontal_edge;
            input.static_v_edge = static_phys.vertical_edge;

            const solution: PositionedSolution = solveAbsolutePositionedBox(input);
            scope.solved_rect = solution.border_rect;
            scope.resolved_margin = solution.resolved_margin;
            scope.solved = true;

            const old_x = cur_lbox.border_box.x;
            const old_y = cur_lbox.border_box.y;
            const dx = solution.border_rect.x - old_x;
            const dy = solution.border_rect.y - old_y;

            let lbox_mut = *layout_tree.boxes.items[@as(usize, lbox_id)];
            lbox_mut.border_box = LayoutRect{
                x: solution.border_rect.x,
                y: solution.border_rect.y,
                width: solution.border_rect.width,
                height: solution.border_rect.height,
                visible: lbox_mut.visible,
            };
            lbox_mut.margin = solution.resolved_margin;
            lbox_mut.syncBoxesFromBorderBox();

            // Shift descendants by (dx, dy) so children follow the repositioned containing box.
            if (dx != 0.0 || dy != 0.0) {
                let child_lbox = lbox_mut.first_child;
                while (child_lbox != NULL_BOX) {
                    shiftSubtreeGeometry(layout_tree, child_lbox, dx, dy, 0);
                    child_lbox = layout_tree.boxes.items[@as(usize, child_lbox)].next_sibling;
                }
            }

            diag.positioned_boxes_solved += 1;
            if (scope.reusable_scope) {
                diag.positioned_scopes_reused += 1;
            }
        }
    }
}

/// Applies CSS `position: relative` visual offsets (`top`/`left`/`right`/`bottom`)
/// to all relatively positioned boxes and their descendants after normal-flow layout.
pub fn applyRelativeOffsetsPass(
    box_tree: *const BoxTree,
    styles: []const stylo.ComputedValues,
    layout_tree: *MoliLayoutTree,
    box_to_lbox: []const u32,
) {
    let bid: usize = 1;
    while (bid < box_tree.nodes.items.len && bid < box_to_lbox.len) : (bid += 1) {
        const node = &box_tree.nodes.items[bid];
        if (node.style.position != .Relative) {
            continue;
        }
        const lbox_id = box_to_lbox[bid];
        if (lbox_id == NULL_BOX || @as(usize, lbox_id) >= layout_tree.boxes.items.len) {
            continue;
        }
        if (cv := tp_getComputedValues(styles, node.dom_node)) {
            let cb_w: f32 = layout_tree.viewport_width;
            let cb_h: f32 = layout_tree.viewport_height;
            const parent_lbox = layout_tree.boxes.items[@as(usize, lbox_id)].parent;
            if (parent_lbox != NULL_BOX && @as(usize, parent_lbox) < layout_tree.boxes.items.len) {
                const pl = &layout_tree.boxes.items[@as(usize, parent_lbox)];
                cb_w = pl.content_box.width;
                cb_h = pl.content_box.height;
            }
            const delta = computeRelativeOffset(
                cv.position.top,
                cv.position.right,
                cv.position.bottom,
                cv.position.left,
                cb_w,
                cb_h,
                cv.inherited_box.direction == .Rtl,
            );
            if (delta[0] != 0.0 || delta[1] != 0.0) {
                const cur_rect = layout_tree.boxes.items[@as(usize, lbox_id)].border_box;
                const shifted = LayoutRect{ x: cur_rect.x + delta[0], y: cur_rect.y + delta[1], width: cur_rect.width, height: cur_rect.height, visible: cur_rect.visible };
                const dx = shifted.x - cur_rect.x;
                const dy = shifted.y - cur_rect.y;
                shiftSubtreeGeometry(layout_tree, lbox_id, dx, dy, 0);
            }
        }
    }
}

// ============================================================================
// Section 5: First/Last Baseline Propagation, Auto-Scrollbar Convergence
//            Feedback & Post-Pass Geometry Finalizers (taffy_tree.rs + pass.rs)
// ============================================================================

/// First and last baseline offsets measured downward from the box's top border edge
/// in CSS pixels (CSS Box Alignment Level 3 §4.1 / CSS 2.1 §10.8.1).
pub struct BaselineSet {
    first: f32? = null,
    last: f32? = null,

    static fn empty(): BaselineSet {
        return BaselineSet{ first: null, last: null };
    }

    static fn fromSingle(offset: f32): BaselineSet {
        return BaselineSet{ first: offset, last: offset };
    }

    static fn fromPair(first_val: f32?, last_val: f32?): BaselineSet {
        return BaselineSet{ first: first_val, last: last_val };
    }

    fn isEmpty(): bool {
        return _.first == null && _.last == null;
    }

    /// Translates both baselines by `dy` (e.g. child top border edge relative to parent top border edge).
    fn offsetBy(dy: f32): BaselineSet {
        let nf: f32? = null;
        if (f := _.first) {
            nf = f + dy;
        }
        let nl: f32? = null;
        if (l := _.last) {
            nl = l + dy;
        }
        return BaselineSet{ first: nf, last: nl };
    }

    /// Synthesizes a baseline at the bottom margin edge (`border_height + margin_bottom`),
    /// used for `inline-block` with `overflow != visible` or empty atomic inline boxes.
    static fn synthesizedBottomMarginEdge(border_height: f32, margin_bottom: f32): BaselineSet {
        const edge = tp_nonNegative(border_height) + margin_bottom;
        return BaselineSet{ first: edge, last: edge };
    }
}

/// Returns true if CSS `overflow` suppresses internal baseline export on an inline-block
/// or scroll container (CSS 2.1 §10.8.1 / CSS Overflow 3: `overflow != visible` and `!= clip`
/// for scroll containers; CSS 2.1 §10.8.1 specifically checks `overflow != visible` for inline-block).
pub fn overflowSuppressesBaseline(ov_x: stylo.OverflowKind, ov_y: stylo.OverflowKind): bool {
    return ov_x != .Visible || ov_y != .Visible;
}

/// Computes the strut baseline offset from the top of a text or inline box using `resolveStrutMetrics`.
fn tp_computeTextStrutBaseline(parley_style: *const ParleyTextStyle, border_top: f32, padding_top: f32): f32 {
    const metrics = resolveStrutMetrics(parley_style);
    const leading: f32 = tp_nonNegative(metrics.line_height - (metrics.ascent + metrics.descent));
    return border_top + padding_top + leading * 0.5 + metrics.ascent;
}

/// Computes first and last baselines for a single box in bottom-up post-order,
/// assuming all child boxes already have their `BaselineSet` populated in `baselines`.
fn tp_computeSingleBoxBaseline(
    box_tree: *const BoxTree,
    layout_tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    box_to_lbox: []const u32,
    baselines: []const BaselineSet,
    box_id: u32,
    diag: *PassDiagnostics,
): BaselineSet {
    if (!box_tree.isValid(box_id) || @as(usize, box_id) >= box_to_lbox.len) {
        return BaselineSet.empty();
    }
    const node = &box_tree.nodes.items[@as(usize, box_id)];
    const lbox_id = box_to_lbox[@as(usize, box_id)];
    if (lbox_id == NULL_BOX || @as(usize, lbox_id) >= layout_tree.boxes.items.len) {
        return BaselineSet.empty();
    }
    const lbox = &layout_tree.boxes.items[@as(usize, lbox_id)];

    // 1. Leaf text / list-marker / generated content: baseline is strut ascent from top border edge.
    if (node.kind == .Text || node.kind == .ListMarker || node.kind == .GeneratedContent) {
        const bl = tp_computeTextStrutBaseline(&node.style.parley_style, lbox.border.top, lbox.padding.top);
        return BaselineSet.fromSingle(bl);
    }

    // 2. Replaced elements synthesize their baseline at the bottom margin edge (CSS 2.1 §10.8.1).
    if (node.kind == .Replaced) {
        return BaselineSet.synthesizedBottomMarginEdge(lbox.border_box.height, lbox.margin.bottom);
    }

    // 3. Overflow != visible suppression rule (CSS 2.1 §10.8.1 & CSS Box Alignment §4.1):
    //    For inline-block, inline-flex, inline-grid, or any scroll container whose overflow
    //    is not `visible`, internal baselines are suppressed and synthesized at the bottom margin edge.
    const display = node.style.display;
    const is_atomic_inline: bool = display == .InlineBlock
        || display == .InlineFlex
        || display == .InlineGrid
        || display == .InlineTable;

    if (overflowSuppressesBaseline(node.style.overflow_x, node.style.overflow_y)) {
        if (is_atomic_inline || overflowEstablishesScrollContainer(node.style.overflow_x, node.style.overflow_y)) {
            diag.baselines_suppressed += 1;
            return BaselineSet.synthesizedBottomMarginEdge(lbox.border_box.height, lbox.margin.bottom);
        }
    }

    // 4. Container propagation by formatting context:
    //    - Flex container (CSS Flexbox §9.4)
    //    - Grid container (CSS Grid §10.5)
    //    - Block / InlineBlock / Table / Inline container (CSS Box Alignment §4.1)
    let first_bl: f32? = null;
    let last_bl: f32? = null;

    if (display.isFlexContainer()) {
        const flex_dir = node.style.taffy_style.flex_direction;
        const is_row: bool = flex_dir == .Row || flex_dir == .RowReverse;
        const is_reverse: bool = flex_dir == .ColumnReverse || flex_dir == .RowReverse;

        if (is_row) {
            // Row flex container: first baseline is the first baseline-aligned item on the first line,
            // or the first in-flow item; last baseline is the last line's baseline.
            let child_id = node.first_child;
            while (child_id != NULL_BOX_ID) {
                const c_node = &box_tree.nodes.items[@as(usize, child_id)];
                if (!c_node.style.out_of_flow && @as(usize, child_id) < box_to_lbox.len) {
                    const c_lbox_id = box_to_lbox[@as(usize, child_id)];
                    if (c_lbox_id != NULL_BOX && @as(usize, c_lbox_id) < layout_tree.boxes.items.len) {
                        const c_lbox = &layout_tree.boxes.items[@as(usize, c_lbox_id)];
                        const dy = c_lbox.border_box.y - lbox.border_box.y;
                        const c_bs = baselines[@as(usize, child_id)].offsetBy(dy);
                        if (first_bl == null) {
                            if (cf := c_bs.first) {
                                first_bl = cf;
                            } else {
                                first_bl = dy + c_lbox.border_box.height + c_lbox.margin.bottom;
                            }
                        }
                        if (cl := c_bs.last) {
                            last_bl = cl;
                        } else {
                            last_bl = dy + c_lbox.border_box.height + c_lbox.margin.bottom;
                        }
                    }
                }
                child_id = c_node.next_sibling;
            }
        } else {
            // Column flex container: first item gives first baseline, last item gives last baseline
            // (swapped when `flex-direction: column-reverse`).
            let first_item_bl: f32? = null;
            let last_item_bl: f32? = null;
            let child_id = node.first_child;
            while (child_id != NULL_BOX_ID) {
                const c_node = &box_tree.nodes.items[@as(usize, child_id)];
                if (!c_node.style.out_of_flow && @as(usize, child_id) < box_to_lbox.len) {
                    const c_lbox_id = box_to_lbox[@as(usize, child_id)];
                    if (c_lbox_id != NULL_BOX && @as(usize, c_lbox_id) < layout_tree.boxes.items.len) {
                        const c_lbox = &layout_tree.boxes.items[@as(usize, c_lbox_id)];
                        const dy = c_lbox.border_box.y - lbox.border_box.y;
                        const c_bs = baselines[@as(usize, child_id)].offsetBy(dy);
                        if (first_item_bl == null) {
                            first_item_bl = c_bs.first ?? (dy + c_lbox.border_box.height + c_lbox.margin.bottom);
                        }
                        last_item_bl = c_bs.last ?? (dy + c_lbox.border_box.height + c_lbox.margin.bottom);
                    }
                }
                child_id = c_node.next_sibling;
            }
            if (is_reverse) {
                first_bl = last_item_bl;
                last_bl = first_item_bl;
            } else {
                first_bl = first_item_bl;
                last_bl = last_item_bl;
            }
        }
    } else if (display.isGridContainer()) {
        // Grid container: first baseline from topmost row item, last baseline from bottommost row item.
        let min_y: f32 = std.math.inf(f32);
        let max_y: f32 = -std.math.inf(f32);
        let child_id = node.first_child;
        while (child_id != NULL_BOX_ID) {
            const c_node = &box_tree.nodes.items[@as(usize, child_id)];
            if (!c_node.style.out_of_flow && @as(usize, child_id) < box_to_lbox.len) {
                const c_lbox_id = box_to_lbox[@as(usize, child_id)];
                if (c_lbox_id != NULL_BOX && @as(usize, c_lbox_id) < layout_tree.boxes.items.len) {
                    const c_lbox = &layout_tree.boxes.items[@as(usize, c_lbox_id)];
                    const dy = c_lbox.border_box.y - lbox.border_box.y;
                    const c_bs = baselines[@as(usize, child_id)].offsetBy(dy);
                    if (dy < min_y) {
                        min_y = dy;
                        first_bl = c_bs.first ?? (dy + c_lbox.border_box.height + c_lbox.margin.bottom);
                    }
                    if (dy >= max_y) {
                        max_y = dy;
                        last_bl = c_bs.last ?? (dy + c_lbox.border_box.height + c_lbox.margin.bottom);
                    }
                }
            }
            child_id = c_node.next_sibling;
        }
    } else {
        // Block / InlineBlock / Inline / Table / TableRow / TableCell:
        // First baseline from first in-flow child with a baseline; last baseline from last in-flow child.
        let child_id = node.first_child;
        while (child_id != NULL_BOX_ID) {
            const c_node = &box_tree.nodes.items[@as(usize, child_id)];
            if (!c_node.style.out_of_flow && @as(usize, child_id) < box_to_lbox.len) {
                const c_lbox_id = box_to_lbox[@as(usize, child_id)];
                if (c_lbox_id != NULL_BOX && @as(usize, c_lbox_id) < layout_tree.boxes.items.len) {
                    const c_lbox = &layout_tree.boxes.items[@as(usize, c_lbox_id)];
                    const dy = c_lbox.border_box.y - lbox.border_box.y;
                    const c_bs = baselines[@as(usize, child_id)].offsetBy(dy);
                    if (first_bl == null && c_bs.first != null) {
                        first_bl = c_bs.first;
                    }
                    if (c_bs.last != null) {
                        last_bl = c_bs.last;
                    }
                }
            }
            child_id = c_node.next_sibling;
        }
    }

    // Empty inline-block (no in-flow line boxes or children with baselines) synthesizes
    // its baseline at the bottom margin edge (CSS 2.1 §10.8.1).
    if (first_bl == null && last_bl == null) {
        if (is_atomic_inline) {
            return BaselineSet.synthesizedBottomMarginEdge(lbox.border_box.height, lbox.margin.bottom);
        }
        // Check if box has an explicit computed style for fallback strut.
        if (cv := tp_getComputedValues(styles, node.dom_node)) {
            if (cv.box.display == .Inline) {
                const bl = tp_computeTextStrutBaseline(&node.style.parley_style, lbox.border.top, lbox.padding.top);
                return BaselineSet.fromSingle(bl);
            }
        }
        return BaselineSet.empty();
    }

    // For inline-block with in-flow content, CSS 2.1 §10.8.1 specifies that its baseline
    // is the baseline of its LAST line box in normal flow.
    // For inline-table, CSS 2.1 §17.5.3 specifies that its baseline is the baseline of its
    // FIRST row in the table.
    if (is_atomic_inline && display != .InlineTable) {
        const chosen = last_bl ?? first_bl;
        if (v := chosen) {
            return BaselineSet.fromPair(first_bl ?? v, v);
        }
    }

    return BaselineSet.fromPair(first_bl, last_bl ?? first_bl);
}

/// Recursive post-order driver for `propagateBoxBaselines`.
fn tp_propagateBaselinesRec(
    box_tree: *const BoxTree,
    layout_tree: *MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    box_to_lbox: []const u32,
    baselines: *std.ArrayListUnmanaged(BaselineSet),
    box_id: u32,
    diag: *PassDiagnostics,
    depth: u32,
) {
    if (!box_tree.isValid(box_id) || depth >= TP_MAX_LAYOUT_DEPTH) {
        return;
    }
    const node = &box_tree.nodes.items[@as(usize, box_id)];

    // Visit children first (bottom-up).
    let child_id = node.first_child;
    while (child_id != NULL_BOX_ID) {
        tp_propagateBaselinesRec(box_tree, layout_tree, styles, box_to_lbox, baselines, child_id, diag, depth + 1);
        child_id = box_tree.nodes.items[@as(usize, child_id)].next_sibling;
    }

    const bs = tp_computeSingleBoxBaseline(box_tree, layout_tree, styles, box_to_lbox, baselines.items, box_id, diag);
    baselines.items[@as(usize, box_id)] = bs;

    // Publish primary baseline onto `MoliLayoutTree.boxes[lbox_id].baseline_offset`.
    if (@as(usize, box_id) < box_to_lbox.len) {
        const lbox_id = box_to_lbox[@as(usize, box_id)];
        if (lbox_id != NULL_BOX && @as(usize, lbox_id) < layout_tree.boxes.items.len) {
            const is_atomic_inline = node.style.display == .InlineBlock
                || node.style.display == .InlineFlex
                || node.style.display == .InlineGrid;
            const export_bl = if (is_atomic_inline) (bs.last ?? bs.first) else (bs.first ?? bs.last);
            if (v := export_bl) {
                layout_tree.boxes.items[@as(usize, lbox_id)].baseline_offset = v;
                diag.baselines_propagated += 1;
            }
        }
    }
}

/// Propagates first and last baselines bottom-up across the entire `BoxTree` and writes
/// the resolved primary baseline offsets into `layout_tree` and `out_baselines`.
pub fn propagateBoxBaselines(
    allocator: std.mem.Allocator,
    box_tree: *const BoxTree,
    layout_tree: *MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    box_to_lbox: []const u32,
    out_baselines: *std.ArrayListUnmanaged(BaselineSet),
    diag: *PassDiagnostics,
)! {
    const count = box_tree.nodes.items.len;
    out_baselines.clearRetainingCapacity();
    let i: usize = 0;
    while (i < count) : (i += 1) {
        out_baselines.append(allocator, BaselineSet.empty())?;
    }
    if (box_tree.root != NULL_BOX_ID && box_tree.isValid(box_tree.root)) {
        tp_propagateBaselinesRec(box_tree, layout_tree, styles, box_to_lbox, out_baselines, box_tree.root, diag, 0);
    }
}

// ----------------------------------------------------------------------------
// Auto-Scrollbar Two-Round Convergence Feedback (`pass.rs` L1176-1328)
// ----------------------------------------------------------------------------

/// Per-box scrollbar reveal and gutter reservation state tracked across feedback rounds.
pub struct AutoScrollbarBoxState {
    auto_x: bool = false,
    auto_y: bool = false,
    always_x: bool = false,
    always_y: bool = false,
    revealed_x: bool = false,
    revealed_y: bool = false,
    stable_gutter: bool = false,
    thickness: f32 = CLASSIC_SCROLLBAR_THICKNESS,
    reserved_right: f32 = 0.0,
    reserved_bottom: f32 = 0.0,
    reserved_left: f32 = 0.0,
    reserved_top: f32 = 0.0,
    invalidated: bool = false,

    fn reservedInsets(): EdgeSizes {
        return EdgeSizes{
            top: _.reserved_top,
            right: _.reserved_right,
            bottom: _.reserved_bottom,
            left: _.reserved_left,
        };
    }

    fn hasAnyReservation(): bool {
        return _.reserved_right > 0.0 || _.reserved_bottom > 0.0 || _.reserved_left > 0.0 || _.reserved_top > 0.0;
    }
}

/// Manages `overflow: auto` scrollbar detection, gutter slot reservation, ancestor path
/// invalidation, and localized re-layout convergence capped at `max_rounds` (default 2)
/// (1:1 port of `pass.rs::compute_world_layout_with_scrollbars` + `prepare_scrollbar_styles`).
pub struct AutoScrollbarFeedbackPass {
    states: std.ArrayListUnmanaged(AutoScrollbarBoxState) = std.ArrayListUnmanaged(AutoScrollbarBoxState).empty,
    changed_boxes: std.ArrayListUnmanaged(u32) = std.ArrayListUnmanaged(u32).empty,
    scrollbars_hidden: bool = false,
    max_rounds: u32 = TP_MAX_SCROLLBAR_FEEDBACK_ROUNDS,
    rounds_executed: u32 = 0,
    converged: bool = true,
    viewport_revealed_x: bool = false,
    viewport_revealed_y: bool = false,
    allocator: std.mem.Allocator,

    static fn init(
        allocator: std.mem.Allocator,
        box_count: usize,
        scrollbars_hidden: bool,
        max_rounds: u32,
    ): AutoScrollbarFeedbackPass! {
        let pass = AutoScrollbarFeedbackPass{
            states: std.ArrayListUnmanaged(AutoScrollbarBoxState).empty,
            changed_boxes: std.ArrayListUnmanaged(u32).empty,
            scrollbars_hidden: scrollbars_hidden,
            max_rounds: max_rounds,
            rounds_executed: 0,
            converged: true,
            viewport_revealed_x: false,
            viewport_revealed_y: false,
            allocator: allocator,
        };
        errdefer pass.deinit();

        let i: usize = 0;
        while (i < box_count) : (i += 1) {
            pass.states.append(allocator, AutoScrollbarBoxState{})?;
        }
        return pass;
    }

    fn deinit(*_) {
        _.states.deinit(_.allocator);
        _.changed_boxes.deinit(_.allocator);
    }

    /// Initializes per-box overflow policy, `scrollbar-width`, and `scrollbar-gutter: stable`
    /// reservations before Pass 1 (`pass.rs::prepare_scrollbar_styles`).
    fn prepareInitialStates(*_, box_tree: *const BoxTree, styles: []const stylo.ComputedValues) {
        let bid: usize = 1;
        while (bid < box_tree.nodes.items.len && bid < _.states.items.len) : (bid += 1) {
            const node = &box_tree.nodes.items[bid];
            let st = *_.states.items[bid];
            st.auto_x = node.style.overflow_x == .Auto;
            st.auto_y = node.style.overflow_y == .Auto;
            st.always_x = node.style.overflow_x == .Scroll;
            st.always_y = node.style.overflow_y == .Scroll;

            let width_kind: stylo.ScrollbarWidthKind = .Auto;
            let gutter_stable: bool = false;
            let is_rtl: bool = false;

            if (cv := tp_getComputedValues(styles, node.dom_node)) {
                width_kind = cv.containment.scrollbar_width;
                gutter_stable = cv.containment.scrollbar_gutter_stable;
                is_rtl = cv.inherited_box.direction == .Rtl;
            }
            st.stable_gutter = gutter_stable;
            st.thickness = if (_.scrollbars_hidden) 0.0 else scrollbarThicknessForWidth(width_kind);

            // Compute initial reservation for `overflow: scroll` or `scrollbar-gutter: stable`.
            const res = computeScrollbarReservation(
                LayoutRect.new(0.0, 0.0, 100.0, 100.0),
                100.0,
                100.0,
                0.0,
                0.0,
                node.style.overflow_x,
                node.style.overflow_y,
                if (_.scrollbars_hidden) .None else width_kind,
                gutter_stable,
                is_rtl,
            );
            st.reserved_right = if (is_rtl) res.inline_start else res.inline_end;
            st.reserved_bottom = res.block_end;
            st.reserved_left = if (is_rtl) res.inline_end else res.inline_start;
            st.reserved_top = 0.0;
        }
    }

    /// Returns the scrollbar inset reservation for `box_id` to be deducted from its content area.
    fn getReservedInsets(box_id: u32): EdgeSizes {
        const idx = @as(usize, box_id);
        if (idx >= _.states.items.len) {
            return EdgeSizes{};
        }
        return _.states.items[idx].reservedInsets();
    }

    /// Marks `box_id` and all of its ancestors in `box_tree` as invalidated for localized re-layout.
    fn invalidateAncestorPath(*_, box_tree: *const BoxTree, start_box_id: u32): u32 {
        let count: u32 = 0;
        let cur: u32 = start_box_id;
        let guard: u32 = 0;
        while (cur != NULL_BOX_ID && box_tree.isValid(cur) && guard < TP_MAX_LAYOUT_DEPTH) : (guard += 1) {
            const idx = @as(usize, cur);
            if (idx < _.states.items.len && !_.states.items[idx].invalidated) {
                _.states.items[idx].invalidated = true;
                count += 1;
            }
            cur = box_tree.nodes.items[idx].parent;
        }
        return count;
    }

    /// Inspects post-pass scroll metrics for every `overflow: auto` container.
    /// If any container overflows along an `auto` axis whose scrollbar is not yet revealed,
    /// reveals the scrollbar, updates its reserved gutter thickness, invalidates its ancestor
    /// path, and returns `true` to request a localized follow-up layout pass.
    fn detectOverflowAndReveal(
        *_,
        box_tree: *const BoxTree,
        styles: []const stylo.ComputedValues,
        layout_tree: *const MoliLayoutTree,
        box_to_lbox: []const u32,
        diag: *PassDiagnostics,
    ): bool! {
        if (_.scrollbars_hidden) {
            _.converged = true;
            return false;
        }

        _.changed_boxes.clearRetainingCapacity();
        // Reset per-round invalidation flags.
        let r_i: usize = 0;
        while (r_i < _.states.items.len) : (r_i += 1) {
            _.states.items[r_i].invalidated = false;
        }

        let any_changed: bool = false;
        let bid: usize = 1;
        while (bid < box_tree.nodes.items.len && bid < _.states.items.len && bid < box_to_lbox.len) : (bid += 1) {
            let st = *_.states.items[bid];
            if (!st.auto_x && !st.auto_y) {
                continue;
            }
            if (st.thickness <= 0.0) {
                continue;
            }
            const lbox_id = box_to_lbox[bid];
            if (lbox_id == NULL_BOX || @as(usize, lbox_id) >= layout_tree.boxes.items.len) {
                continue;
            }
            const lbox = &layout_tree.boxes.items[@as(usize, lbox_id)];
            const overflows_x: bool = lbox.scroll.scroll_width > lbox.scroll.client_width + TP_SCROLLBAR_OVERFLOW_EPSILON;
            const overflows_y: bool = lbox.scroll.scroll_height > lbox.scroll.client_height + TP_SCROLLBAR_OVERFLOW_EPSILON;

            let box_changed: bool = false;
            if (st.auto_x && overflows_x && !st.revealed_x) {
                st.revealed_x = true;
                box_changed = true;
            }
            if (st.auto_y && overflows_y && !st.revealed_y) {
                st.revealed_y = true;
                box_changed = true;
            }

            if (box_changed) {
                const node = &box_tree.nodes.items[bid];
                let width_kind: stylo.ScrollbarWidthKind = .Auto;
                let is_rtl: bool = false;
                if (cv := tp_getComputedValues(styles, node.dom_node)) {
                    width_kind = cv.containment.scrollbar_width;
                    is_rtl = cv.inherited_box.direction == .Rtl;
                }
                const res = computeScrollbarReservation(
                    LayoutRect.new(0.0, 0.0, 100.0, 100.0),
                    if (st.revealed_x) 200.0 else 100.0,
                    if (st.revealed_y) 200.0 else 100.0,
                    0.0,
                    0.0,
                    node.style.overflow_x,
                    node.style.overflow_y,
                    width_kind,
                    st.stable_gutter,
                    is_rtl,
                );
                st.reserved_right = if (is_rtl) res.inline_start else res.inline_end;
                st.reserved_bottom = res.block_end;
                st.reserved_left = if (is_rtl) res.inline_end else res.inline_start;
                st.reserved_top = 0.0;

                const bid_u32: u32 = @as(u32, @intCast(bid));
                _.changed_boxes.append(_.allocator, bid_u32)?;
                const inv_cnt = _.invalidateAncestorPath(box_tree, bid_u32);
                diag.scrollbar_invalidated_nodes += inv_cnt;
                diag.scrollbar_containers_triggered += 1;
                if (bid_u32 == box_tree.root) {
                    _.viewport_revealed_x = st.revealed_x;
                    _.viewport_revealed_y = st.revealed_y;
                }
                any_changed = true;
            }
        }

        if (!any_changed) {
            _.converged = true;
        }
        return any_changed;
    }
}

// ----------------------------------------------------------------------------
// CSS Subpixel Rounding (`taffy_tree.rs::round_layout_to_css_subpixels`)
// ----------------------------------------------------------------------------

/// Rounds a single float to the nearest 1/64 CSS pixel subpixel grid unit.
fn tp_roundToSubpixel(val: f32): f32 {
    if (!std.math.isFinite(val)) {
        return 0.0;
    }
    const v64: f64 = @floatCast(val);
    const scale64: f64 = @floatCast(TP_SUBPIXELS_PER_CSS_PIXEL);
    const rounded: f64 = @round(v64 * scale64) / scale64;
    const out: f32 = @floatCast(rounded);
    return out;
}

/// Cumulative-edge CSS subpixel rounding pass (1:1 port of `taffy_tree.rs::CssSubpixelRoundTree`).
/// Rounds both start and end edges in document coordinates and derives rounded width/height
/// as `round(x + w) - round(x)` so adjacent siblings share exact subpixel boundaries.
fn tp_roundSubtreeToSubpixelsRec(
    layout_tree: *MoliLayoutTree,
    lbox_id: u32,
    depth: u32,
) {
    if (lbox_id == NULL_BOX || @as(usize, lbox_id) >= layout_tree.boxes.items.len || depth >= TP_MAX_LAYOUT_DEPTH) {
        return;
    }
    let b = *layout_tree.boxes.items[@as(usize, lbox_id)];
    const rx0 = tp_roundToSubpixel(b.border_box.x);
    const ry0 = tp_roundToSubpixel(b.border_box.y);
    const rx1 = tp_roundToSubpixel(b.border_box.x + b.border_box.width);
    const ry1 = tp_roundToSubpixel(b.border_box.y + b.border_box.height);

    b.border_box.x = rx0;
    b.border_box.y = ry0;
    b.border_box.width = tp_nonNegative(rx1 - rx0);
    b.border_box.height = tp_nonNegative(ry1 - ry0);
    b.syncBoxesFromBorderBox();

    let child_id = b.first_child;
    while (child_id != NULL_BOX) {
        tp_roundSubtreeToSubpixelsRec(layout_tree, child_id, depth + 1);
        child_id = layout_tree.boxes.items[@as(usize, child_id)].next_sibling;
    }
}

/// Applies 1/64 CSS pixel subpixel rounding across the entire `MoliLayoutTree`.
pub fn roundLayoutToCssSubpixels(layout_tree: *MoliLayoutTree, diag: *PassDiagnostics) {
    if (layout_tree.root_box != NULL_BOX) {
        tp_roundSubtreeToSubpixelsRec(layout_tree, layout_tree.root_box, 0);
        diag.record(layout_tree.allocator, .SubpixelRoundingApplied, layout_tree.root_box, 0, 0);
    }
}

// ----------------------------------------------------------------------------
// Outside List Markers & Form Control Content Finalizers (`taffy_tree.rs`)
// ----------------------------------------------------------------------------

/// Finds the nearest `display: list-item` ancestor of `box_id`
/// (1:1 port of `taffy_tree.rs::nearest_list_item_ancestor`).
fn tp_nearestListItemAncestor(box_tree: *const BoxTree, box_id: u32): u32 {
    let cur: u32 = box_tree.nodes.items[@as(usize, box_id)].parent;
    let guard: u32 = 0;
    while (cur != NULL_BOX_ID && box_tree.isValid(cur) && guard < TP_MAX_LAYOUT_DEPTH) : (guard += 1) {
        const node = &box_tree.nodes.items[@as(usize, cur)];
        if (node.style.display == .ListItem || node.is_list_item) {
            return cur;
        }
        cur = node.parent;
    }
    return NULL_BOX_ID;
}

/// Positions `list-style-position: outside` markers immediately outside the inline-start
/// edge of their owning list item's first line box
/// (1:1 port of `taffy_tree.rs::finish_outside_list_markers`).
pub fn finishOutsideListMarkers(
    box_tree: *const BoxTree,
    styles: []const stylo.ComputedValues,
    layout_tree: *MoliLayoutTree,
    box_to_lbox: []const u32,
) {
    let bid: usize = 1;
    while (bid < box_tree.nodes.items.len && bid < box_to_lbox.len) : (bid += 1) {
        const node = &box_tree.nodes.items[bid];
        if (node.kind != .ListMarker || !node.outside_list_marker) {
            continue;
        }
        const marker_lbox_id = box_to_lbox[bid];
        if (marker_lbox_id == NULL_BOX || @as(usize, marker_lbox_id) >= layout_tree.boxes.items.len) {
            continue;
        }
        const list_item_bid = tp_nearestListItemAncestor(box_tree, @as(u32, @intCast(bid)));
        if (list_item_bid == NULL_BOX_ID || @as(usize, list_item_bid) >= box_to_lbox.len) {
            continue;
        }
        const li_lbox_id = box_to_lbox[@as(usize, list_item_bid)];
        if (li_lbox_id == NULL_BOX || @as(usize, li_lbox_id) >= layout_tree.boxes.items.len) {
            continue;
        }
        const li_box = layout_tree.boxes.items[@as(usize, li_lbox_id)];
        let is_rtl: bool = false;
        const li_node = &box_tree.nodes.items[@as(usize, list_item_bid)];
        if (cv := tp_getComputedValues(styles, li_node.dom_node)) {
            is_rtl = cv.inherited_box.direction == .Rtl;
        }

        let marker = *layout_tree.boxes.items[@as(usize, marker_lbox_id)];
        const gap: f32 = tp_maxF32(node.style.font_size * 0.35, 4.0);
        if (is_rtl) {
            marker.border_box.x = li_box.border_box.x + li_box.border_box.width + gap;
        } else {
            marker.border_box.x = li_box.border_box.x - marker.border_box.width - gap;
        }
        marker.border_box.y = li_box.content_box.y;
        marker.syncBoxesFromBorderBox();
    }
}

/// Centers inner label/content boxes vertically within HTML form control containers
/// (`<button>`, `<input>`, `<select>`) (1:1 port of `taffy_tree.rs::finish_form_control_contents`).
pub fn finishFormControlContents(
    box_tree: *const BoxTree,
    layout_tree: *MoliLayoutTree,
    box_to_lbox: []const u32,
) {
    let bid: usize = 1;
    while (bid < box_tree.nodes.items.len && bid < box_to_lbox.len) : (bid += 1) {
        const node = &box_tree.nodes.items[bid];
        if (!tp_eqlIgnoreCaseAscii(node.tag_name, "button")
            && !tp_eqlIgnoreCaseAscii(node.tag_name, "input")
            && !tp_eqlIgnoreCaseAscii(node.tag_name, "select"))
        {
            continue;
        }
        const ctrl_lbox_id = box_to_lbox[bid];
        if (ctrl_lbox_id == NULL_BOX || @as(usize, ctrl_lbox_id) >= layout_tree.boxes.items.len) {
            continue;
        }
        const ctrl = layout_tree.boxes.items[@as(usize, ctrl_lbox_id)];
        if (ctrl.first_child == NULL_BOX) {
            continue;
        }
        // Compute bounding vertical span of direct children.
        let min_y: f32 = std.math.inf(f32);
        let max_y: f32 = -std.math.inf(f32);
        let cid = ctrl.first_child;
        while (cid != NULL_BOX) {
            const c = layout_tree.boxes.items[@as(usize, cid)];
            if (c.border_box.y < min_y) {
                min_y = c.border_box.y;
            }
            const cb = c.border_box.y + c.border_box.height;
            if (cb > max_y) {
                max_y = cb;
            }
            cid = c.next_sibling;
        }
        if (!std.math.isFinite(min_y) || !std.math.isFinite(max_y)) {
            continue;
        }
        const children_h = tp_nonNegative(max_y - min_y);
        const target_y = ctrl.content_box.y + tp_nonNegative(ctrl.content_box.height - children_h) * 0.5;
        const dy = target_y - min_y;
        if (dy != 0.0 && @abs(dy) > 0.01) {
            let cid2 = ctrl.first_child;
            while (cid2 != NULL_BOX) {
                shiftSubtreeGeometry(layout_tree, cid2, 0.0, dy, 0);
                cid2 = layout_tree.boxes.items[@as(usize, cid2)].next_sibling;
            }
        }
    }
}

// ============================================================================
// Section 6: Unified Moli Layout Pass Orchestrator (`pass.rs` + `taffy_tree.rs`)
// ============================================================================

/// Final owned output returned by `runMoliLayoutPass` and `runMoliLayoutPassWithConfig`.
/// Bundles the projected `MoliLayoutTree`, resolved `PositionedScopeGraph`, per-box `BaselineSet`
/// table, `AutoScrollbarFeedbackPass` state, and `PassDiagnostics`.
pub struct MoliPassOutput {
    layout_tree: MoliLayoutTree,
    positioned_graph: PositionedScopeGraph,
    diagnostics: PassDiagnostics = PassDiagnostics{},
    baselines: std.ArrayListUnmanaged(BaselineSet) = std.ArrayListUnmanaged(BaselineSet).empty,
    definite_states: std.ArrayListUnmanaged(DefiniteSizeState) = std.ArrayListUnmanaged(DefiniteSizeState).empty,
    box_to_lbox: std.ArrayListUnmanaged(u32) = std.ArrayListUnmanaged(u32).empty,
    scrollbar_pass: AutoScrollbarFeedbackPass,
    allocator: std.mem.Allocator,

    fn deinit(*_) {
        _.layout_tree.deinit();
        _.positioned_graph.deinit();
        _.diagnostics.deinit(_.allocator);
        _.baselines.deinit(_.allocator);
        _.definite_states.deinit(_.allocator);
        _.box_to_lbox.deinit(_.allocator);
        _.scrollbar_pass.deinit();
    }

    /// Looks up the `MoliLayoutTree` box ID corresponding to a `BoxTree` box ID.
    fn layoutBoxForBoxTreeId(box_id: u32): u32 {
        const idx = @as(usize, box_id);
        if (idx >= _.box_to_lbox.items.len) {
            return NULL_BOX;
        }
        return _.box_to_lbox.items[idx];
    }

    /// Returns the propagated first/last baseline set for `box_id`.
    fn baselineForBox(box_id: u32): BaselineSet {
        const idx = @as(usize, box_id);
        if (idx >= _.baselines.items.len) {
            return BaselineSet.empty();
        }
        return _.baselines.items[idx];
    }

    /// Returns the resolved percentage-height definiteness state for `box_id`.
    fn definiteStateForBox(box_id: u32): DefiniteSizeState {
        const idx = @as(usize, box_id);
        if (idx >= _.definite_states.items.len) {
            return DefiniteSizeState{};
        }
        return _.definite_states.items[idx];
    }
}

/// Internal pass-local context bridging `BoxTree`, `taffy.TaffyTree`, `OwnedGridTrackArena`,
/// `AutoScrollbarFeedbackPass`, and `DefiniteSizeState` propagation during a single numeric pass.
struct TaffyPassContext {
    allocator: std.mem.Allocator,
    box_tree: *const BoxTree,
    styles: []const stylo.ComputedValues,
    taffy_tree: taffy.TaffyTree,
    box_to_taffy: std.ArrayListUnmanaged(u32) = std.ArrayListUnmanaged(u32).empty,
    grid_arena: OwnedGridTrackArena = OwnedGridTrackArena{},
    viewport_w: f32 = 1280.0,
    viewport_h: f32 = 800.0,

    fn deinit(*_) {
        _.taffy_tree.deinit();
        _.box_to_taffy.deinit(_.allocator);
        _.grid_arena.deinit(_.allocator);
    }

    fn resetForFollowupPass(*_)! {
        _.taffy_tree.deinit();
        _.taffy_tree = taffy.TaffyTree.initWithAllocator(_.allocator);
        _.grid_arena.deinit(_.allocator);
        _.grid_arena = OwnedGridTrackArena{};
        let i: usize = 0;
        while (i < _.box_to_taffy.items.len) : (i += 1) {
            _.box_to_taffy.items[i] = TP_NULL_TAFFY_NODE;
        }
    }
}

/// Maps `BoxKind` + `LayoutDisplay` to `MoliLayoutTree`'s `LayoutNodeKind`.
fn tp_mapBoxKindToLayoutKind(kind: BoxKind, display: LayoutDisplay): LayoutNodeKind {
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

/// Extracts the 6-element affine 2D transform matrix `[a, b, c, d, e, f]` from `ResolvedLayoutStyle`.
fn tp_extractTransformArray(style: *const ResolvedLayoutStyle): [6]f32 {
    if (t := style.transform_2d) {
        const m: [6]f32 = [t.a, t.b, t.c, t.d, t.e, t.f];
        return m;
    }
    const id: [6]f32 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    return id;
}

/// Top-down propagation of `DefiniteSizeState` across the entire `BoxTree`.
/// Records for every box whether its percentage height basis is definite per CSS 2.1 §10.5.
fn tp_propagateDefiniteStatesRec(
    box_tree: *const BoxTree,
    styles: []const stylo.ComputedValues,
    states: *std.ArrayListUnmanaged(DefiniteSizeState),
    box_id: u32,
    parent_state: DefiniteSizeState,
    parent_display: LayoutDisplay,
    parent_flex_is_column: bool,
    parent_flex_is_nowrap: bool,
    parent_align_items: stylo.AlignKind,
    is_root: bool,
    depth: u32,
) {
    if (!box_tree.isValid(box_id) || depth >= TP_MAX_LAYOUT_DEPTH) {
        return;
    }
    const node = &box_tree.nodes.items[@as(usize, box_id)];
    const cv_opt = tp_getComputedValues(styles, node.dom_node);

    const cur_state = resolveDefinitePercentageBasis(
        node,
        cv_opt,
        parent_state,
        parent_display,
        parent_flex_is_column,
        parent_flex_is_nowrap,
        parent_align_items,
        null,
        null,
        is_root,
    );
    states.items[@as(usize, box_id)] = cur_state;

    // Extract container properties for direct children.
    let flex_col: bool = false;
    let flex_nowrap: bool = true;
    let align_items: stylo.AlignKind = .Stretch;
    if (cv := cv_opt) {
        flex_col = cv.flex_grid.flex_direction == .Column || cv.flex_grid.flex_direction == .ColumnReverse;
        flex_nowrap = cv.flex_grid.flex_wrap == .NoWrap;
        align_items = cv.flex_grid.align_items;
    }

    let child_id = node.first_child;
    while (child_id != NULL_BOX_ID) {
        tp_propagateDefiniteStatesRec(
            box_tree,
            styles,
            states,
            child_id,
            cur_state,
            node.style.display,
            flex_col,
            flex_nowrap,
            align_items,
            false,
            depth + 1,
        );
        child_id = box_tree.nodes.items[@as(usize, child_id)].next_sibling;
    }
}

/// Applies scrollbar gutter reservations from `scrollbar_pass` to a container's `taffy.Style`
/// by adding reserved scrollbar thickness into its Taffy padding insets so children shrink
/// inside the reduced scrollport (`pass.rs` + `taffy_tree.rs::get_scrollbar_insets`).
fn tp_applyScrollbarInsetsToTaffyStyle(style: *taffy.Style, reserved: EdgeSizes) {
    if (reserved.right > 0.0) {
        const cur_r = style.padding.right.resolve(0.0) ?? 0.0;
        style.padding.right = taffy.LengthPercentage.length(tp_nonNegative(cur_r) + reserved.right);
    }
    if (reserved.bottom > 0.0) {
        const cur_b = style.padding.bottom.resolve(0.0) ?? 0.0;
        style.padding.bottom = taffy.LengthPercentage.length(tp_nonNegative(cur_b) + reserved.bottom);
    }
    if (reserved.left > 0.0) {
        const cur_l = style.padding.left.resolve(0.0) ?? 0.0;
        style.padding.left = taffy.LengthPercentage.length(tp_nonNegative(cur_l) + reserved.left);
    }
    if (reserved.top > 0.0) {
        const cur_t = style.padding.top.resolve(0.0) ?? 0.0;
        style.padding.top = taffy.LengthPercentage.length(tp_nonNegative(cur_t) + reserved.top);
    }
}

/// Applies percentage-height indefiniteness fallback (CSS 2.1 §10.5):
/// when a box declares a percentage height (`height: N%`) and its `DefiniteSizeState`
/// determined that the percentage basis is indefinite, resets `style.size.height` to `AUTO`
/// so Taffy does not resolve it against an indefinite parent height.
fn tp_enforcePercentageHeightDefiniteness(
    style: *taffy.Style,
    cv_opt: (*const stylo.ComputedValues)?,
    def_state: DefiniteSizeState,
) {
    if (cv := cv_opt) {
        if (tp_dimIsPercent(cv.box.height) && !def_state.height_definite) {
            style.size.height = taffy.Dimension.auto();
        }
    }
}

/// Measures a leaf node (`Text`, `GeneratedContent`, `ListMarker`, `Replaced`) and writes
/// concrete dimensions into `style.size` when `AUTO`.
fn tp_applyLeafIntrinsicSizing(
    ctx: *TaffyPassContext,
    box_id: u32,
    node: *const BoxNode,
    style: *taffy.Style,
    avail_w: f32,
    avail_h: f32?,
    diag: *PassDiagnostics,
) {
    if (node.kind == .Text || node.kind == .GeneratedContent) {
        diag.inline_boxes_measured += 1;
        const pair = tp_measureTextIntrinsicWidths(node.text_slice, &node.style.parley_style, .Normal);
        const eff_w = if (avail_w > 0.0) tp_minF32(pair.max_content, tp_maxF32(pair.min_content, avail_w)) else pair.max_content;
        const line_h = tp_maxF32(node.style.line_height, node.style.font_size * 1.2);
        let eff_h = line_h;
        if (eff_w > 0.0 && pair.max_content > eff_w + 0.5) {
            const lines_f = @ceil(pair.max_content / eff_w);
            eff_h = tp_maxF32(lines_f, 1.0) * line_h;
        }
        if (node.text_slice.len == 0) {
            eff_h = 0.0;
        }
        if (style.size.width.isAuto()) {
            style.size.width = taffy.Dimension.length(tp_nonNegative(eff_w));
        }
        if (style.size.height.isAuto()) {
            style.size.height = taffy.Dimension.length(tp_nonNegative(eff_h));
        }
        return;
    }

    if (node.kind == .ListMarker) {
        diag.inline_boxes_measured += 1;
        const marker_w = if (node.text_slice.len > 0)
            measureTextSliceWidth(node.text_slice, &node.style.parley_style, 0.0, 8.0, node.style.parley_style.is_monospace)
        else
            node.style.font_size * 0.6;
        const marker_h = tp_maxF32(node.style.line_height, node.style.font_size * 1.2);
        if (style.size.width.isAuto()) {
            style.size.width = taffy.Dimension.length(tp_nonNegative(marker_w));
        }
        if (style.size.height.isAuto()) {
            style.size.height = taffy.Dimension.length(tp_nonNegative(marker_h));
        }
        return;
    }

    if (node.kind == .Replaced) {
        const rep_pair = tp_measureReplacedIntrinsicWidths(node, avail_h);
        const rep_w = rep_pair.max_content;
        const rep_h = computeBoxIntrinsicHeight(ctx.box_tree, box_id, rep_w, 0);
        if (style.size.width.isAuto()) {
            style.size.width = taffy.Dimension.length(tp_nonNegative(rep_w));
        }
        if (style.size.height.isAuto()) {
            style.size.height = taffy.Dimension.length(tp_nonNegative(rep_h));
        }
    }
}

/// Recursively builds the `taffy.TaffyTree` subtree in post-order from `BoxTree`,
/// applying:
/// - Root viewport width default
/// - CSS 2.1 §10.5 percentage height definiteness enforcement
/// - Auto-scrollbar gutter inset deduction
/// - CSS Grid template track & area injection
/// - Atomic inline (`inline-block`/`inline-flex`/`inline-grid`) fit-content width probing
/// - Leaf text / list-marker / replaced intrinsic sizing
fn tp_buildTaffySubtreeRec(
    ctx: *TaffyPassContext,
    definite_states: []const DefiniteSizeState,
    scrollbar_pass: *const AutoScrollbarFeedbackPass,
    diag: *PassDiagnostics,
    box_id: u32,
    parent_avail_w: f32,
    parent_avail_h: f32?,
    depth: u32,
): taffy.NodeId! {
    if (depth > diag.max_depth_reached) {
        diag.max_depth_reached = depth;
    }
    const node = &ctx.box_tree.nodes.items[@as(usize, box_id)];
    const cv_opt = tp_getComputedValues(ctx.styles, node.dom_node);
    const def_state = if (@as(usize, box_id) < definite_states.len)
        definite_states[@as(usize, box_id)]
    else
        DefiniteSizeState{};

    let style: taffy.Style = node.style.taffy_style;

    // 1. Root initial containing block defaults to viewport width when width is `auto`.
    if (box_id == ctx.box_tree.root && style.size.width.isAuto()) {
        style.size.width = taffy.Dimension.length(ctx.viewport_w);
    }

    // 2. Enforce CSS 2.1 §10.5 percentage height indefiniteness fallback.
    tp_enforcePercentageHeightDefiniteness(&style, cv_opt, def_state);

    // 3. Deduct active scrollbar gutter reservations into container padding.
    const reserved = scrollbar_pass.getReservedInsets(box_id);
    if (reserved.right > 0.0 || reserved.bottom > 0.0 || reserved.left > 0.0 || reserved.top > 0.0) {
        tp_applyScrollbarInsetsToTaffyStyle(&style, reserved);
    }

    // 4. Inject CSS Grid template tracks & areas when container is a Grid.
    if (node.style.display.isGridContainer()) {
        if (cv := cv_opt) {
            injectGridTracksAndAreas(ctx.allocator, &ctx.grid_arena, &style, cv, null)?;
            diag.grid_containers_resolved += 1;
        }
    }

    // 5. Atomic inline (`inline-block`, `inline-flex`, `inline-grid`, `inline-table`)
    //    fit-content width selection (`intrinsic.rs::compute_atomic_inline_layout`).
    const is_atomic_inline: bool = node.kind != .Replaced
        && (node.style.display == .InlineBlock
            || node.style.display == .InlineFlex
            || node.style.display == .InlineGrid
            || node.style.display == .InlineTable);
    if (is_atomic_inline && style.size.width.isAuto() && parent_avail_w > 0.0) {
        const ml = style.margin.left.resolve(parent_avail_w) ?? 0.0;
        const mr = style.margin.right.resolve(parent_avail_w) ?? 0.0;
        const fit_w = computeAtomicInlineFitWidth(
            ctx.allocator,
            ctx.box_tree,
            box_id,
            parent_avail_w,
            parent_avail_h,
            ml + mr,
        );
        diag.intrinsic_width_probes += 1;
        style.size.width = taffy.Dimension.length(tp_nonNegative(fit_w));
    }

    // Determine available width/height for child subtree.
    let cur_avail_w = parent_avail_w;
    if (dw := def_state.child_width_basis) {
        cur_avail_w = tp_nonNegative(dw - reserved.horizontal());
    } else if (rw := style.size.width.resolve(parent_avail_w)) {
        if (std.math.isFinite(rw) && rw >= 0.0) {
            cur_avail_w = tp_nonNegative(rw - reserved.horizontal());
        }
    }
    let cur_avail_h: f32? = def_state.child_height_basis;
    if (ch := cur_avail_h) {
        cur_avail_h = tp_nonNegative(ch - reserved.vertical());
    }

    // 6. Recursively mirror children unless depth limit reached or node is Replaced/Size-Contained leaf.
    let child_taffy_ids = std.ArrayListUnmanaged(taffy.NodeId).empty;
    defer child_taffy_ids.deinit(ctx.allocator);

    if (depth >= TP_MAX_LAYOUT_DEPTH) {
        diag.record(ctx.allocator, .MaxDepthClamped, box_id, @as(i32, @intCast(depth)), 0);
    } else if (node.kind != .Replaced) {
        let child_id = node.first_child;
        while (child_id != NULL_BOX_ID) {
            const c_tid = tp_buildTaffySubtreeRec(
                ctx,
                definite_states,
                scrollbar_pass,
                diag,
                child_id,
                cur_avail_w,
                cur_avail_h,
                depth + 1,
            )?;
            child_taffy_ids.append(ctx.allocator, c_tid)?;
            child_id = ctx.box_tree.nodes.items[@as(usize, child_id)].next_sibling;
        }
    }

    // 7. Measure leaf boxes (`Text`, `GeneratedContent`, `ListMarker`, `Replaced`).
    if (node.kind == .Text || node.kind == .GeneratedContent || node.kind == .ListMarker || node.kind == .Replaced) {
        tp_applyLeafIntrinsicSizing(ctx, box_id, node, &style, cur_avail_w, cur_avail_h, diag);
    }

    const tid = if (child_taffy_ids.items.len == 0)
        ctx.taffy_tree.newLeaf(style)?
    else
        ctx.taffy_tree.newWithChildren(style, child_taffy_ids.items)?;

    ctx.box_to_taffy.items[@as(usize, box_id)] = tid;
    diag.taffy_nodes_built += 1;
    return tid;
}

/// Recursively projects solved `taffy.Layout` nodes into `MoliLayoutTree` in viewport coordinates,
/// recording `box_to_lbox` mappings, stacking context flags, overflow clipping flags, and
/// scrollbar-adjusted client dimensions.
fn tp_projectTaffySubtreeRec(
    ctx: *const TaffyPassContext,
    scrollbar_pass: *const AutoScrollbarFeedbackPass,
    layout_tree: *MoliLayoutTree,
    box_to_lbox: *std.ArrayListUnmanaged(u32),
    box_id: u32,
    parent_lbox_id: u32,
    parent_x: f32,
    parent_y: f32,
    parent_display: LayoutDisplay,
    is_root: bool,
    depth: u32,
)! {
    if (!ctx.box_tree.isValid(box_id) || depth >= TP_MAX_LAYOUT_DEPTH) {
        return;
    }
    const tid = ctx.box_to_taffy.items[@as(usize, box_id)];
    if (tid == TP_NULL_TAFFY_NODE) {
        return;
    }

    const node = &ctx.box_tree.nodes.items[@as(usize, box_id)];
    const t_layout = ctx.taffy_tree.layout(tid)?;

    const abs_x: f32 = parent_x + t_layout.location.x;
    const abs_y: f32 = parent_y + t_layout.location.y;

    const lkind = tp_mapBoxKindToLayoutKind(node.kind, node.style.display);
    const alloc_dom: u32 = if (!node.is_anonymous && node.dom_node != NULL_NODE)
        node.dom_node
    else
        NULL_DOM_NODE;

    const lbox_id = layout_tree.allocBox(alloc_dom, lkind)?;
    if (parent_lbox_id != NULL_BOX) {
        layout_tree.appendChild(parent_lbox_id, lbox_id);
    }
    if (!node.is_anonymous && node.dom_node != NULL_NODE) {
        layout_tree.bindDomNode(node.dom_node, lbox_id)?;
    }
    box_to_lbox.items[@as(usize, box_id)] = lbox_id;

    // Stacking context & containment determination (`style_bridge.cp`).
    const is_flex_or_grid_item: bool = parent_display.isFlexContainer() || parent_display.isGridContainer();
    const containment_eligible: bool = node.style.isEligibleForPaintOrLayoutContainment();
    const establishes_sc: bool = node.style.establishesStackingContext(
        is_root,
        is_flex_or_grid_item,
        containment_eligible,
    );

    const reserved = scrollbar_pass.getReservedInsets(box_id);
    const has_xform: bool = node.style.transform_2d != null;
    const xform_m: [6]f32 = tp_extractTransformArray(&node.style);

    let lbox = *layout_tree.boxes.items[@as(usize, lbox_id)];
    lbox.border_box = LayoutRect{
        x: abs_x,
        y: abs_y,
        width: t_layout.size.width,
        height: t_layout.size.height,
        visible: node.style.visible,
    };
    lbox.margin = EdgeSizes{
        top: t_layout.margin.top,
        right: t_layout.margin.right,
        bottom: t_layout.margin.bottom,
        left: t_layout.margin.left,
    };
    // Subtract scrollbar gutter reservation back out of authored padding for CSSOM box metrics,
    // while keeping `client_width`/`client_height` reduced by the scrollbar thickness.
    lbox.padding = EdgeSizes{
        top: tp_nonNegative(t_layout.padding.top - reserved.top),
        right: tp_nonNegative(t_layout.padding.right - reserved.right),
        bottom: tp_nonNegative(t_layout.padding.bottom - reserved.bottom),
        left: tp_nonNegative(t_layout.padding.left - reserved.left),
    };
    lbox.border = EdgeSizes{
        top: t_layout.border.top,
        right: t_layout.border.right,
        bottom: t_layout.border.bottom,
        left: t_layout.border.left,
    };
    lbox.syncBoxesFromBorderBox();

    // Reduce client_width/client_height by reserved scrollbar thickness (CSSOM View §6).
    lbox.scroll.client_width = tp_nonNegative(lbox.padding_box.width - reserved.horizontal());
    lbox.scroll.client_height = tp_nonNegative(lbox.padding_box.height - reserved.vertical());

    lbox.z_index = node.style.effectiveZIndex();
    lbox.establishes_stacking_context = establishes_sc;
    lbox.pointer_events = node.style.pointer_events;
    lbox.visible = node.style.visible;
    lbox.opacity = node.style.opacity;
    lbox.has_transform = has_xform;
    lbox.transform_matrix = xform_m;
    lbox.is_out_of_flow = node.style.out_of_flow;
    lbox.clips_overflow = node.style.clipsDescendantPaint(containment_eligible);
    lbox.scroll.overflow_x_clips = overflowClipsAxis(node.style.overflow_x);
    lbox.scroll.overflow_y_clips = overflowClipsAxis(node.style.overflow_y);

    let child_id = node.first_child;
    while (child_id != NULL_BOX_ID) {
        tp_projectTaffySubtreeRec(
            ctx,
            scrollbar_pass,
            layout_tree,
            box_to_lbox,
            child_id,
            lbox_id,
            abs_x,
            abs_y,
            node.style.display,
            false,
            depth + 1,
        )?;
        child_id = ctx.box_tree.nodes.items[@as(usize, child_id)].next_sibling;
    }
}

/// Refreshes scrollable overflow metrics bottom-up across all clipping/scroll containers.
fn tp_refreshScrollMetricsBottomUp(layout_tree: *MoliLayoutTree, diag: *PassDiagnostics) {
    const total = layout_tree.boxes.items.len;
    if (total <= 1) {
        return;
    }
    let idx: usize = total;
    while (idx > 1) {
        idx -= 1;
        const lbox_id: u32 = @as(u32, @intCast(idx));
        * = layout_tree.refreshScrollMetrics(lbox_id);
        if (layout_tree.boxes.items[idx].clipsAnyOverflow()) {
            diag.overflow_containers_refreshed += 1;
        }
    }
}

/// Executes a single numeric Taffy pass + viewport projection + positioned scope resolution +
/// relative offsets + scroll metrics refresh.
fn tp_executeSingleNumericPass(
    ctx: *TaffyPassContext,
    definite_states: []const DefiniteSizeState,
    scrollbar_pass: *const AutoScrollbarFeedbackPass,
    layout_tree: *MoliLayoutTree,
    box_to_lbox: *std.ArrayListUnmanaged(u32),
    positioned_graph: *PositionedScopeGraph,
    diag: *PassDiagnostics,
    config: MoliPassConfig,
)! {
    diag.pass_count += 1;

    // 1. Build Taffy tree & run Taffy layout solver.
    const root_tid = tp_buildTaffySubtreeRec(
        ctx,
        definite_states,
        scrollbar_pass,
        diag,
        ctx.box_tree.root,
        ctx.viewport_w,
        ctx.viewport_h,
        0,
    )?;

    const TSize = taffy.Size;
    const TAvail = taffy.AvailableSpace;
    const root_avail = TSize<TAvail>{
        width: TAvail.definite(ctx.viewport_w),
        height: TAvail.definite(ctx.viewport_h),
    };
    ctx.taffy_tree.computeLayout(root_tid, root_avail)?;

    // 2. Project solved Taffy tree into MoliLayoutTree.
    layout_tree.clear()?;
    let bi: usize = 0;
    while (bi < box_to_lbox.items.len) : (bi += 1) {
        box_to_lbox.items[bi] = NULL_BOX;
    }

    tp_projectTaffySubtreeRec(
        ctx,
        scrollbar_pass,
        layout_tree,
        box_to_lbox,
        ctx.box_tree.root,
        NULL_BOX,
        0.0,
        0.0,
        .Block,
        true,
        0,
    )?;

    // 3. Solve `position: absolute` / `fixed` boxes via PositionedScopeGraph + `solveAbsolutePositionedBox`.
    if (config.enable_positioned_solver && positioned_graph.count() > 0) {
        solvePositionedScopeGraph(
            ctx.allocator,
            ctx.box_tree,
            ctx.styles,
            layout_tree,
            box_to_lbox.items,
            positioned_graph,
            diag,
        );
    }

    // 4. Apply `position: relative` visual offsets.
    applyRelativeOffsetsPass(ctx.box_tree, ctx.styles, layout_tree, box_to_lbox.items);

    // 5. Refresh scroll overflow metrics bottom-up so auto-scrollbar detection has exact extents.
    tp_refreshScrollMetricsBottomUp(layout_tree, diag);
}

/// Configurable entry point for the full Moli layout pass pipeline.
/// Runs:
///   1. Top-down percentage-height definiteness propagation (`resolveDefinitePercentageBasis`).
///   2. Positioned scope containing-block graph construction (`buildPositionedScopeGraph`).
///   3. Auto-scrollbar reservation setup (`AutoScrollbarFeedbackPass`).
///   4. Pass 1 numeric Taffy layout + viewport projection + positioned solver + scroll refresh.
///   5. Up to `config.max_scrollbar_rounds` (default 2) localized auto-scrollbar convergence passes.
///   6. First/last baseline propagation (`propagateBoxBaselines`) with `overflow != visible` suppression.
///   7. Outside list markers, form control content centering, and 1/64 CSS px subpixel rounding.
pub fn runMoliLayoutPassWithConfig(
    allocator: std.mem.Allocator,
    box_tree: *const BoxTree,
    styles: []const stylo.ComputedValues,
    viewport_w: f32,
    viewport_h: f32,
    config: MoliPassConfig,
): MoliPassOutput! {
    const safe_vw = tp_nonNegative(viewport_w);
    const safe_vh = tp_nonNegative(viewport_h);
    const box_count = box_tree.nodes.items.len;

    let layout_tree = MoliLayoutTree.init(allocator, safe_vw, safe_vh)?;
    errdefer layout_tree.deinit();

    let positioned_graph = buildPositionedScopeGraph(allocator, box_tree, safe_vw, safe_vh)?;
    errdefer positioned_graph.deinit();

    let scrollbar_pass = AutoScrollbarFeedbackPass.init(
        allocator,
        box_count,
        config.scrollbars_hidden,
        config.max_scrollbar_rounds,
    )?;
    errdefer scrollbar_pass.deinit();

    let diag = PassDiagnostics{};
    errdefer diag.deinit(allocator);

    let baselines = std.ArrayListUnmanaged(BaselineSet).empty;
    errdefer baselines.deinit(allocator);

    let definite_states = std.ArrayListUnmanaged(DefiniteSizeState).empty;
    errdefer definite_states.deinit(allocator);

    let box_to_lbox = std.ArrayListUnmanaged(u32).empty;
    errdefer box_to_lbox.deinit(allocator);

    let i: usize = 0;
    while (i < box_count) : (i += 1) {
        definite_states.append(allocator, DefiniteSizeState{})?;
        box_to_lbox.append(allocator, NULL_BOX)?;
    }

    if (box_tree.root == NULL_BOX_ID || !box_tree.isValid(box_tree.root)) {
        return MoliPassOutput{
            layout_tree: layout_tree,
            positioned_graph: positioned_graph,
            diagnostics: diag,
            baselines: baselines,
            definite_states: definite_states,
            box_to_lbox: box_to_lbox,
            scrollbar_pass: scrollbar_pass,
            allocator: allocator,
        };
    }

    // Stage 1: Propagate CSS 2.1 §10.5 definite percentage-height states top-down.
    const vp_state = DefiniteSizeState.forViewport(safe_vw, safe_vh);
    tp_propagateDefiniteStatesRec(
        box_tree,
        styles,
        &definite_states,
        box_tree.root,
        vp_state,
        .Block,
        false,
        true,
        .Stretch,
        true,
        0,
    );

    // Stage 2: Prepare initial scrollbar gutter reservations (`overflow: scroll`, `scrollbar-gutter: stable`).
    scrollbar_pass.prepareInitialStates(box_tree, styles);

    // Stage 3: Initialize Taffy pass context.
    let ctx = TaffyPassContext{
        allocator: allocator,
        box_tree: box_tree,
        styles: styles,
        taffy_tree: taffy.TaffyTree.initWithAllocator(allocator),
        box_to_taffy: std.ArrayListUnmanaged(u32).empty,
        grid_arena: OwnedGridTrackArena{},
        viewport_w: safe_vw,
        viewport_h: safe_vh,
    };
    defer ctx.deinit();

    let bi: usize = 0;
    while (bi < box_count) : (bi += 1) {
        ctx.box_to_taffy.append(allocator, TP_NULL_TAFFY_NODE)?;
    }

    // Stage 4: Pass 1 numeric layout & projection.
    tp_executeSingleNumericPass(
        &ctx,
        definite_states.items,
        &scrollbar_pass,
        &layout_tree,
        &box_to_lbox,
        &positioned_graph,
        &diag,
        config,
    )?;

    // Stage 5: Auto-scrollbar convergence feedback loop (capped at `config.max_scrollbar_rounds`, default 2).
    if (config.enable_scrollbar_feedback && !config.scrollbars_hidden) {
        let round: u32 = 0;
        while (round < config.max_scrollbar_rounds) : (round += 1) {
            const needs_relayout = scrollbar_pass.detectOverflowAndReveal(
                box_tree,
                styles,
                &layout_tree,
                box_to_lbox.items,
                &diag,
            )?;
            if (!needs_relayout) {
                if (round > 0) {
                    diag.record(allocator, .ScrollbarFeedbackConverged, box_tree.root, @as(i32, @intCast(round)), 0);
                }
                break;
            }
            scrollbar_pass.rounds_executed += 1;
            diag.scrollbar_feedback_rounds += 1;
            diag.record(
                allocator,
                .ScrollbarFeedbackTriggered,
                box_tree.root,
                @as(i32, @intCast(round + 1)),
                @as(i32, @intCast(scrollbar_pass.changed_boxes.items.len)),
            );

            ctx.resetForFollowupPass()?;
            tp_executeSingleNumericPass(
                &ctx,
                definite_states.items,
                &scrollbar_pass,
                &layout_tree,
                &box_to_lbox,
                &positioned_graph,
                &diag,
                config,
            )?;
        }
        if (scrollbar_pass.rounds_executed >= config.max_scrollbar_rounds && !scrollbar_pass.converged) {
            diag.record(
                allocator,
                .ScrollbarFeedbackLimitReached,
                box_tree.root,
                @as(i32, @intCast(config.max_scrollbar_rounds)),
                0,
            );
        }
    }

    // Stage 6: First/last baseline propagation with `overflow != visible` suppression.
    if (config.enable_baseline_propagation) {
        propagateBoxBaselines(
            allocator,
            box_tree,
            &layout_tree,
            styles,
            box_to_lbox.items,
            &baselines,
            &diag,
        )?;
    }

    // Stage 7: Post-pass finalizers (outside list markers, form controls, 1/64 CSS px subpixel rounding).
    finishOutsideListMarkers(box_tree, styles, &layout_tree, box_to_lbox.items);
    finishFormControlContents(box_tree, &layout_tree, box_to_lbox.items);
    if (config.enable_subpixel_rounding) {
        roundLayoutToCssSubpixels(&layout_tree, &diag);
    }

    // Populate MoliLayoutTree summary telemetry.
    layout_tree.stats.taffy_nodes = diag.taffy_nodes_built;
    layout_tree.stats.inline_runs = diag.inline_boxes_measured;
    layout_tree.stats.reused_subtrees = diag.positioned_scopes_reused;

    return MoliPassOutput{
        layout_tree: layout_tree,
        positioned_graph: positioned_graph,
        diagnostics: diag,
        baselines: baselines,
        definite_states: definite_states,
        box_to_lbox: box_to_lbox,
        scrollbar_pass: scrollbar_pass,
        allocator: allocator,
    };
}

/// Unified default entry point for the Moli layout pass engine
/// (`taffy_tree.rs` + `pass.rs` + `intrinsic.rs` + `grid.rs`).
pub fn runMoliLayoutPass(
    allocator: std.mem.Allocator,
    box_tree: *const BoxTree,
    styles: []const stylo.ComputedValues,
    viewport_w: f32,
    viewport_h: f32,
): MoliPassOutput! {
    return runMoliLayoutPassWithConfig(
        allocator,
        box_tree,
        styles,
        viewport_w,
        viewport_h,
        MoliPassConfig{},
    );
}
