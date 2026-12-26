// Source: 1:1 port from _ref/moli/moli-layout/src/{style.rs, style/numeric.rs, stylo_to_parley.rs, anonymous_style.rs, containment.rs} | Synced: 2026-12-04
// Pure CP style bridge connecting cap:css/stylo ComputedValues -> taffy.Style + parley text styles
// + browser layout/containment/stacking-context/containing-block/transform semantics.

import * as stylo from "cap:css/stylo";
import * as taffy from "taffy";
import * as parley from "parley";
import { WebfontStyleMetrics } from "../css/font_face.cp";

// ============================================================================
// Constants
// ============================================================================

const SYNTHETIC_BOLD_THRESHOLD: f32 = 600.0;
const SCROLLBAR_WIDTH_AUTO_PX: f32 = 15.0;
const SCROLLBAR_WIDTH_THIN_PX: f32 = 8.0;
const MATRIX_EPSILON: f32 = 1.0e-7;

const BLACK_COLOR: stylo.RgbaColor = stylo.RgbaColor{ r: 0, g: 0, b: 0, a: 255 };
const TRANSPARENT_COLOR: stylo.RgbaColor = stylo.RgbaColor{ r: 0, g: 0, b: 0, a: 0 };
const DEFAULT_BORDER_COLORS: [4]stylo.RgbaColor = [
    BLACK_COLOR,
    BLACK_COLOR,
    BLACK_COLOR,
    BLACK_COLOR,
];

// ============================================================================
// LayoutDisplay
// ============================================================================

/// CSS display classification retained across box construction and Taffy lowering.
pub enum LayoutDisplay: u8 {
    None = 0,
    Contents = 1,
    Block = 2,
    Inline = 3,
    InlineBlock = 4,
    Flex = 5,
    InlineFlex = 6,
    Grid = 7,
    InlineGrid = 8,
    Table = 9,
    InlineTable = 10,
    TableRowGroup = 11,
    TableHeaderGroup = 12,
    TableFooterGroup = 13,
    TableRow = 14,
    TableColumnGroup = 15,
    TableColumn = 16,
    TableCell = 17,
    TableCaption = 18,
    ListItem = 19,
    FlowRoot = 20,
    InlineListItem = 21,

    fn debugName(): string {
        switch (_) {
            .None => return "none",
            .Contents => return "contents",
            .Block => return "block",
            .Inline => return "inline",
            .InlineBlock => return "inline-block",
            .Flex => return "flex",
            .InlineFlex => return "inline-flex",
            .Grid => return "grid",
            .InlineGrid => return "inline-grid",
            .Table => return "table",
            .InlineTable => return "inline-table",
            .TableRowGroup => return "table-row-group",
            .TableHeaderGroup => return "table-header-group",
            .TableFooterGroup => return "table-footer-group",
            .TableRow => return "table-row",
            .TableColumnGroup => return "table-column-group",
            .TableColumn => return "table-column",
            .TableCell => return "table-cell",
            .TableCaption => return "table-caption",
            .ListItem => return "list-item",
            .FlowRoot => return "flow-root",
            .InlineListItem => return "inline list-item",
        }
    }

    fn isInlineLevel(): bool {
        return _ == .Inline
            || _ == .InlineBlock
            || _ == .InlineFlex
            || _ == .InlineGrid
            || _ == .InlineTable
            || _ == .InlineListItem;
    }

    fn isInlineFlow(): bool {
        return _ == .Inline || _ == .InlineListItem;
    }

    fn isFlexContainer(): bool {
        return _ == .Flex || _ == .InlineFlex;
    }

    fn isGridContainer(): bool {
        return _ == .Grid || _ == .InlineGrid;
    }

    fn isListItem(): bool {
        return _ == .ListItem || _ == .InlineListItem;
    }

    fn isTable(): bool {
        return _ == .Table
            || _ == .InlineTable
            || _ == .TableCaption
            || _ == .TableRowGroup
            || _ == .TableHeaderGroup
            || _ == .TableFooterGroup
            || _ == .TableColumnGroup
            || _ == .TableColumn
            || _ == .TableRow
            || _ == .TableCell;
    }

    /// Internal table sections, columns, and rows that reject paint/layout containment
    /// per Blink's `IsEligibleForPaintOrLayoutContainment()`.
    fn isInternalTableContainmentIneligible(): bool {
        return _ == .TableRowGroup
            || _ == .TableHeaderGroup
            || _ == .TableFooterGroup
            || _ == .TableColumnGroup
            || _ == .TableColumn
            || _ == .TableRow;
    }
}

pub fn classifyDisplay(cv: *const stylo.ComputedValues): LayoutDisplay {
    switch (cv.box.display) {
        .None => return .None,
        .Contents => return .Contents,
        .Block => return .Block,
        .Inline => return .Inline,
        .InlineBlock => return .InlineBlock,
        .Flex => return .Flex,
        .InlineFlex => return .InlineFlex,
        .Grid => return .Grid,
        .InlineGrid => return .InlineGrid,
        .Table => return .Table,
        .TableRow => return .TableRow,
        .TableCell => return .TableCell,
        .ListItem => return .ListItem,
    }
}

pub fn toTaffyDisplay(d: LayoutDisplay): taffy.Display {
    switch (d) {
        .None => return .None,
        .Contents => return .Block,
        .Block, .Inline, .InlineBlock, .ListItem, .InlineListItem, .FlowRoot => return .Block,
        .Flex, .InlineFlex => return .Flex,
        .Grid, .InlineGrid => return .Grid,
        .Table, .InlineTable => return .Table,
        .TableRowGroup => return .TableRowGroup,
        .TableHeaderGroup => return .TableHeaderGroup,
        .TableFooterGroup => return .TableFooterGroup,
        .TableRow => return .TableRow,
        .TableCell => return .TableCell,
        .TableCaption => return .TableCaption,
        .TableColumnGroup, .TableColumn => return .None,
    }
}

// ============================================================================
// LayoutPosition
// ============================================================================

/// CSS positioning mode retained for browser containing-block and scrolling rules.
pub enum LayoutPosition: u8 {
    Static = 0,
    Relative = 1,
    Absolute = 2,
    Fixed = 3,
    Sticky = 4,

    fn debugName(): string {
        switch (_) {
            .Static => return "static",
            .Relative => return "relative",
            .Absolute => return "absolute",
            .Fixed => return "fixed",
            .Sticky => return "sticky",
        }
    }

    fn isPositioned(): bool {
        return _ != .Static;
    }

    fn isAbsolute(): bool {
        return _ == .Absolute;
    }

    fn isFixed(): bool {
        return _ == .Fixed;
    }

    fn isSticky(): bool {
        return _ == .Sticky;
    }

    fn isOutOfFlow(): bool {
        return _ == .Absolute || _ == .Fixed;
    }
}

pub fn classifyPosition(cv: *const stylo.ComputedValues): LayoutPosition {
    switch (cv.position.position) {
        .Static => return .Static,
        .Relative => return .Relative,
        .Absolute => return .Absolute,
        .Fixed => return .Fixed,
        .Sticky => return .Sticky,
    }
}

pub fn isOutOfFlow(p: LayoutPosition): bool {
    return p == .Absolute || p == .Fixed;
}

// ============================================================================
// LayoutTransform2D & Transformed Geometry Helpers
// ============================================================================

/// 2D point returned by `LayoutTransform2D.transformPoint`.
pub struct TransformPoint {
    x: f32 = 0.0,
    y: f32 = 0.0,
}

/// Axis-aligned bounding rect returned by `LayoutTransform2D.transformRect`.
pub struct TransformRect {
    x: f32 = 0.0,
    y: f32 = 0.0,
    width: f32 = 0.0,
    height: f32 = 0.0,
}

/// 6-element 2D affine matrix:
///   x' = a * x + c * y + e
///   y' = b * x + d * y + f
pub struct LayoutTransform2D {
    a: f32 = 1.0,
    b: f32 = 0.0,
    c: f32 = 0.0,
    d: f32 = 1.0,
    e: f32 = 0.0,
    f: f32 = 0.0,

    static fn identity(): LayoutTransform2D {
        return LayoutTransform2D{
            a: 1.0,
            b: 0.0,
            c: 0.0,
            d: 1.0,
            e: 0.0,
            f: 0.0,
        };
    }

    static fn fromMatrix6(m: [6]f32): LayoutTransform2D {
        return LayoutTransform2D{
            a: m[0],
            b: m[1],
            c: m[2],
            d: m[3],
            e: m[4],
            f: m[5],
        };
    }

    static fn translation(tx: f32, ty: f32): LayoutTransform2D {
        return LayoutTransform2D{
            a: 1.0,
            b: 0.0,
            c: 0.0,
            d: 1.0,
            e: tx,
            f: ty,
        };
    }

    static fn scale(sx: f32, sy: f32): LayoutTransform2D {
        return LayoutTransform2D{
            a: sx,
            b: 0.0,
            c: 0.0,
            d: sy,
            e: 0.0,
            f: 0.0,
        };
    }

    static fn rotation(radians: f32): LayoutTransform2D {
        const s: f32 = @sin(radians);
        const co: f32 = @cos(radians);
        return LayoutTransform2D{
            a: co,
            b: s,
            c: -s,
            d: co,
            e: 0.0,
            f: 0.0,
        };
    }

    fn isIdentity(): bool {
        return _.a == 1.0
            && _.b == 0.0
            && _.c == 0.0
            && _.d == 1.0
            && _.e == 0.0
            && _.f == 0.0;
    }

    fn isFinite(): bool {
        return std.math.isFinite(_.a)
            && std.math.isFinite(_.b)
            && std.math.isFinite(_.c)
            && std.math.isFinite(_.d)
            && std.math.isFinite(_.e)
            && std.math.isFinite(_.f);
    }

    /// Concatenates a child transform after this parent transform:
    /// maps child-local point by `child` first, then by `_`.
    fn concatenate(child: LayoutTransform2D): LayoutTransform2D {
        return LayoutTransform2D{
            a: _.a * child.a + _.c * child.b,
            b: _.b * child.a + _.d * child.b,
            c: _.a * child.c + _.c * child.d,
            d: _.b * child.c + _.d * child.d,
            e: _.a * child.e + _.c * child.f + _.e,
            f: _.b * child.e + _.d * child.f + _.f,
        };
    }

    fn inverse(): LayoutTransform2D? {
        const det: f32 = _.a * _.d - _.b * _.c;
        const abs_det: f32 = if (det < 0.0) -det else det;
        if (!std.math.isFinite(det) || abs_det <= MATRIX_EPSILON) {
            return null;
        }
        const inv: f32 = 1.0 / det;
        return LayoutTransform2D{
            a: _.d * inv,
            b: -_.b * inv,
            c: -_.c * inv,
            d: _.a * inv,
            e: (_.c * _.f - _.d * _.e) * inv,
            f: (_.b * _.e - _.a * _.f) * inv,
        };
    }

    fn transformPoint(x: f32, y: f32): TransformPoint {
        return TransformPoint{
            x: _.a * x + _.c * y + _.e,
            y: _.b * x + _.d * y + _.f,
        };
    }

    /// Maps the 4 corners of `(x, y, w, h)` and returns their axis-aligned bounding box.
    fn transformRect(x: f32, y: f32, w: f32, h: f32): TransformRect {
        const p0 = _.transformPoint(x, y);
        const p1 = _.transformPoint(x + w, y);
        const p2 = _.transformPoint(x + w, y + h);
        const p3 = _.transformPoint(x, y + h);

        let min_x: f32 = p0.x;
        let max_x: f32 = p0.x;
        let min_y: f32 = p0.y;
        let max_y: f32 = p0.y;

        if (p1.x < min_x) min_x = p1.x;
        if (p1.x > max_x) max_x = p1.x;
        if (p1.y < min_y) min_y = p1.y;
        if (p1.y > max_y) max_y = p1.y;

        if (p2.x < min_x) min_x = p2.x;
        if (p2.x > max_x) max_x = p2.x;
        if (p2.y < min_y) min_y = p2.y;
        if (p2.y > max_y) max_y = p2.y;

        if (p3.x < min_x) min_x = p3.x;
        if (p3.x > max_x) max_x = p3.x;
        if (p3.y < min_y) min_y = p3.y;
        if (p3.y > max_y) max_y = p3.y;

        return TransformRect{
            x: min_x,
            y: min_y,
            width: max_x - min_x,
            height: max_y - min_y,
        };
    }
}

// ============================================================================
// ContainmentFlags (from containment.rs & style.rs)
// ============================================================================

/// CSS `contain` flags normalized for formatting context, containing block, and stacking context queries.
pub struct ContainmentFlags {
    layout: bool = false,
    paint: bool = false,
    size: bool = false,
    inline_size: bool = false,
    style: bool = false,

    static fn none(): ContainmentFlags {
        return ContainmentFlags{};
    }

    static fn fromStylo(c: stylo.ContainmentStyle): ContainmentFlags {
        return ContainmentFlags{
            layout: c.contain_layout,
            paint: c.contain_paint,
            size: c.contain_size,
            inline_size: false,
            style: c.contain_style,
        };
    }

    /// Layout or paint containment establishes an independent formatting context.
    fn establishesFormattingContext(): bool {
        return _.layout || _.paint;
    }

    /// Layout or paint containment establishes an absolute and fixed containing block.
    fn establishesContainingBlock(): bool {
        return _.layout || _.paint;
    }

    /// Layout or paint containment establishes a stacking context.
    fn establishesStackingContext(): bool {
        return _.layout || _.paint;
    }

    /// Paint containment clips descendant ink/paint to the padding edge.
    fn clipsPaint(): bool {
        return _.paint;
    }

    /// Layout containment suppresses the box's baseline for baseline alignment.
    fn suppressesBaseline(): bool {
        return _.layout;
    }

    fn toTaffyContain(): taffy.Contain {
        let bits: u8 = 0;
        if (_.layout) bits |= @as(u8, 1);
        if (_.paint) bits |= @as(u8, 2);
        if (_.size) bits |= @as(u8, 4);
        if (_.inline_size) bits |= @as(u8, 8);
        if (_.style) bits |= @as(u8, 16);
        return taffy.Contain.fromBits(bits);
    }
}

// ============================================================================
// ParleyTextStyle & Stylo -> Parley Bridge (from stylo_to_parley.rs)
// ============================================================================

/// Shaping and inline-layout text style snapshot bridging `stylo.ComputedValues` to `parley`.
pub struct ParleyTextStyle {
    font_size: f32 = 16.0,
    line_height: parley.LineHeight = parley.LineHeight.NORMAL,
    line_height_px: f32 = 19.2,
    line_height_is_normal: bool = true,
    font_weight: parley.FontWeight = parley.FontWeight.NORMAL,
    font_style: parley.FontStyle = .Normal,
    color: stylo.RgbaColor = BLACK_COLOR,
    text_align: parley.Alignment = .Start,
    direction: parley.BaseDirection = .Ltr,
    text_transform: stylo.TextTransformKind = .None,
    white_space: stylo.WhiteSpaceKind = .Normal,
    white_space_collapse: parley.WhiteSpaceCollapse = .Collapse,
    text_wrap_mode: parley.TextWrapMode = .Wrap,
    word_break: parley.WordBreak = .Normal,
    overflow_wrap: parley.OverflowWrap = .Normal,
    letter_spacing: f32 = 0.0,
    word_spacing: f32 = 0.0,
    tab_size: f32 = 8.0,
    tab_size_is_length: bool = false,
    text_decoration_line: u8 = stylo.TEXT_DECORATION_NONE,
    text_decoration_style: stylo.TextDecorationStyleKind = .Solid,
    text_decoration_color: stylo.RgbaColor = BLACK_COLOR,
    synthetic_bold: bool = false,
    is_monospace: bool = false,
    line_break: u8 = 0,
    is_cjk_lang: bool = false,
    webfont: WebfontStyleMetrics = WebfontStyleMetrics{},
    wf_ascent_ratio: f32 = 0.0,
    wf_descent_ratio: f32 = 0.0,
    wf_line_gap_ratio: f32 = 0.0,

    static fn default(): ParleyTextStyle {
        return ParleyTextStyle{};
    }

    fn hasUnderline(): bool {
        return (_.text_decoration_line & stylo.TEXT_DECORATION_UNDERLINE) != 0;
    }

    fn hasOverline(): bool {
        return (_.text_decoration_line & stylo.TEXT_DECORATION_OVERLINE) != 0;
    }

    fn hasLineThrough(): bool {
        return (_.text_decoration_line & stylo.TEXT_DECORATION_LINE_THROUGH) != 0;
    }
}

fn sb_mapFontStyle(fs: stylo.FontStyleKind): parley.FontStyle {
    switch (fs) {
        .Normal => return parley.FontStyle.normal(),
        .Italic => return parley.FontStyle.italic(),
        .Oblique => return parley.FontStyle.oblique(14.0),
    }
}

fn sb_mapTextAlign(ta: stylo.TextAlignKind): parley.Alignment {
    switch (ta) {
        .Start => return .Start,
        .End => return .End,
        .Left => return .Left,
        .Right => return .Right,
        .Center => return .Center,
        .Justify => return .Justify,
    }
}

fn sb_mapBaseDirection(dir: stylo.Direction): parley.BaseDirection {
    switch (dir) {
        .Ltr => return .Ltr,
        .Rtl => return .Rtl,
    }
}

fn sb_mapWhiteSpaceCollapse(ws: stylo.WhiteSpaceKind): parley.WhiteSpaceCollapse {
    switch (ws) {
        .Normal, .NoWrap => return .Collapse,
        .Pre, .PreWrap => return .Preserve,
        .PreLine => return .PreserveBreaks,
    }
}

fn sb_mapTextWrapMode(ws: stylo.WhiteSpaceKind): parley.TextWrapMode {
    switch (ws) {
        .NoWrap, .Pre => return .NoWrap,
        .Normal, .PreWrap, .PreLine => return .Wrap,
    }
}

fn sb_mapWordBreak(wb: stylo.WordBreakKind): parley.WordBreak {
    switch (wb) {
        .Normal, .BreakWord => return .Normal,
        .BreakAll => return .BreakAll,
        .KeepAll => return .KeepAll,
    }
}

fn sb_mapOverflowWrap(ow: stylo.OverflowWrapKind, wb: stylo.WordBreakKind): parley.OverflowWrap {
    if (wb == .BreakWord && ow == .Normal) {
        return .BreakWord;
    }
    switch (ow) {
        .Normal => return .Normal,
        .BreakWord => return .BreakWord,
        .Anywhere => return .Anywhere,
    }
}

/// Converts a `stylo.ComputedValues` snapshot into a `ParleyTextStyle` for inline shaping and measurement.
pub fn styloToParleyStyle(cv: *const stylo.ComputedValues): ParleyTextStyle {
    const font_size: f32 = if (cv.inherited_font.font_size_px >= 0.0 && std.math.isFinite(cv.inherited_font.font_size_px)) cv.inherited_font.font_size_px else 16.0;
    const line_height_is_normal: bool = cv.inherited_font.line_height_is_normal;
    const raw_lh: f32 = cv.inherited_font.line_height_px;
    const line_height_px: f32 = if (!line_height_is_normal && raw_lh >= 0.0 && std.math.isFinite(raw_lh)) raw_lh else font_size * 1.2;
    const parley_lh: parley.LineHeight = if (line_height_is_normal)
        parley.LineHeight.NORMAL
    else
        parley.LineHeight.absolute(line_height_px);

    const weight_f32: f32 = @floatFromInt(cv.inherited_font.font_weight);
    const font_weight = parley.FontWeight.new(weight_f32);

    const letter_spacing: f32 = if (cv.text_extra.letter_spacing_px != 0.0)
        cv.text_extra.letter_spacing_px
    else
        cv.inherited_text.letter_spacing_px;
    const word_spacing: f32 = if (cv.text_extra.word_spacing_px != 0.0)
        cv.text_extra.word_spacing_px
    else
        cv.inherited_text.word_spacing_px;

    return ParleyTextStyle{
        font_size: font_size,
        line_height: parley_lh,
        line_height_px: line_height_px,
        line_height_is_normal: line_height_is_normal,
        font_weight: font_weight,
        font_style: sb_mapFontStyle(cv.inherited_font.font_style),
        color: cv.inherited_text.color,
        text_align: sb_mapTextAlign(cv.inherited_text.text_align),
        direction: sb_mapBaseDirection(cv.inherited_box.direction),
        text_transform: cv.text_extra.text_transform,
        white_space: cv.inherited_text.white_space,
        white_space_collapse: sb_mapWhiteSpaceCollapse(cv.inherited_text.white_space),
        text_wrap_mode: sb_mapTextWrapMode(cv.inherited_text.white_space),
        word_break: sb_mapWordBreak(cv.text_extra.word_break),
        overflow_wrap: sb_mapOverflowWrap(cv.text_extra.overflow_wrap, cv.text_extra.word_break),
        letter_spacing: letter_spacing,
        word_spacing: word_spacing,
        text_decoration_line: cv.text_extra.text_decoration_line,
        text_decoration_style: cv.text_extra.text_decoration_style,
        text_decoration_color: cv.text_extra.text_decoration_color,
        synthetic_bold: weight_f32 >= SYNTHETIC_BOLD_THRESHOLD,
    };
}

// ============================================================================
// Stylo -> Taffy Conversion Helpers (from style/numeric.rs & style.rs)
// ============================================================================

fn sb_dimToTaffyDimension(d: stylo.DimValue): taffy.Dimension {
    switch (d.kind) {
        .Auto => return taffy.Dimension.auto(),
        .Px => return taffy.Dimension.length(d.value),
        .Percent => return taffy.Dimension.percent(d.value / 100.0),
    }
}

fn sb_dimToTaffyLpa(d: stylo.DimValue): taffy.LengthPercentageAuto {
    switch (d.kind) {
        .Auto => return taffy.LengthPercentageAuto.auto(),
        .Px => return taffy.LengthPercentageAuto.length(d.value),
        .Percent => return taffy.LengthPercentageAuto.percent(d.value / 100.0),
    }
}

fn sb_usableAspectRatio(ratio: f32?): f32? {
    if (r := ratio) {
        if (std.math.isFinite(r) && r > 0.0) {
            return r;
        }
    }
    return null;
}

fn sb_mapOverflow(ov: stylo.OverflowKind): taffy.Overflow {
    switch (ov) {
        // CSS Overflow 3 §3.1: `overflow: clip` does not create a scroll container
        // and must behave identically to `overflow: visible` for automatic minimum sizing
        // (visual clipping is handled separately via `node.style.overflow_x`/`overflow_y`).
        .Visible, .Clip => return .Visible,
        .Hidden => return .Hidden,
        .Scroll, .Auto => return .Scroll,
    }
}

fn sb_overflowClipsAxis(ov: stylo.OverflowKind): bool {
    return ov != .Visible;
}

fn sb_overflowCreatesScrollContainer(ov: stylo.OverflowKind): bool {
    return ov == .Hidden || ov == .Auto || ov == .Scroll;
}

fn sb_overflowAllowsUserScroll(ov: stylo.OverflowKind): bool {
    return ov == .Auto || ov == .Scroll;
}

fn sb_mapPosition(pos: stylo.PositionKind): taffy.Position {
    switch (pos) {
        .Static => return .Static,
        .Relative => return .Relative,
        .Absolute => return .Absolute,
        .Fixed => return .Fixed,
        .Sticky => return .Sticky,
    }
}

fn sb_mapBoxSizing(bs: stylo.BoxSizingKind): taffy.BoxSizing {
    switch (bs) {
        .ContentBox => return .ContentBox,
        .BorderBox => return .BorderBox,
    }
}

fn sb_mapDirection(dir: stylo.Direction): taffy.Direction {
    switch (dir) {
        .Ltr => return .Ltr,
        .Rtl => return .Rtl,
    }
}

fn sb_mapFloat(f: stylo.FloatKind): taffy.Float {
    switch (f) {
        .None => return .None,
        .Left => return .Left,
        .Right => return .Right,
    }
}

fn sb_mapClear(c: stylo.ClearKind): taffy.Clear {
    switch (c) {
        .None => return .None,
        .Left => return .Left,
        .Right => return .Right,
        .Both => return .Both,
    }
}

fn sb_mapFlexDirection(fd: stylo.FlexDirectionKind): taffy.FlexDirection {
    switch (fd) {
        .Row => return .Row,
        .RowReverse => return .RowReverse,
        .Column => return .Column,
        .ColumnReverse => return .ColumnReverse,
    }
}

fn sb_mapFlexWrap(fw: stylo.FlexWrapKind): taffy.FlexWrap {
    switch (fw) {
        .NoWrap => return .NoWrap,
        .Wrap => return .Wrap,
        .WrapReverse => return .WrapReverse,
    }
}

fn sb_mapJustifyContent(a: stylo.AlignKind): taffy.JustifyContent? {
    switch (a) {
        .Auto => return null,
        .Stretch => return .Stretch,
        .FlexStart => return .FlexStart,
        .FlexEnd => return .FlexEnd,
        .Center => return .Center,
        .Baseline => return .FlexStart,
        .SpaceBetween => return .SpaceBetween,
        .SpaceAround => return .SpaceAround,
        .SpaceEvenly => return .SpaceEvenly,
    }
}

fn sb_mapAlignItems(a: stylo.AlignKind): taffy.AlignItems? {
    switch (a) {
        .Auto => return null,
        .Stretch => return .Stretch,
        .FlexStart => return .FlexStart,
        .FlexEnd => return .FlexEnd,
        .Center => return .Center,
        .Baseline => return .Baseline,
        .SpaceBetween, .SpaceAround, .SpaceEvenly => return .Stretch,
    }
}

fn sb_mapAlignSelf(a: stylo.AlignKind): taffy.AlignSelf {
    switch (a) {
        .Auto => return .Auto,
        .Stretch => return .Stretch,
        .FlexStart => return .FlexStart,
        .FlexEnd => return .FlexEnd,
        .Center => return .Center,
        .Baseline => return .Baseline,
        .SpaceBetween, .SpaceAround, .SpaceEvenly => return .Auto,
    }
}

fn sb_mapGridAutoFlow(cv: *const stylo.ComputedValues): taffy.GridAutoFlow {
    if (cv.flex_grid.grid_auto_flow_column && cv.grid_extra.grid_auto_flow == .Row) {
        return .Column;
    }
    switch (cv.grid_extra.grid_auto_flow) {
        .Row => return .Row,
        .Column => return .Column,
        .RowDense => return .RowDense,
        .ColumnDense => return .ColumnDense,
    }
}

fn sb_mapTableLayout(tl: stylo.TableLayoutKind): taffy.TableLayout {
    switch (tl) {
        .Auto => return .Auto,
        .Fixed => return .Fixed,
    }
}

fn sb_mapBorderCollapse(bc: stylo.BorderCollapseKind): taffy.BorderCollapse {
    switch (bc) {
        .Separate => return .Separate,
        .Collapse => return .Collapse,
    }
}

fn sb_effectiveBorderWidth(width_px: f32, style: stylo.BorderStyleKind): f32 {
    if (style == .None || style == .Hidden || width_px <= 0.0) {
        return 0.0;
    }
    return width_px;
}

fn sb_resolveScrollbarWidthPx(cv: *const stylo.ComputedValues): f32 {
    const needs_bar: bool = cv.box.overflow_x == .Scroll || cv.box.overflow_y == .Scroll;
    if (!needs_bar && !cv.containment.scrollbar_gutter_stable) {
        return 0.0;
    }
    switch (cv.containment.scrollbar_width) {
        .None => return 0.0,
        .Thin => return SCROLLBAR_WIDTH_THIN_PX,
        .Auto => return SCROLLBAR_WIDTH_AUTO_PX,
    }
}

/// Converts a `stylo.ComputedValues` snapshot into a `taffy.Style` covering display, position,
/// sizing, margin, padding, border, inset, flexbox, grid, gap, overflow, aspect-ratio,
/// box-sizing, direction, float, clear, table, containment, and scrollbar-width.
pub fn toTaffyStyle(cv: *const stylo.ComputedValues): taffy.Style {
    let s = taffy.Style.default();

    const layout_display = classifyDisplay(cv);
    s.display = toTaffyDisplay(layout_display);
    if (layout_display == .None) {
        s.box_generation_mode = .None;
    } else {
        s.box_generation_mode = .Normal;
    }

    s.box_sizing = sb_mapBoxSizing(cv.box.box_sizing);
    s.position = sb_mapPosition(cv.position.position);
    s.overflow.x = sb_mapOverflow(cv.box.overflow_x);
    s.overflow.y = sb_mapOverflow(cv.box.overflow_y);
    s.scrollbar_width = sb_resolveScrollbarWidthPx(cv);

    // Sizing
    s.size.width = sb_dimToTaffyDimension(cv.box.width);
    s.size.height = sb_dimToTaffyDimension(cv.box.height);
    s.min_size.width = sb_dimToTaffyDimension(cv.box.min_width);
    s.min_size.height = sb_dimToTaffyDimension(cv.box.min_height);
    s.max_size.width = sb_dimToTaffyDimension(cv.box.max_width);
    s.max_size.height = sb_dimToTaffyDimension(cv.box.max_height);
    s.aspect_ratio = sb_usableAspectRatio(cv.containment.aspect_ratio);

    // Margin
    s.margin.top = sb_dimToTaffyLpa(cv.mpb.margin_top);
    s.margin.right = sb_dimToTaffyLpa(cv.mpb.margin_right);
    s.margin.bottom = sb_dimToTaffyLpa(cv.mpb.margin_bottom);
    s.margin.left = sb_dimToTaffyLpa(cv.mpb.margin_left);

    // Padding (non-negative; negative values encode -(pct + 1.0))
    s.padding.top = if (cv.mpb.padding_top_px < 0.0) taffy.LengthPercentage.percent((-cv.mpb.padding_top_px - 1.0) / 100.0) else taffy.LengthPercentage.length(cv.mpb.padding_top_px);
    s.padding.right = if (cv.mpb.padding_right_px < 0.0) taffy.LengthPercentage.percent((-cv.mpb.padding_right_px - 1.0) / 100.0) else taffy.LengthPercentage.length(cv.mpb.padding_right_px);
    s.padding.bottom = if (cv.mpb.padding_bottom_px < 0.0) taffy.LengthPercentage.percent((-cv.mpb.padding_bottom_px - 1.0) / 100.0) else taffy.LengthPercentage.length(cv.mpb.padding_bottom_px);
    s.padding.left = if (cv.mpb.padding_left_px < 0.0) taffy.LengthPercentage.percent((-cv.mpb.padding_left_px - 1.0) / 100.0) else taffy.LengthPercentage.length(cv.mpb.padding_left_px);

    // Border (zeroed when border-style is none or hidden per CSS Backgrounds & Borders)
    s.border.top = taffy.LengthPercentage.length(sb_effectiveBorderWidth(cv.mpb.border_top_width_px, cv.mpb.border_top_style));
    s.border.right = taffy.LengthPercentage.length(sb_effectiveBorderWidth(cv.mpb.border_right_width_px, cv.mpb.border_right_style));
    s.border.bottom = taffy.LengthPercentage.length(sb_effectiveBorderWidth(cv.mpb.border_bottom_width_px, cv.mpb.border_bottom_style));
    s.border.left = taffy.LengthPercentage.length(sb_effectiveBorderWidth(cv.mpb.border_left_width_px, cv.mpb.border_left_style));

    // Inset: static and sticky boxes clear insets during normal-flow Taffy layout
    // (sticky thresholds are applied after normal-flow layout, matching moli numeric.rs L99).
    if (s.position == .Static || s.position == .Sticky) {
        s.inset.top = taffy.LengthPercentageAuto.auto();
        s.inset.right = taffy.LengthPercentageAuto.auto();
        s.inset.bottom = taffy.LengthPercentageAuto.auto();
        s.inset.left = taffy.LengthPercentageAuto.auto();
    } else {
        s.inset.top = sb_dimToTaffyLpa(cv.position.top);
        s.inset.right = sb_dimToTaffyLpa(cv.position.right);
        s.inset.bottom = sb_dimToTaffyLpa(cv.position.bottom);
        s.inset.left = sb_dimToTaffyLpa(cv.position.left);
    }

    // Float / Clear / Direction
    s.float = sb_mapFloat(cv.box.float_mode);
    s.clear = sb_mapClear(cv.box.clear_mode);
    s.direction = sb_mapDirection(cv.inherited_box.direction);

    // Flexbox
    s.flex_direction = sb_mapFlexDirection(cv.flex_grid.flex_direction);
    s.flex_wrap = sb_mapFlexWrap(cv.flex_grid.flex_wrap);
    s.justify_content = sb_mapJustifyContent(cv.flex_grid.justify_content);
    s.align_items = sb_mapAlignItems(cv.flex_grid.align_items);
    s.align_self = sb_mapAlignSelf(cv.flex_grid.align_self);
    s.flex_grow = if (cv.flex_grid.flex_grow > 0.0) cv.flex_grid.flex_grow else 0.0;
    s.flex_shrink = if (cv.flex_grid.flex_shrink >= 0.0) cv.flex_grid.flex_shrink else 1.0;
    s.flex_basis = sb_dimToTaffyDimension(cv.flex_grid.flex_basis);

    // Gap (width = column-gap, height = row-gap)
    s.gap.width = taffy.LengthPercentage.length(if (cv.flex_grid.column_gap_px > 0.0) cv.flex_grid.column_gap_px else 0.0);
    s.gap.height = taffy.LengthPercentage.length(if (cv.flex_grid.row_gap_px > 0.0) cv.flex_grid.row_gap_px else 0.0);

    // Grid
    s.grid_auto_flow = sb_mapGridAutoFlow(cv);

    // Table
    // CSS 2.1 §17.5.2.1: `table-layout: fixed` with `width: auto` uses automatic table layout.
    s.table_layout = if (cv.box.table_layout == .Fixed && s.size.width.isAuto()) .Auto else sb_mapTableLayout(cv.box.table_layout);
    s.border_collapse = sb_mapBorderCollapse(cv.inherited_table.border_collapse);
    // CSS 2.1 §17.6.2: Tables under the collapsing borders model cannot have padding.
    if (s.display == .Table && s.border_collapse == .Collapse) {
        s.padding.top = taffy.LengthPercentage.length(0.0);
        s.padding.right = taffy.LengthPercentage.length(0.0);
        s.padding.bottom = taffy.LengthPercentage.length(0.0);
        s.padding.left = taffy.LengthPercentage.length(0.0);
    }
    s.caption_side = if (cv.inherited_table.caption_side == .Bottom) .Bottom else .Top;
    s.border_spacing_h = if (cv.inherited_table.border_spacing_h_px > 0.0) cv.inherited_table.border_spacing_h_px else 0.0;
    s.border_spacing_v = if (cv.inherited_table.border_spacing_v_px > 0.0) cv.inherited_table.border_spacing_v_px else 0.0;

    // Containment
    const contain = ContainmentFlags.fromStylo(cv.containment);
    s.contain = contain.toTaffyContain();

    return s;
}

// ============================================================================
// ResolvedLayoutStyle (1:1 alignment with moli-layout/src/style.rs L454-508)
// ============================================================================

/// Owned resolved style snapshot for one pass-local layout box.
pub struct ResolvedLayoutStyle {
    taffy_style: taffy.Style = taffy.Style.default(),
    display: LayoutDisplay = .Inline,
    position: LayoutPosition = .Static,
    out_of_flow: bool = false,
    preferred_aspect_ratio: f32? = null,
    background_color: stylo.RgbaColor = TRANSPARENT_COLOR,
    text_color: stylo.RgbaColor = BLACK_COLOR,
    border_colors: [4]stylo.RgbaColor = DEFAULT_BORDER_COLORS,
    font_size: f32 = 16.0,
    line_height: f32 = 19.2,
    overflow_clips: bool = false,
    overflow_x: stylo.OverflowKind = .Visible,
    overflow_y: stylo.OverflowKind = .Visible,
    establishes_transform_containing_block: bool = false,
    transform_2d: LayoutTransform2D? = null,
    visible: bool = true,
    pointer_events: bool = true,
    order: i32 = 0,
    explicit_z_index: i32? = null,
    opacity: f32 = 1.0,
    blend_mode: stylo.MixBlendModeKind = .Normal,
    has_filter_effect: bool = false,
    establishes_filter_containing_block: bool = false,
    has_clip_path: bool = false,
    has_mask: bool = false,
    isolation: bool = false,
    containment: ContainmentFlags = ContainmentFlags{},
    will_change_containment: bool = false,
    will_change_position: bool = false,
    will_change_stacking_context: bool = false,
    list_marker_type: stylo.ListStyleTypeKind = .Disc,
    list_marker_position: stylo.ListStylePositionKind = .Outside,
    parley_style: ParleyTextStyle = ParleyTextStyle{},
    generated_content_kind: stylo.ContentKind = .Normal,

    /// Mirrors Blink's `LayoutObject::IsBox()` boundary for style-level checks.
    fn isCssBox(): bool {
        return _.display != .Inline && _.display != .Contents && _.display != .None;
    }

    /// Mirrors Blink's `IsEligibleForPaintOrLayoutContainment()` overrides.
    fn isEligibleForPaintOrLayoutContainment(): bool {
        return _.isCssBox() && !_.display.isInternalTableContainmentIneligible();
    }

    /// Authoritative CSS2.1 / CSS3 stacking context determination (1:1 port of style.rs L1400-1424).
    fn establishesStackingContext(
        is_root: bool,
        is_flex_or_grid_item: bool,
        containment_eligible: bool,
    ): bool {
        if (is_root
            || _.opacity < 1.0
            || _.blend_mode != .Normal
            || _.establishes_transform_containing_block
            || _.has_filter_effect
            || _.has_clip_path
            || _.has_mask
            || _.isolation
            || _.will_change_stacking_context
            || (containment_eligible && _.containment.establishesStackingContext()))
        {
            return true;
        }
        switch (_.position) {
            .Fixed, .Sticky => return true,
            .Relative, .Absolute => return _.explicit_z_index != null,
            .Static => return is_flex_or_grid_item && _.explicit_z_index != null,
        }
    }

    /// Authoritative containing block determination for `position: fixed` descendants
    /// (1:1 port of style.rs L1296-1308).
    /// Note: Filter Effects spec explicitly exempts the document element (`!is_document_element`).
    fn establishesFixedContainingBlock(
        is_document_element: bool,
        is_css_box: bool,
        containment_eligible: bool,
    ): bool {
        if (!is_document_element && _.establishes_filter_containing_block) {
            return true;
        }
        if (is_css_box && _.establishes_transform_containing_block) {
            return true;
        }
        if (containment_eligible
            && (_.containment.establishesContainingBlock() || _.will_change_containment))
        {
            return true;
        }
        return false;
    }

    /// Authoritative containing block determination for `position: absolute` descendants
    /// (1:1 port of `establishes_positioned_containing_block` in style.rs L1281-1294).
    fn establishesAbsoluteContainingBlock(
        is_document_element: bool,
        is_css_box: bool,
        containment_eligible: bool,
    ): bool {
        if (_.position.isPositioned() || _.will_change_position) {
            return true;
        }
        return _.establishesFixedContainingBlock(
            is_document_element,
            is_css_box,
            containment_eligible,
        );
    }

    /// Whether overflow clipping applies on either axis.
    fn clipsOverflow(): bool {
        return _.overflow_clips;
    }

    /// Combined overflow + paint containment paint clipping query (from containment.rs L62-66).
    fn clipsDescendantPaint(containment_eligible: bool): bool {
        return _.overflow_clips || (containment_eligible && _.containment.clipsPaint());
    }

    /// `overflow: clip` clips paint but does not establish a scroll container.
    fn establishesScrollContainer(): bool {
        return sb_overflowCreatesScrollContainer(_.overflow_x)
            || sb_overflowCreatesScrollContainer(_.overflow_y);
    }

    fn allowsUserScrollX(): bool {
        return sb_overflowAllowsUserScroll(_.overflow_x);
    }

    fn allowsUserScrollY(): bool {
        return sb_overflowAllowsUserScroll(_.overflow_y);
    }

    fn effectiveZIndex(): i32 {
        if (z := _.explicit_z_index) {
            return z;
        }
        return 0;
    }

    fn isVisible(): bool {
        return _.visible;
    }

    fn acceptsPointerEvents(): bool {
        return _.pointer_events;
    }
}

// ============================================================================
// Core Style Resolution & Anonymous Box Factories
// ============================================================================

/// Resolves a `stylo.ComputedValues` snapshot into a `ResolvedLayoutStyle` ready for
/// box construction, Taffy layout, Parley inline shaping, hit testing, and paint.
pub fn resolveLayoutStyle(cv: *const stylo.ComputedValues): ResolvedLayoutStyle {
    const display = classifyDisplay(cv);
    const position = classifyPosition(cv);
    const out_of_flow: bool = isOutOfFlow(position) || cv.box.float_mode != .None;
    const preferred_aspect_ratio = sb_usableAspectRatio(cv.containment.aspect_ratio);

    const parley_style = styloToParleyStyle(cv);
    const font_size = parley_style.font_size;
    const line_height = parley_style.line_height_px;

    const border_colors: [4]stylo.RgbaColor = [
        cv.mpb.border_top_color,
        cv.mpb.border_right_color,
        cv.mpb.border_bottom_color,
        cv.mpb.border_left_color,
    ];

    const overflow_x = cv.box.overflow_x;
    const overflow_y = cv.box.overflow_y;
    const overflow_clips: bool = sb_overflowClipsAxis(overflow_x) || sb_overflowClipsAxis(overflow_y);

    let transform_2d: LayoutTransform2D? = null;
    if (cv.visual.has_transform) {
        const mat = LayoutTransform2D.fromMatrix6(cv.visual.transform_matrix);
        if (mat.isFinite()) {
            transform_2d = mat;
        }
    }

    const establishes_transform_cb: bool = cv.visual.establishes_transform_containing_block
        || cv.visual.has_transform;

    let explicit_z_index: i32? = null;
    if (!cv.position.z_index_auto) {
        explicit_z_index = cv.position.z_index;
    }

    let opacity: f32 = cv.effects.opacity;
    if (opacity < 0.0) opacity = 0.0;
    if (opacity > 1.0) opacity = 1.0;

    const containment = ContainmentFlags.fromStylo(cv.containment);
    const taffy_style = toTaffyStyle(cv);

    return ResolvedLayoutStyle{
        taffy_style: taffy_style,
        display: display,
        position: position,
        out_of_flow: out_of_flow,
        preferred_aspect_ratio: preferred_aspect_ratio,
        background_color: cv.effects.background_color,
        text_color: cv.inherited_text.color,
        border_colors: border_colors,
        font_size: font_size,
        line_height: line_height,
        overflow_clips: overflow_clips,
        overflow_x: overflow_x,
        overflow_y: overflow_y,
        establishes_transform_containing_block: establishes_transform_cb,
        transform_2d: transform_2d,
        visible: cv.inherited_box.visibility == .Visible,
        pointer_events: !cv.visual.pointer_events_none,
        order: cv.flex_grid.order,
        explicit_z_index: explicit_z_index,
        opacity: opacity,
        blend_mode: cv.visual.mix_blend_mode,
        has_filter_effect: cv.visual.has_filter_effect,
        establishes_filter_containing_block: cv.visual.establishes_filter_containing_block || cv.visual.has_filter_effect,
        has_clip_path: cv.visual.has_clip_path,
        has_mask: cv.visual.has_mask,
        isolation: cv.visual.isolation == .Isolate,
        containment: containment,
        will_change_containment: cv.containment.will_change_containment,
        will_change_position: cv.containment.will_change_position,
        will_change_stacking_context: cv.containment.will_change_stacking_context,
        list_marker_type: cv.inherited_list.list_style_type,
        list_marker_position: cv.inherited_list.list_style_position,
        parley_style: parley_style,
        generated_content_kind: cv.generated.content_kind,
    };
}

/// Inheritance input for an anonymous box during layout tree construction
/// (1:1 port of `LayoutAnonymousStyleContext` in anonymous_style.rs).
pub struct AnonymousStyleContext {
    owner_node_id: u32 = 0,
    parent_style: ResolvedLayoutStyle = ResolvedLayoutStyle{},

    static fn create(owner_node_id: u32, parent_style: ResolvedLayoutStyle): AnonymousStyleContext {
        return AnonymousStyleContext{
            owner_node_id: owner_node_id,
            parent_style: parent_style,
        };
    }

    fn owner(): u32 {
        return _.owner_node_id;
    }
}

/// Creates a `ResolvedLayoutStyle` for an anonymous block wrapper box inheriting all
/// inherited CSS properties from `parent` while resetting non-inherited properties to CSS initial
/// values and setting `display: block`.
pub fn anonymousBlockStyle(parent: *const stylo.ComputedValues): ResolvedLayoutStyle {
    let inherited = stylo.ComputedValues.inheritFrom(parent);
    inherited.box.display = .Block;
    return resolveLayoutStyle(&inherited);
}

/// Creates a `ResolvedLayoutStyle` for an anonymous inline wrapper box inheriting from `parent`.
pub fn anonymousInlineStyle(parent: *const stylo.ComputedValues): ResolvedLayoutStyle {
    let inherited = stylo.ComputedValues.inheritFrom(parent);
    inherited.box.display = .Inline;
    return resolveLayoutStyle(&inherited);
}
