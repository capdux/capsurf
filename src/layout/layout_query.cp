// Source: 1:1 port from _ref/moli/moli-layout/src/layout_tree/{source_query,query,scroll_query,pass_result,tree}.rs | Synced: 2026-12-04
//
// Pure CP CSSOM-View geometry & source-provenance query engine, LayoutTreeQuery
// trait contract, scroll-container & scrollIntoView delta solver, Intersection
// geometry projection, layout pass timings & retention budgets, tree invariant
// validator, and human-readable layout tree debug dumper for CapSurf.

import * as stylo from "cap:css/stylo";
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
    OffsetMetrics,
    HitTestResult,
    LayoutPassStats,
    NULL_BOX,
    NULL_DOM_NODE,
} from "./layout_model.cp";
import {
    ProjectionResult,
    ProjectedBoxGeometry,
    ScrollbarReservation,
    LayoutScrollbarControls,
    BoxOverflowBounds,
    LayoutClipNode,
    PaintSpace,
    CLASSIC_SCROLLBAR_THICKNESS,
    THIN_SCROLLBAR_THICKNESS,
    overflowEstablishesScrollContainer,
    overflowClipsAxis,
    clampScrollOffset,
} from "./projection.cp";
import {
    LayoutDisplay,
    LayoutPosition,
    classifyDisplay,
    classifyPosition,
} from "./style_bridge.cp";

// ============================================================================
// Section 1: Module Constants, Numeric Utilities & CSSOM Absolute Zoom
// ============================================================================

/// Default maximum retained layout box budget (`tree.rs::MAX_RETAINED_LAYOUT_BOXES`).
pub const MAX_RETAINED_LAYOUT_BOXES: usize = 1000000;
/// Default maximum retained layout fragment budget (`tree.rs::MAX_RETAINED_LAYOUT_FRAGMENTS`).
pub const MAX_RETAINED_LAYOUT_FRAGMENTS: usize = 4000000;
/// Default maximum retained layout tree memory budget in bytes (256 MiB).
pub const MAX_RETAINED_LAYOUT_TREE_BYTES: usize = 256 * 1024 * 1024;
/// Maximum ancestor traversal guard for zero-cycle layout tree walks.
pub const MAX_QUERY_TREE_DEPTH: u32 = 512;
/// Maximum sibling walk guard to prevent runaway loops on corrupted arenas.
pub const MAX_QUERY_SIBLING_GUARD: u32 = 65536;
/// Default caret width in CSS pixels for `caretPositionFromPoint`.
pub const DEFAULT_CARET_WIDTH_PX: f32 = 1.0;

const LQ_EPSILON: f32 = 1.0e-5;
const LQ_FLOAT_TOLERANCE: f32 = 1.0e-4;
const LQ_EMPTY_STYLES: [0]stylo.ComputedValues = [];

fn lq_minF32(a: f32, b: f32): f32 {
    return if (a < b) a else b;
}

fn lq_maxF32(a: f32, b: f32): f32 {
    return if (a > b) a else b;
}

fn lq_clampF32(val: f32, lo: f32, hi: f32): f32 {
    if (!std.math.isFinite(val)) {
        return lo;
    }
    if (val < lo) {
        return lo;
    }
    if (val > hi) {
        return hi;
    }
    return val;
}

fn lq_sanitizeF32(v: f32): f32 {
    return if (std.math.isFinite(v)) v else 0.0;
}

fn lq_nonNegative(v: f32): f32 {
    if (!std.math.isFinite(v) || v < 0.0) {
        return 0.0;
    }
    return v;
}

fn lq_approxEq(a: f32, b: f32, tol: f32): bool {
    const diff = a - b;
    return @abs(diff) <= tol;
}

/// Looks up the `stylo.ComputedValues` entry for a layout box's `dom_node`.
fn lq_styleIndexForBox(styles: []const stylo.ComputedValues, node: LayoutBoxNode): usize? {
    if (node.dom_node == NULL_DOM_NODE) {
        return null;
    }
    const idx: usize = @as(usize, node.dom_node);
    if (idx >= styles.len) {
        return null;
    }
    return idx;
}

/// Returns true if `cv` establishes a containing block for `position: fixed`
/// descendants (CSS Transforms 1 / CSS Filter Effects / CSS Containment).
fn lq_establishesFixedContainingBlock(cv: *const stylo.ComputedValues): bool {
    return cv.visual.establishes_transform_containing_block
        || cv.visual.has_transform
        || cv.visual.establishes_filter_containing_block
        || cv.containment.contain_layout
        || cv.containment.contain_paint;
}

/// Returns true if `cv` establishes a containing block for `position: absolute`
/// descendants (any non-static position or fixed-CB establishing property).
fn lq_establishesPositionedContainingBlock(cv: *const stylo.ComputedValues): bool {
    const pos = classifyPosition(cv);
    if (pos != .Static) {
        return true;
    }
    return lq_establishesFixedContainingBlock(cv);
}

/// Returns true if `cv` has horizontal writing mode (`horizontal-tb`).
fn lq_isHorizontalWritingMode(cv: *const stylo.ComputedValues): bool {
    return cv.inherited_box.writing_mode == .HorizontalTb;
}

/// Converts an axis-aligned `LayoutRect` into a 4-corner `LayoutQuad` in TL, TR, BR, BL order.
fn lq_quadFromRect(rect: LayoutRect): LayoutQuad {
    return LayoutQuad{
        p0: LayoutPoint{ x: rect.x, y: rect.y },
        p1: LayoutPoint{ x: rect.right(), y: rect.y },
        p2: LayoutPoint{ x: rect.right(), y: rect.bottom() },
        p3: LayoutPoint{ x: rect.x, y: rect.bottom() },
    };
}

/// Computes the axis-aligned union quad of two viewport-space `LayoutQuad`s
/// (`source_query.rs::axis_aligned_union`).
fn lq_axisAlignedUnion(left: LayoutQuad, right: LayoutQuad): LayoutQuad {
    const lr = left.boundingRect(true);
    const rr = right.boundingRect(true);
    const united = lr.unionWith(rr);
    return lq_quadFromRect(united);
}

/// Checks whether a `LayoutRect` has all finite coordinates and non-negative dimensions.
fn lq_isRectFiniteAndNonNeg(rect: LayoutRect): bool {
    if (!std.math.isFinite(rect.x) || !std.math.isFinite(rect.y)) {
        return false;
    }
    if (!std.math.isFinite(rect.width) || !std.math.isFinite(rect.height)) {
        return false;
    }
    return rect.width >= 0.0 && rect.height >= 0.0;
}

/// Checks whether an `EdgeSizes` struct has all finite components.
fn lq_areEdgesFinite(edges: EdgeSizes): bool {
    return std.math.isFinite(edges.top)
        && std.math.isFinite(edges.right)
        && std.math.isFinite(edges.bottom)
        && std.math.isFinite(edges.left);
}

/// Snaps a CSS origin + extent to the physical device-pixel grid in f64 precision
/// (`source_query.rs::snapped_device_pixel_extent`).
///
/// The untransformed layout origin and size already include CSS zoom. Both
/// edges snap to the same device-pixel grid, including at negative offsets.
pub fn snappedDevicePixelExtent(origin: f32, size: f32, device_pixel_ratio: f64): f64 {
    const dpr = if (std.math.isFinite(device_pixel_ratio) && device_pixel_ratio > 0.0)
        device_pixel_ratio
    else
        1.0;
    const orig_f64: f64 = @floatCast(lq_sanitizeF32(origin));
    const size_f64: f64 = @floatCast(lq_nonNegative(size));
    const scaled_origin = orig_f64 * dpr;
    const start = scaled_origin - @floor(scaled_origin);
    const end = start + size_f64 * dpr;
    const snapped = @floor(end + 0.5) - @floor(start + 0.5);
    return if (snapped > 0.0) snapped else 0.0;
}

/// Converts effective-zoomed layout scalars to the coordinate space exposed
/// by CSSOM box sizes and scroll metrics (`source_query.rs::CssomAbsoluteZoom`).
///
/// Viewport quads intentionally stay zoomed: their normalized bases map points
/// back into these unzoomed sizes.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct CssomAbsoluteZoom {
    factor: f32 = 1.0;

    static fn new(effective_zoom: f32): CssomAbsoluteZoom {
        if (std.math.isFinite(effective_zoom) && effective_zoom > 0.0) {
            return CssomAbsoluteZoom{ factor: effective_zoom };
        }
        return CssomAbsoluteZoom{ factor: 1.0 };
    }

    static fn identity(): CssomAbsoluteZoom {
        return CssomAbsoluteZoom{ factor: 1.0 };
    }

    fn scalar(value: f32): f32 {
        return value / _.factor;
    }

    fn point(pt: LayoutPoint): LayoutPoint {
        return LayoutPoint{
            x: pt.x / _.factor,
            y: pt.y / _.factor,
        };
    }

    fn size(sz: LayoutSize): LayoutSize {
        return LayoutSize{
            width: sz.width / _.factor,
            height: sz.height / _.factor,
        };
    }

    fn rect(r: LayoutRect): LayoutRect {
        return LayoutRect{
            x: r.x / _.factor,
            y: r.y / _.factor,
            width: r.width / _.factor,
            height: r.height / _.factor,
            visible: r.visible,
        };
    }
}

// ============================================================================
// Section 2: Core LayoutTreeQuery & ScrollableQueryProvider Traits (query.rs)
// ============================================================================

/// Common read-only geometry query contract over a frozen or live layout tree
/// (1:1 aligned with `query.rs::GeometryProvider` and CapSurf DOM/CDP queries).
pub trait LayoutTreeQuery {
    /// Returns the viewport-space bounding client rect for `dom_node`.
    fn boundingRectForDom(dom_node: u32): LayoutRect;
    /// Returns scroll and overflow metrics for `dom_node`.
    fn scrollMetricsForDom(dom_node: u32): ScrollMetrics;
    /// Performs a CSS 2.1 stacking-context-aware hit test at viewport `(vx, vy)`.
    fn hitTestViewport(vx: f32, vy: f32): HitTestResult?;
    /// Returns the number of allocated layout boxes (excluding the sentinel).
    fn boxCount(): usize;
}

/// Secondary trait contract for scroll container resolution and clamping queries.
pub trait ScrollableQueryProvider {
    /// Finds the nearest scroll container box id strictly above `box_id`, or `NULL_BOX`.
    fn findNearestScrollBox(box_id: u32): u32;
    /// Returns the maximum valid `(scrollLeft, scrollTop)` offset for `box_id`.
    fn maxScrollOffsetForBox(box_id: u32): LayoutPoint;
    /// Returns true if `box_id` establishes a scroll container or is the root viewport box.
    fn isScrollContainerBox(box_id: u32): bool;
}

/// Lightweight borrowed query view over a `MoliLayoutTree` and optional
/// `ProjectionResult`, implementing `LayoutTreeQuery` and `ScrollableQueryProvider`.
pub struct LayoutTreeQueryView {
    tree: *const MoliLayoutTree;
    projection: (*const ProjectionResult)? = null;
    device_pixel_ratio: f64 = 1.0;

    static fn fromTree(tree: *const MoliLayoutTree): LayoutTreeQueryView {
        return LayoutTreeQueryView{
            tree: tree,
            projection: null,
            device_pixel_ratio: 1.0,
        };
    }

    static fn fromProjected(
        tree: *const MoliLayoutTree,
        projection: *const ProjectionResult,
        device_pixel_ratio: f64,
    ): LayoutTreeQueryView {
        const dpr = if (std.math.isFinite(device_pixel_ratio) && device_pixel_ratio > 0.0)
            device_pixel_ratio
        else
            1.0;
        return LayoutTreeQueryView{
            tree: tree,
            projection: projection,
            device_pixel_ratio: dpr,
        };
    }

    fn hasProjection(): bool {
        return _.projection != null;
    }

    /// Returns document-level viewport, scroll, and content extent metrics.
    fn documentMetrics(): LayoutDocumentMetrics {
        let content_w = _.tree.viewport_width;
        let content_h = _.tree.viewport_height;
        if (_.tree.isValidBox(_.tree.root_box)) {
            const m = _.tree.computeScrollMetrics(_.tree.root_box);
            if (m.scroll_width > content_w) {
                content_w = m.scroll_width;
            }
            if (m.scroll_height > content_h) {
                content_h = m.scroll_height;
            }
        }
        const dpr_f32: f32 = @floatCast(_.device_pixel_ratio);
        return LayoutDocumentMetrics{
            viewport_width: _.tree.viewport_width,
            viewport_height: _.tree.viewport_height,
            device_pixel_ratio: dpr_f32,
            viewport_scroll_x: _.tree.viewport_scroll_x,
            viewport_scroll_y: _.tree.viewport_scroll_y,
            content_width: content_w,
            content_height: content_h,
        };
    }
}

impl LayoutTreeQuery for LayoutTreeQueryView {
    fn boundingRectForDom(dom_node: u32): LayoutRect {
        if (proj := _.projection) {
            return proj.getViewportRectForDom(_.tree, dom_node);
        }
        return _.tree.getBoundingClientRect(dom_node);
    }

    fn scrollMetricsForDom(dom_node: u32): ScrollMetrics {
        const bid = _.tree.boxForDomNode(dom_node);
        if (!_.tree.isValidBox(bid)) {
            return ScrollMetrics.zero();
        }
        return _.tree.computeScrollMetrics(bid);
    }

    fn hitTestViewport(vx: f32, vy: f32): HitTestResult? {
        return _.tree.hitTest(vx, vy);
    }

    fn boxCount(): usize {
        return @as(usize, _.tree.boxCount());
    }
}

impl ScrollableQueryProvider for LayoutTreeQueryView {
    fn findNearestScrollBox(box_id: u32): u32 {
        return findNearestScrollContainer(_.tree, box_id);
    }

    fn maxScrollOffsetForBox(box_id: u32): LayoutPoint {
        return _.tree.maxScrollOffset(box_id);
    }

    fn isScrollContainerBox(box_id: u32): bool {
        if (!_.tree.isValidBox(box_id)) {
            return false;
        }
        if (box_id == _.tree.root_box) {
            return true;
        }
        const node = _.tree.boxes.items[@as(usize, box_id)];
        return node.scroll.isScrollContainer() || node.clips_overflow;
    }
}

// ============================================================================
// Section 3: CSSOM-View & Batch Query Value Types (query.rs + source_query.rs)
// ============================================================================

/// CSSOM-View `ScrollLogicalPosition` alignment enum for `scrollIntoView`.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum ScrollLogicalPosition: u8 {
    Start = 0,
    Center = 1,
    End = 2,
    Nearest = 3,
}

/// CSSOM-View `ScrollBehavior` enum for programmatic scrolling APIs.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum ScrollBehaviorKind: u8 {
    Auto = 0,
    Instant = 1,
    Smooth = 2,
}

/// Options controlling block and inline alignment in `Element.scrollIntoView()`.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct ScrollIntoViewOptions {
    block: ScrollLogicalPosition = ScrollLogicalPosition.Start;
    inline_pos: ScrollLogicalPosition = ScrollLogicalPosition.Nearest;
    behavior: ScrollBehaviorKind = ScrollBehaviorKind.Auto;

    static fn defaultOptions(): ScrollIntoViewOptions {
        return ScrollIntoViewOptions{
            block: ScrollLogicalPosition.Start,
            inline_pos: ScrollLogicalPosition.Nearest,
            behavior: ScrollBehaviorKind.Auto,
        };
    }

    static fn center(): ScrollIntoViewOptions {
        return ScrollIntoViewOptions{
            block: ScrollLogicalPosition.Center,
            inline_pos: ScrollLogicalPosition.Center,
            behavior: ScrollBehaviorKind.Auto,
        };
    }

    static fn nearest(): ScrollIntoViewOptions {
        return ScrollIntoViewOptions{
            block: ScrollLogicalPosition.Nearest,
            inline_pos: ScrollLogicalPosition.Nearest,
            behavior: ScrollBehaviorKind.Auto,
        };
    }

    static fn alignEnd(): ScrollIntoViewOptions {
        return ScrollIntoViewOptions{
            block: ScrollLogicalPosition.End,
            inline_pos: ScrollLogicalPosition.Nearest,
            behavior: ScrollBehaviorKind.Auto,
        };
    }
}

/// Computed scroll target and delta for a single scroll container during
/// a `scrollIntoView` chain walk.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct ScrollIntoViewTarget {
    dom_node: u32 = NULL_DOM_NODE;
    box_id: u32 = NULL_BOX;
    target_rect: LayoutRect = LayoutRect{};
    scrollport_rect: LayoutRect = LayoutRect{};
    delta_x: f32 = 0.0;
    delta_y: f32 = 0.0;
    applied_scroll_x: f32 = 0.0;
    applied_scroll_y: f32 = 0.0;

    static fn zero(): ScrollIntoViewTarget {
        return ScrollIntoViewTarget{};
    }

    fn hasMovement(): bool {
        return @abs(_.delta_x) > LQ_EPSILON || @abs(_.delta_y) > LQ_EPSILON;
    }
}

/// Result of CSSOM-View §7.1 `HTMLElement.offsetParent` and offset geometry resolution.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct OffsetParentResult {
    offset_parent_dom: u32 = NULL_DOM_NODE;
    offset_parent_box: u32 = NULL_BOX;
    offset_left: f32 = 0.0;
    offset_top: f32 = 0.0;
    offset_width: f32 = 0.0;
    offset_height: f32 = 0.0;

    static fn zero(): OffsetParentResult {
        return OffsetParentResult{};
    }

    fn toOffsetMetrics(): OffsetMetrics {
        return OffsetMetrics{
            offset_parent_box: _.offset_parent_box,
            offset_parent_dom: _.offset_parent_dom,
            offset_left: _.offset_left,
            offset_top: _.offset_top,
            offset_width: _.offset_width,
            offset_height: _.offset_height,
        };
    }
}

/// CSSOM-View `clientTop`, `clientLeft`, `clientWidth`, `clientHeight` metrics,
/// including scrollbar gutter deductions.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct ClientBoxMetrics {
    client_top: f32 = 0.0;
    client_left: f32 = 0.0;
    client_width: f32 = 0.0;
    client_height: f32 = 0.0;

    static fn zero(): ClientBoxMetrics {
        return ClientBoxMetrics{};
    }
}

/// Result of CSSOM-View `Document.caretPositionFromPoint(x, y)`.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct CaretPositionResult {
    dom_node: u32 = NULL_DOM_NODE;
    box_id: u32 = NULL_BOX;
    offset_in_box: u32 = 0;
    caret_rect: LayoutRect = LayoutRect{};

    static fn zero(): CaretPositionResult {
        return CaretPositionResult{};
    }
}

/// Complete four-quad CSS box model (`border`, `padding`, `content`, `margin`)
/// mapped into viewport coordinates (`source_query.rs::box_model_for_source`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct BoxQuadResult {
    border_quad: LayoutQuad = LayoutQuad{},
    padding_quad: LayoutQuad = LayoutQuad{},
    content_quad: LayoutQuad = LayoutQuad{},
    margin_quad: LayoutQuad = LayoutQuad{},

    static fn zero(): BoxQuadResult {
        const z = lq_quadFromRect(LayoutRect.zero());
        return BoxQuadResult{
            border_quad: z,
            padding_quad: z,
            content_quad: z,
            margin_quad: z,
        };
    }

    fn boundingBorderRect(visible: bool): LayoutRect {
        return _.border_quad.boundingRect(visible);
    }

    fn boundingContentRect(visible: bool): LayoutRect {
        return _.content_quad.boundingRect(visible);
    }

    fn boundingMarginRect(visible: bool): LayoutRect {
        return _.margin_quad.boundingRect(visible);
    }
}

/// Document-level dimensions returned from the unified layout output (`query.rs::LayoutDocumentMetrics`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct LayoutDocumentMetrics {
    viewport_width: f32 = 0.0;
    viewport_height: f32 = 0.0;
    device_pixel_ratio: f32 = 1.0;
    viewport_scroll_x: f32 = 0.0;
    viewport_scroll_y: f32 = 0.0;
    content_width: f32 = 0.0;
    content_height: f32 = 0.0;

    static fn zero(): LayoutDocumentMetrics {
        return LayoutDocumentMetrics{};
    }
}

/// One ResizeObserver box size in logical CSS pixels (`query.rs::LayoutResizeObserverSize`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct LayoutResizeObserverSize {
    inline_size: f32 = 0.0;
    block_size: f32 = 0.0;

    static fn zero(): LayoutResizeObserverSize {
        return LayoutResizeObserverSize{};
    }
}

/// ResizeObserver geometry projected from a principal CSS box and its document
/// viewport (`query.rs::LayoutResizeObserverMetrics`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct LayoutResizeObserverMetrics {
    content_rect: LayoutRect = LayoutRect{},
    content_box_size: LayoutResizeObserverSize = LayoutResizeObserverSize{},
    border_box_size: LayoutResizeObserverSize = LayoutResizeObserverSize{},
    device_pixel_content_width: f64 = 0.0;
    device_pixel_content_height: f64 = 0.0;

    static fn zero(): LayoutResizeObserverMetrics {
        return LayoutResizeObserverMetrics{};
    }
}

/// Physical and logical used CSSOM sizes without transforms or absolute zoom
/// (`source_query.rs::used_size_for_source`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct LayoutUsedSize {
    width: f32 = 0.0;
    height: f32 = 0.0;
    inline_size: f32 = 0.0;
    block_size: f32 = 0.0;

    static fn zero(): LayoutUsedSize {
        return LayoutUsedSize{};
    }
}

/// Comprehensive CSSOM View element metrics for one source element
/// (`query.rs::LayoutElementMetrics`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct LayoutElementMetrics {
    offset_parent_dom: u32 = NULL_DOM_NODE;
    offset_left: f32 = 0.0;
    offset_top: f32 = 0.0;
    border_origin_vp_x: f32 = 0.0;
    border_origin_vp_y: f32 = 0.0;
    offset_width: f32 = 0.0;
    offset_height: f32 = 0.0;
    content_width: f32 = 0.0;
    content_height: f32 = 0.0;
    client_width: f32 = 0.0;
    client_height: f32 = 0.0;
    client_left: f32 = 0.0;
    client_top: f32 = 0.0;
    scroll_width: f32 = 0.0;
    scroll_height: f32 = 0.0;
    scroll_left: f32 = 0.0;
    scroll_top: f32 = 0.0;
    min_scroll_x: f32 = 0.0;
    min_scroll_y: f32 = 0.0;
    max_scroll_x: f32 = 0.0;
    max_scroll_y: f32 = 0.0;
    scrollport_width: f32 = 0.0;
    scrollport_height: f32 = 0.0;
    scrollport: LayoutQuad = LayoutQuad{},
    scrollable_overflow: LayoutQuad = LayoutQuad{},
    is_scroll_container: bool = false;
    allows_user_scroll_x: bool = false;
    allows_user_scroll_y: bool = false;
    clips_overflow: bool = false;
    visible: bool = false;
    pointer_events: bool = false;

    static fn zero(): LayoutElementMetrics {
        return LayoutElementMetrics{};
    }
}

/// An ancestor clip mapped into viewport CSS pixels (`query.rs::LayoutIntersectionClip`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct LayoutIntersectionClip {
    rect: LayoutQuad = LayoutQuad{},
    is_scrollport: bool = false;
    owner_box: u32 = NULL_BOX;
}

/// Summary geometry for one IntersectionObserver target/root pair
/// (`scroll_query.rs::intersection_geometry`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct LayoutIntersectionSummary {
    target_dom: u32 = NULL_DOM_NODE;
    root_dom: u32 = NULL_DOM_NODE;
    target_rect: LayoutRect = LayoutRect{};
    root_rect: LayoutRect = LayoutRect{};
    intersection_rect: LayoutRect = LayoutRect{};
    intersection_ratio: f32 = 0.0;
    is_intersecting: bool = false;
    target_has_layout: bool = false;
    target_visible: bool = false;
    root_is_scroll_container: bool = false;
    root_is_layout_ancestor: bool = false;

    static fn zero(): LayoutIntersectionSummary {
        return LayoutIntersectionSummary{};
    }
}

/// Classification of one request in a same-pass geometry query batch (`query.rs::LayoutQuery`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum LayoutQueryKind: u8 {
    DocumentMetrics = 0,
    BoundingRect = 1,
    BoxQuads = 2,
    OffsetParent = 3,
    ClientBox = 4,
    ElementMetrics = 5,
    ResizeObserver = 6,
    UsedSize = 7,
    Intersection = 8,
    HitTest = 9,
    CaretPosition = 10,
    EventOffset = 11,
}

/// One typed request entry in a `LayoutQueryBatch` (`query.rs::LayoutQuery`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct LayoutQueryRequest {
    kind: LayoutQueryKind = LayoutQueryKind.DocumentMetrics;
    source_dom: u32 = NULL_DOM_NODE;
    root_dom: u32 = NULL_DOM_NODE;
    point_x: f32 = 0.0;
    point_y: f32 = 0.0;
    ignore_pointer_events_none: bool = false;

    static fn documentMetrics(): LayoutQueryRequest {
        return LayoutQueryRequest{ kind: LayoutQueryKind.DocumentMetrics };
    }

    static fn boundingRect(dom_node: u32): LayoutQueryRequest {
        return LayoutQueryRequest{
            kind: LayoutQueryKind.BoundingRect,
            source_dom: dom_node,
        };
    }

    static fn boxQuads(dom_node: u32): LayoutQueryRequest {
        return LayoutQueryRequest{
            kind: LayoutQueryKind.BoxQuads,
            source_dom: dom_node,
        };
    }

    static fn offsetParent(dom_node: u32): LayoutQueryRequest {
        return LayoutQueryRequest{
            kind: LayoutQueryKind.OffsetParent,
            source_dom: dom_node,
        };
    }

    static fn clientBox(dom_node: u32): LayoutQueryRequest {
        return LayoutQueryRequest{
            kind: LayoutQueryKind.ClientBox,
            source_dom: dom_node,
        };
    }

    static fn elementMetrics(dom_node: u32): LayoutQueryRequest {
        return LayoutQueryRequest{
            kind: LayoutQueryKind.ElementMetrics,
            source_dom: dom_node,
        };
    }

    static fn hitTest(vx: f32, vy: f32): LayoutQueryRequest {
        return LayoutQueryRequest{
            kind: LayoutQueryKind.HitTest,
            point_x: vx,
            point_y: vy,
        };
    }

    static fn caretPosition(vx: f32, vy: f32): LayoutQueryRequest {
        return LayoutQueryRequest{
            kind: LayoutQueryKind.CaretPosition,
            point_x: vx,
            point_y: vy,
        };
    }

    static fn eventOffset(dom_node: u32, vx: f32, vy: f32): LayoutQueryRequest {
        return LayoutQueryRequest{
            kind: LayoutQueryKind.EventOffset,
            source_dom: dom_node,
            point_x: vx,
            point_y: vy,
        };
    }
}

/// Flat value-type answer slot corresponding 1:1 with a `LayoutQueryRequest`
/// in a `LayoutQueryBatch` (`query.rs::LayoutQueryAnswer`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct LayoutQueryAnswerSlot {
    kind: LayoutQueryKind = LayoutQueryKind.DocumentMetrics;
    has_value: bool = false;
    rect: LayoutRect = LayoutRect{};
    point: LayoutPoint = LayoutPoint{};
    doc_metrics: LayoutDocumentMetrics = LayoutDocumentMetrics{};
    offset_parent: OffsetParentResult = OffsetParentResult{};
    client_box: ClientBoxMetrics = ClientBoxMetrics{};
    box_quads: BoxQuadResult = BoxQuadResult{};
    element_metrics: LayoutElementMetrics = LayoutElementMetrics{};
    resize_metrics: LayoutResizeObserverMetrics = LayoutResizeObserverMetrics{};
    used_size: LayoutUsedSize = LayoutUsedSize{};
    intersection: LayoutIntersectionSummary = LayoutIntersectionSummary{};
    hit: HitTestResult = HitTestResult{};
    caret: CaretPositionResult = CaretPositionResult{};

    static fn empty(kind: LayoutQueryKind): LayoutQueryAnswerSlot {
        return LayoutQueryAnswerSlot{ kind: kind, has_value: false };
    }
}

/// High-level batch of geometry queries answered from one consistent layout pass
/// (`query.rs::LayoutQueryBatch`).
pub struct LayoutQueryBatch {
    queries: std.ArrayListUnmanaged(LayoutQueryRequest) = std.ArrayListUnmanaged(LayoutQueryRequest).empty;

    static fn init(): LayoutQueryBatch {
        return LayoutQueryBatch{
            queries: std.ArrayListUnmanaged(LayoutQueryRequest).empty,
        };
    }

    fn deinit(*_, allocator: std.mem.Allocator) {
        _.queries.deinit(allocator);
    }

    fn push(*_, allocator: std.mem.Allocator, req: LayoutQueryRequest)! {
        _.queries.append(allocator, req)?;
    }

    fn len(): usize {
        return _.queries.items.len;
    }

    fn clear(*_) {
        _.queries.clearRetainingCapacity();
    }
}

// ============================================================================
// Section 4: CSSOM-View Core Source Query Algorithms (source_query.rs)
// ============================================================================

/// Internal untransformed offset geometry for flattened inline boxes
/// (`source_query.rs::InlineOffsetGeometry`).
struct InlineOffsetGeometry {
    origin_x: f32 = 0.0;
    origin_y: f32 = 0.0;
    width: f32 = 0.0;
    height: f32 = 0.0;
    valid: bool = false;
}

/// Computes CSSOM-View offset geometry for a flattened inline box by collecting
/// its first fragment's border-box origin and uniting all non-zero fragments
/// (`source_query.rs::inline_offset_geometry`).
fn lq_inlineOffsetGeometry(
    tree: *const MoliLayoutTree,
    dom_node: u32,
    principal_box: u32,
): InlineOffsetGeometry {
    if (!tree.isValidBox(principal_box)) {
        return InlineOffsetGeometry{};
    }
    const pnode = tree.boxes.items[@as(usize, principal_box)];
    if (pnode.kind != LayoutNodeKind.Inline && pnode.kind != LayoutNodeKind.TextRun) {
        return InlineOffsetGeometry{};
    }

    let has_first = false;
    let first_x: f32 = 0.0;
    let first_y: f32 = 0.0;
    let has_bounds = false;
    let bounds = LayoutRect.zero();

    let i: usize = 1;
    while (i < tree.boxes.items.len) : (i += 1) {
        const node = tree.boxes.items[i];
        if (node.dom_node != dom_node) {
            continue;
        }
        if (node.kind != LayoutNodeKind.Inline && node.kind != LayoutNodeKind.TextRun) {
            continue;
        }
        const b = node.border_box;
        if (!has_first) {
            has_first = true;
            first_x = b.x;
            first_y = b.y;
        }
        // Blink's BoundingBoxRelativeToFirstFragment uses UniteIfNonZero,
        // discarding only 0x0 fragments while preserving 1D fragments.
        if (b.width == 0.0 && b.height == 0.0) {
            continue;
        }
        if (!has_bounds) {
            bounds = b;
            has_bounds = true;
        } else {
            bounds = bounds.unionWith(b);
        }
    }

    if (!has_first) {
        return InlineOffsetGeometry{};
    }
    return InlineOffsetGeometry{
        origin_x: first_x,
        origin_y: first_y,
        width: if (has_bounds) bounds.width else 0.0,
        height: if (has_bounds) bounds.height else 0.0,
        valid: true,
    };
}

/// Resolves the transform mapping `box_id`'s local coordinates into viewport space,
/// preferring the precomputed `ProjectionResult` when available.
fn lq_resolveBoxTransform(
    tree: *const MoliLayoutTree,
    proj: (*const ProjectionResult)?,
    box_id: u32,
): LayoutTransform2D {
    if (p := proj) {
        if (g := p.getProjected(box_id)) {
            return g.accumulated_transform;
        }
    }
    return tree.boxLocalToViewport(box_id);
}

/// Maps a box-local rectangle into a viewport-space `LayoutQuad`.
fn lq_mapLocalRectToQuad(
    tree: *const MoliLayoutTree,
    proj: (*const ProjectionResult)?,
    box_id: u32,
    local_rect: LayoutRect,
): LayoutQuad {
    const xform = lq_resolveBoxTransform(tree, proj, box_id);
    if (xform.isIdentity()) {
        return lq_quadFromRect(local_rect);
    }
    return xform.mapRect(local_rect);
}

/// Returns true if `box_id` is a `<body>`-like root child (direct child of `root_box`
/// when `root_box` represents `<html>`, or `root_box` itself when single-rooted).
fn lq_isBodyLikeBox(tree: *const MoliLayoutTree, box_id: u32): bool {
    if (!tree.isValidBox(box_id)) {
        return false;
    }
    const node = tree.boxes.items[@as(usize, box_id)];
    if (box_id == tree.root_box) {
        return false;
    }
    if (node.parent == tree.root_box && node.kind == LayoutNodeKind.Block && node.prev_sibling == NULL_BOX && node.next_sibling == NULL_BOX) {
        return true;
    }
    return false;
}

/// Computes CSSOM-View §7.1 `offsetParent`, `offsetLeft`, `offsetTop`,
/// `offsetWidth`, and `offsetHeight` for `dom_node` (`source_query.rs::offset_parent_box`).
///
/// Follows the specification strictly:
/// 1. Returns zero / `NULL_DOM_NODE` if `dom_node` has no box, is `display: none`,
///    or is the root / body element.
/// 2. If `position: fixed`, returns `NULL_DOM_NODE` unless an ancestor establishes
///    a fixed containing block (`transform` / `filter` / `contain: layout|paint`).
/// 3. Otherwise walks structural ancestors skipping anonymous boxes (`NULL_DOM_NODE`),
///    stopping at the first positioned ancestor (`position != static`), fixed-CB
///    establishing ancestor, `<body>` / root element, or (when target is static)
///    a `<td>`/`<th>`/`<table>` (`isTableOffsetParent()`).
/// 4. Computes `offsetLeft`/`offsetTop` relative to the offsetParent's padding edge
///    (or `(0, 0)` for static `<body>`), using first-fragment origin and united
///    non-zero bounds for split inlines.
pub fn computeOffsetParent(
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    dom_node: u32,
): OffsetParentResult {
    if (dom_node == NULL_DOM_NODE) {
        return OffsetParentResult.zero();
    }
    const bid = tree.boxForDomNode(dom_node);
    if (!tree.isValidBox(bid)) {
        return OffsetParentResult.zero();
    }
    const node = tree.boxes.items[@as(usize, bid)];

    // Check computed display & position when styles are available.
    let self_pos = LayoutPosition.Static;
    if (s_idx := lq_styleIndexForBox(styles, node)) {
        const cv = &styles[s_idx];
        const disp = classifyDisplay(cv);
        if (disp == LayoutDisplay.None) {
            return OffsetParentResult.zero();
        }
        self_pos = classifyPosition(cv);
    } else if (node.is_out_of_flow) {
        self_pos = LayoutPosition.Absolute;
    }

    // Inline fragments use first-fragment origin and united non-zero bounds.
    const inline_geom = lq_inlineOffsetGeometry(tree, dom_node, bid);
    const origin_x = if (inline_geom.valid) inline_geom.origin_x else node.border_box.x;
    const origin_y = if (inline_geom.valid) inline_geom.origin_y else node.border_box.y;
    const off_w = if (inline_geom.valid) inline_geom.width else node.border_box.width;
    const off_h = if (inline_geom.valid) inline_geom.height else node.border_box.height;

    // Root box has null offsetParent; offsetLeft/Top are its document border-box origin.
    if (bid == tree.root_box) {
        return OffsetParentResult{
            offset_parent_dom: NULL_DOM_NODE,
            offset_parent_box: NULL_BOX,
            offset_left: origin_x,
            offset_top: origin_y,
            offset_width: off_w,
            offset_height: off_h,
        };
    }

    const base_is_positioned = (self_pos != LayoutPosition.Static);
    let in_fixed_chain = (self_pos == LayoutPosition.Fixed);
    let offset_parent_box: u32 = NULL_BOX;
    let offset_parent_is_static_body = false;

    let cur = node.parent;
    let guard: u32 = 0;
    while (tree.isValidBox(cur) && guard < MAX_QUERY_TREE_DEPTH) : (guard += 1) {
        const anc = tree.boxes.items[@as(usize, cur)];
        if (anc.dom_node == NULL_DOM_NODE) {
            if (anc.parent == cur) {
                break;
            }
            cur = anc.parent;
            continue;
        }

        let anc_pos = LayoutPosition.Static;
        let anc_fixed_cb = anc.has_transform;
        let anc_pos_cb = anc.is_out_of_flow || anc.establishes_stacking_context;
        if (a_idx := lq_styleIndexForBox(styles, anc)) {
            const acv = &styles[a_idx];
            anc_pos = classifyPosition(acv);
            anc_fixed_cb = lq_establishesFixedContainingBlock(acv);
            anc_pos_cb = lq_establishesPositionedContainingBlock(acv);
        }

        const anc_is_root = (cur == tree.root_box || anc.parent == NULL_BOX);
        const anc_is_body = lq_isBodyLikeBox(tree, cur);

        if (in_fixed_chain) {
            if (anc_fixed_cb) {
                offset_parent_box = cur;
                break;
            }
        } else {
            const is_table_op = (!base_is_positioned) && anc.isTableOffsetParent();
            if (anc_pos_cb || anc_is_body || anc_is_root || is_table_op) {
                offset_parent_box = cur;
                if ((anc_is_body || anc_is_root) && anc_pos == LayoutPosition.Static) {
                    offset_parent_is_static_body = true;
                }
                break;
            }
        }

        if (anc_pos == LayoutPosition.Fixed) {
            in_fixed_chain = true;
        }
        if (anc.parent == cur) {
            break;
        }
        cur = anc.parent;
    }

    let offset_parent_dom: u32 = NULL_DOM_NODE;
    let offset_left = origin_x;
    let offset_top = origin_y;

    if (tree.isValidBox(offset_parent_box)) {
        const pnode = tree.boxes.items[@as(usize, offset_parent_box)];
        offset_parent_dom = pnode.dom_node;
        if (offset_parent_is_static_body) {
            // CSSOM View: when offsetParent is a static <body>/root, offsets are
            // measured from the initial containing block origin (0, 0).
            offset_left = origin_x;
            offset_top = origin_y;
        } else {
            // CSSOM View: offsetLeft/offsetTop are relative to offsetParent's padding edge.
            offset_left = origin_x - pnode.padding_box.x;
            offset_top = origin_y - pnode.padding_box.y;
        }
    }

    return OffsetParentResult{
        offset_parent_dom: offset_parent_dom,
        offset_parent_box: offset_parent_box,
        offset_left: lq_sanitizeF32(offset_left),
        offset_top: lq_sanitizeF32(offset_top),
        offset_width: lq_nonNegative(off_w),
        offset_height: lq_nonNegative(off_h),
    };
}

/// Computes CSSOM-View `clientTop`, `clientLeft`, `clientWidth`, and `clientHeight`
/// for `dom_node` (`source_query.rs::element_metrics_for_source`).
///
/// - `clientTop = border.top`, `clientLeft = border.left` (0 for root element).
/// - `clientWidth` / `clientHeight` equal the padding-box dimensions minus any
///   reserved scrollbar tracks (vertical scrollbar reduces `clientWidth`;
///   horizontal scrollbar reduces `clientHeight`).
/// - For the root element, dimensions are derived from the layout viewport minus
///   only actually-present viewport scrollbars.
pub fn computeClientBoxMetricsWithStyle(
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    proj: (*const ProjectionResult)?,
    dom_node: u32,
): ClientBoxMetrics {
    if (dom_node == NULL_DOM_NODE) {
        return ClientBoxMetrics.zero();
    }
    const bid = tree.boxForDomNode(dom_node);
    if (!tree.isValidBox(bid)) {
        return ClientBoxMetrics.zero();
    }
    const node = tree.boxes.items[@as(usize, bid)];

    // Inline non-replaced elements return 0 for all client* properties per CSSOM-View §6.
    if (node.kind == LayoutNodeKind.Inline || node.kind == LayoutNodeKind.TextRun) {
        return ClientBoxMetrics.zero();
    }

    if (s_idx := lq_styleIndexForBox(styles, node)) {
        const disp = classifyDisplay(&styles[s_idx]);
        if (disp == LayoutDisplay.None) {
            return ClientBoxMetrics.zero();
        }
    }

    // Determine scrollbar gutter deductions from ProjectionResult when present,
    // falling back to computed overflow & scrollbar-width styles.
    let sb_vertical_w: f32 = 0.0;
    let sb_horizontal_h: f32 = 0.0;
    let has_reservation = false;

    if (p := proj) {
        const res = p.getScrollbarReservation(bid);
        if (res.has_vertical || res.has_horizontal || res.inline_start > 0.0 || res.inline_end > 0.0 || res.block_end > 0.0) {
            sb_vertical_w = lq_nonNegative(res.inline_start + res.inline_end);
            sb_horizontal_h = lq_nonNegative(res.block_end);
            has_reservation = true;
        }
    }

    if (!has_reservation) {
        if (s_idx := lq_styleIndexForBox(styles, node)) {
            const cv = &styles[s_idx];
            const sb_thick = switch (cv.containment.scrollbar_width) {
                .None => @as(f32, 0.0),
                .Thin => THIN_SCROLLBAR_THICKNESS,
                .Auto => CLASSIC_SCROLLBAR_THICKNESS,
            };
            if (sb_thick > 0.0) {
                const metrics = tree.computeScrollMetrics(bid);
                if (cv.box.overflow_y == .Scroll || (cv.box.overflow_y == .Auto && metrics.maxScrollY() > 0.0)) {
                    sb_vertical_w = sb_thick;
                }
                if (cv.box.overflow_x == .Scroll || (cv.box.overflow_x == .Auto && metrics.maxScrollX() > 0.0)) {
                    sb_horizontal_h = sb_thick;
                }
            }
        }
    }

    const is_root = (bid == tree.root_box);
    if (is_root) {
        const cw = lq_nonNegative(tree.viewport_width - sb_vertical_w);
        const ch = lq_nonNegative(tree.viewport_height - sb_horizontal_h);
        return ClientBoxMetrics{
            client_top: 0.0,
            client_left: 0.0,
            client_width: cw,
            client_height: ch,
        };
    }

    const cw = lq_nonNegative(node.padding_box.width - sb_vertical_w);
    const ch = lq_nonNegative(node.padding_box.height - sb_horizontal_h);
    return ClientBoxMetrics{
        client_top: lq_nonNegative(node.border.top),
        client_left: lq_nonNegative(node.border.left),
        client_width: cw,
        client_height: ch,
    };
}

/// Convenience 2-argument CSSOM-View `clientTop`/`clientLeft`/`clientWidth`/`clientHeight`
/// query directly from `MoliLayoutTree`.
pub fn computeClientBoxMetrics(
    tree: *const MoliLayoutTree,
    dom_node: u32,
): ClientBoxMetrics {
    return computeClientBoxMetricsWithStyle(tree, LQ_EMPTY_STYLES[0..0], null, dom_node);
}

/// Computes the 1D scroll delta along a single axis for CSSOM-View `scrollIntoView`
/// given target edges `[target_start, target_end]` and scrollport edges
/// `[port_start, port_end]` in the same viewport coordinate space.
///
/// Positive return value means scroll forward (increase `scrollLeft`/`scrollTop`);
/// negative return value means scroll backward.
pub fn computeScrollIntoViewAxisDelta(
    target_start: f32,
    target_end: f32,
    port_start: f32,
    port_end: f32,
    alignment: ScrollLogicalPosition,
): f32 {
    if (!std.math.isFinite(target_start) || !std.math.isFinite(target_end) || !std.math.isFinite(port_start) || !std.math.isFinite(port_end)) {
        return 0.0;
    }
    const target_len = target_end - target_start;
    const port_len = port_end - port_start;

    switch (alignment) {
        .Start => {
            return target_start - port_start;
        },
        .End => {
            return target_end - port_end;
        },
        .Center => {
            const target_mid = target_start + target_len * 0.5;
            const port_mid = port_start + port_len * 0.5;
            return target_mid - port_mid;
        },
        .Nearest => {
            // CSSOM-View §7.1 "scroll an element into view" nearest algorithm:
            // 1. If target is already completely inside the scrollport, no scroll.
            if (target_start >= port_start && target_end <= port_end) {
                return 0.0;
            }
            // 2. If target is strictly larger than the scrollport and spans across it,
            //    no scroll is needed.
            if (target_start <= port_start && target_end >= port_end) {
                return 0.0;
            }
            // 3. If target is wider/taller than scrollport, align the closer edge
            //    (prefer start when target starts before port, end when target ends after port).
            if (target_start < port_start && target_end < port_end) {
                const start_delta = target_start - port_start;
                const end_delta = target_end - port_end;
                return if (@abs(start_delta) <= @abs(end_delta)) start_delta else end_delta;
            }
            if (target_start > port_start && target_end > port_end) {
                const start_delta = target_start - port_start;
                const end_delta = target_end - port_end;
                return if (@abs(end_delta) <= @abs(start_delta)) end_delta else start_delta;
            }
            return 0.0;
        },
    }
}

/// Computes the dual-axis `[delta_x, delta_y]` scroll adjustment required to
/// align `target_rect` within `scrollport_rect` under `opts: ScrollIntoViewOptions`.
///
/// The returned `[2]f32` contains `[dx, dy]` relative to `(current_scroll_x, current_scroll_y)`
/// such that the desired new scroll offset is `(current_scroll_x + dx, current_scroll_y + dy)`
/// clamped to `[0, max_scroll]`.
pub fn computeScrollIntoViewDelta(
    target_rect: LayoutRect,
    scrollport_rect: LayoutRect,
    current_scroll_x: f32,
    current_scroll_y: f32,
    opts: ScrollIntoViewOptions,
): [2]f32 {
    const sx = lq_sanitizeF32(current_scroll_x);
    const sy = lq_sanitizeF32(current_scroll_y);

    let dx = computeScrollIntoViewAxisDelta(
        target_rect.x,
        target_rect.right(),
        scrollport_rect.x,
        scrollport_rect.right(),
        opts.inline_pos,
    );
    let dy = computeScrollIntoViewAxisDelta(
        target_rect.y,
        target_rect.bottom(),
        scrollport_rect.y,
        scrollport_rect.bottom(),
        opts.block,
    );

    // Prevent scrolling below 0 on either axis.
    if (sx + dx < 0.0) {
        dx = -sx;
    }
    if (sy + dy < 0.0) {
        dy = -sy;
    }

    const res: [2]f32 = [lq_sanitizeF32(dx), lq_sanitizeF32(dy)];
    return res;
}

/// Collects all viewport-space client rectangles for `dom_node`, supporting
/// multi-line inline fragments and CSS 2D transform bounding boxes
/// (`source_query.rs::client_rects_for_source`).
pub fn collectClientRectsForDom(
    allocator: std.mem.Allocator,
    tree: *const MoliLayoutTree,
    proj: (*const ProjectionResult)?,
    dom_node: u32,
): std.ArrayListUnmanaged(LayoutRect)! {
    let list = std.ArrayListUnmanaged(LayoutRect).empty;
    if (dom_node == NULL_DOM_NODE) {
        return list;
    }

    let i: usize = 1;
    while (i < tree.boxes.items.len) : (i += 1) {
        const node = tree.boxes.items[i];
        if (node.dom_node != dom_node) {
            continue;
        }
        const bid: u32 = @intCast(i);
        let rect = LayoutRect.zero();
        if (p := proj) {
            if (g := p.getProjected(bid)) {
                rect = g.viewport_border_rect;
            } else {
                rect = tree.rectInViewport(bid, node.border_box);
            }
        } else {
            rect = tree.rectInViewport(bid, node.border_box);
        }
        rect.visible = node.visible && node.border_box.visible;
        list.append(allocator, rect)?;
    }

    // Merge adjacent co-linear inline fragments sharing the same line top/height
    // if they are touching within floating-point tolerance.
    if (list.items.len > 1) {
        let merged = std.ArrayListUnmanaged(LayoutRect).empty;
        errdefer merged.deinit(allocator);
        let idx: usize = 0;
        while (idx < list.items.len) : (idx += 1) {
            const cur = list.items[idx];
            if (merged.items.len > 0) {
                const last_idx = merged.items.len - 1;
                const prev = merged.items[last_idx];
                const same_line = lq_approxEq(prev.y, cur.y, LQ_FLOAT_TOLERANCE)
                    && lq_approxEq(prev.height, cur.height, LQ_FLOAT_TOLERANCE);
                const touching = cur.x <= prev.right() + LQ_FLOAT_TOLERANCE
                    && cur.right() >= prev.x - LQ_FLOAT_TOLERANCE;
                if (same_line && touching && prev.visible == cur.visible) {
                    merged.items[last_idx] = prev.unionWith(cur);
                    continue;
                }
            }
            merged.append(allocator, cur)?;
        }
        list.deinit(allocator);
        return merged;
    }

    return list;
}

/// Computes the four viewport-space CSS box quads (`border`, `padding`, `content`,
/// `margin`) for `dom_node` (`source_query.rs::box_model_for_source` and
/// `project_fragment_box_models`).
///
/// For split inline elements with multiple fragments bound to `dom_node`, unites
/// all fragment quads via axis-aligned bounding union.
pub fn computeBoxQuadsForDom(
    tree: *const MoliLayoutTree,
    proj: (*const ProjectionResult)?,
    dom_node: u32,
): BoxQuadResult {
    if (dom_node == NULL_DOM_NODE) {
        return BoxQuadResult.zero();
    }
    const principal = tree.boxForDomNode(dom_node);
    if (!tree.isValidBox(principal)) {
        return BoxQuadResult.zero();
    }
    const pnode = tree.boxes.items[@as(usize, principal)];

    let border_q = lq_mapLocalRectToQuad(tree, proj, principal, pnode.border_box);
    let padding_q = lq_mapLocalRectToQuad(tree, proj, principal, pnode.padding_box);
    let content_q = lq_mapLocalRectToQuad(tree, proj, principal, pnode.content_box);
    let margin_q = lq_mapLocalRectToQuad(tree, proj, principal, pnode.marginBox());

    // Unite continuation fragments for split inline / text-run boxes.
    if (pnode.kind == LayoutNodeKind.Inline || pnode.kind == LayoutNodeKind.TextRun) {
        let i: usize = 1;
        while (i < tree.boxes.items.len) : (i += 1) {
            const bid: u32 = @intCast(i);
            if (bid == principal) {
                continue;
            }
            const other = tree.boxes.items[i];
            if (other.dom_node != dom_node) {
                continue;
            }
            border_q = lq_axisAlignedUnion(border_q, lq_mapLocalRectToQuad(tree, proj, bid, other.border_box));
            padding_q = lq_axisAlignedUnion(padding_q, lq_mapLocalRectToQuad(tree, proj, bid, other.padding_box));
            content_q = lq_axisAlignedUnion(content_q, lq_mapLocalRectToQuad(tree, proj, bid, other.content_box));
            margin_q = lq_axisAlignedUnion(margin_q, lq_mapLocalRectToQuad(tree, proj, bid, other.marginBox()));
        }
    }

    return BoxQuadResult{
        border_quad: border_q,
        padding_quad: padding_q,
        content_quad: content_q,
        margin_quad: margin_q,
    };
}

/// Resolves CSSOM-View `Document.caretPositionFromPoint(vx, vy)` against the
/// layout tree (`query.rs::LayoutQuery::CaretPosition`).
///
/// 1. Hit-tests the viewport point `(vx, vy)` using CSS 2.1 stacking order.
/// 2. If the hit box is a container with `TextRun`/`Inline` children, snaps to
///    the nearest child text fragment on the matching line.
/// 3. Computes a proportional character/glyph offset within the box's content
///    width and emits a 1px-wide caret rectangle in viewport coordinates.
pub fn caretPositionFromPoint(
    tree: *const MoliLayoutTree,
    proj: (*const ProjectionResult)?,
    vx: f32,
    vy: f32,
): CaretPositionResult? {
    if (!std.math.isFinite(vx) || !std.math.isFinite(vy)) {
        return null;
    }
    const hit_opt = tree.hitTest(vx, vy);
    if (hit_opt == null) {
        return null;
    }
    const hit = hit_opt.?;
    if (!tree.isValidBox(hit.box_id)) {
        return null;
    }

    let target_box = hit.box_id;
    let target_node = tree.boxes.items[@as(usize, target_box)];

    // If we hit a block/inline container rather than a TextRun, look for the
    // nearest TextRun child to give accurate text caret placement.
    if (target_node.kind != LayoutNodeKind.TextRun && target_node.first_child != NULL_BOX) {
        let best_text_box: u32 = NULL_BOX;
        let best_dist_sq: f32 = std.math.inf(f32);
        let child = target_node.first_child;
        let guard: u32 = 0;
        while (tree.isValidBox(child) && guard < MAX_QUERY_SIBLING_GUARD) : (guard += 1) {
            const cnode = tree.boxes.items[@as(usize, child)];
            if (cnode.kind == LayoutNodeKind.TextRun && cnode.visible) {
                const vr = if (p := proj)
                    (if (g := p.getProjected(child)) g.viewport_border_rect else tree.rectInViewport(child, cnode.border_box))
                else
                    tree.rectInViewport(child, cnode.border_box);
                const cx = lq_clampF32(vx, vr.x, vr.right());
                const cy = lq_clampF32(vy, vr.y, vr.bottom());
                const dx = vx - cx;
                const dy = vy - cy;
                const dist_sq = dx * dx + dy * dy;
                if (dist_sq < best_dist_sq) {
                    best_dist_sq = dist_sq;
                    best_text_box = child;
                }
            }
            const next = cnode.next_sibling;
            if (next == child) {
                break;
            }
            child = next;
        }
        if (tree.isValidBox(best_text_box)) {
            target_box = best_text_box;
            target_node = tree.boxes.items[@as(usize, target_box)];
        }
    }

    // Map viewport point into the chosen box's local coordinate space.
    let local_x = hit.local_x;
    let local_y = hit.local_y;
    const xform = lq_resolveBoxTransform(tree, proj, target_box);
    if (inv := xform.inverse()) {
        const lpt = inv.mapPoint(vx, vy);
        local_x = lpt.x - target_node.content_box.x;
        local_y = lpt.y - target_node.content_box.y;
    }

    const content_w = lq_nonNegative(target_node.content_box.width);
    const content_h = lq_nonNegative(target_node.content_box.height);
    const clamped_x = lq_clampF32(local_x, 0.0, content_w);
    * = local_y;

    // Estimate caret character offset using average 8px CSS glyph advance when
    // no shaped text run table is attached.
    let offset_in_box: u32 = 0;
    if (clamped_x > 0.0) {
        const approx_chars = @floor(clamped_x / 8.0 + 0.5);
        if (approx_chars > 0.0 && std.math.isFinite(approx_chars)) {
            offset_in_box = @as(u32, @intFromFloat(approx_chars));
        }
    }

    const local_caret = LayoutRect{
        x: target_node.content_box.x + clamped_x,
        y: target_node.content_box.y,
        width: DEFAULT_CARET_WIDTH_PX,
        height: if (content_h > 0.0) content_h else target_node.border_box.height,
        visible: target_node.visible,
    };
    const vp_caret_quad = lq_mapLocalRectToQuad(tree, proj, target_box, local_caret);
    const vp_caret = vp_caret_quad.boundingRect(target_node.visible);

    return CaretPositionResult{
        dom_node: target_node.dom_node,
        box_id: target_box,
        offset_in_box: offset_in_box,
        caret_rect: vp_caret,
    };
}

/// Implements CSSOM-View `Document.elementsFromPoint(vx, vy)`, returning all
/// hit DOM node IDs in strict front-to-back paint order (deduplicated, excluding
/// anonymous boxes with `NULL_DOM_NODE`).
pub fn elementsFromPoint(
    allocator: std.mem.Allocator,
    tree: *const MoliLayoutTree,
    proj: (*const ProjectionResult)?,
    vx: f32,
    vy: f32,
): std.ArrayListUnmanaged(u32)! {
    let dom_nodes = std.ArrayListUnmanaged(u32).empty;
    errdefer dom_nodes.deinit(allocator);

    if (!std.math.isFinite(vx) || !std.math.isFinite(vy)) {
        return dom_nodes;
    }

    let hits = tree.hitTestAll(allocator, vx, vy)?;
    defer hits.deinit(allocator);

    let i: usize = 0;
    while (i < hits.items.len) : (i += 1) {
        const h = hits.items[i];
        if (h.dom_node == NULL_DOM_NODE) {
            continue;
        }
        // If a projection result is supplied, verify the point also passes its
        // projected paint clip rectangle.
        if (p := proj) {
            if (g := p.getProjected(h.box_id)) {
                if (clip := g.paint_clip_rect) {
                    if (!clip.containsPoint(vx, vy)) {
                        continue;
                    }
                }
            }
        }
        // Deduplicate DOM nodes (e.g. split inline boxes belonging to one element).
        let already_seen = false;
        let j: usize = 0;
        while (j < dom_nodes.items.len) : (j += 1) {
            if (dom_nodes.items[j] == h.dom_node) {
                already_seen = true;
                break;
            }
        }
        if (!already_seen) {
            dom_nodes.append(allocator, h.dom_node)?;
        }
    }

    return dom_nodes;
}

/// Computes `MouseEvent.offsetX` / `offsetY` for `dom_node` at viewport point
/// `(vx, vy)` (`source_query.rs::event_offset_for_source`).
///
/// Resolves the viewport point into the box target's padding-edge coordinate system.
pub fn computeEventOffset(
    tree: *const MoliLayoutTree,
    proj: (*const ProjectionResult)?,
    dom_node: u32,
    vx: f32,
    vy: f32,
): LayoutPoint? {
    if (dom_node == NULL_DOM_NODE || !std.math.isFinite(vx) || !std.math.isFinite(vy)) {
        return null;
    }
    const bid = tree.boxForDomNode(dom_node);
    if (!tree.isValidBox(bid)) {
        return null;
    }
    const node = tree.boxes.items[@as(usize, bid)];
    const xform = lq_resolveBoxTransform(tree, proj, bid);
    const inv_opt = xform.inverse();
    if (inv_opt == null) {
        return null;
    }
    const inv = inv_opt.?;
    const local_pt = inv.mapPoint(vx, vy);
    // Shift origin from border-box to padding-box edge.
    return LayoutPoint{
        x: local_pt.x - node.padding_box.x,
        y: local_pt.y - node.padding_box.y,
    };
}

/// Computes physical and logical used CSSOM sizes for `dom_node`
/// (`source_query.rs::used_size_for_source`).
pub fn computeUsedSize(
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    dom_node: u32,
): LayoutUsedSize? {
    if (dom_node == NULL_DOM_NODE) {
        return null;
    }
    const bid = tree.boxForDomNode(dom_node);
    if (!tree.isValidBox(bid)) {
        return null;
    }
    const node = tree.boxes.items[@as(usize, bid)];
    if (node.kind == LayoutNodeKind.Inline || node.kind == LayoutNodeKind.TextRun) {
        return null;
    }

    let horizontal = true;
    let use_border_box = false;
    if (s_idx := lq_styleIndexForBox(styles, node)) {
        const cv = &styles[s_idx];
        if (classifyDisplay(cv) == LayoutDisplay.None) {
            return null;
        }
        horizontal = lq_isHorizontalWritingMode(cv);
        use_border_box = (cv.box.box_sizing == .BorderBox);
    }

    const rect = if (use_border_box) node.border_box else node.content_box;
    const w = lq_nonNegative(rect.width);
    const h = lq_nonNegative(rect.height);
    return LayoutUsedSize{
        width: w,
        height: h,
        inline_size: if (horizontal) w else h,
        block_size: if (horizontal) h else w,
    };
}

/// Computes `ResizeObserver` CSS box and device-pixel metrics for `dom_node`
/// (`source_query.rs::resize_observer_metrics_for_source`).
pub fn computeResizeObserverMetrics(
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    proj: (*const ProjectionResult)?,
    dom_node: u32,
    device_pixel_ratio: f64,
): LayoutResizeObserverMetrics? {
    if (dom_node == NULL_DOM_NODE) {
        return null;
    }
    const bid = tree.boxForDomNode(dom_node);
    if (!tree.isValidBox(bid)) {
        return null;
    }
    const node = tree.boxes.items[@as(usize, bid)];
    if (node.kind == LayoutNodeKind.Inline || node.kind == LayoutNodeKind.TextRun) {
        return null;
    }

    let horizontal = true;
    if (s_idx := lq_styleIndexForBox(styles, node)) {
        const cv = &styles[s_idx];
        if (classifyDisplay(cv) == LayoutDisplay.None) {
            return null;
        }
        horizontal = lq_isHorizontalWritingMode(cv);
    }

    let pad_origin_x = node.padding_box.x;
    let pad_origin_y = node.padding_box.y;
    if (bid != tree.root_box) {
        if (p := proj) {
            const res = p.getScrollbarReservation(bid);
            pad_origin_x += lq_nonNegative(res.inline_start);
        }
    }

    const content_w = lq_nonNegative(node.content_box.width);
    const content_h = lq_nonNegative(node.content_box.height);
    const border_w = lq_nonNegative(node.border_box.width);
    const border_h = lq_nonNegative(node.border_box.height);

    const content_rect = LayoutRect{
        x: node.content_box.x - pad_origin_x,
        y: node.content_box.y - pad_origin_y,
        width: content_w,
        height: content_h,
        visible: node.visible,
    };

    const dev_w = snappedDevicePixelExtent(node.content_box.x, content_w, device_pixel_ratio);
    const dev_h = snappedDevicePixelExtent(node.content_box.y, content_h, device_pixel_ratio);

    return LayoutResizeObserverMetrics{
        content_rect: content_rect,
        content_box_size: LayoutResizeObserverSize{
            inline_size: if (horizontal) content_w else content_h,
            block_size: if (horizontal) content_h else content_w,
        },
        border_box_size: LayoutResizeObserverSize{
            inline_size: if (horizontal) border_w else border_h,
            block_size: if (horizontal) border_h else border_w,
        },
        device_pixel_content_width: if (horizontal) dev_w else dev_h,
        device_pixel_content_height: if (horizontal) dev_h else dev_w,
    };
}

/// Computes comprehensive CSSOM-View `LayoutElementMetrics` for `dom_node`
/// (`source_query.rs::element_metrics_for_source`).
pub fn computeElementMetrics(
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    proj: (*const ProjectionResult)?,
    dom_node: u32,
): LayoutElementMetrics? {
    if (dom_node == NULL_DOM_NODE) {
        return null;
    }
    const bid = tree.boxForDomNode(dom_node);
    if (!tree.isValidBox(bid)) {
        return null;
    }
    const node = tree.boxes.items[@as(usize, bid)];
    if (s_idx := lq_styleIndexForBox(styles, node)) {
        if (classifyDisplay(&styles[s_idx]) == LayoutDisplay.None) {
            return null;
        }
    }

    const op = computeOffsetParent(tree, styles, dom_node);
    const client = computeClientBoxMetricsWithStyle(tree, styles, proj, dom_node);
    const sm = tree.computeScrollMetrics(bid);

    let allows_x = sm.overflow_x_clips;
    let allows_y = sm.overflow_y_clips;
    if (s_idx := lq_styleIndexForBox(styles, node)) {
        const cv = &styles[s_idx];
        allows_x = (cv.box.overflow_x == .Auto || cv.box.overflow_x == .Scroll);
        allows_y = (cv.box.overflow_y == .Auto || cv.box.overflow_y == .Scroll);
    }

    const is_root = (bid == tree.root_box);
    const scrollport_local = if (is_root)
        LayoutRect.new(0.0, 0.0, tree.viewport_width, tree.viewport_height)
    else
        LayoutRect.new(
            node.padding_box.x,
            node.padding_box.y,
            client.client_width,
            client.client_height,
        );
    const overflow_local = LayoutRect.new(
        node.padding_box.x,
        node.padding_box.y,
        sm.scroll_width,
        sm.scroll_height,
    );

    const scrollport_quad = if (is_root)
        lq_quadFromRect(scrollport_local)
    else
        lq_mapLocalRectToQuad(tree, proj, bid, scrollport_local);
    const overflow_quad = lq_mapLocalRectToQuad(tree, proj, bid, overflow_local);

    const vp_border_x = node.border_box.x - tree.viewport_scroll_x;
    const vp_border_y = node.border_box.y - tree.viewport_scroll_y;

    return LayoutElementMetrics{
        offset_parent_dom: op.offset_parent_dom,
        offset_left: op.offset_left,
        offset_top: op.offset_top,
        border_origin_vp_x: vp_border_x,
        border_origin_vp_y: vp_border_y,
        offset_width: op.offset_width,
        offset_height: op.offset_height,
        content_width: lq_nonNegative(node.content_box.width),
        content_height: lq_nonNegative(node.content_box.height),
        client_width: client.client_width,
        client_height: client.client_height,
        client_left: client.client_left,
        client_top: client.client_top,
        scroll_width: sm.scroll_width,
        scroll_height: sm.scroll_height,
        scroll_left: sm.scroll_left,
        scroll_top: sm.scroll_top,
        min_scroll_x: 0.0,
        min_scroll_y: 0.0,
        max_scroll_x: sm.maxScrollX(),
        max_scroll_y: sm.maxScrollY(),
        scrollport_width: scrollport_local.width,
        scrollport_height: scrollport_local.height,
        scrollport: scrollport_quad,
        scrollable_overflow: overflow_quad,
        is_scroll_container: sm.isScrollContainer() || is_root,
        allows_user_scroll_x: allows_x,
        allows_user_scroll_y: allows_y,
        clips_overflow: node.clipsAnyOverflow(),
        visible: node.visible,
        pointer_events: node.pointer_events,
    };
}

/// Answers one typed `LayoutQueryRequest` without allocating a batch
/// (`query.rs::answer_query`).
pub fn answerQueryRequest(
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    proj: (*const ProjectionResult)?,
    device_pixel_ratio: f64,
    req: LayoutQueryRequest,
): LayoutQueryAnswerSlot {
    let slot = LayoutQueryAnswerSlot.empty(req.kind);
    switch (req.kind) {
        .DocumentMetrics => {
            const view = LayoutTreeQueryView{
                tree: tree,
                projection: proj,
                device_pixel_ratio: device_pixel_ratio,
            };
            slot.doc_metrics = view.documentMetrics();
            slot.has_value = true;
        },
        .BoundingRect => {
            if (p := proj) {
                slot.rect = p.getViewportRectForDom(tree, req.source_dom);
            } else {
                slot.rect = tree.getBoundingClientRect(req.source_dom);
            }
            slot.has_value = tree.boxForDomNode(req.source_dom) != NULL_BOX;
        },
        .BoxQuads => {
            slot.box_quads = computeBoxQuadsForDom(tree, proj, req.source_dom);
            slot.has_value = tree.boxForDomNode(req.source_dom) != NULL_BOX;
        },
        .OffsetParent => {
            slot.offset_parent = computeOffsetParent(tree, styles, req.source_dom);
            slot.has_value = tree.boxForDomNode(req.source_dom) != NULL_BOX;
        },
        .ClientBox => {
            slot.client_box = computeClientBoxMetricsWithStyle(tree, styles, proj, req.source_dom);
            slot.has_value = tree.boxForDomNode(req.source_dom) != NULL_BOX;
        },
        .ElementMetrics => {
            if (em := computeElementMetrics(tree, styles, proj, req.source_dom)) {
                slot.element_metrics = em;
                slot.has_value = true;
            }
        },
        .ResizeObserver => {
            if (ro := computeResizeObserverMetrics(tree, styles, proj, req.source_dom, device_pixel_ratio)) {
                slot.resize_metrics = ro;
                slot.has_value = true;
            }
        },
        .UsedSize => {
            if (us := computeUsedSize(tree, styles, req.source_dom)) {
                slot.used_size = us;
                slot.has_value = true;
            }
        },
        .Intersection => {
            slot.intersection = computeIntersectionSummary(tree, proj, req.source_dom, req.root_dom);
            slot.has_value = true;
        },
        .HitTest => {
            if (h := tree.hitTest(req.point_x, req.point_y)) {
                slot.hit = h;
                slot.has_value = true;
            }
        },
        .CaretPosition => {
            if (c := caretPositionFromPoint(tree, proj, req.point_x, req.point_y)) {
                slot.caret = c;
                slot.has_value = true;
            }
        },
        .EventOffset => {
            if (pt := computeEventOffset(tree, proj, req.source_dom, req.point_x, req.point_y)) {
                slot.point = pt;
                slot.has_value = true;
            }
        },
    }
    return slot;
}

/// Answers an entire `LayoutQueryBatch` against a single consistent layout tree
/// snapshot (`query.rs::answer_queries`).
pub fn answerQueryBatch(
    allocator: std.mem.Allocator,
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    proj: (*const ProjectionResult)?,
    device_pixel_ratio: f64,
    batch: *const LayoutQueryBatch,
): std.ArrayListUnmanaged(LayoutQueryAnswerSlot)! {
    let answers = std.ArrayListUnmanaged(LayoutQueryAnswerSlot).empty;
    errdefer answers.deinit(allocator);

    let i: usize = 0;
    while (i < batch.queries.items.len) : (i += 1) {
        const slot = answerQueryRequest(tree, styles, proj, device_pixel_ratio, batch.queries.items[i]);
        answers.append(allocator, slot)?;
    }
    return answers;
}

// ============================================================================
// Section 5: Scroll Container Queries, Clamping & Intersection (scroll_query.rs)
// ============================================================================

/// Compact summary of one scroll container's geometry, overflow clipping state,
/// and clamped scroll bounds (`scroll_query.rs::LayoutScrollContainerMetrics`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct ScrollContainerSummary {
    box_id: u32 = NULL_BOX;
    dom_node: u32 = NULL_DOM_NODE;
    scroll_left: f32 = 0.0;
    scroll_top: f32 = 0.0;
    max_scroll_x: f32 = 0.0;
    max_scroll_y: f32 = 0.0;
    scroll_width: f32 = 0.0;
    scroll_height: f32 = 0.0;
    client_width: f32 = 0.0;
    client_height: f32 = 0.0;
    overflow_x_clips: bool = false;
    overflow_y_clips: bool = false;
    can_scroll_x: bool = false;
    can_scroll_y: bool = false;
    is_root: bool = false;

    static fn zero(): ScrollContainerSummary {
        return ScrollContainerSummary{};
    }

    fn isScrollable(): bool {
        return _.can_scroll_x || _.can_scroll_y;
    }

    fn hasHorizontalOverflow(): bool {
        return _.max_scroll_x > LQ_EPSILON;
    }

    fn hasVerticalOverflow(): bool {
        return _.max_scroll_y > LQ_EPSILON;
    }
}

/// Builds a `ScrollContainerSummary` for `box_id` by computing its live scroll metrics.
pub fn summarizeScrollContainer(
    tree: *const MoliLayoutTree,
    box_id: u32,
): ScrollContainerSummary {
    if (!tree.isValidBox(box_id)) {
        return ScrollContainerSummary.zero();
    }
    const node = tree.boxes.items[@as(usize, box_id)];
    const is_root = (box_id == tree.root_box);
    const sm = tree.computeScrollMetrics(box_id);

    let client_w = sm.client_width;
    let client_h = sm.client_height;
    let scroll_l = sm.scroll_left;
    let scroll_t = sm.scroll_top;
    if (is_root) {
        client_w = lq_nonNegative(tree.viewport_width);
        client_h = lq_nonNegative(tree.viewport_height);
        scroll_l = lq_sanitizeF32(tree.viewport_scroll_x);
        scroll_t = lq_sanitizeF32(tree.viewport_scroll_y);
    }

    const raw_max_x = sm.scroll_width - client_w;
    const raw_max_y = sm.scroll_height - client_h;
    const max_x = if (raw_max_x > 0.0) raw_max_x else 0.0;
    const max_y = if (raw_max_y > 0.0) raw_max_y else 0.0;

    return ScrollContainerSummary{
        box_id: box_id,
        dom_node: node.dom_node,
        scroll_left: scroll_l,
        scroll_top: scroll_t,
        max_scroll_x: max_x,
        max_scroll_y: max_y,
        scroll_width: sm.scroll_width,
        scroll_height: sm.scroll_height,
        client_width: client_w,
        client_height: client_h,
        overflow_x_clips: sm.overflow_x_clips || node.clips_overflow,
        overflow_y_clips: sm.overflow_y_clips || node.clips_overflow,
        can_scroll_x: (is_root || sm.overflow_x_clips) && max_x > LQ_EPSILON,
        can_scroll_y: (is_root || sm.overflow_y_clips) && max_y > LQ_EPSILON,
        is_root: is_root,
    };
}

/// Sets the scroll offset of `box_id` to `(target_x, target_y)`, clamped to
/// `[0, maxScrollX] x [0, maxScrollY]`, and returns the applied `[scroll_x, scroll_y]`.
///
/// When `box_id == tree.root_box`, updates both `tree.viewport_scroll_x/y` and
/// the root box's `scroll.scroll_left/top`.
pub fn scrollToClamped(
    tree: *MoliLayoutTree,
    box_id: u32,
    target_x: f32,
    target_y: f32,
): [2]f32 {
    if (!tree.isValidBox(box_id)) {
        const z: [2]f32 = [0.0, 0.0];
        return z;
    }
    const summary = summarizeScrollContainer(tree, box_id);
    const clamped_x = lq_clampF32(target_x, 0.0, summary.max_scroll_x);
    const clamped_y = lq_clampF32(target_y, 0.0, summary.max_scroll_y);

    const b = *tree.boxes.items[@as(usize, box_id)];
    b.scroll.scroll_left = clamped_x;
    b.scroll.scroll_top = clamped_y;
    if (box_id == tree.root_box) {
        tree.viewport_scroll_x = clamped_x;
        tree.viewport_scroll_y = clamped_y;
    }

    const applied: [2]f32 = [clamped_x, clamped_y];
    return applied;
}

/// Applies a relative scroll delta `(dx, dy)` to `box_id`, clamping the resulting
/// offset to `[0, maxScrollX] x [0, maxScrollY]`, and returns `[new_x, new_y]`.
pub fn scrollByClamped(
    tree: *MoliLayoutTree,
    box_id: u32,
    dx: f32,
    dy: f32,
): [2]f32 {
    if (!tree.isValidBox(box_id)) {
        const z: [2]f32 = [0.0, 0.0];
        return z;
    }
    const is_root = (box_id == tree.root_box);
    const cur_x = if (is_root) tree.viewport_scroll_x else tree.boxes.items[@as(usize, box_id)].scroll.scroll_left;
    const cur_y = if (is_root) tree.viewport_scroll_y else tree.boxes.items[@as(usize, box_id)].scroll.scroll_top;
    const next_x = lq_sanitizeF32(cur_x) + lq_sanitizeF32(dx);
    const next_y = lq_sanitizeF32(cur_y) + lq_sanitizeF32(dy);
    return scrollToClamped(tree, box_id, next_x, next_y);
}

/// Walks up the parent chain starting strictly above `box_id` and returns the
/// nearest ancestor box that establishes a scroll container (or `tree.root_box`),
/// or `NULL_BOX` if none exists.
pub fn findNearestScrollContainer(
    tree: *const MoliLayoutTree,
    box_id: u32,
): u32 {
    if (!tree.isValidBox(box_id)) {
        return NULL_BOX;
    }
    let cur = tree.boxes.items[@as(usize, box_id)].parent;
    let guard: u32 = 0;
    while (tree.isValidBox(cur) && guard < MAX_QUERY_TREE_DEPTH) : (guard += 1) {
        const anc = tree.boxes.items[@as(usize, cur)];
        if (cur == tree.root_box || anc.scroll.isScrollContainer() || anc.clips_overflow) {
            return cur;
        }
        if (anc.parent == cur) {
            break;
        }
        cur = anc.parent;
    }
    return NULL_BOX;
}

/// Collects all scroll container ancestors strictly above `box_id` from innermost
/// to outermost (including `tree.root_box`), matching
/// `scroll_query.rs::scroll_into_view_geometry_for_source`.
pub fn collectScrollableAncestors(
    allocator: std.mem.Allocator,
    tree: *const MoliLayoutTree,
    box_id: u32,
): std.ArrayListUnmanaged(ScrollContainerSummary)! {
    let list = std.ArrayListUnmanaged(ScrollContainerSummary).empty;
    errdefer list.deinit(allocator);

    if (!tree.isValidBox(box_id)) {
        return list;
    }

    let cur = tree.boxes.items[@as(usize, box_id)].parent;
    let guard: u32 = 0;
    while (tree.isValidBox(cur) && guard < MAX_QUERY_TREE_DEPTH) : (guard += 1) {
        const anc = tree.boxes.items[@as(usize, cur)];
        if (cur == tree.root_box || anc.scroll.isScrollContainer() || anc.clips_overflow) {
            // Avoid duplicating the same box_id if malformed links exist.
            let dup = false;
            let k: usize = 0;
            while (k < list.items.len) : (k += 1) {
                if (list.items[k].box_id == cur) {
                    dup = true;
                    break;
                }
            }
            if (!dup) {
                list.append(allocator, summarizeScrollContainer(tree, cur))?;
            }
        }
        if (anc.parent == cur) {
            break;
        }
        cur = anc.parent;
    }

    return list;
}

/// Plans a full innermost-to-outermost `scrollIntoView` sequence for `dom_node`
/// across all enclosing scroll containers, updating the projected target rect
/// after each container's clamped delta.
pub fn planScrollIntoViewChain(
    allocator: std.mem.Allocator,
    tree: *const MoliLayoutTree,
    proj: (*const ProjectionResult)?,
    dom_node: u32,
    opts: ScrollIntoViewOptions,
): std.ArrayListUnmanaged(ScrollIntoViewTarget)! {
    let plan = std.ArrayListUnmanaged(ScrollIntoViewTarget).empty;
    errdefer plan.deinit(allocator);

    const bid = tree.boxForDomNode(dom_node);
    if (!tree.isValidBox(bid)) {
        return plan;
    }

    let ancestors = collectScrollableAncestors(allocator, tree, bid)?;
    defer ancestors.deinit(allocator);

    let running_target = if (p := proj)
        p.getViewportRectForDom(tree, dom_node)
    else
        tree.getBoundingClientRect(dom_node);

    let i: usize = 0;
    while (i < ancestors.items.len) : (i += 1) {
        const sc = ancestors.items[i];
        const port_rect = if (sc.is_root)
            LayoutRect.new(0.0, 0.0, tree.viewport_width, tree.viewport_height)
        else if (p := proj)
            (if (g := p.getProjected(sc.box_id)) g.viewport_padding_rect else tree.rectInViewport(sc.box_id, tree.boxes.items[@as(usize, sc.box_id)].padding_box))
        else
            tree.rectInViewport(sc.box_id, tree.boxes.items[@as(usize, sc.box_id)].padding_box);

        const raw_delta = computeScrollIntoViewDelta(
            running_target,
            port_rect,
            sc.scroll_left,
            sc.scroll_top,
            opts,
        );
        const applied_x = lq_clampF32(sc.scroll_left + raw_delta[0], 0.0, sc.max_scroll_x);
        const applied_y = lq_clampF32(sc.scroll_top + raw_delta[1], 0.0, sc.max_scroll_y);
        const actual_dx = applied_x - sc.scroll_left;
        const actual_dy = applied_y - sc.scroll_top;

        plan.append(allocator, ScrollIntoViewTarget{
            dom_node: sc.dom_node,
            box_id: sc.box_id,
            target_rect: running_target,
            scrollport_rect: port_rect,
            delta_x: actual_dx,
            delta_y: actual_dy,
            applied_scroll_x: applied_x,
            applied_scroll_y: applied_y,
        })?;

        // Shift running target rect in viewport space by the negative of the
        // container's applied scroll delta before processing outer containers.
        const neg_dx = -actual_dx;
        const neg_dy = -actual_dy;
        running_target = running_target.offsetBy(neg_dx, neg_dy);
    }

    return plan;
}

/// Returns true if `candidate_box` is equal to or a layout descendant of
/// `ancestor_box` (`scroll_query.rs::box_is_layout_descendant_of`).
pub fn isBoxDescendantOf(
    tree: *const MoliLayoutTree,
    candidate_box: u32,
    ancestor_box: u32,
): bool {
    if (!tree.isValidBox(candidate_box) || !tree.isValidBox(ancestor_box)) {
        return false;
    }
    let cur = candidate_box;
    let guard: u32 = 0;
    while (tree.isValidBox(cur) && guard < MAX_QUERY_TREE_DEPTH) : (guard += 1) {
        if (cur == ancestor_box) {
            return true;
        }
        const p = tree.boxes.items[@as(usize, cur)].parent;
        if (p == cur) {
            break;
        }
        cur = p;
    }
    return false;
}

/// Computes IntersectionObserver geometry & intersection ratio for a
/// `(target_dom, root_dom)` pair (`scroll_query.rs::intersection_geometry`).
///
/// When `root_dom == NULL_DOM_NODE`, the implicit root is the document viewport.
/// Walks intermediate clipping ancestors between `target` and `root` to clip
/// the target rectangle accurately.
pub fn computeIntersectionSummary(
    tree: *const MoliLayoutTree,
    proj: (*const ProjectionResult)?,
    target_dom: u32,
    root_dom: u32,
): LayoutIntersectionSummary {
    const target_box = tree.boxForDomNode(target_dom);
    const has_explicit_root = (root_dom != NULL_DOM_NODE);
    const root_box = if (has_explicit_root) tree.boxForDomNode(root_dom) else tree.root_box;

    const target_has_layout = tree.isValidBox(target_box);
    const target_visible = if (target_has_layout) tree.boxes.items[@as(usize, target_box)].visible else false;

    const root_is_ancestor = if (!has_explicit_root)
        true
    else if (target_has_layout && tree.isValidBox(root_box))
        isBoxDescendantOf(tree, target_box, root_box)
    else
        false;

    const root_is_scroll = if (tree.isValidBox(root_box))
        (root_box == tree.root_box || tree.boxes.items[@as(usize, root_box)].scroll.isScrollContainer())
    else
        !has_explicit_root;

    let root_rect = LayoutRect.new(0.0, 0.0, tree.viewport_width, tree.viewport_height);
    if (has_explicit_root) {
        if (tree.isValidBox(root_box)) {
            const rnode = tree.boxes.items[@as(usize, root_box)];
            const local_root = if (rnode.clipsAnyOverflow()) rnode.padding_box else rnode.border_box;
            root_rect = if (p := proj)
                (if (g := p.getProjected(root_box))
                    (if (rnode.clipsAnyOverflow()) g.viewport_padding_rect else g.viewport_border_rect)
                else
                    tree.rectInViewport(root_box, local_root))
            else
                tree.rectInViewport(root_box, local_root);
        } else {
            root_rect = LayoutRect.zero();
        }
    }

    if (!target_has_layout || !root_is_ancestor) {
        return LayoutIntersectionSummary{
            target_dom: target_dom,
            root_dom: root_dom,
            target_rect: LayoutRect.zero(),
            root_rect: root_rect,
            intersection_rect: LayoutRect.zero(),
            intersection_ratio: 0.0,
            is_intersecting: false,
            target_has_layout: target_has_layout,
            target_visible: target_visible,
            root_is_scroll_container: root_is_scroll,
            root_is_layout_ancestor: root_is_ancestor,
        };
    }

    const target_rect = if (p := proj)
        p.getViewportRectForDom(tree, target_dom)
    else
        tree.getBoundingClientRect(target_dom);

    // Clip target rect by all intermediate clipping ancestors strictly between
    // `target_box` and `root_box`.
    let clipped = target_rect;
    let cur = tree.boxes.items[@as(usize, target_box)].parent;
    let guard: u32 = 0;
    while (tree.isValidBox(cur) && guard < MAX_QUERY_TREE_DEPTH) : (guard += 1) {
        if (cur == root_box) {
            break;
        }
        const anc = tree.boxes.items[@as(usize, cur)];
        if (anc.clipsAnyOverflow()) {
            const clip_vp = if (p := proj)
                (if (g := p.getProjected(cur)) g.viewport_padding_rect else tree.rectInViewport(cur, anc.padding_box))
            else
                tree.rectInViewport(cur, anc.padding_box);
            clipped = clipped.clipBy(clip_vp);
        }
        if (anc.parent == cur) {
            break;
        }
        cur = anc.parent;
    }

    const inter = clipped.clipBy(root_rect);
    const is_inter = inter.visible && !inter.isEmpty();

    const target_area = target_rect.width * target_rect.height;
    let ratio: f32 = 0.0;
    if (is_inter) {
        if (target_area > LQ_EPSILON) {
            const inter_area = inter.width * inter.height;
            ratio = lq_clampF32(inter_area / target_area, 0.0, 1.0);
        } else {
            ratio = 1.0;
        }
    }

    return LayoutIntersectionSummary{
        target_dom: target_dom,
        root_dom: root_dom,
        target_rect: target_rect,
        root_rect: root_rect,
        intersection_rect: inter,
        intersection_ratio: ratio,
        is_intersecting: is_inter,
        target_has_layout: true,
        target_visible: target_visible,
        root_is_scroll_container: root_is_scroll,
        root_is_layout_ancestor: true,
    };
}

// ============================================================================
// Section 6: Pass Timings, Retention Budgets, Tree Validator & Dumper
//            (pass_result.rs + tree.rs)
// ============================================================================

/// Why a full, synchronous layout pass was forced (`pass_result.rs::LayoutFlushReason`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum LayoutFlushReason: u8 {
    Screenshot = 0,
    Screencast = 1,
    Print = 2,
    Explicit = 3,
    SynchronousGeometry = 4,
    RenderingOpportunity = 5,
    Test = 6,
}

/// The output use of one computed CSS image (`pass_result.rs::LayoutCssImagePurpose`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum LayoutCssImagePurpose: u8 {
    Background = 0,
    Border = 1,
    Mask = 2,
}

/// Result of attempting an incremental scroll projection refresh without full
/// layout (`tree.rs::ScrollProjectionRefresh`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum ScrollProjectionRefreshKind: u8 {
    Applied = 0,
    FullLayoutRequired = 1,
}

/// Diagnostics, per-phase microsecond timings, and reuse counters for a single
/// layout pass (`pass_result.rs::LayoutPassMetrics`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct LayoutPassTimings {
    reason: LayoutFlushReason = LayoutFlushReason.Explicit;
    total_us: u64 = 0;
    box_tree_us: u64 = 0;
    list_marker_us: u64 = 0;
    form_control_us: u64 = 0;
    inline_prep_us: u64 = 0;
    numeric_layout_us: u64 = 0;
    numeric_first_pass_us: u64 = 0;
    numeric_followup_us: u64 = 0;
    overflow_detection_us: u64 = 0;
    scrollbar_feedback_us: u64 = 0;
    embedded_frame_us: u64 = 0;
    projection_us: u64 = 0;
    numeric_layout_pass_count: u32 = 0;
    feedback_invalidated_nodes: u32 = 0;
    feedback_overflow_recomputed_nodes: u32 = 0;
    box_count: u32 = 0;
    retained_box_count: u32 = 0;
    pruned_source_count: u32 = 0;
    retained_embedded_box_count: u32 = 0;
    retained_numeric_hits: u32 = 0;
    retained_numeric_tree: bool = false;
    reused_inline_contexts: u32 = 0;
    reused_overflow_projection: bool = false;
    fragment_count: u32 = 0;
    paint_event_count: u32 = 0;
    paint_culled_event_count: u32 = 0;
    paint_text_line_count: u32 = 0;
    paint_culled_text_line_count: u32 = 0;
    paint_op_count: u32 = 0;
    fallback_count: u32 = 0;

    static fn zero(reason: LayoutFlushReason): LayoutPassTimings {
        return LayoutPassTimings{ reason: reason };
    }

    static fn fromPassStats(reason: LayoutFlushReason, stats: LayoutPassStats): LayoutPassTimings {
        return LayoutPassTimings{
            reason: reason,
            box_count: stats.total_boxes,
            retained_box_count: stats.reused_subtrees,
            fragment_count: stats.inline_runs,
        };
    }

    /// Returns the sum of all recorded sub-phase durations in microseconds.
    fn sumPhaseUs(): u64 {
        return _.box_tree_us
            + _.list_marker_us
            + _.form_control_us
            + _.inline_prep_us
            + _.numeric_layout_us
            + _.overflow_detection_us
            + _.scrollbar_feedback_us
            + _.embedded_frame_us
            + _.projection_us;
    }

    /// Returns the fraction of boxes retained from the previous layout pass in `[0.0, 1.0]`.
    fn boxRetentionRatio(): f32 {
        if (_.box_count == 0) {
            return 0.0;
        }
        const num = @as(f32, @floatFromInt(_.retained_box_count));
        const den = @as(f32, @floatFromInt(_.box_count));
        return lq_clampF32(num / den, 0.0, 1.0);
    }

    /// Returns the fraction of paint events culled against the viewport in `[0.0, 1.0]`.
    fn paintCullRatio(): f32 {
        if (_.paint_event_count == 0) {
            return 0.0;
        }
        const num = @as(f32, @floatFromInt(_.paint_culled_event_count));
        const den = @as(f32, @floatFromInt(_.paint_event_count));
        return lq_clampF32(num / den, 0.0, 1.0);
    }
}

/// Memory and structural retention telemetry for a `MoliLayoutTree`
/// (`tree.rs::LayoutTreeRetentionMetrics`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct LayoutTreeRetentionMetrics {
    box_count: usize = 0;
    dom_map_len: usize = 0;
    estimated_bytes: usize = 0;
    max_depth: u32 = 0;
    scroll_container_count: u32 = 0;
    stacking_context_count: u32 = 0;
    transformed_box_count: u32 = 0;
    out_of_flow_count: u32 = 0;

    static fn zero(): LayoutTreeRetentionMetrics {
        return LayoutTreeRetentionMetrics{};
    }

    fn exceedsBudget(): bool {
        return _.box_count > MAX_RETAINED_LAYOUT_BOXES
            || _.estimated_bytes > MAX_RETAINED_LAYOUT_TREE_BYTES;
    }
}

/// Computes memory footprint and structural retention metrics for `tree`
/// (`tree.rs::retention_metrics`).
pub fn computeRetentionMetrics(tree: *const MoliLayoutTree): LayoutTreeRetentionMetrics {
    const boxes_len = tree.boxes.items.len;
    const real_boxes: usize = if (boxes_len > 1) boxes_len - 1 else 0;
    const dom_len = tree.dom_to_box.items.len;
    const box_bytes = tree.boxes.capacity * @sizeOf(LayoutBoxNode);
    const map_bytes = tree.dom_to_box.capacity * @sizeOf(u32);
    const est_bytes = @sizeOf(MoliLayoutTree) + box_bytes + map_bytes;

    let scroll_cnt: u32 = 0;
    let sc_cnt: u32 = 0;
    let xform_cnt: u32 = 0;
    let oof_cnt: u32 = 0;
    let max_depth: u32 = 0;

    let i: usize = 1;
    while (i < boxes_len) : (i += 1) {
        const node = tree.boxes.items[i];
        if (node.scroll.isScrollContainer() || node.clips_overflow) {
            scroll_cnt += 1;
        }
        if (node.establishes_stacking_context) {
            sc_cnt += 1;
        }
        if (node.has_transform) {
            xform_cnt += 1;
        }
        if (node.is_out_of_flow) {
            oof_cnt += 1;
        }
        // Compute ancestor depth for this box with cycle guard.
        let d: u32 = 0;
        let cur = node.parent;
        while (tree.isValidBox(cur) && d < MAX_QUERY_TREE_DEPTH) : (d += 1) {
            const p = tree.boxes.items[@as(usize, cur)].parent;
            if (p == cur) {
                break;
            }
            cur = p;
        }
        if (d > max_depth) {
            max_depth = d;
        }
    }

    return LayoutTreeRetentionMetrics{
        box_count: real_boxes,
        dom_map_len: dom_len,
        estimated_bytes: est_bytes,
        max_depth: max_depth,
        scroll_container_count: scroll_cnt,
        stacking_context_count: sc_cnt,
        transformed_box_count: xform_cnt,
        out_of_flow_count: oof_cnt,
    };
}

/// Classification of the first structural or numerical invariant violation
/// detected by `validateLayoutTreeInvariants`.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum LayoutTreeInvariantKind: u8 {
    None = 0,
    MissingSentinel = 1,
    InvalidRootBox = 2,
    RootHasParent = 3,
    ParentChildMismatch = 4,
    SiblingLinkBroken = 5,
    FirstLastChildBroken = 6,
    CycleDetected = 7,
    NonFiniteGeometry = 8,
    NegativeDimension = 9,
    InvalidDomBinding = 10,
    DepthExceeded = 11,
}

/// Detailed audit report produced by `validateLayoutTreeInvariants`.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct LayoutTreeValidationReport {
    is_valid: bool = true;
    checked_boxes: u32 = 0;
    reachable_boxes: u32 = 0;
    orphan_boxes: u32 = 0;
    cycle_count: u32 = 0;
    parent_mismatch_count: u32 = 0;
    sibling_mismatch_count: u32 = 0;
    non_finite_count: u32 = 0;
    negative_dim_count: u32 = 0;
    invalid_dom_binding_count: u32 = 0;
    max_depth: u32 = 0;
    first_error_box: u32 = NULL_BOX;
    first_error_kind: LayoutTreeInvariantKind = LayoutTreeInvariantKind.None;

    fn recordError(*_, box_id: u32, kind: LayoutTreeInvariantKind) {
        _.is_valid = false;
        if (_.first_error_kind == LayoutTreeInvariantKind.None) {
            _.first_error_box = box_id;
            _.first_error_kind = kind;
        }
    }

    fn totalErrorCount(): u32 {
        return _.cycle_count
            + _.parent_mismatch_count
            + _.sibling_mismatch_count
            + _.non_finite_count
            + _.negative_dim_count
            + _.invalid_dom_binding_count;
    }
}

/// Counts reachable boxes from `box_id` in pre-order while checking depth bounds
/// and parent-child symmetry.
fn lq_countReachableRecursive(
    tree: *const MoliLayoutTree,
    box_id: u32,
    depth: u32,
    report: *LayoutTreeValidationReport,
) {
    if (!tree.isValidBox(box_id)) {
        return;
    }
    if (depth >= MAX_QUERY_TREE_DEPTH) {
        report.cycle_count += 1;
        report.recordError(box_id, LayoutTreeInvariantKind.DepthExceeded);
        return;
    }
    if (depth > report.max_depth) {
        report.max_depth = depth;
    }
    report.reachable_boxes += 1;

    const node = tree.boxes.items[@as(usize, box_id)];
    let child = node.first_child;
    let guard: u32 = 0;
    while (tree.isValidBox(child) && guard < MAX_QUERY_SIBLING_GUARD) : (guard += 1) {
        const cnode = tree.boxes.items[@as(usize, child)];
        if (cnode.parent != box_id) {
            // Recorded during linear pass; avoid double-counting.
            break;
        }
        lq_countReachableRecursive(tree, child, depth + 1, report);
        const next = cnode.next_sibling;
        if (next == child) {
            break;
        }
        child = next;
    }
}

/// Validates all structural, pointer-link, acyclicity, DOM-binding, and
/// finite-geometry invariants of `tree`.
///
/// Checks performed:
/// 1. Index 0 sentinel box exists (`boxes.items.len >= 1`).
/// 2. `root_box` is valid when boxes exist, and `root_box.parent == NULL_BOX`.
/// 3. Every box's `border_box`, `padding_box`, `content_box`, `margin`, `padding`,
///    `border`, `scroll`, `opacity`, and `transform_matrix` are finite with
///    non-negative box dimensions.
/// 4. Parent-child and doubly-linked sibling chains are symmetric (`first_child`
///    has `prev_sibling == NULL_BOX`, `last_child` has `next_sibling == NULL_BOX`,
///    and every adjacent pair `(a, b)` satisfies `a.next_sibling == b && b.prev_sibling == a`).
/// 5. Ancestor chains are cycle-free (Floyd's tortoise-and-hare cycle detector).
/// 6. Every non-null `dom_to_box[dom]` entry references a valid box whose
///    `dom_node` matches `dom`.
/// 7. Reachability count from `root_box` vs total allocated boxes (`orphan_boxes`).
pub fn validateLayoutTreeInvariants(tree: *const MoliLayoutTree): LayoutTreeValidationReport {
    let report = LayoutTreeValidationReport{};

    // 1. Check sentinel slot.
    if (tree.boxes.items.len == 0) {
        report.recordError(NULL_BOX, LayoutTreeInvariantKind.MissingSentinel);
        return report;
    }
    if (tree.boxes.items.len == 1) {
        if (tree.root_box != NULL_BOX) {
            report.recordError(tree.root_box, LayoutTreeInvariantKind.InvalidRootBox);
        }
        return report;
    }

    // 2. Check root_box validity.
    if (!tree.isValidBox(tree.root_box)) {
        report.recordError(tree.root_box, LayoutTreeInvariantKind.InvalidRootBox);
    } else {
        const rnode = tree.boxes.items[@as(usize, tree.root_box)];
        if (rnode.parent != NULL_BOX) {
            report.parent_mismatch_count += 1;
            report.recordError(tree.root_box, LayoutTreeInvariantKind.RootHasParent);
        }
    }

    // 3. Linear per-box audit: geometry finiteness, non-negative sizes, links, and cycles.
    let i: usize = 1;
    while (i < tree.boxes.items.len) : (i += 1) {
        const bid: u32 = @intCast(i);
        const node = tree.boxes.items[i];
        report.checked_boxes += 1;

        // 3a. Finite coordinates and non-negative dimensions.
        const geom_ok = std.math.isFinite(node.border_box.x)
            && std.math.isFinite(node.border_box.y)
            && std.math.isFinite(node.border_box.width)
            && std.math.isFinite(node.border_box.height)
            && std.math.isFinite(node.padding_box.x)
            && std.math.isFinite(node.padding_box.y)
            && std.math.isFinite(node.padding_box.width)
            && std.math.isFinite(node.padding_box.height)
            && std.math.isFinite(node.content_box.x)
            && std.math.isFinite(node.content_box.y)
            && std.math.isFinite(node.content_box.width)
            && std.math.isFinite(node.content_box.height)
            && lq_areEdgesFinite(node.margin)
            && lq_areEdgesFinite(node.padding)
            && lq_areEdgesFinite(node.border)
            && std.math.isFinite(node.opacity)
            && std.math.isFinite(node.scroll.scroll_left)
            && std.math.isFinite(node.scroll.scroll_top)
            && std.math.isFinite(node.scroll.scroll_width)
            && std.math.isFinite(node.scroll.scroll_height);
        if (!geom_ok) {
            report.non_finite_count += 1;
            report.recordError(bid, LayoutTreeInvariantKind.NonFiniteGeometry);
        }
        if (node.has_transform) {
            const t = node.transform2d();
            if (!t.isFinite()) {
                report.non_finite_count += 1;
                report.recordError(bid, LayoutTreeInvariantKind.NonFiniteGeometry);
            }
        }
        if (node.border_box.width < 0.0 || node.border_box.height < 0.0
            || node.padding_box.width < 0.0 || node.padding_box.height < 0.0
            || node.content_box.width < 0.0 || node.content_box.height < 0.0)
        {
            report.negative_dim_count += 1;
            report.recordError(bid, LayoutTreeInvariantKind.NegativeDimension);
        }

        // 3b. Parent link validity & self-parent check.
        if (node.parent != NULL_BOX) {
            if (!tree.isValidBox(node.parent) || node.parent == bid) {
                report.parent_mismatch_count += 1;
                report.recordError(bid, LayoutTreeInvariantKind.ParentChildMismatch);
            }
        }

        // 3c. First/last child symmetry.
        if ((node.first_child == NULL_BOX) != (node.last_child == NULL_BOX)) {
            report.sibling_mismatch_count += 1;
            report.recordError(bid, LayoutTreeInvariantKind.FirstLastChildBroken);
        } else if (node.first_child != NULL_BOX) {
            if (!tree.isValidBox(node.first_child) || !tree.isValidBox(node.last_child)) {
                report.sibling_mismatch_count += 1;
                report.recordError(bid, LayoutTreeInvariantKind.FirstLastChildBroken);
            } else {
                const fc = tree.boxes.items[@as(usize, node.first_child)];
                const lc = tree.boxes.items[@as(usize, node.last_child)];
                if (fc.prev_sibling != NULL_BOX || lc.next_sibling != NULL_BOX) {
                    report.sibling_mismatch_count += 1;
                    report.recordError(bid, LayoutTreeInvariantKind.FirstLastChildBroken);
                }

                // Walk child sibling list verifying parent & bidirectional sibling links.
                let cur_c = node.first_child;
                let prev_c: u32 = NULL_BOX;
                let s_guard: u32 = 0;
                while (tree.isValidBox(cur_c) && s_guard < MAX_QUERY_SIBLING_GUARD) : (s_guard += 1) {
                    const cn = tree.boxes.items[@as(usize, cur_c)];
                    if (cn.parent != bid) {
                        report.parent_mismatch_count += 1;
                        report.recordError(cur_c, LayoutTreeInvariantKind.ParentChildMismatch);
                    }
                    if (cn.prev_sibling != prev_c) {
                        report.sibling_mismatch_count += 1;
                        report.recordError(cur_c, LayoutTreeInvariantKind.SiblingLinkBroken);
                    }
                    if (cn.next_sibling == cur_c) {
                        report.cycle_count += 1;
                        report.recordError(cur_c, LayoutTreeInvariantKind.CycleDetected);
                        break;
                    }
                    prev_c = cur_c;
                    cur_c = cn.next_sibling;
                }
                if (prev_c != node.last_child) {
                    report.sibling_mismatch_count += 1;
                    report.recordError(bid, LayoutTreeInvariantKind.FirstLastChildBroken);
                }
            }
        }

        // 3d. Floyd's tortoise-and-hare cycle check along the parent chain.
        let slow = node.parent;
        let fast = if (tree.isValidBox(slow)) tree.boxes.items[@as(usize, slow)].parent else NULL_BOX;
        let c_guard: u32 = 0;
        while (tree.isValidBox(slow) && tree.isValidBox(fast) && c_guard < MAX_QUERY_TREE_DEPTH) : (c_guard += 1) {
            if (slow == fast || slow == bid || fast == bid) {
                report.cycle_count += 1;
                report.recordError(bid, LayoutTreeInvariantKind.CycleDetected);
                break;
            }
            slow = tree.boxes.items[@as(usize, slow)].parent;
            const f1 = tree.boxes.items[@as(usize, fast)].parent;
            fast = if (tree.isValidBox(f1)) tree.boxes.items[@as(usize, f1)].parent else NULL_BOX;
        }
    }

    // 4. Validate dom_to_box index bindings.
    let d_idx: usize = 1;
    while (d_idx < tree.dom_to_box.items.len) : (d_idx += 1) {
        const mapped_box = tree.dom_to_box.items[d_idx];
        if (mapped_box == NULL_BOX) {
            continue;
        }
        if (!tree.isValidBox(mapped_box)) {
            report.invalid_dom_binding_count += 1;
            report.recordError(mapped_box, LayoutTreeInvariantKind.InvalidDomBinding);
        } else {
            const expected_dom: u32 = @intCast(d_idx);
            if (tree.boxes.items[@as(usize, mapped_box)].dom_node != expected_dom) {
                report.invalid_dom_binding_count += 1;
                report.recordError(mapped_box, LayoutTreeInvariantKind.InvalidDomBinding);
            }
        }
    }

    // 5. Reachability & orphan count from root_box (only if no cycles detected).
    if (tree.isValidBox(tree.root_box) && report.cycle_count == 0) {
        lq_countReachableRecursive(tree, tree.root_box, 0, &report);
        if (report.checked_boxes >= report.reachable_boxes) {
            report.orphan_boxes = report.checked_boxes - report.reachable_boxes;
        }
    }

    return report;
}

// ============================================================================
// Pure-CP Text Formatting & Indented Layout Tree Debug Dumper
// ============================================================================

fn lq_kindTag(kind: LayoutNodeKind): string {
    switch (kind) {
        .Block => return "Block",
        .Inline => return "Inline",
        .AnonymousBlock => return "AnonBlock",
        .Table => return "Table",
        .TableRow => return "TableRow",
        .TableCell => return "TableCell",
        .Replaced => return "Replaced",
        .TextRun => return "TextRun",
        .ListItem => return "ListItem",
    }
}

fn lq_appendStr(out: *std.ArrayListUnmanaged(u8), allocator: std.mem.Allocator, s: string)! {
    out.appendSlice(allocator, s)?;
}

fn lq_appendChar(out: *std.ArrayListUnmanaged(u8), allocator: std.mem.Allocator, ch: u8)! {
    out.append(allocator, ch)?;
}

fn lq_appendU32(out: *std.ArrayListUnmanaged(u8), allocator: std.mem.Allocator, value: u32)! {
    if (value == 0) {
        out.append(allocator, '0')?;
        return;
    }
    let digits: [12]u8 = [0; 12];
    let len: usize = 0;
    let v = value;
    while (v > 0 && len < 12) {
        const rem: u8 = @intCast(v % 10);
        digits[len] = '0' + rem;
        len += 1;
        v /= 10;
    }
    let i = len;
    while (i > 0) {
        i -= 1;
        out.append(allocator, digits[i])?;
    }
}

fn lq_appendI32(out: *std.ArrayListUnmanaged(u8), allocator: std.mem.Allocator, value: i32)! {
    if (value < 0) {
        out.append(allocator, '-')?;
        const wide: i64 = @as(i64, value);
        const abs_wide: u32 = @intCast(-wide);
        lq_appendU32(out, allocator, abs_wide)?;
        return;
    }
    lq_appendU32(out, allocator, @intCast(value))?;
}

/// Appends `value` formatted to 1 decimal place (or integer when exact) without
/// depending on varargs formatting.
fn lq_appendF32(out: *std.ArrayListUnmanaged(u8), allocator: std.mem.Allocator, value: f32)! {
    if (std.math.isNan(value)) {
        lq_appendStr(out, allocator, "NaN")?;
        return;
    }
    if (!std.math.isFinite(value)) {
        if (value < 0.0) {
            lq_appendStr(out, allocator, "-Inf")?;
        } else {
            lq_appendStr(out, allocator, "Inf")?;
        }
        return;
    }
    let v = value;
    if (v < 0.0) {
        out.append(allocator, '-')?;
        v = -v;
    }
    // Scale by 10 and round to nearest tenth.
    const scaled_f = @floor(v * 10.0 + 0.5);
    const max_u32_f: f32 = 4000000000.0;
    if (scaled_f >= max_u32_f) {
        lq_appendStr(out, allocator, "999999999")?;
        return;
    }
    const scaled_u = @as(u32, @intFromFloat(scaled_f));
    const int_part = scaled_u / 10;
    const frac_part = scaled_u % 10;
    lq_appendU32(out, allocator, int_part)?;
    if (frac_part != 0) {
        out.append(allocator, '.')?;
        out.append(allocator, '0' + @as(u8, @intCast(frac_part)))?;
    }
}

fn lq_appendRect(out: *std.ArrayListUnmanaged(u8), allocator: std.mem.Allocator, r: LayoutRect)! {
    lq_appendChar(out, allocator, '(')?;
    lq_appendF32(out, allocator, r.x)?;
    lq_appendStr(out, allocator, ", ")?;
    lq_appendF32(out, allocator, r.y)?;
    lq_appendStr(out, allocator, " ")?;
    lq_appendF32(out, allocator, r.width)?;
    lq_appendChar(out, allocator, 'x')?;
    lq_appendF32(out, allocator, r.height)?;
    lq_appendChar(out, allocator, ')')?;
}

fn lq_dumpBoxRecursive(
    out: *std.ArrayListUnmanaged(u8),
    allocator: std.mem.Allocator,
    tree: *const MoliLayoutTree,
    box_id: u32,
    depth: u32,
)! {
    if (!tree.isValidBox(box_id)) {
        return;
    }
    if (depth >= MAX_QUERY_TREE_DEPTH) {
        lq_appendStr(out, allocator, "... [max depth reached]\n")?;
        return;
    }

    // Two spaces per nesting level.
    let indent: u32 = 0;
    while (indent < depth) : (indent += 1) {
        lq_appendStr(out, allocator, "  ")?;
    }

    const node = tree.boxes.items[@as(usize, box_id)];
    lq_appendStr(out, allocator, lq_kindTag(node.kind))?;
    lq_appendStr(out, allocator, " #")?;
    lq_appendU32(out, allocator, box_id)?;

    if (node.dom_node != NULL_DOM_NODE) {
        lq_appendStr(out, allocator, " dom=")?;
        lq_appendU32(out, allocator, node.dom_node)?;
    }

    lq_appendStr(out, allocator, " border=")?;
    lq_appendRect(out, allocator, node.border_box)?;

    if (node.scroll.scroll_left != 0.0 || node.scroll.scroll_top != 0.0 || node.clipsAnyOverflow()) {
        lq_appendStr(out, allocator, " scroll=(")?;
        lq_appendF32(out, allocator, node.scroll.scroll_left)?;
        lq_appendChar(out, allocator, ',')?;
        lq_appendF32(out, allocator, node.scroll.scroll_top)?;
        lq_appendChar(out, allocator, ')')?;
    }

    if (node.z_index != 0) {
        lq_appendStr(out, allocator, " z=")?;
        lq_appendI32(out, allocator, node.z_index)?;
    }

    if (node.establishes_stacking_context) {
        lq_appendStr(out, allocator, " [SC]")?;
    }
    if (node.is_out_of_flow) {
        lq_appendStr(out, allocator, " [OOF]")?;
    }
    if (node.clipsAnyOverflow()) {
        lq_appendStr(out, allocator, " [CLIP]")?;
    }
    if (node.has_transform) {
        lq_appendStr(out, allocator, " [XFORM]")?;
    }
    if (!node.visible) {
        lq_appendStr(out, allocator, " [HIDDEN]")?;
    }
    if (!node.pointer_events) {
        lq_appendStr(out, allocator, " [NO-PE]")?;
    }

    lq_appendChar(out, allocator, '\n')?;

    let child = node.first_child;
    let guard: u32 = 0;
    while (tree.isValidBox(child) && guard < MAX_QUERY_SIBLING_GUARD) : (guard += 1) {
        lq_dumpBoxRecursive(out, allocator, tree, child, depth + 1)?;
        const next = tree.boxes.items[@as(usize, child)].next_sibling;
        if (next == child) {
            break;
        }
        child = next;
    }
}

/// Produces a human-readable indented text dump of `tree` suitable for debugging
/// and snapshot testing. Caller owns the returned slice and must free it with `allocator`.
pub fn dumpLayoutTreeText(
    allocator: std.mem.Allocator,
    tree: *const MoliLayoutTree,
): []u8! {
    let out = std.ArrayListUnmanaged(u8).empty;
    errdefer out.deinit(allocator);

    lq_appendStr(&out, allocator, "LayoutTree viewport=")?;
    lq_appendF32(&out, allocator, tree.viewport_width)?;
    lq_appendChar(&out, allocator, 'x')?;
    lq_appendF32(&out, allocator, tree.viewport_height)?;
    lq_appendStr(&out, allocator, " scroll=(")?;
    lq_appendF32(&out, allocator, tree.viewport_scroll_x)?;
    lq_appendChar(&out, allocator, ',')?;
    lq_appendF32(&out, allocator, tree.viewport_scroll_y)?;
    lq_appendStr(&out, allocator, ") boxes=")?;
    lq_appendU32(&out, allocator, tree.boxCount())?;
    lq_appendChar(&out, allocator, '\n')?;

    if (tree.isValidBox(tree.root_box)) {
        lq_dumpBoxRecursive(&out, allocator, tree, tree.root_box, 1)?;
    } else {
        lq_appendStr(&out, allocator, "  (empty)\n")?;
    }

    return out.toOwnedSlice(allocator)?;
}
