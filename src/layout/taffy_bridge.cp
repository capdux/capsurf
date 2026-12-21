// src/layout/taffy_bridge.cp
// CapSurf <-> @cap/taffy Layout Bridge
// Maps CapSurf Arena DOM + ComputedStyle into TaffyTree, runs Block/Flexbox/Grid
// layout with text-node MeasureFn fallback, and exports an immutable
// FrozenLayoutSnapshot with accumulated screen-space coordinates.

import { ManagedVec } from "cap:col";
import { Document, NodeData, NodeType, NodeId, NULL_NODE } from "../dom/dom.cp";
import {
    ComputedStyle,
    Display,
    DisplayKeyword,
    DisplayInside,
    FlexDirection,
    FlexWrap,
    JustifyContent,
    AlignItems,
    AlignSelf,
    BoxSizing,
    CssPosition,
    Visibility,
    LengthPercentageOrAuto,
    TableLayout,
    BorderCollapse,
} from "../css/cascade.cp";
import { Direction } from "../css/bidi.cp";
import { CssUnit } from "cap:css";
import { FrozenLayoutSnapshot, FrozenBox, OutputFence } from "../actor/protocol.cp";
import * as taffy from "taffy";

const TSize = taffy.Size;

const INVALID_TAFFY_NODE: u32 = 0xFFFFFFFF;
const MEASURE_TAG_TEXT: u32 = 1;

fn isWhitespaceOnly(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n') {
            return false;
        }
    }
    return true;
}

fn measureTextLeaf(
    known_width: f32?,
    known_height: f32?,
    avail_width: taffy.AvailableSpace,
    avail_height: taffy.AvailableSpace,
    node_id: taffy.NodeId,
    context: taffy.MeasureContext?,
): TSize<f32> {
    * = avail_height;
    * = node_id;
    if (ctx := context) {
        if (ctx.tag == MEASURE_TAG_TEXT) {
            const char_count: f32 = @floatFromInt(ctx.user_data);
            if (char_count <= 0.0) {
                return TSize<f32>{
                    width: known_width ?? 0.0,
                    height: known_height ?? 0.0,
                };
            }
            const font_size: f32 = if (ctx.flags > 0) (@as(f32, @floatFromInt(ctx.flags)) / 10.0) else 16.0;
            const char_w: f32 = font_size * 0.6;
            const line_h: f32 = font_size * 1.2;
            const raw_w: f32 = char_count * char_w;

            let w: f32 = raw_w;
            if (kw := known_width) {
                w = kw;
            } else if (aw := avail_width.intoOption()) {
                if (aw > 0.0 && raw_w > aw) {
                    w = aw;
                }
            } else if (avail_width.isMinContent()) {
                w = char_w;
            }

            let lines: f32 = 1.0;
            if (w > 0.0 && raw_w > w) {
                lines = @ceil(raw_w / w);
            }

            let h: f32 = lines * line_h;
            if (kh := known_height) {
                h = kh;
            }

            return TSize<f32>{ width: w, height: h };
        }
    }
    return TSize<f32>{
        width: known_width ?? 0.0,
        height: known_height ?? 0.0,
    };
}

fn mapDisplay(d: Display): taffy.Display {
    if (d.is_keyword) {
        if (d.keyword == DisplayKeyword.None) {
            return taffy.Display.None;
        }
        return taffy.Display.Block;
    }
    if (d.pair.inside == DisplayInside.Flex || d.pair.inside == DisplayInside.WebkitBox) {
        return taffy.Display.Flex;
    }
    if (d.pair.inside == DisplayInside.Grid) {
        return taffy.Display.Grid;
    }
    if (d.pair.inside == DisplayInside.Table) {
        return taffy.Display.Table;
    }
    if (d.pair.inside == DisplayInside.TableRow) {
        return taffy.Display.TableRow;
    }
    if (d.pair.inside == DisplayInside.TableCell) {
        return taffy.Display.TableCell;
    }
    if (d.pair.inside == DisplayInside.TableRowGroup) {
        return taffy.Display.TableRowGroup;
    }
    if (d.pair.inside == DisplayInside.TableHeaderGroup) {
        return taffy.Display.TableHeaderGroup;
    }
    if (d.pair.inside == DisplayInside.TableFooterGroup) {
        return taffy.Display.TableFooterGroup;
    }
    if (d.pair.inside == DisplayInside.TableCaption) {
        return taffy.Display.TableCaption;
    }
    return taffy.Display.Block;
}

fn mapDirection(dir: Direction): taffy.Direction {
    if (dir == Direction.Rtl) {
        return taffy.Direction.Rtl;
    }
    return taffy.Direction.Ltr;
}

fn mapTableLayout(tl: TableLayout): taffy.TableLayout {
    if (tl == TableLayout.Fixed) {
        return taffy.TableLayout.Fixed;
    }
    return taffy.TableLayout.Auto;
}

fn mapBorderCollapse(bc: BorderCollapse): taffy.BorderCollapse {
    if (bc == BorderCollapse.Collapse) {
        return taffy.BorderCollapse.Collapse;
    }
    return taffy.BorderCollapse.Separate;
}

fn parseSpanAttr(node: NodeData, attr_name: []const u8): u16 {
    if (raw := node.getAttribute(attr_name)) {
        const trimmed = std.mem.trim(u8, raw, " \t\r\n");
        if (trimmed.len == 0) {
            return 1;
        }
        let acc: u32 = 0;
        let has_digit: bool = false;
        let i: usize = 0;
        while (i < trimmed.len) : (i += 1) {
            const ch = trimmed[i];
            if (ch >= '0' && ch <= '9') {
                has_digit = true;
                acc = acc * 10 + @as(u32, ch - '0');
                if (acc > 1000) {
                    return 1000;
                }
            } else {
                break;
            }
        }
        if (has_digit && acc >= 1) {
            return @intCast(acc);
        }
    }
    return 1;
}

fn mapBoxSizing(bs: BoxSizing): taffy.BoxSizing {
    if (bs == BoxSizing.BorderBox) {
        return taffy.BoxSizing.BorderBox;
    }
    return taffy.BoxSizing.ContentBox;
}

fn mapPosition(pos: CssPosition): taffy.Position {
    if (pos == CssPosition.Absolute || pos == CssPosition.Fixed) {
        return taffy.Position.Absolute;
    }
    return taffy.Position.Relative;
}

fn mapFlexDirection(fd: FlexDirection): taffy.FlexDirection {
    if (fd == FlexDirection.Row) return taffy.FlexDirection.Row;
    if (fd == FlexDirection.RowReverse) return taffy.FlexDirection.RowReverse;
    if (fd == FlexDirection.Column) return taffy.FlexDirection.Column;
    if (fd == FlexDirection.ColumnReverse) return taffy.FlexDirection.ColumnReverse;
    return taffy.FlexDirection.Row;
}

fn mapFlexWrap(fw: FlexWrap): taffy.FlexWrap {
    if (fw == FlexWrap.NoWrap) return taffy.FlexWrap.NoWrap;
    if (fw == FlexWrap.Wrap) return taffy.FlexWrap.Wrap;
    if (fw == FlexWrap.WrapReverse) return taffy.FlexWrap.WrapReverse;
    return taffy.FlexWrap.NoWrap;
}

fn mapJustifyContent(jc: JustifyContent): taffy.JustifyContent {
    if (jc == JustifyContent.FlexStart) return taffy.JustifyContent.FlexStart;
    if (jc == JustifyContent.FlexEnd) return taffy.JustifyContent.FlexEnd;
    if (jc == JustifyContent.Start) return taffy.JustifyContent.Start;
    if (jc == JustifyContent.End) return taffy.JustifyContent.End;
    if (jc == JustifyContent.Left) return taffy.JustifyContent.Start;
    if (jc == JustifyContent.Right) return taffy.JustifyContent.End;
    if (jc == JustifyContent.Center) return taffy.JustifyContent.Center;
    if (jc == JustifyContent.SpaceBetween) return taffy.JustifyContent.SpaceBetween;
    if (jc == JustifyContent.SpaceAround) return taffy.JustifyContent.SpaceAround;
    if (jc == JustifyContent.SpaceEvenly) return taffy.JustifyContent.SpaceEvenly;
    return taffy.JustifyContent.FlexStart;
}

fn mapAlignItems(ai: AlignItems): taffy.AlignItems {
    if (ai == AlignItems.Stretch) return taffy.AlignItems.Stretch;
    if (ai == AlignItems.FlexStart) return taffy.AlignItems.FlexStart;
    if (ai == AlignItems.FlexEnd) return taffy.AlignItems.FlexEnd;
    if (ai == AlignItems.Center) return taffy.AlignItems.Center;
    if (ai == AlignItems.Baseline) return taffy.AlignItems.Baseline;
    return taffy.AlignItems.Stretch;
}

fn mapAlignSelf(as_val: AlignSelf): taffy.AlignSelf {
    if (as_val == AlignSelf.Auto) return taffy.AlignSelf.Auto;
    if (as_val == AlignSelf.Stretch) return taffy.AlignSelf.Stretch;
    if (as_val == AlignSelf.FlexStart) return taffy.AlignSelf.FlexStart;
    if (as_val == AlignSelf.FlexEnd) return taffy.AlignSelf.FlexEnd;
    if (as_val == AlignSelf.Start) return taffy.AlignSelf.Start;
    if (as_val == AlignSelf.End) return taffy.AlignSelf.End;
    if (as_val == AlignSelf.SelfStart) return taffy.AlignSelf.Start;
    if (as_val == AlignSelf.SelfEnd) return taffy.AlignSelf.End;
    if (as_val == AlignSelf.Center) return taffy.AlignSelf.Center;
    return taffy.AlignSelf.Auto;
}

fn toTaffyDimension(
    lpa: LengthPercentageOrAuto,
    font_px: f32,
    root_font_px: f32,
    vw: f32,
    vh: f32,
): taffy.Dimension {
    if (lpa.is_auto || lpa.is_none || lpa.isIntrinsic()) {
        return taffy.Dimension.auto();
    }
    if (!lpa.is_calc && lpa.length.unit == CssUnit.Percent) {
        const ratio: f32 = @floatCast(lpa.length.value / 100.0);
        return taffy.Dimension.percent(ratio);
    }
    const px = lpa.resolvePx(0.0, font_px, root_font_px, vw, vh);
    return taffy.Dimension.length(px);
}

fn toTaffyMinDimension(
    lpa: LengthPercentageOrAuto,
    font_px: f32,
    root_font_px: f32,
    vw: f32,
    vh: f32,
): taffy.Dimension {
    if (lpa.is_auto || lpa.is_none || lpa.isIntrinsic()) {
        return taffy.Dimension.auto();
    }
    if (!lpa.is_calc && lpa.length.value <= 0.0) {
        return taffy.Dimension.auto();
    }
    return toTaffyDimension(lpa, font_px, root_font_px, vw, vh);
}

fn toTaffyLengthPercentage(
    lpa: LengthPercentageOrAuto,
    font_px: f32,
    root_font_px: f32,
    vw: f32,
    vh: f32,
): taffy.LengthPercentage {
    if (lpa.is_auto || lpa.is_none || lpa.isIntrinsic()) {
        return taffy.LengthPercentage.zero();
    }
    if (!lpa.is_calc && lpa.length.unit == CssUnit.Percent) {
        const ratio: f32 = @floatCast(lpa.length.value / 100.0);
        return taffy.LengthPercentage.percent(ratio);
    }
    const px = lpa.resolvePx(0.0, font_px, root_font_px, vw, vh);
    return taffy.LengthPercentage.length(px);
}

fn toTaffyLengthPercentageAuto(
    lpa: LengthPercentageOrAuto,
    font_px: f32,
    root_font_px: f32,
    vw: f32,
    vh: f32,
): taffy.LengthPercentageAuto {
    if (lpa.is_auto || lpa.is_none || lpa.isIntrinsic()) {
        return taffy.LengthPercentageAuto.auto();
    }
    if (!lpa.is_calc && lpa.length.unit == CssUnit.Percent) {
        const ratio: f32 = @floatCast(lpa.length.value / 100.0);
        return taffy.LengthPercentageAuto.percent(ratio);
    }
    const px = lpa.resolvePx(0.0, font_px, root_font_px, vw, vh);
    return taffy.LengthPercentageAuto.length(px);
}

fn toTaffyTrack(
    lpa: LengthPercentageOrAuto,
    auto_as_fr: bool,
    font_px: f32,
    root_font_px: f32,
    vw: f32,
    vh: f32,
): taffy.TrackSizingFunction {
    if (lpa.is_auto || lpa.is_none || lpa.isIntrinsic()) {
        if (auto_as_fr) {
            return taffy.TrackSizingFunction.fr(1.0);
        }
        return taffy.TrackSizingFunction.auto();
    }
    if (!lpa.is_calc && lpa.length.unit == CssUnit.Percent) {
        const ratio: f32 = @floatCast(lpa.length.value / 100.0);
        return taffy.TrackSizingFunction.percent(ratio);
    }
    const px = lpa.resolvePx(0.0, font_px, root_font_px, vw, vh);
    return taffy.TrackSizingFunction.length(px);
}

fn isStyleDisplayNone(cs: ComputedStyle, node: NodeData): bool {
    if (node.is_display_none) {
        return true;
    }
    return cs.display.is_keyword && cs.display.keyword == DisplayKeyword.None;
}

pub struct TaffyLayoutBridge {
    allocator: std.mem.Allocator;
    root_font_px: f32 = 16.0;

    static fn init(allocator: std.mem.Allocator): TaffyLayoutBridge {
        return TaffyLayoutBridge{
            allocator: allocator,
            root_font_px: 16.0,
        };
    }

    fn styleForNode(styles: []const ComputedStyle, node_id: NodeId): ComputedStyle {
        const idx: usize = @intCast(node_id);
        if (idx < styles.len) {
            return styles[idx];
        }
        return ComputedStyle{};
    }

    fn buildTaffyNode(
        tree: *taffy.TaffyTree,
        doc: *const Document,
        styles: []const ComputedStyle,
        dom_id: NodeId,
        vw: f32,
        vh: f32,
        dom_to_taffy: []u32,
    ): taffy.NodeId! {
        const dom_idx: usize = @intCast(dom_id);
        const node = doc.nodes.items[dom_idx];

        if (node.node_type == NodeType.Text) {
            const trimmed = std.mem.trim(u8, node.text_content, " \t\r\n");
            let font_px: f32 = _.root_font_px;
            if (node.parent != NULL_NODE) {
                const p_idx: usize = @intCast(node.parent);
                if (p_idx < styles.len && styles[p_idx].font_size_px > 0.0) {
                    font_px = styles[p_idx].font_size_px;
                }
            }
            const font_x10: u32 = @as(u32, @intFromFloat(@max(1.0, font_px * 10.0)));
            const ctx = taffy.MeasureContext{
                user_data: trimmed.len,
                tag: MEASURE_TAG_TEXT,
                flags: font_x10,
            };
            const text_style = taffy.Style.default();
            const tid = tree.newLeafWithContext(text_style, ctx)?;
            dom_to_taffy[dom_idx] = tid;
            return tid;
        }

        const cs = _.styleForNode(styles, dom_id);
        const font_px: f32 = if (cs.font_size_px > 0.0) cs.font_size_px else _.root_font_px;

        let t_style = taffy.Style.default();
        t_style.display = if (node.is_display_none) taffy.Display.None else mapDisplay(cs.display);
        t_style.box_sizing = mapBoxSizing(cs.box_sizing);
        t_style.position = mapPosition(cs.position);

        t_style.size.width = toTaffyDimension(cs.width, font_px, _.root_font_px, vw, vh);
        t_style.size.height = toTaffyDimension(cs.height, font_px, _.root_font_px, vw, vh);
        t_style.min_size.width = toTaffyMinDimension(cs.min_width, font_px, _.root_font_px, vw, vh);
        t_style.min_size.height = toTaffyMinDimension(cs.min_height, font_px, _.root_font_px, vw, vh);
        t_style.max_size.width = toTaffyDimension(cs.max_width, font_px, _.root_font_px, vw, vh);
        t_style.max_size.height = toTaffyDimension(cs.max_height, font_px, _.root_font_px, vw, vh);
        if (cs.aspect_ratio > 0.0) {
            t_style.aspect_ratio = cs.aspect_ratio;
        }

        t_style.margin.left = toTaffyLengthPercentageAuto(cs.margin_left, font_px, _.root_font_px, vw, vh);
        t_style.margin.right = toTaffyLengthPercentageAuto(cs.margin_right, font_px, _.root_font_px, vw, vh);
        t_style.margin.top = toTaffyLengthPercentageAuto(cs.margin_top, font_px, _.root_font_px, vw, vh);
        t_style.margin.bottom = toTaffyLengthPercentageAuto(cs.margin_bottom, font_px, _.root_font_px, vw, vh);

        t_style.padding.left = toTaffyLengthPercentage(cs.padding_left, font_px, _.root_font_px, vw, vh);
        t_style.padding.right = toTaffyLengthPercentage(cs.padding_right, font_px, _.root_font_px, vw, vh);
        t_style.padding.top = toTaffyLengthPercentage(cs.padding_top, font_px, _.root_font_px, vw, vh);
        t_style.padding.bottom = toTaffyLengthPercentage(cs.padding_bottom, font_px, _.root_font_px, vw, vh);

        t_style.border.left = taffy.LengthPercentage.length(cs.border_left_width);
        t_style.border.right = taffy.LengthPercentage.length(cs.border_right_width);
        t_style.border.top = taffy.LengthPercentage.length(cs.border_top_width);
        t_style.border.bottom = taffy.LengthPercentage.length(cs.border_bottom_width);

        if (cs.position != CssPosition.Static) {
            t_style.inset.left = toTaffyLengthPercentageAuto(cs.left, font_px, _.root_font_px, vw, vh);
            t_style.inset.right = toTaffyLengthPercentageAuto(cs.right, font_px, _.root_font_px, vw, vh);
            t_style.inset.top = toTaffyLengthPercentageAuto(cs.top, font_px, _.root_font_px, vw, vh);
            t_style.inset.bottom = toTaffyLengthPercentageAuto(cs.bottom, font_px, _.root_font_px, vw, vh);
        }

        // Flexbox properties
        t_style.flex_direction = mapFlexDirection(cs.flex_direction);
        t_style.flex_wrap = mapFlexWrap(cs.flex_wrap);
        t_style.justify_content = mapJustifyContent(cs.justify_content);
        t_style.align_items = mapAlignItems(cs.align_items);
        t_style.align_self = mapAlignSelf(cs.align_self);
        t_style.flex_grow = cs.flex_grow;
        t_style.flex_shrink = cs.flex_shrink;
        t_style.flex_basis = toTaffyDimension(cs.flex_basis, font_px, _.root_font_px, vw, vh);
        t_style.gap.width = taffy.LengthPercentage.length(cs.column_gap);
        t_style.gap.height = taffy.LengthPercentage.length(cs.row_gap);

        // CSS Grid container tracks (cloned by TaffyStore.allocNode)
        let col_tracks: [16]taffy.TrackSizingFunction = [taffy.TrackSizingFunction.auto(); 16];
        let col_count: usize = 0;
        if (cs.grid_col_track_count > 0) {
            col_count = @min(@as(usize, cs.grid_col_track_count), 16);
            let ci: usize = 0;
            while (ci < col_count) : (ci += 1) {
                col_tracks[ci] = toTaffyTrack(cs.grid_col_tracks[ci], true, font_px, _.root_font_px, vw, vh);
            }
        } else if (t_style.display == taffy.Display.Grid && cs.grid_cols > 1) {
            col_count = @min(@as(usize, cs.grid_cols), 16);
            let ci: usize = 0;
            while (ci < col_count) : (ci += 1) {
                col_tracks[ci] = taffy.TrackSizingFunction.fr(1.0);
            }
        }
        if (col_count > 0) {
            t_style.grid_template_columns = col_tracks[0..col_count];
        }

        let row_tracks: [16]taffy.TrackSizingFunction = [taffy.TrackSizingFunction.auto(); 16];
        let row_count: usize = 0;
        if (cs.grid_row_track_count > 0) {
            row_count = @min(@as(usize, cs.grid_row_track_count), 16);
            let ri: usize = 0;
            while (ri < row_count) : (ri += 1) {
                row_tracks[ri] = toTaffyTrack(cs.grid_row_tracks[ri], false, font_px, _.root_font_px, vw, vh);
            }
            t_style.grid_template_rows = row_tracks[0..row_count];
        }

        // CSS Grid item placement
        let col_start = taffy.GridPlacement.auto();
        let col_end = taffy.GridPlacement.auto();
        if (cs.grid_col_start != 0) {
            col_start = taffy.GridPlacement.line(@intCast(cs.grid_col_start));
        }
        if (cs.grid_col_end != 0) {
            col_end = taffy.GridPlacement.line(@intCast(cs.grid_col_end));
        } else if (cs.grid_col_span > 1) {
            col_end = taffy.GridPlacement.span(@intCast(cs.grid_col_span));
        }
        t_style.grid_column.start = col_start;
        t_style.grid_column.end = col_end;

        let row_start = taffy.GridPlacement.auto();
        let row_end = taffy.GridPlacement.auto();
        if (cs.grid_row_start != 0) {
            row_start = taffy.GridPlacement.line(@intCast(cs.grid_row_start));
        }
        if (cs.grid_row_end != 0) {
            row_end = taffy.GridPlacement.line(@intCast(cs.grid_row_end));
        }
        t_style.grid_row.start = row_start;
        t_style.grid_row.end = row_end;

        // Direction & CSS Table properties
        t_style.direction = mapDirection(cs.direction);
        t_style.table_layout = mapTableLayout(cs.table_layout);
        t_style.border_collapse = mapBorderCollapse(cs.border_collapse);
        t_style.caption_side = if (cs.caption_side == .Bottom) .Bottom else .Top;
        t_style.border_spacing_h = cs.border_spacing_h;
        t_style.border_spacing_v = cs.border_spacing_v;
        t_style.colspan = parseSpanAttr(node, "colspan");
        t_style.rowspan = parseSpanAttr(node, "rowspan");

        const tid = tree.newLeaf(t_style)?;
        dom_to_taffy[dom_idx] = tid;

        let child_id = node.first_child;
        while (child_id != NULL_NODE) {
            const c_idx: usize = @intCast(child_id);
            if (c_idx >= doc.nodes.items.len) {
                break;
            }
            const c_node = doc.nodes.items[c_idx];
            if (c_node.node_type == NodeType.Element) {
                const c_tid = _.buildTaffyNode(tree, doc, styles, child_id, vw, vh, dom_to_taffy)?;
                tree.addChild(tid, c_tid)?;
            } else if (c_node.node_type == NodeType.Text && !isWhitespaceOnly(c_node.text_content)) {
                const c_tid = _.buildTaffyNode(tree, doc, styles, child_id, vw, vh, dom_to_taffy)?;
                tree.addChild(tid, c_tid)?;
            }
            child_id = c_node.next_sibling;
        }

        return tid;
    }

    fn collectSnapshot(
        tree: *const taffy.TaffyTree,
        doc: *const Document,
        styles: []const ComputedStyle,
        dom_to_taffy: []const u32,
        dom_id: NodeId,
        parent_x: f32,
        parent_y: f32,
        parent_visible: bool,
        snapshot: *FrozenLayoutSnapshot,
    )! {
        const dom_idx: usize = @intCast(dom_id);
        if (dom_idx >= doc.nodes.items.len || dom_idx >= dom_to_taffy.len) {
            return;
        }
        const tid = dom_to_taffy[dom_idx];
        if (tid == INVALID_TAFFY_NODE) {
            return;
        }
        const node = doc.nodes.items[dom_idx];
        const cs = _.styleForNode(styles, dom_id);
        const lay = tree.layout(tid)?;

        const abs_x = parent_x + lay.location.x;
        const abs_y = parent_y + lay.location.y;
        const hidden_subtree = isStyleDisplayNone(cs, node);
        const subtree_visible = parent_visible && !hidden_subtree;
        const box_visible = subtree_visible && cs.visibility == Visibility.Visible && lay.size.width > 0.0 && lay.size.height > 0.0;

        snapshot.pushBox(_.allocator, FrozenBox{
            node_id: dom_id,
            x: abs_x,
            y: abs_y,
            width: if (subtree_visible) lay.size.width else 0.0,
            height: if (subtree_visible) lay.size.height else 0.0,
            visible: box_visible,
            z_index: cs.z_index,
        })?;

        let child_id = node.first_child;
        while (child_id != NULL_NODE) {
            const c_idx: usize = @intCast(child_id);
            if (c_idx >= doc.nodes.items.len) {
                break;
            }
            if (dom_to_taffy[c_idx] != INVALID_TAFFY_NODE) {
                _.collectSnapshot(tree, doc, styles, dom_to_taffy, child_id, abs_x, abs_y, subtree_visible, snapshot)?;
            }
            child_id = doc.nodes.items[c_idx].next_sibling;
        }
    }

    fn resolveRootNode(doc: *const Document): NodeId {
        if (doc.root_element != NULL_NODE) {
            const r_idx: usize = @intCast(doc.root_element);
            if (r_idx < doc.nodes.items.len) {
                return doc.root_element;
            }
        }
        if (doc.nodes.items.len > 1) {
            let i: usize = 1;
            while (i < doc.nodes.items.len) : (i += 1) {
                if (doc.nodes.items[i].node_type == NodeType.Element) {
                    return doc.nodes.items[i].id;
                }
            }
        }
        return NULL_NODE;
    }

    fn computeSnapshot(
        doc: *const Document,
        styles: []const ComputedStyle,
        vw: f32,
        vh: f32,
        fence: OutputFence,
    ): FrozenLayoutSnapshot! {
        let snapshot = FrozenLayoutSnapshot.init(fence, vw, vh);
        errdefer snapshot.deinit(_.allocator);

        const root_dom_id = _.resolveRootNode(doc);
        if (root_dom_id == NULL_NODE) {
            return snapshot;
        }

        let tree = taffy.TaffyTree.initWithAllocator(_.allocator);
        defer tree.deinit();

        const node_count = doc.nodes.items.len;
        let dom_to_taffy_vec = ManagedVec<u32>.init(_.allocator);
        dom_to_taffy_vec.reserve(node_count)?;
        let i: usize = 0;
        while (i < node_count) : (i += 1) {
            dom_to_taffy_vec.push(INVALID_TAFFY_NODE)?;
        }
        let dom_to_taffy = dom_to_taffy_vec.asMutSlice();

        const root_tid = _.buildTaffyNode(*tree, doc, styles, root_dom_id, vw, vh, dom_to_taffy)?;

        const avail = TSize<taffy.AvailableSpace>{
            width: taffy.AvailableSpace.definite(vw),
            height: taffy.AvailableSpace.definite(vh),
        };
        tree.computeLayoutWithMeasure(root_tid, avail, measureTextLeaf, null)?;

        _.collectSnapshot(&tree, doc, styles, dom_to_taffy, root_dom_id, 0.0, 0.0, true, *snapshot)?;
        return snapshot;
    }
}
