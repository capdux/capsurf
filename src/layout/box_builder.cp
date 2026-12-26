// Source: 1:1 port from _ref/moli/moli-layout/src/{source,normalize,normalize_source,builder,builder/retained}.rs | Synced: 2026-12-04
// Pure CP Arena normalized box tree and CSS 2.1 / Flexbox / Grid / Table box construction pipeline.

import * as stylo from "cap:css/stylo";
import * as parley from "parley";
import { ManagedVec } from "cap:col";
import { Document, NodeData, NodeType, NodeId, NULL_NODE } from "../dom/dom.cp";
import {
    LayoutDisplay,
    LayoutPosition,
    ResolvedLayoutStyle,
    resolveLayoutStyle,
    anonymousBlockStyle,
    anonymousInlineStyle,
    toTaffyDisplay,
} from "./style_bridge.cp";

// ============================================================================
// Constants & Enums
// ============================================================================

pub const NULL_BOX_ID: u32 = 0;
pub const MAX_BOX_TREE_DEPTH: u32 = 256;

const default_initial_cv: stylo.ComputedValues = stylo.ComputedValues.initial();

/// Normalized CSS layout box kind assigned during box construction.
pub enum BoxKind: u8 {
    Block = 0,
    Inline = 1,
    AnonymousBlock = 2,
    AnonymousInline = 3,
    Text = 4,
    Replaced = 5,
    Table = 6,
    TableRowGroup = 7,
    TableRow = 8,
    TableCell = 9,
    TableCaption = 10,
    ListMarker = 11,
    GeneratedContent = 12,

    fn debugName(): string {
        switch (_) {
            .Block => return "block",
            .Inline => return "inline",
            .AnonymousBlock => return "anonymous-block",
            .AnonymousInline => return "anonymous-inline",
            .Text => return "text",
            .Replaced => return "replaced",
            .Table => return "table",
            .TableRowGroup => return "table-row-group",
            .TableRow => return "table-row",
            .TableCell => return "table-cell",
            .TableCaption => return "table-caption",
            .ListMarker => return "list-marker",
            .GeneratedContent => return "generated-content",
        }
    }

    fn isText(): bool {
        return _ == .Text;
    }

    fn isTextOrGenerated(): bool {
        return _ == .Text || _ == .GeneratedContent;
    }

    fn isAnonymousKind(): bool {
        return _ == .AnonymousBlock || _ == .AnonymousInline;
    }

    fn isTableStructural(): bool {
        return _ == .Table || _ == .TableRowGroup || _ == .TableRow;
    }

    fn isTablePart(): bool {
        return _ == .TableRowGroup || _ == .TableRow || _ == .TableCell || _ == .TableCaption;
    }
}

/// Construction reason recorded on anonymous and generated boxes (1:1 with moli `LayoutAnonymousReason`).
pub enum AnonymousReason: u8 {
    None = 0,
    MixedFlowInlineRun = 1,
    FlexTextRun = 2,
    GridTextRun = 3,
    MissingTableParent = 4,
    MissingTableRowGroup = 5,
    MissingTableRow = 6,
    MissingTableCell = 7,
    InlineSplitContinuation = 8,
    GeneratedMarker = 9,
    GeneratedContent = 10,

    fn debugName(): string {
        switch (_) {
            .None => return "none",
            .MixedFlowInlineRun => return "mixed-flow-inline-run",
            .FlexTextRun => return "flex-text-run",
            .GridTextRun => return "grid-text-run",
            .MissingTableParent => return "missing-table-parent",
            .MissingTableRowGroup => return "missing-table-row-group",
            .MissingTableRow => return "missing-table-row",
            .MissingTableCell => return "missing-table-cell",
            .InlineSplitContinuation => return "inline-split-continuation",
            .GeneratedMarker => return "generated-marker",
            .GeneratedContent => return "generated-content",
        }
    }
}

/// Formatting context classification (1:1 with moli `NormalizedFormattingContext`).
pub enum FormattingContextKind: u8 {
    None = 0,
    Block = 1,
    Inline = 2,
    Flex = 3,
    Grid = 4,
    Table = 5,

    fn debugName(): string {
        switch (_) {
            .None => return "none",
            .Block => return "block",
            .Inline => return "inline",
            .Flex => return "flex",
            .Grid => return "grid",
            .Table => return "table",
        }
    }
}

/// Internal table structural role used during CSS 2.1 section 17.2.1 table normalization.
pub enum TableRole: u8 {
    None = 0,
    Root = 1,
    RowGroup = 2,
    Row = 3,
    Cell = 4,
    Caption = 5,
    ColumnGroup = 6,
    Column = 7,

    static fn fromDisplay(d: LayoutDisplay): TableRole {
        switch (d) {
            .Table, .InlineTable => return .Root,
            .TableRowGroup, .TableHeaderGroup, .TableFooterGroup => return .RowGroup,
            .TableRow => return .Row,
            .TableCell => return .Cell,
            .TableCaption => return .Caption,
            .TableColumnGroup => return .ColumnGroup,
            .TableColumn => return .Column,
            else => return .None,
        }
    }

    fn requiresParent(): bool {
        return _ == .RowGroup || _ == .Row || _ == .Cell || _ == .Caption || _ == .ColumnGroup || _ == .Column;
    }

    fn isDirectTableChild(): bool {
        return _ == .RowGroup || _ == .Row || _ == .Caption || _ == .ColumnGroup || _ == .Column;
    }
}

// ============================================================================
// BoxNode & BoxTree (Zero-Cycle Arena Model)
// ============================================================================

/// Single normalized box node stored in `BoxTree.nodes` continuous Arena array.
/// Slot 0 is reserved as the `NULL_BOX_ID` sentinel.
pub struct BoxNode {
    dom_node: u32 = NULL_NODE,
    parent: u32 = NULL_BOX_ID,
    first_child: u32 = NULL_BOX_ID,
    last_child: u32 = NULL_BOX_ID,
    prev_sibling: u32 = NULL_BOX_ID,
    next_sibling: u32 = NULL_BOX_ID,
    kind: BoxKind = .Block,
    style: ResolvedLayoutStyle = ResolvedLayoutStyle{},
    text_slice: []const u8 = "",
    is_anonymous: bool = false,
    establishes_ifc: bool = false,
    list_index: i32 = 0,
    tag_name: []const u8 = "",
    owner_dom_node: u32 = NULL_NODE,
    anonymous_reason: AnonymousReason = .None,
    formatting_context: FormattingContextKind = .None,
    outside_list_marker: bool = false,
    is_list_item: bool = false,
    ib_open_left: bool = false,
    ib_open_right: bool = false,

    fn isOutOfFlow(): bool {
        return _.style.out_of_flow;
    }

    fn isInlineInFlow(): bool {
        if (_.style.out_of_flow) {
            return false;
        }
        if (_.kind == .ListMarker && _.outside_list_marker) {
            return false;
        }
        if (_.kind == .Text || _.kind == .ListMarker || _.kind == .GeneratedContent || _.kind == .AnonymousInline) {
            return true;
        }
        return _.style.display.isInlineLevel();
    }

    fn isBlockInFlow(): bool {
        if (_.style.out_of_flow) {
            return false;
        }
        if (_.kind == .Text || _.kind == .ListMarker || _.kind == .GeneratedContent || _.kind == .AnonymousInline) {
            return false;
        }
        return !_.style.display.isInlineLevel();
    }

    fn hasChildren(): bool {
        return _.first_child != NULL_BOX_ID;
    }
}

/// Zero-cycle Arena normalized box tree produced from a DOM `Document` and computed styles.
pub struct BoxTree {
    nodes: ManagedVec<BoxNode>,
    dom_to_box: ManagedVec<u32>,
    root: u32 = NULL_BOX_ID,
    allocator: std.mem.Allocator,

    static fn init(allocator: std.mem.Allocator): BoxTree! {
        let tree = BoxTree{
            nodes: ManagedVec<BoxNode>.init(allocator),
            dom_to_box: ManagedVec<u32>.init(allocator),
            root: NULL_BOX_ID,
            allocator: allocator,
        };
        // Slot 0 is the NULL_BOX_ID sentinel.
        tree.nodes.push(BoxNode{
            dom_node: NULL_NODE,
            kind: .Block,
            tag_name: "#null-box",
            is_anonymous: true,
        })?;
        return tree;
    }

    fn deinit(*_) {
        _.dom_to_box.deinit();
        _.nodes.deinit();
    }

    fn isValid(id: u32): bool {
        return id != NULL_BOX_ID && @as(usize, id) < _.nodes.items.len;
    }

    fn nodeCount(): usize {
        return _.nodes.items.len;
    }

    fn allocNode(*_, node: BoxNode): u32! {
        const new_id: u32 = @intCast(_.nodes.items.len);
        _.nodes.push(node)?;
        return new_id;
    }

    fn getBox(id: u32): BoxNode? {
        if (!_.isValid(id)) {
            return null;
        }
        return _.nodes.items[@as(usize, id)];
    }

    fn getBoxMut(*_, id: u32): (*BoxNode)? {
        if (!_.isValid(id)) {
            return null;
        }
        return &_.nodes.items[@as(usize, id)];
    }

    fn appendChild(*_, parent: u32, child: u32) {
        if (!_.isValid(parent) || !_.isValid(child) || parent == child) {
            return;
        }
        const p_idx: usize = @as(usize, parent);
        const c_idx: usize = @as(usize, child);
        const prev_last: u32 = _.nodes.items[p_idx].last_child;

        _.nodes.items[c_idx].parent = parent;
        _.nodes.items[c_idx].prev_sibling = prev_last;
        _.nodes.items[c_idx].next_sibling = NULL_BOX_ID;

        if (prev_last != NULL_BOX_ID) {
            _.nodes.items[@as(usize, prev_last)].next_sibling = child;
        } else {
            _.nodes.items[p_idx].first_child = child;
        }
        _.nodes.items[p_idx].last_child = child;
    }

    fn clearChildren(*_, parent: u32) {
        if (!_.isValid(parent)) {
            return;
        }
        let cur: u32 = _.nodes.items[@as(usize, parent)].first_child;
        while (cur != NULL_BOX_ID) {
            const nxt: u32 = _.nodes.items[@as(usize, cur)].next_sibling;
            _.nodes.items[@as(usize, cur)].parent = NULL_BOX_ID;
            _.nodes.items[@as(usize, cur)].prev_sibling = NULL_BOX_ID;
            _.nodes.items[@as(usize, cur)].next_sibling = NULL_BOX_ID;
            cur = nxt;
        }
        _.nodes.items[@as(usize, parent)].first_child = NULL_BOX_ID;
        _.nodes.items[@as(usize, parent)].last_child = NULL_BOX_ID;
    }

    fn attachChildrenSlice(*_, parent: u32, children: []const u32) {
        _.clearChildren(parent);
        let i: usize = 0;
        while (i < children.len) : (i += 1) {
            _.appendChild(parent, children[i]);
        }
    }

    fn childCount(id: u32): usize {
        if (!_.isValid(id)) {
            return 0;
        }
        let count: usize = 0;
        let cur: u32 = _.nodes.items[@as(usize, id)].first_child;
        while (cur != NULL_BOX_ID) {
            count += 1;
            cur = _.nodes.items[@as(usize, cur)].next_sibling;
        }
        return count;
    }

    fn ensureDomMapLen(*_, len: usize)! {
        if (_.dom_to_box.items.len >= len) {
            return;
        }
        const old_len = _.dom_to_box.items.len;
        _.dom_to_box.reserve(len - old_len)?;
        let i: usize = old_len;
        while (i < len) : (i += 1) {
            _.dom_to_box.appendAssumeCapacity(NULL_BOX_ID);
        }
    }

    fn mapDomToBox(*_, dom_node: u32, box_id: u32)! {
        if (dom_node == NULL_NODE) {
            return;
        }
        const idx: usize = @as(usize, dom_node);
        if (idx >= _.dom_to_box.items.len) {
            _.ensureDomMapLen(idx + 1)?;
        }
        _.dom_to_box.items[idx] = box_id;
    }

    fn boxForDom(dom_node: u32): u32 {
        const idx: usize = @as(usize, dom_node);
        if (dom_node == NULL_NODE || idx >= _.dom_to_box.items.len) {
            return NULL_BOX_ID;
        }
        return _.dom_to_box.items[idx];
    }
}

// ============================================================================
// HTML Element & Whitespace Classification Helpers (from source.rs & builder.rs)
// ============================================================================

/// Non-rendered HTML metadata/script elements that never generate layout boxes.
pub fn isNonRenderedTag(tag: []const u8): bool {
    if (tag.len == 0) {
        return false;
    }
    return std.ascii.eqlIgnoreCase(tag, "head")
        || std.ascii.eqlIgnoreCase(tag, "script")
        || std.ascii.eqlIgnoreCase(tag, "style")
        || std.ascii.eqlIgnoreCase(tag, "meta")
        || std.ascii.eqlIgnoreCase(tag, "link")
        || std.ascii.eqlIgnoreCase(tag, "title")
        || std.ascii.eqlIgnoreCase(tag, "noscript")
        || std.ascii.eqlIgnoreCase(tag, "base")
        || std.ascii.eqlIgnoreCase(tag, "template")
        || std.ascii.eqlIgnoreCase(tag, "param")
        || std.ascii.eqlIgnoreCase(tag, "source")
        || std.ascii.eqlIgnoreCase(tag, "track")
        || std.ascii.eqlIgnoreCase(tag, "area")
        || std.ascii.eqlIgnoreCase(tag, "datalist");
}

/// HTML replaced elements and atomic form/break elements mapped to `BoxKind.Replaced`.
pub fn isReplacedTag(tag: []const u8): bool {
    if (tag.len == 0) {
        return false;
    }
    return std.ascii.eqlIgnoreCase(tag, "img")
        || std.ascii.eqlIgnoreCase(tag, "svg")
        || std.ascii.eqlIgnoreCase(tag, "canvas")
        || std.ascii.eqlIgnoreCase(tag, "video")
        || std.ascii.eqlIgnoreCase(tag, "iframe")
        || std.ascii.eqlIgnoreCase(tag, "input")
        || std.ascii.eqlIgnoreCase(tag, "textarea")
        || std.ascii.eqlIgnoreCase(tag, "select")
        || std.ascii.eqlIgnoreCase(tag, "hr")
        || std.ascii.eqlIgnoreCase(tag, "br")
        || std.ascii.eqlIgnoreCase(tag, "object")
        || std.ascii.eqlIgnoreCase(tag, "embed")
        || std.ascii.eqlIgnoreCase(tag, "audio")
        || std.ascii.eqlIgnoreCase(tag, "meter")
        || std.ascii.eqlIgnoreCase(tag, "progress");
}

/// HTML elements whose `display: contents` used value suppresses their subtree
/// per CSS Display 3 Appendix B (1:1 port of `html_display_contents_is_none` in source.rs).
pub fn htmlDisplayContentsIsNone(tag: []const u8): bool {
    if (tag.len == 0) {
        return false;
    }
    return std.ascii.eqlIgnoreCase(tag, "br")
        || std.ascii.eqlIgnoreCase(tag, "wbr")
        || std.ascii.eqlIgnoreCase(tag, "meter")
        || std.ascii.eqlIgnoreCase(tag, "progress")
        || std.ascii.eqlIgnoreCase(tag, "canvas")
        || std.ascii.eqlIgnoreCase(tag, "embed")
        || std.ascii.eqlIgnoreCase(tag, "object")
        || std.ascii.eqlIgnoreCase(tag, "audio")
        || std.ascii.eqlIgnoreCase(tag, "iframe")
        || std.ascii.eqlIgnoreCase(tag, "img")
        || std.ascii.eqlIgnoreCase(tag, "video")
        || std.ascii.eqlIgnoreCase(tag, "frame")
        || std.ascii.eqlIgnoreCase(tag, "frameset")
        || std.ascii.eqlIgnoreCase(tag, "input")
        || std.ascii.eqlIgnoreCase(tag, "textarea")
        || std.ascii.eqlIgnoreCase(tag, "select");
}

/// Returns true if the element is `<input type="hidden">`.
pub fn isHiddenInput(node: *const NodeData): bool {
    if (node.node_type != .Element || !std.ascii.eqlIgnoreCase(node.tag_name, "input")) {
        return false;
    }
    if (t := node.getAttribute("type")) {
        return std.ascii.eqlIgnoreCase(t, "hidden");
    }
    return false;
}

/// Returns true if the element is a list container (`<ol>`, `<ul>`, `<menu>`).
pub fn isListContainerTag(tag: []const u8): bool {
    return std.ascii.eqlIgnoreCase(tag, "ol")
        || std.ascii.eqlIgnoreCase(tag, "ul")
        || std.ascii.eqlIgnoreCase(tag, "menu");
}

/// Returns true if every byte in `text` is ASCII whitespace.
pub fn isAsciiWhitespaceOnly(text: []const u8): bool {
    let i: usize = 0;
    while (i < text.len) : (i += 1) {
        const c: u8 = text[i];
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r' && c != 0x0C) {
            return false;
        }
    }
    return true;
}

/// Returns true if `text` contains only collapsible whitespace and no preserved line breaks.
pub fn textIsIgnorableInAnonymousRun(
    text: []const u8,
    collapse: parley.WhiteSpaceCollapse,
    is_flex_or_grid: bool,
): bool {
    if (text.len == 0) {
        return true;
    }
    if (is_flex_or_grid) {
        return isAsciiWhitespaceOnly(text);
    }
    switch (collapse) {
        .Preserve => return false,
        .PreserveBreaks => {
            let i: usize = 0;
            while (i < text.len) : (i += 1) {
                const c: u8 = text[i];
                if (c == '\n' || c == '\r') {
                    return false;
                }
                if (c != ' ' && c != '\t' && c != 0x0C) {
                    return false;
                }
            }
            return true;
        },
        .Collapse => return isAsciiWhitespaceOnly(text),
    }
}

/// Returns true if an `<object>` element is currently in fallback rendering mode
/// (e.g. a sandboxed PDF `<object>` styled as `display: inline; width: auto; height: auto`).
pub fn isFallbackObject(node: *const NodeData): bool {
    if (node.node_type != .Element || !std.ascii.eqlIgnoreCase(node.tag_name, "object")) {
        return false;
    }
    if (style := node.getAttribute("style")) {
        const has_inline = std.mem.indexOf(u8, style, "display: inline") != null
            || std.mem.indexOf(u8, style, "display:inline") != null;
        const has_auto_w = std.mem.indexOf(u8, style, "width: auto") != null
            || std.mem.indexOf(u8, style, "width:auto") != null;
        if (has_inline && has_auto_w) {
            return true;
        }
    }
    return false;
}

/// Maps a DOM element tag + resolved `LayoutDisplay` to its principal `BoxKind`.
pub fn classifyBoxKind(tag_name: []const u8, display: LayoutDisplay): BoxKind {
    if (isReplacedTag(tag_name)) {
        return .Replaced;
    }
    switch (display) {
        .Inline => return .Inline,
        .Table, .InlineTable => return .Table,
        .TableRowGroup, .TableHeaderGroup, .TableFooterGroup => return .TableRowGroup,
        .TableRow => return .TableRow,
        .TableCell => return .TableCell,
        .TableCaption => return .TableCaption,
        else => return .Block,
    }
}

/// Computes the formatting context established by a normalized `BoxNode`
/// (1:1 port of `normalize_box` formatting context logic in normalize.rs).
pub fn computeFormattingContext(box_node: *const BoxNode): FormattingContextKind {
    if (box_node.establishes_ifc) {
        return .Inline;
    }
    if (box_node.style.display.isFlexContainer()) {
        return .Flex;
    }
    if (box_node.style.display.isGridContainer()) {
        return .Grid;
    }
    if (box_node.kind == .Table || box_node.kind == .TableRowGroup || box_node.kind == .TableRow) {
        return .Table;
    }
    if (box_node.kind == .Block || box_node.kind == .AnonymousBlock || box_node.kind == .TableCell || box_node.kind == .TableCaption) {
        return .Block;
    }
    return .None;
}

/// Retained-tree helper: whether a display establishes an independent child normalization stream
/// (1:1 port of `has_independent_child_stream` in builder/retained.rs).
pub fn hasIndependentChildStream(display: LayoutDisplay): bool {
    return display == .Block
        || display == .FlowRoot
        || display == .InlineBlock
        || display == .Flex
        || display == .InlineFlex
        || display == .Grid
        || display == .InlineGrid
        || display == .TableCell
        || display == .TableCaption
        || display == .ListItem;
}

/// Retained-tree helper: whether a constructed box is eligible for incremental style refresh
/// without full box-tree rebuild (1:1 port of `can_refresh_box` in builder/retained.rs).
pub fn canRetainBox(box_node: *const BoxNode): bool {
    if (box_node.is_anonymous || box_node.dom_node == NULL_NODE) {
        return false;
    }
    if (box_node.kind == .ListMarker || box_node.kind == .GeneratedContent) {
        return false;
    }
    return box_node.style.display != .None && box_node.style.display != .Contents;
}

// ============================================================================
// Internal Builder Helpers
// ============================================================================

fn bb_parseIntAttr(s: []const u8): i32? {
    if (s.len == 0) {
        return null;
    }
    let i: usize = 0;
    while (i < s.len && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) : (i += 1) {}
    if (i >= s.len) {
        return null;
    }
    let neg: bool = false;
    if (s[i] == '-') {
        neg = true;
        i += 1;
    } else if (s[i] == '+') {
        i += 1;
    }
    if (i >= s.len || s[i] < '0' || s[i] > '9') {
        return null;
    }
    let acc: i64 = 0;
    while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
        acc = acc * 10 + @as(i64, s[i] - '0');
        if (acc > 2147483647) {
            acc = 2147483647;
            break;
        }
    }
    const val: i32 = @intCast(acc);
    return if (neg) -val else val;
}

fn bb_getComputedValues(styles: []const stylo.ComputedValues, dom_node: u32): *const stylo.ComputedValues {
    const idx: usize = @as(usize, dom_node);
    if (idx < styles.len) {
        return &styles[idx];
    }
    return &default_initial_cv;
}

fn bb_anonymousTableStyle(parent: *const stylo.ComputedValues, display: LayoutDisplay): ResolvedLayoutStyle {
    let inherited = stylo.ComputedValues.inheritFrom(parent);
    switch (display) {
        .Table, .InlineTable => inherited.box.display = .Table,
        .TableRow => inherited.box.display = .TableRow,
        .TableCell => inherited.box.display = .TableCell,
        else => inherited.box.display = .Block,
    }
    let resolved = resolveLayoutStyle(&inherited);
    resolved.display = display;
    resolved.taffy_style.display = toTaffyDisplay(display);
    return resolved;
}

fn bb_isWhitespaceOnlyTextBox(tree: *const BoxTree, box_id: u32): bool {
    if (!tree.isValid(box_id)) {
        return false;
    }
    const b = &tree.nodes.items[@as(usize, box_id)];
    if (b.kind != .Text) {
        return false;
    }
    return isAsciiWhitespaceOnly(b.text_slice);
}

fn bb_isIgnorableWhitespaceBox(tree: *const BoxTree, box_id: u32, is_flex_or_grid: bool): bool {
    if (!tree.isValid(box_id)) {
        return false;
    }
    const b = &tree.nodes.items[@as(usize, box_id)];
    if (b.kind != .Text) {
        return false;
    }
    return textIsIgnorableInAnonymousRun(
        b.text_slice,
        b.style.parley_style.white_space_collapse,
        is_flex_or_grid,
    );
}

fn bb_isMeaningfulInlineInFlow(tree: *const BoxTree, box_id: u32): bool {
    if (!tree.isValid(box_id)) {
        return false;
    }
    const b = &tree.nodes.items[@as(usize, box_id)];
    if (!b.isInlineInFlow()) {
        return false;
    }
    return !bb_isIgnorableWhitespaceBox(tree, box_id, false);
}

fn bb_isBlockInFlow(tree: *const BoxTree, box_id: u32): bool {
    if (!tree.isValid(box_id)) {
        return false;
    }
    return tree.nodes.items[@as(usize, box_id)].isBlockInFlow();
}

fn bb_isInlineInFlow(tree: *const BoxTree, box_id: u32): bool {
    if (!tree.isValid(box_id)) {
        return false;
    }
    return tree.nodes.items[@as(usize, box_id)].isInlineInFlow();
}

fn bb_tableRoleOf(tree: *const BoxTree, box_id: u32): TableRole {
    if (!tree.isValid(box_id)) {
        return .None;
    }
    const b = &tree.nodes.items[@as(usize, box_id)];
    switch (b.kind) {
        .Table => return .Root,
        .TableRowGroup => return .RowGroup,
        .TableRow => return .Row,
        .TableCell => return .Cell,
        .TableCaption => return .Caption,
        .Replaced => return .None,
        else => return TableRole.fromDisplay(b.style.display),
    }
}

// ============================================================================
// Core Box Builder Context & Normalization Passes
// ============================================================================

struct ListCounter {
    value: i32 = 0,
}

struct BoxBuilderCtx {
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const stylo.ComputedValues,
    table_caption_flags: []const bool = [],
    replaced_content_flags: []const bool = [],
    table_row_group_flags: []const u8 = [],
    list_item_flags: []const bool = [],
    marker_texts: []const []const u8 = [],
    marker_font_sizes: []const f32 = [],
    tree: BoxTree,

    fn flushInlineRun(
        *_,
        owner_dom: u32,
        parent_cv: *const stylo.ComputedValues,
        reason: AnonymousReason,
        is_flex_or_grid: bool,
        output: *ManagedVec<u32>,
        run: *ManagedVec<u32>,
    )! {
        if (run.items.len == 0) {
            return;
        }
        let all_ignorable: bool = true;
        let i: usize = 0;
        while (i < run.items.len) : (i += 1) {
            if (!bb_isIgnorableWhitespaceBox(&_.tree, run.items[i], is_flex_or_grid)) {
                all_ignorable = false;
                break;
            }
        }
        if (all_ignorable) {
            run.clear();
            return;
        }

        const anon_style = anonymousBlockStyle(parent_cv);
        const anon_id = _.tree.allocNode(BoxNode{
            dom_node: NULL_NODE,
            kind: .AnonymousBlock,
            style: anon_style,
            is_anonymous: true,
            establishes_ifc: true,
            owner_dom_node: owner_dom,
            anonymous_reason: reason,
            formatting_context: .Inline,
        })?;
        _.tree.attachChildrenSlice(anon_id, run.items);
        run.clear();
        output.push(anon_id)?;
    }

    /// CSS 2.1 section 9.2.1.1: mixed block/inline child normalization.
    /// - All inline-level children -> mark `parent_box` with `establishes_ifc = true`.
    /// - Mixed block + inline children -> wrap contiguous inline runs in `AnonymousBlock`.
    /// - Pure block children -> drop collapsible whitespace text boxes.
    fn normalizeMixedBlockContainer(
        *_,
        parent_box: u32,
        owner_dom: u32,
        parent_cv: *const stylo.ComputedValues,
        parent_display: LayoutDisplay,
        children: []const u32,
    )! {
        let has_inline: bool = false;
        let has_block: bool = false;
        let i: usize = 0;
        while (i < children.len) : (i += 1) {
            const cid = children[i];
            if (bb_isMeaningfulInlineInFlow(&_.tree, cid)) {
                has_inline = true;
            }
            if (bb_isBlockInFlow(&_.tree, cid)) {
                has_block = true;
            }
        }

        if (!has_block) {
            if (has_inline) {
                const is_inline_flow = parent_display.isInlineFlow();
                const ws = parent_cv.inherited_text.white_space;
                const preserves_newlines = (ws == .Pre || ws == .PreWrap || ws == .PreLine);
                if (!is_inline_flow && preserves_newlines && children.len > 1) {
                    let has_newline_break: bool = false;
                    let nbi: usize = 0;
                    while (nbi + 1 < children.len) : (nbi += 1) {
                        const nbc = children[nbi];
                        if (_.tree.isValid(nbc)) {
                            const nb_node = &_.tree.nodes.items[@as(usize, nbc)];
                            if (nb_node.kind == .Text && nb_node.text_slice.len > 0 && nb_node.text_slice[nb_node.text_slice.len - 1] == '\n') {
                                has_newline_break = true;
                                break;
                            }
                        }
                    }
                    if (has_newline_break) {
                        let line_blocks = ManagedVec<u32>.init(_.allocator);
                        let line_run = ManagedVec<u32>.init(_.allocator);
                        let li: usize = 0;
                        while (li < children.len) : (li += 1) {
                            const lcid = children[li];
                            line_run.push(lcid)?;
                            if (li + 1 < children.len && _.tree.isValid(lcid)) {
                                if (*tb := _.tree.getBoxMut(lcid)) {
                                    if (tb.kind == .Text && tb.text_slice.len > 0 && tb.text_slice[tb.text_slice.len - 1] == '\n') {
                                        if (tb.text_slice.len > 1) {
                                            tb.text_slice = tb.text_slice[0 .. tb.text_slice.len - 1];
                                            if (tb.text_slice.len > 1 && tb.text_slice[tb.text_slice.len - 1] == '\r') {
                                                tb.text_slice = tb.text_slice[0 .. tb.text_slice.len - 1];
                                            }
                                        } else {
                                            tb.text_slice = " ";
                                        }
                                        _.flushInlineRun(owner_dom, parent_cv, .MixedFlowInlineRun, false, &line_blocks, &line_run)?;
                                    }
                                }
                            }
                        }
                        _.flushInlineRun(owner_dom, parent_cv, .MixedFlowInlineRun, false, &line_blocks, &line_run)?;
                        _.tree.attachChildrenSlice(parent_box, line_blocks.items);
                        if (*p := _.tree.getBoxMut(parent_box)) {
                            p.establishes_ifc = false;
                            p.formatting_context = .Block;
                        }
                        return;
                    }
                }
                _.tree.attachChildrenSlice(parent_box, children);
                if (*p := _.tree.getBoxMut(parent_box)) {
                    p.establishes_ifc = !is_inline_flow;
                    p.formatting_context = if (is_inline_flow) .None else .Inline;
                }
                return;
            }
            // No block and no meaningful inline children: drop ignorable whitespace
            // unless inside an inline element (which preserves non-empty spaces).
            const preserve_ws: bool = parent_display.isInlineFlow();
            let filtered = ManagedVec<u32>.init(_.allocator);
            i = 0;
            while (i < children.len) : (i += 1) {
                const cid = children[i];
                if (!bb_isIgnorableWhitespaceBox(&_.tree, cid, false)) {
                    filtered.push(cid)?;
                } else if (preserve_ws && _.tree.isValid(cid) && _.tree.nodes.items[@as(usize, cid)].text_slice.len > 0) {
                    filtered.push(cid)?;
                }
            }
            _.tree.attachChildrenSlice(parent_box, filtered.items);
            if (p := _.tree.getBoxMut(parent_box)) {
                p.establishes_ifc = false;
                p.formatting_context = computeFormattingContext(p);
            }
            return;
        }

        if (parent_display.isInlineFlow()) {
            _.tree.attachChildrenSlice(parent_box, children);
            if (*p := _.tree.getBoxMut(parent_box)) {
                p.establishes_ifc = false;
                p.formatting_context = .None;
            }
            return;
        }

        if (!has_inline) {
            let filtered = ManagedVec<u32>.init(_.allocator);
            i = 0;
            while (i < children.len) : (i += 1) {
                const cid = children[i];
                if (!bb_isIgnorableWhitespaceBox(&_.tree, cid, false)) {
                    filtered.push(cid)?;
                }
            }
            _.tree.attachChildrenSlice(parent_box, filtered.items);
            if (*p := _.tree.getBoxMut(parent_box)) {
                p.establishes_ifc = false;
                p.formatting_context = .Block;
            }
            return;
        }

        // Mixed block + inline children: wrap contiguous inline runs in AnonymousBlock.
        let output = ManagedVec<u32>.init(_.allocator);
        let inline_run = ManagedVec<u32>.init(_.allocator);

        i = 0;
        while (i < children.len) : (i += 1) {
            const cid = children[i];
            if (bb_isBlockInFlow(&_.tree, cid)) {
                _.flushInlineRun(owner_dom, parent_cv, .MixedFlowInlineRun, false, &output, &inline_run)?;
                output.push(cid)?;
            } else if (bb_isInlineInFlow(&_.tree, cid)) {
                inline_run.push(cid)?;
            } else {
                // Out-of-flow children terminate the current anonymous inline run.
                _.flushInlineRun(owner_dom, parent_cv, .MixedFlowInlineRun, false, &output, &inline_run)?;
                output.push(cid)?;
            }
        }
        _.flushInlineRun(owner_dom, parent_cv, .MixedFlowInlineRun, false, &output, &inline_run)?;

        _.tree.attachChildrenSlice(parent_box, output.items);
        if (*p := _.tree.getBoxMut(parent_box)) {
            p.establishes_ifc = false;
            p.formatting_context = .Block;
        }
    }

    /// CSS Flexbox section 4 / CSS Grid section 4: item normalization.
    /// - Skips whitespace-only direct text nodes.
    /// - Wraps contiguous non-empty direct text runs in `AnonymousBlock` (flex/grid item).
    /// - Blockifies in-flow inline-level item children.
    fn normalizeFlexOrGridChildren(
        *_,
        parent_box: u32,
        owner_dom: u32,
        parent_cv: *const stylo.ComputedValues,
        is_flex: bool,
        children: []const u32,
    )! {
        const reason: AnonymousReason = if (is_flex) .FlexTextRun else .GridTextRun;
        let output = ManagedVec<u32>.init(_.allocator);
        let text_run = ManagedVec<u32>.init(_.allocator);

        let i: usize = 0;
        while (i < children.len) : (i += 1) {
            const cid = children[i];
            if (_.tree.isValid(cid) && _.tree.nodes.items[@as(usize, cid)].kind.isText()) {
                text_run.push(cid)?;
                continue;
            }
            _.flushInlineRun(owner_dom, parent_cv, reason, true, &output, &text_run)?;
            let was_inline_flow: bool = false;
            let first_child_id: u32 = NULL_BOX_ID;
            let already_ifc: bool = false;
            if (*child_box := _.tree.getBoxMut(cid)) {
                if (!child_box.style.out_of_flow && child_box.style.display.isInlineLevel()) {
                    was_inline_flow = child_box.style.display.isInlineFlow();
                    first_child_id = child_box.first_child;
                    already_ifc = child_box.establishes_ifc;
                    child_box.style.display = .Block;
                    child_box.style.taffy_style.display = .Block;
                }
            }
            if (was_inline_flow && first_child_id != NULL_BOX_ID && !already_ifc) {
                let has_inl: bool = false;
                let has_blk: bool = false;
                let gc = first_child_id;
                while (gc != NULL_BOX_ID && _.tree.isValid(gc)) {
                    if (bb_isMeaningfulInlineInFlow(&_.tree, gc)) {
                        has_inl = true;
                    }
                    if (bb_isBlockInFlow(&_.tree, gc)) {
                        has_blk = true;
                    }
                    gc = _.tree.nodes.items[@as(usize, gc)].next_sibling;
                }
                if (has_inl && !has_blk) {
                    if (*cb := _.tree.getBoxMut(cid)) {
                        cb.establishes_ifc = true;
                        cb.formatting_context = .Inline;
                    }
                }
            }
            output.push(cid)?;
        }
        _.flushInlineRun(owner_dom, parent_cv, reason, true, &output, &text_run)?;

        _.tree.attachChildrenSlice(parent_box, output.items);
        if (*p := _.tree.getBoxMut(parent_box)) {
            p.establishes_ifc = false;
            p.formatting_context = if (is_flex) .Flex else .Grid;
        }
    }

    /// Builds an anonymous table wrapper box (`Table`, `TableRow`, or `TableCell`) and
    /// recursively normalizes its children.
    fn buildAnonymousTableBox(
        *_,
        owner_dom: u32,
        parent_cv: *const stylo.ComputedValues,
        display: LayoutDisplay,
        children: []const u32,
    ): u32! {
        let kind: BoxKind = .Table;
        let reason: AnonymousReason = .MissingTableParent;
        let fc: FormattingContextKind = .Table;
        switch (display) {
            .Table, .InlineTable => {
                kind = .Table;
                reason = .MissingTableParent;
                fc = .Table;
            },
            .TableRowGroup, .TableHeaderGroup, .TableFooterGroup => {
                kind = .TableRowGroup;
                reason = .MissingTableRowGroup;
                fc = .Table;
            },
            .TableRow => {
                kind = .TableRow;
                reason = .MissingTableRow;
                fc = .Table;
            },
            .TableCell => {
                kind = .TableCell;
                reason = .MissingTableCell;
                fc = .Block;
            },
            else => {
                kind = .TableCell;
                reason = .MissingTableCell;
                fc = .Block;
            },
        }
        const anon_style = bb_anonymousTableStyle(parent_cv, display);
        const box_id = _.tree.allocNode(BoxNode{
            dom_node: NULL_NODE,
            kind: kind,
            style: anon_style,
            is_anonymous: true,
            owner_dom_node: owner_dom,
            anonymous_reason: reason,
            formatting_context: fc,
        })?;
        if (kind == .TableCell) {
            // CSS 2.1 §17.2.1: orphaned internal table boxes (e.g. table-row /
            // table-row-group) wrapped inside an anonymous table-cell still need
            // an anonymous table parent before mixed block/inline normalization.
            let repaired = ManagedVec<u32>.init(_.allocator);
            _.normalizeMissingTableParents(owner_dom, parent_cv, .TableCell, children, &repaired)?;
            _.normalizeMixedBlockContainer(box_id, owner_dom, parent_cv, .TableCell, repaired.items)?;
        } else {
            _.normalizeTableChildren(box_id, owner_dom, parent_cv, kind, children)?;
        }
        return box_id;
    }

    /// CSS 2.1 section 17.2.1: anonymous table box normalization for `Table`, `TableRowGroup`, and `TableRow`.
    /// - `Table`: wraps bare `TableCell` (or non-table children) into anonymous `TableRow`.
    /// - `TableRowGroup`: wraps non-`TableRow` children into anonymous `TableRow`.
    /// - `TableRow`: wraps non-`TableCell` children into anonymous `TableCell`.
    fn normalizeTableChildren(
        *_,
        parent_box: u32,
        owner_dom: u32,
        parent_cv: *const stylo.ComputedValues,
        parent_kind: BoxKind,
        children: []const u32,
    )! {
        let wrapper_display: LayoutDisplay = .TableRow;
        if (parent_kind == .TableRow) {
            wrapper_display = .TableCell;
        }

        let output = ManagedVec<u32>.init(_.allocator);

        let i: usize = 0;
        while (i < children.len) {
            const cid = children[i];
            const role = bb_tableRoleOf(&_.tree, cid);
            let fits: bool = false;
            if (parent_kind == .Table) {
                fits = role.isDirectTableChild();
            } else if (parent_kind == .TableRowGroup) {
                fits = role == .Row;
            } else if (parent_kind == .TableRow) {
                fits = role == .Cell;
            }

            if (fits) {
                output.push(cid)?;
                i += 1;
                continue;
            }

            // CSS 2.1 §17.2.1: Collect the full contiguous run of non-fitting children
            // (including leading/interior/trailing ASCII whitespace text boxes).
            // If the run contains no non-whitespace box, discard the entire run even
            // under `white-space: pre`; otherwise preserve non-ignorable whitespace
            // (e.g. `pre`) and interior collapsible whitespace inside an anonymous cell.
            let run = ManagedVec<u32>.init(_.allocator);
            let has_non_ws: bool = false;

            while (i < children.len) {
                const cand = children[i];
                const cand_role = bb_tableRoleOf(&_.tree, cand);
                let cand_fits: bool = false;
                if (parent_kind == .Table) {
                    cand_fits = cand_role.isDirectTableChild();
                } else if (parent_kind == .TableRowGroup) {
                    cand_fits = cand_role == .Row;
                } else if (parent_kind == .TableRow) {
                    cand_fits = cand_role == .Cell;
                }
                if (cand_fits) {
                    break;
                }
                if (!bb_isWhitespaceOnlyTextBox(&_.tree, cand)) {
                    has_non_ws = true;
                }
                run.push(cand)?;
                i += 1;
            }

            if (!has_non_ws) {
                continue;
            }

            let trimmed = ManagedVec<u32>.init(_.allocator);

            let start: usize = 0;
            let end: usize = run.items.len;
            while (start < end && bb_isIgnorableWhitespaceBox(&_.tree, run.items[start], false)) {
                start += 1;
            }
            while (end > start && bb_isIgnorableWhitespaceBox(&_.tree, run.items[end - 1], false)) {
                end -= 1;
            }

            let ri: usize = start;
            while (ri < end) : (ri += 1) {
                const rcid = run.items[ri];
                if (wrapper_display != .TableCell && bb_isIgnorableWhitespaceBox(&_.tree, rcid, false)) {
                    continue;
                }
                trimmed.push(rcid)?;
            }

            if (trimmed.items.len == 0) {
                continue;
            }

            const anon_id = _.buildAnonymousTableBox(owner_dom, parent_cv, wrapper_display, trimmed.items)?;
            output.push(anon_id)?;
        }

        _.tree.attachChildrenSlice(parent_box, output.items);
        if (*p := _.tree.getBoxMut(parent_box)) {
            p.establishes_ifc = false;
            p.formatting_context = .Table;
        }
    }

    /// Wraps orphaned table parts (`TableRowGroup`, `TableRow`, `TableCell`, `TableCaption`)
    /// appearing under a non-table parent inside an anonymous `Table` box.
    fn normalizeMissingTableParents(
        *_,
        owner_dom: u32,
        parent_cv: *const stylo.ComputedValues,
        parent_display: LayoutDisplay,
        children: []const u32,
        out: *ManagedVec<u32>,
    )! {
        const table_display: LayoutDisplay = if (parent_display.isInlineFlow() || parent_display == .InlineListItem) .InlineTable else .Table;
        let i: usize = 0;
        while (i < children.len) {
            const cid = children[i];
            i += 1;
            if (!bb_tableRoleOf(&_.tree, cid).requiresParent()) {
                out.push(cid)?;
                continue;
            }

            let run = ManagedVec<u32>.init(_.allocator);
            run.push(cid)?;

            let scan: usize = i;
            while (scan < children.len) : (scan += 1) {
                const cand = children[scan];
                if (bb_isIgnorableWhitespaceBox(&_.tree, cand, false)) {
                    continue;
                }
                if (!bb_tableRoleOf(&_.tree, cand).requiresParent()) {
                    break;
                }
                run.push(cand)?;
                i = scan + 1;
            }

            const anon_table = _.buildAnonymousTableBox(owner_dom, parent_cv, table_display, run.items)?;
            out.push(anon_table)?;
        }
    }

    /// Attaches and normalizes `children` onto `parent_box` according to its CSS formatting context.
    fn attachAndNormalizeChildren(
        *_,
        parent_box: u32,
        owner_dom: u32,
        parent_cv: *const stylo.ComputedValues,
        parent_kind: BoxKind,
        parent_display: LayoutDisplay,
        children: []const u32,
    )! {
        if (parent_kind.isTableStructural()) {
            _.normalizeTableChildren(parent_box, owner_dom, parent_cv, parent_kind, children)?;
            return;
        }

        // First wrap any orphaned table-internal children into anonymous Table boxes.
        let repaired = ManagedVec<u32>.init(_.allocator);
        _.normalizeMissingTableParents(owner_dom, parent_cv, parent_display, children, &repaired)?;

        if (parent_display.isFlexContainer()) {
            _.normalizeFlexOrGridChildren(parent_box, owner_dom, parent_cv, true, repaired.items)?;
            return;
        }
        if (parent_display.isGridContainer()) {
            _.normalizeFlexOrGridChildren(parent_box, owner_dom, parent_cv, false, repaired.items)?;
            return;
        }
        _.normalizeMixedBlockContainer(parent_box, owner_dom, parent_cv, parent_display, repaired.items)?;
    }

    /// Recursively collects normalized child box IDs for `dom_node`, flattening `display: contents`
    /// and maintaining ordered list item indices.
    fn findEnclosingShadowHost(node_id: u32): u32 {
        let cur = _.doc.nodes.items[@as(usize, node_id)].parent;
        let guard: usize = 0;
        while (cur != NULL_NODE && @as(usize, cur) < _.doc.nodes.items.len && guard < 128) : (guard += 1) {
            const n = &_.doc.nodes.items[@as(usize, cur)];
            if (n.node_type == .Document && std.mem.eql(u8, n.tag_name, "#shadow-root")) {
                return n.parent;
            }
            cur = n.parent;
        }
        return NULL_NODE;
    }

    fn buildSlotNodes(
        *_,
        slot_dom: u32,
        parent_cv: *const stylo.ComputedValues,
        list_counter: *ListCounter,
        depth: u32,
        out: *ManagedVec<u32>,
    )! {
        if (depth >= MAX_BOX_TREE_DEPTH || slot_dom == NULL_NODE || @as(usize, slot_dom) >= _.doc.nodes.items.len) {
            return;
        }
        const slot_node = &_.doc.nodes.items[@as(usize, slot_dom)];
        const host_id = _.findEnclosingShadowHost(slot_dom);
        let is_manual_slot = false;
        if (host_id != NULL_NODE && @as(usize, host_id) < _.doc.nodes.items.len) {
            const sr_id = _.doc.nodes.items[@as(usize, host_id)].shadow_root;
            if (sr_id != NULL_NODE && @as(usize, sr_id) < _.doc.nodes.items.len) {
                is_manual_slot = _.doc.nodes.items[@as(usize, sr_id)].manual_slot_assignment;
            }
        }
        let matched: usize = 0;
        if (host_id != NULL_NODE && @as(usize, host_id) < _.doc.nodes.items.len) {
            if (is_manual_slot) {
                let mi: usize = 0;
                while (mi < _.doc.manual_slot_order.items.len) : (mi += 1) {
                    const entry = _.doc.manual_slot_order.items[mi];
                    if (entry.slot_id != slot_dom) continue;
                    const lc = entry.node_id;
                    if (lc == NULL_NODE || @as(usize, lc) >= _.doc.nodes.items.len) continue;
                    const lnode = &_.doc.nodes.items[@as(usize, lc)];
                    if (lnode.parent != host_id || lnode.manual_slot != slot_dom) continue;
                    if (lnode.node_type == .Element && lnode.hasTag("slot")) {
                        _.buildSlotNodes(lc, parent_cv, list_counter, depth + 1, out)?;
                    } else {
                        _.buildDomNode(lc, parent_cv, list_counter, depth + 1, out)?;
                    }
                    matched += 1;
                }
            } else {
                const slot_name = slot_node.getAttribute("name") ?? "";
                let lc = _.doc.nodes.items[@as(usize, host_id)].first_child;
                while (lc != NULL_NODE && @as(usize, lc) < _.doc.nodes.items.len) {
                    const lnode = &_.doc.nodes.items[@as(usize, lc)];
                    const next_lc = lnode.next_sibling;
                    let matches = false;
                    if (lnode.node_type == .Element) {
                        const target_slot = lnode.getAttribute("slot") ?? "";
                        matches = std.mem.eql(u8, target_slot, slot_name);
                    } else if (lnode.node_type == .Text) {
                        matches = (slot_name.len == 0);
                    }
                    if (matches) {
                        if (lnode.node_type == .Element && lnode.hasTag("slot")) {
                            _.buildSlotNodes(lc, parent_cv, list_counter, depth + 1, out)?;
                        } else {
                            _.buildDomNode(lc, parent_cv, list_counter, depth + 1, out)?;
                        }
                        matched += 1;
                    }
                    lc = next_lc;
                }
            }
        }
        if (matched == 0) {
            let fc = slot_node.first_child;
            while (fc != NULL_NODE && @as(usize, fc) < _.doc.nodes.items.len) {
                const fnode = &_.doc.nodes.items[@as(usize, fc)];
                const next_fc = fnode.next_sibling;
                if (fnode.node_type == .Element && fnode.hasTag("slot")) {
                    _.buildSlotNodes(fc, parent_cv, list_counter, depth + 1, out)?;
                } else {
                    _.buildDomNode(fc, parent_cv, list_counter, depth + 1, out)?;
                }
                fc = next_fc;
            }
        }
    }

    fn collectChildBoxes(
        *_,
        parent_dom: u32,
        parent_cv: *const stylo.ComputedValues,
        list_counter: *ListCounter,
        depth: u32,
        out: *ManagedVec<u32>,
    )! {
        if (depth >= MAX_BOX_TREE_DEPTH) {
            return;
        }
        const p_idx: usize = @as(usize, parent_dom);
        if (parent_dom == NULL_NODE || p_idx >= _.doc.nodes.items.len) {
            return;
        }
        let eff_parent = parent_dom;
        const sr = _.doc.nodes.items[p_idx].shadow_root;
        if (sr != NULL_NODE && @as(usize, sr) < _.doc.nodes.items.len) {
            eff_parent = sr;
        }
        let child_dom: u32 = _.doc.nodes.items[@as(usize, eff_parent)].first_child;
        while (child_dom != NULL_NODE) {
            const c_idx: usize = @as(usize, child_dom);
            if (c_idx >= _.doc.nodes.items.len) {
                break;
            }
            const c_node = &_.doc.nodes.items[c_idx];
            const next_dom: u32 = c_node.next_sibling;
            if (c_node.node_type == .Element && c_node.hasTag("slot")) {
                _.buildSlotNodes(child_dom, parent_cv, list_counter, depth + 1, out)?;
            } else {
                _.buildDomNode(child_dom, parent_cv, list_counter, depth + 1, out)?;
            }
            child_dom = next_dom;
        }
    }

    /// Builds 0, 1, or N (for `display: contents`) boxes for a single DOM node and appends them to `out`.
    fn buildDomNode(
        *_,
        dom_node: u32,
        parent_cv: *const stylo.ComputedValues,
        list_counter: *ListCounter,
        depth: u32,
        out: *ManagedVec<u32>,
    )! {
        if (depth >= MAX_BOX_TREE_DEPTH) {
            return;
        }
        const idx: usize = @as(usize, dom_node);
        if (dom_node == NULL_NODE || idx >= _.doc.nodes.items.len) {
            return;
        }
        const node_data = &_.doc.nodes.items[idx];

        switch (node_data.node_type) {
            .Comment, .ProcessingInstruction, .Document, .DocumentFragment => {
                return;
            },
            .Text => {
                if (node_data.text_content.len == 0) {
                    return;
                }
                const text_style = anonymousInlineStyle(parent_cv);
                const text_box_id = _.tree.allocNode(BoxNode{
                    dom_node: dom_node,
                    kind: .Text,
                    style: text_style,
                    text_slice: node_data.text_content,
                    is_anonymous: false,
                    establishes_ifc: false,
                    owner_dom_node: dom_node,
                    formatting_context: .None,
                })?;
                _.tree.mapDomToBox(dom_node, text_box_id)?;
                out.push(text_box_id)?;
                return;
            },
            .Element => {},
        }

        // 1. Skip non-rendered metadata/script elements, hidden inputs, and display:none.
        const is_open_datalist = std.ascii.eqlIgnoreCase(node_data.tag_name, "datalist") && node_data.popover_open;
        if ((node_data.is_display_none || isNonRenderedTag(node_data.tag_name) || isHiddenInput(node_data)) && !is_open_datalist) {
            return;
        }

        const cv = bb_getComputedValues(_.styles, dom_node);
        let resolved_style = resolveLayoutStyle(cv);
        const dom_idx: usize = @as(usize, dom_node);
        if (dom_idx < _.table_caption_flags.len && _.table_caption_flags[dom_idx] && resolved_style.display == .Block) {
            resolved_style.display = .TableCaption;
            resolved_style.taffy_style.display = .TableCaption;
        }
        if (dom_idx < _.table_row_group_flags.len && _.table_row_group_flags[dom_idx] != 0 && resolved_style.display == .Contents) {
            const rg_kind = _.table_row_group_flags[dom_idx];
            if (rg_kind == 2) {
                resolved_style.display = .TableHeaderGroup;
                resolved_style.taffy_style.display = toTaffyDisplay(.TableHeaderGroup);
            } else if (rg_kind == 3) {
                resolved_style.display = .TableFooterGroup;
                resolved_style.taffy_style.display = toTaffyDisplay(.TableFooterGroup);
            } else {
                resolved_style.display = .TableRowGroup;
                resolved_style.taffy_style.display = toTaffyDisplay(.TableRowGroup);
            }
        }
        if (dom_idx < _.table_row_group_flags.len && _.table_row_group_flags[dom_idx] == 4 && resolved_style.display == .Table) {
            resolved_style.display = .InlineTable;
            resolved_style.taffy_style.display = toTaffyDisplay(.InlineTable);
        }

        if (is_open_datalist && resolved_style.display == .None) {
            resolved_style.display = .Block;
            resolved_style.taffy_style.display = toTaffyDisplay(.Block);
        }
        if (resolved_style.display == .None) {
            return;
        }

        // 2. Flatten `display: contents`: omit own box, promote children directly into parent.
        if (resolved_style.display == .Contents) {
            if (htmlDisplayContentsIsNone(node_data.tag_name)) {
                return;
            }
            // If `display: contents` element has explicit `content: "..."`, emit generated box.
            if (cv.generated.content_kind == .String && cv.generated.content_len > 0) {
                const gen_slice = cv.generated.content_buf[0..@as(usize, cv.generated.content_len)];
                const gen_id = _.tree.allocNode(BoxNode{
                    dom_node: NULL_NODE,
                    kind: .GeneratedContent,
                    style: anonymousInlineStyle(cv),
                    text_slice: gen_slice,
                    is_anonymous: true,
                    owner_dom_node: dom_node,
                    anonymous_reason: .GeneratedContent,
                })?;
                out.push(gen_id)?;
            }
            _.collectChildBoxes(dom_node, cv, list_counter, depth, out)?;
            return;
        }

        // 3. Allocate principal box for this element.
        let box_kind = classifyBoxKind(node_data.tag_name, resolved_style.display);
        if (box_kind == .Replaced && isFallbackObject(node_data)) {
            box_kind = if (resolved_style.display == .Inline) .Inline else .Block;
        }
        if (dom_idx < _.replaced_content_flags.len && _.replaced_content_flags[dom_idx]) {
            box_kind = .Replaced;
        }
        // CSS Display 3 §2.2 / CSS 2.1 §17.2.1: Replaced elements (e.g. <img>) cannot
        // act as internal table boxes (table-cell, table-row, etc.); treat as inline.
        if (box_kind == .Replaced && TableRole.fromDisplay(resolved_style.display).requiresParent()) {
            resolved_style.display = .Inline;
            resolved_style.taffy_style.display = toTaffyDisplay(.Inline);
        }
        let item_list_index: i32 = 0;
        const is_li = resolved_style.display.isListItem() || (dom_idx < _.list_item_flags.len && _.list_item_flags[dom_idx]);
        if (is_li) {
            if (val_str := node_data.getAttribute("value")) {
                if (parsed_val := bb_parseIntAttr(val_str)) {
                    list_counter.value = parsed_val;
                } else {
                    list_counter.value += 1;
                }
            } else {
                list_counter.value += 1;
            }
            item_list_index = list_counter.value;
        }

        const box_id = _.tree.allocNode(BoxNode{
            dom_node: dom_node,
            kind: box_kind,
            style: resolved_style,
            is_anonymous: false,
            establishes_ifc: false,
            list_index: item_list_index,
            tag_name: node_data.tag_name,
            owner_dom_node: dom_node,
            is_list_item: is_li,
        })?;
        _.tree.mapDomToBox(dom_node, box_id)?;

        // Replaced elements do not generate child layout boxes (except list markers when display: list-item).
        if (box_kind == .Replaced) {
            if (is_li && resolved_style.list_marker_type != .None) {
                const marker_id = _.allocListMarker(dom_node, cv, resolved_style, item_list_index)?;
                _.tree.appendChild(box_id, marker_id);
            }
            out.push(box_id)?;
            return;
        }

        // 4. Collect child stream: ListMarker -> GeneratedContent -> DOM children.
        let children = ManagedVec<u32>.init(_.allocator);

        if (is_li && resolved_style.list_marker_type != .None) {
            const marker_id = _.allocListMarker(dom_node, cv, resolved_style, item_list_index)?;
            children.push(marker_id)?;
        }

        if (cv.generated.content_kind == .String && cv.generated.content_len > 0) {
            const gen_slice = cv.generated.content_buf[0..@as(usize, cv.generated.content_len)];
            const gen_id = _.tree.allocNode(BoxNode{
                dom_node: NULL_NODE,
                kind: .GeneratedContent,
                style: anonymousInlineStyle(cv),
                text_slice: gen_slice,
                is_anonymous: true,
                owner_dom_node: dom_node,
                anonymous_reason: .GeneratedContent,
            })?;
            children.push(gen_id)?;
        }

        // Determine list counter for children: only list containers (`<ol>`, `<ul>`, `<menu>`) start a fresh counter.
        if (isListContainerTag(node_data.tag_name)) {
            let local_list_counter = ListCounter{ value: 0 };
            if (start_str := node_data.getAttribute("start")) {
                if (start_val := bb_parseIntAttr(start_str)) {
                    local_list_counter.value = start_val - 1;
                }
            }
            _.collectChildBoxes(dom_node, cv, &local_list_counter, depth, &children)?;
        } else {
            _.collectChildBoxes(dom_node, cv, list_counter, depth, &children)?;
        }

        // 5. Normalize and attach children according to container formatting context.
        _.attachAndNormalizeChildren(
            box_id,
            dom_node,
            cv,
            box_kind,
            resolved_style.display,
            children.items,
        )?;

        out.push(box_id)?;
    }

    fn allocListMarker(
        *_,
        dom_node: NodeId,
        cv: *const stylo.ComputedValues,
        resolved_style: ResolvedLayoutStyle,
        item_list_index: i32,
    ): u32! {
        const is_outside_marker = resolved_style.list_marker_position == .Outside && !resolved_style.display.isInlineFlow();
        let marker_style = anonymousInlineStyle(cv);
        marker_style.parley_style.white_space = .Pre;
        const dom_idx = @as(usize, dom_node);
        const marker_text: []const u8 = if (dom_idx < _.marker_texts.len) _.marker_texts[dom_idx] else "";
        if (!is_outside_marker && dom_idx < _.marker_font_sizes.len && _.marker_font_sizes[dom_idx] > 0.0) {
            const mfs = _.marker_font_sizes[dom_idx];
            marker_style.font_size = mfs;
            marker_style.parley_style.font_size = mfs;
            if (marker_style.parley_style.line_height_is_normal) {
                marker_style.line_height = mfs * 1.2;
                marker_style.parley_style.line_height_px = mfs * 1.2;
            }
        }
        if (is_outside_marker) {
            marker_style.out_of_flow = true;
            marker_style.position = .Absolute;
            marker_style.taffy_style.position = .Absolute;
        }
        return _.tree.allocNode(BoxNode{
            dom_node: NULL_NODE,
            kind: .ListMarker,
            style: marker_style,
            text_slice: marker_text,
            is_anonymous: true,
            list_index: item_list_index,
            owner_dom_node: dom_node,
            anonymous_reason: .GeneratedMarker,
            outside_list_marker: is_outside_marker,
        });
    }
}

// ============================================================================
// Public Entry Point
// ============================================================================

/// Builds a normalized Arena `BoxTree` from a DOM `Document` and its per-node `stylo.ComputedValues`.
/// Applies `display: none` pruning, `display: contents` flattening, Flex/Grid item text wrapping,
/// CSS 2.1 mixed block/inline anonymous block wrapping, CSS 2.1 table anonymous box repair,
/// list item markers/numbering, generated `content` boxes, and replaced element classification.
pub fn buildBoxTree(
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const stylo.ComputedValues,
): BoxTree! {
    return buildBoxTreeWithCaptionFlags(allocator, doc, styles, []);
}

pub fn buildBoxTreeWithCaptionFlags(
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const stylo.ComputedValues,
    table_caption_flags: []const bool,
): BoxTree! {
    return buildBoxTreeWithFlags(allocator, doc, styles, table_caption_flags, []);
}

pub fn buildBoxTreeWithFlags(
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const stylo.ComputedValues,
    table_caption_flags: []const bool,
    replaced_content_flags: []const bool,
): BoxTree! {
    return buildBoxTreeWithAllFlags(allocator, doc, styles, table_caption_flags, replaced_content_flags, []);
}

pub fn buildBoxTreeWithAllFlags(
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const stylo.ComputedValues,
    table_caption_flags: []const bool,
    replaced_content_flags: []const bool,
    table_row_group_flags: []const u8,
): BoxTree! {
    return buildBoxTreeWithAllFlagsAndListItems(
        allocator,
        doc,
        styles,
        table_caption_flags,
        replaced_content_flags,
        table_row_group_flags,
        [],
    );
}

pub fn buildBoxTreeWithAllFlagsAndListItems(
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const stylo.ComputedValues,
    table_caption_flags: []const bool,
    replaced_content_flags: []const bool,
    table_row_group_flags: []const u8,
    list_item_flags: []const bool,
): BoxTree! {
    return buildBoxTreeWithListMarkers(
        allocator,
        doc,
        styles,
        table_caption_flags,
        replaced_content_flags,
        table_row_group_flags,
        list_item_flags,
        [],
        [],
    );
}

pub fn buildBoxTreeWithListMarkers(
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const stylo.ComputedValues,
    table_caption_flags: []const bool,
    replaced_content_flags: []const bool,
    table_row_group_flags: []const u8,
    list_item_flags: []const bool,
    marker_texts: []const []const u8,
    marker_font_sizes: []const f32,
): BoxTree! {
    let ctx = BoxBuilderCtx{
        allocator: allocator,
        doc: doc,
        styles: styles,
        table_caption_flags: table_caption_flags,
        replaced_content_flags: replaced_content_flags,
        table_row_group_flags: table_row_group_flags,
        list_item_flags: list_item_flags,
        marker_texts: marker_texts,
        marker_font_sizes: marker_font_sizes,
        tree: BoxTree.init(allocator)?,
    };
    errdefer ctx.tree.deinit();

    const total_dom = doc.nodes.items.len;
    if (total_dom > 0) {
        ctx.tree.ensureDomMapLen(total_dom)?;
    }

    const root_dom = doc.root_element;
    if (root_dom == NULL_NODE || @as(usize, root_dom) >= total_dom) {
        return ctx.tree;
    }

    let root_list = ManagedVec<u32>.init(allocator);

    let root_list_counter = ListCounter{ value: 0 };
    const root_cv = bb_getComputedValues(styles, root_dom);
    ctx.buildDomNode(root_dom, root_cv, &root_list_counter, 0, &root_list)?;

    if (root_list.items.len == 1) {
        ctx.tree.root = root_list.items[0];
    } else if (root_list.items.len > 1) {
        // Root element had `display: contents` and produced multiple top-level boxes:
        // wrap in an anonymous root block carrier.
        const carrier_style = anonymousBlockStyle(root_cv);
        const carrier_id = ctx.tree.allocNode(BoxNode{
            dom_node: NULL_NODE,
            kind: .AnonymousBlock,
            style: carrier_style,
            is_anonymous: true,
            owner_dom_node: root_dom,
            anonymous_reason: .MixedFlowInlineRun,
            formatting_context: .Block,
        })?;
        ctx.attachAndNormalizeChildren(
            carrier_id,
            root_dom,
            root_cv,
            .AnonymousBlock,
            .Block,
            root_list.items,
        )?;
        ctx.tree.root = carrier_id;
    }

    return ctx.tree;
}
