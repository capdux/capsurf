// Source: 1:1 port from _ref/moli/moli-layout/src/{projection/sticky,stacking,paint/mod,paint/cull,paint/background,paint/border}.rs | Synced: 2026-12-04
// Pure CP paint list builder: CSS Positioned Layout 3 sticky clamping,
// CSS 2.1 Appendix E 7-layer stacking-context paint ordering, conservative
// viewport culling, and balanced state-stack command emission.

import * as stylo from "cap:css/stylo";
import {
    MoliLayoutTree,
    LayoutBoxNode,
    LayoutNodeKind,
    LayoutRect,
    EdgeSizes,
    NULL_BOX,
    NULL_DOM_NODE,
} from "./layout_model.cp";
import {
    LayoutDisplay,
    LayoutPosition,
    classifyDisplay,
    classifyPosition,
} from "./style_bridge.cp";

// ============================================================================
// Module Constants
// ============================================================================

const ID_MAT: [6]f32 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
const TRANSPARENT_COLOR: stylo.RgbaColor = stylo.RgbaColor{ r: 0, g: 0, b: 0, a: 0 };
const BLACK_COLOR: stylo.RgbaColor = stylo.RgbaColor{ r: 0, g: 0, b: 0, a: 255 };
const MAX_PAINT_DEPTH: u32 = 256;

// ============================================================================
// Position: Sticky Viewport Clamping (projection/sticky.rs)
// ============================================================================

/// Resolved sticky inset thresholds in CSS pixels relative to the scrollport.
pub struct StickyConstraints {
    top: f32? = null;
    right: f32? = null;
    bottom: f32? = null;
    left: f32? = null;

    static fn none(): StickyConstraints {
        return StickyConstraints{};
    }

    /// Resolves sticky inset thresholds from `stylo.ComputedValues` against `scrollport` dimensions.
    static fn fromComputedValues(cv: *const stylo.ComputedValues, scrollport: LayoutRect): StickyConstraints {
        return StickyConstraints{
            top: pl_resolveStickyDim(cv.position.top, scrollport.height),
            right: pl_resolveStickyDim(cv.position.right, scrollport.width),
            bottom: pl_resolveStickyDim(cv.position.bottom, scrollport.height),
            left: pl_resolveStickyDim(cv.position.left, scrollport.width),
        };
    }

    fn hasAny(): bool {
        return _.top != null || _.right != null || _.bottom != null || _.left != null;
    }
}

fn pl_resolveStickyDim(d: stylo.DimValue, basis: f32): f32? {
    switch (d.kind) {
        .Auto => return null,
        .Px => {
            if (!std.math.isFinite(d.value)) return null;
            return d.value;
        },
        .Percent => {
            const resolved = basis * (d.value / 100.0);
            if (!std.math.isFinite(resolved)) return null;
            return resolved;
        },
    }
}

fn pl_minF32(a: f32, b: f32): f32 {
    return if (a < b) a else b;
}

fn pl_maxF32(a: f32, b: f32): f32 {
    return if (a > b) a else b;
}

fn pl_clampF32(val: f32, lo: f32, hi: f32): f32 {
    if (val < lo) return lo;
    if (val > hi) return hi;
    return val;
}

/// 1:1 port of `projection/sticky.rs::solve_sticky_axis`, extended with `end_takes_precedence`
/// for RTL inline-axis overconstrained resolution (CSS Positioned Layout 3 §3.3.1).
/// Returns this box's additional displacement along a single axis:
///   1. Clamp toward scrollport start/end insets.
///   2. Reverse-constrain within the containing block's interior range so the
///      sticky box never escapes its containing block.
fn pl_solveStickyAxisDir(
    normal_start: f32,
    size: f32,
    scrollport_start: f32,
    scrollport_end: f32,
    cb_min: f32,
    cb_max: f32,
    has_cb: bool,
    start_inset: f32?,
    end_inset: f32?,
    end_takes_precedence: bool,
): f32 {
    if (!std.math.isFinite(normal_start)
        || !std.math.isFinite(size)
        || !std.math.isFinite(scrollport_start)
        || !std.math.isFinite(scrollport_end))
    {
        return 0.0;
    }

    let target: f32 = normal_start;
    let has_constraint: bool = false;

    // CSS Positioned Layout 3 §3.3.1:
    // In LTR / block axis, start inset (top/left) takes precedence over end inset (bottom/right)
    // when overconstrained, so apply end before start.
    // In RTL inline axis (`end_takes_precedence == true`), right (end_inset) is inline-start
    // and takes precedence over left (start_inset), so apply start before end.
    if (end_takes_precedence) {
        if (start := start_inset) {
            if (std.math.isFinite(start)) {
                target = pl_maxF32(target, scrollport_start + start);
                has_constraint = true;
            }
        }
        if (end := end_inset) {
            if (std.math.isFinite(end)) {
                target = pl_minF32(target, scrollport_end - end - size);
                has_constraint = true;
            }
        }
    } else {
        if (end := end_inset) {
            if (std.math.isFinite(end)) {
                target = pl_minF32(target, scrollport_end - end - size);
                has_constraint = true;
            }
        }
        if (start := start_inset) {
            if (std.math.isFinite(start)) {
                target = pl_maxF32(target, scrollport_start + start);
                has_constraint = true;
            }
        }
    }

    if (has_constraint && has_cb && std.math.isFinite(cb_min) && std.math.isFinite(cb_max)) {
        const lo = pl_minF32(cb_min, normal_start);
        const hi = pl_maxF32(cb_max, normal_start);
        target = pl_clampF32(target, lo, hi);
    }

    const delta = target - normal_start;
    return if (std.math.isFinite(delta)) delta else 0.0;
}

/// Computes the CSS Positioned Layout 3 sticky displacement `[dx, dy]` for `box_rect`
/// inside containing block `cb_rect` relative to `scrollport`, accounting for
/// the sticky box's margins and RTL inline direction when clamping within `cb_rect`.
pub fn computeStickyOffsetWithMarginsDir(
    box_rect: LayoutRect,
    cb_rect: LayoutRect,
    scrollport: LayoutRect,
    constraints: StickyConstraints,
    margin_top: f32,
    margin_right: f32,
    margin_bottom: f32,
    margin_left: f32,
    rtl_inline: bool,
): [2]f32 {
    const has_cb_x = std.math.isFinite(cb_rect.x) && std.math.isFinite(cb_rect.width) && cb_rect.width > 0.0;
    const has_cb_y = std.math.isFinite(cb_rect.y) && std.math.isFinite(cb_rect.height) && cb_rect.height > 0.0;

    const mt: f32 = if (std.math.isFinite(margin_top)) margin_top else 0.0;
    const mr: f32 = if (std.math.isFinite(margin_right)) margin_right else 0.0;
    const mb: f32 = if (std.math.isFinite(margin_bottom)) margin_bottom else 0.0;
    const ml: f32 = if (std.math.isFinite(margin_left)) margin_left else 0.0;

    const cb_min_x = cb_rect.x + ml;
    const cb_max_x = cb_rect.right() - mr - box_rect.width;
    const cb_min_y = cb_rect.y + mt;
    const cb_max_y = cb_rect.bottom() - mb - box_rect.height;

    const dx = pl_solveStickyAxisDir(
        box_rect.x,
        box_rect.width,
        scrollport.x,
        scrollport.right(),
        cb_min_x,
        cb_max_x,
        has_cb_x,
        constraints.left,
        constraints.right,
        rtl_inline,
    );
    const dy = pl_solveStickyAxisDir(
        box_rect.y,
        box_rect.height,
        scrollport.y,
        scrollport.bottom(),
        cb_min_y,
        cb_max_y,
        has_cb_y,
        constraints.top,
        constraints.bottom,
        false,
    );

    const out: [2]f32 = [dx, dy];
    return out;
}

/// Computes the CSS Positioned Layout 3 sticky displacement `[dx, dy]` for `box_rect`
/// inside containing block `cb_rect` relative to `scrollport`, accounting for
/// the sticky box's margins when clamping within `cb_rect`.
pub fn computeStickyOffsetWithMargins(
    box_rect: LayoutRect,
    cb_rect: LayoutRect,
    scrollport: LayoutRect,
    constraints: StickyConstraints,
    margin_top: f32,
    margin_right: f32,
    margin_bottom: f32,
    margin_left: f32,
): [2]f32 {
    return computeStickyOffsetWithMarginsDir(
        box_rect,
        cb_rect,
        scrollport,
        constraints,
        margin_top,
        margin_right,
        margin_bottom,
        margin_left,
        false,
    );
}

/// Computes the CSS Positioned Layout 3 sticky displacement `[dx, dy]` for `box_rect`
/// inside containing block `cb_rect` relative to `scrollport`.
pub fn computeStickyOffset(
    box_rect: LayoutRect,
    cb_rect: LayoutRect,
    scrollport: LayoutRect,
    constraints: StickyConstraints,
): [2]f32 {
    return computeStickyOffsetWithMargins(box_rect, cb_rect, scrollport, constraints, 0.0, 0.0, 0.0, 0.0);
}

/// Convenience helper returning `box_rect` shifted by `computeStickyOffset(...)`.
pub fn applyStickyOffset(
    box_rect: LayoutRect,
    cb_rect: LayoutRect,
    scrollport: LayoutRect,
    constraints: StickyConstraints,
): LayoutRect {
    const delta = computeStickyOffset(box_rect, cb_rect, scrollport, constraints);
    return box_rect.offsetBy(delta[0], delta[1]);
}

// ============================================================================
// Paint Culling Primitives (paint/cull.rs)
// ============================================================================

pub enum PaintCullRegionKind: u8 {
    Empty = 0,
    Bounded = 1,
    Infinite = 2,
}

/// Active viewport culling region threaded through paint-list emission.
pub struct PaintCullRegion {
    kind: PaintCullRegionKind = .Infinite;
    rect: LayoutRect = LayoutRect.zero();

    static fn empty(): PaintCullRegion {
        return PaintCullRegion{ kind: .Empty, rect: LayoutRect.zero() };
    }

    static fn infinite(): PaintCullRegion {
        return PaintCullRegion{ kind: .Infinite, rect: LayoutRect.zero() };
    }

    static fn bounded(rect: LayoutRect): PaintCullRegion {
        if (!pl_rectIsFinite(rect) || rect.isEmpty()) {
            return PaintCullRegion.empty();
        }
        return PaintCullRegion{ kind: .Bounded, rect: rect };
    }

    fn intersect(clip: LayoutRect): PaintCullRegion {
        if (!pl_rectIsFinite(clip)) {
            return _;
        }
        switch (_.kind) {
            .Empty => return PaintCullRegion.empty(),
            .Infinite => return PaintCullRegion.bounded(clip),
            .Bounded => {
                const clipped = _.rect.clipBy(clip);
                if (clipped.isEmpty()) {
                    return PaintCullRegion.empty();
                }
                return PaintCullRegion{ kind: .Bounded, rect: clipped };
            },
        }
    }

    fn missesRect(target: LayoutRect): bool {
        switch (_.kind) {
            .Empty => return true,
            .Infinite => return false,
            .Bounded => {
                if (!pl_rectIsFinite(target)) {
                    return false;
                }
                if (target.isEmpty()) {
                    return true;
                }
                return !_.rect.intersects(target);
            },
        }
    }
}

fn pl_rectIsFinite(r: LayoutRect): bool {
    return std.math.isFinite(r.x)
        && std.math.isFinite(r.y)
        && std.math.isFinite(r.width)
        && std.math.isFinite(r.height);
}

// ============================================================================
// Paint Commands & Display List (paint/mod.rs, background.rs, border.rs)
// ============================================================================

/// Discriminant for a flat display-list paint command.
pub enum PaintCommandKind: u8 {
    PushClip = 0,
    PopClip = 1,
    PushOpacity = 2,
    PopOpacity = 3,
    PushTransform = 4,
    PopTransform = 5,
    FillRect = 6,
    StrokeBorder = 7,
    DrawOutline = 8,
    DrawText = 9,
    DrawImage = 10,
}

/// Single flat paint command emitted in CSS 2.1 Appendix E paint order.
pub struct PaintCommand {
    kind: PaintCommandKind;
    box_id: u32 = 0;
    dom_node: u32 = 0;
    rect: LayoutRect = LayoutRect.zero();
    color: stylo.RgbaColor = TRANSPARENT_COLOR;
    border_widths: EdgeSizes = EdgeSizes{};
    border_radius: f32 = 0.0;
    opacity: f32 = 1.0;
    transform: [6]f32 = ID_MAT;
    z_index: i32 = 0;
}

/// Owned display list produced by `buildPaintList`.
pub struct PaintList {
    allocator: std.mem.Allocator;
    commands: std.ArrayListUnmanaged(PaintCommand) = std.ArrayListUnmanaged(PaintCommand).empty;
    culled_boxes: u32 = 0;
    emitted_boxes: u32 = 0;

    static fn init(allocator: std.mem.Allocator): PaintList {
        return PaintList{
            allocator: allocator,
            commands: std.ArrayListUnmanaged(PaintCommand).empty,
            culled_boxes: 0,
            emitted_boxes: 0,
        };
    }

    fn deinit(*_) {
        _.commands.deinit(_.allocator);
    }

    fn clear(*_) {
        _.commands.clearRetainingCapacity();
        _.culled_boxes = 0;
        _.emitted_boxes = 0;
    }

    fn len(): usize {
        return _.commands.items.len;
    }

    fn push(*_, cmd: PaintCommand)! {
        _.commands.append(_.allocator, cmd)?;
    }
}

// ============================================================================
// Internal Stacking & Flow Collection Types (stacking.rs)
// ============================================================================

struct StackingContextItem {
    box_id: u32 = NULL_BOX;
    z_index: i32 = 0;
    tree_order: u32 = 0;
}

enum PositionedItemKind: u8 {
    StackingContext = 0,
    PositionedGroup = 1,
}

struct PositionedItem {
    box_id: u32 = NULL_BOX;
    tree_order: u32 = 0;
    kind: PositionedItemKind = .StackingContext;
}

struct OrderedChildItem {
    box_id: u32 = NULL_BOX;
    css_order: i32 = 0;
    dom_index: u32 = 0;
}

struct FlowCollection {
    allocator: std.mem.Allocator;
    blocks: std.ArrayListUnmanaged(u32) = std.ArrayListUnmanaged(u32).empty;
    floats: std.ArrayListUnmanaged(u32) = std.ArrayListUnmanaged(u32).empty;
    inlines: std.ArrayListUnmanaged(u32) = std.ArrayListUnmanaged(u32).empty;
    outlines: std.ArrayListUnmanaged(u32) = std.ArrayListUnmanaged(u32).empty;

    static fn init(allocator: std.mem.Allocator): FlowCollection {
        return FlowCollection{
            allocator: allocator,
            blocks: std.ArrayListUnmanaged(u32).empty,
            floats: std.ArrayListUnmanaged(u32).empty,
            inlines: std.ArrayListUnmanaged(u32).empty,
            outlines: std.ArrayListUnmanaged(u32).empty,
        };
    }

    fn deinit(*_) {
        _.blocks.deinit(_.allocator);
        _.floats.deinit(_.allocator);
        _.inlines.deinit(_.allocator);
        _.outlines.deinit(_.allocator);
    }
}

struct StackingDescendants {
    allocator: std.mem.Allocator;
    negative: std.ArrayListUnmanaged(StackingContextItem) = std.ArrayListUnmanaged(StackingContextItem).empty;
    positioned: std.ArrayListUnmanaged(PositionedItem) = std.ArrayListUnmanaged(PositionedItem).empty;
    positive: std.ArrayListUnmanaged(StackingContextItem) = std.ArrayListUnmanaged(StackingContextItem).empty;

    static fn init(allocator: std.mem.Allocator): StackingDescendants {
        return StackingDescendants{
            allocator: allocator,
            negative: std.ArrayListUnmanaged(StackingContextItem).empty,
            positioned: std.ArrayListUnmanaged(PositionedItem).empty,
            positive: std.ArrayListUnmanaged(StackingContextItem).empty,
        };
    }

    fn deinit(*_) {
        _.negative.deinit(_.allocator);
        _.positioned.deinit(_.allocator);
        _.positive.deinit(_.allocator);
    }
}

// ============================================================================
// Sorting Helpers (Zero-Allocation Shell Sort)
// ============================================================================

fn pl_stackingLess(a: StackingContextItem, b: StackingContextItem): bool {
    if (a.z_index != b.z_index) {
        return a.z_index < b.z_index;
    }
    return a.tree_order < b.tree_order;
}

fn pl_sortStackingItems(items: []StackingContextItem) {
    const n = items.len;
    if (n <= 1) return;
    let gap: usize = n / 2;
    while (gap > 0) {
        let i: usize = gap;
        while (i < n) : (i += 1) {
            const temp = items[i];
            let j: usize = i;
            while (j >= gap && pl_stackingLess(temp, items[j - gap])) {
                items[j] = items[j - gap];
                j -= gap;
            }
            items[j] = temp;
        }
        gap = gap / 2;
    }
}

fn pl_sortPositionedItems(items: []PositionedItem) {
    const n = items.len;
    if (n <= 1) return;
    let gap: usize = n / 2;
    while (gap > 0) {
        let i: usize = gap;
        while (i < n) : (i += 1) {
            const temp = items[i];
            let j: usize = i;
            while (j >= gap && temp.tree_order < items[j - gap].tree_order) {
                items[j] = items[j - gap];
                j -= gap;
            }
            items[j] = temp;
        }
        gap = gap / 2;
    }
}

fn pl_orderedChildLess(a: OrderedChildItem, b: OrderedChildItem): bool {
    if (a.css_order != b.css_order) {
        return a.css_order < b.css_order;
    }
    return a.dom_index < b.dom_index;
}

fn pl_sortOrderedChildren(items: []OrderedChildItem) {
    const n = items.len;
    if (n <= 1) return;
    let gap: usize = n / 2;
    while (gap > 0) {
        let i: usize = gap;
        while (i < n) : (i += 1) {
            const temp = items[i];
            let j: usize = i;
            while (j >= gap && pl_orderedChildLess(temp, items[j - gap])) {
                items[j] = items[j - gap];
                j -= gap;
            }
            items[j] = temp;
        }
        gap = gap / 2;
    }
}

// ============================================================================
// Style & Tree Classification Helpers
// ============================================================================

fn pl_styleIndexForBox(styles: []const stylo.ComputedValues, node: LayoutBoxNode): usize? {
    if (node.dom_node == NULL_DOM_NODE) {
        return null;
    }
    const idx: usize = @as(usize, node.dom_node);
    if (idx >= styles.len) {
        return null;
    }
    return idx;
}

fn pl_isFlexOrGridContainer(styles: []const stylo.ComputedValues, node: LayoutBoxNode): bool {
    if (idx := pl_styleIndexForBox(styles, node)) {
        const d = classifyDisplay(&styles[idx]);
        return d.isFlexContainer() || d.isGridContainer();
    }
    return false;
}

fn pl_isFlexOrGridItem(
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    box_id: u32,
): bool {
    const parent_id = tree.boxes.items[@as(usize, box_id)].parent;
    if (!tree.isValidBox(parent_id)) {
        return false;
    }
    return pl_isFlexOrGridContainer(styles, tree.boxes.items[@as(usize, parent_id)]);
}

fn pl_effectiveZIndex(styles: []const stylo.ComputedValues, node: LayoutBoxNode): i32 {
    if (idx := pl_styleIndexForBox(styles, node)) {
        const cv = &styles[idx];
        if (!cv.position.z_index_auto) {
            return cv.position.z_index;
        }
    }
    return node.z_index;
}

fn pl_effectiveOpacity(styles: []const stylo.ComputedValues, node: LayoutBoxNode): f32 {
    let op = node.opacity;
    if (idx := pl_styleIndexForBox(styles, node)) {
        const s_op = styles[idx].effects.opacity;
        if (s_op < op) {
            op = s_op;
        }
    }
    if (op < 0.0) op = 0.0;
    if (op > 1.0) op = 1.0;
    return op;
}

fn pl_isBoxVisible(styles: []const stylo.ComputedValues, node: LayoutBoxNode): bool {
    if (!node.visible) {
        return false;
    }
    if (idx := pl_styleIndexForBox(styles, node)) {
        if (styles[idx].inherited_box.visibility != .Visible) {
            return false;
        }
    }
    return true;
}

fn pl_establishesStackingContext(
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    box_id: u32,
    is_root: bool,
): bool {
    if (is_root) return true;
    const node = tree.boxes.items[@as(usize, box_id)];
    if (node.establishes_stacking_context) return true;
    if (node.opacity < 1.0) return true;
    if (node.has_transform) return true;

    if (idx := pl_styleIndexForBox(styles, node)) {
        const cv = &styles[idx];
        if (cv.effects.opacity < 1.0) return true;
        if (cv.visual.has_transform || cv.visual.establishes_transform_containing_block) return true;
        if (cv.visual.mix_blend_mode != .Normal) return true;
        if (cv.visual.isolation == .Isolate) return true;
        if (cv.visual.has_filter_effect || cv.visual.has_clip_path || cv.visual.has_mask) return true;
        if (cv.containment.contain_layout
            || cv.containment.contain_paint
            || cv.containment.will_change_stacking_context)
        {
            return true;
        }
        const pos = classifyPosition(cv);
        if (pos == .Fixed || pos == .Sticky) return true;
        if ((pos == .Relative || pos == .Absolute) && !cv.position.z_index_auto) return true;
        if (pl_isFlexOrGridItem(tree, styles, box_id) && !cv.position.z_index_auto) return true;
    }
    return false;
}

fn pl_isPositioned(styles: []const stylo.ComputedValues, node: LayoutBoxNode): bool {
    if (idx := pl_styleIndexForBox(styles, node)) {
        return classifyPosition(&styles[idx]).isPositioned();
    }
    return node.is_out_of_flow;
}

fn pl_isFloated(
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    box_id: u32,
): bool {
    const node = tree.boxes.items[@as(usize, box_id)];
    if (pl_isFlexOrGridItem(tree, styles, box_id)) {
        return false;
    }
    if (idx := pl_styleIndexForBox(styles, node)) {
        return styles[idx].box.float_mode != .None;
    }
    return false;
}

fn pl_isInlineLevel(styles: []const stylo.ComputedValues, node: LayoutBoxNode): bool {
    if (node.kind == LayoutNodeKind.Inline
        || node.kind == LayoutNodeKind.TextRun
        || node.kind == LayoutNodeKind.Replaced)
    {
        return true;
    }
    if (idx := pl_styleIndexForBox(styles, node)) {
        return classifyDisplay(&styles[idx]).isInlineLevel();
    }
    return false;
}

fn pl_collectOrderedChildren(
    allocator: std.mem.Allocator,
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    parent_id: u32,
    out: *std.ArrayListUnmanaged(u32),
)! {
    const parent = tree.boxes.items[@as(usize, parent_id)];
    const needs_order_sort = pl_isFlexOrGridContainer(styles, parent);

    if (!needs_order_sort) {
        let cur = parent.first_child;
        let guard: usize = 0;
        while (tree.isValidBox(cur) && guard < tree.boxes.items.len) : (guard += 1) {
            out.append(allocator, cur)?;
            const nxt = tree.boxes.items[@as(usize, cur)].next_sibling;
            if (nxt == cur) break;
            cur = nxt;
        }
        return;
    }

    let ordered = std.ArrayListUnmanaged(OrderedChildItem).empty;
    defer ordered.deinit(allocator);

    let cur = parent.first_child;
    let dom_idx: u32 = 0;
    let guard: usize = 0;
    while (tree.isValidBox(cur) && guard < tree.boxes.items.len) : (guard += 1) {
        const child_node = tree.boxes.items[@as(usize, cur)];
        let css_order: i32 = 0;
        if (idx := pl_styleIndexForBox(styles, child_node)) {
            const pos = classifyPosition(&styles[idx]);
            if (!pos.isOutOfFlow()) {
                css_order = styles[idx].flex_grid.order;
            }
        }
        ordered.append(allocator, OrderedChildItem{
            box_id: cur,
            css_order: css_order,
            dom_index: dom_idx,
        })?;
        dom_idx += 1;
        const nxt = child_node.next_sibling;
        if (nxt == cur) break;
        cur = nxt;
    }

    pl_sortOrderedChildren(ordered.items);
    for (item of ordered.items) {
        out.append(allocator, item.box_id)?;
    }
}

fn pl_assignTreeOrder(
    allocator: std.mem.Allocator,
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    box_id: u32,
    sequence: []u32,
    next_seq: *u32,
    depth: u32,
)! {
    if (!tree.isValidBox(box_id) || depth >= MAX_PAINT_DEPTH) {
        return;
    }
    sequence[@as(usize, box_id)] = next_seq.*;
    next_seq.* += 1;

    let children = std.ArrayListUnmanaged(u32).empty;
    defer children.deinit(allocator);
    pl_collectOrderedChildren(allocator, tree, styles, box_id, &children)?;
    for (child_id of children.items) {
        pl_assignTreeOrder(allocator, tree, styles, child_id, sequence, next_seq, depth + 1)?;
    }
}

fn pl_countSubtreeBoxes(tree: *const MoliLayoutTree, root_id: u32, depth: u32): u32 {
    if (!tree.isValidBox(root_id) || depth >= MAX_PAINT_DEPTH) {
        return 0;
    }
    let count: u32 = 1;
    let cur = tree.boxes.items[@as(usize, root_id)].first_child;
    let guard: usize = 0;
    while (tree.isValidBox(cur) && guard < tree.boxes.items.len) : (guard += 1) {
        count += pl_countSubtreeBoxes(tree, cur, depth + 1);
        const nxt = tree.boxes.items[@as(usize, cur)].next_sibling;
        if (nxt == cur) break;
        cur = nxt;
    }
    return count;
}

// ============================================================================
// Box Geometry, Background, Border & Outline Emission (background.rs, border.rs)
// ============================================================================

fn pl_clipRectInViewport(tree: *const MoliLayoutTree, box_id: u32): LayoutRect {
    const node = tree.boxes.items[@as(usize, box_id)];
    const local_clip = if (!node.padding_box.isEmpty()) node.padding_box else node.border_box;
    return tree.rectInViewport(box_id, local_clip);
}

fn pl_effectiveBorderWidths(styles: []const stylo.ComputedValues, node: LayoutBoxNode): EdgeSizes {
    let bw = node.border;
    if (idx := pl_styleIndexForBox(styles, node)) {
        const mpb = styles[idx].mpb;
        if (mpb.border_top_style == .None || mpb.border_top_style == .Hidden) bw.top = 0.0;
        if (mpb.border_right_style == .None || mpb.border_right_style == .Hidden) bw.right = 0.0;
        if (mpb.border_bottom_style == .None || mpb.border_bottom_style == .Hidden) bw.bottom = 0.0;
        if (mpb.border_left_style == .None || mpb.border_left_style == .Hidden) bw.left = 0.0;
    }
    if (bw.top < 0.0) bw.top = 0.0;
    if (bw.right < 0.0) bw.right = 0.0;
    if (bw.bottom < 0.0) bw.bottom = 0.0;
    if (bw.left < 0.0) bw.left = 0.0;
    return bw;
}

fn pl_hasPositiveBorder(bw: EdgeSizes): bool {
    return bw.top > 0.0 || bw.right > 0.0 || bw.bottom > 0.0 || bw.left > 0.0;
}

fn pl_pickBorderColor(styles: []const stylo.ComputedValues, node: LayoutBoxNode, bw: EdgeSizes): stylo.RgbaColor {
    if (idx := pl_styleIndexForBox(styles, node)) {
        const mpb = styles[idx].mpb;
        if (bw.top > 0.0 && mpb.border_top_color.a > 0) return mpb.border_top_color;
        if (bw.right > 0.0 && mpb.border_right_color.a > 0) return mpb.border_right_color;
        if (bw.bottom > 0.0 && mpb.border_bottom_color.a > 0) return mpb.border_bottom_color;
        if (bw.left > 0.0 && mpb.border_left_color.a > 0) return mpb.border_left_color;
        return TRANSPARENT_COLOR;
    }
    return BLACK_COLOR;
}

fn pl_borderRadius(styles: []const stylo.ComputedValues, node: LayoutBoxNode): f32 {
    if (idx := pl_styleIndexForBox(styles, node)) {
        const r = styles[idx].mpb.border_radius_px;
        return if (r > 0.0 && std.math.isFinite(r)) r else 0.0;
    }
    return 0.0;
}

/// Emits background (`FillRect`) and border (`StrokeBorder`) for `box_id` if visible and inside `cull_region`.
/// Returns true if the box was not culled.
fn pl_emitBackgroundAndBorder(
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    box_id: u32,
    cull_region: PaintCullRegion,
    out: *PaintList,
): bool! {
    if (!tree.isValidBox(box_id)) return false;
    const node = tree.boxes.items[@as(usize, box_id)];
    if (!pl_isBoxVisible(styles, node)) {
        out.culled_boxes += 1;
        return false;
    }

    const vp_border = tree.rectInViewport(box_id, node.border_box);
    if (vp_border.isEmpty() || cull_region.missesRect(vp_border)) {
        out.culled_boxes += 1;
        return false;
    }

    const z = pl_effectiveZIndex(styles, node);
    const op = pl_effectiveOpacity(styles, node);
    const radius = pl_borderRadius(styles, node);

    // 1. Background fill (background.rs)
    if (idx := pl_styleIndexForBox(styles, node)) {
        const bg = styles[idx].effects.background_color;
        if (bg.a > 0) {
            out.push(PaintCommand{
                kind: .FillRect,
                box_id: box_id,
                dom_node: node.dom_node,
                rect: vp_border,
                color: bg,
                border_radius: radius,
                opacity: op,
                z_index: z,
            })?;
        }
    }

    // 2. Border stroke (border.rs)
    const bw = pl_effectiveBorderWidths(styles, node);
    if (pl_hasPositiveBorder(bw)) {
        const bcolor = pl_pickBorderColor(styles, node, bw);
        if (bcolor.a > 0) {
            out.push(PaintCommand{
                kind: .StrokeBorder,
                box_id: box_id,
                dom_node: node.dom_node,
                rect: vp_border,
                color: bcolor,
                border_widths: bw,
                border_radius: radius,
                opacity: op,
                z_index: z,
            })?;
        }
    }

    out.emitted_boxes += 1;
    return true;
}

/// Emits foreground content (`DrawText` for text runs, `DrawImage` for replaced boxes).
fn pl_emitForegroundContent(
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    box_id: u32,
    cull_region: PaintCullRegion,
    out: *PaintList,
)! {
    if (!tree.isValidBox(box_id)) return;
    const node = tree.boxes.items[@as(usize, box_id)];
    if (!pl_isBoxVisible(styles, node)) {
        return;
    }

    const z = pl_effectiveZIndex(styles, node);
    const op = pl_effectiveOpacity(styles, node);

    if (node.kind == LayoutNodeKind.TextRun) {
        const vp_rect = tree.rectInViewport(box_id, node.border_box);
        if (vp_rect.isEmpty() || cull_region.missesRect(vp_rect)) {
            return;
        }
        let text_color = BLACK_COLOR;
        if (idx := pl_styleIndexForBox(styles, node)) {
            text_color = styles[idx].inherited_text.color;
        }
        if (text_color.a > 0) {
            out.push(PaintCommand{
                kind: .DrawText,
                box_id: box_id,
                dom_node: node.dom_node,
                rect: vp_rect,
                color: text_color,
                opacity: op,
                z_index: z,
            })?;
        }
    } else if (node.kind == LayoutNodeKind.Replaced) {
        const local_content = if (!node.content_box.isEmpty()) node.content_box else node.border_box;
        const vp_rect = tree.rectInViewport(box_id, local_content);
        if (vp_rect.isEmpty() || cull_region.missesRect(vp_rect)) {
            return;
        }
        out.push(PaintCommand{
            kind: .DrawImage,
            box_id: box_id,
            dom_node: node.dom_node,
            rect: vp_rect,
            opacity: op,
            z_index: z,
        })?;
    }
}

/// Emits CSS outline (`DrawOutline`) outside the border box if non-zero and visible.
fn pl_emitOutline(
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    box_id: u32,
    cull_region: PaintCullRegion,
    out: *PaintList,
)! {
    if (!tree.isValidBox(box_id)) return;
    const node = tree.boxes.items[@as(usize, box_id)];
    if (!pl_isBoxVisible(styles, node)) return;

    if (idx := pl_styleIndexForBox(styles, node)) {
        const vis = styles[idx].visual;
        if (vis.outline_width_px <= 0.0
            || vis.outline_style == .None
            || vis.outline_style == .Hidden
            || vis.outline_color.a == 0)
        {
            return;
        }
        const vp_border = tree.rectInViewport(box_id, node.border_box);
        if (vp_border.isEmpty()) return;
        const outset = vis.outline_offset_px + vis.outline_width_px;
        const outline_rect = vp_border.outsetBy(outset, outset, outset, outset);
        if (outline_rect.isEmpty() || cull_region.missesRect(outline_rect)) {
            return;
        }
        const ow = vis.outline_width_px;
        out.push(PaintCommand{
            kind: .DrawOutline,
            box_id: box_id,
            dom_node: node.dom_node,
            rect: outline_rect,
            color: vis.outline_color,
            border_widths: EdgeSizes{ top: ow, right: ow, bottom: ow, left: ow },
            border_radius: pl_borderRadius(styles, node),
            opacity: pl_effectiveOpacity(styles, node),
            z_index: pl_effectiveZIndex(styles, node),
        })?;
    }
}

// ============================================================================
// CSS 2.1 Appendix E Stacking Context Traversal (stacking.rs + paint/mod.rs)
// ============================================================================

/// Recursively hoists any child stacking contexts or `z-index: auto` positioned
/// descendants out of a pseudo-stacking-context subtree (float, inline-block,
/// positioned `z-index: auto`, or overflow-clipping block) into the enclosing
/// real stacking context BEFORE Layer 2 begins.
fn pl_hoistEscapingStacking(
    allocator: std.mem.Allocator,
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    parent_id: u32,
    sequence: []const u32,
    cull_region: PaintCullRegion,
    stacking: *StackingDescendants,
    depth: u32,
)! {
    if (!tree.isValidBox(parent_id) || depth >= MAX_PAINT_DEPTH) {
        return;
    }

    let children = std.ArrayListUnmanaged(u32).empty;
    defer children.deinit(allocator);
    pl_collectOrderedChildren(allocator, tree, styles, parent_id, &children)?;

    for (child_id of children.items) {
        const node = tree.boxes.items[@as(usize, child_id)];
        if (pl_establishesStackingContext(tree, styles, child_id, false)) {
            const z = pl_effectiveZIndex(styles, node);
            const seq = sequence[@as(usize, child_id)];
            if (z < 0) {
                stacking.negative.append(allocator, StackingContextItem{
                    box_id: child_id,
                    z_index: z,
                    tree_order: seq,
                })?;
            } else if (z > 0) {
                stacking.positive.append(allocator, StackingContextItem{
                    box_id: child_id,
                    z_index: z,
                    tree_order: seq,
                })?;
            } else {
                stacking.positioned.append(allocator, PositionedItem{
                    box_id: child_id,
                    tree_order: seq,
                    kind: .StackingContext,
                })?;
            }
            continue;
        }

        if (pl_isPositioned(styles, node)) {
            stacking.positioned.append(allocator, PositionedItem{
                box_id: child_id,
                tree_order: sequence[@as(usize, child_id)],
                kind: .PositionedGroup,
            })?;
            // A `z-index: auto` positioned element does not trap nested stacking contexts
            // or further positioned descendants; continue hoisting within its subtree.
            pl_hoistEscapingStacking(
                allocator,
                tree,
                styles,
                child_id,
                sequence,
                cull_region,
                stacking,
                depth + 1,
            )?;
            continue;
        }

        if (node.clipsAnyOverflow()) {
            const vp_border = tree.rectInViewport(child_id, node.border_box);
            const vp_clip = pl_clipRectInViewport(tree, child_id);
            if (cull_region.missesRect(vp_border) && cull_region.missesRect(vp_clip)) {
                continue;
            }
            const next_cull = cull_region.intersect(vp_clip);
            pl_hoistEscapingStacking(
                allocator,
                tree,
                styles,
                child_id,
                sequence,
                next_cull,
                stacking,
                depth + 1,
            )?;
            continue;
        }

        pl_hoistEscapingStacking(
            allocator,
            tree,
            styles,
            child_id,
            sequence,
            cull_region,
            stacking,
            depth + 1,
        )?;
    }
}

/// Collects a non-root subtree into the enclosing flow layers and stacking context lists.
/// When `hoist_stacking` is true (top-level stacking context collection), child stacking
/// contexts and positioned descendants are recorded into `stacking`; when false (inside
/// an already-hoisted pseudo-group), they are skipped so they are never emitted twice.
fn pl_collectSubtree(
    allocator: std.mem.Allocator,
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    box_id: u32,
    sequence: []const u32,
    cull_region: PaintCullRegion,
    flow: *FlowCollection,
    stacking: (*StackingDescendants)?,
    out: *PaintList,
    depth: u32,
)! {
    if (!tree.isValidBox(box_id) || depth >= MAX_PAINT_DEPTH) {
        return;
    }
    const node = tree.boxes.items[@as(usize, box_id)];

    // 1. Child stacking context -> escapes to enclosing stacking context's negative / 0 / positive lists.
    if (pl_establishesStackingContext(tree, styles, box_id, false)) {
        if (stk := stacking) {
            const z = pl_effectiveZIndex(styles, node);
            const seq = sequence[@as(usize, box_id)];
            if (z < 0) {
                stk.negative.append(allocator, StackingContextItem{
                    box_id: box_id,
                    z_index: z,
                    tree_order: seq,
                })?;
            } else if (z > 0) {
                stk.positive.append(allocator, StackingContextItem{
                    box_id: box_id,
                    z_index: z,
                    tree_order: seq,
                })?;
            } else {
                stk.positioned.append(allocator, PositionedItem{
                    box_id: box_id,
                    tree_order: seq,
                    kind: .StackingContext,
                })?;
            }
        }
        return;
    }

    // 2. Positioned descendant with `z-index: auto` (does not establish stacking context) -> Layer 6.
    if (pl_isPositioned(styles, node)) {
        if (stk := stacking) {
            stk.positioned.append(allocator, PositionedItem{
                box_id: box_id,
                tree_order: sequence[@as(usize, box_id)],
                kind: .PositionedGroup,
            })?;
            pl_hoistEscapingStacking(
                allocator,
                tree,
                styles,
                box_id,
                sequence,
                cull_region,
                stk,
                depth + 1,
            )?;
        }
        return;
    }

    // 3. Non-positioned floating descendant -> Layer 4.
    if (pl_isFloated(tree, styles, box_id)) {
        flow.floats.append(allocator, box_id)?;
        if (stk := stacking) {
            pl_hoistEscapingStacking(
                allocator,
                tree,
                styles,
                box_id,
                sequence,
                cull_region,
                stk,
                depth + 1,
            )?;
        }
        return;
    }

    // 4. Inline-level descendant (inline, inline-block, text run, replaced) -> Layer 5.
    if (pl_isInlineLevel(styles, node)) {
        flow.inlines.append(allocator, box_id)?;
        if (stk := stacking) {
            pl_hoistEscapingStacking(
                allocator,
                tree,
                styles,
                box_id,
                sequence,
                cull_region,
                stk,
                depth + 1,
            )?;
        }
        return;
    }

    // 5. Overflow-clipping normal-flow block container:
    //    If its clip rect misses the active cull region, prune the entire subtree immediately!
    if (node.clipsAnyOverflow()) {
        const vp_border = tree.rectInViewport(box_id, node.border_box);
        const vp_clip = pl_clipRectInViewport(tree, box_id);
        if (cull_region.missesRect(vp_border) && cull_region.missesRect(vp_clip)) {
            out.culled_boxes += pl_countSubtreeBoxes(tree, box_id, depth);
            return;
        }
        flow.blocks.append(allocator, box_id)?;
        if (stk := stacking) {
            const next_cull = cull_region.intersect(vp_clip);
            pl_hoistEscapingStacking(
                allocator,
                tree,
                styles,
                box_id,
                sequence,
                next_cull,
                stk,
                depth + 1,
            )?;
        }
        return;
    }

    // 6. Standard in-flow non-clipping block descendant -> Layer 3 + recurse children.
    flow.blocks.append(allocator, box_id)?;
    flow.outlines.append(allocator, box_id)?;

    let children = std.ArrayListUnmanaged(u32).empty;
    defer children.deinit(allocator);
    pl_collectOrderedChildren(allocator, tree, styles, box_id, &children)?;
    for (child_id of children.items) {
        pl_collectSubtree(
            allocator,
            tree,
            styles,
            child_id,
            sequence,
            cull_region,
            flow,
            stacking,
            out,
            depth + 1,
        )?;
    }
}

/// Emits a pseudo-stacking-context group (positioned `z-index: auto`, float, atomic inline-block,
/// or overflow-clipping normal-flow block). Escaping stacking contexts and positioned descendants
/// have already been hoisted to the enclosing real stacking context.
fn pl_emitPseudoGroup(
    allocator: std.mem.Allocator,
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    box_id: u32,
    sequence: []const u32,
    cull_region: PaintCullRegion,
    out: *PaintList,
    depth: u32,
)! {
    if (!tree.isValidBox(box_id) || depth >= MAX_PAINT_DEPTH) {
        return;
    }
    const node = tree.boxes.items[@as(usize, box_id)];
    const clips = node.clipsAnyOverflow();
    let child_cull = cull_region;
    let vp_clip = LayoutRect.zero();

    if (clips) {
        const vp_border = tree.rectInViewport(box_id, node.border_box);
        vp_clip = pl_clipRectInViewport(tree, box_id);
        if (cull_region.missesRect(vp_border) && cull_region.missesRect(vp_clip)) {
            out.culled_boxes += pl_countSubtreeBoxes(tree, box_id, depth);
            return;
        }
        child_cull = cull_region.intersect(vp_clip);
    }

    * = pl_emitBackgroundAndBorder(tree, styles, box_id, cull_region, out)?;

    if (clips) {
        out.push(PaintCommand{
            kind: .PushClip,
            box_id: box_id,
            dom_node: node.dom_node,
            rect: vp_clip,
            border_radius: pl_borderRadius(styles, node),
            z_index: pl_effectiveZIndex(styles, node),
        })?;
    }

    pl_emitForegroundContent(tree, styles, box_id, child_cull, out)?;

    let local_flow = FlowCollection.init(allocator);
    defer local_flow.deinit();

    let children = std.ArrayListUnmanaged(u32).empty;
    defer children.deinit(allocator);
    pl_collectOrderedChildren(allocator, tree, styles, box_id, &children)?;
    for (child_id of children.items) {
        pl_collectSubtree(
            allocator,
            tree,
            styles,
            child_id,
            sequence,
            child_cull,
            &local_flow,
            null,
            out,
            depth + 1,
        )?;
    }

    pl_emitFlowLayers(
        allocator,
        tree,
        styles,
        &local_flow,
        sequence,
        child_cull,
        out,
        depth + 1,
    )?;

    if (clips) {
        out.push(PaintCommand{
            kind: .PopClip,
            box_id: box_id,
            dom_node: node.dom_node,
        })?;
    }

    pl_emitOutline(tree, styles, box_id, cull_region, out)?;
}

/// Emits Layers 3 (blocks), 4 (floats), 5 (inlines), and deferred flow outlines.
fn pl_emitFlowLayers(
    allocator: std.mem.Allocator,
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    flow: *const FlowCollection,
    sequence: []const u32,
    cull_region: PaintCullRegion,
    out: *PaintList,
    depth: u32,
)! {
    if (depth >= MAX_PAINT_DEPTH) return;

    // Layer 3: In-flow non-inline-level non-positioned descendants.
    for (bid of flow.blocks.items) {
        const bnode = tree.boxes.items[@as(usize, bid)];
        if (bnode.clipsAnyOverflow()) {
            pl_emitPseudoGroup(
                allocator,
                tree,
                styles,
                bid,
                sequence,
                cull_region,
                out,
                depth + 1,
            )?;
        } else {
            * = pl_emitBackgroundAndBorder(tree, styles, bid, cull_region, out)?;
        }
    }

    // Layer 4: Non-positioned floating descendants.
    for (fid of flow.floats.items) {
        pl_emitPseudoGroup(
            allocator,
            tree,
            styles,
            fid,
            sequence,
            cull_region,
            out,
            depth + 1,
        )?;
    }

    // Layer 5: In-flow inline-level descendants (inlines, inline-blocks, text runs, replaced).
    for (iid of flow.inlines.items) {
        pl_emitPseudoGroup(
            allocator,
            tree,
            styles,
            iid,
            sequence,
            cull_region,
            out,
            depth + 1,
        )?;
    }

    // Flow outlines painted after in-flow contents.
    for (oid of flow.outlines.items) {
        pl_emitOutline(tree, styles, oid, cull_region, out)?;
    }
}

/// Emits a complete CSS 2.1 Appendix E stacking context rooted at `root_id`.
fn pl_emitStackingContext(
    allocator: std.mem.Allocator,
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    root_id: u32,
    sequence: []const u32,
    cull_region: PaintCullRegion,
    out: *PaintList,
    depth: u32,
)! {
    if (!tree.isValidBox(root_id) || depth >= MAX_PAINT_DEPTH) {
        return;
    }

    const node = tree.boxes.items[@as(usize, root_id)];
    const vp_border = tree.rectInViewport(root_id, node.border_box);
    const clips = node.clipsAnyOverflow();
    let vp_clip = LayoutRect.zero();
    let child_cull = cull_region;

    // Conservative subtree culling for overflow-clipping stacking contexts (cull.rs).
    if (clips) {
        vp_clip = pl_clipRectInViewport(tree, root_id);
        if (cull_region.missesRect(vp_border) && cull_region.missesRect(vp_clip)) {
            out.culled_boxes += pl_countSubtreeBoxes(tree, root_id, depth);
            return;
        }
        child_cull = cull_region.intersect(vp_clip);
    }

    const z = pl_effectiveZIndex(styles, node);
    const op = pl_effectiveOpacity(styles, node);
    const push_transform = node.has_transform;
    const push_opacity = op < 1.0;

    // Balanced state stack entry: Transform -> Opacity.
    if (push_transform) {
        const local_mat: [6]f32 = node.transform_matrix;
        out.push(PaintCommand{
            kind: .PushTransform,
            box_id: root_id,
            dom_node: node.dom_node,
            rect: vp_border,
            transform: local_mat,
            z_index: z,
        })?;
    }
    if (push_opacity) {
        out.push(PaintCommand{
            kind: .PushOpacity,
            box_id: root_id,
            dom_node: node.dom_node,
            rect: vp_border,
            opacity: op,
            z_index: z,
        })?;
    }

    // Layer 1: Background and borders of the stacking context root itself.
    * = pl_emitBackgroundAndBorder(tree, styles, root_id, cull_region, out)?;

    // Overflow clip applies to descendants (clipped to padding box).
    if (clips) {
        out.push(PaintCommand{
            kind: .PushClip,
            box_id: root_id,
            dom_node: node.dom_node,
            rect: vp_clip,
            border_radius: pl_borderRadius(styles, node),
            z_index: z,
        })?;
    }

    // Collect children into normal flow layers and stacking-context buckets.
    // Escaping stacking contexts and positioned descendants inside pseudo-groups
    // are hoisted up front so Layer 2..7 see the complete, immutable lists.
    let flow = FlowCollection.init(allocator);
    defer flow.deinit();
    let stacking = StackingDescendants.init(allocator);
    defer stacking.deinit();

    let children = std.ArrayListUnmanaged(u32).empty;
    defer children.deinit(allocator);
    pl_collectOrderedChildren(allocator, tree, styles, root_id, &children)?;
    for (child_id of children.items) {
        pl_collectSubtree(
            allocator,
            tree,
            styles,
            child_id,
            sequence,
            child_cull,
            &flow,
            &stacking,
            out,
            depth + 1,
        )?;
    }

    // Sort Layer 2 (negative), Layer 6 (z=0 / positioned auto), and Layer 7 (positive).
    pl_sortStackingItems(stacking.negative.items);
    pl_sortPositionedItems(stacking.positioned.items);
    pl_sortStackingItems(stacking.positive.items);

    // Layer 2: Child stacking contexts with negative z-index.
    for (neg of stacking.negative.items) {
        pl_emitStackingContext(
            allocator,
            tree,
            styles,
            neg.box_id,
            sequence,
            child_cull,
            out,
            depth + 1,
        )?;
    }

    // Root's own foreground content (e.g. replaced element or direct text run).
    pl_emitForegroundContent(tree, styles, root_id, child_cull, out)?;

    // Layers 3, 4, 5: In-flow blocks, floats, and inline-level descendants.
    pl_emitFlowLayers(
        allocator,
        tree,
        styles,
        &flow,
        sequence,
        child_cull,
        out,
        depth + 1,
    )?;

    // Layer 6: Child stacking contexts with z-index: 0 and positioned descendants with z-index: auto,
    // interleaved in document (tree) order.
    for (pos_item of stacking.positioned.items) {
        switch (pos_item.kind) {
            .StackingContext => {
                pl_emitStackingContext(
                    allocator,
                    tree,
                    styles,
                    pos_item.box_id,
                    sequence,
                    child_cull,
                    out,
                    depth + 1,
                )?;
            },
            .PositionedGroup => {
                pl_emitPseudoGroup(
                    allocator,
                    tree,
                    styles,
                    pos_item.box_id,
                    sequence,
                    child_cull,
                    out,
                    depth + 1,
                )?;
            },
        }
    }

    // Layer 7: Child stacking contexts with positive z-index.
    for (pos_ctx of stacking.positive.items) {
        pl_emitStackingContext(
            allocator,
            tree,
            styles,
            pos_ctx.box_id,
            sequence,
            child_cull,
            out,
            depth + 1,
        )?;
    }

    // Balanced state stack exit: Clip -> Root Outline -> Opacity -> Transform.
    if (clips) {
        out.push(PaintCommand{
            kind: .PopClip,
            box_id: root_id,
            dom_node: node.dom_node,
        })?;
    }

    pl_emitOutline(tree, styles, root_id, cull_region, out)?;

    if (push_opacity) {
        out.push(PaintCommand{
            kind: .PopOpacity,
            box_id: root_id,
            dom_node: node.dom_node,
        })?;
    }
    if (push_transform) {
        out.push(PaintCommand{
            kind: .PopTransform,
            box_id: root_id,
            dom_node: node.dom_node,
        })?;
    }
}

// ============================================================================
// Public Entrypoint
// ============================================================================

/// Builds a flat `PaintList` in CSS 2.1 Appendix E stacking-context paint order
/// with conservative viewport culling against `cull_viewport`.
pub fn buildPaintList(
    allocator: std.mem.Allocator,
    tree: *const MoliLayoutTree,
    styles: []const stylo.ComputedValues,
    cull_viewport: LayoutRect,
): PaintList! {
    let list = PaintList.init(allocator);
    errdefer list.deinit();

    if (!tree.isValidBox(tree.root_box)) {
        return list;
    }

    const total = tree.boxes.items.len;
    let sequence = std.ArrayListUnmanaged(u32).empty;
    defer sequence.deinit(allocator);
    sequence.resize(allocator, total)?;
    let i: usize = 0;
    while (i < total) : (i += 1) {
        sequence.items[i] = 0;
    }

    let next_seq: u32 = 1;
    pl_assignTreeOrder(allocator, tree, styles, tree.root_box, sequence.items, &next_seq, 0)?;

    const cull_region = PaintCullRegion.bounded(cull_viewport);
    pl_emitStackingContext(
        allocator,
        tree,
        styles,
        tree.root_box,
        sequence.items,
        cull_region,
        &list,
        0,
    )?;

    return list;
}
