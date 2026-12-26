// Source: 1:1 port from _ref/moli/moli-layout/src/layout_tree/{model,tree,query,scroll_query,hit_test,pass_result}.rs + CapSurf src/layout/layout.cp | Synced: 2026-12-04
//
// Zero-cycle Arena layout tree model, geometry & scroll metrics queries,
// and CSS 2.1 stacking-context-aware hit-testing engine for CapSurf.

import { ManagedVec } from "cap:col";

pub const NULL_BOX: u32 = 0;
pub const NULL_DOM_NODE: u32 = 0;

/// Per-line fragment geometry for a non-atomic inline box (supports cross-line wrapping & IB-split).
pub struct InlineBoxFragmentRecord {
    dom_node: u32 = NULL_DOM_NODE;
    line_index: u32 = 0;
    x: f32 = 0.0;
    y: f32 = 0.0;
    width: f32 = 0.0;
    height: f32 = 0.0;
    has_left_edge: bool = true;
    has_right_edge: bool = true;
}

/// Per-line text slice or inline list-marker fragment geometry.
pub struct TextRunFragmentRecord {
    dom_node: u32 = NULL_DOM_NODE;
    marker_owner_dom: u32 = NULL_DOM_NODE;
    is_list_marker: bool = false;
    byte_start: u32 = 0;
    byte_end: u32 = 0;
    x: f32 = 0.0;
    y: f32 = 0.0;
    width: f32 = 0.0;
    height: f32 = 0.0;
}

/// Two-dimensional point in CSS pixels.
pub struct LayoutPoint {
    x: f32 = 0.0;
    y: f32 = 0.0;

    static fn zero(): LayoutPoint {
        return LayoutPoint{ x: 0.0, y: 0.0 };
    }

    static fn new(x: f32, y: f32): LayoutPoint {
        return LayoutPoint{ x: x, y: y };
    }
}

/// Two-dimensional size in CSS pixels.
pub struct LayoutSize {
    width: f32 = 0.0;
    height: f32 = 0.0;

    static fn zero(): LayoutSize {
        return LayoutSize{ width: 0.0, height: 0.0 };
    }

    static fn new(width: f32, height: f32): LayoutSize {
        return LayoutSize{ width: width, height: height };
    }
}

/// Axis-aligned rectangle in CSS pixels with visibility flag.
pub struct LayoutRect {
    x: f32 = 0.0;
    y: f32 = 0.0;
    width: f32 = 0.0;
    height: f32 = 0.0;
    visible: bool = false;

    static fn zero(): LayoutRect {
        return LayoutRect{
            x: 0.0,
            y: 0.0,
            width: 0.0,
            height: 0.0,
            visible: false,
        };
    }

    static fn new(x: f32, y: f32, width: f32, height: f32): LayoutRect {
        return LayoutRect{
            x: x,
            y: y,
            width: width,
            height: height,
            visible: true,
        };
    }

    fn right(): f32 {
        return _.x + _.width;
    }

    fn bottom(): f32 {
        return _.y + _.height;
    }

    fn isEmpty(): bool {
        return _.width <= 0.0 || _.height <= 0.0;
    }

    fn isClickable(): bool {
        return _.visible && _.width > 0.0 && _.height > 0.0;
    }

    /// Half-open containment test `[x, right) x [y, bottom)`, rejecting NaN/Inf.
    fn containsPoint(px: f32, py: f32): bool {
        if (!std.math.isFinite(px) || !std.math.isFinite(py)) {
            return false;
        }
        if (_.width <= 0.0 || _.height <= 0.0) {
            return false;
        }
        return px >= _.x && px < _.right() && py >= _.y && py < _.bottom();
    }

    fn intersects(other: LayoutRect): bool {
        if (_.isEmpty() || other.isEmpty()) {
            return false;
        }
        return _.x < other.right() && _.right() > other.x && _.y < other.bottom() && _.bottom() > other.y;
    }

    fn unionWith(other: LayoutRect): LayoutRect {
        if (_.isEmpty() && !_.visible) {
            return other;
        }
        if (other.isEmpty() && !other.visible) {
            return LayoutRect{
                x: _.x,
                y: _.y,
                width: _.width,
                height: _.height,
                visible: _.visible,
            };
        }
        const left = if (_.x < other.x) _.x else other.x;
        const top = if (_.y < other.y) _.y else other.y;
        const r1 = _.right();
        const r2 = other.right();
        const r_edge = if (r1 > r2) r1 else r2;
        const b1 = _.bottom();
        const b2 = other.bottom();
        const b_edge = if (b1 > b2) b1 else b2;
        const w = r_edge - left;
        const h = b_edge - top;
        return LayoutRect{
            x: left,
            y: top,
            width: if (w > 0.0) w else 0.0,
            height: if (h > 0.0) h else 0.0,
            visible: _.visible || other.visible,
        };
    }

    fn clipBy(other: LayoutRect): LayoutRect {
        const left = if (_.x > other.x) _.x else other.x;
        const top = if (_.y > other.y) _.y else other.y;
        const r1 = _.right();
        const r2 = other.right();
        const r_edge = if (r1 < r2) r1 else r2;
        const b1 = _.bottom();
        const b2 = other.bottom();
        const b_edge = if (b1 < b2) b1 else b2;
        const w = r_edge - left;
        const h = b_edge - top;
        if (w <= 0.0 || h <= 0.0) {
            return LayoutRect{
                x: left,
                y: top,
                width: 0.0,
                height: 0.0,
                visible: false,
            };
        }
        return LayoutRect{
            x: left,
            y: top,
            width: w,
            height: h,
            visible: _.visible && other.visible,
        };
    }

    fn insetBy(t: f32, r: f32, b: f32, l: f32): LayoutRect {
        const w = _.width - l - r;
        const h = _.height - t - b;
        return LayoutRect{
            x: _.x + l,
            y: _.y + t,
            width: if (w > 0.0) w else 0.0,
            height: if (h > 0.0) h else 0.0,
            visible: _.visible,
        };
    }

    fn outsetBy(t: f32, r: f32, b: f32, l: f32): LayoutRect {
        const w = _.width + l + r;
        const h = _.height + t + b;
        return LayoutRect{
            x: _.x - l,
            y: _.y - t,
            width: if (w > 0.0) w else 0.0,
            height: if (h > 0.0) h else 0.0,
            visible: _.visible,
        };
    }

    fn offsetBy(dx: f32, dy: f32): LayoutRect {
        return LayoutRect{
            x: _.x + dx,
            y: _.y + dy,
            width: _.width,
            height: _.height,
            visible: _.visible,
        };
    }
}

/// Four corners of a transformed CSS box in TL, TR, BR, BL order.
pub struct LayoutQuad {
    p0: LayoutPoint = LayoutPoint{};
    p1: LayoutPoint = LayoutPoint{};
    p2: LayoutPoint = LayoutPoint{};
    p3: LayoutPoint = LayoutPoint{};

    fn boundingRect(visible: bool): LayoutRect {
        let min_x = _.p0.x;
        let max_x = _.p0.x;
        let min_y = _.p0.y;
        let max_y = _.p0.y;

        if (_.p1.x < min_x) { min_x = _.p1.x; }
        if (_.p1.x > max_x) { max_x = _.p1.x; }
        if (_.p1.y < min_y) { min_y = _.p1.y; }
        if (_.p1.y > max_y) { max_y = _.p1.y; }

        if (_.p2.x < min_x) { min_x = _.p2.x; }
        if (_.p2.x > max_x) { max_x = _.p2.x; }
        if (_.p2.y < min_y) { min_y = _.p2.y; }
        if (_.p2.y > max_y) { max_y = _.p2.y; }

        if (_.p3.x < min_x) { min_x = _.p3.x; }
        if (_.p3.x > max_x) { max_x = _.p3.x; }
        if (_.p3.y < min_y) { min_y = _.p3.y; }
        if (_.p3.y > max_y) { max_y = _.p3.y; }

        if (!std.math.isFinite(min_x) || !std.math.isFinite(min_y) || !std.math.isFinite(max_x) || !std.math.isFinite(max_y)) {
            return LayoutRect.zero();
        }
        const w = max_x - min_x;
        const h = max_y - min_y;
        return LayoutRect{
            x: min_x,
            y: min_y,
            width: if (w > 0.0) w else 0.0,
            height: if (h > 0.0) h else 0.0,
            visible: visible,
        };
    }
}

/// 2D affine transform using CSS matrix order `[a, b, c, d, e, f]`:
/// `x' = a*x + c*y + e`, `y' = b*x + d*y + f`.
pub struct LayoutTransform2D {
    m: [6]f32 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];

    static fn identity(): LayoutTransform2D {
        const coeffs: [6]f32 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
        return LayoutTransform2D{ m: coeffs };
    }

    static fn fromMatrix(coeffs: [6]f32): LayoutTransform2D {
        return LayoutTransform2D{ m: coeffs };
    }

    static fn translation(tx: f32, ty: f32): LayoutTransform2D {
        const coeffs: [6]f32 = [1.0, 0.0, 0.0, 1.0, tx, ty];
        return LayoutTransform2D{ m: coeffs };
    }

    static fn scale(sx: f32, sy: f32): LayoutTransform2D {
        const coeffs: [6]f32 = [sx, 0.0, 0.0, sy, 0.0, 0.0];
        return LayoutTransform2D{ m: coeffs };
    }

    static fn rotation(radians: f32): LayoutTransform2D {
        const c = @cos(radians);
        const s = @sin(radians);
        const neg_s = -s;
        const coeffs: [6]f32 = [c, s, neg_s, c, 0.0, 0.0];
        return LayoutTransform2D{ m: coeffs };
    }

    fn isIdentity(): bool {
        return _.m[0] == 1.0 && _.m[1] == 0.0 && _.m[2] == 0.0 && _.m[3] == 1.0 && _.m[4] == 0.0 && _.m[5] == 0.0;
    }

    fn isFinite(): bool {
        let i: usize = 0;
        while (i < 6) : (i += 1) {
            if (!std.math.isFinite(_.m[i])) {
                return false;
            }
        }
        return true;
    }

    /// Concatenates `child` after `self`: maps a point by `child` first, then `self`.
    fn concatenate(child: LayoutTransform2D): LayoutTransform2D {
        const a: f64 = @floatCast(_.m[0]);
        const b: f64 = @floatCast(_.m[1]);
        const c: f64 = @floatCast(_.m[2]);
        const d: f64 = @floatCast(_.m[3]);
        const e: f64 = @floatCast(_.m[4]);
        const f: f64 = @floatCast(_.m[5]);

        const g: f64 = @floatCast(child.m[0]);
        const h: f64 = @floatCast(child.m[1]);
        const i: f64 = @floatCast(child.m[2]);
        const j: f64 = @floatCast(child.m[3]);
        const k: f64 = @floatCast(child.m[4]);
        const l: f64 = @floatCast(child.m[5]);

        const coeffs: [6]f32 = [
            @floatCast(a * g + c * h),
            @floatCast(b * g + d * h),
            @floatCast(a * i + c * j),
            @floatCast(b * i + d * j),
            @floatCast(a * k + c * l + e),
            @floatCast(b * k + d * l + f),
        ];
        return LayoutTransform2D{ m: coeffs };
    }

    /// Computes the exact 2D affine inverse in f64 precision, returning null if singular.
    fn inverse(): LayoutTransform2D? {
        const a: f64 = @floatCast(_.m[0]);
        const b: f64 = @floatCast(_.m[1]);
        const c: f64 = @floatCast(_.m[2]);
        const d: f64 = @floatCast(_.m[3]);
        const e: f64 = @floatCast(_.m[4]);
        const f: f64 = @floatCast(_.m[5]);

        const det = a * d - b * c;
        if (!std.math.isFinite(det) || @abs(det) <= 1.0e-12) {
            return null;
        }
        const inv = 1.0 / det;
        const coeffs: [6]f32 = [
            @floatCast(d * inv),
            @floatCast((-b) * inv),
            @floatCast((-c) * inv),
            @floatCast(a * inv),
            @floatCast((c * f - d * e) * inv),
            @floatCast((b * e - a * f) * inv),
        ];
        return LayoutTransform2D{ m: coeffs };
    }

    fn mapPoint(px: f32, py: f32): LayoutPoint {
        const a: f64 = @floatCast(_.m[0]);
        const b: f64 = @floatCast(_.m[1]);
        const c: f64 = @floatCast(_.m[2]);
        const d: f64 = @floatCast(_.m[3]);
        const e: f64 = @floatCast(_.m[4]);
        const f: f64 = @floatCast(_.m[5]);
        const x: f64 = @floatCast(px);
        const y: f64 = @floatCast(py);
        return LayoutPoint{
            x: @floatCast(a * x + c * y + e),
            y: @floatCast(b * x + d * y + f),
        };
    }

    fn mapRect(rect: LayoutRect): LayoutQuad {
        return LayoutQuad{
            p0: _.mapPoint(rect.x, rect.y),
            p1: _.mapPoint(rect.right(), rect.y),
            p2: _.mapPoint(rect.right(), rect.bottom()),
            p3: _.mapPoint(rect.x, rect.bottom()),
        };
    }
}

/// Box edge sizes in CSS pixels (margin, padding, or border widths).
pub struct EdgeSizes {
    top: f32 = 0.0;
    right: f32 = 0.0;
    bottom: f32 = 0.0;
    left: f32 = 0.0;

    static fn zero(): EdgeSizes {
        return EdgeSizes{ top: 0.0, right: 0.0, bottom: 0.0, left: 0.0 };
    }

    fn horizontal(): f32 {
        return _.left + _.right;
    }

    fn vertical(): f32 {
        return _.top + _.bottom;
    }
}

/// Scroll container metrics and overflow clipping state.
pub struct ScrollMetrics {
    scroll_width: f32 = 0.0;
    scroll_height: f32 = 0.0;
    client_width: f32 = 0.0;
    client_height: f32 = 0.0;
    scroll_left: f32 = 0.0;
    scroll_top: f32 = 0.0;
    overflow_x_clips: bool = false;
    overflow_y_clips: bool = false;

    static fn zero(): ScrollMetrics {
        return ScrollMetrics{};
    }

    fn maxScrollX(): f32 {
        const diff = _.scroll_width - _.client_width;
        return if (diff > 0.0) diff else 0.0;
    }

    fn maxScrollY(): f32 {
        const diff = _.scroll_height - _.client_height;
        return if (diff > 0.0) diff else 0.0;
    }

    fn clipsOverflow(): bool {
        return _.overflow_x_clips || _.overflow_y_clips;
    }

    fn isScrollContainer(): bool {
        return _.overflow_x_clips || _.overflow_y_clips;
    }
}

/// CSSOM View offset metrics (`offsetLeft`, `offsetTop`, `offsetWidth`, `offsetHeight`).
pub struct OffsetMetrics {
    offset_parent_box: u32 = NULL_BOX;
    offset_parent_dom: u32 = NULL_DOM_NODE;
    offset_left: f32 = 0.0;
    offset_top: f32 = 0.0;
    offset_width: f32 = 0.0;
    offset_height: f32 = 0.0;

    static fn zero(): OffsetMetrics {
        return OffsetMetrics{};
    }
}

/// Classification of a layout tree box node.
pub enum LayoutNodeKind {
    Block,
    Inline,
    AnonymousBlock,
    Table,
    TableRow,
    TableCell,
    Replaced,
    TextRun,
    ListItem,
}

/// Zero-cycle Arena layout box node stored contiguously inside `MoliLayoutTree.boxes`.
pub struct LayoutBoxNode {
    dom_node: u32 = NULL_DOM_NODE;
    parent: u32 = NULL_BOX;
    first_child: u32 = NULL_BOX;
    last_child: u32 = NULL_BOX;
    prev_sibling: u32 = NULL_BOX;
    next_sibling: u32 = NULL_BOX;
    kind: LayoutNodeKind = LayoutNodeKind.Block;
    border_box: LayoutRect = LayoutRect{};
    padding_box: LayoutRect = LayoutRect{};
    content_box: LayoutRect = LayoutRect{};
    margin: EdgeSizes = EdgeSizes{};
    padding: EdgeSizes = EdgeSizes{};
    border: EdgeSizes = EdgeSizes{};
    scroll: ScrollMetrics = ScrollMetrics{};
    z_index: i32 = 0;
    establishes_stacking_context: bool = false;
    pointer_events: bool = true;
    visible: bool = true;
    opacity: f32 = 1.0;
    has_transform: bool = false;
    transform_matrix: [6]f32 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    is_out_of_flow: bool = false;
    is_fixed: bool = false;
    clips_overflow: bool = false;
    baseline_offset: f32 = -1.0;
    css_order: i32 = 0;
    inline_frag_start: u32 = 0;
    inline_frag_count: u16 = 0;
    text_frag_start: u32 = 0;
    text_frag_count: u16 = 0;

    fn marginBox(): LayoutRect {
        return _.border_box.outsetBy(_.margin.top, _.margin.right, _.margin.bottom, _.margin.left);
    }

    fn outerWidth(): f32 {
        return _.border_box.width + _.margin.horizontal();
    }

    fn outerHeight(): f32 {
        return _.border_box.height + _.margin.vertical();
    }

    /// Recomputes `padding_box`, `content_box`, and `scroll.client_width`/`client_height`
    /// from `border_box`, `border`, and `padding`.
    fn syncBoxesFromBorderBox(*_) {
        _.padding_box = _.border_box.insetBy(_.border.top, _.border.right, _.border.bottom, _.border.left);
        _.content_box = _.padding_box.insetBy(_.padding.top, _.padding.right, _.padding.bottom, _.padding.left);
        _.scroll.client_width = _.padding_box.width;
        _.scroll.client_height = _.padding_box.height;
    }

    fn transform2d(): LayoutTransform2D {
        if (!_.has_transform) {
            return LayoutTransform2D.identity();
        }
        const local_m: [6]f32 = _.transform_matrix;
        return LayoutTransform2D{ m: local_m };
    }

    fn clipsAnyOverflow(): bool {
        return _.clips_overflow || _.scroll.overflow_x_clips || _.scroll.overflow_y_clips;
    }

    fn isTableOffsetParent(): bool {
        return _.kind == LayoutNodeKind.Table || _.kind == LayoutNodeKind.TableCell;
    }
}

/// Result of a point hit-test against `MoliLayoutTree`.
pub struct HitTestResult {
    box_id: u32 = NULL_BOX;
    dom_node: u32 = NULL_DOM_NODE;
    local_x: f32 = 0.0;
    local_y: f32 = 0.0;
    depth: u32 = 0;
}

/// Pass-level telemetry counters for a single layout run.
pub struct LayoutPassStats {
    total_boxes: u32 = 0;
    taffy_nodes: u32 = 0;
    inline_runs: u32 = 0;
    reused_subtrees: u32 = 0;
    viewport_width: f32 = 0.0;
    viewport_height: f32 = 0.0;
}

/// Internal entry used to sort child stacking contexts by z-index while preserving DOM order.
pub struct StackingChildEntry {
    box_id: u32 = NULL_BOX;
    z_index: i32 = 0;
    tree_order: u32 = 0;
}

/// Arena-backed layout tree supporting geometry queries, scroll overflow computation,
/// and CSS 2.1 stacking-context-aware hit testing.
pub struct MoliLayoutTree {
    allocator: std.mem.Allocator;
    boxes: ManagedVec<LayoutBoxNode> = ManagedVec<LayoutBoxNode>.init(std.heap.page_allocator);
    dom_to_box: ManagedVec<u32> = ManagedVec<u32>.init(std.heap.page_allocator);
    inline_fragments: ManagedVec<InlineBoxFragmentRecord> = ManagedVec<InlineBoxFragmentRecord>.init(std.heap.page_allocator);
    text_run_fragments: ManagedVec<TextRunFragmentRecord> = ManagedVec<TextRunFragmentRecord>.init(std.heap.page_allocator);
    root_box: u32 = NULL_BOX;
    viewport_width: f32 = 1280.0;
    viewport_height: f32 = 800.0;
    viewport_scroll_x: f32 = 0.0;
    viewport_scroll_y: f32 = 0.0;
    stats: LayoutPassStats = LayoutPassStats{};

    /// Initializes an empty `MoliLayoutTree` with index 0 reserved as `NULL_BOX` sentinel.
    static fn init(allocator: std.mem.Allocator, viewport_w: f32, viewport_h: f32): MoliLayoutTree! {
        let tree = MoliLayoutTree{
            allocator: allocator,
            boxes: ManagedVec<LayoutBoxNode>.init(allocator),
            dom_to_box: ManagedVec<u32>.init(allocator),
            inline_fragments: ManagedVec<InlineBoxFragmentRecord>.init(allocator),
            text_run_fragments: ManagedVec<TextRunFragmentRecord>.init(allocator),
            root_box: NULL_BOX,
            viewport_width: viewport_w,
            viewport_height: viewport_h,
            viewport_scroll_x: 0.0,
            viewport_scroll_y: 0.0,
            stats: LayoutPassStats{
                total_boxes: 0,
                taffy_nodes: 0,
                inline_runs: 0,
                reused_subtrees: 0,
                viewport_width: viewport_w,
                viewport_height: viewport_h,
            },
        };
        // Reserve index 0 as NULL_BOX sentinel.
        tree.boxes.push(LayoutBoxNode{
            visible: false,
            pointer_events: false,
        })?;
        return tree;
    }

    fn deinit(*_) {
        _.boxes.deinit();
        _.dom_to_box.deinit();
        _.inline_fragments.deinit();
        _.text_run_fragments.deinit();
    }

    /// Resets the tree for reuse while preserving allocated backing buffers.
    fn clear(*_)! {
        _.boxes.clearRetainingCapacity();
        _.dom_to_box.clearRetainingCapacity();
        _.inline_fragments.clearRetainingCapacity();
        _.text_run_fragments.clearRetainingCapacity();
        _.root_box = NULL_BOX;
        _.stats.total_boxes = 0;
        _.stats.taffy_nodes = 0;
        _.stats.inline_runs = 0;
        _.stats.reused_subtrees = 0;
        _.boxes.push(LayoutBoxNode{
            visible: false,
            pointer_events: false,
        })?;
    }

    /// Allocates a new `LayoutBoxNode` in the Arena and returns its `box_id` (>= 1).
    /// If `dom_node != NULL_DOM_NODE` and not yet bound, binds `dom_node -> box_id`.
    fn allocBox(*_, dom_node: u32, kind: LayoutNodeKind): u32! {
        const box_id: u32 = @intCast(_.boxes.items.len);
        _.boxes.push(LayoutBoxNode{
            dom_node: dom_node,
            kind: kind,
        })?;
        _.stats.total_boxes += 1;
        if (_.root_box == NULL_BOX) {
            _.root_box = box_id;
        }
        if (dom_node != NULL_DOM_NODE) {
            if (_.boxForDomNode(dom_node) == NULL_BOX) {
                _.bindDomNode(dom_node, box_id)?;
            }
        }
        return box_id;
    }

    /// Appends `child_id` as the last child of `parent_id` using 4-byte Arena indices.
    fn appendChild(*_, parent_id: u32, child_id: u32) {
        if (parent_id == NULL_BOX || child_id == NULL_BOX || parent_id == child_id) {
            return;
        }
        if (@as(usize, parent_id) >= _.boxes.items.len || @as(usize, child_id) >= _.boxes.items.len) {
            return;
        }
        const prev_last = _.boxes.items[@as(usize, parent_id)].last_child;
        _.boxes.items[@as(usize, child_id)].parent = parent_id;
        _.boxes.items[@as(usize, child_id)].prev_sibling = prev_last;
        _.boxes.items[@as(usize, child_id)].next_sibling = NULL_BOX;
        if (prev_last != NULL_BOX) {
            _.boxes.items[@as(usize, prev_last)].next_sibling = child_id;
        } else {
            _.boxes.items[@as(usize, parent_id)].first_child = child_id;
        }
        _.boxes.items[@as(usize, parent_id)].last_child = child_id;
    }

    /// Binds a DOM `NodeId` to its principal `box_id` in the dense lookup table.
    fn bindDomNode(*_, dom_node: u32, box_id: u32)! {
        if (dom_node == NULL_DOM_NODE) {
            return;
        }
        const idx: usize = @as(usize, dom_node);
        if (idx >= _.dom_to_box.items.len) {
            const need = idx + 1 - _.dom_to_box.items.len;
            _.dom_to_box.reserve(need)?;
            let i: usize = 0;
            while (i < need) : (i += 1) {
                _.dom_to_box.push(NULL_BOX)?;
            }
        }
        _.dom_to_box.items[idx] = box_id;
    }

    /// Returns the principal `box_id` for `dom_node`, or `NULL_BOX` if absent.
    fn boxForDomNode(dom_node: u32): u32 {
        if (dom_node == NULL_DOM_NODE) {
            return NULL_BOX;
        }
        const idx: usize = @as(usize, dom_node);
        if (idx >= _.dom_to_box.items.len) {
            return NULL_BOX;
        }
        return _.dom_to_box.items[idx];
    }

    fn boxCount(): u32 {
        if (_.boxes.items.len <= 1) {
            return 0;
        }
        return @intCast(_.boxes.items.len - 1);
    }

    fn isValidBox(box_id: u32): bool {
        return box_id != NULL_BOX && @as(usize, box_id) < _.boxes.items.len;
    }

    fn getBox(box_id: u32): LayoutBoxNode? {
        if (!_.isValidBox(box_id)) {
            return null;
        }
        return _.boxes.items[@as(usize, box_id)];
    }

    // =========================================================================
    // Coordinate Space & Transform Helpers
    // =========================================================================

    /// Computes the local-to-viewport 2D affine transform for `box_id`,
    /// combining viewport scroll, ancestor scroll offsets, and ancestor/own CSS transforms.
    fn boxLocalToViewport(box_id: u32): LayoutTransform2D {
        if (!_.isValidBox(box_id)) {
            return LayoutTransform2D.identity();
        }
        // Walk from box_id up to root, collecting the ancestor chain in a fixed stack
        // (or accumulating parent-to-child from top down).
        let chain: [128]u32 = [NULL_BOX; 128];
        let depth: usize = 0;
        let cur = box_id;
        while (_.isValidBox(cur) && depth < 128) {
            chain[depth] = cur;
            depth += 1;
            const p = _.boxes.items[@as(usize, cur)].parent;
            if (p == cur) {
                break;
            }
            cur = p;
        }

        const vsx = _.viewport_scroll_x;
        const vsy = _.viewport_scroll_y;
        const neg_vsx = -vsx;
        const neg_vsy = -vsy;
        let xform = LayoutTransform2D.translation(neg_vsx, neg_vsy);

        // Apply from outermost ancestor down to `box_id`.
        let i = depth;
        while (i > 0) {
            i -= 1;
            const bid = chain[i];
            const node = _.boxes.items[@as(usize, bid)];
            if (node.has_transform) {
                // Transform is applied around the box's border-box origin (x, y).
                const ox = node.border_box.x;
                const oy = node.border_box.y;
                const neg_ox = -ox;
                const neg_oy = -oy;
                const to_origin = LayoutTransform2D.translation(ox, oy);
                const from_origin = LayoutTransform2D.translation(neg_ox, neg_oy);
                const local_t = to_origin.concatenate(node.transform2d()).concatenate(from_origin);
                xform = xform.concatenate(local_t);
            }
            // Ancestor's scroll offset shifts its descendants (not the ancestor itself).
            if (i > 0) {
                const sx = node.scroll.scroll_left;
                const sy = node.scroll.scroll_top;
                if (sx != 0.0 || sy != 0.0) {
                    const neg_sx = -sx;
                    const neg_sy = -sy;
                    xform = xform.concatenate(LayoutTransform2D.translation(neg_sx, neg_sy));
                }
            }
        }
        return xform;
    }

    /// Maps a box's local `LayoutRect` into viewport coordinates, applying transforms and scroll.
    fn rectInViewport(box_id: u32, local_rect: LayoutRect): LayoutRect {
        if (!_.isValidBox(box_id)) {
            return LayoutRect.zero();
        }
        const xform = _.boxLocalToViewport(box_id);
        if (xform.isIdentity()) {
            return local_rect;
        }
        const quad = xform.mapRect(local_rect);
        return quad.boundingRect(local_rect.visible);
    }

    // =========================================================================
    // Geometry & Box Model Queries (query.rs + CapSurf layout.cp)
    // =========================================================================

    /// Returns the viewport-space bounding client rect for `dom_node`.
    /// Unions all fragments belonging to `dom_node` (supporting split inlines).
    fn getBoundingClientRect(dom_node: u32): LayoutRect {
        const principal = _.boxForDomNode(dom_node);
        if (!_.isValidBox(principal)) {
            return LayoutRect.zero();
        }
        const node = _.boxes.items[@as(usize, principal)];
        let result = _.rectInViewport(principal, node.border_box);
        result.visible = node.visible && node.border_box.visible;

        // If this is an inline node that may have continuation boxes sharing `dom_node`,
        // union any additional boxes bound to the same `dom_node`.
        if (node.kind == LayoutNodeKind.Inline || node.kind == LayoutNodeKind.TextRun) {
            let i: usize = 1;
            while (i < _.boxes.items.len) : (i += 1) {
                const bid: u32 = @intCast(i);
                if (bid == principal) {
                    continue;
                }
                const other = _.boxes.items[i];
                if (other.dom_node == dom_node) {
                    const r = _.rectInViewport(bid, other.border_box);
                    result = result.unionWith(r);
                }
            }
        }
        return result;
    }

    /// Returns all viewport-space client rects generated by `dom_node` (e.g. multi-line inline boxes).
    fn getClientRects(allocator: std.mem.Allocator, dom_node: u32): ManagedVec<LayoutRect>! {
        let list = ManagedVec<LayoutRect>.init(allocator);
        if (dom_node == NULL_DOM_NODE) {
            return list;
        }
        let i: usize = 1;
        while (i < _.boxes.items.len) : (i += 1) {
            const node = _.boxes.items[i];
            if (node.dom_node == dom_node) {
                const bid: u32 = @intCast(i);
                let r = _.rectInViewport(bid, node.border_box);
                r.visible = node.visible && node.border_box.visible;
                list.push(r)?;
            }
        }
        return list;
    }

    fn getBorderBox(dom_node: u32): LayoutRect {
        const bid = _.boxForDomNode(dom_node);
        if (!_.isValidBox(bid)) {
            return LayoutRect.zero();
        }
        return _.boxes.items[@as(usize, bid)].border_box;
    }

    fn getPaddingBox(dom_node: u32): LayoutRect {
        const bid = _.boxForDomNode(dom_node);
        if (!_.isValidBox(bid)) {
            return LayoutRect.zero();
        }
        return _.boxes.items[@as(usize, bid)].padding_box;
    }

    fn getContentBox(dom_node: u32): LayoutRect {
        const bid = _.boxForDomNode(dom_node);
        if (!_.isValidBox(bid)) {
            return LayoutRect.zero();
        }
        return _.boxes.items[@as(usize, bid)].content_box;
    }

    fn isClickable(dom_node: u32): bool {
        const bid = _.boxForDomNode(dom_node);
        if (!_.isValidBox(bid)) {
            return false;
        }
        const node = _.boxes.items[@as(usize, bid)];
        if (!node.visible || !node.pointer_events) {
            return false;
        }
        const r = _.getBoundingClientRect(dom_node);
        return r.isClickable();
    }

    /// Computes CSSOM View `offsetLeft`, `offsetTop`, `offsetWidth`, `offsetHeight`,
    /// and resolves the nearest positioned / table / root `offsetParent`.
    fn getOffsetMetrics(dom_node: u32): OffsetMetrics {
        const bid = _.boxForDomNode(dom_node);
        if (!_.isValidBox(bid)) {
            return OffsetMetrics.zero();
        }
        const node = _.boxes.items[@as(usize, bid)];
        let offset_parent_box: u32 = NULL_BOX;
        let cur = node.parent;
        let guard: u32 = 0;
        while (_.isValidBox(cur) && guard < 4096) : (guard += 1) {
            const anc = _.boxes.items[@as(usize, cur)];
            const is_root = (cur == _.root_box || anc.parent == NULL_BOX);
            const is_candidate = anc.is_out_of_flow || anc.establishes_stacking_context || anc.isTableOffsetParent() || is_root;
            if (is_candidate && anc.dom_node != NULL_DOM_NODE) {
                offset_parent_box = cur;
                break;
            }
            if (anc.parent == cur) {
                break;
            }
            cur = anc.parent;
        }

        let offset_left = node.border_box.x;
        let offset_top = node.border_box.y;
        let offset_parent_dom: u32 = NULL_DOM_NODE;
        if (_.isValidBox(offset_parent_box)) {
            const pnode = _.boxes.items[@as(usize, offset_parent_box)];
            offset_parent_dom = pnode.dom_node;
            // CSSOM View: offsetLeft/offsetTop are relative to the offsetParent's padding edge.
            offset_left = node.border_box.x - pnode.padding_box.x;
            offset_top = node.border_box.y - pnode.padding_box.y;
        }

        return OffsetMetrics{
            offset_parent_box: offset_parent_box,
            offset_parent_dom: offset_parent_dom,
            offset_left: offset_left,
            offset_top: offset_top,
            offset_width: node.border_box.width,
            offset_height: node.border_box.height,
        };
    }

    // =========================================================================
    // Scroll & Overflow Queries (scroll_query.rs)
    // =========================================================================

    /// Recursively accumulates scrollable overflow bounds of `box_id`'s subtree.
    fn accumulateSubtreeOverflow(box_id: u32, max_right: *f32, max_bottom: *f32, max_inflow_right: *f32, max_inflow_bottom: *f32, depth: u32) {
        if (!_.isValidBox(box_id) || depth > 256) {
            return;
        }
        let child = _.boxes.items[@as(usize, box_id)].first_child;
        let guard: u32 = 0;
        while (_.isValidBox(child) && guard < 65536) : (guard += 1) {
            const cnode = _.boxes.items[@as(usize, child)];
            if (!cnode.is_fixed) {
                const cr = cnode.border_box.right();
                const cb = cnode.border_box.bottom();
                if (cr > max_right.*) {
                    max_right.* = cr;
                }
                if (cb > max_bottom.*) {
                    max_bottom.* = cb;
                }
                if (!cnode.is_out_of_flow) {
                    if (cr > max_inflow_right.*) {
                        max_inflow_right.* = cr;
                    }
                    if (cb > max_inflow_bottom.*) {
                        max_inflow_bottom.* = cb;
                    }
                }
                // Do not bleed descendants out of a nested box that clips its own overflow.
                if (!cnode.clipsAnyOverflow()) {
                    _.accumulateSubtreeOverflow(child, max_right, max_bottom, max_inflow_right, max_inflow_bottom, depth + 1);
                }
            }
            const next = cnode.next_sibling;
            if (next == child) {
                break;
            }
            child = next;
        }
    }

    /// Computes exact `ScrollMetrics` (`scrollWidth`, `scrollHeight`, `clientWidth`, `clientHeight`)
    /// for `box_id` by combining its padding box with recursive subtree overflow.
    fn computeScrollMetrics(box_id: u32): ScrollMetrics {
        return _.computeScrollMetricsWithScrollbars(box_id, 0.0, 0.0, false);
    }

    fn computeScrollMetricsWithScrollbars(box_id: u32, sb_w: f32, sb_h: f32, is_rtl: bool): ScrollMetrics {
        if (!_.isValidBox(box_id)) {
            return ScrollMetrics.zero();
        }
        const node = _.boxes.items[@as(usize, box_id)];
        const pb = node.padding_box;
        const raw_cw = if (pb.width > 0.0) pb.width else 0.0;
        const raw_ch = if (pb.height > 0.0) pb.height else 0.0;
        const client_w = if (raw_cw > sb_w) (raw_cw - sb_w) else 0.0;
        const client_h = if (raw_ch > sb_h) (raw_ch - sb_h) else 0.0;

        const origin_x = if (is_rtl) (pb.x + sb_w) else pb.x;
        let max_right = origin_x + client_w;
        let max_bottom = pb.y + client_h;
        const cb_edge_r = node.content_box.x + node.content_box.width;
        const cb_edge_b = node.content_box.y + node.content_box.height;
        const eff_cb_edge_r = if (cb_edge_r > max_right) max_right else cb_edge_r;
        const eff_cb_edge_b = if (cb_edge_b > max_bottom) max_bottom else cb_edge_b;
        let max_inflow_right = eff_cb_edge_r;
        let max_inflow_bottom = eff_cb_edge_b;
        _.accumulateSubtreeOverflow(box_id, &max_right, &max_bottom, &max_inflow_right, &max_inflow_bottom, 0);

        // CSS Overflow 3 §2.2: Add trailing padding when in-flow content extends past the content edge
        // (out-of-flow abspos children do not add block/inline-end padding to scrollable overflow).
        const pad_r = @max(0.0, (pb.x + pb.width) - cb_edge_r);
        const pad_b = @max(0.0, (pb.y + pb.height) - cb_edge_b);
        const inflow_with_pad_r = if (max_inflow_right > eff_cb_edge_r + 0.5) (max_inflow_right + pad_r) else max_inflow_right;
        const inflow_with_pad_b = if (max_inflow_bottom > eff_cb_edge_b + 0.5) (max_inflow_bottom + pad_b) else max_inflow_bottom;
        const eff_right = if (inflow_with_pad_r > max_right) inflow_with_pad_r else max_right;
        const eff_bottom = if (inflow_with_pad_b > max_bottom) inflow_with_pad_b else max_bottom;
        const raw_scroll_w = eff_right - origin_x;
        const raw_scroll_h = eff_bottom - pb.y;
        const scroll_w = if (raw_scroll_w > client_w) raw_scroll_w else client_w;
        const scroll_h = if (raw_scroll_h > client_h) raw_scroll_h else client_h;

        return ScrollMetrics{
            scroll_width: scroll_w,
            scroll_height: scroll_h,
            client_width: client_w,
            client_height: client_h,
            scroll_left: node.scroll.scroll_left,
            scroll_top: node.scroll.scroll_top,
            overflow_x_clips: node.scroll.overflow_x_clips,
            overflow_y_clips: node.scroll.overflow_y_clips,
        };
    }

    /// Recomputes and stores `scroll` metrics on `box_id`.
    fn refreshScrollMetrics(*_, box_id: u32): ScrollMetrics {
        return _.refreshScrollMetricsWithScrollbars(box_id, 0.0, 0.0, false);
    }

    fn refreshScrollMetricsWithScrollbars(*_, box_id: u32, sb_w: f32, sb_h: f32, is_rtl: bool): ScrollMetrics {
        const m = _.computeScrollMetricsWithScrollbars(box_id, sb_w, sb_h, is_rtl);
        if (_.isValidBox(box_id)) {
            _.boxes.items[@as(usize, box_id)].scroll = m;
        }
        return m;
    }

    /// Returns the maximum valid `(scrollLeft, scrollTop)` for `box_id`.
    fn maxScrollOffset(box_id: u32): LayoutPoint {
        const m = _.computeScrollMetrics(box_id);
        return LayoutPoint{
            x: m.maxScrollX(),
            y: m.maxScrollY(),
        };
    }

    /// Clamps requested `(sx, sy)` into `[0, maxScrollX] x [0, maxScrollY]`.
    fn clampScrollOffset(box_id: u32, sx: f32, sy: f32): LayoutPoint {
        const max_off = _.maxScrollOffset(box_id);
        let cx = if (std.math.isFinite(sx)) sx else 0.0;
        let cy = if (std.math.isFinite(sy)) sy else 0.0;
        if (cx < 0.0) { cx = 0.0; }
        if (cx > max_off.x) { cx = max_off.x; }
        if (cy < 0.0) { cy = 0.0; }
        if (cy > max_off.y) { cy = max_off.y; }
        return LayoutPoint{ x: cx, y: cy };
    }

    /// Clamps and applies `(sx, sy)` to `box_id`'s scroll state, returning the applied offset.
    fn setScrollOffset(*_, box_id: u32, sx: f32, sy: f32): LayoutPoint {
        const clamped = _.clampScrollOffset(box_id, sx, sy);
        if (_.isValidBox(box_id)) {
            _.boxes.items[@as(usize, box_id)].scroll.scroll_left = clamped.x;
            _.boxes.items[@as(usize, box_id)].scroll.scroll_top = clamped.y;
        }
        return clamped;
    }

    // =========================================================================
    // Stacking-Context-Aware Hit Testing (hit_test.rs, CSS 2.1 Appendix E)
    // =========================================================================

    /// Checks whether viewport point `(px, py)` passes every clipping ancestor of `box_id`.
    fn pointPassesAncestorClips(box_id: u32, px: f32, py: f32): bool {
        if (!_.isValidBox(box_id)) {
            return false;
        }
        let cur = _.boxes.items[@as(usize, box_id)].parent;
        let guard: u32 = 0;
        while (_.isValidBox(cur) && guard < 512) : (guard += 1) {
            const anc = _.boxes.items[@as(usize, cur)];
            if (anc.clipsAnyOverflow()) {
                const xform = _.boxLocalToViewport(cur);
                if (inv := xform.inverse()) {
                    const local_pt = inv.mapPoint(px, py);
                    const clip_rect = anc.padding_box;
                    if (anc.clips_overflow || (anc.scroll.overflow_x_clips && anc.scroll.overflow_y_clips)) {
                        if (!clip_rect.containsPoint(local_pt.x, local_pt.y)) {
                            return false;
                        }
                    } else {
                        if (anc.scroll.overflow_x_clips) {
                            if (local_pt.x < clip_rect.x || local_pt.x >= clip_rect.right()) {
                                return false;
                            }
                        }
                        if (anc.scroll.overflow_y_clips) {
                            if (local_pt.y < clip_rect.y || local_pt.y >= clip_rect.bottom()) {
                                return false;
                            }
                        }
                    }
                } else {
                    return false;
                }
            }
            if (anc.parent == cur) {
                break;
            }
            cur = anc.parent;
        }
        return true;
    }

    /// Tests a single box against viewport point `(px, py)` in the box's local coordinate space
    /// (applying inverse 2D affine transform, scroll offsets, ancestor clips, visibility, and pointer-events).
    fn testSingleBox(box_id: u32, px: f32, py: f32, depth: u32): HitTestResult? {
        if (!_.isValidBox(box_id)) {
            return null;
        }
        const node = _.boxes.items[@as(usize, box_id)];
        if (!node.visible || !node.pointer_events) {
            return null;
        }
        if (node.border_box.isEmpty()) {
            return null;
        }
        const xform = _.boxLocalToViewport(box_id);
        const inv_opt = xform.inverse();
        if (inv_opt == null) {
            return null;
        }
        const inv = inv_opt.?;
        const local_pt = inv.mapPoint(px, py);
        if (!node.border_box.containsPoint(local_pt.x, local_pt.y)) {
            return null;
        }
        if (!_.pointPassesAncestorClips(box_id, px, py)) {
            return null;
        }
        return HitTestResult{
            box_id: box_id,
            dom_node: node.dom_node,
            local_x: local_pt.x - node.border_box.x,
            local_y: local_pt.y - node.border_box.y,
            depth: depth,
        };
    }

    /// Collects all descendant stacking contexts belonging to the current stacking context
    /// (stopping descent at each child stacking context boundary).
    fn collectChildStackingContexts(
        box_id: u32,
        neg_list: *ManagedVec<StackingChildEntry>,
        zero_list: *ManagedVec<StackingChildEntry>,
        pos_list: *ManagedVec<StackingChildEntry>,
        order_counter: *u32,
        depth: u32,
    )! {
        if (!_.isValidBox(box_id) || depth > 256) {
            return;
        }
        let child = _.boxes.items[@as(usize, box_id)].first_child;
        let guard: u32 = 0;
        while (_.isValidBox(child) && guard < 65536) : (guard += 1) {
            const cnode = _.boxes.items[@as(usize, child)];
            order_counter.* += 1;
            const ord = order_counter.*;
            if (cnode.establishes_stacking_context) {
                const entry = StackingChildEntry{
                    box_id: child,
                    z_index: cnode.z_index,
                    tree_order: ord,
                };
                if (cnode.z_index < 0) {
                    neg_list.push(entry)?;
                } else if (cnode.z_index > 0) {
                    pos_list.push(entry)?;
                } else {
                    zero_list.push(entry)?;
                }
            } else {
                // Continue descending through non-stacking-context boxes to find nested stacking contexts.
                _.collectChildStackingContexts(child, neg_list, zero_list, pos_list, order_counter, depth + 1)?;
            }
            const next = cnode.next_sibling;
            if (next == child) {
                break;
            }
            child = next;
        }
    }

    /// Stable insertion sort of stacking context entries by `(z_index ASC, tree_order ASC)`.
    static fn sortStackingEntries(items: []StackingChildEntry) {
        let i: usize = 1;
        while (i < items.len) : (i += 1) {
            const key = items[i];
            let j: usize = i;
            while (j > 0) {
                const prev = items[j - 1];
                const greater = (prev.z_index > key.z_index) || (prev.z_index == key.z_index && prev.tree_order > key.tree_order);
                if (!greater) {
                    break;
                }
                items[j] = prev;
                j -= 1;
            }
            items[j] = key;
        }
    }

    /// Walks non-stacking-context descendants in reverse paint order (topmost first):
    /// positioned (`is_out_of_flow`) children before normal-flow children, and later siblings before earlier siblings.
    fn hitTestNormalSubtreeReverse(
        allocator: std.mem.Allocator,
        box_id: u32,
        px: f32,
        py: f32,
        depth: u32,
        want_positioned: bool,
        results: *ManagedVec<HitTestResult>,
        stop_on_first: bool,
    ): bool! {
        if (!_.isValidBox(box_id) || depth > 256) {
            return false;
        }
        // Traverse children in reverse paint order (higher css_order first, then reverse document order).
        let children = ManagedVec<u32>.init(allocator);
        let child = _.boxes.items[@as(usize, box_id)].last_child;
        let guard: u32 = 0;
        while (_.isValidBox(child) && guard < 65536) : (guard += 1) {
            children.push(child)?;
            const prev = _.boxes.items[@as(usize, child)].prev_sibling;
            if (prev == child) {
                break;
            }
            child = prev;
        }
        let si: usize = 1;
        while (si < children.items.len) : (si += 1) {
            const key_id = children.items[si];
            const key_ord = _.boxes.items[@as(usize, key_id)].css_order;
            let sj: usize = si;
            while (sj > 0) {
                const prev_id = children.items[sj - 1];
                if (_.boxes.items[@as(usize, prev_id)].css_order >= key_ord) {
                    break;
                }
                children.items[sj] = prev_id;
                sj -= 1;
            }
            children.items[sj] = key_id;
        }
        for (c_id of children.items) {
            const cnode = _.boxes.items[@as(usize, c_id)];
            if (!cnode.establishes_stacking_context) {
                const matches_layer = (cnode.is_out_of_flow == want_positioned);
                if (matches_layer) {
                    // Children paint on top of their parent, so test children first.
                    const found_child = _.hitTestNormalSubtreeReverse(
                        allocator,
                        c_id,
                        px,
                        py,
                        depth + 1,
                        want_positioned,
                        results,
                        stop_on_first,
                    )?;
                    if (found_child && stop_on_first) {
                        return true;
                    }
                    if (hit := _.testSingleBox(c_id, px, py, depth + 1)) {
                        results.push(hit)?;
                        if (stop_on_first) {
                            return true;
                        }
                    }
                } else if (!want_positioned) {
                    // Normal-flow pass still descends into positioned non-SC wrappers only during positioned pass;
                    // when scanning normal flow, skip out-of-flow subtrees (handled in positioned pass).
                } else {
                    // Positioned pass descends into normal-flow wrappers to reach nested positioned non-SC descendants.
                    const found_nested = _.hitTestNormalSubtreeReverse(
                        allocator,
                        c_id,
                        px,
                        py,
                        depth + 1,
                        true,
                        results,
                        stop_on_first,
                    )?;
                    if (found_nested && stop_on_first) {
                        return true;
                    }
                }
            }
        }
        return false;
    }

    /// Tests a stacking context rooted at `sc_root` in strict reverse CSS 2.1 paint order:
    /// 1. Positive `z-index` child stacking contexts (descending z-index, reverse DOM order)
    /// 2. `z-index: 0` child stacking contexts & positioned non-SC descendants (reverse DOM order)
    /// 3. Normal-flow non-SC descendants (reverse DOM order)
    /// 4. Negative `z-index` child stacking contexts (descending z-index, reverse DOM order)
    /// 5. The stacking context root itself.
    fn hitTestStackingContextReverse(
        allocator: std.mem.Allocator,
        sc_root: u32,
        px: f32,
        py: f32,
        depth: u32,
        results: *ManagedVec<HitTestResult>,
        stop_on_first: bool,
    ): bool! {
        if (!_.isValidBox(sc_root) || depth > 256) {
            return false;
        }
        let neg_list = ManagedVec<StackingChildEntry>.init(allocator);
        let zero_list = ManagedVec<StackingChildEntry>.init(allocator);
        let pos_list = ManagedVec<StackingChildEntry>.init(allocator);

        let order_counter: u32 = 0;
        _.collectChildStackingContexts(sc_root, &neg_list, &zero_list, &pos_list, &order_counter, depth)?;

        MoliLayoutTree.sortStackingEntries(pos_list.items);
        MoliLayoutTree.sortStackingEntries(zero_list.items);
        MoliLayoutTree.sortStackingEntries(neg_list.items);

        // 1. Positive z-index stacking contexts (highest z-index & latest DOM order first).
        let i = pos_list.items.len;
        while (i > 0) {
            i -= 1;
            const found = _.hitTestStackingContextReverse(
                allocator,
                pos_list.items[i].box_id,
                px,
                py,
                depth + 1,
                results,
                stop_on_first,
            )?;
            if (found && stop_on_first) {
                return true;
            }
        }

        // 2a. z-index: 0 child stacking contexts (reverse DOM order).
        i = zero_list.items.len;
        while (i > 0) {
            i -= 1;
            const found = _.hitTestStackingContextReverse(
                allocator,
                zero_list.items[i].box_id,
                px,
                py,
                depth + 1,
                results,
                stop_on_first,
            )?;
            if (found && stop_on_first) {
                return true;
            }
        }

        // 2b. Positioned (out-of-flow) non-stacking-context descendants (reverse DOM order).
        const found_pos = _.hitTestNormalSubtreeReverse(
            allocator,
            sc_root,
            px,
            py,
            depth,
            true,
            results,
            stop_on_first,
        )?;
        if (found_pos && stop_on_first) {
            return true;
        }

        // 3. Normal-flow non-stacking-context descendants (reverse DOM order).
        const found_flow = _.hitTestNormalSubtreeReverse(
            allocator,
            sc_root,
            px,
            py,
            depth,
            false,
            results,
            stop_on_first,
        )?;
        if (found_flow && stop_on_first) {
            return true;
        }

        // 4. Negative z-index stacking contexts (least negative & latest DOM order first).
        i = neg_list.items.len;
        while (i > 0) {
            i -= 1;
            const found = _.hitTestStackingContextReverse(
                allocator,
                neg_list.items[i].box_id,
                px,
                py,
                depth + 1,
                results,
                stop_on_first,
            )?;
            if (found && stop_on_first) {
                return true;
            }
        }

        // 5. Stacking context root itself (painted behind all its children except negative z-index,
        //    Wait: in CSS 2.1 Appendix E, root background/border paints BEFORE negative z-index children,
        //    so in reverse hit-test order, root is tested LAST!).
        if (hit := _.testSingleBox(sc_root, px, py, depth)) {
            results.push(hit)?;
            if (stop_on_first) {
                return true;
            }
        }
        return results.items.len > 0;
    }

    /// Performs a CSS 2.1 stacking-context-aware hit test at viewport coordinates `(px, py)`,
    /// returning the topmost hit box or `null`.
    fn hitTest(px: f32, py: f32): HitTestResult? {
        if (!std.math.isFinite(px) || !std.math.isFinite(py)) {
            return null;
        }
        if (!_.isValidBox(_.root_box)) {
            return null;
        }
        let hits = ManagedVec<HitTestResult>.init(_.allocator);
        * = _.hitTestStackingContextReverse(_.allocator, _.root_box, px, py, 0, &hits, true) catch false;
        if (hits.items.len == 0) {
            return null;
        }
        return hits.items[0];
    }

    /// Performs a CSS 2.1 stacking-context-aware hit test at viewport coordinates `(px, py)`,
    /// returning all hit boxes in strict front-to-back paint order (deduplicated by `box_id`).
    fn hitTestAll(allocator: std.mem.Allocator, px: f32, py: f32): ManagedVec<HitTestResult>! {
        let managed = ManagedVec<HitTestResult>.init(allocator);
        if (!std.math.isFinite(px) || !std.math.isFinite(py)) {
            return managed;
        }
        if (!_.isValidBox(_.root_box)) {
            return managed;
        }
        * = _.hitTestStackingContextReverse(allocator, _.root_box, px, py, 0, &managed, false)?;
        return managed;
    }
}
