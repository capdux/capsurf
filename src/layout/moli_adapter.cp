// src/layout/moli_adapter.cp
// Adapter bridging CapSurf ComputedStyle (cascade.cp) <-> Stylo ComputedValues (cap:css/stylo)
// and projecting MoliLayoutTree (taffy_driver.cp / layout_model.cp) back into per-NodeId geometry boxes.

import { OwnedBytes, ManagedVec } from "cap:col";
import * as stylo from "cap:css/stylo";
import { CssColor, CssUnit } from "cap:css";
import { Document, NodeId, NodeType, NULL_NODE } from "../dom/dom.cp";
import { Direction, UnicodeBidi } from "../css/bidi.cp";
import { lookupLoadedWebfontVMetrics } from "../css/webfont_metrics.cp";
import {
    ComputedStyle,
    Display,
    DisplayKeyword,
    DisplayOutside,
    DisplayInside,
    Visibility,
    BoxSizing,
    CssPosition,
    FlexDirection,
    FlexWrap,
    JustifyContent,
    AlignItems,
    AlignSelf,
    LengthPercentageOrAuto,
    IntrinsicSizeKeyword,
    OverflowMode,
    WritingMode,
    WhiteSpace,
    CssTextAlign,
    FloatMode,
    ClearMode,
    BorderCollapse,
    CaptionSide,
    TableLayout,
    ListStyleType,
    ListStylePosition,
    VerticalAlignKind,
    ContainerType,
    PROP_DISPLAY,
    PROP_LIST_STYLE_TYPE,
} from "../css/cascade.cp";
import {
    MoliLayoutTree,
    LayoutBoxNode,
    LayoutNodeKind,
    LayoutRect,
    InlineBoxFragmentRecord,
    TextRunFragmentRecord,
    NULL_DOM_NODE,
    NULL_BOX,
} from "./layout_model.cp";
import {
    computeMoliLayoutWithGridTracks,
    computeMoliLayoutWithGridTracksAndSticky,
    MoliGridItemPlacement,
    MoliCalcDim,
    MoliGridUsedTracks,
    MoliIntrinsicKind,
    MoliAlignKind,
    MoliContentAlignKind,
} from "./taffy_driver.cp";

// ============================================================================
// Projected Box Model Output
// ============================================================================

pub struct MoliProjectedBox {
    node_id: NodeId = NULL_NODE;
    x: f32 = 0.0;
    y: f32 = 0.0;
    pre_transform_x: f32 = 0.0;
    pre_transform_y: f32 = 0.0;
    width: f32 = 0.0;
    height: f32 = 0.0;
    visible: bool = false;
    has_box: bool = false;
    margin_top: f32 = 0.0;
    margin_right: f32 = 0.0;
    margin_bottom: f32 = 0.0;
    margin_left: f32 = 0.0;
    padding_top: f32 = 0.0;
    padding_right: f32 = 0.0;
    padding_bottom: f32 = 0.0;
    padding_left: f32 = 0.0;
    border_top: f32 = 0.0;
    border_right: f32 = 0.0;
    border_bottom: f32 = 0.0;
    border_left: f32 = 0.0;
    content_width: f32 = 0.0;
    content_height: f32 = 0.0;
    z_index: i32 = 0;
    has_z_index: bool = false;
    creates_stacking_context: bool = false;
    scroll_content_width: f32 = 0.0;
    scroll_content_height: f32 = 0.0;
    client_width: f32 = -1.0;
    client_height: f32 = -1.0;
    grid_used_cols: [16]f32 = [0.0; 16];
    grid_used_col_count: u8 = 0;
    grid_used_rows: [16]f32 = [0.0; 16];
    grid_used_row_count: u8 = 0;
    has_before_pseudo_rect: bool = false;
    before_pseudo_x: f32 = 0.0;
    before_pseudo_y: f32 = 0.0;
    before_pseudo_w: f32 = 0.0;
    before_pseudo_h: f32 = 0.0;
    has_list_marker_rect: bool = false;
    list_marker_x: f32 = 0.0;
    list_marker_y: f32 = 0.0;
    list_marker_w: f32 = 0.0;
    list_marker_h: f32 = 0.0;
    list_marker_outside: bool = false;
    list_marker_font_size: f32 = 0.0;
    inline_frag_start: u32 = 0;
    inline_frag_count: u16 = 0;
    text_frag_start: u32 = 0;
    text_frag_count: u16 = 0;
}

// ============================================================================
// Enum & Primitive Conversion Helpers (`ma_` Prefix)
// ============================================================================

fn ma_mapColor(c: CssColor): stylo.RgbaColor {
    return stylo.RgbaColor{
        r: c.r,
        g: c.g,
        b: c.b,
        a: c.a,
    };
}

fn ma_mapDisplay(d: Display): stylo.DisplayKind {
    if (d.is_keyword) {
        if (d.keyword == DisplayKeyword.None) return stylo.DisplayKind.None;
        if (d.keyword == DisplayKeyword.Contents) return stylo.DisplayKind.Contents;
        return stylo.DisplayKind.Block;
    }
    if (d.pair.is_list_item) {
        if (d.pair.outside == DisplayOutside.Inline) {
            if (d.pair.inside == DisplayInside.FlowRoot) {
                return stylo.DisplayKind.InlineBlock;
            }
            return stylo.DisplayKind.Inline;
        }
        return stylo.DisplayKind.ListItem;
    }
    if (d.pair.inside == DisplayInside.Flow) {
        if (d.pair.outside == DisplayOutside.Inline) {
            return stylo.DisplayKind.Inline;
        }
        return stylo.DisplayKind.Block;
    }
    if (d.pair.inside == DisplayInside.FlowRoot) {
        if (d.pair.outside == DisplayOutside.Inline) {
            return stylo.DisplayKind.InlineBlock;
        }
        return stylo.DisplayKind.Block;
    }
    if (d.pair.inside == DisplayInside.Flex || d.pair.inside == DisplayInside.WebkitBox) {
        if (d.pair.outside == DisplayOutside.Inline) {
            return stylo.DisplayKind.InlineFlex;
        }
        return stylo.DisplayKind.Flex;
    }
    if (d.pair.inside == DisplayInside.Grid) {
        if (d.pair.outside == DisplayOutside.Inline) {
            return stylo.DisplayKind.InlineGrid;
        }
        return stylo.DisplayKind.Grid;
    }
    if (d.pair.inside == DisplayInside.Table) {
        return stylo.DisplayKind.Table;
    }
    if (d.pair.inside == DisplayInside.TableRow) return stylo.DisplayKind.TableRow;
    if (d.pair.inside == DisplayInside.TableCell) return stylo.DisplayKind.TableCell;
    if (d.pair.inside == DisplayInside.TableCaption) return stylo.DisplayKind.Block;
    if (d.pair.inside == DisplayInside.TableRowGroup || d.pair.inside == DisplayInside.TableHeaderGroup || d.pair.inside == DisplayInside.TableFooterGroup) {
        return stylo.DisplayKind.Contents;
    }
    if (d.pair.inside == DisplayInside.TableColumn || d.pair.inside == DisplayInside.TableColumnGroup) {
        return stylo.DisplayKind.None;
    }
    return stylo.DisplayKind.Block;
}

fn ma_mapPosition(p: CssPosition): stylo.PositionKind {
    switch (p) {
        .Static => return stylo.PositionKind.Static,
        .Relative => return stylo.PositionKind.Relative,
        .Absolute => return stylo.PositionKind.Absolute,
        .Fixed => return stylo.PositionKind.Fixed,
        .Sticky => return stylo.PositionKind.Sticky,
    }
}

fn ma_mapBoxSizing(bs: BoxSizing): stylo.BoxSizingKind {
    if (bs == BoxSizing.BorderBox) return stylo.BoxSizingKind.BorderBox;
    return stylo.BoxSizingKind.ContentBox;
}

fn ma_mapOverflow(o: OverflowMode): stylo.OverflowKind {
    switch (o) {
        .Visible => return stylo.OverflowKind.Visible,
        .Hidden => return stylo.OverflowKind.Hidden,
        .Scroll => return stylo.OverflowKind.Scroll,
        .Auto => return stylo.OverflowKind.Auto,
        .Clip => return stylo.OverflowKind.Clip,
    }
}

fn ma_mapFloat(f: FloatMode): stylo.FloatKind {
    switch (f) {
        .None => return stylo.FloatKind.None,
        .Left => return stylo.FloatKind.Left,
        .Right => return stylo.FloatKind.Right,
    }
}

fn ma_mapClear(c: ClearMode): stylo.ClearKind {
    switch (c) {
        .None => return stylo.ClearKind.None,
        .Left => return stylo.ClearKind.Left,
        .Right => return stylo.ClearKind.Right,
        .Both => return stylo.ClearKind.Both,
    }
}

fn ma_mapTableLayout(t: TableLayout): stylo.TableLayoutKind {
    switch (t) {
        .Auto => return stylo.TableLayoutKind.Auto,
        .Fixed => return stylo.TableLayoutKind.Fixed,
    }
}

fn ma_mapVisibility(v: Visibility): stylo.VisibilityKind {
    if (v == Visibility.Hidden) return stylo.VisibilityKind.Hidden;
    if (v == Visibility.Collapse) return stylo.VisibilityKind.Collapse;
    return stylo.VisibilityKind.Visible;
}

fn ma_mapWritingMode(wm: WritingMode): stylo.WritingMode {
    switch (wm) {
        .HorizontalTb => return stylo.WritingMode.HorizontalTb,
        .VerticalRl, .SidewaysRl => return stylo.WritingMode.VerticalRl,
        .VerticalLr, .SidewaysLr => return stylo.WritingMode.VerticalLr,
    }
}

fn ma_mapDirection(dir: Direction): stylo.Direction {
    switch (dir) {
        .Ltr => return stylo.Direction.Ltr,
        .Rtl => return stylo.Direction.Rtl,
    }
}

fn ma_mapUnicodeBidi(ub: UnicodeBidi): stylo.UnicodeBidiKind {
    switch (ub) {
        .Normal => return stylo.UnicodeBidiKind.Normal,
        .Embed => return stylo.UnicodeBidiKind.Embed,
        .Isolate => return stylo.UnicodeBidiKind.Isolate,
        .BidiOverride => return stylo.UnicodeBidiKind.BidiOverride,
        .IsolateOverride => return stylo.UnicodeBidiKind.IsolateOverride,
        .Plaintext => return stylo.UnicodeBidiKind.Plaintext,
    }
}

fn ma_mapWhiteSpace(ws: WhiteSpace): stylo.WhiteSpaceKind {
    if (ws == WhiteSpace.NoWrap) return stylo.WhiteSpaceKind.NoWrap;
    if (ws == WhiteSpace.Pre) return stylo.WhiteSpaceKind.Pre;
    if (ws == WhiteSpace.PreWrap || ws == WhiteSpace.BreakSpaces) return stylo.WhiteSpaceKind.PreWrap;
    if (ws == WhiteSpace.PreLine) return stylo.WhiteSpaceKind.PreLine;
    return stylo.WhiteSpaceKind.Normal;
}

fn ma_mapTextAlign(ta: CssTextAlign): stylo.TextAlignKind {
    switch (ta) {
        .Start => return stylo.TextAlignKind.Start,
        .End => return stylo.TextAlignKind.End,
        .Left => return stylo.TextAlignKind.Left,
        .Right => return stylo.TextAlignKind.Right,
        .Center => return stylo.TextAlignKind.Center,
        .Justify => return stylo.TextAlignKind.Justify,
    }
}

fn ma_mapFlexDirection(fd: FlexDirection): stylo.FlexDirectionKind {
    if (fd == FlexDirection.RowReverse) return stylo.FlexDirectionKind.RowReverse;
    if (fd == FlexDirection.Column) return stylo.FlexDirectionKind.Column;
    if (fd == FlexDirection.ColumnReverse) return stylo.FlexDirectionKind.ColumnReverse;
    return stylo.FlexDirectionKind.Row;
}

fn ma_mapFlexWrap(fw: FlexWrap): stylo.FlexWrapKind {
    if (fw == FlexWrap.Wrap) return stylo.FlexWrapKind.Wrap;
    if (fw == FlexWrap.WrapReverse) return stylo.FlexWrapKind.WrapReverse;
    return stylo.FlexWrapKind.NoWrap;
}

fn ma_mapJustifyContent(jc: JustifyContent): stylo.AlignKind {
    if (jc == JustifyContent.FlexEnd || jc == JustifyContent.End || jc == JustifyContent.Right) return stylo.AlignKind.FlexEnd;
    if (jc == JustifyContent.Center) return stylo.AlignKind.Center;
    if (jc == JustifyContent.SpaceBetween) return stylo.AlignKind.SpaceBetween;
    if (jc == JustifyContent.SpaceAround) return stylo.AlignKind.SpaceAround;
    if (jc == JustifyContent.SpaceEvenly) return stylo.AlignKind.SpaceEvenly;
    return stylo.AlignKind.FlexStart;
}

fn ma_mapAlignItems(ai: AlignItems): stylo.AlignKind {
    if (ai == AlignItems.FlexStart) return stylo.AlignKind.FlexStart;
    if (ai == AlignItems.FlexEnd) return stylo.AlignKind.FlexEnd;
    if (ai == AlignItems.Center) return stylo.AlignKind.Center;
    if (ai == AlignItems.Baseline) return stylo.AlignKind.Baseline;
    return stylo.AlignKind.Stretch;
}

fn ma_mapAlignSelf(as_v: AlignSelf): stylo.AlignKind {
    if (as_v == AlignSelf.Stretch) return stylo.AlignKind.Stretch;
    if (as_v == AlignSelf.FlexStart || as_v == AlignSelf.Start || as_v == AlignSelf.SelfStart) return stylo.AlignKind.FlexStart;
    if (as_v == AlignSelf.FlexEnd || as_v == AlignSelf.End || as_v == AlignSelf.SelfEnd) return stylo.AlignKind.FlexEnd;
    if (as_v == AlignSelf.Center) return stylo.AlignKind.Center;
    return stylo.AlignKind.Auto;
}

fn ma_mapBorderCollapse(bc: BorderCollapse): stylo.BorderCollapseKind {
    if (bc == BorderCollapse.Collapse) return stylo.BorderCollapseKind.Collapse;
    return stylo.BorderCollapseKind.Separate;
}

fn ma_mapCaptionSide(cs_v: CaptionSide): stylo.CaptionSideKind {
    if (cs_v == CaptionSide.Bottom) return stylo.CaptionSideKind.Bottom;
    return stylo.CaptionSideKind.Top;
}

fn ma_mapListStyleType(lt: ListStyleType): stylo.ListStyleTypeKind {
    if (lt == ListStyleType.Disc) return stylo.ListStyleTypeKind.Disc;
    if (lt == ListStyleType.Circle) return stylo.ListStyleTypeKind.Circle;
    if (lt == ListStyleType.Square) return stylo.ListStyleTypeKind.Square;
    if (lt == ListStyleType.Decimal) return stylo.ListStyleTypeKind.Decimal;
    if (lt == ListStyleType.DecimalLeadingZero) return stylo.ListStyleTypeKind.DecimalLeadingZero;
    if (lt == ListStyleType.UpperRoman) return stylo.ListStyleTypeKind.UpperRoman;
    if (lt == ListStyleType.LowerRoman) return stylo.ListStyleTypeKind.LowerRoman;
    if (lt == ListStyleType.LowerAlpha) return stylo.ListStyleTypeKind.LowerAlpha;
    if (lt == ListStyleType.UpperAlpha) return stylo.ListStyleTypeKind.UpperAlpha;
    if (lt == ListStyleType.None) return stylo.ListStyleTypeKind.None;
    return stylo.ListStyleTypeKind.Decimal;
}

fn ma_mapListStylePosition(lp: ListStylePosition): stylo.ListStylePositionKind {
    if (lp == ListStylePosition.Inside) return stylo.ListStylePositionKind.Inside;
    return stylo.ListStylePositionKind.Outside;
}

fn ma_mapVerticalAlign(va: VerticalAlignKind): stylo.VerticalAlignKind {
    if (va == VerticalAlignKind.Top) return stylo.VerticalAlignKind.Top;
    if (va == VerticalAlignKind.Bottom) return stylo.VerticalAlignKind.Bottom;
    if (va == VerticalAlignKind.Middle) return stylo.VerticalAlignKind.Middle;
    if (va == VerticalAlignKind.TextTop) return stylo.VerticalAlignKind.TextTop;
    if (va == VerticalAlignKind.TextBottom) return stylo.VerticalAlignKind.TextBottom;
    if (va == VerticalAlignKind.Super) return stylo.VerticalAlignKind.Super;
    if (va == VerticalAlignKind.Sub) return stylo.VerticalAlignKind.Sub;
    if (va == VerticalAlignKind.Length || va == VerticalAlignKind.Percent) return stylo.VerticalAlignKind.Length;
    return stylo.VerticalAlignKind.Baseline;
}

fn ma_mapWordBreak(wb: u8): stylo.WordBreakKind {
    if (wb == 1) return stylo.WordBreakKind.BreakAll;
    if (wb == 2) return stylo.WordBreakKind.KeepAll;
    if (wb == 3) return stylo.WordBreakKind.BreakWord;
    return stylo.WordBreakKind.Normal;
}

fn ma_hasUnsafePrefix(raw: []const u8): bool {
    const t = std.mem.trim(u8, raw, " \t\r\n");
    return t.len >= 7 && std.ascii.startsWithIgnoreCase(t, "unsafe") && (t[6] == ' ' || t[6] == '\t');
}

fn ma_hasSafePrefix(raw: []const u8): bool {
    const t = std.mem.trim(u8, raw, " \t\r\n");
    if (t.len >= 5 && std.ascii.startsWithIgnoreCase(t, "safe") && (t[4] == ' ' || t[4] == '\t')) {
        return true;
    }
    if (t.len >= 5 && std.ascii.endsWithIgnoreCase(t, "safe") && (t[t.len - 5] == ' ' || t[t.len - 5] == '\t')) {
        return true;
    }
    return false;
}

fn ma_writingModeCode(wm: WritingMode): u8 {
    switch (wm) {
        .HorizontalTb => return 0,
        .VerticalRl, .SidewaysRl => return 1,
        .VerticalLr, .SidewaysLr => return 2,
    }
}

fn ma_stripSafePrefix(raw: []const u8): []const u8 {
    let s = std.mem.trim(u8, raw, " \t\r\n");
    if (std.ascii.startsWithIgnoreCase(s, "safe ")) {
        s = std.mem.trim(u8, s[5..], " \t\r\n");
    } else if (std.ascii.startsWithIgnoreCase(s, "unsafe ")) {
        s = std.mem.trim(u8, s[7..], " \t\r\n");
    } else if (s.len >= 5 && std.ascii.endsWithIgnoreCase(s, " safe")) {
        s = std.mem.trim(u8, s[0 .. s.len - 5], " \t\r\n");
    } else if (s.len >= 7 && std.ascii.endsWithIgnoreCase(s, " unsafe")) {
        s = std.mem.trim(u8, s[0 .. s.len - 7], " \t\r\n");
    }
    return s;
}

fn ma_parseAlignKind(raw: []const u8): MoliAlignKind {
    const s = ma_stripSafePrefix(raw);
    if (s.len == 0 || std.ascii.eqlIgnoreCase(s, "auto")) return .Auto;
    if (std.ascii.eqlIgnoreCase(s, "normal")) return .Normal;
    if (std.ascii.eqlIgnoreCase(s, "stretch")) return .Stretch;
    if (std.ascii.eqlIgnoreCase(s, "start")) return .Start;
    if (std.ascii.eqlIgnoreCase(s, "end")) return .End;
    if (std.ascii.eqlIgnoreCase(s, "flex-start")) return .FlexStart;
    if (std.ascii.eqlIgnoreCase(s, "flex-end")) return .FlexEnd;
    if (std.ascii.eqlIgnoreCase(s, "center")) return .Center;
    if (std.ascii.eqlIgnoreCase(s, "baseline") || std.ascii.eqlIgnoreCase(s, "first baseline")) return .Baseline;
    if (std.ascii.eqlIgnoreCase(s, "last baseline")) return .LastBaseline;
    if (std.ascii.eqlIgnoreCase(s, "left")) return .Left;
    if (std.ascii.eqlIgnoreCase(s, "right")) return .Right;
    if (std.ascii.eqlIgnoreCase(s, "self-start")) return .SelfStart;
    if (std.ascii.eqlIgnoreCase(s, "self-end")) return .SelfEnd;
    return .Normal;
}

fn ma_parseContentAlignKind(raw: []const u8): MoliContentAlignKind {
    const s = ma_stripSafePrefix(raw);
    if (s.len == 0 || std.ascii.eqlIgnoreCase(s, "normal")) return .Normal;
    if (std.ascii.eqlIgnoreCase(s, "stretch")) return .Stretch;
    if (std.ascii.eqlIgnoreCase(s, "start")) return .Start;
    if (std.ascii.eqlIgnoreCase(s, "baseline") || std.ascii.eqlIgnoreCase(s, "first baseline")) return .Baseline;
    if (std.ascii.eqlIgnoreCase(s, "end")) return .End;
    if (std.ascii.eqlIgnoreCase(s, "last baseline")) return .LastBaseline;
    if (std.ascii.eqlIgnoreCase(s, "flex-start")) return .FlexStart;
    if (std.ascii.eqlIgnoreCase(s, "flex-end")) return .FlexEnd;
    if (std.ascii.eqlIgnoreCase(s, "center")) return .Center;
    if (std.ascii.eqlIgnoreCase(s, "space-between")) return .SpaceBetween;
    if (std.ascii.eqlIgnoreCase(s, "space-around")) return .SpaceAround;
    if (std.ascii.eqlIgnoreCase(s, "space-evenly")) return .SpaceEvenly;
    if (std.ascii.eqlIgnoreCase(s, "left")) return .Left;
    if (std.ascii.eqlIgnoreCase(s, "right")) return .Right;
    if (std.ascii.eqlIgnoreCase(s, "self-start")) return .SelfStart;
    if (std.ascii.eqlIgnoreCase(s, "self-end")) return .SelfEnd;
    return .Normal;
}

fn ma_isCalcSizeExpr(l: LengthPercentageOrAuto): bool {
    return l.is_calc && l.calc_expr.len >= 12 && std.ascii.startsWithIgnoreCase(l.calc_expr, "calc-size(");
}

fn ma_extractCalcSizeExpr(l: LengthPercentageOrAuto): []const u8 {
    if (ma_isCalcSizeExpr(l)) return l.calc_expr;
    return "";
}

fn ma_mapIntrinsicKind(l: LengthPercentageOrAuto): MoliIntrinsicKind {
    switch (l.intrinsic) {
        .MinContent => return MoliIntrinsicKind.MinContent,
        .MaxContent => return MoliIntrinsicKind.MaxContent,
        .FitContent => return MoliIntrinsicKind.FitContent,
        .Stretch => return MoliIntrinsicKind.Stretch,
        .Content => return MoliIntrinsicKind.Content,
        .None => return MoliIntrinsicKind.None,
    }
}

fn ma_containsAsciiCI(haystack: []const u8, needle: []const u8): bool {
    if (needle.len == 0 || haystack.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= haystack.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(haystack[i .. i + needle.len], needle)) {
            return true;
        }
    }
    return false;
}

fn ma_hasAnchorExpr(l: LengthPercentageOrAuto): bool {
    return l.is_calc && (ma_containsAsciiCI(l.calc_expr, "anchor(") || ma_containsAsciiCI(l.calc_expr, "anchor-size("));
}

fn ma_extractCalcDim(
    l: LengthPercentageOrAuto,
    font_px: f32,
    root_font_px: f32,
    viewport_w: f32,
    viewport_h: f32,
    is_vertical: bool,
): MoliCalcDim {
    if (l.is_auto || l.is_none || l.isIntrinsic() || !l.is_calc || ma_isCalcSizeExpr(l) || ma_hasAnchorExpr(l)) {
        return MoliCalcDim{};
    }
    const px0 = l.resolvePxWithWritingMode(0.0, font_px, root_font_px, viewport_w, viewport_h, is_vertical);
    const px100 = l.resolvePxWithWritingMode(100.0, font_px, root_font_px, viewport_w, viewport_h, is_vertical);
    if (!std.math.isFinite(px0) || !std.math.isFinite(px100)) {
        return MoliCalcDim{};
    }
    const pct_ratio = (px100 - px0) / 100.0;
    const has_pct = (l.calc_expr.len > 0 && std.mem.indexOfScalar(u8, l.calc_expr, '%') != null);
    if (!has_pct && pct_ratio == 0.0) {
        return MoliCalcDim{};
    }
    return MoliCalcDim{
        has_calc: true,
        has_percent: has_pct || pct_ratio != 0.0,
        px: px0,
        pct_ratio: pct_ratio,
        expr: l.calc_expr,
        font_px: font_px,
        root_font_px: root_font_px,
        viewport_w: viewport_w,
        viewport_h: viewport_h,
        is_vertical: is_vertical,
    };
}

fn ma_trimAscii(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\r\n");
}

fn ma_parseCalcLinearDim(
    raw_val: []const u8,
    font_px: f32,
    root_font_px: f32,
): MoliCalcDim {
    const s = ma_trimAscii(raw_val);
    if (s.len < 6) return MoliCalcDim{};
    if (!std.ascii.eqlIgnoreCase(s[0..5], "calc(")) return MoliCalcDim{};
    let end_idx = s.len;
    if (s[s.len - 1] == ')') {
        end_idx = s.len - 1;
    }
    const inner = ma_trimAscii(s[5..end_idx]);
    if (inner.len == 0) return MoliCalcDim{};

    let px_sum: f32 = 0.0;
    let pct_sum: f32 = 0.0;
    let sign: f32 = 1.0;
    let i: usize = 0;
    let has_term: bool = false;
    while (i < inner.len) {
        while (i < inner.len && (inner[i] == ' ' || inner[i] == '\t' || inner[i] == '\r' || inner[i] == '\n')) : (i += 1) {}
        if (i >= inner.len) break;
        if (inner[i] == '+') {
            sign = 1.0;
            i += 1;
            continue;
        }
        if (inner[i] == '-' && (i + 1 >= inner.len || inner[i + 1] == ' ' || inner[i + 1] == '\t')) {
            sign = -1.0;
            i += 1;
            continue;
        }
        const tok_start = i;
        while (i < inner.len && inner[i] != ' ' && inner[i] != '\t' && inner[i] != '\r' && inner[i] != '\n' && inner[i] != '+') : (i += 1) {}
        const tok = inner[tok_start..i];
        if (tok.len == 0) continue;
        if (tok[tok.len - 1] == '%') {
            if (num := std.fmt.parseFloat(f32, tok[0 .. tok.len - 1]) catch null) {
                pct_sum += sign * (num / 100.0);
                has_term = true;
                sign = 1.0;
            } else {
                return MoliCalcDim{};
            }
        } else if (tok.len >= 2 && std.ascii.eqlIgnoreCase(tok[tok.len - 2 .. tok.len], "px")) {
            if (num := std.fmt.parseFloat(f32, tok[0 .. tok.len - 2]) catch null) {
                px_sum += sign * num;
                has_term = true;
                sign = 1.0;
            } else {
                return MoliCalcDim{};
            }
        } else if (tok.len >= 3 && std.ascii.eqlIgnoreCase(tok[tok.len - 3 .. tok.len], "rem")) {
            if (num := std.fmt.parseFloat(f32, tok[0 .. tok.len - 3]) catch null) {
                px_sum += sign * num * root_font_px;
                has_term = true;
                sign = 1.0;
            } else {
                return MoliCalcDim{};
            }
        } else if (tok.len >= 2 && std.ascii.eqlIgnoreCase(tok[tok.len - 2 .. tok.len], "em")) {
            if (num := std.fmt.parseFloat(f32, tok[0 .. tok.len - 2]) catch null) {
                px_sum += sign * num * font_px;
                has_term = true;
                sign = 1.0;
            } else {
                return MoliCalcDim{};
            }
        } else {
            return MoliCalcDim{};
        }
    }
    if (!has_term) return MoliCalcDim{};
    return MoliCalcDim{
        has_calc: true,
        px: px_sum,
        pct_ratio: pct_sum,
    };
}

struct GapCalcPair {
    row_calc: MoliCalcDim = MoliCalcDim{},
    col_calc: MoliCalcDim = MoliCalcDim{},
}

fn ma_isCjkLang(doc: *const Document, start_id: NodeId): bool {
    let cur: NodeId = start_id;
    let steps: u32 = 0;
    while (cur != NULL_NODE && @as(usize, cur) < doc.nodes.items.len && steps < 128) : (steps += 1) {
        if (lang_raw := doc.getAttribute(cur, "lang")) {
            const lang = std.mem.trim(u8, lang_raw, " \t\r\n");
            if (lang.len >= 2) {
                const c0 = std.ascii.toLower(lang[0]);
                const c1 = std.ascii.toLower(lang[1]);
                const boundary = (lang.len == 2 || lang[2] == '-' || lang[2] == '_');
                if (boundary && ((c0 == 'j' && c1 == 'a') || (c0 == 'z' && c1 == 'h'))) {
                    return true;
                }
            }
            return false;
        }
        cur = doc.nodes.items[@as(usize, cur)].parent;
    }
    return false;
}

fn ma_extractGapCalcsFromStyleAttr(
    style_attr: []const u8,
    font_px: f32,
    root_font_px: f32,
): GapCalcPair {
    let out = GapCalcPair{};
    if (style_attr.len == 0) return out;
    let decl_it = std.mem.splitScalar(u8, style_attr, ';');
    while (decl := decl_it.next()) {
        const d = ma_trimAscii(decl);
        if (d.len == 0) continue;
        if (colon := std.mem.indexOfScalar(u8, d, ':')) {
            const prop = ma_trimAscii(d[0..colon]);
            const val = ma_trimAscii(d[colon + 1 .. d.len]);
            if (std.ascii.eqlIgnoreCase(prop, "gap") || std.ascii.eqlIgnoreCase(prop, "grid-gap")) {
                const c = ma_parseCalcLinearDim(val, font_px, root_font_px);
                if (c.has_calc) {
                    out.row_calc = c;
                    out.col_calc = c;
                }
            } else if (std.ascii.eqlIgnoreCase(prop, "row-gap") || std.ascii.eqlIgnoreCase(prop, "grid-row-gap")) {
                const c = ma_parseCalcLinearDim(val, font_px, root_font_px);
                if (c.has_calc) {
                    out.row_calc = c;
                }
            } else if (std.ascii.eqlIgnoreCase(prop, "column-gap") || std.ascii.eqlIgnoreCase(prop, "grid-column-gap")) {
                const c = ma_parseCalcLinearDim(val, font_px, root_font_px);
                if (c.has_calc) {
                    out.col_calc = c;
                }
            }
        }
    }
    return out;
}

fn ma_mapDimValue(
    l: LengthPercentageOrAuto,
    font_px: f32,
    root_font_px: f32,
    viewport_w: f32,
    viewport_h: f32,
    is_vertical: bool,
): stylo.DimValue {
    if (l.is_auto || l.is_none || l.isIntrinsic() || ma_isCalcSizeExpr(l) || ma_hasAnchorExpr(l)) {
        return stylo.DimValue.autoVal();
    }
    if (!l.is_calc && l.vp_unit == .None && l.length.unit == CssUnit.Percent) {
        const pct: f32 = @floatCast(l.length.value);
        if (std.math.isFinite(pct)) {
            return stylo.DimValue.percent(pct);
        }
        return stylo.DimValue.autoVal();
    }
    const px = l.resolvePxWithWritingMode(0.0, font_px, root_font_px, viewport_w, viewport_h, is_vertical);
    if (!std.math.isFinite(px)) {
        return stylo.DimValue.autoVal();
    }
    if (l.is_calc) {
        const expr_trim = ma_trimAscii(l.calc_expr);
        const is_plain_calc = expr_trim.len >= 5
            && std.ascii.startsWithIgnoreCase(expr_trim, "calc(")
            && std.mem.indexOfScalar(u8, expr_trim, ',') == null;
        if (is_plain_calc) {
            const px100 = l.resolvePxWithWritingMode(100.0, font_px, root_font_px, viewport_w, viewport_h, is_vertical);
            if (std.math.isFinite(px100)) {
                const pct_ratio = (px100 - px) / 100.0;
                if (px == 0.0 && pct_ratio != 0.0) {
                    return stylo.DimValue.percent(pct_ratio * 100.0);
                }
            }
        }
    }
    return stylo.DimValue.px(px);
}

fn ma_mapNonNegPx(
    l: LengthPercentageOrAuto,
    font_px: f32,
    root_font_px: f32,
    viewport_w: f32,
    viewport_h: f32,
    is_vertical: bool,
): f32 {
    if (l.is_auto || l.is_none || l.isIntrinsic()) {
        return 0.0;
    }
    const px = l.resolvePxWithWritingMode(0.0, font_px, root_font_px, viewport_w, viewport_h, is_vertical);
    if (!std.math.isFinite(px) || px < 0.0) {
        return 0.0;
    }
    return px;
}

fn ma_mapPaddingOrNegPct(
    l: LengthPercentageOrAuto,
    font_px: f32,
    root_font_px: f32,
    viewport_w: f32,
    viewport_h: f32,
    is_vertical: bool,
): f32 {
    if (l.is_auto || l.is_none || l.isIntrinsic()) {
        return 0.0;
    }
    if (!l.is_calc && l.vp_unit == .None && l.length.unit == CssUnit.Percent) {
        const pct: f32 = @floatCast(l.length.value);
        if (std.math.isFinite(pct) && pct >= 0.0) {
            return -(pct + 1.0);
        }
        return 0.0;
    }
    return ma_mapNonNegPx(l, font_px, root_font_px, viewport_w, viewport_h, is_vertical);
}

fn ma_clampFontWeight(w: f32): u16 {
    if (!std.math.isFinite(w) || w <= 0.0) {
        return 400;
    }
    if (w < 1.0) {
        return 1;
    }
    if (w > 1000.0) {
        return 1000;
    }
    return @as(u16, @intFromFloat(@round(w)));
}

fn ma_computedStyleToStyloValuesWithViewport(
    cs: *const ComputedStyle,
    viewport_w: f32,
    viewport_h: f32,
): stylo.ComputedValues {
    return ma_computedStyleToStyloValuesWithViewportAndRoot(cs, viewport_w, viewport_h, 16.0);
}

fn ma_computedStyleToStyloValuesWithViewportAndRoot(
    cs: *const ComputedStyle,
    viewport_w: f32,
    viewport_h: f32,
    root_font_px: f32,
): stylo.ComputedValues {
    let cv = stylo.ComputedValues.initial();
    const font_px: f32 = if (std.math.isFinite(cs.font_size_px) && cs.font_size_px >= 0.0) cs.font_size_px else 16.0;
    const is_vert = cs.writing_mode.isVertical();

    // Inherited font
    cv.inherited_font.font_size_px = font_px;
    cv.inherited_font.font_weight = ma_clampFontWeight(cs.font_weight);
    cv.inherited_font.line_height_is_normal = !cs.has_line_height;
    cv.inherited_font.line_height_px = cs.resolvedLineHeight();

    // Inherited text
    cv.inherited_text.color = ma_mapColor(cs.color);
    cv.inherited_text.white_space = ma_mapWhiteSpace(cs.white_space);
    cv.inherited_text.text_align = ma_mapTextAlign(cs.text_align);
    cv.inherited_text.word_spacing_px = cs.word_spacing_px;
    cv.text_extra.word_spacing_px = cs.word_spacing_px;

    // Inherited box
    cv.inherited_box.visibility = ma_mapVisibility(cs.visibility);
    cv.inherited_box.direction = ma_mapDirection(cs.direction);
    cv.inherited_box.writing_mode = ma_mapWritingMode(cs.writing_mode);

    // Inherited table
    cv.inherited_table.border_collapse = ma_mapBorderCollapse(cs.border_collapse);
    cv.inherited_table.border_spacing_h_px = if (cs.border_spacing_h > 0.0) cs.border_spacing_h else 0.0;
    cv.inherited_table.border_spacing_v_px = if (cs.border_spacing_v > 0.0) cs.border_spacing_v else 0.0;
    cv.inherited_table.caption_side = ma_mapCaptionSide(cs.caption_side);

    // Inherited list
    cv.inherited_list.list_style_type = if (cs.has_marker_content_none || (cs.has_list_style_string && cs.list_style_string_len == 0)) .None else ma_mapListStyleType(cs.list_style_type);
    cv.inherited_list.list_style_position = ma_mapListStylePosition(cs.list_style_position);

    // Box style
    cv.box.display = ma_mapDisplay(cs.display);
    cv.box.box_sizing = ma_mapBoxSizing(cs.box_sizing);
    cv.box.overflow_x = ma_mapOverflow(cs.overflow_x);
    cv.box.overflow_y = ma_mapOverflow(cs.overflow_y);
    cv.box.float_mode = ma_mapFloat(cs.float_mode);
    cv.box.clear_mode = ma_mapClear(cs.clear_mode);
    cv.box.table_layout = ma_mapTableLayout(cs.table_layout);
    const ch_val: f32 = @floatCast(cs.width.length.value);
    cv.box.width = if (!cs.width.is_auto && !cs.width.is_none && !cs.width.is_calc && cs.width.vp_unit == .None && cs.width.length.unit == CssUnit.Ch && cs.hasFontFamily("monospace"))
        stylo.DimValue.px(ch_val * font_px * 0.60)
    else
        ma_mapDimValue(cs.width, font_px, root_font_px, viewport_w, viewport_h, is_vert);
    cv.box.height = ma_mapDimValue(cs.height, font_px, root_font_px, viewport_w, viewport_h, is_vert);
    cv.box.min_width = if (cs.weights[6] == 0 || cs.min_width.is_auto) stylo.DimValue.autoVal() else ma_mapDimValue(cs.min_width, font_px, root_font_px, viewport_w, viewport_h, is_vert);
    cv.box.min_height = if (cs.weights[7] == 0 || cs.min_height.is_auto) stylo.DimValue.autoVal() else ma_mapDimValue(cs.min_height, font_px, root_font_px, viewport_w, viewport_h, is_vert);
    cv.box.max_width = ma_mapDimValue(cs.max_width, font_px, root_font_px, viewport_w, viewport_h, is_vert);
    cv.box.max_height = ma_mapDimValue(cs.max_height, font_px, root_font_px, viewport_w, viewport_h, is_vert);

    // Position style
    cv.position.position = ma_mapPosition(cs.position);
    cv.position.top = ma_mapDimValue(cs.top, font_px, root_font_px, viewport_w, viewport_h, is_vert);
    cv.position.right = ma_mapDimValue(cs.right, font_px, root_font_px, viewport_w, viewport_h, is_vert);
    cv.position.bottom = ma_mapDimValue(cs.bottom, font_px, root_font_px, viewport_w, viewport_h, is_vert);
    cv.position.left = ma_mapDimValue(cs.left, font_px, root_font_px, viewport_w, viewport_h, is_vert);
    cv.position.z_index = cs.z_index;
    cv.position.z_index_auto = !cs.has_z_index;

    // Flex / Grid style
    cv.flex_grid.flex_direction = ma_mapFlexDirection(cs.flex_direction);
    cv.flex_grid.flex_wrap = ma_mapFlexWrap(cs.flex_wrap);
    cv.flex_grid.justify_content = ma_mapJustifyContent(cs.justify_content);
    cv.flex_grid.align_items = ma_mapAlignItems(cs.align_items);
    cv.flex_grid.align_self = ma_mapAlignSelf(cs.align_self);
    cv.flex_grid.flex_grow = if (std.math.isFinite(cs.flex_grow) && cs.flex_grow > 0.0) cs.flex_grow else 0.0;
    cv.flex_grid.flex_shrink = if (std.math.isFinite(cs.flex_shrink) && cs.flex_shrink >= 0.0) cs.flex_shrink else 1.0;
    cv.flex_grid.flex_basis = ma_mapDimValue(cs.flex_basis, font_px, root_font_px, viewport_w, viewport_h, is_vert);
    cv.flex_grid.row_gap_px = if (std.math.isFinite(cs.row_gap) && cs.row_gap > 0.0) cs.row_gap else 0.0;
    cv.flex_grid.column_gap_px = if (std.math.isFinite(cs.column_gap) && cs.column_gap > 0.0) cs.column_gap else 0.0;
    cv.flex_grid.order = cs.order;

    // Margin / Padding / Border
    cv.mpb.margin_top = ma_mapDimValue(cs.margin_top, font_px, root_font_px, viewport_w, viewport_h, is_vert);
    cv.mpb.margin_right = ma_mapDimValue(cs.margin_right, font_px, root_font_px, viewport_w, viewport_h, is_vert);
    cv.mpb.margin_bottom = ma_mapDimValue(cs.margin_bottom, font_px, root_font_px, viewport_w, viewport_h, is_vert);
    cv.mpb.margin_left = ma_mapDimValue(cs.margin_left, font_px, root_font_px, viewport_w, viewport_h, is_vert);

    cv.mpb.padding_top_px = ma_mapPaddingOrNegPct(cs.padding_top, font_px, root_font_px, viewport_w, viewport_h, is_vert);
    cv.mpb.padding_right_px = ma_mapPaddingOrNegPct(cs.padding_right, font_px, root_font_px, viewport_w, viewport_h, is_vert);
    cv.mpb.padding_bottom_px = ma_mapPaddingOrNegPct(cs.padding_bottom, font_px, root_font_px, viewport_w, viewport_h, is_vert);
    cv.mpb.padding_left_px = ma_mapPaddingOrNegPct(cs.padding_left, font_px, root_font_px, viewport_w, viewport_h, is_vert);

    const bt: f32 = if (std.math.isFinite(cs.border_top_width) && cs.border_top_width > 0.0) cs.border_top_width else 0.0;
    const br: f32 = if (std.math.isFinite(cs.border_right_width) && cs.border_right_width > 0.0) cs.border_right_width else 0.0;
    const bb: f32 = if (std.math.isFinite(cs.border_bottom_width) && cs.border_bottom_width > 0.0) cs.border_bottom_width else 0.0;
    const bl: f32 = if (std.math.isFinite(cs.border_left_width) && cs.border_left_width > 0.0) cs.border_left_width else 0.0;

    cv.mpb.border_top_width_px = bt;
    cv.mpb.border_right_width_px = br;
    cv.mpb.border_bottom_width_px = bb;
    cv.mpb.border_left_width_px = bl;
    cv.mpb.border_top_style = if (cs.border_top_style == 2) stylo.BorderStyleKind.Hidden else if (bt > 0.0) stylo.BorderStyleKind.Solid else stylo.BorderStyleKind.None;
    cv.mpb.border_right_style = if (cs.border_right_style == 2) stylo.BorderStyleKind.Hidden else if (br > 0.0) stylo.BorderStyleKind.Solid else stylo.BorderStyleKind.None;
    cv.mpb.border_bottom_style = if (cs.border_bottom_style == 2) stylo.BorderStyleKind.Hidden else if (bb > 0.0) stylo.BorderStyleKind.Solid else stylo.BorderStyleKind.None;
    cv.mpb.border_left_style = if (cs.border_left_style == 2) stylo.BorderStyleKind.Hidden else if (bl > 0.0) stylo.BorderStyleKind.Solid else stylo.BorderStyleKind.None;

    cv.mpb.border_top_color = ma_mapColor(if (cs.has_border_top_color) cs.border_top_color else cs.border_color);
    cv.mpb.border_right_color = ma_mapColor(if (cs.has_border_right_color) cs.border_right_color else cs.border_color);
    cv.mpb.border_bottom_color = ma_mapColor(if (cs.has_border_bottom_color) cs.border_bottom_color else cs.border_color);
    cv.mpb.border_left_color = ma_mapColor(if (cs.has_border_left_color) cs.border_left_color else cs.border_color);
    cv.mpb.border_radius_px = ma_mapNonNegPx(cs.border_radius, font_px, root_font_px, viewport_w, viewport_h, is_vert);

    // Background & opacity
    cv.effects.background_color = ma_mapColor(cs.background_color);
    cv.effects.opacity = if (std.math.isFinite(cs.opacity)) cs.opacity else 1.0;

    // Text extra
    cv.text_extra.word_break = ma_mapWordBreak(cs.word_break);
    cv.text_extra.unicode_bidi = ma_mapUnicodeBidi(cs.unicode_bidi);
    cv.text_extra.vertical_align = ma_mapVerticalAlign(cs.vertical_align_kind);
    cv.text_extra.vertical_align_px = cs.vertical_align_length.resolvePx(cs.resolvedLineHeight(), font_px, root_font_px, viewport_w, viewport_h);
    let deco_bits: u8 = stylo.TEXT_DECORATION_NONE;
    if (cs.text_decoration_underline) {
        deco_bits = deco_bits | stylo.TEXT_DECORATION_UNDERLINE;
    }
    if (cs.text_decoration_overline) {
        deco_bits = deco_bits | stylo.TEXT_DECORATION_OVERLINE;
    }
    if (cs.text_decoration_line_through) {
        deco_bits = deco_bits | stylo.TEXT_DECORATION_LINE_THROUGH;
    }
    cv.text_extra.text_decoration_line = deco_bits;
    if (cs.has_text_decoration_color) {
        cv.text_extra.text_decoration_color = ma_mapColor(cs.text_decoration_color);
    }

    // Visual effects
    cv.visual.isolation = if (cs.isolation_isolate) stylo.IsolationKind.Isolate else stylo.IsolationKind.Auto;
    cv.visual.has_clip_path = cs.clip_path_inset.has_clip;
    cv.visual.has_filter_effect = cs.has_filter_effect;
    cv.visual.establishes_filter_containing_block = cs.has_filter_effect;
    cv.visual.pointer_events_none = cs.pointer_events_none;
    if (!cs.outline_style_none && cs.outline_width > 0.0) {
        cv.visual.outline_width_px = cs.outline_width;
        cv.visual.outline_style = stylo.BorderStyleKind.Solid;
        cv.visual.outline_color = ma_mapColor(cs.outline_color);
        cv.visual.outline_offset_px = cs.outline_offset;
    }
    if (cs.box_shadow.has_shadow) {
        cv.visual.box_shadow_count = 1;
        cv.visual.box_shadow_blur = cs.box_shadow.blur;
    }
    const has_tx_prop = !cs.transform_tx.is_auto && !cs.transform_tx.is_none;
    const has_ty_prop = !cs.transform_ty.is_auto && !cs.transform_ty.is_none;
    const tx = cs.transform_tx.resolvePx(0.0, font_px, root_font_px, viewport_w, viewport_h);
    const ty = cs.transform_ty.resolvePx(0.0, font_px, root_font_px, viewport_w, viewport_h);
    const tx_nz = std.math.isFinite(tx) && tx != 0.0;
    const ty_nz = std.math.isFinite(ty) && ty != 0.0;
    const tx_pct = has_tx_prop && (
        (cs.transform_tx.length.unit == CssUnit.Percent && cs.transform_tx.length.value != 0.0)
        || cs.transform_tx.is_calc
        || (cs.transform_tx.has_anim_mix && cs.transform_tx.anim_pct != 0.0)
    );
    const ty_pct = has_ty_prop && (
        (cs.transform_ty.length.unit == CssUnit.Percent && cs.transform_ty.length.value != 0.0)
        || cs.transform_ty.is_calc
        || (cs.transform_ty.has_anim_mix && cs.transform_ty.anim_pct != 0.0)
    );
    if (tx_nz || ty_nz || tx_pct || ty_pct) {
        const mat: [6]f32 = [1.0, 0.0, 0.0, 1.0, if (tx_nz) tx else 0.0, if (ty_nz) ty else 0.0];
        cv.visual.transform_matrix = mat;
        cv.visual.has_transform = true;
        cv.visual.establishes_transform_containing_block = true;
    } else if (cs.has_transform_prop) {
        cv.visual.establishes_transform_containing_block = true;
    }

    // Containment & aspect-ratio
    if (std.math.isFinite(cs.aspect_ratio) && cs.aspect_ratio > 0.0) {
        cv.containment.aspect_ratio = cs.aspect_ratio;
    } else {
        cv.containment.aspect_ratio = null;
    }
    cv.containment.contain_layout = cs.contain_layout;
    cv.containment.contain_paint = cs.contain_paint;
    cv.containment.contain_size = cs.contain_size || cs.contain_inline_size || (cs.container_type == ContainerType.Size);
    cv.containment.contain_style = cs.contain_style;
    const eff_sb_w: u8 = if (cs.scrollbar_width == 0 && cs.webkit_scrollbar_hidden && !cs.scrollbar_color_non_auto) 2 else cs.scrollbar_width;
    cv.containment.scrollbar_width = if (eff_sb_w == 1) .Thin else if (eff_sb_w == 2) .None else .Auto;
    cv.containment.scrollbar_gutter_stable = cs.scrollbar_gutter_stable;

    return cv;
}

// ============================================================================
// Public Adapter Entry Points
// ============================================================================

/// Converts a CapSurf cascade `ComputedStyle` into a Stylo `ComputedValues` struct
/// consumable by the Moli box builder and Taffy layout driver.
pub fn computedStyleToStyloValues(cs: *const ComputedStyle): stylo.ComputedValues {
    return ma_computedStyleToStyloValuesWithViewport(cs, 800.0, 600.0);
}

/// Serializes CapSurf `ComputedStyle` grid track arrays into a space-delimited CSS track list
/// consumable by `taffy.parseGridTemplateTracks` (e.g. `"100px 1fr 1fr"` or `"30px 50px 50px"`).
fn ma_formatGridTracks(
    allocator: std.mem.Allocator,
    tracks: []const LengthPercentageOrAuto,
    auto_as_fr: bool,
    font_px: f32,
    root_font_px: f32,
    viewport_w: f32,
    viewport_h: f32,
): ([]u8)! {
    let buf = OwnedBytes.init(allocator);

    let ti: usize = 0;
    while (ti < tracks.len) : (ti += 1) {
        if (ti > 0) {
            buf.appendByte(' ')?;
        }
        const t = tracks[ti];
        if (t.is_auto || t.is_none || t.isIntrinsic()) {
            if (auto_as_fr) {
                buf.appendSlice("1fr")?;
            } else {
                buf.appendSlice("auto")?;
            }
        } else if (!t.is_calc && t.length.unit == CssUnit.Percent) {
            const pct: f32 = @floatCast(t.length.value);
            if (std.math.isFinite(pct) && pct >= 0.0) {
                let tmp: [48]u8 = [0; 48];
                const s = std.fmt.bufPrint(&tmp, "{d}%", .{pct}) catch "auto";
                buf.appendSlice(s)?;
            } else {
                buf.appendSlice(if (auto_as_fr) "1fr" else "auto")?;
            }
        } else {
            const px = t.resolvePx(0.0, font_px, root_font_px, viewport_w, viewport_h);
            if (std.math.isFinite(px) && px >= 0.0) {
                let tmp: [48]u8 = [0; 48];
                const s = std.fmt.bufPrint(&tmp, "{d}px", .{px}) catch "auto";
                buf.appendSlice(s)?;
            } else {
                buf.appendSlice(if (auto_as_fr) "1fr" else "auto")?;
            }
        }
    }

    return buf.toOwnedSlice();
}

fn ma_sanitizeCoord(v: f32): f32 {
    if (!std.math.isFinite(v)) return 0.0;
    if (v > 1.0e6) return 1.0e6;
    if (v < -1.0e6) return -1.0e6;
    return v;
}

/// Executes the full Moli + Taffy layout pipeline for `doc` and `styles`, then projects
/// every DOM-backed `LayoutBoxNode` back into a `NodeId`-indexed `MoliProjectedBox` array.
pub fn computeMoliProjectedBoxes(
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const ComputedStyle,
    viewport_w: f32,
    viewport_h: f32,
): ManagedVec<MoliProjectedBox>! {
    return computeMoliProjectedBoxesWithSticky(allocator, doc, styles, viewport_w, viewport_h, [], "");
}

pub fn computeMoliProjectedBoxesWithSticky(
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const ComputedStyle,
    viewport_w: f32,
    viewport_h: f32,
    sticky_sb: []const u8,
    doc_url: []const u8,
): ManagedVec<MoliProjectedBox>! {
    return computeMoliProjectedWithFragments(allocator, doc, styles, viewport_w, viewport_h, sticky_sb, doc_url, null, null);
}

pub fn computeMoliProjectedWithFragments(
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const ComputedStyle,
    viewport_w: f32,
    viewport_h: f32,
    sticky_sb: []const u8,
    doc_url: []const u8,
    out_inline_frags: (*ManagedVec<InlineBoxFragmentRecord>)?,
    out_text_frags: (*ManagedVec<TextRunFragmentRecord>)?,
): ManagedVec<MoliProjectedBox>! {
    const eff_vw: f32 = if (std.math.isFinite(viewport_w) && viewport_w > 0.0) viewport_w else 800.0;
    const eff_vh: f32 = if (std.math.isFinite(viewport_h) && viewport_h > 0.0) viewport_h else 600.0;

    let stylo_styles_vec = ManagedVec<stylo.ComputedValues>.init(allocator);
    stylo_styles_vec.reserve(styles.len)?;
    stylo_styles_vec.len = styles.len;
    stylo_styles_vec.items = if (styles.len == 0) stylo_styles_vec.buf[0..0] else stylo_styles_vec.buf[0..styles.len];
    let stylo_styles = stylo_styles_vec.asMutSlice();

    let grid_placements_vec = ManagedVec<MoliGridItemPlacement>.init(allocator);
    grid_placements_vec.reserve(styles.len)?;
    grid_placements_vec.len = styles.len;
    grid_placements_vec.items = if (styles.len == 0) grid_placements_vec.buf[0..0] else grid_placements_vec.buf[0..styles.len];
    let grid_placements = grid_placements_vec.asMutSlice();

    let owned_grid_strs = ManagedVec<[]u8>.init(allocator);
    defer {
        let gi: usize = 0;
        while (gi < owned_grid_strs.items.len) : (gi += 1) {
            // Frees owned slice returned by ma_formatGridTracks().
            unsafe { allocator.free(owned_grid_strs.items[gi]); }
        }
    }

    let root_font_px: f32 = 16.0;
    let vp_vw: f32 = eff_vw;
    let vp_vh: f32 = eff_vh;
    if (doc.root_element != NULL_NODE && @as(usize, doc.root_element) < styles.len) {
        const root_cs = &styles[@as(usize, doc.root_element)];
        const rfs = root_cs.font_size_px;
        if (std.math.isFinite(rfs) && rfs > 0.0) {
            root_font_px = rfs;
        }
        const eff_sb_w: u8 = if (root_cs.scrollbar_width == 0 && root_cs.webkit_scrollbar_hidden && !root_cs.scrollbar_color_non_auto) 2 else root_cs.scrollbar_width;
        const sb_thickness: f32 = if (eff_sb_w == 2) 0.0 else if (eff_sb_w == 1) 8.0 else 15.0;
        if (sb_thickness > 0.0) {
            const gutter_mult: f32 = if (root_cs.scrollbar_gutter_stable && root_cs.scrollbar_gutter_both_edges) 2.0 else 1.0;
            const has_root_y_sb = (root_cs.overflow_y == OverflowMode.Scroll) || (root_cs.overflow_y == OverflowMode.Auto && root_cs.scrollbar_gutter_stable);
            const has_root_x_sb = (root_cs.overflow_x == OverflowMode.Scroll) || (root_cs.overflow_x == OverflowMode.Auto && root_cs.scrollbar_gutter_stable);
            if (root_cs.writing_mode.isVertical()) {
                if (has_root_x_sb) vp_vh = @max(0.0, vp_vh - sb_thickness * gutter_mult);
                if (root_cs.overflow_y == OverflowMode.Scroll) vp_vw = @max(0.0, vp_vw - sb_thickness);
            } else {
                if (has_root_y_sb) vp_vw = @max(0.0, vp_vw - sb_thickness * gutter_mult);
                if (root_cs.overflow_x == OverflowMode.Scroll) vp_vh = @max(0.0, vp_vh - sb_thickness);
            }
        }
    }

    let si: usize = 0;
    while (si < styles.len) : (si += 1) {
        const cs = &styles[si];
        let cv = ma_computedStyleToStyloValuesWithViewportAndRoot(cs, vp_vw, vp_vh, root_font_px);
        // Align implicit list-style-type with formatListMarker (cascade.cp): list-items not inside
        // an `<ol>` (e.g. inside `<ul>`/`<menu>` or directly under `<div>`) default to `.Disc`.
        if (!cs.has_marker_resolved_content
            && !cs.has_list_style_string
            && cs.weights[PROP_LIST_STYLE_TYPE] == 0
            && cs.list_style_type == ListStyleType.Decimal
            && si < doc.nodes.items.len
            && doc.nodes.items[si].node_type == NodeType.Element)
        {
            const si_is_li = (!cs.display.is_keyword && cs.display.pair.is_list_item)
                || (doc.nodes.items[si].hasTag("li") && cs.weights[PROP_DISPLAY] == 0);
            if (si_is_li) {
                let owner_list_tag: u8 = 0; // 0 = none, 1 = ol, 2 = ul/menu
                let anc_id = doc.nodes.items[si].parent;
                let anc_g: usize = 0;
                while (anc_id != NULL_NODE && @as(usize, anc_id) < doc.nodes.items.len && anc_g < 32) : (anc_g += 1) {
                    const an = &doc.nodes.items[@as(usize, anc_id)];
                    if (an.hasTag("ol")) {
                        owner_list_tag = 1;
                        break;
                    }
                    if (an.hasTag("ul") || an.hasTag("menu")) {
                        owner_list_tag = 2;
                        break;
                    }
                    const next_a = an.parent;
                    if (next_a == anc_id) break;
                    anc_id = next_a;
                }
                if (owner_list_tag != 1) {
                    cv.inherited_list.list_style_type = .Disc;
                }
            }
        }
        const font_px: f32 = if (std.math.isFinite(cs.font_size_px) && cs.font_size_px > 0.0) cs.font_size_px else 16.0;

        if (cs.grid_template_columns_len > 0) {
            cv.grid_extra.grid_template_columns_raw = cs.gridTemplateColumnsStr();
        } else if (cs.grid_col_track_count > 0) {
            const cnt: usize = @min(@as(usize, cs.grid_col_track_count), 16);
            const col_s = ma_formatGridTracks(allocator, cs.grid_col_tracks[0..cnt], true, font_px, root_font_px, vp_vw, vp_vh)?;
            errdefer unsafe { allocator.free(col_s); }
            owned_grid_strs.push(col_s)?;
            cv.grid_extra.grid_template_columns_raw = col_s;
        }
        if (cs.grid_template_rows_len > 0) {
            cv.grid_extra.grid_template_rows_raw = cs.gridTemplateRowsStr();
        } else if (cs.grid_row_track_count > 0) {
            const cnt: usize = @min(@as(usize, cs.grid_row_track_count), 16);
            const row_s = ma_formatGridTracks(allocator, cs.grid_row_tracks[0..cnt], false, font_px, root_font_px, vp_vw, vp_vh)?;
            errdefer unsafe { allocator.free(row_s); }
            owned_grid_strs.push(row_s)?;
            cv.grid_extra.grid_template_rows_raw = row_s;
        }
        cv.grid_extra.grid_auto_flow = switch (cs.grid_auto_flow) {
            1 => .Column,
            2 => .RowDense,
            3 => .ColumnDense,
            else => .Row,
        };

        stylo_styles[si] = cv;
        let gap_calcs = GapCalcPair{};
        if (cs.row_gap_has_calc) {
            gap_calcs.row_calc = MoliCalcDim{
                has_calc: true,
                px: cs.row_gap_calc_px,
                pct_ratio: cs.row_gap_calc_pct,
            };
        }
        if (cs.column_gap_has_calc) {
            gap_calcs.col_calc = MoliCalcDim{
                has_calc: true,
                px: cs.column_gap_calc_px,
                pct_ratio: cs.column_gap_calc_pct,
            };
        }
        if ((!gap_calcs.row_calc.has_calc && cs.row_gap == 0.0 && cs.row_gap_pct < 0.0)
            || (!gap_calcs.col_calc.has_calc && cs.column_gap == 0.0 && cs.column_gap_pct < 0.0))
        {
            if (style_attr := doc.getAttribute(@intCast(si), "style")) {
                const inline_calcs = ma_extractGapCalcsFromStyleAttr(style_attr, font_px, root_font_px);
                if (!gap_calcs.row_calc.has_calc && inline_calcs.row_calc.has_calc) {
                    gap_calcs.row_calc = inline_calcs.row_calc;
                }
                if (!gap_calcs.col_calc.has_calc && inline_calcs.col_calc.has_calc) {
                    gap_calcs.col_calc = inline_calcs.col_calc;
                }
            }
        }
        const is_vert_ct = cs.writing_mode.isVertical();
        const has_inline_contain = cs.contain_size || cs.contain_inline_size
            || (cs.container_type == ContainerType.Size) || (cs.container_type == ContainerType.InlineSize);
        const has_block_contain = cs.contain_size || (cs.container_type == ContainerType.Size);
        const ma_before_zero_w = !cs.before_width.is_auto && !cs.before_width.is_none && !cs.before_width.is_calc && cs.before_width.length.value == 0.0;
        const ma_before_is_ib = if (bd := cs.before_display) (bd.isInlineBlock() || bd.isInlineFlex()) else false;
        const ma_before_is_overflow = ma_before_zero_w && (ma_before_is_ib || cs.before_direction != null);
        let wf_asc_r: f32 = 0.0;
        let wf_desc_r: f32 = 0.0;
        let wf_lg_r: f32 = 0.0;
        if (cs.font_family_len > 0) {
            if (wf := lookupLoadedWebfontVMetrics(cs.font_family_buf[0..cs.font_family_len])) {
                wf_asc_r = wf.ascent_ratio;
                wf_desc_r = wf.descent_ratio;
                wf_lg_r = wf.line_gap_ratio;
            }
        }
        grid_placements[si] = MoliGridItemPlacement{
            col_start: cs.grid_col_start,
            col_end: cs.grid_col_end,
            col_span: cs.grid_col_span,
            row_start: cs.grid_row_start,
            row_end: cs.grid_row_end,
            row_span: cs.grid_row_span,
            col_start_raw: cs.gridColStartRawStr(),
            col_end_raw: cs.gridColEndRawStr(),
            row_start_raw: cs.gridRowStartRawStr(),
            row_end_raw: cs.gridRowEndRawStr(),
            grid_area_raw: cs.gridAreaRawStr(),
            grid_template_areas_raw: cs.gridTemplateAreasStr(),
            grid_auto_columns_raw: cs.gridAutoColumnsStr(),
            grid_auto_rows_raw: cs.gridAutoRowsStr(),
            is_rtl: cs.direction == Direction.Rtl,
            writing_mode: ma_writingModeCode(cs.writing_mode),
            ruby_position: cs.ruby_position,
            text_emphasis: cs.text_emphasis,
            text_orientation: cs.text_orientation,
            align_items_kind: ma_parseAlignKind(cs.alignItemsStr()),
            align_items_safe: ma_hasSafePrefix(cs.alignItemsStr()),
            align_self_kind: ma_parseAlignKind(cs.alignSelfStr()),
            align_self_safe: ma_hasSafePrefix(cs.alignSelfStr()),
            justify_items_kind: ma_parseAlignKind(cs.justifyItemsStr()),
            justify_items_safe: ma_hasSafePrefix(cs.justifyItemsStr()),
            justify_self_kind: ma_parseAlignKind(cs.justifySelfStr()),
            justify_self_safe: ma_hasSafePrefix(cs.justifySelfStr()),
            align_content_kind: ma_parseContentAlignKind(cs.alignContentStr()),
            align_content_safe: ma_hasSafePrefix(cs.alignContentStr()),
            align_content_unsafe: ma_hasUnsafePrefix(cs.alignContentStr()),
            justify_content_kind: ma_parseContentAlignKind(cs.justifyContentStr()),
            justify_content_safe: ma_hasSafePrefix(cs.justifyContentStr()),
            justify_content_unsafe: ma_hasUnsafePrefix(cs.justifyContentStr()),
            width_intrinsic: ma_mapIntrinsicKind(cs.width),
            height_intrinsic: ma_mapIntrinsicKind(cs.height),
            min_width_intrinsic: ma_mapIntrinsicKind(cs.min_width),
            min_height_intrinsic: ma_mapIntrinsicKind(cs.min_height),
            max_width_intrinsic: ma_mapIntrinsicKind(cs.max_width),
            max_height_intrinsic: ma_mapIntrinsicKind(cs.max_height),
            flex_basis_intrinsic: ma_mapIntrinsicKind(cs.flex_basis),
            width_calc_size: ma_extractCalcSizeExpr(cs.width),
            height_calc_size: ma_extractCalcSizeExpr(cs.height),
            min_width_calc_size: ma_extractCalcSizeExpr(cs.min_width),
            max_width_calc_size: ma_extractCalcSizeExpr(cs.max_width),
            min_height_calc_size: ma_extractCalcSizeExpr(cs.min_height),
            max_height_calc_size: ma_extractCalcSizeExpr(cs.max_height),
            flex_basis_calc_size: ma_extractCalcSizeExpr(cs.flex_basis),
            calc_size_font_px: font_px,
            calc_size_root_font_px: root_font_px,
            min_width_is_auto: cs.min_width.is_auto || cs.weights[6] == 0,
            min_height_is_auto: cs.min_height.is_auto || cs.weights[7] == 0,
            width_reverted_to_ua: cs.width_reverted_to_ua,
            height_reverted_to_ua: cs.height_reverted_to_ua,
            before_content: if (styles[si].has_before_content && styles[si].before_content_len > 0 && !ma_before_is_overflow) styles[si].getBeforeContent() else "",
            after_content: if (styles[si].has_after_content && styles[si].after_content_len > 0) styles[si].getAfterContent() else "",
            has_before_content: styles[si].has_before_content && !ma_before_is_overflow,
            has_after_content: styles[si].has_after_content,
            before_display: if (bd := styles[si].before_display) ma_mapDisplay(bd) else stylo.DisplayKind.Inline,
            after_display: if (ad := styles[si].after_display) ma_mapDisplay(ad) else stylo.DisplayKind.Inline,
            before_grid_area_raw: cs.beforeGridAreaRawStr(),
            content_url: cs.content_url,
            is_ahem: (cs.hasFontFamily("ahem") || cs.webfont.is_ahem),
            is_monospace: cs.hasFontFamily("monospace"),
            x_height_ratio: cs.xHeightRatio(),
            is_flow_root: cs.display.isFlowRoot() || cs.column_count > 0,
            is_list_item: (!cs.display.is_keyword && cs.display.pair.is_list_item) || (cs.writing_mode.isVertical() && cs.list_style_position == ListStylePosition.Inside && si < doc.nodes.items.len && doc.nodes.items[si].node_type == NodeType.Element && doc.nodes.items[si].hasTag("li") && cs.weights[PROP_DISPLAY] == 0),
            marker_resolved_content: if (cs.marker_resolved_content_len > 0) cs.marker_resolved_content_buf[0..cs.marker_resolved_content_len] else "",
            marker_font_size_px: if (cs.has_marker_font_size && cs.marker_font_size_px > 0.0) cs.marker_font_size_px else 0.0,
            is_table_caption: cs.display.isTableCaption(),
            table_row_group_kind: if (cs.display.isTableHeaderGroup()) @as(u8, 2) else if (cs.display.isTableFooterGroup()) @as(u8, 3) else if (cs.display.isTableRowGroup()) @as(u8, 1) else if (!cs.display.is_keyword && cs.display.pair.inside == DisplayInside.Table && cs.display.pair.outside == DisplayOutside.Inline) @as(u8, 4) else @as(u8, 0),
            tab_size: cs.tab_size,
            tab_size_is_length: cs.tab_size_is_length,
            width_calc: ma_extractCalcDim(cs.width, font_px, root_font_px, vp_vw, vp_vh, cs.writing_mode.isVertical()),
            height_calc: ma_extractCalcDim(cs.height, font_px, root_font_px, vp_vw, vp_vh, cs.writing_mode.isVertical()),
            min_width_calc: ma_extractCalcDim(cs.min_width, font_px, root_font_px, vp_vw, vp_vh, cs.writing_mode.isVertical()),
            max_width_calc: ma_extractCalcDim(cs.max_width, font_px, root_font_px, vp_vw, vp_vh, cs.writing_mode.isVertical()),
            min_height_calc: ma_extractCalcDim(cs.min_height, font_px, root_font_px, vp_vw, vp_vh, cs.writing_mode.isVertical()),
            max_height_calc: ma_extractCalcDim(cs.max_height, font_px, root_font_px, vp_vw, vp_vh, cs.writing_mode.isVertical()),
            row_gap_pct: cs.row_gap_pct,
            column_gap_pct: cs.column_gap_pct,
            row_gap_calc: gap_calcs.row_calc,
            column_gap_calc: gap_calcs.col_calc,
            margin_left_calc: ma_extractCalcDim(cs.margin_left, font_px, root_font_px, vp_vw, vp_vh, cs.writing_mode.isVertical()),
            margin_right_calc: ma_extractCalcDim(cs.margin_right, font_px, root_font_px, vp_vw, vp_vh, cs.writing_mode.isVertical()),
            margin_top_calc: ma_extractCalcDim(cs.margin_top, font_px, root_font_px, vp_vw, vp_vh, cs.writing_mode.isVertical()),
            margin_bottom_calc: ma_extractCalcDim(cs.margin_bottom, font_px, root_font_px, vp_vw, vp_vh, cs.writing_mode.isVertical()),
            padding_left_calc: ma_extractCalcDim(cs.padding_left, font_px, root_font_px, vp_vw, vp_vh, cs.writing_mode.isVertical()),
            padding_right_calc: ma_extractCalcDim(cs.padding_right, font_px, root_font_px, vp_vw, vp_vh, cs.writing_mode.isVertical()),
            padding_top_calc: ma_extractCalcDim(cs.padding_top, font_px, root_font_px, vp_vw, vp_vh, cs.writing_mode.isVertical()),
            padding_bottom_calc: ma_extractCalcDim(cs.padding_bottom, font_px, root_font_px, vp_vw, vp_vh, cs.writing_mode.isVertical()),
            top_calc: ma_extractCalcDim(cs.top, font_px, root_font_px, vp_vw, vp_vh, cs.writing_mode.isVertical()),
            bottom_calc: ma_extractCalcDim(cs.bottom, font_px, root_font_px, vp_vw, vp_vh, cs.writing_mode.isVertical()),
            left_calc: ma_extractCalcDim(cs.left, font_px, root_font_px, vp_vw, vp_vh, cs.writing_mode.isVertical()),
            right_calc: ma_extractCalcDim(cs.right, font_px, root_font_px, vp_vw, vp_vh, cs.writing_mode.isVertical()),
            webfont: cs.webfont,
            line_break: cs.line_break,
            is_cjk_lang: ma_isCjkLang(doc, @intCast(si)),
            line_clamp: if (cs.is_line_clamped && cs.webkit_line_clamp > 0) cs.webkit_line_clamp else 0,
            contain_width: if (is_vert_ct) has_block_contain else has_inline_contain,
            contain_height: if (is_vert_ct) has_inline_contain else has_block_contain,
            has_explicit_scrollbar_style: (cs.scrollbar_width != 0 || cs.scrollbar_gutter_stable || cs.scrollbar_color_non_auto),
            row_gap_is_normal: cs.row_gap_is_normal,
            column_gap_is_normal: cs.column_gap_is_normal,
            prohibits_subgrid: (cs.contain_layout || cs.contain_paint || (cs.container_type == ContainerType.Size) || (cs.container_type == ContainerType.InlineSize)),
            is_vertical_wm: is_vert_ct,
            multicol_count: if (cs.column_count >= 2 && ((!cs.display.is_keyword && cs.display.pair.outside == .Block && cs.display.pair.inside == .Flow) || cs.display.isFlowRoot() || cs.display.isInlineBlock())) cs.column_count else 0,
            multicol_gap_px: if (cs.column_gap_is_normal) font_px else if (std.math.isFinite(cs.column_gap) && cs.column_gap > 0.0) cs.column_gap else 0.0,
            break_inside_avoid: cs.break_inside == .Avoid,
            column_fill_auto: cs.column_fill == .Auto,
            text_box_trim: switch (cs.text_box_trim) {
                .None => 0,
                .TrimStart => 1,
                .TrimEnd => 2,
                .TrimBoth => 3,
            },
            wf_ascent_ratio: wf_asc_r,
            wf_descent_ratio: wf_desc_r,
            wf_line_gap_ratio: wf_lg_r,
        };
    }

    // CSS Overflow 3 §3.1: When root `<html>` has `overflow: visible` (and no containment),
    // propagate the first child `<body>`'s non-visible `overflow` to the viewport so `<body>`'s
    // used `overflow` becomes `visible` (preventing `<body>` from establishing a BFC and
    // blocking root/first-child margin collapsing).
    if (doc.root_element != NULL_NODE && @as(usize, doc.root_element) < styles.len) {
        const root_idx: usize = @as(usize, doc.root_element);
        const root_node = &doc.nodes.items[root_idx];
        const root_cs = &styles[root_idx];
        const root_cv = &stylo_styles[root_idx];
        if (root_node.hasTag("html")
            && root_cv.box.display != .None
            && root_cv.box.overflow_x == .Visible
            && root_cv.box.overflow_y == .Visible
            && !root_cs.contain_paint && !root_cs.contain_layout && !root_cs.contain_size)
        {
            let ch = root_node.first_child;
            while (ch != NULL_NODE && @as(usize, ch) < styles.len) {
                const cn = &doc.nodes.items[@as(usize, ch)];
                if (cn.node_type == NodeType.Element && cn.hasTag("body")) {
                    const b_idx: usize = @as(usize, ch);
                    const b_cs = &styles[b_idx];
                    if (stylo_styles[b_idx].box.display != .None
                        && !b_cs.contain_paint && !b_cs.contain_layout && !b_cs.contain_size
                        && (stylo_styles[b_idx].box.overflow_x != .Visible || stylo_styles[b_idx].box.overflow_y != .Visible))
                    {
                        stylo_styles[b_idx].box.overflow_x = .Visible;
                        stylo_styles[b_idx].box.overflow_y = .Visible;
                    }
                    break;
                }
                ch = cn.next_sibling;
            }
        }
    }

    let grid_tracks_vec = ManagedVec<MoliGridUsedTracks>.init(allocator);
    grid_tracks_vec.reserve(styles.len)?;
    let gti: usize = 0;
    while (gti < styles.len) : (gti += 1) {
        grid_tracks_vec.push(MoliGridUsedTracks{})?;
    }
    let grid_tracks_out = grid_tracks_vec.asMutSlice();

    let moli_tree: MoliLayoutTree = computeMoliLayoutWithGridTracksAndSticky(
        allocator,
        doc,
        stylo_styles,
        grid_placements,
        grid_tracks_out,
        eff_vw,
        eff_vh,
        sticky_sb,
        doc_url,
    )?;
    defer moli_tree.deinit();

    const node_count = doc.nodeCount();
    let out = ManagedVec<MoliProjectedBox>.init(allocator);

    out.reserve(node_count)?;
    let ni: usize = 0;
    while (ni < node_count) : (ni += 1) {
        out.push(MoliProjectedBox{
            node_id: @intCast(ni),
        })?;
    }

    const box_count = moli_tree.boxes.items.len;
    let acc_tx_vec = ManagedVec<f32>.init(allocator);
    acc_tx_vec.reserve(box_count)?;
    acc_tx_vec.len = box_count;
    acc_tx_vec.items = if (box_count == 0) acc_tx_vec.buf[0..0] else acc_tx_vec.buf[0..box_count];
    let acc_tx = acc_tx_vec.asMutSlice();
    let acc_ty_vec = ManagedVec<f32>.init(allocator);
    acc_ty_vec.reserve(box_count)?;
    acc_ty_vec.len = box_count;
    acc_ty_vec.items = if (box_count == 0) acc_ty_vec.buf[0..0] else acc_ty_vec.buf[0..box_count];
    let acc_ty = acc_ty_vec.asMutSlice();

    let bi: usize = 0;
    while (bi < box_count) : (bi += 1) {
        const node: LayoutBoxNode = moli_tree.boxes.items[bi];
        let total_tx: f32 = 0.0;
        let total_ty: f32 = 0.0;
        if (node.parent != NULL_BOX) {
            const p_idx: usize = @as(usize, node.parent);
            if (p_idx < bi) {
                total_tx = acc_tx[p_idx];
                total_ty = acc_ty[p_idx];
            }
        }

        const nid: NodeId = node.dom_node;
        const rect: LayoutRect = node.border_box;
        if (nid != NULL_NODE && nid != NULL_DOM_NODE && @as(usize, nid) < styles.len) {
            const cs = &styles[@as(usize, nid)];
            const font_px: f32 = if (std.math.isFinite(cs.font_size_px) && cs.font_size_px > 0.0) cs.font_size_px else 16.0;
            let local_tx: f32 = 0.0;
            let local_ty: f32 = 0.0;
            let has_local_tx: bool = false;
            let has_local_ty: bool = false;
            if (!cs.transform_tx.is_auto && !cs.transform_tx.is_none) {
                const ltx = cs.transform_tx.resolvePx(rect.width, font_px, root_font_px, vp_vw, vp_vh);
                if (std.math.isFinite(ltx)) {
                    local_tx = ltx;
                    has_local_tx = true;
                    total_tx += ltx;
                }
            }
            if (!cs.transform_ty.is_auto && !cs.transform_ty.is_none) {
                const lty = cs.transform_ty.resolvePx(rect.height, font_px, root_font_px, vp_vw, vp_vh);
                if (std.math.isFinite(lty)) {
                    local_ty = lty;
                    has_local_ty = true;
                    total_ty += lty;
                }
            }
            if (has_local_tx || has_local_ty) {
                let lbox = &moli_tree.boxes.items[bi];
                if (has_local_tx) lbox.transform_matrix[4] = local_tx;
                if (has_local_ty) lbox.transform_matrix[5] = local_ty;
                if (local_tx != 0.0 || local_ty != 0.0) {
                    lbox.has_transform = true;
                }
            }
        } else if (node.has_transform) {
            if (std.math.isFinite(node.transform_matrix[4])) {
                total_tx += node.transform_matrix[4];
            }
            if (std.math.isFinite(node.transform_matrix[5])) {
                total_ty += node.transform_matrix[5];
            }
        }
        acc_tx[bi] = total_tx;
        acc_ty[bi] = total_ty;

        if (nid == NULL_NODE || nid == NULL_DOM_NODE) {
            continue;
        }
        const idx: usize = @as(usize, nid);
        if (idx >= node_count) {
            continue;
        }
        let proj_h: f32 = if (rect.height > 0.0) rect.height else 0.0;
        let proj_content_h: f32 = node.content_box.height;
        if (idx < styles.len && node.kind == LayoutNodeKind.Inline && !node.is_out_of_flow) {
            const cs = &styles[idx];
            if (cs.display.isInline() && (cs.hasFontFamily("ahem") || cs.webfont.is_ahem)) {
                const font_px: f32 = if (std.math.isFinite(cs.font_size_px) && cs.font_size_px > 0.0) cs.font_size_px else 16.0;
                const inflated_content_h: f32 = @round(font_px * (17.0 / 16.0)) + @round(font_px * (5.0 / 16.0));
                const pb_tb: f32 = node.padding.top + node.padding.bottom + node.border.top + node.border.bottom;
                const inflated_h: f32 = inflated_content_h + pb_tb;
                const eff_lh: f32 = cs.resolvedLineHeight();
                if (eff_lh < inflated_content_h - 0.5 && @abs(proj_h - inflated_h) < 0.5) {
                    const ahem_content_h: f32 = if (eff_lh > font_px) eff_lh else font_px;
                    proj_h = ahem_content_h + pb_tb;
                    proj_content_h = ahem_content_h;
                }
            } else if (cs.display.isInline() && cs.font_family_len > 0) {
                if (wf := lookupLoadedWebfontVMetrics(cs.font_family_buf[0..cs.font_family_len])) {
                    const font_px: f32 = if (std.math.isFinite(cs.font_size_px) && cs.font_size_px > 0.0) cs.font_size_px else 16.0;
                    const inflated_content_h: f32 = @round(font_px * (17.0 / 16.0)) + @round(font_px * (5.0 / 16.0));
                    const pb_tb: f32 = node.padding.top + node.padding.bottom + node.border.top + node.border.bottom;
                    const inflated_h: f32 = inflated_content_h + pb_tb;
                    const wf_lh: f32 = font_px * (wf.ascent_ratio + wf.descent_ratio + wf.line_gap_ratio);
                    const eff_lh: f32 = if (cs.has_line_height) cs.resolvedLineHeight() else wf_lh;
                    if (@abs(proj_h - inflated_h) < 0.5 && @abs(eff_lh - inflated_content_h) >= 0.5) {
                        proj_h = eff_lh + pb_tb;
                        proj_content_h = eff_lh;
                    }
                }
            }
        }
        const has_zi: bool = if (idx < styles.len) styles[idx].has_z_index else (node.z_index != 0);
        const gt: MoliGridUsedTracks = if (idx < grid_tracks_out.len) grid_tracks_out[idx] else MoliGridUsedTracks{};
        out.items[idx] = MoliProjectedBox{
            node_id: nid,
            x: ma_sanitizeCoord(rect.x + total_tx),
            y: ma_sanitizeCoord(rect.y + total_ty),
            pre_transform_x: ma_sanitizeCoord(rect.x),
            pre_transform_y: ma_sanitizeCoord(rect.y),
            width: ma_sanitizeCoord(if (rect.width > 0.0) rect.width else 0.0),
            height: ma_sanitizeCoord(proj_h),
            visible: node.visible && rect.visible,
            has_box: true,
            margin_top: node.margin.top,
            margin_right: node.margin.right,
            margin_bottom: node.margin.bottom,
            margin_left: node.margin.left,
            padding_top: node.padding.top,
            padding_right: node.padding.right,
            padding_bottom: node.padding.bottom,
            padding_left: node.padding.left,
            border_top: node.border.top,
            border_right: node.border.right,
            border_bottom: node.border.bottom,
            border_left: node.border.left,
            content_width: node.content_box.width,
            content_height: proj_content_h,
            z_index: node.z_index,
            has_z_index: has_zi,
            creates_stacking_context: node.establishes_stacking_context,
            scroll_content_width: node.scroll.scroll_width,
            scroll_content_height: node.scroll.scroll_height,
            client_width: node.scroll.client_width,
            client_height: node.scroll.client_height,
            grid_used_cols: gt.cols,
            grid_used_col_count: gt.col_count,
            grid_used_rows: gt.rows,
            grid_used_row_count: gt.row_count,
            has_before_pseudo_rect: gt.has_before_pseudo_rect,
            before_pseudo_x: gt.before_pseudo_x,
            before_pseudo_y: gt.before_pseudo_y,
            before_pseudo_w: gt.before_pseudo_w,
            before_pseudo_h: gt.before_pseudo_h,
            has_list_marker_rect: gt.has_list_marker_rect,
            list_marker_x: gt.list_marker_x,
            list_marker_y: gt.list_marker_y,
            list_marker_w: gt.list_marker_w,
            list_marker_h: gt.list_marker_h,
            list_marker_outside: gt.list_marker_outside,
            list_marker_font_size: gt.list_marker_font_size,
            inline_frag_start: node.inline_frag_start,
            inline_frag_count: node.inline_frag_count,
            text_frag_start: node.text_frag_start,
            text_frag_count: node.text_frag_count,
        };
    }

    if (out_if := out_inline_frags) {
        out_if.clear();
        if (moli_tree.inline_fragments.items.len > 0) {
            out_if.reserve(moli_tree.inline_fragments.items.len)?;
            for (frag of moli_tree.inline_fragments.items) {
                out_if.push(frag)?;
            }
        }
    }
    if (out_tf := out_text_frags) {
        out_tf.clear();
        if (moli_tree.text_run_fragments.items.len > 0) {
            out_tf.reserve(moli_tree.text_run_fragments.items.len)?;
            for (frag of moli_tree.text_run_fragments.items) {
                out_tf.push(frag)?;
            }
        }
    }

    return out;
}
