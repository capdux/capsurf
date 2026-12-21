// Source: 1:1 port from _ref/moli/moli-layout/src/{projection,projection/coordinates,projection/paint_space,projection/paint_view,projection/scroll,positioned,overflow,scrollbar}.rs | Synced: 2026-12-04
//
// Pure CP multi-coordinate-space projection, CSS 2.1 §10.3.7/§10.6.4 positioned
// box constraint solver, classic/Fluent scrollbar geometry & scrollbar-gutter
// reservation, dual Ink/Scrollable overflow accumulator, Blink-like PaintSpace
// subpixel snapping, and incremental scroll projection for CapSurf.

import * as stylo from "cap:css/stylo";
import { ManagedVec } from "cap:col";
import {
    MoliLayoutTree,
    LayoutBoxNode,
    LayoutNodeKind,
    LayoutPoint,
    LayoutSize,
    LayoutRect,
    LayoutQuad,
    LayoutTransform2D,
    EdgeSizes,
    ScrollMetrics,
    NULL_BOX,
    NULL_DOM_NODE,
} from "./layout_model.cp";
import {
    LayoutDisplay,
    LayoutPosition,
    classifyDisplay,
    classifyPosition,
} from "./style_bridge.cp";
import {
    StickyConstraints,
    computeStickyOffset,
    computeStickyOffsetWithMargins,
    applyStickyOffset,
} from "./paint_list.cp";

// ============================================================================
// Module Constants & Numeric Utilities
// ============================================================================

/// Classic desktop scrollbar track width (CSS px), matching Chromium/Linux default.
pub const CLASSIC_SCROLLBAR_THICKNESS: f32 = 15.0;
/// Thin scrollbar track width (`scrollbar-width: thin`) in CSS px.
pub const THIN_SCROLLBAR_THICKNESS: f32 = 8.0;
/// Minimum interactive thumb length (CSS px) for classic scrollbar reservation.
pub const MIN_SCROLLBAR_THUMB_LENGTH: f32 = 24.0;
/// Fluent scrollbar arrow button length at 15px reference thickness.
pub const FLUENT_SCROLLBAR_BUTTON_LENGTH: f32 = 18.0;
/// Fluent centered pill thumb cross-axis thickness at 15px reference thickness.
pub const FLUENT_SCROLLBAR_THUMB_THICKNESS: f32 = 9.0;
/// Fluent minimum thumb length at 15px reference thickness.
pub const FLUENT_SCROLLBAR_MINIMUM_THUMB_LENGTH: f32 = 17.0;
/// Default line scroll step (CSS px) for arrow button clicks.
pub const LINE_SCROLL_STEP: f32 = 40.0;

const PJ_EPSILON: f32 = 1.0e-5;
const PJ_MAX_DEPTH: u32 = 256;
const PJ_ID_MAT: [6]f32 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];

fn pj_minF32(a: f32, b: f32): f32 {
    return if (a < b) a else b;
}

fn pj_maxF32(a: f32, b: f32): f32 {
    return if (a > b) a else b;
}

fn pj_clampF32(val: f32, lo: f32, hi: f32): f32 {
    if (val < lo) return lo;
    if (val > hi) return hi;
    return val;
}

fn pj_nonNegative(v: f32): f32 {
    if (!std.math.isFinite(v) || v <= 0.0) {
        return 0.0;
    }
    return v;
}

fn pj_sanitizeF32(v: f32): f32 {
    return if (std.math.isFinite(v)) v else 0.0;
}

fn pj_hasArea(rect: LayoutRect): bool {
    return std.math.isFinite(rect.x)
        && std.math.isFinite(rect.y)
        && std.math.isFinite(rect.width)
        && std.math.isFinite(rect.height)
        && rect.width > 0.0
        && rect.height > 0.0;
}

fn pj_resolveDim(d: stylo.DimValue, basis: f32): f32? {
    switch (d.kind) {
        .Auto => return null,
        .Px => {
            if (!std.math.isFinite(d.value)) return null;
            return d.value;
        },
        .Percent => {
            if (!std.math.isFinite(basis) || !std.math.isFinite(d.value)) return null;
            const resolved = basis * (d.value / 100.0);
            if (!std.math.isFinite(resolved)) return null;
            return resolved;
        },
    }
}

fn pj_resolveNonNegDim(d: stylo.DimValue, basis: f32): f32? {
    if (v := pj_resolveDim(d, basis)) {
        return pj_nonNegative(v);
    }
    return null;
}

fn pj_styleIndexForBox(styles: []const stylo.ComputedValues, node: LayoutBoxNode): usize? {
    if (node.dom_node == NULL_DOM_NODE) {
        return null;
    }
    const idx: usize = @as(usize, node.dom_node);
    if (idx >= styles.len) {
        return null;
    }
    return idx;
}

fn pj_effectiveBorderWidths(styles: []const stylo.ComputedValues, node: LayoutBoxNode): EdgeSizes {
    if (sidx := pj_styleIndexForBox(styles, node)) {
        const cv = styles[sidx];
        const top = if (cv.mpb.border_top_style == .None || cv.mpb.border_top_style == .Hidden) 0.0 else pj_nonNegative(cv.mpb.border_top_width_px);
        const right = if (cv.mpb.border_right_style == .None || cv.mpb.border_right_style == .Hidden) 0.0 else pj_nonNegative(cv.mpb.border_right_width_px);
        const bottom = if (cv.mpb.border_bottom_style == .None || cv.mpb.border_bottom_style == .Hidden) 0.0 else pj_nonNegative(cv.mpb.border_bottom_width_px);
        const left = if (cv.mpb.border_left_style == .None || cv.mpb.border_left_style == .Hidden) 0.0 else pj_nonNegative(cv.mpb.border_left_width_px);
        return EdgeSizes{ top: top, right: right, bottom: bottom, left: left };
    }
    return node.border;
}

fn pj_boxLocalTransform(styles: []const stylo.ComputedValues, node: LayoutBoxNode): LayoutTransform2D {
    if (node.has_transform) {
        return node.transform2d();
    }
    if (sidx := pj_styleIndexForBox(styles, node)) {
        const cv = styles[sidx];
        if (cv.visual.has_transform) {
            const mat: [6]f32 = cv.visual.transform_matrix;
            return LayoutTransform2D{ m: mat };
        }
    }
    return LayoutTransform2D.identity();
}

fn pj_boxHasTransform(styles: []const stylo.ComputedValues, node: LayoutBoxNode): bool {
    if (node.has_transform) return true;
    if (sidx := pj_styleIndexForBox(styles, node)) {
        return styles[sidx].visual.has_transform;
    }
    return false;
}

// ============================================================================
// Subsystem A: CSS 2.1 §10.3.7 / §10.6.4 Absolute & Relative Positioning
// (1:1 port from _ref/moli/moli-layout/src/positioned.rs)
// ============================================================================

/// Logical edge along an axis used to interpret a static-position point.
pub enum LogicalStaticEdge: u8 {
    Start = 0,
    Center = 1,
    End = 2,
}

/// Physical horizontal edge denoted by a static-position x coordinate.
pub enum HorizontalStaticEdge: u8 {
    Left = 0,
    Center = 1,
    Right = 2,
}

/// Physical vertical edge denoted by a static-position y coordinate.
pub enum VerticalStaticEdge: u8 {
    Top = 0,
    Center = 1,
    Bottom = 2,
}

/// Physical static-position contract consumed by absolute positioning.
///
/// A point alone is insufficient: a centered point denotes the center of the
/// margin box, while an end point denotes its far edge. This is the same
/// distinction represented by Blink's `PhysicalStaticPosition`.
pub struct PhysicalStaticPosition {
    point: LayoutPoint = LayoutPoint{},
    horizontal_edge: HorizontalStaticEdge = .Left,
    vertical_edge: VerticalStaticEdge = .Top,

    static fn new(
        point: LayoutPoint,
        horizontal_edge: HorizontalStaticEdge,
        vertical_edge: VerticalStaticEdge,
    ): PhysicalStaticPosition {
        return PhysicalStaticPosition{
            point: point,
            horizontal_edge: horizontal_edge,
            vertical_edge: vertical_edge,
        };
    }

    fn relativeTo(origin: LayoutPoint): PhysicalStaticPosition {
        return PhysicalStaticPosition{
            point: LayoutPoint{
                x: _.point.x - origin.x,
                y: _.point.y - origin.y,
            },
            horizontal_edge: _.horizontal_edge,
            vertical_edge: _.vertical_edge,
        };
    }

    /// Computes the border-box origin implied by aligning the margin box of
    /// `(box_size, margin)` against this static-position edge.
    fn marginBoxOrigin(box_size: LayoutSize, margin: EdgeSizes): LayoutPoint {
        let x: f32 = 0.0;
        switch (_.horizontal_edge) {
            .Left => {
                x = _.point.x + margin.left;
            },
            .Center => {
                x = _.point.x - box_size.width / 2.0 + (margin.left - margin.right) / 2.0;
            },
            .Right => {
                x = _.point.x - box_size.width - margin.right;
            },
        }
        let y: f32 = 0.0;
        switch (_.vertical_edge) {
            .Top => {
                y = _.point.y + margin.top;
            },
            .Center => {
                y = _.point.y - box_size.height / 2.0 + (margin.top - margin.bottom) / 2.0;
            },
            .Bottom => {
                y = _.point.y - box_size.height - margin.bottom;
            },
        }
        return LayoutPoint{ x: x, y: y };
    }
}

/// Resolves the logical main-axis static edge for an absolutely positioned
/// child of a flex container (`positioned.rs::flex_main_axis_static_edge`).
pub fn flexMainAxisStaticEdge(justify_content: stylo.AlignKind, is_reverse: bool): LogicalStaticEdge {
    switch (justify_content) {
        .FlexEnd => {
            return if (is_reverse) .Start else .End;
        },
        .Center, .SpaceAround, .SpaceEvenly => {
            return .Center;
        },
        .Auto, .Stretch, .FlexStart, .Baseline, .SpaceBetween => {
            return if (is_reverse) .End else .Start;
        },
    }
}

/// Context for resolving the cross-axis static edge of an abspos flex child.
pub struct FlexCrossAxisStaticContext {
    align_self: stylo.AlignKind = .Auto,
    align_items: stylo.AlignKind = .Stretch,
    flex_wrap: stylo.FlexWrapKind = .NoWrap,
    overflows: bool = false,
    is_safe: bool = false,

    /// 1:1 port of `FlexCrossAxisStaticContext::resolve`.
    fn resolve(): LogicalStaticEdge {
        let alignment = if (_.align_self != .Auto) _.align_self else _.align_items;
        if (_.is_safe && _.overflows) {
            alignment = .FlexStart;
        }
        let is_wrap_reverse = (_.flex_wrap == .WrapReverse);
        if (is_wrap_reverse) {
            if (alignment == .FlexStart) {
                alignment = .FlexEnd;
            } else if (alignment == .FlexEnd) {
                alignment = .FlexStart;
            }
        }
        switch (alignment) {
            .Center => return .Center,
            .FlexEnd => return .End,
            .Stretch, .Auto => {
                if (is_wrap_reverse) {
                    return .End;
                }
                return .Start;
            },
            else => return .Start,
        }
    }
}

enum PhysicalAxisStaticEdge: u8 {
    Min = 0,
    Center = 1,
    Max = 2,
}

struct AxisStaticResult {
    offset: f32 = 0.0,
    edge: PhysicalAxisStaticEdge = .Min,
}

fn pj_physicalAxisStaticPosition(
    min_val: f32,
    size: f32,
    edge: LogicalStaticEdge,
    start_is_reversed: bool,
): AxisStaticResult {
    switch (edge) {
        .Center => {
            return AxisStaticResult{
                offset: min_val + size / 2.0,
                edge: .Center,
            };
        },
        .Start => {
            if (start_is_reversed) {
                return AxisStaticResult{ offset: min_val + size, edge: .Max };
            }
            return AxisStaticResult{ offset: min_val, edge: .Min };
        },
        .End => {
            if (start_is_reversed) {
                return AxisStaticResult{ offset: min_val, edge: .Min };
            }
            return AxisStaticResult{ offset: min_val + size, edge: .Max };
        },
    }
}

fn pj_isInlineFlowReversed(wm: stylo.WritingMode, dir: stylo.Direction): bool {
    // In horizontal-tb, RTL reverses the inline axis (right -> left).
    // In vertical-rl / vertical-lr, RTL reverses the vertical inline axis (bottom -> top).
    * = wm;
    return dir == .Rtl;
}

fn pj_isBlockFlowReversed(wm: stylo.WritingMode): bool {
    return wm == .VerticalRl;
}

/// Converts logical inline/block static edges inside a containing content box
/// into a `PhysicalStaticPosition` (`positioned.rs::physical_static_position_from_logical`).
pub fn physicalStaticPositionFromLogical(
    content_origin: LayoutPoint,
    content_size: LayoutSize,
    writing_mode: stylo.WritingMode,
    direction: stylo.Direction,
    inline_edge: LogicalStaticEdge,
    block_edge: LogicalStaticEdge,
): PhysicalStaticPosition {
    const inline_is_horizontal = (writing_mode == .HorizontalTb);
    const inline_start = if (inline_is_horizontal) content_origin.x else content_origin.y;
    const inline_size = if (inline_is_horizontal) content_size.width else content_size.height;
    const block_start = if (inline_is_horizontal) content_origin.y else content_origin.x;
    const block_size = if (inline_is_horizontal) content_size.height else content_size.width;

    const inline_res = pj_physicalAxisStaticPosition(
        inline_start,
        inline_size,
        inline_edge,
        pj_isInlineFlowReversed(writing_mode, direction),
    );
    const block_res = pj_physicalAxisStaticPosition(
        block_start,
        block_size,
        block_edge,
        pj_isBlockFlowReversed(writing_mode),
    );

    if (inline_is_horizontal) {
        let h_edge: HorizontalStaticEdge = .Left;
        switch (inline_res.edge) {
            .Min => { h_edge = .Left; },
            .Center => { h_edge = .Center; },
            .Max => { h_edge = .Right; },
        }
        let v_edge: VerticalStaticEdge = .Top;
        switch (block_res.edge) {
            .Min => { v_edge = .Top; },
            .Center => { v_edge = .Center; },
            .Max => { v_edge = .Bottom; },
        }
        return PhysicalStaticPosition.new(
            LayoutPoint{ x: inline_res.offset, y: block_res.offset },
            h_edge,
            v_edge,
        );
    }

    let h_edge: HorizontalStaticEdge = .Left;
    switch (block_res.edge) {
        .Min => { h_edge = .Left; },
        .Center => { h_edge = .Center; },
        .Max => { h_edge = .Right; },
    }
    let v_edge: VerticalStaticEdge = .Top;
    switch (inline_res.edge) {
        .Min => { v_edge = .Top; },
        .Center => { v_edge = .Center; },
        .Max => { v_edge = .Bottom; },
    }
    return PhysicalStaticPosition.new(
        LayoutPoint{ x: block_res.offset, y: inline_res.offset },
        h_edge,
        v_edge,
    );
}

/// Pair of resolved margins along a single physical axis (`start`, `end`).
pub struct AxisMargins {
    start: f32 = 0.0,
    end: f32 = 0.0,
}

/// Resolve auto margins in one physical axis of an absolutely positioned box.
///
/// CSS Positioned Layout only distributes auto margins when both insets in
/// the axis are definite. Inline-axis negative space preserves the dominant
/// start edge; block-axis negative space is shared between both margins.
/// 1:1 port of `positioned.rs::resolve_absolute_axis_margins`.
pub fn resolveAbsoluteAxisMargins(
    margin_start: f32?,
    margin_end: f32?,
    inset_start: f32?,
    inset_end: f32?,
    area_size: f32,
    box_size: f32,
    share_negative_space: bool,
    start_is_dominant: bool,
): AxisMargins {
    const resolved_ms: f32 = margin_start ?? 0.0;
    const resolved_me: f32 = margin_end ?? 0.0;

    if (inset_start == null || inset_end == null) {
        return AxisMargins{
            start: resolved_ms,
            end: resolved_me,
        };
    }

    const ins_s = inset_start.?;
    const ins_e = inset_end.?;
    const free_space = area_size - ins_s - ins_e - box_size - resolved_ms - resolved_me;

    if (margin_start != null && margin_end != null) {
        return AxisMargins{ start: resolved_ms, end: resolved_me };
    }
    if (margin_start == null && margin_end != null) {
        return AxisMargins{ start: free_space, end: resolved_me };
    }
    if (margin_start != null && margin_end == null) {
        return AxisMargins{ start: resolved_ms, end: free_space };
    }
    // Both margins are auto.
    if (free_space > 0.0 || share_negative_space) {
        const start = free_space / 2.0;
        return AxisMargins{
            start: start,
            end: free_space - start,
        };
    }
    if (start_is_dominant) {
        return AxisMargins{ start: 0.0, end: free_space };
    }
    return AxisMargins{ start: free_space, end: 0.0 };
}

/// Complete constraint inputs for solving an absolutely or fixed positioned box
/// per CSS 2.1 §10.3.7 / §10.3.8 / §10.6.4 / §10.6.5 and CSS Sizing 4.
pub struct PositionedConstraintInput {
    /// Containing block rectangle in parent/document CSS pixels.
    cb_rect: LayoutRect = LayoutRect{},
    /// Static position x coordinate in containing block space.
    static_x: f32 = 0.0,
    /// Static position y coordinate in containing block space.
    static_y: f32 = 0.0,
    /// Static horizontal alignment edge (defaults to Left).
    static_h_edge: HorizontalStaticEdge = .Left,
    /// Static vertical alignment edge (defaults to Top).
    static_v_edge: VerticalStaticEdge = .Top,
    /// CSS inset properties (`left`, `right`, `top`, `bottom`).
    left: stylo.DimValue = stylo.DimValue{},
    right: stylo.DimValue = stylo.DimValue{},
    top: stylo.DimValue = stylo.DimValue{},
    bottom: stylo.DimValue = stylo.DimValue{},
    /// CSS sizing properties (`width`, `height`, `min-*`, `max-*`).
    width: stylo.DimValue = stylo.DimValue{},
    height: stylo.DimValue = stylo.DimValue{},
    min_width: stylo.DimValue = stylo.DimValue{},
    min_height: stylo.DimValue = stylo.DimValue{},
    max_width: stylo.DimValue = stylo.DimValue{},
    max_height: stylo.DimValue = stylo.DimValue{},
    /// CSS margins (supporting `Length`, `Percent` against cb width, and `Auto`).
    margin_top: stylo.DimValue = stylo.DimValue{ kind: .Px, value: 0.0 },
    margin_right: stylo.DimValue = stylo.DimValue{ kind: .Px, value: 0.0 },
    margin_bottom: stylo.DimValue = stylo.DimValue{ kind: .Px, value: 0.0 },
    margin_left: stylo.DimValue = stylo.DimValue{ kind: .Px, value: 0.0 },
    /// Resolved border and padding edge sizes in CSS pixels.
    border: EdgeSizes = EdgeSizes{},
    padding: EdgeSizes = EdgeSizes{},
    /// Box-sizing model (`content-box` vs `border-box`).
    box_sizing: stylo.BoxSizingKind = .ContentBox,
    /// Intrinsic or shrink-to-fit content width/height in CSS pixels.
    intrinsic_w: f32 = 0.0,
    intrinsic_h: f32 = 0.0,
    /// Preferred aspect ratio (`width / height`), if specified or intrinsic.
    aspect_ratio: f32? = null,
    /// Containing block writing direction (`Ltr` / `Rtl`) for over-constrained tie-breaking.
    direction: stylo.Direction = .Ltr,
    /// Whether this box is a replaced element (e.g., `<img>`, `<canvas>`, `<video>`).
    is_replaced: bool = false,

    /// Builds a `PositionedConstraintInput` from `stylo.ComputedValues` and geometry context.
    static fn fromComputedValues(
        cv: *const stylo.ComputedValues,
        cb_rect: LayoutRect,
        static_x: f32,
        static_y: f32,
        intrinsic_w: f32,
        intrinsic_h: f32,
        is_replaced: bool,
    ): PositionedConstraintInput {
        const bw_t = if (cv.mpb.border_top_style == .None || cv.mpb.border_top_style == .Hidden) 0.0 else pj_nonNegative(cv.mpb.border_top_width_px);
        const bw_r = if (cv.mpb.border_right_style == .None || cv.mpb.border_right_style == .Hidden) 0.0 else pj_nonNegative(cv.mpb.border_right_width_px);
        const bw_b = if (cv.mpb.border_bottom_style == .None || cv.mpb.border_bottom_style == .Hidden) 0.0 else pj_nonNegative(cv.mpb.border_bottom_width_px);
        const bw_l = if (cv.mpb.border_left_style == .None || cv.mpb.border_left_style == .Hidden) 0.0 else pj_nonNegative(cv.mpb.border_left_width_px);

        return PositionedConstraintInput{
            cb_rect: cb_rect,
            static_x: static_x,
            static_y: static_y,
            static_h_edge: if (cv.inherited_box.direction == .Rtl) .Right else .Left,
            static_v_edge: .Top,
            left: cv.position.left,
            right: cv.position.right,
            top: cv.position.top,
            bottom: cv.position.bottom,
            width: cv.box.width,
            height: cv.box.height,
            min_width: cv.box.min_width,
            min_height: cv.box.min_height,
            max_width: cv.box.max_width,
            max_height: cv.box.max_height,
            margin_top: cv.mpb.margin_top,
            margin_right: cv.mpb.margin_right,
            margin_bottom: cv.mpb.margin_bottom,
            margin_left: cv.mpb.margin_left,
            border: EdgeSizes{ top: bw_t, right: bw_r, bottom: bw_b, left: bw_l },
            padding: EdgeSizes{
                top: pj_nonNegative(cv.mpb.padding_top_px),
                right: pj_nonNegative(cv.mpb.padding_right_px),
                bottom: pj_nonNegative(cv.mpb.padding_bottom_px),
                left: pj_nonNegative(cv.mpb.padding_left_px),
            },
            box_sizing: cv.box.box_sizing,
            intrinsic_w: intrinsic_w,
            intrinsic_h: intrinsic_h,
            aspect_ratio: cv.containment.aspect_ratio,
            direction: cv.inherited_box.direction,
            is_replaced: is_replaced,
        };
    }
}

/// Solved border-box geometry, resolved margins, and used content dimensions
/// for an absolutely or fixed positioned element.
pub struct PositionedSolution {
    border_rect: LayoutRect = LayoutRect{},
    resolved_margin: EdgeSizes = EdgeSizes{},
    used_width: f32 = 0.0,
    used_height: f32 = 0.0,
}

fn pj_toBorderBoxLength(
    specified: f32?,
    box_sizing: stylo.BoxSizingKind,
    border_padding: f32,
): f32? {
    if (v := specified) {
        const clamped = pj_nonNegative(v);
        if (box_sizing == .BorderBox) {
            return pj_maxF32(clamped, border_padding);
        }
        return clamped + border_padding;
    }
    return null;
}

fn pj_clampAxisSize(size: f32, min_val: f32?, max_val: f32?, floor_val: f32): f32 {
    let out = pj_maxF32(size, floor_val);
    if (mx := max_val) {
        if (out > mx) {
            out = mx;
        }
    }
    if (mn := min_val) {
        if (out < mn) {
            out = mn;
        }
    }
    return pj_maxF32(out, floor_val);
}

struct AxisSolveResult {
    border_size: f32 = 0.0,
    offset_in_cb: f32 = 0.0,
    margin_start: f32 = 0.0,
    margin_end: f32 = 0.0,
}

/// Solves one physical axis (horizontal or vertical) of CSS 2.1 §10.3.7 / §10.6.4:
///   `inset_start + margin_start + border_size + margin_end + inset_end == cb_size`
fn pj_solvePositionedAxis(
    cb_size: f32,
    inset_start: f32?,
    inset_end: f32?,
    definite_border_size: f32?,
    fallback_border_size: f32,
    min_border_size: f32?,
    max_border_size: f32?,
    border_padding: f32,
    margin_start_opt: f32?,
    margin_end_opt: f32?,
    static_offset: f32,
    static_is_center: bool,
    static_is_end: bool,
    start_is_dominant: bool,
    share_negative_margin: bool,
    is_replaced: bool,
): AxisSolveResult {
    let border_size: f32 = 0.0;
    const ms_known: f32 = margin_start_opt ?? 0.0;
    const me_known: f32 = margin_end_opt ?? 0.0;

    if (sz := definite_border_size) {
        // Explicit size specified.
        border_size = pj_clampAxisSize(sz, min_border_size, max_border_size, border_padding);
    } else if (!is_replaced && inset_start != null && inset_end != null) {
        // Non-replaced element with both insets definite and size auto:
        // stretch between insets minus known margins, then clamp by min/max.
        const available = cb_size - inset_start.? - inset_end.? - ms_known - me_known;
        border_size = pj_clampAxisSize(available, min_border_size, max_border_size, border_padding);
    } else {
        // Shrink-to-fit / intrinsic fallback size, clamped by min/max.
        border_size = pj_clampAxisSize(fallback_border_size, min_border_size, max_border_size, border_padding);
    }

    // Resolve margins via CSS Positioned Layout rules.
    const margins = resolveAbsoluteAxisMargins(
        margin_start_opt,
        margin_end_opt,
        inset_start,
        inset_end,
        cb_size,
        border_size,
        share_negative_margin,
        start_is_dominant,
    );

    // Resolve border-box start position inside containing block.
    let offset: f32 = 0.0;
    if (inset_start != null && inset_end != null) {
        // Both insets definite. If over-constrained (both margins non-auto and
        // equation does not sum to cb_size), CSS 2.1 ignores the trailing inset
        // (`right` in LTR, `left` in RTL; `bottom` on vertical axis).
        if (start_is_dominant) {
            offset = inset_start.? + margins.start;
        } else {
            offset = cb_size - inset_end.? - margins.end - border_size;
        }
    } else if (ins_s := inset_start) {
        // Only start inset is definite.
        offset = ins_s + margins.start;
    } else if (ins_e := inset_end) {
        // Only end inset is definite.
        offset = cb_size - ins_e - margins.end - border_size;
    } else {
        // Both insets auto: align margin box to static position.
        if (static_is_center) {
            offset = static_offset - border_size / 2.0 + (margins.start - margins.end) / 2.0;
        } else if (static_is_end) {
            offset = static_offset - border_size - margins.end;
        } else {
            offset = static_offset + margins.start;
        }
    }

    return AxisSolveResult{
        border_size: border_size,
        offset_in_cb: offset,
        margin_start: margins.start,
        margin_end: margins.end,
    };
}

/// Complete CSS 2.1 §10.3.7 / §10.3.8 / §10.6.4 / §10.6.5 solver for an
/// absolutely or fixed positioned box, including:
/// - Both insets definite + `width/height: auto` stretch
/// - Both insets definite + `margin: auto` exact centering
/// - Single inset definite + opposite inset auto
/// - Both insets auto falling back to `PhysicalStaticPosition`
/// - Over-constrained equation tie-breaking per LTR/RTL direction
/// - `min-*` / `max-*` clamping and replaced / `aspect-ratio` cross-axis transfer.
pub fn solveAbsolutePositionedBox(input: PositionedConstraintInput): PositionedSolution {
    const cb_w = pj_nonNegative(input.cb_rect.width);
    const cb_h = pj_nonNegative(input.cb_rect.height);

    const bp_h = pj_nonNegative(input.border.horizontal()) + pj_nonNegative(input.padding.horizontal());
    const bp_v = pj_nonNegative(input.border.vertical()) + pj_nonNegative(input.padding.vertical());

    // Resolve insets against containing block dimensions.
    const ins_left = pj_resolveDim(input.left, cb_w);
    const ins_right = pj_resolveDim(input.right, cb_w);
    const ins_top = pj_resolveDim(input.top, cb_h);
    const ins_bottom = pj_resolveDim(input.bottom, cb_h);

    // Per CSS 2.1 §8.3, percentage margins on all four sides resolve against
    // the containing block's inline size (`cb_w`).
    const m_left = pj_resolveDim(input.margin_left, cb_w);
    const m_right = pj_resolveDim(input.margin_right, cb_w);
    const m_top = pj_resolveDim(input.margin_top, cb_w);
    const m_bottom = pj_resolveDim(input.margin_bottom, cb_w);

    // Resolve sizing bounds into border-box space.
    let def_w = pj_toBorderBoxLength(pj_resolveNonNegDim(input.width, cb_w), input.box_sizing, bp_h);
    let def_h = pj_toBorderBoxLength(pj_resolveNonNegDim(input.height, cb_h), input.box_sizing, bp_v);
    const min_w = pj_toBorderBoxLength(pj_resolveNonNegDim(input.min_width, cb_w), input.box_sizing, bp_h);
    const max_w = pj_toBorderBoxLength(pj_resolveNonNegDim(input.max_width, cb_w), input.box_sizing, bp_h);
    const min_h = pj_toBorderBoxLength(pj_resolveNonNegDim(input.min_height, cb_h), input.box_sizing, bp_v);
    const max_h = pj_toBorderBoxLength(pj_resolveNonNegDim(input.max_height, cb_h), input.box_sizing, bp_v);

    // Determine effective aspect ratio (explicit `aspect-ratio` or replaced intrinsic ratio).
    let ratio: f32? = null;
    if (ar := input.aspect_ratio) {
        if (std.math.isFinite(ar) && ar > 0.0) {
            ratio = ar;
        }
    }
    if (ratio == null && input.is_replaced && input.intrinsic_w > 0.0 && input.intrinsic_h > 0.0) {
        const intrinsic_ratio = input.intrinsic_w / input.intrinsic_h;
        if (std.math.isFinite(intrinsic_ratio) && intrinsic_ratio > 0.0) {
            ratio = intrinsic_ratio;
        }
    }

    // Compute fallback border-box sizes from intrinsic dimensions.
    let fallback_w = pj_nonNegative(input.intrinsic_w) + bp_h;
    let fallback_h = pj_nonNegative(input.intrinsic_h) + bp_v;

    // Cross-axis aspect-ratio transfer when one axis is definite and the other is auto.
    if (r := ratio) {
        if (def_w != null && def_h == null) {
            const clamped_w = pj_clampAxisSize(def_w.?, min_w, max_w, bp_h);
            const content_w = pj_nonNegative(clamped_w - bp_h);
            const derived_h = if (input.box_sizing == .BorderBox && !input.is_replaced)
                clamped_w / r
            else
                (content_w / r) + bp_v;
            if (std.math.isFinite(derived_h)) {
                def_h = pj_maxF32(derived_h, bp_v);
            }
        } else if (def_h != null && def_w == null) {
            const clamped_h = pj_clampAxisSize(def_h.?, min_h, max_h, bp_v);
            const content_h = pj_nonNegative(clamped_h - bp_v);
            const derived_w = if (input.box_sizing == .BorderBox && !input.is_replaced)
                clamped_h * r
            else
                (content_h * r) + bp_h;
            if (std.math.isFinite(derived_w)) {
                def_w = pj_maxF32(derived_w, bp_h);
            }
        } else if (def_w == null && def_h == null && input.is_replaced) {
            // Replaced element with both width and height auto:
            // use intrinsic dimensions, or CSS 2.1 §10.3.2 300x150 fallback.
            if (input.intrinsic_w <= 0.0 && input.intrinsic_h <= 0.0) {
                fallback_w = 300.0 + bp_h;
                fallback_h = (300.0 / r) + bp_v;
            } else if (input.intrinsic_w > 0.0 && input.intrinsic_h <= 0.0) {
                fallback_h = (input.intrinsic_w / r) + bp_v;
            } else if (input.intrinsic_h > 0.0 && input.intrinsic_w <= 0.0) {
                fallback_w = (input.intrinsic_h * r) + bp_h;
            }
        }
    }

    const is_ltr = (input.direction == .Ltr);

    // Solve horizontal axis (inline axis in horizontal-tb):
    // negative free space in inline axis preserves the dominant start edge.
    const h_sol = pj_solvePositionedAxis(
        cb_w,
        ins_left,
        ins_right,
        def_w,
        fallback_w,
        min_w,
        max_w,
        bp_h,
        m_left,
        m_right,
        input.static_x,
        input.static_h_edge == .Center,
        input.static_h_edge == .Right,
        is_ltr,
        false,
        input.is_replaced,
    );

    // If aspect-ratio is active and height is still auto with both horizontal insets
    // having stretched the width, derive height from the solved width.
    let effective_def_h = def_h;
    if (effective_def_h == null) {
        if (r := ratio) {
            if (ins_left != null && ins_right != null && (ins_top == null || ins_bottom == null)) {
                const content_w = pj_nonNegative(h_sol.border_size - bp_h);
                const derived_h = if (input.box_sizing == .BorderBox && !input.is_replaced)
                    h_sol.border_size / r
                else
                    (content_w / r) + bp_v;
                if (std.math.isFinite(derived_h)) {
                    effective_def_h = pj_maxF32(derived_h, bp_v);
                }
            }
        }
    }

    // Solve vertical axis (block axis in horizontal-tb):
    // top is always dominant; negative free space is shared between auto margins.
    const v_sol = pj_solvePositionedAxis(
        cb_h,
        ins_top,
        ins_bottom,
        effective_def_h,
        fallback_h,
        min_h,
        max_h,
        bp_v,
        m_top,
        m_bottom,
        input.static_y,
        input.static_v_edge == .Center,
        input.static_v_edge == .Bottom,
        true,
        true,
        input.is_replaced,
    );

    const border_rect = LayoutRect{
        x: input.cb_rect.x + h_sol.offset_in_cb,
        y: input.cb_rect.y + v_sol.offset_in_cb,
        width: h_sol.border_size,
        height: v_sol.border_size,
        visible: true,
    };

    const used_w = pj_nonNegative(h_sol.border_size - bp_h);
    const used_h = pj_nonNegative(v_sol.border_size - bp_v);

    return PositionedSolution{
        border_rect: border_rect,
        resolved_margin: EdgeSizes{
            top: v_sol.margin_start,
            right: h_sol.margin_end,
            bottom: v_sol.margin_end,
            left: h_sol.margin_start,
        },
        used_width: used_w,
        used_height: used_h,
    };
}

/// Computes the CSS Positioned Layout 3 relative offset `[dx, dy]`.
///
/// Rules:
/// - Vertical axis: `top` takes precedence over `bottom` when both are non-auto.
/// - Horizontal axis: `left` takes precedence over `right` in LTR; `right` takes
///   precedence over `left` in RTL.
pub fn computeRelativeOffset(
    top: stylo.DimValue,
    right: stylo.DimValue,
    bottom: stylo.DimValue,
    left: stylo.DimValue,
    cb_w: f32,
    cb_h: f32,
    is_rtl: bool,
): [2]f32 {
    const t_val = pj_resolveDim(top, cb_h);
    const b_val = pj_resolveDim(bottom, cb_h);
    const l_val = pj_resolveDim(left, cb_w);
    const r_val = pj_resolveDim(right, cb_w);

    let dx: f32 = 0.0;
    if (is_rtl) {
        if (rv := r_val) {
            dx = -rv;
        } else if (lv := l_val) {
            dx = lv;
        }
    } else {
        if (lv := l_val) {
            dx = lv;
        } else if (rv := r_val) {
            dx = -rv;
        }
    }

    let dy: f32 = 0.0;
    if (tv := t_val) {
        dy = tv;
    } else if (bv := b_val) {
        dy = -bv;
    }

    const out: [2]f32 = [pj_sanitizeF32(dx), pj_sanitizeF32(dy)];
    return out;
}

/// Applies CSS relative positioning offsets from `cv` onto `rect`.
pub fn applyRelativeOffset(
    rect: LayoutRect,
    cv: *const stylo.ComputedValues,
    cb_w: f32,
    cb_h: f32,
): LayoutRect {
    if (cv.position.position != .Relative) {
        return rect;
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
    return rect.offsetBy(delta[0], delta[1]);
}

// ============================================================================
// Subsystem B: Scrollbar Geometry & scrollbar-gutter Reservation
// (1:1 port from _ref/moli/moli-layout/src/scrollbar.rs)
// ============================================================================

/// Computed `scrollbar-gutter` projected at the layout boundary.
pub enum LayoutScrollbarGutter: u8 {
    Auto = 0,
    Stable = 1,
    StableBothEdges = 2,
}

/// Scrollbar orientation axis.
pub enum LayoutScrollbarAxis: u8 {
    Horizontal = 0,
    Vertical = 1,
}

/// Interactive sub-parts of a classic scrollbar control.
pub enum LayoutScrollbarPart: u8 {
    BackButton = 0,
    BackTrack = 1,
    Thumb = 2,
    ForwardTrack = 3,
    ForwardButton = 4,
}

/// Colors used for one author-colored classic scrollbar (`scrollbar-color`).
pub struct LayoutScrollbarColors {
    thumb: stylo.RgbaColor = stylo.RgbaColor{ r: 128, g: 128, b: 128, a: 255 },
    track: stylo.RgbaColor = stylo.RgbaColor{ r: 240, g: 240, b: 240, a: 255 },

    static fn new(thumb: stylo.RgbaColor, track: stylo.RgbaColor): LayoutScrollbarColors {
        return LayoutScrollbarColors{ thumb: thumb, track: track };
    }
}

/// Returns the classic scrollbar track thickness (CSS px) for `scrollbar-width`.
pub fn scrollbarThicknessForWidth(width_kind: stylo.ScrollbarWidthKind): f32 {
    switch (width_kind) {
        .Auto => return CLASSIC_SCROLLBAR_THICKNESS,
        .Thin => return THIN_SCROLLBAR_THICKNESS,
        .None => return 0.0,
    }
}

fn pj_axisCoordinate(axis: LayoutScrollbarAxis, point: LayoutPoint): f32 {
    return if (axis == .Horizontal) point.x else point.y;
}

fn pj_axisStart(axis: LayoutScrollbarAxis, rect: LayoutRect): f32 {
    return if (axis == .Horizontal) rect.x else rect.y;
}

fn pj_axisLength(axis: LayoutScrollbarAxis, rect: LayoutRect): f32 {
    return if (axis == .Horizontal) rect.width else rect.height;
}

fn pj_axisCrossLength(axis: LayoutScrollbarAxis, rect: LayoutRect): f32 {
    return if (axis == .Horizontal) rect.height else rect.width;
}

fn pj_axisRect(
    axis: LayoutScrollbarAxis,
    cross_axis: LayoutRect,
    start: f32,
    length: f32,
): LayoutRect {
    const safe_len = pj_nonNegative(length);
    if (axis == .Horizontal) {
        return LayoutRect.new(start, cross_axis.y, safe_len, pj_nonNegative(cross_axis.height));
    }
    return LayoutRect.new(cross_axis.x, start, pj_nonNegative(cross_axis.width), safe_len);
}

fn pj_insetCrossAxis(axis: LayoutScrollbarAxis, rect: LayoutRect, inset: f32): LayoutRect {
    const safe_inset = pj_nonNegative(inset);
    if (axis == .Horizontal) {
        return LayoutRect.new(
            rect.x,
            rect.y + safe_inset,
            rect.width,
            pj_nonNegative(rect.height - safe_inset * 2.0),
        );
    }
    return LayoutRect.new(
        rect.x + safe_inset,
        rect.y,
        pj_nonNegative(rect.width - safe_inset * 2.0),
        rect.height,
    );
}

struct ScrollbarAxisParts {
    back: LayoutRect = LayoutRect{},
    forward: LayoutRect = LayoutRect{},
    track: LayoutRect = LayoutRect{},
}

fn pj_axisParts(
    axis: LayoutScrollbarAxis,
    frame: LayoutRect,
    button_length: f32,
): ScrollbarAxisParts {
    const start = pj_axisStart(axis, frame);
    const length = pj_axisLength(axis, frame);
    const back = pj_axisRect(axis, frame, start, button_length);
    const forward = pj_axisRect(
        axis,
        frame,
        start + pj_nonNegative(length - button_length),
        button_length,
    );
    const track = pj_axisRect(
        axis,
        frame,
        start + button_length,
        pj_nonNegative(length - button_length * 2.0),
    );
    return ScrollbarAxisParts{
        back: back,
        forward: forward,
        track: track,
    };
}

/// Canonical classic-scrollbar geometry shared by layout, paint, and input.
/// 1:1 port of `scrollbar.rs::LayoutScrollbarGeometry`.
pub struct LayoutScrollbarGeometry {
    axis: LayoutScrollbarAxis = .Vertical,
    frame: LayoutRect = LayoutRect{},
    track: LayoutRect = LayoutRect{},
    /// Full-cross-axis thumb geometry used by Chromium's track hit testing.
    thumb: LayoutRect = LayoutRect{},
    /// Fluent's centered, pill-shaped visual nested inside `thumb`.
    painted_thumb: LayoutRect = LayoutRect{},
    back_button: LayoutRect = LayoutRect{},
    forward_button: LayoutRect = LayoutRect{},
    minimum_offset: f32 = 0.0,
    maximum_offset: f32 = 0.0,
    current_offset: f32 = 0.0,

    /// Constructs canonical Fluent/Chromium scrollbar geometry for one axis.
    static fn new(
        axis: LayoutScrollbarAxis,
        frame: LayoutRect,
        minimum_offset: f32,
        maximum_offset: f32,
        current_offset: f32,
        visible_length: f32,
        total_length: f32,
    ): LayoutScrollbarGeometry {
        const frame_length = pj_nonNegative(pj_axisLength(axis, frame));
        // Fluent keeps both buttons present on a short scrollbar by splitting
        // the available length evenly between them. Using the full thickness
        // for each would make the controls overlap and leave the whole frame
        // owned by the back button during hit testing.
        const cross_length = pj_nonNegative(pj_axisCrossLength(axis, frame));
        const proportion = cross_length / CLASSIC_SCROLLBAR_THICKNESS;
        const desired_button_length = @round(FLUENT_SCROLLBAR_BUTTON_LENGTH * proportion);
        const button_length = @floor(pj_minF32(desired_button_length, frame_length / 2.0));
        const parts = pj_axisParts(axis, frame, button_length);
        const track_length = pj_nonNegative(pj_axisLength(axis, parts.track));

        const proportional = if (total_length > 0.0)
            track_length * pj_clampF32(visible_length / total_length, 0.0, 1.0)
        else
            track_length;

        // NativeThemeFluent reports a 17px minimum auto thumb; thin scales
        // proportionally and truncates.
        const min_thumb_len = @floor(FLUENT_SCROLLBAR_MINIMUM_THUMB_LENGTH * proportion);
        const thumb_length = pj_minF32(
            pj_maxF32(@round(proportional), pj_minF32(min_thumb_len, track_length)),
            track_length,
        );

        const range = maximum_offset - minimum_offset;
        const progress = if (range > PJ_EPSILON)
            pj_clampF32((current_offset - minimum_offset) / range, 0.0, 1.0)
        else
            0.0;

        const raw_thumb_pos = (track_length - thumb_length) * progress;
        // `ScrollbarTheme::ThumbPosition` keeps a non-zero subpixel move
        // visible as one pixel, then stores all later positions as integers.
        const thumb_pos = if (raw_thumb_pos > 0.0 && raw_thumb_pos < 1.0)
            1.0
        else
            @trunc(raw_thumb_pos);

        const thumb_start = pj_axisStart(axis, parts.track) + thumb_pos;
        const thumb = pj_axisRect(axis, parts.track, thumb_start, thumb_length);

        let painted_thumb_thickness = @round(FLUENT_SCROLLBAR_THUMB_THICKNESS * proportion);
        const thickness_diff = @round(cross_length) - painted_thumb_thickness;
        const rem_mod = @mod(thickness_diff, 2.0);
        if (rem_mod >= 1.0) {
            painted_thumb_thickness = pj_nonNegative(painted_thumb_thickness - 1.0);
        }
        const painted_thumb = pj_insetCrossAxis(
            axis,
            thumb,
            pj_nonNegative((cross_length - painted_thumb_thickness) / 2.0),
        );

        return LayoutScrollbarGeometry{
            axis: axis,
            frame: frame,
            track: parts.track,
            thumb: thumb,
            painted_thumb: painted_thumb,
            back_button: parts.back,
            forward_button: parts.forward,
            minimum_offset: minimum_offset,
            maximum_offset: maximum_offset,
            current_offset: current_offset,
        };
    }

    /// Hit-tests `point` (in box-local CSS pixels) against scrollbar sub-parts.
    fn partAt(point: LayoutPoint): LayoutScrollbarPart? {
        if (!_.frame.containsPoint(point.x, point.y)) {
            return null;
        }
        if (_.back_button.containsPoint(point.x, point.y)) {
            return .BackButton;
        }
        if (_.forward_button.containsPoint(point.x, point.y)) {
            return .ForwardButton;
        }
        if (_.thumb.containsPoint(point.x, point.y)) {
            return .Thumb;
        }
        const coord = pj_axisCoordinate(_.axis, point);
        if (coord < pj_axisStart(_.axis, _.thumb)) {
            return .BackTrack;
        }
        return .ForwardTrack;
    }

    /// CSS scroll units advanced by one local CSS pixel of thumb motion.
    fn dragRatio(): f32 {
        const thumb_travel = pj_axisLength(_.axis, _.track) - pj_axisLength(_.axis, _.thumb);
        if (thumb_travel <= PJ_EPSILON) {
            return 0.0;
        }
        return (_.maximum_offset - _.minimum_offset) / thumb_travel;
    }

    /// Target scroll offset after one arrow button click.
    fn lineTarget(forward: bool): f32 {
        const delta: f32 = if (forward) LINE_SCROLL_STEP else -LINE_SCROLL_STEP;
        return pj_clampF32(_.current_offset + delta, _.minimum_offset, _.maximum_offset);
    }

    /// Chromium's Linux classic scrollbar advances seven eighths (87.5%) of
    /// the visible scrollport for a track click.
    fn pageTarget(forward: bool): f32 {
        const step = pj_maxF32(pj_axisLength(_.axis, _.frame) * 0.875, 1.0);
        const delta: f32 = if (forward) step else -step;
        return pj_clampF32(_.current_offset + delta, _.minimum_offset, _.maximum_offset);
    }

    fn localAxisCoordinate(point: LayoutPoint): f32 {
        return pj_axisCoordinate(_.axis, point);
    }
}

/// Complete scrollbar control set (horizontal bar, vertical bar, and corner)
/// attached to one scrollable layout box.
pub struct LayoutScrollbarControls {
    horizontal: LayoutScrollbarGeometry? = null,
    vertical: LayoutScrollbarGeometry? = null,
    corner: LayoutRect? = null,
    colors: LayoutScrollbarColors? = null,

    static fn none(): LayoutScrollbarControls {
        return LayoutScrollbarControls{};
    }

    fn hasAny(): bool {
        return _.horizontal != null || _.vertical != null;
    }
}

/// Padding-box scrollbar gutter reservations and track/thumb geometry for a
/// scroll container (`scrollbar.rs` + CSS Overflow 3 `scrollbar-gutter`).
pub struct ScrollbarReservation {
    /// Gutter thickness reserved on the inline-start edge (left in LTR, right in RTL).
    inline_start: f32 = 0.0,
    /// Gutter thickness reserved on the inline-end edge (right in LTR, left in RTL).
    inline_end: f32 = 0.0,
    /// Gutter thickness reserved on the block-end edge (bottom in horizontal-tb).
    block_end: f32 = 0.0,
    /// Horizontal scrollbar track rect in padding-box coordinate space.
    horizontal_track: LayoutRect = LayoutRect{},
    /// Vertical scrollbar track rect in padding-box coordinate space.
    vertical_track: LayoutRect = LayoutRect{},
    /// Horizontal scrollbar thumb rect in padding-box coordinate space.
    horizontal_thumb: LayoutRect = LayoutRect{},
    /// Vertical scrollbar thumb rect in padding-box coordinate space.
    vertical_thumb: LayoutRect = LayoutRect{},
    /// Whether a vertical scrollbar is active/visible.
    has_vertical: bool = false,
    /// Whether a horizontal scrollbar is active/visible.
    has_horizontal: bool = false,

    static fn zero(): ScrollbarReservation {
        return ScrollbarReservation{};
    }

    /// Returns the usable scrollport rectangle after subtracting reserved gutters.
    fn scrollportRect(padding_box: LayoutRect, is_rtl: bool): LayoutRect {
        const left_gutter = if (is_rtl) _.inline_end else _.inline_start;
        const right_gutter = if (is_rtl) _.inline_start else _.inline_end;
        return padding_box.insetBy(0.0, right_gutter, _.block_end, left_gutter);
    }
}

fn pj_computeThumbLength(track_len: f32, viewport_len: f32, scroll_len: f32): f32 {
    if (track_len <= 0.0) {
        return 0.0;
    }
    if (scroll_len <= PJ_EPSILON || viewport_len >= scroll_len) {
        return track_len;
    }
    const ratio = pj_clampF32(viewport_len / scroll_len, 0.0, 1.0);
    const raw = track_len * ratio;
    const min_len = pj_minF32(MIN_SCROLLBAR_THUMB_LENGTH, track_len);
    return pj_clampF32(raw, min_len, track_len);
}

fn pj_computeThumbOffset(track_len: f32, thumb_len: f32, scroll_pos: f32, max_scroll: f32): f32 {
    const travel = pj_nonNegative(track_len - thumb_len);
    if (travel <= PJ_EPSILON || max_scroll <= PJ_EPSILON) {
        return 0.0;
    }
    const progress = pj_clampF32(scroll_pos / max_scroll, 0.0, 1.0);
    return travel * progress;
}

/// Computes classic/thin/hidden scrollbar gutter reservations, LTR/RTL vertical
/// track placement, horizontal track placement, and proportional thumb rects
/// (enforcing a 24px minimum thumb length).
pub fn computeScrollbarReservation(
    padding_box: LayoutRect,
    scroll_w: f32,
    scroll_h: f32,
    scroll_x: f32,
    scroll_y: f32,
    overflow_x: stylo.OverflowKind,
    overflow_y: stylo.OverflowKind,
    width_kind: stylo.ScrollbarWidthKind,
    gutter_stable: bool,
    is_rtl: bool,
): ScrollbarReservation {
    let res = ScrollbarReservation{};

    const thickness = scrollbarThicknessForWidth(width_kind);
    const pb_w = pj_nonNegative(padding_box.width);
    const pb_h = pj_nonNegative(padding_box.height);

    // Determine whether each axis can establish a classic scrollbar.
    const x_is_scroll = (overflow_x == .Scroll);
    const y_is_scroll = (overflow_y == .Scroll);
    const x_is_auto = (overflow_x == .Auto);
    const y_is_auto = (overflow_y == .Auto);
    const x_is_hidden = (overflow_x == .Hidden);
    const y_is_hidden = (overflow_y == .Hidden);

    const eff_scroll_w = pj_maxF32(pj_nonNegative(scroll_w), pb_w);
    const eff_scroll_h = pj_maxF32(pj_nonNegative(scroll_h), pb_h);

    // Each axis admits an `auto` scrollbar only when its scrollable extent
    // genuinely exceeds the padding box. Note: callers (`pj_computeOverflowRecursive`
    // and `taffy_pass.cp`) pass `scroll_w == pb_w` / `scroll_h == pb_h` when an axis
    // does not overflow, so promoting the orthogonal axis against `pb - thickness`
    // would always spuriously add a second scrollbar on every single-axis scroller.
    const need_v = y_is_scroll || (y_is_auto && (eff_scroll_h - pb_h) > PJ_EPSILON);
    const need_h = x_is_scroll || (x_is_auto && (eff_scroll_w - pb_w) > PJ_EPSILON);

    // `scrollbar-width: none` suppresses visual bars and classic gutter space.
    if (thickness <= 0.0) {
        return res;
    }

    res.has_vertical = need_v;
    res.has_horizontal = need_h;

    // `scrollbar-gutter: stable` reserves inline-end space whenever the element
    // is a scroll container (`overflow: scroll | auto | hidden`).
    const reserves_v_gutter = need_v || (gutter_stable && (y_is_scroll || y_is_auto || y_is_hidden));
    const reserves_h_gutter = need_h;

    const v_gutter = if (reserves_v_gutter) pj_minF32(thickness, pb_w) else 0.0;
    const h_gutter = if (reserves_h_gutter) pj_minF32(thickness, pb_h) else 0.0;

    res.inline_end = v_gutter;
    res.inline_start = 0.0;
    res.block_end = h_gutter;

    const client_w = pj_nonNegative(pb_w - v_gutter);
    const client_h = pj_nonNegative(pb_h - h_gutter);

    // Compute vertical scrollbar track & thumb.
    // In LTR the vertical scrollbar sits on the right edge; in RTL on the left edge.
    if (res.has_vertical && v_gutter > 0.0 && client_h > 0.0) {
        const vx = if (is_rtl) padding_box.x else (padding_box.x + pb_w - v_gutter);
        const vy = padding_box.y;
        const v_track_len = client_h;
        res.vertical_track = LayoutRect.new(vx, vy, v_gutter, v_track_len);

        const max_sy = pj_nonNegative(eff_scroll_h - client_h);
        const v_thumb_len = pj_computeThumbLength(v_track_len, client_h, eff_scroll_h);
        const v_thumb_off = pj_computeThumbOffset(v_track_len, v_thumb_len, pj_nonNegative(scroll_y), max_sy);
        res.vertical_thumb = LayoutRect.new(vx, vy + v_thumb_off, v_gutter, v_thumb_len);
    }

    // Compute horizontal scrollbar track & thumb along the bottom edge.
    if (res.has_horizontal && h_gutter > 0.0 && client_w > 0.0) {
        const hx = if (is_rtl) (padding_box.x + v_gutter) else padding_box.x;
        const hy = padding_box.y + pb_h - h_gutter;
        const h_track_len = client_w;
        res.horizontal_track = LayoutRect.new(hx, hy, h_track_len, h_gutter);

        const max_sx = pj_nonNegative(eff_scroll_w - client_w);
        const h_thumb_len = pj_computeThumbLength(h_track_len, client_w, eff_scroll_w);
        const h_thumb_off = pj_computeThumbOffset(h_track_len, h_thumb_len, pj_nonNegative(scroll_x), max_sx);
        res.horizontal_thumb = LayoutRect.new(hx + h_thumb_off, hy, h_thumb_len, h_gutter);
    }

    return res;
}

/// Builds full Fluent/Chromium `LayoutScrollbarControls` (with arrow buttons,
/// painted pill thumb, and corner intersection) from a `ScrollbarReservation`.
pub fn buildScrollbarControlsFromReservation(
    padding_box: LayoutRect,
    res: ScrollbarReservation,
    scroll_w: f32,
    scroll_h: f32,
    scroll_x: f32,
    scroll_y: f32,
    is_rtl: bool,
): LayoutScrollbarControls {
    let controls = LayoutScrollbarControls{};
    const client_w = pj_nonNegative(padding_box.width - res.inline_start - res.inline_end);
    const client_h = pj_nonNegative(padding_box.height - res.block_end);

    if (res.has_vertical && pj_hasArea(res.vertical_track)) {
        const max_y = pj_nonNegative(scroll_h - client_h);
        controls.vertical = LayoutScrollbarGeometry.new(
            .Vertical,
            res.vertical_track,
            0.0,
            max_y,
            pj_clampF32(scroll_y, 0.0, max_y),
            client_h,
            pj_maxF32(scroll_h, client_h),
        );
    }
    if (res.has_horizontal && pj_hasArea(res.horizontal_track)) {
        const max_x = pj_nonNegative(scroll_w - client_w);
        controls.horizontal = LayoutScrollbarGeometry.new(
            .Horizontal,
            res.horizontal_track,
            0.0,
            max_x,
            pj_clampF32(scroll_x, 0.0, max_x),
            client_w,
            pj_maxF32(scroll_w, client_w),
        );
    }
    if (res.has_vertical && res.has_horizontal && res.inline_end > 0.0 && res.block_end > 0.0) {
        const cx = if (is_rtl) padding_box.x else (padding_box.x + padding_box.width - res.inline_end);
        const cy = padding_box.y + padding_box.height - res.block_end;
        controls.corner = LayoutRect.new(cx, cy, res.inline_end, res.block_end);
    }
    return controls;
}

// ============================================================================
// Subsystem C: Dual Ink & Scrollable Overflow Accumulator
// (1:1 port from _ref/moli/moli-layout/src/overflow.rs)
// ============================================================================

/// Dual overflow bounding rectangles in the box's own coordinate space:
/// - `scrollable`: CSS Overflow 3 §2.2 scrollable overflow area (padding box +
///   in-flow/positioned descendant margin/border bounds + trailing padding,
///   clipped when descendants clip overflow).
/// - `ink`: visual paint overflow area (border box + box-shadow blur/spread +
///   outline width/offset + transformed descendant ink bounds).
pub struct BoxOverflowBounds {
    scrollable: LayoutRect = LayoutRect{},
    ink: LayoutRect = LayoutRect{},

    static fn zero(): BoxOverflowBounds {
        return BoxOverflowBounds{};
    }

    fn unionWith(other: BoxOverflowBounds): BoxOverflowBounds {
        return BoxOverflowBounds{
            scrollable: _.scrollable.unionWith(other.scrollable),
            ink: _.ink.unionWith(other.ink),
        };
    }
}

/// Returns true if `ov` clips overflow along its axis (`hidden`, `clip`, `scroll`, `auto`).
pub fn overflowClipsAxis(ov: stylo.OverflowKind): bool {
    return ov != .Visible;
}

/// Returns true if the `(overflow-x, overflow-y)` pair establishes a CSS scroll
/// container (`hidden`, `scroll`, or `auto` on either axis).
/// Note: `overflow: clip` clips without establishing a scroll container.
pub fn overflowEstablishesScrollContainer(ov_x: stylo.OverflowKind, ov_y: stylo.OverflowKind): bool {
    const x_scrolls = (ov_x == .Hidden || ov_x == .Scroll || ov_x == .Auto);
    const y_scrolls = (ov_y == .Hidden || ov_y == .Scroll || ov_y == .Auto);
    return x_scrolls || y_scrolls;
}

/// Computes the conservative outward visual ink expansion (CSS px) caused by
/// `box-shadow` blur radius and `outline-width` + `outline-offset`.
pub fn computeInkOutset(cv: *const stylo.ComputedValues): f32 {
    let outset: f32 = 0.0;

    // Box-shadow conservative blur expansion (3 * sigma approximation ~ 2.0 * blur).
    if (cv.visual.box_shadow_count > 0) {
        const shadow_blur = pj_nonNegative(cv.visual.box_shadow_blur);
        const shadow_extent = shadow_blur * 2.0 + 4.0;
        if (shadow_extent > outset) {
            outset = shadow_extent;
        }
    }

    // CSS UI `outline` sits outside the border box by `outline-offset + outline-width`.
    if (cv.visual.outline_style != .None && cv.visual.outline_style != .Hidden) {
        const ow = pj_nonNegative(cv.visual.outline_width_px);
        if (ow > 0.0) {
            const oo = pj_sanitizeF32(cv.visual.outline_offset_px);
            const outline_extent = pj_nonNegative(ow + oo);
            if (outline_extent > outset) {
                outset = outline_extent;
            }
        }
    }

    return outset;
}

/// Sidecar geometry needed to resolve scrollable overflow without allocating
/// full paint metadata (`overflow.rs::OverflowBoxGeometry`).
pub struct OverflowBoxGeometry {
    border_box: LayoutRect = LayoutRect{},
    padding_box: LayoutRect = LayoutRect{},
    content_box: LayoutRect = LayoutRect{},
    margin_box: LayoutRect = LayoutRect{},
    local_scrollport: LayoutRect = LayoutRect{},
    local_overflow: LayoutRect = LayoutRect{},
    local_ink: LayoutRect = LayoutRect{},
    vertical_gutter: f32 = 0.0,
    vertical_leading_gutter: f32 = 0.0,
    horizontal_gutter: f32 = 0.0,
    horizontal_leading_gutter: f32 = 0.0,
}

/// Extends a descendant rect by the scroll container's trailing end padding
/// (`overflow.rs::extend_end_padding`), respecting reversed scroll axes.
pub fn extendEndPadding(
    rect: LayoutRect,
    padding: EdgeSizes,
    reversed_x: bool,
    reversed_y: bool,
): LayoutRect {
    const px = if (reversed_x) pj_nonNegative(padding.left) else pj_nonNegative(padding.right);
    const py = if (reversed_y) pj_nonNegative(padding.top) else pj_nonNegative(padding.bottom);
    return LayoutRect{
        x: if (reversed_x) rect.x - px else rect.x,
        y: if (reversed_y) rect.y - py else rect.y,
        width: rect.width + px,
        height: rect.height + py,
        visible: rect.visible,
    };
}

/// Computes the local scrollport rect for a box after subtracting scrollbar gutters
/// (`overflow.rs::scrollport_for_box`).
pub fn scrollportForBox(
    is_root: bool,
    viewport: LayoutRect,
    padding_box: LayoutRect,
    vertical_gutter: f32,
    vertical_leading_gutter: f32,
    horizontal_gutter: f32,
    horizontal_leading_gutter: f32,
): LayoutRect {
    if (is_root) {
        return LayoutRect.new(
            0.0,
            0.0,
            pj_nonNegative(viewport.width - vertical_gutter),
            pj_nonNegative(viewport.height - horizontal_gutter),
        );
    }
    return LayoutRect{
        x: padding_box.x + vertical_leading_gutter,
        y: padding_box.y + horizontal_leading_gutter,
        width: pj_nonNegative(padding_box.width - vertical_gutter),
        height: pj_nonNegative(padding_box.height - horizontal_gutter),
        visible: padding_box.visible,
    };
}

fn pj_boxOverflowModes(
    styles: []const stylo.ComputedValues,
    node: LayoutBoxNode,
): [2]stylo.OverflowKind {
    if (sidx := pj_styleIndexForBox(styles, node)) {
        const cv = styles[sidx];
        const out: [2]stylo.OverflowKind = [cv.box.overflow_x, cv.box.overflow_y];
        return out;
    }
    const ox: stylo.OverflowKind = if (node.scroll.overflow_x_clips || node.clips_overflow) .Hidden else .Visible;
    const oy: stylo.OverflowKind = if (node.scroll.overflow_y_clips || node.clips_overflow) .Hidden else .Visible;
    const out: [2]stylo.OverflowKind = [ox, oy];
    return out;
}

fn pj_boxIsRtl(styles: []const stylo.ComputedValues, node: LayoutBoxNode): bool {
    if (sidx := pj_styleIndexForBox(styles, node)) {
        return styles[sidx].inherited_box.direction == .Rtl;
    }
    return false;
}

fn pj_boxIsGridContainer(styles: []const stylo.ComputedValues, node: LayoutBoxNode): bool {
    if (sidx := pj_styleIndexForBox(styles, node)) {
        const d = styles[sidx].box.display;
        return d == .Grid || d == .InlineGrid;
    }
    return false;
}

fn pj_boxIsFixed(styles: []const stylo.ComputedValues, node: LayoutBoxNode): bool {
    if (sidx := pj_styleIndexForBox(styles, node)) {
        return styles[sidx].position.position == .Fixed;
    }
    return false;
}

fn pj_boxIsAbsolute(styles: []const stylo.ComputedValues, node: LayoutBoxNode): bool {
    if (sidx := pj_styleIndexForBox(styles, node)) {
        return styles[sidx].position.position == .Absolute;
    }
    return false;
}

/// Maps `rect` through `node`'s local 2D transform anchored at `node.border_box` origin.
fn pj_transformRectAroundBoxOrigin(
    node: LayoutBoxNode,
    styles: []const stylo.ComputedValues,
    rect: LayoutRect,
): LayoutRect {
    if (!pj_boxHasTransform(styles, node)) {
        return rect;
    }
    const t = pj_boxLocalTransform(styles, node);
    if (t.isIdentity() || !t.isFinite()) {
        return rect;
    }
    const ox = node.border_box.x + node.border_box.width * 0.5;
    const oy = node.border_box.y + node.border_box.height * 0.5;
    const neg_ox = -ox;
    const neg_oy = -oy;
    const centered = LayoutTransform2D.translation(ox, oy)
        .concatenate(t)
        .concatenate(LayoutTransform2D.translation(neg_ox, neg_oy));
    const quad = centered.mapRect(rect);
    return quad.boundingRect(rect.visible);
}

/// Clips `rect` along axes where `child_node` clips overflow (`overflow.rs::child_contribution`).
fn pj_applyAxisOverflowClip(
    rect: LayoutRect,
    clip_bounds: LayoutRect,
    ov_x: stylo.OverflowKind,
    ov_y: stylo.OverflowKind,
): LayoutRect {
    const is_scroll_container = overflowEstablishesScrollContainer(ov_x, ov_y);
    const clip_x = is_scroll_container || ov_x == .Clip;
    const clip_y = is_scroll_container || ov_y == .Clip;

    let out = LayoutRect{
        x: rect.x,
        y: rect.y,
        width: rect.width,
        height: rect.height,
        visible: rect.visible,
    };
    if (clip_x) {
        out.x = clip_bounds.x;
        out.width = clip_bounds.width;
    }
    if (clip_y) {
        out.y = clip_bounds.y;
        out.height = clip_bounds.height;
    }
    return out;
}

/// Recursive helper computing dual `(scrollable, ink)` overflow bounds for `box_id`
/// in document/parent coordinate space.
fn pj_computeOverflowRecursive(
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    box_id: u32,
    depth: u32,
): BoxOverflowBounds {
    if (!tree.isValidBox(box_id) || depth >= PJ_MAX_DEPTH) {
        return BoxOverflowBounds.zero();
    }

    const node = tree.boxes.items[@as(usize, box_id)];
    const modes = pj_boxOverflowModes(styles, node);
    const ov_x = modes[0];
    const ov_y = modes[1];
    const parent_is_scroller = overflowEstablishesScrollContainer(ov_x, ov_y);
    const parent_is_grid = pj_boxIsGridContainer(styles, node);
    const parent_is_rtl = pj_boxIsRtl(styles, node);

    // Base scrollable overflow starts with this box's own padding box (CSS Overflow 3 §2.2).
    let scrollable = node.padding_box;
    if (!pj_hasArea(scrollable) && pj_hasArea(node.border_box)) {
        scrollable = node.border_box;
    }

    // Base ink overflow starts with border box outset by box-shadow & outline.
    let ink_outset: f32 = 0.0;
    if (sidx := pj_styleIndexForBox(styles, node)) {
        ink_outset = computeInkOutset(&styles[sidx]);
    }
    let ink = if (ink_outset > 0.0)
        node.border_box.outsetBy(ink_outset, ink_outset, ink_outset, ink_outset)
    else
        node.border_box;

    // Accumulate child contributions.
    let child_id = node.first_child;
    while (tree.isValidBox(child_id)) {
        const child = tree.boxes.items[@as(usize, child_id)];
        const next_sib = child.next_sibling;

        // Fixed-position descendants do not contribute to ancestor scrollable overflow.
        if (!pj_boxIsFixed(styles, child)) {
            const child_ov = pj_computeOverflowRecursive(tree, styles, child_id, depth + 1);
            const child_modes = pj_boxOverflowModes(styles, child);
            const child_clips = overflowClipsAxis(child_modes[0]) || overflowClipsAxis(child_modes[1]);

            // 1. Scrollable overflow contribution from child.
            let child_scroll_contrib = child_ov.scrollable.unionWith(child.border_box);
            if (child_clips) {
                child_scroll_contrib = pj_applyAxisOverflowClip(
                    child_scroll_contrib,
                    child.border_box,
                    child_modes[0],
                    child_modes[1],
                );
            }
            const transformed_scroll = pj_transformRectAroundBoxOrigin(child, styles, child_scroll_contrib);
            if (pj_hasArea(transformed_scroll)) {
                scrollable = scrollable.unionWith(transformed_scroll);
            }

            // In-flow and floated children also contribute their margin box
            // (extended by parent's end padding when parent is a scroll container).
            const is_abs = pj_boxIsAbsolute(styles, child);
            if (!is_abs) {
                const raw_margin = child.marginBox();
                const margin_contrib = if (parent_is_grid)
                    pj_transformRectAroundBoxOrigin(child, styles, raw_margin)
                else if (parent_is_scroller)
                    extendEndPadding(raw_margin, node.padding, parent_is_rtl, false)
                else
                    raw_margin;
                if (parent_is_scroller || pj_hasArea(margin_contrib)) {
                    scrollable = scrollable.unionWith(margin_contrib);
                }
            }

            // 2. Ink overflow contribution from child.
            let child_ink_contrib = child_ov.ink.unionWith(child.border_box);
            if (child_clips) {
                child_ink_contrib = pj_applyAxisOverflowClip(
                    child_ink_contrib,
                    child.padding_box,
                    child_modes[0],
                    child_modes[1],
                );
            }
            const transformed_ink = pj_transformRectAroundBoxOrigin(child, styles, child_ink_contrib);
            if (pj_hasArea(transformed_ink)) {
                ink = ink.unionWith(transformed_ink);
            }
        }

        if (next_sib == child_id) {
            break;
        }
        child_id = next_sib;
    }

    // Apply this box's own transform to its ink overflow bounds.
    if (pj_boxHasTransform(styles, node)) {
        ink = pj_transformRectAroundBoxOrigin(node, styles, ink);
    }

    return BoxOverflowBounds{
        scrollable: scrollable,
        ink: ink,
    };
}

/// Computes dual `BoxOverflowBounds` (`scrollable` + `ink`) for `box_id` in `tree`:
/// - **Scrollable Overflow** (CSS Overflow 3 §2.2): incorporates descendant
///   margin/border boxes and scroll-container trailing padding, respecting
///   `overflow: hidden / clip / scroll / auto` clipping boundaries.
/// - **Ink Overflow**: incorporates `box-shadow` blur spread, `outline` outset,
///   and 2D CSS `transform` bounding boxes.
pub fn computeBoxOverflowBounds(
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    box_id: u32,
): BoxOverflowBounds {
    return pj_computeOverflowRecursive(tree, styles, box_id, 0);
}

/// Whole-tree scrollable & ink overflow sidecar table (`overflow.rs::OverflowProjection`).
/// Enables fast bottom-up scroll-size and overflowing-axes queries across all boxes.
pub struct OverflowProjection {
    allocator: std.mem.Allocator;
    bounds: ManagedVec<BoxOverflowBounds>;
    scrollports: ManagedVec<LayoutRect>;

    /// Builds overflow bounds for every box in `tree`.
    static fn build(
        allocator: std.mem.Allocator,
        tree: *const MoliLayoutTree,
        styles: []const stylo.ComputedValues,
        viewport: LayoutRect,
    ): OverflowProjection! {
        const count = tree.boxes.items.len;
        let proj = OverflowProjection{
            allocator: allocator,
            bounds: ManagedVec<BoxOverflowBounds>.init(allocator),
            scrollports: ManagedVec<LayoutRect>.init(allocator),
        };

        proj.bounds.reserve(count)?;
        proj.scrollports.reserve(count)?;

        let i: usize = 0;
        while (i < count) : (i += 1) {
            proj.bounds.appendAssumeCapacity(BoxOverflowBounds.zero());
            proj.scrollports.appendAssumeCapacity(LayoutRect.zero());
        }

        let bid: usize = 1;
        while (bid < count) : (bid += 1) {
            const box_id: u32 = @intCast(bid);
            const node = tree.boxes.items[bid];
            const is_root = (box_id == tree.root_box);
            proj.bounds.items[bid] = computeBoxOverflowBounds(tree, styles, box_id);
            proj.scrollports.items[bid] = scrollportForBox(
                is_root,
                viewport,
                node.padding_box,
                0.0,
                0.0,
                0.0,
                0.0,
            );
        }

        return proj;
    }

    fn deinit(*_) {
        _.bounds.deinit();
        _.scrollports.deinit();
    }

    /// Computes CSSOM `scrollWidth` / `scrollHeight` for `box_id` (`overflow.rs::scroll_size`).
    fn scrollSize(box_id: u32, reversed_x: bool, reversed_y: bool): LayoutSize {
        const idx: usize = @as(usize, box_id);
        if (box_id == NULL_BOX || idx >= _.bounds.items.len) {
            return LayoutSize.zero();
        }
        const sp = _.scrollports.items[idx];
        const ov = _.bounds.items[idx].scrollable;
        const w = if (reversed_x) (sp.right() - ov.x) else (ov.right() - sp.x);
        const h = if (reversed_y) (sp.bottom() - ov.y) else (ov.bottom() - sp.y);
        return LayoutSize.new(pj_maxF32(sp.width, w), pj_maxF32(sp.height, h));
    }

    /// Returns `[overflows_x, overflows_y]` for `box_id` (`overflow.rs::overflowing_axes`).
    fn overflowingAxes(box_id: u32, reversed_x: bool, reversed_y: bool): [2]bool {
        const idx: usize = @as(usize, box_id);
        if (box_id == NULL_BOX || idx >= _.bounds.items.len) {
            const empty: [2]bool = [false, false];
            return empty;
        }
        const sp = _.scrollports.items[idx];
        const sz = _.scrollSize(box_id, reversed_x, reversed_y);
        const out: [2]bool = [
            (sz.width - sp.width) > PJ_EPSILON,
            (sz.height - sp.height) > PJ_EPSILON,
        ];
        return out;
    }

    fn boundsFor(box_id: u32): BoxOverflowBounds {
        const idx: usize = @as(usize, box_id);
        if (box_id == NULL_BOX || idx >= _.bounds.items.len) {
            return BoxOverflowBounds.zero();
        }
        return _.bounds.items[idx];
    }
}

// ============================================================================
// Subsystem D: Multi-Coordinate-Space Projection, PaintSpace, Scroll & View
// (1:1 port from projection.rs, coordinates.rs, paint_space.rs, paint_view.rs, scroll.rs)
// ============================================================================

/// Pixel grid used by Blink-like paint snapping (`paint_space.rs::PaintPixelGrid`).
pub struct PaintPixelGrid {
    device_pixel_ratio: f32 = 1.0,

    static fn new(dpr: f32): PaintPixelGrid {
        const safe = if (std.math.isFinite(dpr) && dpr > 0.0) dpr else 1.0;
        return PaintPixelGrid{ device_pixel_ratio: safe };
    }

    /// Snaps a single coordinate `pos` (in CSS pixels) to the nearest device pixel boundary.
    fn snapCoord(pos: f64): f64 {
        const scale: f64 = @floatCast(_.device_pixel_ratio);
        if (scale <= 0.0 || !std.math.isFinite(pos)) {
            return 0.0;
        }
        return @round(pos * scale) / scale;
    }

    /// Snaps a `(start, length)` interval so both edges land on device pixel boundaries.
    fn snapAxis(start: f64, length: f64): [2]f64 {
        const snapped_start = _.snapCoord(start);
        const snapped_end = _.snapCoord(start + length);
        const snapped_len = if (snapped_end > snapped_start) (snapped_end - snapped_start) else 0.0;
        const out: [2]f64 = [snapped_start, snapped_len];
        return out;
    }

    /// Snaps a `LayoutRect` to device pixel boundaries without losing visibility.
    fn snapRect(rect: LayoutRect): LayoutRect {
        const rx: f64 = @floatCast(rect.x);
        const rw: f64 = @floatCast(rect.width);
        const ry: f64 = @floatCast(rect.y);
        const rh: f64 = @floatCast(rect.height);
        const sx = _.snapAxis(rx, rw);
        const sy = _.snapAxis(ry, rh);
        const ox: f32 = @floatCast(sx[0]);
        const oy: f32 = @floatCast(sy[0]);
        const ow: f32 = @floatCast(sx[1]);
        const oh: f32 = @floatCast(sy[1]);
        return LayoutRect{
            x: ox,
            y: oy,
            width: ow,
            height: oh,
            visible: rect.visible,
        };
    }
}

/// Controls whether subpixel paint-offset residuals propagate across a property transform
/// (`paint_space.rs::SubpixelPropagation`).
pub struct SubpixelPropagation {
    x: bool = true,
    y: bool = true,

    static fn both(): SubpixelPropagation {
        return SubpixelPropagation{ x: true, y: true };
    }

    static fn none(): SubpixelPropagation {
        return SubpixelPropagation{ x: false, y: false };
    }

    /// Pure unit-scale translations preserve subpixel alignment; skew or non-unit
    /// scale breaks it and resets residual propagation on the affected axes.
    static fn throughTransform(transform: LayoutTransform2D): SubpixelPropagation {
        const scale_x = transform.m[0];
        const skew_y = transform.m[1];
        const skew_x = transform.m[2];
        const scale_y = transform.m[3];
        if (skew_x != 0.0 || skew_y != 0.0) {
            return SubpixelPropagation.none();
        }
        return SubpixelPropagation{
            x: scale_x == 1.0,
            y: scale_y == 1.0,
        };
    }
}

/// Blink-like linear paint space for one projected coordinate space (`paint_space.rs::PaintSpace`).
///
/// Chromium describes this space as the combination of a property transform and
/// a paint offset. Keeping those two values together lets paint snap geometry
/// before applying CSS and scroll property transforms.
pub struct PaintSpace {
    paint_offset: LayoutPoint = LayoutPoint{},
    property_transform: LayoutTransform2D = LayoutTransform2D{},

    static fn root(): PaintSpace {
        return PaintSpace{
            paint_offset: LayoutPoint.zero(),
            property_transform: LayoutTransform2D.identity(),
        };
    }

    fn withOuterTransform(outer: LayoutTransform2D): PaintSpace {
        return PaintSpace{
            paint_offset: _.paint_offset,
            property_transform: outer.concatenate(_.property_transform),
        };
    }

    fn localTransform(): LayoutTransform2D {
        return _.property_transform.concatenate(
            LayoutTransform2D.translation(_.paint_offset.x, _.paint_offset.y),
        );
    }

    fn preTransformRect(rect: LayoutRect): LayoutRect {
        return LayoutRect{
            x: rect.x + _.paint_offset.x,
            y: rect.y + _.paint_offset.y,
            width: rect.width,
            height: rect.height,
            visible: rect.visible,
        };
    }
}

/// Commits the snapped integer portion of `state.paint_offset` into
/// `property_transform` and retains the subpixel residual according to
/// `propagation` (`paint_space.rs::establish_property_space`).
pub fn establishPropertySpace(
    state: PaintSpace,
    property_transform: LayoutTransform2D,
    propagation: SubpixelPropagation,
    grid: PaintPixelGrid,
): PaintSpace {
    const x: f64 = @floatCast(state.paint_offset.x);
    const y: f64 = @floatCast(state.paint_offset.y);
    const snapped_x = grid.snapCoord(x);
    const snapped_y = grid.snapCoord(y);
    const tx: f32 = @floatCast(snapped_x);
    const ty: f32 = @floatCast(snapped_y);
    const translation = LayoutTransform2D.translation(tx, ty);
    const res_x: f32 = @floatCast(x - snapped_x);
    const res_y: f32 = @floatCast(y - snapped_y);

    return PaintSpace{
        property_transform: state.property_transform
            .concatenate(translation)
            .concatenate(property_transform),
        paint_offset: LayoutPoint{
            x: if (propagation.x) res_x else 0.0,
            y: if (propagation.y) res_y else 0.0,
        },
    };
}

/// Geometric anchor kind after CSS containing-block decisions (`coordinates.rs::ProjectionAnchor`).
pub enum ProjectionAnchorKind: u8 {
    Parent = 0,
    Document = 1,
    Viewport = 2,
}

/// Dual document-space transforms for one box (`coordinates.rs::LayoutCoordinateSpace`):
/// - `local_to_document`: includes all ancestor & local CSS 2D transforms.
/// - `local_to_document_ignoring_css_transforms`: layout-only chain used by sticky
///   scrollport calculations and offset metrics.
pub struct LayoutCoordinateSpace {
    local_to_document: LayoutTransform2D = LayoutTransform2D{},
    local_to_document_ignoring_css_transforms: LayoutTransform2D = LayoutTransform2D{},

    static fn identity(): LayoutCoordinateSpace {
        return LayoutCoordinateSpace{
            local_to_document: LayoutTransform2D.identity(),
            local_to_document_ignoring_css_transforms: LayoutTransform2D.identity(),
        };
    }
}

/// Resolved placement input shared by `composeLayoutSpace` and `derivePaintSpace`
/// (`coordinates.rs::ResolvedPlacement`).
pub struct ResolvedPlacement {
    anchor_kind: ProjectionAnchorKind = .Document,
    layout_location_in_parent: LayoutPoint = LayoutPoint{},
    local_sticky_delta_in_parent: LayoutPoint = LayoutPoint{},
    parent_scroll: LayoutPoint? = null,
    local_transform: LayoutTransform2D = LayoutTransform2D{},
    establishes_property_space: bool = false,

    fn positionedLocation(): LayoutPoint {
        return LayoutPoint{
            x: _.layout_location_in_parent.x + _.local_sticky_delta_in_parent.x,
            y: _.layout_location_in_parent.y + _.local_sticky_delta_in_parent.y,
        };
    }
}

/// Composes `LayoutCoordinateSpace` from a `ResolvedPlacement` and its parent space
/// (`coordinates.rs::compose_layout_space`).
pub fn composeLayoutSpace(
    placement: ResolvedPlacement,
    parent_space: LayoutCoordinateSpace,
    viewport_scroll: LayoutPoint,
): LayoutCoordinateSpace {
    let parent_t = LayoutTransform2D.identity();
    let parent_no_css = LayoutTransform2D.identity();

    switch (placement.anchor_kind) {
        .Parent => {
            parent_t = parent_space.local_to_document;
            parent_no_css = parent_space.local_to_document_ignoring_css_transforms;
        },
        .Document => {
            parent_t = LayoutTransform2D.identity();
            parent_no_css = LayoutTransform2D.identity();
        },
        .Viewport => {
            const anchor = LayoutTransform2D.translation(viewport_scroll.x, viewport_scroll.y);
            parent_t = anchor;
            parent_no_css = anchor;
        },
    }

    const loc = placement.positionedLocation();
    const scroll = placement.parent_scroll ?? LayoutPoint.zero();
    const lx: f64 = @floatCast(loc.x);
    const scx: f64 = @floatCast(scroll.x);
    const ly: f64 = @floatCast(loc.y);
    const scy: f64 = @floatCast(scroll.y);
    const dx: f64 = lx - scx;
    const dy: f64 = ly - scy;
    const tx: f32 = @floatCast(dx);
    const ty: f32 = @floatCast(dy);
    const translation = LayoutTransform2D.translation(tx, ty);
    const local_to_parent = translation.concatenate(placement.local_transform);

    return LayoutCoordinateSpace{
        local_to_document: parent_t.concatenate(local_to_parent),
        local_to_document_ignoring_css_transforms: parent_no_css.concatenate(translation),
    };
}

/// Derives a child `PaintSpace` from `placement` and `parent_paint`
/// (`paint_space.rs::derive_paint_space`).
pub fn derivePaintSpace(
    placement: ResolvedPlacement,
    parent_paint: PaintSpace,
    viewport_scroll: LayoutPoint,
    grid: PaintPixelGrid,
): PaintSpace {
    let state = PaintSpace.root();
    switch (placement.anchor_kind) {
        .Parent => {
            state = parent_paint;
        },
        .Document => {
            const neg_vx = -viewport_scroll.x;
            const neg_vy = -viewport_scroll.y;
            state = PaintSpace{
                property_transform: LayoutTransform2D.translation(neg_vx, neg_vy),
                paint_offset: LayoutPoint.zero(),
            };
        },
        .Viewport => {
            state = PaintSpace.root();
        },
    }

    // A scroll container establishes a property space even at scroll offset zero.
    if (ps := placement.parent_scroll) {
        const neg_sx = -ps.x;
        const neg_sy = -ps.y;
        state = establishPropertySpace(
            state,
            LayoutTransform2D.translation(neg_sx, neg_sy),
            SubpixelPropagation.both(),
            grid,
        );
    }

    const loc = placement.positionedLocation();
    state = PaintSpace{
        property_transform: state.property_transform,
        paint_offset: LayoutPoint{
            x: state.paint_offset.x + loc.x,
            y: state.paint_offset.y + loc.y,
        },
    };

    if (placement.establishes_property_space) {
        const prop = SubpixelPropagation.throughTransform(placement.local_transform);
        state = establishPropertySpace(state, placement.local_transform, prop, grid);
    }
    return state;
}

/// Node in the projected clip chain (`projection.rs::LayoutClipNode`).
pub struct LayoutClipNode {
    parent_clip_index: u32 = 0,
    has_parent: bool = false,
    box_id: u32 = NULL_BOX,
    clip_rect: LayoutRect = LayoutRect{},
    border_radius: f32 = 0.0,
}

/// Visual & untransformed scroll translation delta for one local scroll branch
/// (`scroll.rs::ScrollTranslation`).
pub struct ScrollTranslation {
    visual_x: f64 = 0.0,
    visual_y: f64 = 0.0,
    untransformed_x: f64 = 0.0,
    untransformed_y: f64 = 0.0,

    static fn zero(): ScrollTranslation {
        return ScrollTranslation{};
    }

    fn isZero(): bool {
        return _.visual_x == 0.0 && _.visual_y == 0.0 && _.untransformed_x == 0.0 && _.untransformed_y == 0.0;
    }
}

/// Tracks one scroll container's published offset and incremental delta
/// (`scroll.rs::LocalScrollSpace`).
pub struct LocalScrollSpace {
    box_id: u32 = NULL_BOX,
    parent_space_index: u32 = 0,
    has_parent: bool = false,
    published_offset: LayoutPoint = LayoutPoint{},
    translation: ScrollTranslation = ScrollTranslation{},
}

/// Clamps `requested` scroll offset to `[min_offset, max_offset]` (`scroll.rs::clamp_scroll_offset`).
pub fn clampScrollOffset(
    requested: LayoutPoint,
    min_offset: LayoutPoint,
    max_offset: LayoutPoint,
): LayoutPoint {
    return LayoutPoint{
        x: pj_clampF32(pj_sanitizeF32(requested.x), min_offset.x, max_offset.x),
        y: pj_clampF32(pj_sanitizeF32(requested.y), min_offset.y, max_offset.y),
    };
}

/// Applies an incremental scroll delta `(dx, dy)` in the box's linear transform space.
pub fn applyScrollDeltaToTransform(
    base: LayoutTransform2D,
    dx: f32,
    dy: f32,
): LayoutTransform2D {
    if (dx == 0.0 && dy == 0.0) {
        return base;
    }
    const a: f64 = @floatCast(base.m[0]);
    const b: f64 = @floatCast(base.m[1]);
    const c: f64 = @floatCast(base.m[2]);
    const d: f64 = @floatCast(base.m[3]);
    const e: f64 = @floatCast(base.m[4]);
    const f: f64 = @floatCast(base.m[5]);
    const dxf: f64 = @floatCast(dx);
    const dyf: f64 = @floatCast(dy);

    const ne: f32 = @floatCast(e + a * dxf + c * dyf);
    const nf: f32 = @floatCast(f + b * dxf + d * dyf);
    const coeffs: [6]f32 = [
        base.m[0],
        base.m[1],
        base.m[2],
        base.m[3],
        ne,
        nf,
    ];
    return LayoutTransform2D{ m: coeffs };
}

/// Per-box paint view metadata linking a projected box to its clip chain node,
/// paint space, and scrollbar controls (`paint_view.rs::BoxPaintMetadata`).
pub struct BoxPaintMetadata {
    box_id: u32 = NULL_BOX,
    content_clip_index: u32 = 0,
    has_content_clip: bool = false,
    paint_space_index: u32 = 0,
    scrollbar_controls_index: u32 = 0,
    has_scrollbar_controls: bool = false,
}

/// Projected viewport-space geometry for a single layout box (`projection.rs`).
///
/// Captures all three CSS box rectangles mapped into viewport coordinates, the
/// intersected ancestor clip rect, the accumulated 2D affine transform from
/// box-local space to viewport space, sticky displacement, fixed-position flag,
/// and viewport culling status.
pub struct ProjectedBoxGeometry {
    box_id: u32 = NULL_BOX,
    dom_node: u32 = NULL_DOM_NODE,
    viewport_border_rect: LayoutRect = LayoutRect{},
    viewport_padding_rect: LayoutRect = LayoutRect{},
    viewport_content_rect: LayoutRect = LayoutRect{},
    paint_clip_rect: LayoutRect? = null,
    accumulated_transform: LayoutTransform2D = LayoutTransform2D{},
    sticky_offset_x: f32 = 0.0,
    sticky_offset_y: f32 = 0.0,
    is_fixed: bool = false,
    is_culled: bool = false,

    static fn empty(box_id: u32, dom_node: u32): ProjectedBoxGeometry {
        return ProjectedBoxGeometry{
            box_id: box_id,
            dom_node: dom_node,
            viewport_border_rect: LayoutRect.zero(),
            viewport_padding_rect: LayoutRect.zero(),
            viewport_content_rect: LayoutRect.zero(),
            paint_clip_rect: null,
            accumulated_transform: LayoutTransform2D.identity(),
            sticky_offset_x: 0.0,
            sticky_offset_y: 0.0,
            is_fixed: false,
            is_culled: true,
        };
    }

    /// Maps a point in viewport coordinates `(vx, vy)` into this box's local
    /// coordinate space using the exact f64 affine inverse of `accumulated_transform`.
    fn mapViewportToLocal(vx: f32, vy: f32): LayoutPoint? {
        if (!std.math.isFinite(vx) || !std.math.isFinite(vy)) {
            return null;
        }
        if (inv := _.accumulated_transform.inverse()) {
            return inv.mapPoint(vx, vy);
        }
        return null;
    }

    /// Maps a box-local point `(lx, ly)` into viewport coordinates.
    fn mapLocalToViewport(lx: f32, ly: f32): LayoutPoint {
        return _.accumulated_transform.mapPoint(lx, ly);
    }
}

/// Complete output of `projectLayoutTree`: dense per-box viewport projections,
/// Blink-like `PaintSpace` array, intersected clip chain, dual overflow bounds,
/// scrollbar reservations, and paint view metadata.
pub struct ProjectionResult {
    allocator: std.mem.Allocator;
    boxes: ManagedVec<ProjectedBoxGeometry>;
    paint_spaces: ManagedVec<PaintSpace>;
    clip_chain: ManagedVec<LayoutClipNode>;
    overflow_bounds: ManagedVec<BoxOverflowBounds>;
    scrollbar_reservations: ManagedVec<ScrollbarReservation>;
    scrollbar_controls: ManagedVec<LayoutScrollbarControls>;
    metadata: ManagedVec<BoxPaintMetadata>;
    viewport: LayoutRect = LayoutRect{},
    scroll_x: f32 = 0.0,
    scroll_y: f32 = 0.0,

    static fn empty(allocator: std.mem.Allocator, viewport: LayoutRect): ProjectionResult {
        return ProjectionResult{
            allocator: allocator,
            boxes: ManagedVec<ProjectedBoxGeometry>.init(allocator),
            paint_spaces: ManagedVec<PaintSpace>.init(allocator),
            clip_chain: ManagedVec<LayoutClipNode>.init(allocator),
            overflow_bounds: ManagedVec<BoxOverflowBounds>.init(allocator),
            scrollbar_reservations: ManagedVec<ScrollbarReservation>.init(allocator),
            scrollbar_controls: ManagedVec<LayoutScrollbarControls>.init(allocator),
            metadata: ManagedVec<BoxPaintMetadata>.init(allocator),
            viewport: viewport,
            scroll_x: 0.0,
            scroll_y: 0.0,
        };
    }

    fn deinit(*_) {
        _.boxes.deinit();
        _.paint_spaces.deinit();
        _.clip_chain.deinit();
        _.overflow_bounds.deinit();
        _.scrollbar_reservations.deinit();
        _.scrollbar_controls.deinit();
        _.metadata.deinit();
    }

    /// Returns the projected geometry for `box_id`, or `null` if out of range.
    fn getProjected(box_id: u32): ProjectedBoxGeometry? {
        const idx: usize = @as(usize, box_id);
        if (box_id == NULL_BOX || idx >= _.boxes.items.len) {
            return null;
        }
        return _.boxes.items[idx];
    }

    /// Returns the viewport-space bounding rect for `dom_node`, unioning all
    /// fragments belonging to `dom_node` (supporting split inlines).
    fn getViewportRectForDom(tree: *const MoliLayoutTree, dom_node: u32): LayoutRect {
        if (dom_node == NULL_DOM_NODE) {
            return LayoutRect.zero();
        }
        const principal = tree.boxForDomNode(dom_node);
        if (principal == NULL_BOX) {
            return LayoutRect.zero();
        }
        const p_idx: usize = @as(usize, principal);
        if (p_idx >= _.boxes.items.len) {
            return LayoutRect.zero();
        }
        let result = _.boxes.items[p_idx].viewport_border_rect;

        // Union continuation fragments for inline / text-run nodes sharing `dom_node`.
        if (tree.isValidBox(principal)) {
            const p_node = tree.boxes.items[p_idx];
            if (p_node.kind == LayoutNodeKind.Inline || p_node.kind == LayoutNodeKind.TextRun) {
                let i: usize = 1;
                while (i < _.boxes.items.len) : (i += 1) {
                    const bid: u32 = @intCast(i);
                    if (bid == principal) {
                        continue;
                    }
                    const proj = _.boxes.items[i];
                    if (proj.dom_node == dom_node) {
                        result = result.unionWith(proj.viewport_border_rect);
                    }
                }
            }
        }
        return result;
    }

    /// Maps a viewport coordinate `(vx, vy)` into `box_id`'s local coordinate space.
    /// Returns `null` if `box_id` is invalid or its transform matrix is singular.
    fn mapViewportToBoxLocal(box_id: u32, vx: f32, vy: f32): LayoutPoint? {
        const idx: usize = @as(usize, box_id);
        if (box_id == NULL_BOX || idx >= _.boxes.items.len) {
            return null;
        }
        return _.boxes.items[idx].mapViewportToLocal(vx, vy);
    }

    /// Maps a box-local coordinate `(lx, ly)` into viewport space.
    fn mapBoxLocalToViewport(box_id: u32, lx: f32, ly: f32): LayoutPoint? {
        const idx: usize = @as(usize, box_id);
        if (box_id == NULL_BOX || idx >= _.boxes.items.len) {
            return null;
        }
        return _.boxes.items[idx].mapLocalToViewport(lx, ly);
    }

    fn getPaintSpace(box_id: u32): PaintSpace {
        const idx: usize = @as(usize, box_id);
        if (box_id == NULL_BOX || idx >= _.paint_spaces.items.len) {
            return PaintSpace.root();
        }
        return _.paint_spaces.items[idx];
    }

    fn getOverflowBounds(box_id: u32): BoxOverflowBounds {
        const idx: usize = @as(usize, box_id);
        if (box_id == NULL_BOX || idx >= _.overflow_bounds.items.len) {
            return BoxOverflowBounds.zero();
        }
        return _.overflow_bounds.items[idx];
    }

    fn getScrollbarReservation(box_id: u32): ScrollbarReservation {
        const idx: usize = @as(usize, box_id);
        if (box_id == NULL_BOX || idx >= _.scrollbar_reservations.items.len) {
            return ScrollbarReservation.zero();
        }
        return _.scrollbar_reservations.items[idx];
    }

    /// Incrementally updates root scroll offset across all non-fixed projected
    /// boxes without re-running full tree projection (`scroll.rs::refresh`).
    fn refreshRootScroll(*_, new_scroll_x: f32, new_scroll_y: f32) {
        const sx = pj_sanitizeF32(new_scroll_x);
        const sy = pj_sanitizeF32(new_scroll_y);
        const dx = _.scroll_x - sx;
        const dy = _.scroll_y - sy;
        if (dx == 0.0 && dy == 0.0) {
            return;
        }
        _.scroll_x = sx;
        _.scroll_y = sy;

        const shift = LayoutTransform2D.translation(dx, dy);
        let i: usize = 1;
        while (i < _.boxes.items.len) : (i += 1) {
            if (_.boxes.items[i].is_fixed) {
                continue;
            }
            _.boxes.items[i].viewport_border_rect = _.boxes.items[i].viewport_border_rect.offsetBy(dx, dy);
            _.boxes.items[i].viewport_padding_rect = _.boxes.items[i].viewport_padding_rect.offsetBy(dx, dy);
            _.boxes.items[i].viewport_content_rect = _.boxes.items[i].viewport_content_rect.offsetBy(dx, dy);
            _.boxes.items[i].accumulated_transform = shift.concatenate(_.boxes.items[i].accumulated_transform);

            if (clip := _.boxes.items[i].paint_clip_rect) {
                _.boxes.items[i].paint_clip_rect = clip.offsetBy(dx, dy);
            }

            // Recompute culling against viewport and clip rect.
            let visible_rect = _.boxes.items[i].viewport_border_rect;
            if (clip := _.boxes.items[i].paint_clip_rect) {
                visible_rect = visible_rect.clipBy(clip);
            }
            _.boxes.items[i].is_culled = !_.viewport.intersects(visible_rect);
        }
    }
}

/// Top-down projection traversal state carried from parent to children.
struct ProjectionWalkState {
    /// Accumulated 2D affine transform mapping document/box-local coordinates to viewport space.
    accumulated_transform: LayoutTransform2D = LayoutTransform2D{},
    /// Accumulated Blink-like paint space for subpixel snapping.
    paint_space: PaintSpace = PaintSpace{},
    /// Intersected ancestor clip rectangle in viewport space (`null` = unclipped).
    clip_rect: LayoutRect? = null,
    /// Index of nearest ancestor clip node in `result.clip_chain`.
    parent_clip_index: u32 = 0,
    has_parent_clip: bool = false,
    /// Nearest ancestor scroll container's viewport-space scrollport (used by `position: sticky`).
    nearest_scrollport: LayoutRect = LayoutRect{},
    /// Per-axis nearest ancestor scrollport (X and Y independently; `overflow: clip` skipped).
    nearest_scrollport_x: LayoutRect = LayoutRect{},
    nearest_scrollport_y: LayoutRect = LayoutRect{},
    /// Nearest absolute-containing-block ancestor's per-axis scrollport.
    abs_cb_scrollport_x: LayoutRect = LayoutRect{},
    abs_cb_scrollport_y: LayoutRect = LayoutRect{},
    /// Nearest ancestor containing block rect in viewport space (used by `position: sticky`).
    containing_block_rect: LayoutRect = LayoutRect{},
    /// Whether this subtree is anchored to a `position: fixed` ancestor.
    in_fixed_subtree: bool = false,
}

fn pj_intersectOptionalClip(current: LayoutRect?, incoming: LayoutRect): LayoutRect {
    if (cur := current) {
        return cur.clipBy(incoming);
    }
    return incoming;
}

fn pj_mapRectByTransform(xform: LayoutTransform2D, rect: LayoutRect): LayoutRect {
    if (xform.isIdentity()) {
        return rect;
    }
    const quad = xform.mapRect(rect);
    return quad.boundingRect(rect.visible);
}

/// Returns true if `cv` establishes a containing block for `position: fixed`
/// descendants (CSS Transforms 1 / CSS Containment / CSS Filter Effects).
fn pj_establishesFixedContainingBlock(cv: *const stylo.ComputedValues): bool {
    return cv.visual.establishes_transform_containing_block
        || cv.visual.has_transform
        || cv.visual.establishes_filter_containing_block
        || cv.containment.contain_layout
        || cv.containment.contain_paint;
}

/// Recursive top-down projection walk (`projection.rs::OutputProjection`).
///
/// For each box:
/// 1. Resets root scroll for `position: fixed` boxes not trapped inside a
///    transformed/filtered/contained ancestor.
/// 2. Computes `position: sticky` displacement via `computeStickyOffset(...)`
///    against the nearest scrollport and containing block.
/// 3. Concatenates this box's local CSS 2D transform around its border-box center.
/// 4. Projects `border_box`, `padding_box`, and `content_box` into viewport space
///    and evaluates conservative culling against `viewport` & `paint_clip_rect`.
/// 5. Computes dual `BoxOverflowBounds` and `ScrollbarReservation` / controls.
/// 6. Updates clip rect and descendant scroll translation before recursing into children.
fn pj_walkProjectBox(
    result: *ProjectionResult,
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    box_id: u32,
    parent_state: ProjectionWalkState,
    viewport: LayoutRect,
    root_scroll_x: f32,
    root_scroll_y: f32,
    grid: PaintPixelGrid,
    depth: u32,
)! {
    if (!tree.isValidBox(box_id) || depth >= PJ_MAX_DEPTH) {
        return;
    }

    const idx: usize = @as(usize, box_id);
    const node = tree.boxes.items[idx];
    const sidx_opt = pj_styleIndexForBox(styles, node);

    let pos_kind: stylo.PositionKind = .Static;
    if (sidx := sidx_opt) {
        pos_kind = styles[sidx].position.position;
    }
    const is_fixed_own = (pos_kind == .Fixed);
    const is_sticky = (pos_kind == .Sticky);
    const is_fixed = is_fixed_own || parent_state.in_fixed_subtree;

    // 1. Base transform & paint space for this box.
    // A `position: fixed` element resets root scroll and ancestor clips (unless
    // anchored inside a fixed-containing-block ancestor, which is already encoded
    // in `parent_state.in_fixed_subtree`).
    let cur_transform = parent_state.accumulated_transform;
    let cur_paint = parent_state.paint_space;
    let cur_clip = parent_state.clip_rect;
    let cur_parent_clip_idx = parent_state.parent_clip_index;
    let cur_has_parent_clip = parent_state.has_parent_clip;

    if (is_fixed_own && !parent_state.in_fixed_subtree) {
        cur_transform = LayoutTransform2D.identity();
        cur_paint = PaintSpace.root();
        cur_clip = null;
        cur_parent_clip_idx = 0;
        cur_has_parent_clip = false;
    }

    // 2. Compute `position: sticky` offset using `paint_list.cp::computeStickyOffset`.
    let sticky_dx: f32 = 0.0;
    let sticky_dy: f32 = 0.0;
    if (is_sticky) {
        if (sidx := sidx_opt) {
            const sp_x = parent_state.nearest_scrollport_x;
            const sp_y = parent_state.nearest_scrollport_y;
            const scrollport = LayoutRect.new(sp_x.x, sp_y.y, sp_x.width, sp_y.height);
            const constraints = StickyConstraints.fromComputedValues(&styles[sidx], scrollport);
            if (constraints.hasAny()) {
                const base_vp_rect = pj_mapRectByTransform(cur_transform, node.border_box);
                const sticky_delta = computeStickyOffsetWithMargins(
                    base_vp_rect,
                    parent_state.containing_block_rect,
                    scrollport,
                    constraints,
                    node.margin.top,
                    node.margin.right,
                    node.margin.bottom,
                    node.margin.left,
                );
                sticky_dx = sticky_delta[0];
                sticky_dy = sticky_delta[1];
                if (sticky_dx != 0.0 || sticky_dy != 0.0) {
                    const sticky_t = LayoutTransform2D.translation(sticky_dx, sticky_dy);
                    cur_transform = sticky_t.concatenate(cur_transform);
                    cur_paint = PaintSpace{
                        paint_offset: LayoutPoint{
                            x: cur_paint.paint_offset.x + sticky_dx,
                            y: cur_paint.paint_offset.y + sticky_dy,
                        },
                        property_transform: cur_paint.property_transform,
                    };
                }
            }
        }
    }

    // 3. Apply this box's local CSS 2D transform around its border-box center.
    let establishes_prop_space = false;
    let local_t = LayoutTransform2D.identity();
    if (pj_boxHasTransform(styles, node)) {
        const raw_t = pj_boxLocalTransform(styles, node);
        if (!raw_t.isIdentity() && raw_t.isFinite()) {
            const ox = node.border_box.x + node.border_box.width * 0.5;
            const oy = node.border_box.y + node.border_box.height * 0.5;
            const neg_ox = -ox;
            const neg_oy = -oy;
            local_t = LayoutTransform2D.translation(ox, oy)
                .concatenate(raw_t)
                .concatenate(LayoutTransform2D.translation(neg_ox, neg_oy));
            cur_transform = cur_transform.concatenate(local_t);
            establishes_prop_space = true;
        }
    }

    if (establishes_prop_space) {
        const prop = SubpixelPropagation.throughTransform(local_t);
        cur_paint = establishPropertySpace(cur_paint, local_t, prop, grid);
    }

    // 4. Project border, padding, and content boxes into viewport space.
    let vp_border = pj_mapRectByTransform(cur_transform, node.border_box);
    vp_border.visible = node.visible && node.border_box.visible;
    let vp_padding = pj_mapRectByTransform(cur_transform, node.padding_box);
    vp_padding.visible = node.visible && node.padding_box.visible;
    let vp_content = pj_mapRectByTransform(cur_transform, node.content_box);
    vp_content.visible = node.visible && node.content_box.visible;

    // 5. Compute dual overflow bounds and scrollbar reservations for this box.
    const ov_bounds = computeBoxOverflowBounds(tree, styles, box_id);
    result.overflow_bounds.items[idx] = ov_bounds;

    const modes = pj_boxOverflowModes(styles, node);
    const ov_x = modes[0];
    const ov_y = modes[1];
    const is_scroller = overflowEstablishesScrollContainer(ov_x, ov_y);
    const is_rtl = pj_boxIsRtl(styles, node);

    let sb_width_kind: stylo.ScrollbarWidthKind = .Auto;
    let sb_gutter_stable = false;
    let border_radius: f32 = 0.0;
    if (sidx := sidx_opt) {
        const cv = styles[sidx];
        sb_width_kind = cv.containment.scrollbar_width;
        sb_gutter_stable = cv.containment.scrollbar_gutter_stable;
        border_radius = pj_nonNegative(cv.mpb.border_radius_px);
    }

    const scroll_w = pj_maxF32(node.scroll.scroll_width, ov_bounds.scrollable.width);
    const scroll_h = pj_maxF32(node.scroll.scroll_height, ov_bounds.scrollable.height);

    const sb_res = computeScrollbarReservation(
        node.padding_box,
        scroll_w,
        scroll_h,
        node.scroll.scroll_left,
        node.scroll.scroll_top,
        ov_x,
        ov_y,
        sb_width_kind,
        sb_gutter_stable,
        is_rtl,
    );
    result.scrollbar_reservations.items[idx] = sb_res;

    let sb_ctrl_idx: u32 = 0;
    let has_sb_ctrl = false;
    if (sb_res.has_vertical || sb_res.has_horizontal) {
        const ctrls = buildScrollbarControlsFromReservation(
            node.padding_box,
            sb_res,
            scroll_w,
            scroll_h,
            node.scroll.scroll_left,
            node.scroll.scroll_top,
            is_rtl,
        );
        sb_ctrl_idx = @intCast(result.scrollbar_controls.items.len);
        result.scrollbar_controls.push(ctrls)?;
        has_sb_ctrl = true;
    }

    // 6. Evaluate conservative culling using ink overflow & clip rect.
    const vp_ink = pj_mapRectByTransform(cur_transform, ov_bounds.ink);
    let test_rect = vp_border.unionWith(vp_ink);
    if (clip := cur_clip) {
        test_rect = test_rect.clipBy(clip);
    }
    const is_culled = !node.visible || !viewport.intersects(test_rect);

    // Store projected box geometry and paint space.
    result.boxes.items[idx] = ProjectedBoxGeometry{
        box_id: box_id,
        dom_node: node.dom_node,
        viewport_border_rect: vp_border,
        viewport_padding_rect: vp_padding,
        viewport_content_rect: vp_content,
        paint_clip_rect: cur_clip,
        accumulated_transform: cur_transform,
        sticky_offset_x: sticky_dx,
        sticky_offset_y: sticky_dy,
        is_fixed: is_fixed,
        is_culled: is_culled,
    };
    result.paint_spaces.items[idx] = cur_paint;

    // 7. Prepare child traversal state:
    //    - Intersect clip rect if this box clips overflow.
    //    - Apply this box's own scroll offset to descendants (not to itself).
    //    - Update nearest scrollport & containing block for sticky descendants.
    let child_transform = cur_transform;
    let child_paint = cur_paint;
    let child_clip = cur_clip;
    let child_parent_clip_idx = cur_parent_clip_idx;
    let child_has_parent_clip = cur_has_parent_clip;
    let child_scrollport_x = parent_state.nearest_scrollport_x;
    let child_scrollport_y = parent_state.nearest_scrollport_y;
    if (is_fixed_own && !parent_state.in_fixed_subtree) {
        child_scrollport_x = viewport;
        child_scrollport_y = viewport;
    } else if (pos_kind == .Absolute) {
        child_scrollport_x = parent_state.abs_cb_scrollport_x;
        child_scrollport_y = parent_state.abs_cb_scrollport_y;
    }

    // Root (`html`) and propagated `body` overflow propagate to the viewport scrollport;
    // do not treat them as nested scrollports or double-apply scroll offsets.
    const is_root_or_propagated_body = (box_id == tree.root_box) ||
        (node.parent == tree.root_box && node.scroll.scroll_top == 0.0 && node.scroll.scroll_left == 0.0 &&
        pj_styleIndexForBox(styles, tree.boxes.items[@as(usize, tree.root_box)]) != null);

    const clips_any = overflowClipsAxis(ov_x) || overflowClipsAxis(ov_y) || node.clipsAnyOverflow();
    if (clips_any && box_id != tree.root_box && !is_root_or_propagated_body) {
        const scrollport_local = sb_res.scrollportRect(node.padding_box, is_rtl);
        const vp_scrollport = pj_mapRectByTransform(cur_transform, scrollport_local);
        const next_clip = pj_intersectOptionalClip(cur_clip, vp_scrollport);
        child_clip = next_clip;

        const clip_idx: u32 = @intCast(result.clip_chain.items.len);
        result.clip_chain.push(LayoutClipNode{
            parent_clip_index: cur_parent_clip_idx,
            has_parent: cur_has_parent_clip,
            box_id: box_id,
            clip_rect: next_clip,
            border_radius: border_radius,
        })?;
        child_parent_clip_idx = clip_idx;
        child_has_parent_clip = true;

        const x_scrolls = (ov_x == .Hidden || ov_x == .Scroll || ov_x == .Auto);
        const y_scrolls = (ov_y == .Hidden || ov_y == .Scroll || ov_y == .Auto);
        if (x_scrolls) {
            child_scrollport_x = vp_scrollport;
        }
        if (y_scrolls) {
            child_scrollport_y = vp_scrollport;
        }
    }

    // Store paint view metadata for this box.
    result.metadata.items[idx] = BoxPaintMetadata{
        box_id: box_id,
        content_clip_index: child_parent_clip_idx,
        has_content_clip: child_has_parent_clip,
        paint_space_index: box_id,
        scrollbar_controls_index: sb_ctrl_idx,
        has_scrollbar_controls: has_sb_ctrl,
    };

    // Apply scroll container offset to descendants.
    let is_inline_or_contents = false;
    if (sidx := sidx_opt) {
        const dk = styles[sidx].box.display;
        is_inline_or_contents = (dk == .Inline || dk == .Contents);
    }
    let child_cb_rect = if (is_inline_or_contents) parent_state.containing_block_rect else vp_content;
    if (box_id != tree.root_box && !is_root_or_propagated_body) {
        const sx = pj_sanitizeF32(node.scroll.scroll_left);
        const sy = pj_sanitizeF32(node.scroll.scroll_top);
        if (is_scroller || sx != 0.0 || sy != 0.0) {
            const neg_sx = -sx;
            const neg_sy = -sy;
            const scroll_t = LayoutTransform2D.translation(neg_sx, neg_sy);
            child_transform = child_transform.concatenate(scroll_t);
            child_paint = establishPropertySpace(child_paint, scroll_t, SubpixelPropagation.both(), grid);
            if (!is_inline_or_contents) {
                const pad_h = pj_nonNegative(node.padding.left) + pj_nonNegative(node.padding.right);
                const pad_v = pj_nonNegative(node.padding.top) + pj_nonNegative(node.padding.bottom);
                child_cb_rect = LayoutRect{
                    x: vp_content.x - sx,
                    y: vp_content.y - sy,
                    width: pj_maxF32(vp_content.width, scroll_w - pad_h),
                    height: pj_maxF32(vp_content.height, scroll_h - pad_v),
                    visible: vp_content.visible,
                };
            }
        }
    }

    let child_fixed_subtree = is_fixed;
    let child_abs_cb_sp_x = if (is_fixed_own && !parent_state.in_fixed_subtree) viewport else parent_state.abs_cb_scrollport_x;
    let child_abs_cb_sp_y = if (is_fixed_own && !parent_state.in_fixed_subtree) viewport else parent_state.abs_cb_scrollport_y;
    let establishes_abs_cb = (box_id == tree.root_box) || (pos_kind != .Static);
    if (sidx := sidx_opt) {
        if (pj_establishesFixedContainingBlock(&styles[sidx])) {
            child_fixed_subtree = true;
            establishes_abs_cb = true;
        }
    }
    if (establishes_abs_cb) {
        child_abs_cb_sp_x = child_scrollport_x;
        child_abs_cb_sp_y = child_scrollport_y;
    }

    const child_scrollport = LayoutRect.new(
        child_scrollport_x.x,
        child_scrollport_y.y,
        child_scrollport_x.width,
        child_scrollport_y.height,
    );

    const next_state = ProjectionWalkState{
        accumulated_transform: child_transform,
        paint_space: child_paint,
        clip_rect: child_clip,
        parent_clip_index: child_parent_clip_idx,
        has_parent_clip: child_has_parent_clip,
        nearest_scrollport: child_scrollport,
        nearest_scrollport_x: child_scrollport_x,
        nearest_scrollport_y: child_scrollport_y,
        abs_cb_scrollport_x: child_abs_cb_sp_x,
        abs_cb_scrollport_y: child_abs_cb_sp_y,
        containing_block_rect: child_cb_rect,
        in_fixed_subtree: child_fixed_subtree,
    };

    // Recurse into children in tree order.
    let child_id = node.first_child;
    while (tree.isValidBox(child_id)) {
        const next_sib = tree.boxes.items[@as(usize, child_id)].next_sibling;
        pj_walkProjectBox(
            result,
            tree,
            styles,
            child_id,
            next_state,
            viewport,
            root_scroll_x,
            root_scroll_y,
            grid,
            depth + 1,
        )?;
        if (next_sib == child_id) {
            break;
        }
        child_id = next_sib;
    }
}

/// Projects the entire `MoliLayoutTree` into viewport coordinates in a single
/// top-down pass:
/// - Concatenates nested 2D CSS transforms
/// - Applies root scroll and nested scroll container offsets
/// - Computes `position: sticky` clamping against nearest scrollports
/// - Resets root scroll for `position: fixed` boxes
/// - Maintains intersected `paint_clip_rect` clip chains and conservative culling
/// - Computes dual Ink/Scrollable overflow bounds and scrollbar reservations.
pub fn projectLayoutTree(
    allocator: std.mem.Allocator,
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    viewport: LayoutRect,
    root_scroll_x: f32,
    root_scroll_y: f32,
): ProjectionResult! {
    const count = tree.boxes.items.len;
    const safe_sx = pj_sanitizeF32(root_scroll_x);
    const safe_sy = pj_sanitizeF32(root_scroll_y);

    let result = ProjectionResult{
        allocator: allocator,
        boxes: ManagedVec<ProjectedBoxGeometry>.init(allocator),
        paint_spaces: ManagedVec<PaintSpace>.init(allocator),
        clip_chain: ManagedVec<LayoutClipNode>.init(allocator),
        overflow_bounds: ManagedVec<BoxOverflowBounds>.init(allocator),
        scrollbar_reservations: ManagedVec<ScrollbarReservation>.init(allocator),
        scrollbar_controls: ManagedVec<LayoutScrollbarControls>.init(allocator),
        metadata: ManagedVec<BoxPaintMetadata>.init(allocator),
        viewport: viewport,
        scroll_x: safe_sx,
        scroll_y: safe_sy,
    };

    result.boxes.reserve(count)?;
    result.paint_spaces.reserve(count)?;
    result.overflow_bounds.reserve(count)?;
    result.scrollbar_reservations.reserve(count)?;
    result.metadata.reserve(count)?;

    let i: usize = 0;
    while (i < count) : (i += 1) {
        const bid: u32 = @intCast(i);
        const dom = if (i < count) tree.boxes.items[i].dom_node else NULL_DOM_NODE;
        result.boxes.appendAssumeCapacity(ProjectedBoxGeometry.empty(bid, dom));
        result.paint_spaces.appendAssumeCapacity(PaintSpace.root());
        result.overflow_bounds.appendAssumeCapacity(BoxOverflowBounds.zero());
        result.scrollbar_reservations.appendAssumeCapacity(ScrollbarReservation.zero());
        result.metadata.appendAssumeCapacity(BoxPaintMetadata{ box_id: bid });
    }

    if (!tree.isValidBox(tree.root_box)) {
        return result;
    }

    const neg_sx = -safe_sx;
    const neg_sy = -safe_sy;
    const root_scroll_t = LayoutTransform2D.translation(neg_sx, neg_sy);
    const grid = PaintPixelGrid.new(1.0);

    const initial_state = ProjectionWalkState{
        accumulated_transform: root_scroll_t,
        paint_space: PaintSpace{
            paint_offset: LayoutPoint.zero(),
            property_transform: root_scroll_t,
        },
        clip_rect: null,
        parent_clip_index: 0,
        has_parent_clip: false,
        nearest_scrollport: viewport,
        nearest_scrollport_x: viewport,
        nearest_scrollport_y: viewport,
        abs_cb_scrollport_x: viewport,
        abs_cb_scrollport_y: viewport,
        containing_block_rect: viewport,
        in_fixed_subtree: false,
    };

    pj_walkProjectBox(
        &result,
        tree,
        styles,
        tree.root_box,
        initial_state,
        viewport,
        safe_sx,
        safe_sy,
        grid,
        0,
    )?;

    return result;
}
