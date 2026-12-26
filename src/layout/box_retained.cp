// Source: 1:1 port from _ref/moli/moli-layout/src/{source,normalize,normalize_source,builder,builder/retained}.rs | Synced: 2026-12-04
// Pure CP DOM-neutral layout source abstraction, source-contract validation, CSS 2.1 §9.2.1.1
// Block-in-Inline (IB-Split) anonymous block splitting engine, deterministic normalized tree
// projection, and incremental retained box-tree builder with subtree reuse.

import * as stylo from "cap:css/stylo";
import * as taffy from "taffy";
import { OwnedBytes, ManagedVec } from "cap:col";
import { Document, NodeData, NodeType, NodeId, NULL_NODE } from "../dom/dom.cp";
import {
    LayoutDisplay,
    LayoutPosition,
    ResolvedLayoutStyle,
    resolveLayoutStyle,
    anonymousBlockStyle,
    anonymousInlineStyle,
    classifyDisplay,
    classifyPosition,
} from "./style_bridge.cp";
import {
    BoxTree,
    BoxNode,
    BoxKind,
    AnonymousReason,
    FormattingContextKind,
    TableRole,
    NULL_BOX_ID,
    MAX_BOX_TREE_DEPTH,
    buildBoxTree,
    isNonRenderedTag,
    isReplacedTag,
    isFallbackObject,
    htmlDisplayContentsIsNone,
    isHiddenInput,
    isListContainerTag,
    isAsciiWhitespaceOnly,
    canRetainBox,
    hasIndependentChildStream,
} from "./box_builder.cp";

// ============================================================================
// Constants & Default Snapshots
// ============================================================================

/// Schema version for allocation-ID-free normalized box tree dumps (`normalize.rs`).
pub const NORMALIZED_BOX_TREE_SCHEMA_VERSION: u32 = 3;

/// Schema version for allocation-ID-free normalized source tree dumps (`normalize_source.rs`).
pub const NORMALIZED_SOURCE_TREE_SCHEMA_VERSION: u32 = 1;

/// Maximum depth enforced during source-tree validation and retained traversal.
pub const MAX_RETAINED_TRAVERSAL_DEPTH: u32 = MAX_BOX_TREE_DEPTH;

/// FNV-1a 64-bit offset basis used for deterministic structural and style hashing.
const FNV1A_64_OFFSET_BASIS: u64 = 14695981039346656037;

/// FNV-1a 64-bit prime multiplier.
const FNV1A_64_PRIME: u64 = 1099511628211;

/// Default initial computed values used as fallback when a DOM node index exceeds `styles.len`.
const BR_DEFAULT_INITIAL_CV: stylo.ComputedValues = stylo.ComputedValues.initial();

/// Canonical W3C HTML namespace URI (`source.rs`).
pub const HTML_NAMESPACE_URI: []const u8 = "http://www.w3.org/1999/xhtml";

/// Canonical W3C SVG namespace URI (`source.rs`).
pub const SVG_NAMESPACE_URI: []const u8 = "http://www.w3.org/2000/svg";

/// Canonical W3C MathML namespace URI (`source.rs`).
pub const MATHML_NAMESPACE_URI: []const u8 = "http://www.w3.org/1998/Math/MathML";

// ============================================================================
// Part 1: Core Source Abstraction Value Types (1:1 port of source.rs)
// ============================================================================

/// Source-node category needed by CSS box construction (`source.rs::LayoutSourceKind`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum SourceNodeKind: u8 {
    Document = 0,
    Element = 1,
    Text = 2,
    Comment = 3,
    Other = 4,

    fn debugName(): string {
        switch (_) {
            .Document => return "Document",
            .Element => return "Element",
            .Text => return "Text",
            .Comment => return "Comment",
            .Other => return "Other",
        }
    }

    fn isElement(): bool {
        return _ == .Element;
    }

    fn isText(): bool {
        return _ == .Text;
    }

    fn isRenderableCandidate(): bool {
        return _ == .Element || _ == .Text;
    }
}

/// Replaced-content family classified from HTML tag semantics (`source.rs::LayoutReplacedKind`).
/// Pixel resources are deliberately not part of this value type.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum ReplacedSourceKind: u8 {
    None = 0,
    Image = 1,
    Svg = 2,
    Canvas = 3,
    Video = 4,
    Iframe = 5,
    FormControl = 6,
    Hr = 7,
    Br = 8,
    Object = 9,

    fn debugName(): string {
        switch (_) {
            .None => return "none",
            .Image => return "image",
            .Svg => return "svg",
            .Canvas => return "canvas",
            .Video => return "video",
            .Iframe => return "iframe",
            .FormControl => return "form-control",
            .Hr => return "hr",
            .Br => return "br",
            .Object => return "object",
        }
    }

    fn isReplaced(): bool {
        return _ != .None;
    }

    /// Whether this replaced family consumes live decoded pixel imagery during paint.
    fn isLivePaintImage(): bool {
        return _ == .Image || _ == .Canvas || _ == .Video;
    }

    /// Whether CSS specifies a default object size (300x150) when intrinsic dimensions are absent.
    fn hasDefaultObjectSize(): bool {
        return _ == .Canvas || _ == .Video || _ == .Iframe || _ == .Object || _ == .Svg;
    }

    /// Returns the CSS default intrinsic width in px when applicable, or `0.0` otherwise.
    fn defaultObjectWidthPx(): f32 {
        switch (_) {
            .Canvas, .Video, .Iframe, .Object, .Svg => return 300.0,
            .FormControl => return 153.0,
            .Hr => return 0.0,
            .Br => return 0.0,
            .Image, .None => return 0.0,
        }
    }

    /// Returns the CSS default intrinsic height in px when applicable, or `0.0` otherwise.
    fn defaultObjectHeightPx(): f32 {
        switch (_) {
            .Canvas, .Video, .Iframe, .Object, .Svg => return 150.0,
            .FormControl => return 21.0,
            .Hr => return 2.0,
            .Br => return 0.0,
            .Image, .None => return 0.0,
        }
    }
}

/// Form-control role needed before control-specific box construction and sizing
/// (`source.rs::LayoutFormControlKind` + `LayoutInputControlKind`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum FormControlKind: u8 {
    None = 0,
    TextInput = 1,
    Checkbox = 2,
    Radio = 3,
    Button = 4,
    Submit = 5,
    Textarea = 6,
    Select = 7,
    Range = 8,
    Progress = 9,
    Meter = 10,
    Hidden = 11,

    fn debugName(): string {
        switch (_) {
            .None => return "none",
            .TextInput => return "form-input-text",
            .Checkbox => return "form-input-checkbox",
            .Radio => return "form-input-radio",
            .Button => return "form-button",
            .Submit => return "form-input-submit",
            .Textarea => return "form-textarea",
            .Select => return "form-select",
            .Range => return "form-input-range",
            .Progress => return "form-progress",
            .Meter => return "form-meter",
            .Hidden => return "form-input-hidden",
        }
    }

    fn isFormControl(): bool {
        return _ != .None;
    }

    fn isHidden(): bool {
        return _ == .Hidden;
    }

    fn isCheckable(): bool {
        return _ == .Checkbox || _ == .Radio;
    }

    fn isTextEditable(): bool {
        return _ == .TextInput || _ == .Textarea;
    }

    fn defaultWidthPx(): f32 {
        switch (_) {
            .Checkbox, .Radio => return 13.0,
            .Button, .Submit => return 60.0,
            .Textarea => return 180.0,
            .Select => return 120.0,
            .Range => return 129.0,
            .Progress => return 160.0,
            .Meter => return 80.0,
            .TextInput => return 153.0,
            .Hidden, .None => return 0.0,
        }
    }

    fn defaultHeightPx(): f32 {
        switch (_) {
            .Checkbox, .Radio => return 13.0,
            .Button, .Submit => return 21.0,
            .Textarea => return 38.0,
            .Select => return 21.0,
            .Range => return 16.0,
            .Progress => return 16.0,
            .Meter => return 16.0,
            .TextInput => return 21.0,
            .Hidden, .None => return 0.0,
        }
    }
}

/// Namespace family needed by box construction and diagnostics (`source.rs::LayoutNamespace`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum LayoutNamespaceKind: u8 {
    Html = 0,
    Svg = 1,
    MathMl = 2,
    Other = 3,

    static fn fromUri(uri: []const u8): LayoutNamespaceKind {
        if (uri.len == 0 || std.mem.eql(u8, uri, HTML_NAMESPACE_URI)) {
            return .Html;
        }
        if (std.mem.eql(u8, uri, SVG_NAMESPACE_URI)) {
            return .Svg;
        }
        if (std.mem.eql(u8, uri, MATHML_NAMESPACE_URI)) {
            return .MathMl;
        }
        return .Other;
    }

    fn debugName(): string {
        switch (_) {
            .Html => return "html",
            .Svg => return "svg",
            .MathMl => return "mathml",
            .Other => return "other",
        }
    }
}

/// Retention policy for source and generated children before further normalization
/// (`source.rs::ChildBoxPolicy`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum ChildBoxPolicy: u8 {
    None = 0,
    All = 1,
    ColumnsOnly = 2,

    fn debugName(): string {
        switch (_) {
            .None => return "none",
            .All => return "all",
            .ColumnsOnly => return "columns-only",
        }
    }
}

/// Pseudo-element origin participating in box construction (`source.rs::LayoutPseudo`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum LayoutPseudoKind: u8 {
    None = 0,
    Marker = 1,
    Before = 2,
    After = 3,

    fn label(): string {
        switch (_) {
            .None => return "",
            .Marker => return "::marker",
            .Before => return "::before",
            .After => return "::after",
        }
    }
}

/// HTML list-tree role used by marker construction (`source.rs::LayoutListRole`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum LayoutListRole: u8 {
    None = 0,
    Container = 1,
    Item = 2,

    fn debugName(): string {
        switch (_) {
            .None => return "none",
            .Container => return "list-container",
            .Item => return "list-item",
        }
    }
}

/// Normalized HTML `<input type="...">` state needed by control-specific construction and sizing
/// (`source.rs::LayoutInputControlKind`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum LayoutInputControlKind: u8 {
    Button = 0,
    Checkbox = 1,
    Color = 2,
    Date = 3,
    DateTimeLocal = 4,
    Email = 5,
    File = 6,
    Hidden = 7,
    Image = 8,
    Month = 9,
    Number = 10,
    Password = 11,
    Radio = 12,
    Range = 13,
    Reset = 14,
    Search = 15,
    Submit = 16,
    Telephone = 17,
    Text = 18,
    Time = 19,
    Url = 20,
    Week = 21,

    static fn fromTypeAttribute(raw: ([]const u8)?): LayoutInputControlKind {
        if (val := raw) {
            const trimmed = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trimmed, "button")) {
                return .Button;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "checkbox")) {
                return .Checkbox;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "color")) {
                return .Color;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "date")) {
                return .Date;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "datetime-local")) {
                return .DateTimeLocal;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "email")) {
                return .Email;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "file")) {
                return .File;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "hidden")) {
                return .Hidden;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "image")) {
                return .Image;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "month")) {
                return .Month;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "number")) {
                return .Number;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "password")) {
                return .Password;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "radio")) {
                return .Radio;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "range")) {
                return .Range;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "reset")) {
                return .Reset;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "search")) {
                return .Search;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "submit")) {
                return .Submit;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "tel")) {
                return .Telephone;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "time")) {
                return .Time;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "url")) {
                return .Url;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "week")) {
                return .Week;
            }
        }
        return .Text;
    }

    fn toFormControlKind(): FormControlKind {
        switch (_) {
            .Button, .Reset => return .Button,
            .Submit, .Image => return .Submit,
            .Checkbox => return .Checkbox,
            .Radio => return .Radio,
            .Range => return .Range,
            .Hidden => return .Hidden,
            else => return .TextInput,
        }
    }

    fn debugName(): string {
        switch (_) {
            .Button => return "form-input-button",
            .Checkbox => return "form-input-checkbox",
            .Color => return "form-input-color",
            .Date => return "form-input-date",
            .DateTimeLocal => return "form-input-datetime-local",
            .Email => return "form-input-email",
            .File => return "form-input-file",
            .Hidden => return "form-input-hidden",
            .Image => return "form-input-image",
            .Month => return "form-input-month",
            .Number => return "form-input-number",
            .Password => return "form-input-password",
            .Radio => return "form-input-radio",
            .Range => return "form-input-range",
            .Reset => return "form-input-reset",
            .Search => return "form-input-search",
            .Submit => return "form-input-submit",
            .Telephone => return "form-input-tel",
            .Text => return "form-input-text",
            .Time => return "form-input-time",
            .Url => return "form-input-url",
            .Week => return "form-input-week",
        }
    }
}

/// High-level HTML element category affecting box construction and child retention
/// (`source.rs::LayoutElementCategory`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum LayoutElementCategoryKind: u8 {
    Generic = 0,
    LineBreak = 1,
    Table = 2,
    List = 3,
    FormControl = 4,

    /// Computes the child-box retention policy for this element category (`source.rs L69-77`).
    fn childBoxPolicy(replaced: bool, display: LayoutDisplay): ChildBoxPolicy {
        if (display == .None || display == .TableColumn) {
            return .None;
        }
        if (display == .Contents) {
            return .All;
        }
        if (replaced || _ == .LineBreak) {
            return .None;
        }
        if (display == .TableColumnGroup) {
            return .ColumnsOnly;
        }
        return .All;
    }

    fn debugName(): string {
        switch (_) {
            .Generic => return "generic",
            .LineBreak => return "line-break",
            .Table => return "table",
            .List => return "list",
            .FormControl => return "form-control",
        }
    }
}

/// Typed HTML table inputs consumed by table construction and sizing (`source.rs::LayoutTableData`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct LayoutTableData {
    column_span: u16 = 1,
    row_span: u16 = 1,
    span: u16 = 1,

    static fn default(): LayoutTableData {
        return LayoutTableData{
            column_span: 1,
            row_span: 1,
            span: 1,
        };
    }
}

/// Typed HTML list inputs used to resolve marker counters (`source.rs::LayoutListData`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct LayoutListData {
    ordered: bool = false,
    start: i32? = null,
    reversed: bool = false,
    value: i32? = null,

    static fn default(): LayoutListData {
        return LayoutListData{
            ordered: false,
            start: null,
            reversed: false,
            value: null,
        };
    }
}

/// Document or form-control selection sampled in UTF-16 units (`source.rs::LayoutTextSelection`).
/// Equal endpoints represent a collapsed caret.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct LayoutTextSelection {
    start: usize = 0,
    end: usize = 0,

    static fn new(start: usize, end: usize): LayoutTextSelection {
        return LayoutTextSelection{ start: start, end: end };
    }

    fn isCaret(): bool {
        return _.start == _.end;
    }

    fn length(): usize {
        if (_.end >= _.start) {
            return _.end - _.start;
        }
        return _.start - _.end;
    }
}

/// Intrinsic attribute and content hints sampled once from a DOM element without keeping DOM borrows.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct SourceIntrinsicHints {
    attr_width: f32? = null,
    attr_height: f32? = null,
    natural_width: f32? = null,
    natural_height: f32? = null,
    colspan: u32 = 1,
    rowspan: u32 = 1,
    list_start: i32? = null,
    list_value: i32? = null,
    list_reversed: bool = false,

    static fn empty(): SourceIntrinsicHints {
        return SourceIntrinsicHints{
            attr_width: null,
            attr_height: null,
            natural_width: null,
            natural_height: null,
            colspan: 1,
            rowspan: 1,
            list_start: null,
            list_value: null,
            list_reversed: false,
        };
    }

    fn hasExplicitDimensions(): bool {
        return _.attr_width != null || _.attr_height != null;
    }

    fn hasNaturalDimensions(): bool {
        return _.natural_width != null || _.natural_height != null;
    }

    /// Computes intrinsic aspect ratio `width / height` if both positive dimensions are present.
    fn intrinsicAspectRatio(): f32? {
        if (nw := _.natural_width) {
            if (nh := _.natural_height) {
                if (nw > 0.0 && nh > 0.0 && std.math.isFinite(nw) && std.math.isFinite(nh)) {
                    return nw / nh;
                }
            }
        }
        if (aw := _.attr_width) {
            if (ah := _.attr_height) {
                if (aw > 0.0 && ah > 0.0 && std.math.isFinite(aw) && std.math.isFinite(ah)) {
                    return aw / ah;
                }
            }
        }
        return null;
    }
}

/// Immutable, pass-local snapshot of one source DOM node (`source.rs`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct SourceNodeSnapshot {
    dom_node: u32 = NULL_NODE,
    kind: SourceNodeKind = .Other,
    replaced_kind: ReplacedSourceKind = .None,
    form_kind: FormControlKind = .None,
    tag_name: []const u8 = "",
    text_slice: []const u8 = "",
    is_whitespace_only: bool = false,
    hints: SourceIntrinsicHints = SourceIntrinsicHints{},

    static fn empty(dom_node: u32): SourceNodeSnapshot {
        return SourceNodeSnapshot{
            dom_node: dom_node,
            kind: .Other,
            replaced_kind: .None,
            form_kind: .None,
            tag_name: "",
            text_slice: "",
            is_whitespace_only: false,
            hints: SourceIntrinsicHints.empty(),
        };
    }

    fn isReplaced(): bool {
        return _.replaced_kind.isReplaced();
    }

    fn isHiddenInput(): bool {
        return _.form_kind == .Hidden;
    }

    fn isLineBreak(): bool {
        return _.replaced_kind == .Br;
    }

    fn elementCategory(): LayoutElementCategoryKind {
        if (_.kind != .Element) {
            return .Generic;
        }
        if (_.replaced_kind == .Br) {
            return .LineBreak;
        }
        if (_.form_kind.isFormControl()) {
            return .FormControl;
        }
        if (br_isTableElementTag(_.tag_name)) {
            return .Table;
        }
        if (isListContainerTag(_.tag_name) || std.ascii.eqlIgnoreCase(_.tag_name, "li")) {
            return .List;
        }
        return .Generic;
    }

    fn childBoxPolicy(display: LayoutDisplay): ChildBoxPolicy {
        const cat = _.elementCategory();
        return cat.childBoxPolicy(_.isReplaced(), display);
    }

    fn displayContentsIsNone(): bool {
        return _.kind == .Element && htmlDisplayContentsIsNone(_.tag_name);
    }
}

/// Granular source change kind passed into retained incremental updates
/// (`builder/retained.rs::LayoutSourceChange`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum SourceChangeKind: u8 {
    Node = 0,
    ElementStyle = 1,
    Subtree = 2,
    Scroll = 3,

    fn debugName(): string {
        switch (_) {
            .Node => return "node",
            .ElementStyle => return "element-style",
            .Subtree => return "subtree",
            .Scroll => return "scroll",
        }
    }
}

/// One source change event targeting a DOM node for incremental retained refresh.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct LayoutSourceChange {
    kind: SourceChangeKind = .Node,
    dom_node: u32 = NULL_NODE,

    static fn node(dom_node: u32): LayoutSourceChange {
        return LayoutSourceChange{ kind: .Node, dom_node: dom_node };
    }

    static fn elementStyle(dom_node: u32): LayoutSourceChange {
        return LayoutSourceChange{ kind: .ElementStyle, dom_node: dom_node };
    }

    static fn subtree(dom_node: u32): LayoutSourceChange {
        return LayoutSourceChange{ kind: .Subtree, dom_node: dom_node };
    }

    static fn scroll(dom_node: u32): LayoutSourceChange {
        return LayoutSourceChange{ kind: .Scroll, dom_node: dom_node };
    }
}

/// Contract violation kind detected by `validateSourceContract` (`normalize_source.rs`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum SourceContractViolationKind: u8 {
    None = 0,
    RootHasParent = 1,
    RootNotElement = 2,
    SourceCycle = 3,
    DuplicateNode = 4,
    ParentMismatch = 5,
    MissingElementSemantics = 6,
    EmptyTagName = 7,
    NonReplacedHasMetrics = 8,
    NonElementHasSemantics = 9,
    DepthExceeded = 10,

    fn debugName(): string {
        switch (_) {
            .None => return "none",
            .RootHasParent => return "root-has-parent",
            .RootNotElement => return "root-not-element",
            .SourceCycle => return "source-cycle",
            .DuplicateNode => return "duplicate-node",
            .ParentMismatch => return "parent-mismatch",
            .MissingElementSemantics => return "missing-element-semantics",
            .EmptyTagName => return "empty-tag-name",
            .NonReplacedHasMetrics => return "non-replaced-has-metrics",
            .NonElementHasSemantics => return "non-element-has-semantics",
            .DepthExceeded => return "depth-exceeded",
        }
    }
}

/// Summary returned by flat-tree source-contract validation (`normalize_source.rs`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct SourceContractReport {
    valid: bool = true,
    violation: SourceContractViolationKind = .None,
    offending_dom_node: u32 = NULL_NODE,
    visited_count: u32 = 0,
    max_depth_seen: u32 = 0,

    static fn ok(visited_count: u32, max_depth_seen: u32): SourceContractReport {
        return SourceContractReport{
            valid: true,
            violation: .None,
            offending_dom_node: NULL_NODE,
            visited_count: visited_count,
            max_depth_seen: max_depth_seen,
        };
    }

    static fn fail(
        violation: SourceContractViolationKind,
        offending_dom_node: u32,
        visited_count: u32,
        max_depth_seen: u32,
    ): SourceContractReport {
        return SourceContractReport{
            valid: false,
            violation: violation,
            offending_dom_node: offending_dom_node,
            visited_count: visited_count,
            max_depth_seen: max_depth_seen,
        };
    }
}

// ============================================================================
// Core Source Abstraction Traits & DomLayoutSource Wrapper (`source.rs`)
// ============================================================================

/// Read-only flat-tree topology trait over a renderer's source nodes.
pub trait LayoutNodeSource {
    fn nodeKind(dom_node: u32): SourceNodeKind;
    fn parentNode(dom_node: u32): u32;
    fn firstChild(dom_node: u32): u32;
    fn nextSibling(dom_node: u32): u32;
    fn isElement(dom_node: u32): bool;
}

/// Short-lived, read-only layout source trait providing root, node count, and node snapshots.
pub trait LayoutSource {
    fn rootElement(): u32;
    fn nodeCount(): usize;
    fn snapshotNode(dom_node: u32): SourceNodeSnapshot;
}

/// Adapter wrapping CapSurf's Arena `Document` as a DOM-neutral `LayoutNodeSource` + `LayoutSource`.
pub struct DomLayoutSource {
    doc: *const Document,
    root_is_document_element: bool = true,
    quirks_mode: bool = false,
    disables_viewport_user_scrolling: bool = false,

    static fn init(doc: *const Document): DomLayoutSource {
        return DomLayoutSource{
            doc: doc,
            root_is_document_element: true,
            quirks_mode: doc.in_quirks_mode,
            disables_viewport_user_scrolling: false,
        };
    }

    fn readNodeSnapshot(dom_node: u32): SourceNodeSnapshot {
        if (dom_node == NULL_NODE || @as(usize, dom_node) >= _.doc.nodes.items.len) {
            return SourceNodeSnapshot.empty(dom_node);
        }
        const node = &_.doc.nodes.items[@as(usize, dom_node)];
        return br_snapshotFromNodeData(dom_node, node);
    }

    static fn initWithFlags(
        doc: *const Document,
        root_is_document_element: bool,
        disables_viewport_user_scrolling: bool,
    ): DomLayoutSource {
        return DomLayoutSource{
            doc: doc,
            root_is_document_element: root_is_document_element,
            quirks_mode: doc.in_quirks_mode,
            disables_viewport_user_scrolling: disables_viewport_user_scrolling,
        };
    }

    fn isValidDomNode(dom_node: u32): bool {
        return dom_node != NULL_NODE && @as(usize, dom_node) < _.doc.nodes.items.len;
    }

    fn tagNameOf(dom_node: u32): []const u8 {
        if (!_.isValidDomNode(dom_node)) {
            return "";
        }
        return _.doc.nodes.items[@as(usize, dom_node)].tag_name;
    }

    fn textOf(dom_node: u32): []const u8 {
        if (!_.isValidDomNode(dom_node)) {
            return "";
        }
        const n = _.doc.nodes.items[@as(usize, dom_node)];
        if (n.node_type == .Text) {
            return n.text_content;
        }
        return "";
    }

    fn childCountOf(dom_node: u32): u32 {
        if (!_.isValidDomNode(dom_node)) {
            return 0;
        }
        let count: u32 = 0;
        let cur: u32 = _.doc.nodes.items[@as(usize, dom_node)].first_child;
        while (cur != NULL_NODE && @as(usize, cur) < _.doc.nodes.items.len) {
            count += 1;
            cur = _.doc.nodes.items[@as(usize, cur)].next_sibling;
        }
        return count;
    }
}

impl LayoutNodeSource for DomLayoutSource {
    fn nodeKind(dom_node: u32): SourceNodeKind {
        if (dom_node == NULL_NODE || @as(usize, dom_node) >= _.doc.nodes.items.len) {
            return .Other;
        }
        const nt = _.doc.nodes.items[@as(usize, dom_node)].node_type;
        switch (nt) {
            .Document => return .Document,
            .Element => return .Element,
            .Text => return .Text,
            .Comment => return .Comment,
            .ProcessingInstruction => return .Other,
        }
    }

    fn parentNode(dom_node: u32): u32 {
        if (dom_node == NULL_NODE || @as(usize, dom_node) >= _.doc.nodes.items.len) {
            return NULL_NODE;
        }
        if (dom_node == _.doc.root_element) {
            return NULL_NODE;
        }
        return _.doc.nodes.items[@as(usize, dom_node)].parent;
    }

    fn firstChild(dom_node: u32): u32 {
        if (dom_node == NULL_NODE || @as(usize, dom_node) >= _.doc.nodes.items.len) {
            return NULL_NODE;
        }
        return _.doc.nodes.items[@as(usize, dom_node)].first_child;
    }

    fn nextSibling(dom_node: u32): u32 {
        if (dom_node == NULL_NODE || @as(usize, dom_node) >= _.doc.nodes.items.len) {
            return NULL_NODE;
        }
        return _.doc.nodes.items[@as(usize, dom_node)].next_sibling;
    }

    fn isElement(dom_node: u32): bool {
        if (dom_node == NULL_NODE || @as(usize, dom_node) >= _.doc.nodes.items.len) {
            return false;
        }
        return _.doc.nodes.items[@as(usize, dom_node)].node_type == .Element;
    }
}

impl LayoutSource for DomLayoutSource {
    fn rootElement(): u32 {
        return _.doc.root_element;
    }

    fn nodeCount(): usize {
        return _.doc.nodes.items.len;
    }

    fn snapshotNode(dom_node: u32): SourceNodeSnapshot {
        if (dom_node == NULL_NODE || @as(usize, dom_node) >= _.doc.nodes.items.len) {
            return SourceNodeSnapshot.empty(dom_node);
        }
        const node = &_.doc.nodes.items[@as(usize, dom_node)];
        return br_snapshotFromNodeData(dom_node, node);
    }
}

// ============================================================================
// Source Classification & Intrinsic Hint Extraction Helpers
// ============================================================================

/// Parses a non-negative HTML numeric dimension attribute (e.g. `width="320"` or `height="200px"`).
fn br_parseDimensionAttr(raw: ([]const u8)?): f32? {
    if (s := raw) {
        const trimmed = std.mem.trim(u8, s, " \t\r\n");
        if (trimmed.len == 0) {
            return null;
        }
        // Strip optional trailing "px" suffix; ignore percentage attributes here.
        let slice = trimmed;
        if (slice.len > 0 && slice[slice.len - 1] == '%') {
            return null;
        }
        if (slice.len >= 2 && std.ascii.eqlIgnoreCase(slice[slice.len - 2 .. slice.len], "px")) {
            slice = std.mem.trim(u8, slice[0 .. slice.len - 2], " \t\r\n");
        }
        if (slice.len == 0) {
            return null;
        }
        let int_part: f64 = 0.0;
        let frac_part: f64 = 0.0;
        let frac_div: f64 = 1.0;
        let saw_dot: bool = false;
        let saw_digit: bool = false;
        let i: usize = 0;
        while (i < slice.len) : (i += 1) {
            const c = slice[i];
            if (c >= '0' && c <= '9') {
                saw_digit = true;
                const d: f64 = @as(f64, @floatFromInt(c - '0'));
                if (!saw_dot) {
                    int_part = int_part * 10.0 + d;
                } else {
                    frac_div *= 10.0;
                    frac_part = frac_part * 10.0 + d;
                }
            } else if (c == '.' && !saw_dot) {
                saw_dot = true;
            } else {
                break;
            }
        }
        if (!saw_digit) {
            return null;
        }
        const result_f64: f64 = int_part + (frac_part / frac_div);
        if (!std.math.isFinite(result_f64) || result_f64 < 0.0) {
            return null;
        }
        const result_f32: f32 = @floatCast(result_f64);
        return result_f32;
    }
    return null;
}

/// Parses a signed integer HTML attribute (e.g. `start`, `value`).
fn br_parseSignedIntAttr(raw: ([]const u8)?): i32? {
    if (s := raw) {
        const trimmed = std.mem.trim(u8, s, " \t\r\n");
        if (trimmed.len == 0) {
            return null;
        }
        let neg: bool = false;
        let i: usize = 0;
        if (trimmed[0] == '-') {
            neg = true;
            i = 1;
        } else if (trimmed[0] == '+') {
            i = 1;
        }
        if (i >= trimmed.len) {
            return null;
        }
        let acc: i64 = 0;
        let saw_digit: bool = false;
        while (i < trimmed.len) : (i += 1) {
            const c = trimmed[i];
            if (c < '0' || c > '9') {
                break;
            }
            saw_digit = true;
            acc = acc * 10 + @as(i64, c - '0');
            if (acc > 2147483647) {
                acc = 2147483647;
                break;
            }
        }
        if (!saw_digit) {
            return null;
        }
        if (neg) {
            return -@as(i32, @intCast(acc));
        }
        return @as(i32, @intCast(acc));
    }
    return null;
}

/// Parses a positive table span attribute (`colspan` / `rowspan`), clamping to `[1, 1000]`.
fn br_parseSpanAttr(raw: ([]const u8)?, default_val: u32, allow_zero_rowspan: bool): u32 {
    if (parsed := br_parseSignedIntAttr(raw)) {
        if (parsed == 0 && allow_zero_rowspan) {
            return 0;
        }
        if (parsed <= 0) {
            return default_val;
        }
        if (parsed > 1000) {
            return 1000;
        }
        return @as(u32, @intCast(parsed));
    }
    return default_val;
}

/// Classifies whether an HTML tag name is a structural table element.
fn br_isTableElementTag(tag: []const u8): bool {
    if (tag.len == 0) {
        return false;
    }
    return std.ascii.eqlIgnoreCase(tag, "table")
        || std.ascii.eqlIgnoreCase(tag, "caption")
        || std.ascii.eqlIgnoreCase(tag, "colgroup")
        || std.ascii.eqlIgnoreCase(tag, "col")
        || std.ascii.eqlIgnoreCase(tag, "thead")
        || std.ascii.eqlIgnoreCase(tag, "tbody")
        || std.ascii.eqlIgnoreCase(tag, "tfoot")
        || std.ascii.eqlIgnoreCase(tag, "tr")
        || std.ascii.eqlIgnoreCase(tag, "td")
        || std.ascii.eqlIgnoreCase(tag, "th");
}

/// Classifies an HTML element into its `FormControlKind`.
pub fn classifyFormControlKind(node: *const NodeData): FormControlKind {
    if (node.node_type != .Element) {
        return .None;
    }
    const tag = node.tag_name;
    if (std.ascii.eqlIgnoreCase(tag, "input")) {
        const input_kind = LayoutInputControlKind.fromTypeAttribute(node.getAttribute("type"));
        return input_kind.toFormControlKind();
    }
    if (std.ascii.eqlIgnoreCase(tag, "button")) {
        if (t := node.getAttribute("type")) {
            if (std.ascii.eqlIgnoreCase(std.mem.trim(u8, t, " \t\r\n"), "submit")) {
                return .Submit;
            }
        }
        return .Button;
    }
    if (std.ascii.eqlIgnoreCase(tag, "textarea")) {
        return .Textarea;
    }
    if (std.ascii.eqlIgnoreCase(tag, "select")) {
        return .Select;
    }
    if (std.ascii.eqlIgnoreCase(tag, "progress")) {
        return .Progress;
    }
    if (std.ascii.eqlIgnoreCase(tag, "meter")) {
        return .Meter;
    }
    return .None;
}

/// Classifies an HTML element into its `ReplacedSourceKind`.
pub fn classifyReplacedSourceKind(node: *const NodeData): ReplacedSourceKind {
    if (node.node_type != .Element) {
        return .None;
    }
    const tag = node.tag_name;
    if (std.ascii.eqlIgnoreCase(tag, "img")) {
        return .Image;
    }
    if (std.ascii.eqlIgnoreCase(tag, "svg")) {
        return .Svg;
    }
    if (std.ascii.eqlIgnoreCase(tag, "canvas")) {
        return .Canvas;
    }
    if (std.ascii.eqlIgnoreCase(tag, "video") || std.ascii.eqlIgnoreCase(tag, "audio")) {
        return .Video;
    }
    if (std.ascii.eqlIgnoreCase(tag, "iframe") || std.ascii.eqlIgnoreCase(tag, "frame")) {
        return .Iframe;
    }
    if (std.ascii.eqlIgnoreCase(tag, "object")) {
        if (isFallbackObject(node)) {
            return .None;
        }
        return .Object;
    }
    if (std.ascii.eqlIgnoreCase(tag, "embed")) {
        return .Object;
    }
    if (std.ascii.eqlIgnoreCase(tag, "hr")) {
        return .Hr;
    }
    if (std.ascii.eqlIgnoreCase(tag, "br")) {
        return .Br;
    }
    const form_kind = classifyFormControlKind(node);
    if (form_kind.isFormControl() && !form_kind.isHidden()) {
        return .FormControl;
    }
    return .None;
}

/// Extracts `SourceIntrinsicHints` from a DOM `NodeData` without mutating or retaining DOM state.
pub fn extractIntrinsicHints(node: *const NodeData, replaced: ReplacedSourceKind): SourceIntrinsicHints {
    let hints = SourceIntrinsicHints.empty();
    if (node.node_type != .Element) {
        return hints;
    }

    const attr_w = br_parseDimensionAttr(node.getAttribute("width"));
    const attr_h = br_parseDimensionAttr(node.getAttribute("height"));
    hints.attr_width = attr_w;
    hints.attr_height = attr_h;

    // Populate natural dimensions from data attributes or CSS default object sizes when applicable.
    const nat_w = br_parseDimensionAttr(node.getAttribute("data-natural-width"));
    const nat_h = br_parseDimensionAttr(node.getAttribute("data-natural-height"));
    if (nat_w != null || nat_h != null) {
        hints.natural_width = nat_w;
        hints.natural_height = nat_h;
    } else if (replaced.hasDefaultObjectSize()) {
        hints.natural_width = replaced.defaultObjectWidthPx();
        hints.natural_height = replaced.defaultObjectHeightPx();
    }

    // Table cell spanning attributes (`td` / `th`).
    if (std.ascii.eqlIgnoreCase(node.tag_name, "td") || std.ascii.eqlIgnoreCase(node.tag_name, "th")) {
        hints.colspan = br_parseSpanAttr(node.getAttribute("colspan"), 1, false);
        hints.rowspan = br_parseSpanAttr(node.getAttribute("rowspan"), 1, true);
    } else if (std.ascii.eqlIgnoreCase(node.tag_name, "col")
        || std.ascii.eqlIgnoreCase(node.tag_name, "colgroup"))
    {
        hints.colspan = br_parseSpanAttr(node.getAttribute("span"), 1, false);
    }

    // Ordered list and list item counter hints (`ol` / `li`).
    if (std.ascii.eqlIgnoreCase(node.tag_name, "ol")) {
        hints.list_start = br_parseSignedIntAttr(node.getAttribute("start"));
        hints.list_reversed = node.hasAttrInAttrs("reversed");
    } else if (std.ascii.eqlIgnoreCase(node.tag_name, "li")) {
        hints.list_value = br_parseSignedIntAttr(node.getAttribute("value"));
    }

    return hints;
}

/// Builds a complete `SourceNodeSnapshot` from a DOM `NodeData`.
fn br_snapshotFromNodeData(dom_node: u32, node: *const NodeData): SourceNodeSnapshot {
    let kind: SourceNodeKind = .Other;
    switch (node.node_type) {
        .Document => kind = .Document,
        .Element => kind = .Element,
        .Text => kind = .Text,
        .Comment => kind = .Comment,
        .ProcessingInstruction => kind = .Other,
        .DocumentFragment => kind = .Other,
    }

    if (kind == .Element) {
        const form_kind = classifyFormControlKind(node);
        const replaced_kind = classifyReplacedSourceKind(node);
        const hints = extractIntrinsicHints(node, replaced_kind);
        return SourceNodeSnapshot{
            dom_node: dom_node,
            kind: .Element,
            replaced_kind: replaced_kind,
            form_kind: form_kind,
            tag_name: node.tag_name,
            text_slice: "",
            is_whitespace_only: false,
            hints: hints,
        };
    }

    if (kind == .Text) {
        const ws = isAsciiWhitespaceOnly(node.text_content);
        return SourceNodeSnapshot{
            dom_node: dom_node,
            kind: .Text,
            replaced_kind: .None,
            form_kind: .None,
            tag_name: "",
            text_slice: node.text_content,
            is_whitespace_only: ws,
            hints: SourceIntrinsicHints.empty(),
        };
    }

    return SourceNodeSnapshot{
        dom_node: dom_node,
        kind: kind,
        replaced_kind: .None,
        form_kind: .None,
        tag_name: node.tag_name,
        text_slice: "",
        is_whitespace_only: false,
        hints: SourceIntrinsicHints.empty(),
    };
}

// ============================================================================
// Source-Contract Validation & Deterministic Source Dumper (`normalize_source.rs`)
// ============================================================================

/// Validates the flat-tree DOM-neutral source contract without running box construction
/// (1:1 port of `normalize_source.rs::normalize_layout_source`).
/// Detects root parent violations, non-element roots, cycles, duplicate nodes, parent pointer
/// mismatches, empty tag names, and depth overflow.
pub fn validateSourceContract(
    allocator: std.mem.Allocator,
    source: *const DomLayoutSource,
): SourceContractReport! {
    const root = source.rootElement();
    if (root == NULL_NODE || !source.isValidDomNode(root)) {
        return SourceContractReport.fail(.RootNotElement, root, 0, 0);
    }
    if (source.parentNode(root) != NULL_NODE) {
        return SourceContractReport.fail(.RootHasParent, root, 0, 0);
    }
    if (source.nodeKind(root) != .Element) {
        return SourceContractReport.fail(.RootNotElement, root, 0, 0);
    }

    const total = source.nodeCount();
    let seen = ManagedVec<u8>.init(allocator);
    defer seen.deinit();
    seen.reserve(total)?;
    let z: usize = 0;
    while (z < total) : (z += 1) {
        seen.push(0)?;
    }

    // Iterative explicit stack to avoid unbounded recursion on deep DOM trees.
    // State: 0 = unvisited, 1 = active on current stack (cycle), 2 = finished (duplicate).
    let stack_nodes = ManagedVec<u32>.init(allocator);
    defer stack_nodes.deinit();
    let stack_parents = ManagedVec<u32>.init(allocator);
    defer stack_parents.deinit();
    let stack_depths = ManagedVec<u32>.init(allocator);
    defer stack_depths.deinit();
    let stack_next_child = ManagedVec<u32>.init(allocator);
    defer stack_next_child.deinit();

    let visited_count: u32 = 0;
    let max_depth_seen: u32 = 0;

    // Validate root snapshot before pushing.
    const root_snap = source.snapshotNode(root);
    if (root_snap.tag_name.len == 0) {
        return SourceContractReport.fail(.EmptyTagName, root, 0, 0);
    }

    seen.items[@as(usize, root)] = 1;
    visited_count += 1;
    stack_nodes.push(root)?;
    stack_parents.push(NULL_NODE)?;
    stack_depths.push(0)?;
    stack_next_child.push(source.firstChild(root))?;

    while (stack_nodes.items.len > 0) {
        const top_idx = stack_nodes.items.len - 1;
        const cur_node = stack_nodes.items[top_idx];
        const cur_depth = stack_depths.items[top_idx];
        const child = stack_next_child.items[top_idx];

        if (child == NULL_NODE) {
            seen.items[@as(usize, cur_node)] = 2;
            * = stack_nodes.pop();
            * = stack_parents.pop();
            * = stack_depths.pop();
            * = stack_next_child.pop();
            continue;
        }

        // Advance sibling pointer on current frame before descending.
        stack_next_child.items[top_idx] = source.nextSibling(child);

        const next_depth = cur_depth + 1;
        if (next_depth > MAX_RETAINED_TRAVERSAL_DEPTH) {
            return SourceContractReport.fail(.DepthExceeded, child, visited_count, max_depth_seen);
        }
        if (next_depth > max_depth_seen) {
            max_depth_seen = next_depth;
        }

        const c_idx: usize = @as(usize, child);
        if (c_idx >= total) {
            return SourceContractReport.fail(.ParentMismatch, child, visited_count, max_depth_seen);
        }
        const mark = seen.items[c_idx];
        if (mark == 1) {
            return SourceContractReport.fail(.SourceCycle, child, visited_count, max_depth_seen);
        }
        if (mark == 2) {
            return SourceContractReport.fail(.DuplicateNode, child, visited_count, max_depth_seen);
        }

        const actual_parent = source.parentNode(child);
        if (actual_parent != cur_node) {
            return SourceContractReport.fail(.ParentMismatch, child, visited_count, max_depth_seen);
        }

        const snap = source.snapshotNode(child);
        if (snap.kind == .Element) {
            if (snap.tag_name.len == 0) {
                return SourceContractReport.fail(.EmptyTagName, child, visited_count, max_depth_seen);
            }
        } else {
            if (snap.replaced_kind != .None || snap.form_kind != .None) {
                return SourceContractReport.fail(.NonElementHasSemantics, child, visited_count, max_depth_seen);
            }
            if (snap.hints.hasExplicitDimensions() || snap.hints.hasNaturalDimensions()) {
                return SourceContractReport.fail(.NonReplacedHasMetrics, child, visited_count, max_depth_seen);
            }
        }

        seen.items[c_idx] = 1;
        visited_count += 1;
        stack_nodes.push(child)?;
        stack_parents.push(cur_node)?;
        stack_depths.push(next_depth)?;
        stack_next_child.push(source.firstChild(child))?;
    }

    return SourceContractReport.ok(visited_count, max_depth_seen);
}

/// Appends an ASCII decimal representation of `val` into `out`.
fn br_appendU32Decimal(allocator: std.mem.Allocator, out: *OwnedBytes, val: u32)! {
    * = allocator;
    let buf: [16]u8 = [0; 16];
    let n: u32 = val;
    let len: usize = 0;
    if (n == 0) {
        out.appendByte('0')?;
        return;
    }
    while (n > 0 && len < 16) {
        buf[len] = @as(u8, @intCast(n % 10)) + '0';
        n = n / 10;
        len += 1;
    }
    let i: usize = len;
    while (i > 0) {
        i -= 1;
        out.appendByte(buf[i])?;
    }
}

/// Formats a deterministic, allocation-ID-free source-tree dump (`normalize_source.rs`).
pub fn formatNormalizedSourceTree(
    allocator: std.mem.Allocator,
    source: *const DomLayoutSource,
): ([]u8)! {
    let out = OwnedBytes.init(allocator);
    defer out.deinit();

    out.appendSlice("source-tree-schema=")?;
    br_appendU32Decimal(allocator, &out, NORMALIZED_SOURCE_TREE_SCHEMA_VERSION)?;
    out.appendByte('\n')?;

    const root = source.rootElement();
    if (root == NULL_NODE || !source.isValidDomNode(root)) {
        return out.toOwnedSlice();
    }

    let path_buf = ManagedVec<u32>.init(allocator);
    defer path_buf.deinit();
    path_buf.push(0)?;

    br_formatSourceNodeRecursive(allocator, source, root, &path_buf, 0, &out)?;
    return out.toOwnedSlice();
}

fn br_formatSourceNodeRecursive(
    allocator: std.mem.Allocator,
    source: *const DomLayoutSource,
    dom_node: u32,
    path: *ManagedVec<u32>,
    depth: u32,
    out: *OwnedBytes,
)! {
    if (depth > MAX_RETAINED_TRAVERSAL_DEPTH) {
        return;
    }

    // Indent 2 spaces per depth level.
    let d: u32 = 0;
    while (d < depth) : (d += 1) {
        out.appendSlice("  ")?;
    }

    const snap = source.snapshotNode(dom_node);
    out.appendSlice(snap.kind.debugName())?;
    out.appendSlice(" path=")?;
    let pi: usize = 0;
    while (pi < path.items.len) : (pi += 1) {
        if (pi > 0) {
            out.appendByte('/')?;
        }
        br_appendU32Decimal(allocator, out, path.items[pi])?;
    }

    if (snap.kind == .Element) {
        out.appendSlice(" element=html:")?;
        out.appendSlice(snap.tag_name)?;
        out.appendSlice(" category=")?;
        out.appendSlice(snap.elementCategory().debugName())?;
        if (snap.replaced_kind != .None) {
            out.appendSlice(" replaced=")?;
            out.appendSlice(snap.replaced_kind.debugName())?;
        }
        if (snap.form_kind != .None) {
            out.appendSlice(" form=")?;
            out.appendSlice(snap.form_kind.debugName())?;
        }
    } else if (snap.kind == .Text) {
        out.appendSlice(" text=\"")?;
        out.appendSlice(snap.text_slice)?;
        out.appendByte('"')?;
    }
    out.appendByte('\n')?;

    let child_idx: u32 = 0;
    let cur = source.firstChild(dom_node);
    while (cur != NULL_NODE) {
        path.push(child_idx)?;
        br_formatSourceNodeRecursive(allocator, source, cur, path, depth + 1, out)?;
        * = path.pop();
        child_idx += 1;
        cur = source.nextSibling(cur);
    }
}

// ============================================================================
// Part 2: CSS 2.1 §9.2.1.1 Block-in-Inline (IB-Split) Anonymous Block Engine
//         (1:1 port of builder.rs::split_inline_box & normalize.rs)
// ============================================================================

/// Segment classification produced when splitting an inline box that contains
/// block-level in-flow children per CSS 2.1 §9.2.1.1.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum IbSplitKind: u8 {
    BeforeBlock = 0,
    BlockSegment = 1,
    AfterBlock = 2,

    fn debugName(): string {
        switch (_) {
            .BeforeBlock => return "before-block",
            .BlockSegment => return "block-segment",
            .AfterBlock => return "after-block",
        }
    }

    fn isInlineFragment(): bool {
        return _ == .BeforeBlock || _ == .AfterBlock;
    }

    fn isBlockSegment(): bool {
        return _ == .BlockSegment;
    }
}

/// Logical inline-start / inline-end border, padding, and margin retention flags
/// applied to each inline fragment produced by a CSS 2.1 §9.2.1.1 IB-Split.
///
/// Per CSS 2.1 §9.2.1.1 & CSS Box Decoration Break (`slice` default):
/// - The leading (`BeforeBlock`) inline fragment keeps its inline-start border/padding/margin
///   and suppresses its inline-end border/padding/margin at the split boundary.
/// - Any intermediate inline fragment between two promoted blocks suppresses both
///   inline-start and inline-end borders/paddings/margins.
/// - The trailing (`AfterBlock`) inline fragment suppresses its inline-start border/padding/margin
///   and keeps its inline-end border/padding/margin.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct IbSplitBorderEdges {
    has_inline_start_border: bool = true,
    has_inline_end_border: bool = true,
    has_inline_start_padding: bool = true,
    has_inline_end_padding: bool = true,
    has_inline_start_margin: bool = true,
    has_inline_end_margin: bool = true,

    static fn leadingFragment(): IbSplitBorderEdges {
        return IbSplitBorderEdges{
            has_inline_start_border: true,
            has_inline_end_border: false,
            has_inline_start_padding: true,
            has_inline_end_padding: false,
            has_inline_start_margin: true,
            has_inline_end_margin: false,
        };
    }

    static fn middleFragment(): IbSplitBorderEdges {
        return IbSplitBorderEdges{
            has_inline_start_border: false,
            has_inline_end_border: false,
            has_inline_start_padding: false,
            has_inline_end_padding: false,
            has_inline_start_margin: false,
            has_inline_end_margin: false,
        };
    }

    static fn trailingFragment(): IbSplitBorderEdges {
        return IbSplitBorderEdges{
            has_inline_start_border: false,
            has_inline_end_border: true,
            has_inline_start_padding: false,
            has_inline_end_padding: true,
            has_inline_start_margin: false,
            has_inline_end_margin: true,
        };
    }

    static fn fullBox(): IbSplitBorderEdges {
        return IbSplitBorderEdges{
            has_inline_start_border: true,
            has_inline_end_border: true,
            has_inline_start_padding: true,
            has_inline_end_padding: true,
            has_inline_start_margin: true,
            has_inline_end_margin: true,
        };
    }
}

/// One contiguous segment in an `IbSplitPlan`, referencing a slice `[start_child_index, end_child_index)`
/// of the original inline box's children.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct IbSplitSegment {
    kind: IbSplitKind = .BeforeBlock,
    start_child_index: u32 = 0,
    end_child_index: u32 = 0,
    child_count: u32 = 0,
    has_meaningful_content: bool = false,
    edges: IbSplitBorderEdges = IbSplitBorderEdges{},

    fn isEmpty(): bool {
        return _.child_count == 0;
    }
}

/// Per-split execution summary returned after rewriting a single inline box's subtree.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct IbSplitSummary {
    split_performed: bool = false,
    inline_box_id: u32 = NULL_BOX_ID,
    parent_block_id: u32 = NULL_BOX_ID,
    left_anon_block_id: u32 = NULL_BOX_ID,
    right_anon_block_id: u32 = NULL_BOX_ID,
    promoted_block_count: u32 = 0,
    continuation_count: u32 = 0,
    anonymous_blocks_created: u32 = 0,
}

/// Tree-wide IB-Split normalization statistics.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct IbSplitTreeStats {
    splits_performed: u32 = 0,
    anonymous_blocks_created: u32 = 0,
    continuations_created: u32 = 0,
    promoted_blocks_total: u32 = 0,
}

/// Planned sequence of `IbSplitSegment`s computed for one inline box prior to mutating `BoxTree`.
pub struct IbSplitPlan {
    inline_box_id: u32 = NULL_BOX_ID,
    parent_block_id: u32 = NULL_BOX_ID,
    owner_dom_node: u32 = NULL_NODE,
    segments: ManagedVec<IbSplitSegment>,
    child_ids: ManagedVec<u32>,
    block_segment_count: u32 = 0,
    inline_segment_count: u32 = 0,
    allocator: std.mem.Allocator,

    static fn init(
        allocator: std.mem.Allocator,
        parent_block_id: u32,
        inline_box_id: u32,
        owner_dom_node: u32,
    ): IbSplitPlan {
        return IbSplitPlan{
            inline_box_id: inline_box_id,
            parent_block_id: parent_block_id,
            owner_dom_node: owner_dom_node,
            segments: ManagedVec<IbSplitSegment>.init(allocator),
            child_ids: ManagedVec<u32>.init(allocator),
            block_segment_count: 0,
            inline_segment_count: 0,
            allocator: allocator,
        };
    }

    fn deinit(*_) {
        _.segments.deinit();
        _.child_ids.deinit();
    }

    fn requiresSplit(): bool {
        return _.block_segment_count > 0;
    }

    fn segmentCount(): usize {
        return _.segments.items.len;
    }

    /// Scans `inline_box_id`'s children in `box_tree` and partitions them into alternating
    /// `BeforeBlock`, `BlockSegment`, and `AfterBlock` segments with exact border-edge flags.
    static fn buildPlan(
        allocator: std.mem.Allocator,
        box_tree: *const BoxTree,
        parent_block_id: u32,
        inline_box_id: u32,
    ): IbSplitPlan! {
        let owner_dom: u32 = NULL_NODE;
        if (box_tree.isValid(inline_box_id)) {
            const ibox = box_tree.nodes.items[@as(usize, inline_box_id)];
            owner_dom = if (ibox.dom_node != NULL_NODE) ibox.dom_node else ibox.owner_dom_node;
        }
        let plan = IbSplitPlan.init(allocator, parent_block_id, inline_box_id, owner_dom);
        errdefer plan.deinit();

        if (!box_tree.isValid(inline_box_id)) {
            return plan;
        }

        // Snapshot child IDs in sibling order.
        let cur: u32 = box_tree.nodes.items[@as(usize, inline_box_id)].first_child;
        while (cur != NULL_BOX_ID && box_tree.isValid(cur)) {
            plan.child_ids.push(cur)?;
            cur = box_tree.nodes.items[@as(usize, cur)].next_sibling;
        }

        const total_children: u32 = @intCast(plan.child_ids.items.len);
        if (total_children == 0) {
            return plan;
        }

        // First pass: check whether any in-flow block-level child exists.
        let has_block: bool = false;
        let idx: u32 = 0;
        while (idx < total_children) : (idx += 1) {
            const cid = plan.child_ids.items[@as(usize, idx)];
            if (br_isBlockInFlowBox(box_tree, cid)) {
                has_block = true;
                break;
            }
        }
        if (!has_block) {
            return plan;
        }

        // Second pass: partition children into BeforeBlock / BlockSegment / AfterBlock runs.
        // Leading run (even if empty) is always BeforeBlock so the principal inline box
        // retains its inline-start border/padding/margin.
        let saw_first_block: bool = false;
        let run_start: u32 = 0;
        let run_meaningful: bool = false;
        let i: u32 = 0;
        while (i < total_children) : (i += 1) {
            const cid = plan.child_ids.items[@as(usize, i)];
            if (br_isBlockInFlowBox(box_tree, cid)) {
                if (!saw_first_block) {
                    // Flush leading BeforeBlock segment (may be empty if block is first child).
                    plan.segments.push(IbSplitSegment{
                        kind: .BeforeBlock,
                        start_child_index: run_start,
                        end_child_index: i,
                        child_count: i - run_start,
                        has_meaningful_content: run_meaningful,
                        edges: IbSplitBorderEdges.leadingFragment(),
                    })?;
                    plan.inline_segment_count += 1;
                    saw_first_block = true;
                } else if (i > run_start) {
                    // Flush intermediate inline continuation between two blocks.
                    plan.segments.push(IbSplitSegment{
                        kind: .AfterBlock,
                        start_child_index: run_start,
                        end_child_index: i,
                        child_count: i - run_start,
                        has_meaningful_content: run_meaningful,
                        edges: IbSplitBorderEdges.middleFragment(),
                    })?;
                    plan.inline_segment_count += 1;
                }

                // Coalesce consecutive in-flow block children into one BlockSegment.
                const blk_start = i;
                while (i + 1 < total_children && br_isBlockInFlowBox(box_tree, plan.child_ids.items[@as(usize, i + 1)])) {
                    i += 1;
                }
                const blk_end = i + 1;
                plan.segments.push(IbSplitSegment{
                    kind: .BlockSegment,
                    start_child_index: blk_start,
                    end_child_index: blk_end,
                    child_count: blk_end - blk_start,
                    has_meaningful_content: true,
                    edges: IbSplitBorderEdges.fullBox(),
                })?;
                plan.block_segment_count += 1;

                run_start = blk_end;
                run_meaningful = false;
            } else {
                if (br_isMeaningfulInlineChild(box_tree, cid)) {
                    run_meaningful = true;
                }
            }
        }

        // Always emit trailing AfterBlock continuation so inline-end border/padding/margin
        // is preserved after the last promoted block (matches moli `builder.rs L756-760`).
        plan.segments.push(IbSplitSegment{
            kind: .AfterBlock,
            start_child_index: run_start,
            end_child_index: total_children,
            child_count: total_children - run_start,
            has_meaningful_content: run_meaningful,
            edges: IbSplitBorderEdges.trailingFragment(),
        })?;
        plan.inline_segment_count += 1;

        return plan;
    }
}

/// Checks whether a box node is an in-flow block-level box eligible to trigger IB-Split.
fn br_isBlockInFlowBox(box_tree: *const BoxTree, box_id: u32): bool {
    if (!box_tree.isValid(box_id)) {
        return false;
    }
    return box_tree.nodes.items[@as(usize, box_id)].isBlockInFlow();
}

/// Checks whether an inline child contributes non-ignorable content (non-whitespace text or inline box).
fn br_isMeaningfulInlineChild(box_tree: *const BoxTree, box_id: u32): bool {
    if (!box_tree.isValid(box_id)) {
        return false;
    }
    const n = box_tree.nodes.items[@as(usize, box_id)];
    if (n.style.out_of_flow) {
        return false;
    }
    if (n.kind == .Text) {
        return !isAsciiWhitespaceOnly(n.text_slice);
    }
    return true;
}

/// Checks whether `inline_box_id` is an in-flow inline container (`display: inline`) that directly
/// contains at least one block-level in-flow child, requiring CSS 2.1 §9.2.1.1 IB-Split.
pub fn detectBlockInInline(box_tree: *const BoxTree, inline_box_id: u32): bool {
    if (!box_tree.isValid(inline_box_id)) {
        return false;
    }
    const ibox = box_tree.nodes.items[@as(usize, inline_box_id)];
    if (ibox.style.out_of_flow) {
        return false;
    }
    // Only non-atomic inline boxes (`display: inline` / `BoxKind.Inline` / `AnonymousInline`)
    // undergo block-in-inline splitting; inline-block / inline-flex / inline-grid establish
    // independent formatting contexts and do NOT split.
    if (!ibox.style.display.isInlineFlow()) {
        return false;
    }
    if (ibox.kind != .Inline && ibox.kind != .AnonymousInline) {
        return false;
    }

    let cur: u32 = ibox.first_child;
    while (cur != NULL_BOX_ID && box_tree.isValid(cur)) {
        if (br_isBlockInFlowBox(box_tree, cur)) {
            return true;
        }
        cur = box_tree.nodes.items[@as(usize, cur)].next_sibling;
    }
    return false;
}

/// Adjusts an inline fragment's resolved style according to its `IbSplitBorderEdges`,
/// zeroing the split-edge border, padding, and margin in logical inline-start / inline-end order
/// (respecting `taffy_style.direction` for LTR vs RTL).
pub fn applyIbSplitBorderEdges(
    adjusted: *ResolvedLayoutStyle,
    edges: IbSplitBorderEdges,
) {
    const is_rtl: bool = adjusted.taffy_style.direction == .Rtl;
    const zero_lp = taffy.LengthPercentage.length(0.0);
    const zero_lpa = taffy.LengthPercentageAuto.length(0.0);

    if (!edges.has_inline_start_border) {
        if (is_rtl) {
            adjusted.taffy_style.border.right = zero_lp;
        } else {
            adjusted.taffy_style.border.left = zero_lp;
        }
    }
    if (!edges.has_inline_end_border) {
        if (is_rtl) {
            adjusted.taffy_style.border.left = zero_lp;
        } else {
            adjusted.taffy_style.border.right = zero_lp;
        }
    }

    if (!edges.has_inline_start_padding) {
        if (is_rtl) {
            adjusted.taffy_style.padding.right = zero_lp;
        } else {
            adjusted.taffy_style.padding.left = zero_lp;
        }
    }
    if (!edges.has_inline_end_padding) {
        if (is_rtl) {
            adjusted.taffy_style.padding.left = zero_lp;
        } else {
            adjusted.taffy_style.padding.right = zero_lp;
        }
    }

    if (!edges.has_inline_start_margin) {
        if (is_rtl) {
            adjusted.taffy_style.margin.right = zero_lpa;
        } else {
            adjusted.taffy_style.margin.left = zero_lpa;
        }
    }
    if (!edges.has_inline_end_margin) {
        if (is_rtl) {
            adjusted.taffy_style.margin.left = zero_lpa;
        } else {
            adjusted.taffy_style.margin.right = zero_lpa;
        }
    }
}

/// Builds an anonymous block carrier style inheriting inheritable visual/text properties
/// from the enclosing parent block while resetting box-model borders/paddings/margins.
fn br_makeIbAnonymousBlockStyle(parent_style: ResolvedLayoutStyle): ResolvedLayoutStyle {
    let s = ResolvedLayoutStyle{};
    s.display = .Block;
    s.position = .Static;
    s.out_of_flow = false;
    s.taffy_style = taffy.Style.default();
    s.taffy_style.display = .Block;
    s.taffy_style.direction = parent_style.taffy_style.direction;
    s.text_color = parent_style.text_color;
    s.font_size = parent_style.font_size;
    s.line_height = parent_style.line_height;
    s.visible = parent_style.visible;
    s.pointer_events = parent_style.pointer_events;
    s.parley_style = parent_style.parley_style;
    return s;
}

fn br_inlineHasVisibleEdge(style: ResolvedLayoutStyle, is_start: bool): bool {
    if (style.position != .Static) {
        return true;
    }
    const is_rtl: bool = style.taffy_style.direction == .Rtl;
    const use_right: bool = if (is_start) is_rtl else !is_rtl;
    const b_edge = if (use_right) style.taffy_style.border.right else style.taffy_style.border.left;
    const p_edge = if (use_right) style.taffy_style.padding.right else style.taffy_style.padding.left;
    const m_edge = if (use_right) style.taffy_style.margin.right else style.taffy_style.margin.left;
    return b_edge.resolveOrZero(100.0) > 0.0
        || p_edge.resolveOrZero(100.0) > 0.0
        || m_edge.resolveOrZero(100.0) != 0.0;
}

/// Performs CSS 2.1 §9.2.1.1 Block-in-Inline (IB-Split) anonymous block splitting on
/// `inline_box_id` inside `parent_block_id`.
///
/// When an inline box `<span>` contains one or more block-level children `<div>`:
/// 1. Partitions the inline box's children into `BeforeBlock`, `BlockSegment`, and `AfterBlock`
///    segments via `IbSplitPlan.buildPlan`.
/// 2. Rewrites the parent block's sibling list around `inline_box_id` into:
///    - Left anonymous block (`AnonymousReason.MixedFlowInlineRun`) containing any preceding
///      inline siblings of `inline_box_id` plus the leading inline fragment (retaining
///      inline-start border/padding/margin, zeroing inline-end edge).
///    - Promoted block-level child(ren) from `BlockSegment` (preserving `owner_dom_node` so
///      containing-block and CSSOM ancestry remain intact).
///    - Intermediate/right anonymous block(s) (`AnonymousReason.InlineSplitContinuation`)
///      containing inline continuation boxes (inheriting the original inline box's style with
///      inline-start edge zeroed and inline-end edge retained on the final fragment) plus any
///      trailing inline siblings of `inline_box_id`.
/// 3. Marks anonymous block carriers with `establishes_ifc = true` and `formatting_context = .Inline`
///    when they contain inline fragments.
///
/// Returns the number of newly created anonymous/continuation boxes (0 if no split was required).
pub fn splitBlockInInlineSubtree(
    allocator: std.mem.Allocator,
    box_tree: *BoxTree,
    parent_block_id: u32,
    inline_box_id: u32,
): u32! {
    const summary = splitBlockInInlineDetailed(allocator, box_tree, parent_block_id, inline_box_id)?;
    return summary.anonymous_blocks_created + summary.continuation_count;
}

/// Detailed variant of `splitBlockInInlineSubtree` returning full `IbSplitSummary` telemetry.
pub fn splitBlockInInlineDetailed(
    allocator: std.mem.Allocator,
    box_tree: *BoxTree,
    parent_block_id: u32,
    inline_box_id: u32,
): IbSplitSummary! {
    let summary = IbSplitSummary{
        split_performed: false,
        inline_box_id: inline_box_id,
        parent_block_id: parent_block_id,
        left_anon_block_id: NULL_BOX_ID,
        right_anon_block_id: NULL_BOX_ID,
        promoted_block_count: 0,
        continuation_count: 0,
        anonymous_blocks_created: 0,
    };

    if (!box_tree.isValid(parent_block_id) || !box_tree.isValid(inline_box_id)) {
        return summary;
    }
    if (!detectBlockInInline(box_tree, inline_box_id)) {
        return summary;
    }

    let plan = IbSplitPlan.buildPlan(allocator, box_tree, parent_block_id, inline_box_id)?;
    defer plan.deinit();
    if (!plan.requiresSplit()) {
        return summary;
    }

    // Snapshot original inline box properties and parent style before allocating new Arena slots
    // (allocNode may reallocate `box_tree.nodes.items`).
    const orig_inline = box_tree.nodes.items[@as(usize, inline_box_id)];
    const parent_style = box_tree.nodes.items[@as(usize, parent_block_id)].style;
    const anon_block_style = br_makeIbAnonymousBlockStyle(parent_style);
    const owner_dom: u32 = if (orig_inline.dom_node != NULL_NODE) orig_inline.dom_node else orig_inline.owner_dom_node;

    // Snapshot parent's current children and locate `inline_box_id`.
    let parent_children = ManagedVec<u32>.init(allocator);
    defer parent_children.deinit();
    let found_pos: usize = 0;
    let found_inline: bool = false;
    let p_cur: u32 = box_tree.nodes.items[@as(usize, parent_block_id)].first_child;
    while (p_cur != NULL_BOX_ID && box_tree.isValid(p_cur)) {
        if (p_cur == inline_box_id) {
            found_pos = parent_children.items.len;
            found_inline = true;
        }
        parent_children.push(p_cur)?;
        p_cur = box_tree.nodes.items[@as(usize, p_cur)].next_sibling;
    }
    if (!found_inline) {
        return summary;
    }

    // Collect contiguous inline siblings immediately before `inline_box_id` and immediately after
    // `inline_box_id` so they merge cleanly into the left and right anonymous blocks per CSS 2.1 §9.2.1.1.
    let left_inline_start: usize = found_pos;
    while (left_inline_start > 0) {
        const prev_sib = parent_children.items[left_inline_start - 1];
        if (br_isBlockInFlowBox(box_tree, prev_sib)) {
            break;
        }
        left_inline_start -= 1;
    }
    let right_inline_end: usize = found_pos + 1;
    while (right_inline_end < parent_children.items.len) {
        const next_sib = parent_children.items[right_inline_end];
        if (br_isBlockInFlowBox(box_tree, next_sib)) {
            break;
        }
        right_inline_end += 1;
    }

    // Detach children from `inline_box_id` and `parent_block_id` so we can re-attach them cleanly
    // into split fragments without `attachChildrenSlice(parent_block_id, ...)` severing `inline_box_id`
    // from `left_anon_id` along stale sibling links.
    box_tree.clearChildren(inline_box_id);
    box_tree.clearChildren(parent_block_id);

    // Build replacement child list for `parent_block_id`.
    let new_parent_children = ManagedVec<u32>.init(allocator);
    defer new_parent_children.deinit();

    // 1. Preserve all parent children strictly before `left_inline_start`.
    let pre_idx: usize = 0;
    while (pre_idx < left_inline_start) : (pre_idx += 1) {
        new_parent_children.push(parent_children.items[pre_idx])?;
    }

    // 2. Emit each segment from `plan`.
    const seg_count = plan.segments.items.len;

    // Nested IB-split (CSS 2.2 §9.2.1.1): when an outer inline box splits around blocks produced
    // by an inner IB-split, absorb a leading `#ib-anon-left` into the outer `BeforeBlock` (so
    // preceding inline siblings stay on the same line) and a trailing `#ib-anon-right` into the
    // outer `AfterBlock` (so trailing inline siblings stay on the same line).
    let absorb_first_ib_left: bool = false;
    let first_ib_left_id: u32 = NULL_BOX_ID;
    if (seg_count >= 2
        && plan.segments.items[0].kind == .BeforeBlock
        && plan.segments.items[0].child_count == 0
        && plan.segments.items[1].kind == .BlockSegment
        && plan.segments.items[1].child_count > 0)
    {
        const cand_left = plan.child_ids.items[@as(usize, plan.segments.items[1].start_child_index)];
        if (box_tree.isValid(cand_left)) {
            const cn_l = box_tree.nodes.items[@as(usize, cand_left)];
            if (cn_l.is_anonymous
                && cn_l.kind == .AnonymousBlock
                && cn_l.anonymous_reason == .MixedFlowInlineRun
                && (left_inline_start < found_pos || br_inlineHasVisibleEdge(orig_inline.style, true)))
            {
                absorb_first_ib_left = true;
                first_ib_left_id = cand_left;
            }
        }
    }
    let absorb_last_ib_right: bool = false;
    let last_ib_right_id: u32 = NULL_BOX_ID;
    if (seg_count >= 2
        && plan.segments.items[seg_count - 1].kind == .AfterBlock
        && plan.segments.items[seg_count - 1].child_count == 0
        && plan.segments.items[seg_count - 2].kind == .BlockSegment
        && plan.segments.items[seg_count - 2].child_count > 0)
    {
        const cand_right = plan.child_ids.items[@as(usize, plan.segments.items[seg_count - 2].end_child_index - 1)];
        if (cand_right != first_ib_left_id && box_tree.isValid(cand_right)) {
            const cn_r = box_tree.nodes.items[@as(usize, cand_right)];
            if (cn_r.is_anonymous
                && cn_r.kind == .AnonymousBlock
                && cn_r.anonymous_reason == .InlineSplitContinuation
                && (found_pos + 1 < right_inline_end || br_inlineHasVisibleEdge(orig_inline.style, false)))
            {
                absorb_last_ib_right = true;
                last_ib_right_id = cand_right;
            }
        }
    }

    let seg_i: usize = 0;
    while (seg_i < seg_count) : (seg_i += 1) {
        const seg = plan.segments.items[seg_i];
        const is_first_seg: bool = seg_i == 0;
        const is_last_seg: bool = seg_i + 1 == seg_count;

        if (seg.kind == .BeforeBlock) {
            // Adjust principal inline box style to preserve inline-start border/padding/margin
            // and suppress inline-end edge at the split cut.
            {
                let p_inline = *box_tree.nodes.items[@as(usize, inline_box_id)];
                const is_rtl_ib = p_inline.style.taffy_style.direction == .Rtl;
                applyIbSplitBorderEdges(*p_inline.style, seg.edges);
                if (!seg.edges.has_inline_start_border) {
                    if (is_rtl_ib) { p_inline.ib_open_right = true; } else { p_inline.ib_open_left = true; }
                }
                if (!seg.edges.has_inline_end_border) {
                    if (is_rtl_ib) { p_inline.ib_open_left = true; } else { p_inline.ib_open_right = true; }
                }
                p_inline.establishes_ifc = false;
                p_inline.formatting_context = .None;
            }

            let ci: u32 = seg.start_child_index;
            while (ci < seg.end_child_index) : (ci += 1) {
                box_tree.appendChild(inline_box_id, plan.child_ids.items[@as(usize, ci)]);
            }
            if (is_first_seg && absorb_first_ib_left && box_tree.isValid(first_ib_left_id)) {
                let absorbed = ManagedVec<u32>.init(allocator);
                defer absorbed.deinit();
                let ac = box_tree.nodes.items[@as(usize, first_ib_left_id)].first_child;
                while (ac != NULL_BOX_ID && box_tree.isValid(ac)) {
                    const nxt_ac = box_tree.nodes.items[@as(usize, ac)].next_sibling;
                    absorbed.push(ac)?;
                    if (nxt_ac == ac) break;
                    ac = nxt_ac;
                }
                box_tree.clearChildren(first_ib_left_id);
                for (aid of absorbed.items) {
                    box_tree.appendChild(inline_box_id, aid);
                }
            }

            const skip_empty_left: bool = seg.child_count == 0
                && !(is_first_seg && absorb_first_ib_left)
                && left_inline_start == found_pos
                && !br_inlineHasVisibleEdge(orig_inline.style, true);
            if (!skip_empty_left) {
                // Create left anonymous block carrier holding any preceding inline siblings + leading fragment.
                const left_anon_id = box_tree.allocNode(BoxNode{
                    dom_node: NULL_NODE,
                    kind: .AnonymousBlock,
                    style: anon_block_style,
                    is_anonymous: true,
                    establishes_ifc: true,
                    tag_name: "#ib-anon-left",
                    owner_dom_node: owner_dom,
                    anonymous_reason: .MixedFlowInlineRun,
                    formatting_context: .Inline,
                })?;
                summary.left_anon_block_id = left_anon_id;
                summary.anonymous_blocks_created += 1;

                // Attach preceding inline siblings of `inline_box_id` into `left_anon_id`.
                let li: usize = left_inline_start;
                while (li < found_pos) : (li += 1) {
                    box_tree.appendChild(left_anon_id, parent_children.items[li]);
                }
                box_tree.appendChild(left_anon_id, inline_box_id);
                new_parent_children.push(left_anon_id)?;
            }
        } else if (seg.kind == .BlockSegment) {
            // Promote each block-level child directly into `parent_block_id`,
            // recording `owner_dom_node` for containing-block / CSSOM ancestry.
            let bi: u32 = seg.start_child_index;
            while (bi < seg.end_child_index) : (bi += 1) {
                const blk_id = plan.child_ids.items[@as(usize, bi)];
                if (absorb_first_ib_left && seg_i == 1 && bi == seg.start_child_index && blk_id == first_ib_left_id) {
                    continue;
                }
                if (absorb_last_ib_right && seg_i + 2 == seg_count && bi + 1 == seg.end_child_index && blk_id == last_ib_right_id) {
                    continue;
                }
                if (box_tree.isValid(blk_id)) {
                    let p_blk = *box_tree.nodes.items[@as(usize, blk_id)];
                    if (p_blk.owner_dom_node == NULL_NODE || p_blk.owner_dom_node == p_blk.dom_node) {
                        p_blk.owner_dom_node = owner_dom;
                    }
                    new_parent_children.push(blk_id)?;
                    summary.promoted_block_count += 1;
                }
            }
        } else {
            const skip_empty_right: bool = seg.child_count == 0
                && !(is_last_seg && absorb_last_ib_right)
                && (!is_last_seg || found_pos + 1 == right_inline_end)
                && !br_inlineHasVisibleEdge(orig_inline.style, false);
            if (!skip_empty_right) {
                // `AfterBlock`: allocate an inline continuation box inheriting `orig_inline.style`
                // with split-edge borders adjusted (middle vs trailing fragment), wrapped in an
                // anonymous block carrier.
                const cont_id = box_tree.allocNode(BoxNode{
                    dom_node: NULL_NODE,
                    kind: .AnonymousInline,
                    style: orig_inline.style,
                    is_anonymous: true,
                    establishes_ifc: false,
                    tag_name: orig_inline.tag_name,
                    owner_dom_node: owner_dom,
                    anonymous_reason: .InlineSplitContinuation,
                    formatting_context: .None,
                })?;
                {
                    let p_cont = *box_tree.nodes.items[@as(usize, cont_id)];
                    const is_rtl_c = p_cont.style.taffy_style.direction == .Rtl;
                    applyIbSplitBorderEdges(*p_cont.style, seg.edges);
                    if (!seg.edges.has_inline_start_border) {
                        if (is_rtl_c) { p_cont.ib_open_right = true; } else { p_cont.ib_open_left = true; }
                    }
                    if (!seg.edges.has_inline_end_border) {
                        if (is_rtl_c) { p_cont.ib_open_left = true; } else { p_cont.ib_open_right = true; }
                    }
                }
                summary.continuation_count += 1;

                if (is_last_seg && absorb_last_ib_right && box_tree.isValid(last_ib_right_id)) {
                    let absorbed_r = ManagedVec<u32>.init(allocator);
                    defer absorbed_r.deinit();
                    let ar = box_tree.nodes.items[@as(usize, last_ib_right_id)].first_child;
                    while (ar != NULL_BOX_ID && box_tree.isValid(ar)) {
                        const nxt_ar = box_tree.nodes.items[@as(usize, ar)].next_sibling;
                        absorbed_r.push(ar)?;
                        if (nxt_ar == ar) break;
                        ar = nxt_ar;
                    }
                    box_tree.clearChildren(last_ib_right_id);
                    for (aid of absorbed_r.items) {
                        box_tree.appendChild(cont_id, aid);
                    }
                }
                let ci: u32 = seg.start_child_index;
                while (ci < seg.end_child_index) : (ci += 1) {
                    box_tree.appendChild(cont_id, plan.child_ids.items[@as(usize, ci)]);
                }

                const right_anon_id = box_tree.allocNode(BoxNode{
                    dom_node: NULL_NODE,
                    kind: .AnonymousBlock,
                    style: anon_block_style,
                    is_anonymous: true,
                    establishes_ifc: true,
                    tag_name: if (is_last_seg) "#ib-anon-right" else "#ib-anon-mid",
                    owner_dom_node: owner_dom,
                    anonymous_reason: .InlineSplitContinuation,
                    formatting_context: .Inline,
                })?;
                if (is_last_seg) {
                    summary.right_anon_block_id = right_anon_id;
                }
                summary.anonymous_blocks_created += 1;

                box_tree.appendChild(right_anon_id, cont_id);

                // On the final trailing anonymous block, append any trailing inline siblings
                // that originally followed `inline_box_id` in `parent_block_id`.
                if (is_last_seg) {
                    let ri: usize = found_pos + 1;
                    while (ri < right_inline_end) : (ri += 1) {
                        box_tree.appendChild(right_anon_id, parent_children.items[ri]);
                    }
                }
                new_parent_children.push(right_anon_id)?;
            }
        }

        // Suppress unused warning on is_first_seg in debug builds.
        if (is_first_seg && summary.left_anon_block_id == NULL_BOX_ID) {
            summary.left_anon_block_id = NULL_BOX_ID;
        }
    }

    // 3. Preserve all parent children strictly after `right_inline_end`.
    let post_idx: usize = right_inline_end;
    while (post_idx < parent_children.items.len) : (post_idx += 1) {
        new_parent_children.push(parent_children.items[post_idx])?;
    }

    // Re-attach rewritten children to `parent_block_id` and mark parent as BFC (no direct IFC).
    box_tree.attachChildrenSlice(parent_block_id, new_parent_children.items);
    let p_parent = *box_tree.nodes.items[@as(usize, parent_block_id)];
    p_parent.establishes_ifc = false;
    if (p_parent.formatting_context == .Inline || p_parent.formatting_context == .None) {
        p_parent.formatting_context = .Block;
    }

    summary.split_performed = true;
    return summary;
}

/// Walks the entire `BoxTree` bottom-up and performs CSS 2.1 §9.2.1.1 IB-Split on every
/// inline box containing block-level in-flow children.
/// Handles arbitrarily nested block-in-inline structures by iterating to a fixed point
/// (bounded by `MAX_RETAINED_TRAVERSAL_DEPTH` passes).
pub fn normalizeBlockInInlineTree(
    allocator: std.mem.Allocator,
    box_tree: *BoxTree,
): IbSplitTreeStats! {
    let stats = IbSplitTreeStats{};
    if (!box_tree.isValid(box_tree.root)) {
        return stats;
    }

    let pass: u32 = 0;
    while (pass < 16) : (pass += 1) {
        let candidates = ManagedVec<u32>.init(allocator);
        defer candidates.deinit();
        let candidate_parents = ManagedVec<u32>.init(allocator);
        defer candidate_parents.deinit();

        // Collect all inline boxes needing IB-Split in post-order (deepest first).
        br_collectIbCandidatesPostOrder(
            allocator,
            box_tree,
            box_tree.root,
            NULL_BOX_ID,
            0,
            &candidates,
            &candidate_parents,
        )?;

        if (candidates.items.len == 0) {
            break;
        }

        let splits_in_pass: u32 = 0;
        let i: usize = 0;
        while (i < candidates.items.len) : (i += 1) {
            const inline_id = candidates.items[i];
            const parent_id = candidate_parents.items[i];
            if (parent_id == NULL_BOX_ID || !box_tree.isValid(parent_id) || !box_tree.isValid(inline_id)) {
                continue;
            }
            // Verify parent link is still intact after earlier splits in this pass.
            if (box_tree.nodes.items[@as(usize, inline_id)].parent != parent_id) {
                continue;
            }
            const res = splitBlockInInlineDetailed(allocator, box_tree, parent_id, inline_id)?;
            if (res.split_performed) {
                splits_in_pass += 1;
                stats.splits_performed += 1;
                stats.anonymous_blocks_created += res.anonymous_blocks_created;
                stats.continuations_created += res.continuation_count;
                stats.promoted_blocks_total += res.promoted_block_count;
            }
        }

        if (splits_in_pass == 0) {
            break;
        }
    }

    return stats;
}

fn br_collectIbCandidatesPostOrder(
    allocator: std.mem.Allocator,
    box_tree: *const BoxTree,
    box_id: u32,
    parent_id: u32,
    depth: u32,
    out_inline: *ManagedVec<u32>,
    out_parent: *ManagedVec<u32>,
)! {
    if (!box_tree.isValid(box_id) || depth > MAX_RETAINED_TRAVERSAL_DEPTH) {
        return;
    }
    let cur: u32 = box_tree.nodes.items[@as(usize, box_id)].first_child;
    while (cur != NULL_BOX_ID && box_tree.isValid(cur)) {
        br_collectIbCandidatesPostOrder(allocator, box_tree, cur, box_id, depth + 1, out_inline, out_parent)?;
        cur = box_tree.nodes.items[@as(usize, cur)].next_sibling;
    }

    if (parent_id != NULL_BOX_ID && detectBlockInInline(box_tree, box_id)) {
        // Only split when the parent is a block/flow/flex/grid container or another inline
        // (for nested inline-in-inline, splitting lifts the block to the enclosing inline
        // and the next fixed-point pass lifts it again to the enclosing block).
        out_inline.push(box_id)?;
        out_parent.push(parent_id)?;
    }
}

// ============================================================================
// Deterministic Normalized Box Tree Projection (`normalize.rs`)
// ============================================================================

/// Value-type summary of one normalized box node (allocation-ID-free, `normalize.rs`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct NormalizedBoxSummary {
    box_kind: BoxKind = .Block,
    display: LayoutDisplay = .Block,
    anonymous_reason: AnonymousReason = .None,
    formatting_context: FormattingContextKind = .None,
    out_of_flow: bool = false,
    is_anonymous: bool = false,
    dom_node: u32 = NULL_NODE,
    owner_dom_node: u32 = NULL_NODE,
    child_count: u32 = 0,
    depth: u32 = 0,
}

/// Projects a single `BoxNode` into an allocation-ID-free `NormalizedBoxSummary`.
pub fn summarizeBoxNode(box_tree: *const BoxTree, box_id: u32, depth: u32): NormalizedBoxSummary {
    if (!box_tree.isValid(box_id)) {
        return NormalizedBoxSummary{};
    }
    const n = box_tree.nodes.items[@as(usize, box_id)];
    const fc = br_effectiveFormattingContext(&n);
    return NormalizedBoxSummary{
        box_kind: n.kind,
        display: n.style.display,
        anonymous_reason: n.anonymous_reason,
        formatting_context: fc,
        out_of_flow: n.style.out_of_flow,
        is_anonymous: n.is_anonymous,
        dom_node: n.dom_node,
        owner_dom_node: n.owner_dom_node,
        child_count: @intCast(box_tree.childCount(box_id)),
        depth: depth,
    };
}

/// Computes the effective `FormattingContextKind` for normalized output (`normalize.rs L77-126`).
fn br_effectiveFormattingContext(n: *const BoxNode): FormattingContextKind {
    if (n.establishes_ifc) {
        return .Inline;
    }
    if (n.style.display.isFlexContainer()) {
        return .Flex;
    }
    if (n.style.display.isGridContainer()) {
        return .Grid;
    }
    if (n.style.display.isTable()) {
        return .Table;
    }
    switch (n.kind) {
        .Table, .TableRowGroup, .TableRow => return .Table,
        .Block, .AnonymousBlock, .TableCell, .TableCaption => return .Block,
        .Inline, .AnonymousInline, .Text, .Replaced, .ListMarker, .GeneratedContent => return .None,
    }
}

/// Formats a deterministic, allocation-ID-free text representation of `BoxTree`
/// matching `normalize.rs::Display for NormalizedBoxTree`.
pub fn formatNormalizedBoxTree(
    allocator: std.mem.Allocator,
    box_tree: *const BoxTree,
): ([]u8)! {
    let out = OwnedBytes.init(allocator);
    defer out.deinit();

    out.appendSlice("box-tree-schema=")?;
    br_appendU32Decimal(allocator, &out, NORMALIZED_BOX_TREE_SCHEMA_VERSION)?;
    out.appendByte('\n')?;

    if (!box_tree.isValid(box_tree.root)) {
        return out.toOwnedSlice();
    }

    let path_buf = ManagedVec<u32>.init(allocator);
    defer path_buf.deinit();
    path_buf.push(0)?;

    br_formatBoxNodeRecursive(allocator, box_tree, box_tree.root, &path_buf, 0, &out)?;
    return out.toOwnedSlice();
}

fn br_formatBoxNodeRecursive(
    allocator: std.mem.Allocator,
    box_tree: *const BoxTree,
    box_id: u32,
    path: *ManagedVec<u32>,
    depth: u32,
    out: *OwnedBytes,
)! {
    if (!box_tree.isValid(box_id) || depth > MAX_RETAINED_TRAVERSAL_DEPTH) {
        return;
    }

    let d: u32 = 0;
    while (d < depth) : (d += 1) {
        out.appendSlice("  ")?;
    }

    const n = box_tree.nodes.items[@as(usize, box_id)];
    out.appendSlice(n.kind.debugName())?;
    out.appendSlice(" path=")?;
    let pi: usize = 0;
    while (pi < path.items.len) : (pi += 1) {
        if (pi > 0) {
            out.appendByte('/')?;
        }
        br_appendU32Decimal(allocator, out, path.items[pi])?;
    }

    out.appendSlice(" display=")?;
    out.appendSlice(n.style.display.debugName())?;

    if (n.tag_name.len > 0) {
        out.appendSlice(" tag=")?;
        out.appendSlice(n.tag_name)?;
    }
    if (n.anonymous_reason != .None) {
        out.appendSlice(" anonymous=")?;
        out.appendSlice(n.anonymous_reason.debugName())?;
    }
    const fc = br_effectiveFormattingContext(&n);
    if (fc != .None) {
        out.appendSlice(" fc=")?;
        out.appendSlice(fc.debugName())?;
    }
    if (n.style.out_of_flow) {
        out.appendSlice(" out-of-flow")?;
    }
    if (n.kind == .Text && n.text_slice.len > 0) {
        out.appendSlice(" text=\"")?;
        out.appendSlice(n.text_slice)?;
        out.appendByte('"')?;
    }
    out.appendByte('\n')?;

    let child_idx: u32 = 0;
    let cur: u32 = n.first_child;
    while (cur != NULL_BOX_ID && box_tree.isValid(cur)) {
        path.push(child_idx)?;
        br_formatBoxNodeRecursive(allocator, box_tree, cur, path, depth + 1, out)?;
        * = path.pop();
        child_idx += 1;
        cur = box_tree.nodes.items[@as(usize, cur)].next_sibling;
    }
}

// ============================================================================
// Part 3: Incremental Retained Box Tree Builder & Subtree Reuse
//         (1:1 port of builder/retained.rs)
// ============================================================================

/// Retained identity and content/style fingerprint for one DOM node across layout generations.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct RetainedNodeKey {
    dom_node: u32 = NULL_NODE,
    structural_hash: u64 = 0,
    style_hash: u64 = 0,
    child_count: u32 = 0,

    fn matches(other: RetainedNodeKey): bool {
        return _.dom_node == other.dom_node
            && _.structural_hash == other.structural_hash
            && _.style_hash == other.style_hash
            && _.child_count == other.child_count;
    }

    fn styleOnlyChanged(other: RetainedNodeKey): bool {
        return _.dom_node == other.dom_node
            && _.structural_hash == other.structural_hash
            && _.child_count == other.child_count
            && _.style_hash != other.style_hash;
    }
}

/// Telemetry counters recorded by each `RetainedBoxBuilder.buildOrReuse` pass.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct RetainedReuseStats {
    total_nodes: u32 = 0,
    reused_subtrees: u32 = 0,
    rebuilt_subtrees: u32 = 0,
    ib_splits_performed: u32 = 0,
    anonymous_boxes_created: u32 = 0,

    static fn zero(): RetainedReuseStats {
        return RetainedReuseStats{
            total_nodes: 0,
            reused_subtrees: 0,
            rebuilt_subtrees: 0,
            ib_splits_performed: 0,
            anonymous_boxes_created: 0,
        };
    }

    /// Returns reuse ratio in `[0.0, 1.0]` across total processed DOM nodes.
    fn reuseRatio(): f32 {
        if (_.total_nodes == 0) {
            return 0.0;
        }
        return @as(f32, @floatFromInt(_.reused_subtrees)) / @as(f32, @floatFromInt(_.total_nodes));
    }
}

/// Refresh eligibility classification for a retained `BoxNode` (`builder/retained.rs::can_refresh_box`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum RetainedRefreshEligibility: u8 {
    Eligible = 0,
    RootMismatch = 1,
    OutOfFlowOrFloated = 2,
    ReplacedOrFormControl = 3,
    DisplayNoneOrContents = 4,
    TableFixedOrCollapsed = 5,
    StructuralSemanticsChanged = 6,
    SplitInlineSource = 7,

    fn isEligible(): bool {
        return _ == .Eligible;
    }

    fn debugName(): string {
        switch (_) {
            .Eligible => return "eligible",
            .RootMismatch => return "root-mismatch",
            .OutOfFlowOrFloated => return "out-of-flow-or-floated",
            .ReplacedOrFormControl => return "replaced-or-form-control",
            .DisplayNoneOrContents => return "display-none-or-contents",
            .TableFixedOrCollapsed => return "table-fixed-or-collapsed",
            .StructuralSemanticsChanged => return "structural-semantics-changed",
            .SplitInlineSource => return "split-inline-source",
        }
    }
}

/// Narrowed positioned-scope boundary selected for fast-path incremental refresh
/// (`builder/retained.rs::select_positioned_scope`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct RetainedPositionedScope {
    root_box_id: u32 = NULL_BOX_ID,
    root_dom_node: u32 = NULL_NODE,
    member_count: u32 = 0,
    valid: bool = false,

    static fn none(): RetainedPositionedScope {
        return RetainedPositionedScope{
            root_box_id: NULL_BOX_ID,
            root_dom_node: NULL_NODE,
            member_count: 0,
            valid: false,
        };
    }
}

/// Per-node structural and style diff record between previous and current retained generations.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct RetainedSubtreeDiff {
    dom_node: u32 = NULL_NODE,
    prev_structural_hash: u64 = 0,
    next_structural_hash: u64 = 0,
    prev_style_hash: u64 = 0,
    next_style_hash: u64 = 0,
    structure_changed: bool = false,
    style_changed: bool = false,
    can_reuse: bool = false,
}

// ============================================================================
// FNV-1a 64-bit Deterministic Hashing Helpers
// ============================================================================

fn br_fnvMixByte(h: u64, b: u8): u64 {
    return (h ^ @as(u64, b)) *% FNV1A_64_PRIME;
}

fn br_fnvMixU32(h: u64, v: u32): u64 {
    let acc: u64 = br_fnvMixByte(h, @as(u8, @intCast(v & 0xFF)));
    acc = br_fnvMixByte(acc, @as(u8, @intCast((v >> 8) & 0xFF)));
    acc = br_fnvMixByte(acc, @as(u8, @intCast((v >> 16) & 0xFF)));
    return br_fnvMixByte(acc, @as(u8, @intCast((v >> 24) & 0xFF)));
}

fn br_fnvMixU64(h: u64, v: u64): u64 {
    const lo: u32 = @intCast(v & 0xFFFF_FFFF);
    const hi: u32 = @intCast((v >> 32) & 0xFFFF_FFFF);
    return br_fnvMixU32(br_fnvMixU32(h, lo), hi);
}

fn br_fnvMixF32(h: u64, v: f32): u64 {
    const bits: u32 = @bitCast(if (v == 0.0) @as(f32, 0.0) else v);
    return br_fnvMixU32(h, bits);
}

fn br_fnvMixBytes(h: u64, bytes: []const u8): u64 {
    let acc: u64 = br_fnvMixU32(h, @intCast(bytes.len));
    let i: usize = 0;
    while (i < bytes.len) : (i += 1) {
        acc = br_fnvMixByte(acc, bytes[i]);
    }
    return acc;
}

/// Safe lookup of `stylo.ComputedValues` for `dom_node`, returning `&BR_DEFAULT_INITIAL_CV`
/// when out of range.
fn br_getComputedValues(styles: []const stylo.ComputedValues, dom_node: u32): *const stylo.ComputedValues {
    const idx: usize = @as(usize, dom_node);
    if (idx < styles.len) {
        return &styles[idx];
    }
    return &BR_DEFAULT_INITIAL_CV;
}

/// Computes a deterministic 64-bit fingerprint over layout-relevant `stylo.ComputedValues` fields
/// (display, position, float, clear, overflow, sizing, margin/padding/border, font-size, visibility).
pub fn computeStyleHash(cv: *const stylo.ComputedValues): u64 {
    let h: u64 = FNV1A_64_OFFSET_BASIS;
    const disp = classifyDisplay(cv);
    const pos = classifyPosition(cv);
    h = br_fnvMixByte(h, @intFromEnum(disp));
    h = br_fnvMixByte(h, @intFromEnum(pos));
    h = br_fnvMixByte(h, @intFromEnum(cv.box.box_sizing));
    h = br_fnvMixByte(h, @intFromEnum(cv.box.float_mode));
    h = br_fnvMixByte(h, @intFromEnum(cv.box.clear_mode));
    h = br_fnvMixByte(h, @intFromEnum(cv.box.overflow_x));
    h = br_fnvMixByte(h, @intFromEnum(cv.box.overflow_y));
    h = br_fnvMixByte(h, @intFromEnum(cv.inherited_box.direction));
    h = br_fnvMixByte(h, @intFromEnum(cv.inherited_box.visibility));
    h = br_fnvMixByte(h, @intFromEnum(cv.flex_grid.flex_direction));
    h = br_fnvMixByte(h, @intFromEnum(cv.flex_grid.flex_wrap));
    h = br_fnvMixByte(h, @intFromEnum(cv.inherited_table.border_collapse));
    h = br_fnvMixByte(h, @intFromEnum(cv.inherited_table.caption_side));

    // Mix sizing and box-model numeric edges.
    h = br_fnvMixF32(h, cv.mpb.padding_top_px);
    h = br_fnvMixF32(h, cv.mpb.padding_right_px);
    h = br_fnvMixF32(h, cv.mpb.padding_bottom_px);
    h = br_fnvMixF32(h, cv.mpb.padding_left_px);
    h = br_fnvMixF32(h, cv.mpb.border_top_width_px);
    h = br_fnvMixF32(h, cv.mpb.border_right_width_px);
    h = br_fnvMixF32(h, cv.mpb.border_bottom_width_px);
    h = br_fnvMixF32(h, cv.mpb.border_left_width_px);
    h = br_fnvMixF32(h, cv.inherited_font.font_size_px);
    h = br_fnvMixF32(h, cv.effects.opacity);
    return h;
}

/// Evaluates whether an existing `BoxNode` is eligible for in-place retained refresh
/// (1:1 port of `builder/retained.rs::can_refresh_box`).
pub fn canRefreshBoxNode(box_node: *const BoxNode): RetainedRefreshEligibility {
    if (box_node.style.display == .None || box_node.style.display == .Contents) {
        return .DisplayNoneOrContents;
    }
    if (box_node.style.out_of_flow || box_node.style.taffy_style.float != .None) {
        return .OutOfFlowOrFloated;
    }
    if (box_node.kind == .Replaced || box_node.kind == .ListMarker || box_node.kind == .GeneratedContent) {
        return .ReplacedOrFormControl;
    }
    if (box_node.anonymous_reason == .InlineSplitContinuation) {
        return .SplitInlineSource;
    }
    if (box_node.kind == .Table) {
        if (box_node.style.taffy_style.table_layout == .Fixed
            || box_node.style.taffy_style.border_collapse == .Collapse)
        {
            return .TableFixedOrCollapsed;
        }
    }
    if (!canRetainBox(box_node)) {
        return .StructuralSemanticsChanged;
    }
    return .Eligible;
}

/// Checks whether the root box of a `BoxTree` can be retained across passes
/// (`builder/retained.rs::can_retain_root`).
pub fn canRetainRootBox(tree: *const BoxTree): bool {
    if (!tree.isValid(tree.root)) {
        return false;
    }
    const root_box = &tree.nodes.items[@as(usize, tree.root)];
    if (root_box.dom_node == NULL_NODE) {
        return false;
    }
    return canRefreshBoxNode(root_box).isEligible();
}

// ============================================================================
// Dirty Box Path Tracker (`builder/retained.rs::DirtyBoxPaths`)
// ============================================================================

/// Tracks ancestor dirty paths and dirty subtrees across DOM node indices so clean branches
/// can be pruned in O(1) without descending (`builder/retained.rs::DirtyBoxPaths`).
pub struct DirtyBoxPathTracker {
    dirty_paths: ManagedVec<u8>,
    dirty_subtrees: ManagedVec<u8>,
    allocator: std.mem.Allocator,

    static fn init(allocator: std.mem.Allocator): DirtyBoxPathTracker {
        return DirtyBoxPathTracker{
            dirty_paths: ManagedVec<u8>.init(allocator),
            dirty_subtrees: ManagedVec<u8>.init(allocator),
            allocator: allocator,
        };
    }

    fn deinit(*_) {
        _.dirty_paths.deinit();
        _.dirty_subtrees.deinit();
    }

    fn resetForDoc(*_, node_count: usize)! {
        _.dirty_paths.clearRetainingCapacity();
        _.dirty_subtrees.clearRetainingCapacity();
        _.dirty_paths.reserve(node_count)?;
        _.dirty_subtrees.reserve(node_count)?;
        let i: usize = 0;
        while (i < node_count) : (i += 1) {
            _.dirty_paths.push(0)?;
            _.dirty_subtrees.push(0)?;
        }
    }

    fn markPath(*_, doc: *const Document, start_node: u32) {
        let cur: u32 = start_node;
        let guard: u32 = 0;
        while (cur != NULL_NODE && @as(usize, cur) < _.dirty_paths.items.len && guard < MAX_RETAINED_TRAVERSAL_DEPTH) : (guard += 1) {
            const idx: usize = @as(usize, cur);
            if (_.dirty_paths.items[idx] != 0) {
                break;
            }
            _.dirty_paths.items[idx] = 1;
            if (cur == doc.root_element) {
                break;
            }
            cur = doc.nodes.items[idx].parent;
        }
    }

    fn collectChanges(*_, doc: *const Document, changes: []const LayoutSourceChange)! {
        _.resetForDoc(doc.nodes.items.len)?;
        let i: usize = 0;
        while (i < changes.len) : (i += 1) {
            const ch = changes[i];
            if (ch.dom_node == NULL_NODE || @as(usize, ch.dom_node) >= doc.nodes.items.len) {
                continue;
            }
            if (ch.kind == .Subtree) {
                _.dirty_subtrees.items[@as(usize, ch.dom_node)] = 1;
            }
            _.markPath(doc, ch.dom_node);
        }
    }

    fn isPathDirty(dom_node: u32): bool {
        const idx: usize = @as(usize, dom_node);
        return dom_node != NULL_NODE && idx < _.dirty_paths.items.len && _.dirty_paths.items[idx] != 0;
    }

    fn isSubtreeDirty(dom_node: u32): bool {
        const idx: usize = @as(usize, dom_node);
        return dom_node != NULL_NODE && idx < _.dirty_subtrees.items.len && _.dirty_subtrees.items[idx] != 0;
    }
}

// ============================================================================
// Incremental Retained Box Tree Builder (`builder/retained.rs`)
// ============================================================================

/// Incremental retained box-tree builder maintaining per-DOM-node structural and style
/// fingerprints across generations, computing exact reuse vs rebuild counts, and running
/// CSS 2.1 §9.2.1.1 IB-Split normalization on every built tree.
pub struct RetainedBoxBuilder {
    allocator: std.mem.Allocator,
    prev_keys: ManagedVec<RetainedNodeKey>,
    last_stats: RetainedReuseStats = RetainedReuseStats{},
    generation: u64 = 0,

    static fn init(allocator: std.mem.Allocator): RetainedBoxBuilder {
        return RetainedBoxBuilder{
            allocator: allocator,
            prev_keys: ManagedVec<RetainedNodeKey>.init(allocator),
            last_stats: RetainedReuseStats.zero(),
            generation: 0,
        };
    }

    fn deinit(*_) {
        _.prev_keys.deinit();
    }

    /// Clears all retained keys and resets generation telemetry.
    fn reset(*_) {
        _.prev_keys.clearRetainingCapacity();
        _.last_stats = RetainedReuseStats.zero();
        _.generation = 0;
    }

    /// Looks up the retained key recorded for `dom_node` in the previous generation.
    fn findPreviousKey(dom_node: u32): RetainedNodeKey? {
        const idx: usize = @as(usize, dom_node);
        if (dom_node != NULL_NODE && idx < _.prev_keys.items.len) {
            const candidate = _.prev_keys.items[idx];
            if (candidate.dom_node == dom_node) {
                return candidate;
            }
        }
        return null;
    }

    /// Computes a deterministic 64-bit structural + style hash for `dom_node` in `doc`
    /// combining node type, tag name, text content, child count, direct child IDs/tags,
    /// intrinsic attribute hints, and layout-relevant computed style fields.
    fn computeNodeStructuralHash(
        doc: *const Document,
        styles: []const stylo.ComputedValues,
        dom_node: u32,
    ): u64 {
        if (dom_node == NULL_NODE || @as(usize, dom_node) >= doc.nodes.items.len) {
            return 0;
        }
        const node = &doc.nodes.items[@as(usize, dom_node)];
        let h: u64 = FNV1A_64_OFFSET_BASIS;
        h = br_fnvMixU32(h, dom_node);
        h = br_fnvMixByte(h, @intFromEnum(node.node_type));
        h = br_fnvMixU32(h, node.parent);
        h = br_fnvMixBytes(h, node.tag_name);

        if (node.node_type == .Text) {
            h = br_fnvMixBytes(h, node.text_content);
        } else if (node.node_type == .Element) {
            const form_kind = classifyFormControlKind(node);
            const replaced_kind = classifyReplacedSourceKind(node);
            h = br_fnvMixByte(h, @intFromEnum(form_kind));
            h = br_fnvMixByte(h, @intFromEnum(replaced_kind));
            const hints = extractIntrinsicHints(node, replaced_kind);
            h = br_fnvMixU32(h, hints.colspan);
            h = br_fnvMixU32(h, hints.rowspan);
            if (aw := hints.attr_width) {
                h = br_fnvMixF32(h, aw);
            }
            if (ah := hints.attr_height) {
                h = br_fnvMixF32(h, ah);
            }
            if (ls := hints.list_start) {
                h = br_fnvMixU32(h, @bitCast(ls));
            }
            if (lv := hints.list_value) {
                h = br_fnvMixU32(h, @bitCast(lv));
            }
            h = br_fnvMixByte(h, if (hints.list_reversed) 1 else 0);
        }

        // Hash ordered direct child list so child insertions, removals, and reorders invalidate.
        let child_count: u32 = 0;
        let cur: u32 = node.first_child;
        while (cur != NULL_NODE && @as(usize, cur) < doc.nodes.items.len) {
            child_count += 1;
            h = br_fnvMixU32(h, cur);
            h = br_fnvMixByte(h, @intFromEnum(doc.nodes.items[@as(usize, cur)].node_type));
            cur = doc.nodes.items[@as(usize, cur)].next_sibling;
        }
        h = br_fnvMixU32(h, child_count);

        // Incorporate node's computed style fingerprint.
        const style_h = computeStyleHash(br_getComputedValues(styles, dom_node));
        return br_fnvMixU64(h, style_h);
    }

    /// Computes a full retained key for `dom_node`.
    fn computeNodeKey(
        doc: *const Document,
        styles: []const stylo.ComputedValues,
        dom_node: u32,
    ): RetainedNodeKey {
        if (dom_node == NULL_NODE || @as(usize, dom_node) >= doc.nodes.items.len) {
            return RetainedNodeKey{};
        }
        let child_count: u32 = 0;
        let cur: u32 = doc.nodes.items[@as(usize, dom_node)].first_child;
        while (cur != NULL_NODE && @as(usize, cur) < doc.nodes.items.len) {
            child_count += 1;
            cur = doc.nodes.items[@as(usize, cur)].next_sibling;
        }
        const style_h = computeStyleHash(br_getComputedValues(styles, dom_node));
        const struct_h = _.computeNodeStructuralHash(doc, styles, dom_node);
        return RetainedNodeKey{
            dom_node: dom_node,
            structural_hash: struct_h,
            style_hash: style_h,
            child_count: child_count,
        };
    }

    /// Builds or reuses the normalized `BoxTree` for `doc` and `styles`:
    /// 1. Computes current `RetainedNodeKey` table for all live DOM nodes reachable from `root_element`.
    /// 2. Compares against `prev_keys` to accurately classify `reused_subtrees` vs `rebuilt_subtrees`.
    /// 3. Builds the Arena `BoxTree` via `buildBoxTree` and automatically performs CSS 2.1 §9.2.1.1
    ///    IB-Split normalization via `normalizeBlockInInlineTree`.
    /// 4. Counts anonymous boxes, replaces `prev_keys`, increments `generation`, updates `last_stats`,
    ///    and returns the normalized `BoxTree`.
    fn buildOrReuse(
        *_,
        doc: *const Document,
        styles: []const stylo.ComputedValues,
    ): BoxTree! {
        let stats = RetainedReuseStats.zero();
        const total_dom = doc.nodes.items.len;

        let next_keys = ManagedVec<RetainedNodeKey>.init(_.allocator);
        defer next_keys.deinit();
        next_keys.reserve(total_dom)?;
        let z: usize = 0;
        while (z < total_dom) : (z += 1) {
            next_keys.push(RetainedNodeKey{})?;
        }

        // Traverse reachable DOM nodes from root to compute keys and reuse vs rebuild counts.
        if (doc.root_element != NULL_NODE && @as(usize, doc.root_element) < total_dom) {
            let stack = ManagedVec<u32>.init(_.allocator);
            defer stack.deinit();
            stack.push(doc.root_element)?;

            while (stack.items.len > 0) {
                const dom_id = stack.pop().?;
                const idx: usize = @as(usize, dom_id);
                if (dom_id == NULL_NODE || idx >= total_dom) {
                    continue;
                }
                if (next_keys.items[idx].dom_node == dom_id) {
                    continue;
                }

                const key = _.computeNodeKey(doc, styles, dom_id);
                next_keys.items[idx] = key;
                stats.total_nodes += 1;

                if (prev := _.findPreviousKey(dom_id)) {
                    if (prev.matches(key)) {
                        stats.reused_subtrees += 1;
                    } else {
                        stats.rebuilt_subtrees += 1;
                    }
                } else {
                    stats.rebuilt_subtrees += 1;
                }

                let child = doc.nodes.items[idx].first_child;
                while (child != NULL_NODE && @as(usize, child) < total_dom) {
                    stack.push(child)?;
                    child = doc.nodes.items[@as(usize, child)].next_sibling;
                }
            }
        }

        // Build normalized BoxTree and run CSS 2.1 §9.2.1.1 IB-Split pass.
        let tree = buildBoxTree(_.allocator, doc, styles)?;
        errdefer tree.deinit();

        const ib_stats = normalizeBlockInInlineTree(_.allocator, &tree)?;
        stats.ib_splits_performed = ib_stats.splits_performed;

        // Count all anonymous boxes present in the resulting tree (skipping slot 0 sentinel).
        let anon_count: u32 = 0;
        let bi: usize = 1;
        while (bi < tree.nodes.items.len) : (bi += 1) {
            if (tree.nodes.items[bi].is_anonymous) {
                anon_count += 1;
            }
        }
        stats.anonymous_boxes_created = anon_count;

        // Commit next retained key table and bump generation counter.
        _.prev_keys.clearRetainingCapacity();
        _.prev_keys.appendSlice(next_keys.asSlice())?;
        _.generation += 1;
        _.last_stats = stats;

        return tree;
    }

    /// Change-aware variant of `buildOrReuse` that consults `DirtyBoxPathTracker` for targeted
    /// invalidation when the caller supplies explicit `LayoutSourceChange` deltas.
    fn buildOrReuseWithChanges(
        *_,
        doc: *const Document,
        styles: []const stylo.ComputedValues,
        changes: []const LayoutSourceChange,
    ): BoxTree! {
        if (changes.len == 0 && _.generation > 0) {
            return _.buildOrReuse(doc, styles);
        }

        let tracker = DirtyBoxPathTracker.init(_.allocator);
        defer tracker.deinit();
        tracker.collectChanges(doc, changes)?;

        // Invalidate previous keys along dirty paths / dirty subtrees so they are counted as rebuilt.
        let i: usize = 0;
        while (i < _.prev_keys.items.len) : (i += 1) {
            const dom_id = _.prev_keys.items[i].dom_node;
            if (dom_id != NULL_NODE && (tracker.isPathDirty(dom_id) || tracker.isSubtreeDirty(dom_id))) {
                _.prev_keys.items[i].structural_hash ^= 0x1;
            }
        }

        return _.buildOrReuse(doc, styles);
    }

    /// Selects a single positioned-scope boundary when all non-scroll changes fall inside one
    /// reusable out-of-flow positioned subtree (`builder/retained.rs::select_positioned_scope`).
    fn selectPositionedScope(
        doc: *const Document,
        tree: *const BoxTree,
        changes: []const LayoutSourceChange,
    ): RetainedPositionedScope {
        if (changes.len == 0 || !tree.isValid(tree.root)) {
            return RetainedPositionedScope.none();
        }
        let selected_root: u32 = NULL_BOX_ID;
        let i: usize = 0;
        while (i < changes.len) : (i += 1) {
            const ch = changes[i];
            if (ch.kind == .Scroll) {
                continue;
            }
            // Walk ancestors from `ch.dom_node` to find the nearest positioned out-of-flow box.
            let cur: u32 = ch.dom_node;
            let boundary: u32 = NULL_BOX_ID;
            let depth: u32 = 0;
            while (cur != NULL_NODE && @as(usize, cur) < doc.nodes.items.len && depth < MAX_RETAINED_TRAVERSAL_DEPTH) : (depth += 1) {
                const box_id = tree.boxForDom(cur);
                if (tree.isValid(box_id)) {
                    const b = tree.nodes.items[@as(usize, box_id)];
                    if (b.style.out_of_flow && hasIndependentChildStream(b.style.display)) {
                        boundary = box_id;
                        break;
                    }
                }
                if (cur == doc.root_element) {
                    break;
                }
                cur = doc.nodes.items[@as(usize, cur)].parent;
            }
            if (boundary == NULL_BOX_ID) {
                return RetainedPositionedScope.none();
            }
            if (selected_root == NULL_BOX_ID) {
                selected_root = boundary;
            } else if (selected_root != boundary) {
                return RetainedPositionedScope.none();
            }
        }

        if (!tree.isValid(selected_root)) {
            return RetainedPositionedScope.none();
        }
        const root_box = tree.nodes.items[@as(usize, selected_root)];
        if (root_box.dom_node == NULL_NODE) {
            return RetainedPositionedScope.none();
        }
        const members = br_countSubtreeBoxes(tree, selected_root, 0);
        return RetainedPositionedScope{
            root_box_id: selected_root,
            root_dom_node: root_box.dom_node,
            member_count: members,
            valid: true,
        };
    }

    /// Computes per-node diff entries comparing `doc` + `styles` against `prev_keys` without mutating state.
    fn diffAgainstPrevious(
        allocator: std.mem.Allocator,
        doc: *const Document,
        styles: []const stylo.ComputedValues,
    ): ManagedVec<RetainedSubtreeDiff>! {
        let diffs = ManagedVec<RetainedSubtreeDiff>.init(allocator);
        errdefer diffs.deinit();

        const total_dom = doc.nodes.items.len;
        let i: usize = 1;
        while (i < total_dom) : (i += 1) {
            const dom_id: u32 = @intCast(i);
            const next_key = _.computeNodeKey(doc, styles, dom_id);
            if (prev := _.findPreviousKey(dom_id)) {
                const s_chg = prev.structural_hash != next_key.structural_hash || prev.child_count != next_key.child_count;
                const st_chg = prev.style_hash != next_key.style_hash;
                diffs.push(RetainedSubtreeDiff{
                    dom_node: dom_id,
                    prev_structural_hash: prev.structural_hash,
                    next_structural_hash: next_key.structural_hash,
                    prev_style_hash: prev.style_hash,
                    next_style_hash: next_key.style_hash,
                    structure_changed: s_chg,
                    style_changed: st_chg,
                    can_reuse: !s_chg && !st_chg,
                })?;
            } else {
                diffs.push(RetainedSubtreeDiff{
                    dom_node: dom_id,
                    prev_structural_hash: 0,
                    next_structural_hash: next_key.structural_hash,
                    prev_style_hash: 0,
                    next_style_hash: next_key.style_hash,
                    structure_changed: true,
                    style_changed: true,
                    can_reuse: false,
                })?;
            }
        }
        return diffs;
    }
}

/// Counts total boxes in a `BoxTree` subtree rooted at `box_id` (bounded by `MAX_RETAINED_TRAVERSAL_DEPTH`).
fn br_countSubtreeBoxes(tree: *const BoxTree, box_id: u32, depth: u32): u32 {
    if (!tree.isValid(box_id) || depth > MAX_RETAINED_TRAVERSAL_DEPTH) {
        return 0;
    }
    let total: u32 = 1;
    let cur: u32 = tree.nodes.items[@as(usize, box_id)].first_child;
    while (cur != NULL_BOX_ID && tree.isValid(cur)) {
        total += br_countSubtreeBoxes(tree, cur, depth + 1);
        cur = tree.nodes.items[@as(usize, cur)].next_sibling;
    }
    return total;
}
