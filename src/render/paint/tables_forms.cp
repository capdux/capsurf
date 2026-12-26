// src/render/paint/tables_forms.cp
// Deferred z-order stacking context items, table grid/layer/collapsed-border painting
// (collapsed-border resolver gated on `BuildProfile.ENABLE_PAINTER_ADVANCED`),
// list-item marker painting, and form-control + ::before/::after pseudo-element painting.

import * as BuildProfile from "../../build_profile.cp";
import { Document, NodeData, NodeType, NodeId, NULL_NODE } from "../../dom/dom.cp";
import { ComputedStyle, ResolvedPaintStyle, CssPosition, CssTextAlign, Visibility, OverflowMode, MaskImageKind, ClipPathKind, DisplayInside, FlexDirection, ListStyleType, ListStylePosition, ObjectFit, BorderCollapse, WhiteSpace, CaptionSide, PROP_DISPLAY, formatListMarker } from "../../css/cascade.cp";
import { Direction, UnicodeBidi, decodeUtf8Next, textHasBidiSignal, resolveParagraphFirstStrong } from "../../css/bidi.cp";
import { Rect, LayoutTree } from "../../layout/layout.cp";
import { CssColor } from "cap:css";
import { ManagedVec } from "cap:col";
import { getHostNowMs } from "../../eval/host_clock.cp";
import {
    CollapsedCornerColors,
    Canvas,
    ClipRect,
    ResolvedClipShape,
    FormControlValue,
    ScreenshotOptions,
    pt_getTextRunFragments,
    scaleColorAlpha,
    countUtf8Cols,
} from "./canvas.cp";
import {
    paintImgSvgBg,
    paintPngBg,
} from "./svg_images.cp";
import {
    BidiCharItem,
    findFirstTextRect,
    isBlockOrOutOfFlowForBidi,
    needsBidiParagraphPaint,
    drawBidiParagraphLine,
    paintPseudoListItemMarker,
    advanceInlineScaledX,
    advanceInlineScaledXWithWs,
} from "./text_bidi.cp";

pub struct DeferredPaintItem {
    node_id: NodeId = NULL_NODE;
    z_index: i32 = 0;
    clip: ClipRect? = null;
    abs_clip: ClipRect? = null;
    scroll_dx: f32 = 0.0;
    scroll_dy: f32 = 0.0;
    abs_scroll_dx: f32 = 0.0;
    abs_scroll_dy: f32 = 0.0;
    group_opacity: f32 = 1.0;
    skip_inline_text: bool = false;
    skip_bg_node_id: NodeId = NULL_NODE;
    parent_is_flex_or_grid: bool = false;
    round_clip: ResolvedClipShape? = null;
}

pub fn establishesPaintStackingContext(st: *const ComputedStyle, parent_is_flex_or_grid: bool, is_root: bool): bool {
    if (is_root) return true;
    if (st.opacity < 1.0) return true;
    if (st.position == CssPosition.Fixed || st.position == CssPosition.Sticky) return true;
    if (st.has_z_index && (st.position != CssPosition.Static || parent_is_flex_or_grid)) return true;
    if (st.isolation_isolate || st.has_filter_effect || st.has_backdrop_filter || st.will_change_backdrop_root || st.has_mix_blend_mode) return true;
    if (st.contain_paint || st.contain_layout) return true;
    if (st.mask_image_kind != MaskImageKind.None) return true;
    if (st.clip_path.kind != ClipPathKind.None || st.clip_path_inset.has_clip) return true;
    if (!st.transform_tx.is_auto && st.transform_tx.length.value != 0.0) return true;
    if (!st.transform_ty.is_auto && st.transform_ty.length.value != 0.0) return true;
    if (st.has_transform_scale) return true;
    return false;
}

pub fn scSubtreeHasNegZ(doc: *const Document, styles: []const ComputedStyle, parent_id: NodeId, depth: u32): bool {
    if (depth > 64 || parent_id == NULL_NODE || @as(usize, parent_id) >= doc.nodes.items.len) return false;
    const pnode = &doc.nodes.items[@as(usize, parent_id)];
    let p_is_fg = false;
    if (pnode.node_type == NodeType.Element && @as(usize, parent_id) < styles.len) {
        const pst = &styles[@as(usize, parent_id)];
        if (!pst.display.is_keyword && (pst.display.pair.inside == .Flex || pst.display.pair.inside == .Grid)) {
            p_is_fg = true;
        }
    }
    let scan = pnode.first_child;
    while (scan != NULL_NODE && @as(usize, scan) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, scan)];
        if (cn.node_type == NodeType.Element && @as(usize, scan) < styles.len) {
            const cst = &styles[@as(usize, scan)];
            if (!cst.display.isNone()) {
                const is_pos = cst.position != CssPosition.Static;
                const participates_z = cst.has_z_index && (is_pos || p_is_fg);
                if (participates_z && cst.z_index < 0) return true;
                if (!establishesPaintStackingContext(cst, p_is_fg, false)) {
                    if (scSubtreeHasNegZ(doc, styles, scan, depth + 1)) return true;
                }
            }
        }
        scan = cn.next_sibling;
    }
    return false;
}

pub fn sortDeferredByZ(items: []DeferredPaintItem) {
    if (items.len <= 1) return;
    let i: usize = 1;
    while (i < items.len) : (i += 1) {
        const key = items[i];
        let j: usize = i;
        while (j > 0 && items[j - 1].z_index > key.z_index) : (j -= 1) {
            items[j] = items[j - 1];
        }
        items[j] = key;
    }
}

pub fn collectNegZInStackingContext(
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    parent_id: NodeId,
    opts: *const ScreenshotOptions,
    clip: ClipRect?,
    abs_clip: ClipRect?,
    scroll_dx: f32,
    scroll_dy: f32,
    abs_scroll_dx: f32,
    abs_scroll_dy: f32,
    group_opacity: f32,
    skip_inline_text: bool,
    skip_bg_node_id: NodeId,
    out_neg: *ManagedVec<DeferredPaintItem>,
    depth: u32,
) {
    if (depth > 64 || parent_id == NULL_NODE || @as(usize, parent_id) >= doc.nodes.items.len) return;
    const pnode = &doc.nodes.items[@as(usize, parent_id)];
    let p_is_fg = false;
    if (pnode.node_type == NodeType.Element && @as(usize, parent_id) < styles.len) {
        const pst = &styles[@as(usize, parent_id)];
        if (!pst.display.is_keyword && (pst.display.pair.inside == .Flex || pst.display.pair.inside == .Grid)) {
            p_is_fg = true;
        }
    }
    let scan = pnode.first_child;
    while (scan != NULL_NODE && @as(usize, scan) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, scan)];
        if (cn.node_type == NodeType.Element && @as(usize, scan) < styles.len) {
            const cst = &styles[@as(usize, scan)];
            if (!cst.display.isNone()) {
                const is_pos = cst.position != CssPosition.Static;
                const participates_z = cst.has_z_index && (is_pos || p_is_fg);
                if (participates_z && cst.z_index < 0) {
                    out_neg.push(DeferredPaintItem {
                        node_id: scan,
                        z_index: cst.z_index,
                        clip: clip,
                        abs_clip: abs_clip,
                        scroll_dx: scroll_dx,
                        scroll_dy: scroll_dy,
                        abs_scroll_dx: abs_scroll_dx,
                        abs_scroll_dy: abs_scroll_dy,
                        group_opacity: group_opacity,
                        skip_inline_text: skip_inline_text,
                        skip_bg_node_id: skip_bg_node_id,
                        parent_is_flex_or_grid: p_is_fg,
                    }) catch {};
                } else if (!establishesPaintStackingContext(cst, p_is_fg, false)) {
                    let cr = rects[@as(usize, scan)];
                    const eff_sdx: f32 = if (cst.position == CssPosition.Fixed) 0.0 else if (cst.position == CssPosition.Absolute) abs_scroll_dx else scroll_dx;
                    const eff_sdy: f32 = if (cst.position == CssPosition.Fixed) 0.0 else if (cst.position == CssPosition.Absolute) abs_scroll_dy else scroll_dy;
                    cr.x -= eff_sdx;
                    cr.y -= eff_sdy;
                    const base_c: ClipRect? = if (cst.position == CssPosition.Fixed) null else if (cst.position == CssPosition.Absolute) abs_clip else clip;
                    let next_clip = base_c;
                    const ovx = cst.resolvedOverflowX();
                    const ovy = cst.resolvedOverflowY();
                    const clip_x = (ovx != .Visible);
                    const clip_y = (ovy != .Visible);
                    if ((clip_x || clip_y) && scan != doc.root_element && !cn.hasTag("html") && !cn.hasTag("body")) {
                        const pad_r = Rect {
                            x: cr.x + cst.border_left_width,
                            y: cr.y + cst.border_top_width,
                            width: @max(0.0, cr.width - cst.border_left_width - cst.border_right_width),
                            height: @max(0.0, cr.height - cst.border_top_width - cst.border_bottom_width),
                            visible: cr.visible,
                        };
                        const box_c = ClipRect.fromRect(pad_r);
                        const own_c = ClipRect {
                            x0: if (clip_x) box_c.x0 else -100000000,
                            y0: if (clip_y) box_c.y0 else -100000000,
                            x1: if (clip_x) box_c.x1 else 100000000,
                            y1: if (clip_y) box_c.y1 else 100000000,
                        };
                        if (cc := next_clip) {
                            next_clip = cc.intersect(own_c);
                        } else {
                            next_clip = own_c;
                        }
                    }
                    const next_abs_clip: ClipRect? = if (cst.position != CssPosition.Static) next_clip else abs_clip;
                    let own_sl: f32 = 0.0;
                    let own_st: f32 = 0.0;
                    if (scan != doc.root_element && !cn.hasTag("html") && opts.scroll_offsets.len > 0) {
                        let soi: usize = 0;
                        while (soi < opts.scroll_offsets.len) : (soi += 1) {
                            if (opts.scroll_offsets[soi].node_id == scan) {
                                own_sl = opts.scroll_offsets[soi].scroll_left;
                                own_st = opts.scroll_offsets[soi].scroll_top;
                                break;
                            }
                        }
                    }
                    const next_sdx = eff_sdx + own_sl;
                    const next_sdy = eff_sdy + own_st;
                    const next_abs_sdx = if (cst.position != CssPosition.Static) next_sdx else abs_scroll_dx;
                    const next_abs_sdy = if (cst.position != CssPosition.Static) next_sdy else abs_scroll_dy;
                    collectNegZInStackingContext(
                        allocator,
                        doc,
                        styles,
                        rects,
                        scan,
                        opts,
                        next_clip,
                        next_abs_clip,
                        next_sdx,
                        next_sdy,
                        next_abs_sdx,
                        next_abs_sdy,
                        group_opacity,
                        skip_inline_text,
                        skip_bg_node_id,
                        out_neg,
                        depth + 1,
                    );
                }
            }
        }
        scan = cn.next_sibling;
    }
}

/// CSS 2.1 §17.4: Table background, border, and box-shadow apply only to the table grid box,
/// excluding top and bottom `table-caption` boxes.
pub fn computeTableGridPaintRect(
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    table_id: NodeId,
    r: Rect,
    scroll_dy: f32,
    vw: f32,
    vh: f32,
): Rect {
    let grid_top = r.y;
    let grid_bot = r.y + r.height;
    let cid = doc.nodes.items[@as(usize, table_id)].first_child;
    while (cid != NULL_NODE && @as(usize, cid) < doc.nodes.items.len && @as(usize, cid) < styles.len && @as(usize, cid) < rects.len) {
        const cn = &doc.nodes.items[@as(usize, cid)];
        if (cn.node_type == NodeType.Element) {
            const cst = &styles[@as(usize, cid)];
            if (cst.display.isTableCaption() && !cst.display.isNone()
                && cst.position != CssPosition.Absolute && cst.position != CssPosition.Fixed)
            {
                const cr = rects[@as(usize, cid)];
                const cap_fs = if (cst.font_size_px > 0.0) cst.font_size_px else 16.0;
                if (cst.caption_side == CaptionSide.Bottom) {
                    const cap_mt = if (cst.margin_top.is_auto) 0.0 else cst.margin_top.resolvePx(r.width, cap_fs, 16.0, vw, vh);
                    const cap_top = (cr.y - scroll_dy) - cap_mt;
                    if (cap_top < grid_bot) grid_bot = cap_top;
                } else {
                    const cap_mb = if (cst.margin_bottom.is_auto) 0.0 else cst.margin_bottom.resolvePx(r.width, cap_fs, 16.0, vw, vh);
                    const cap_bot = (cr.y - scroll_dy) + cr.height + cap_mb;
                    if (cap_bot > grid_top) grid_top = cap_bot;
                }
            }
        }
        cid = cn.next_sibling;
    }
    if (grid_bot < grid_top) grid_bot = grid_top;
    return Rect{
        x: r.x,
        y: grid_top,
        width: r.width,
        height: grid_bot - grid_top,
        visible: r.visible,
    };
}

/// Returns true if a `table-row` or `table-row-group` has any child content that generates cells.
pub fn hasTableRowOrGroupContent(doc: *const Document, styles: []const ComputedStyle, node_id: NodeId, depth: usize): bool {
    if (depth > 8 || node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len) return false;
    let cid = doc.nodes.items[@as(usize, node_id)].first_child;
    while (cid != NULL_NODE && @as(usize, cid) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, cid)];
        if (cn.node_type == NodeType.Text) {
            if (std.mem.trim(u8, cn.text_content, " \t\r\n").len > 0) return true;
        } else if (cn.node_type == NodeType.Element && @as(usize, cid) < styles.len) {
            const cst = &styles[@as(usize, cid)];
            if (!cst.display.isNone()) {
                if (cst.display.isTableCell() || (!cst.display.isTableInternal() && !cst.display.isTable())) {
                    return true;
                }
                if (hasTableRowOrGroupContent(doc, styles, cid, depth + 1)) return true;
            }
        }
        cid = cn.next_sibling;
    }
    return false;
}

/// CSS 2.1 §17.6.1.1: Returns true if a `table-cell` has no visible content for `empty-cells: hide`.
pub fn isTableCellEmptyForEmptyCells(doc: *const Document, styles: []const ComputedStyle, node_id: NodeId, depth: usize): bool {
    if (depth > 16 || node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len) return true;
    const st = &styles[@as(usize, node_id)];
    if ((st.has_before_content && st.before_content_len > 0) || (st.has_after_content && st.after_content_len > 0)) return false;
    const preserves_ws = (st.white_space == WhiteSpace.Pre || st.white_space == WhiteSpace.PreWrap);
    let cid = doc.nodes.items[@as(usize, node_id)].first_child;
    while (cid != NULL_NODE && @as(usize, cid) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, cid)];
        if (cn.node_type == NodeType.Text) {
            if (preserves_ws) {
                if (cn.text_content.len > 0) return false;
            } else {
                if (std.mem.trim(u8, cn.text_content, " \t\r\n").len > 0) return false;
            }
        } else if (cn.node_type == NodeType.Element && @as(usize, cid) < styles.len) {
            const cst = &styles[@as(usize, cid)];
            if (!cst.display.isNone() && cst.position != CssPosition.Absolute && cst.position != CssPosition.Fixed) {
                if (cst.visibility == Visibility.Visible) {
                    if (cn.hasTag("img") || cn.hasTag("svg") || cn.hasTag("canvas") || cn.hasTag("input") || cn.hasTag("br") || cn.hasTag("hr")) {
                        return false;
                    }
                    if (!isTableCellEmptyForEmptyCells(doc, styles, cid, depth + 1)) return false;
                }
            }
        }
        cid = cn.next_sibling;
    }
    return true;
}

fn pt_parseTableAttrSpan(doc: *const Document, node_id: NodeId, attr_name: []const u8): usize {
    if (raw := doc.getAttribute(node_id, attr_name)) {
        const tr = std.mem.trim(u8, raw, " \t\r\n");
        if (v := std.fmt.parseInt(usize, tr, 10) catch null) {
            if (v >= 1) return if (v > 256) 256 else v;
        }
    }
    return 1;
}

pub fn pt_findEnclosingTable(doc: *const Document, styles: []const ComputedStyle, node_id: NodeId): NodeId {
    let cur = doc.nodes.items[@as(usize, node_id)].parent;
    let steps: usize = 0;
    while (cur != NULL_NODE && @as(usize, cur) < doc.nodes.items.len && steps < 8) : (steps += 1) {
        if (@as(usize, cur) < styles.len && styles[@as(usize, cur)].display.isTable()) {
            return cur;
        }
        cur = doc.nodes.items[@as(usize, cur)].parent;
    }
    return NULL_NODE;
}

fn pt_resolvedSideBorderColor(st: *const ComputedStyle, side: u8): CssColor {
    const base_c = if (st.has_explicit_border_color) st.border_color else st.color;
    if (side == 0) return if (st.has_border_top_color) st.border_top_color else base_c;
    if (side == 1) return if (st.has_border_right_color) st.border_right_color else base_c;
    if (side == 2) return if (st.has_border_bottom_color) st.border_bottom_color else base_c;
    return if (st.has_border_left_color) st.border_left_color else base_c;
}

/// CSS 2.1 §17.5.1: When a table cell has a transparent background, inherit background-color
/// from the `<col>` or `<colgroup>` covering its column index.
pub fn pt_unionCellsInSubtree(
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    root_id: NodeId,
    scroll_dx: f32,
    scroll_dy: f32,
    out_min_x: *f32,
    out_min_y: *f32,
    out_max_x: *f32,
    out_max_y: *f32,
    out_any: *bool,
    depth: usize,
) {
    if (root_id == NULL_NODE || @as(usize, root_id) >= doc.nodes.items.len || depth > 8) return;
    let ch = doc.nodes.items[@as(usize, root_id)].first_child;
    while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, ch)];
        if (cn.node_type == NodeType.Element && @as(usize, ch) < styles.len && @as(usize, ch) < rects.len) {
            const cst = &styles[@as(usize, ch)];
            if (!cst.display.isNone()) {
                if (cst.display.isTableCell()) {
                    const cr = rects[@as(usize, ch)];
                    if (cr.visible && cr.width > 0.0 && cr.height > 0.0) {
                        const x0 = cr.x - scroll_dx;
                        const y0 = cr.y - scroll_dy;
                        const x1 = x0 + cr.width;
                        const y1 = y0 + cr.height;
                        if (!out_any.*) {
                            out_min_x.* = x0;
                            out_min_y.* = y0;
                            out_max_x.* = x1;
                            out_max_y.* = y1;
                            out_any.* = true;
                        } else {
                            if (x0 < out_min_x.*) out_min_x.* = x0;
                            if (y0 < out_min_y.*) out_min_y.* = y0;
                            if (x1 > out_max_x.*) out_max_x.* = x1;
                            if (y1 > out_max_y.*) out_max_y.* = y1;
                        }
                    }
                } else if (cst.display.isTableRow() || cst.display.isTableRowGroup()) {
                    pt_unionCellsInSubtree(doc, styles, rects, ch, scroll_dx, scroll_dy, out_min_x, out_min_y, out_max_x, out_max_y, out_any, depth + 1);
                }
            }
        }
        ch = cn.next_sibling;
    }
}

fn pt_unionCellsForColRange(
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    table_id: NodeId,
    col_start: usize,
    col_end: usize,
    scroll_dx: f32,
    scroll_dy: f32,
    out_min_x: *f32,
    out_min_y: *f32,
    out_max_x: *f32,
    out_max_y: *f32,
    out_any: *bool,
) {
    if (table_id == NULL_NODE || @as(usize, table_id) >= doc.nodes.items.len) return;
    let stack: [128]NodeId = [@as(NodeId, NULL_NODE); 128];
    let sp: usize = 0;
    let tc = doc.nodes.items[@as(usize, table_id)].first_child;
    while (tc != NULL_NODE && @as(usize, tc) < doc.nodes.items.len) {
        const tn = &doc.nodes.items[@as(usize, tc)];
        if (tn.node_type == NodeType.Element && @as(usize, tc) < styles.len) {
            const tst = &styles[@as(usize, tc)];
            if (!tst.display.isNone()) {
                if (tst.display.isTableRow()) {
                    if (sp < stack.len) {
                        stack[sp] = tc;
                        sp += 1;
                    }
                } else if (tst.display.isTableRowGroup()) {
                    let rc = tn.first_child;
                    while (rc != NULL_NODE && @as(usize, rc) < doc.nodes.items.len) {
                        const rn = &doc.nodes.items[@as(usize, rc)];
                        if (rn.node_type == NodeType.Element && @as(usize, rc) < styles.len && styles[@as(usize, rc)].display.isTableRow() && !styles[@as(usize, rc)].display.isNone()) {
                            if (sp < stack.len) {
                                stack[sp] = rc;
                                sp += 1;
                            }
                        }
                        rc = rn.next_sibling;
                    }
                }
            }
        }
        tc = tn.next_sibling;
    }
    let ri: usize = 0;
    while (ri < sp) : (ri += 1) {
        const rid = stack[ri];
        let c_idx: usize = 0;
        let cc = doc.nodes.items[@as(usize, rid)].first_child;
        while (cc != NULL_NODE && @as(usize, cc) < doc.nodes.items.len) {
            const cn = &doc.nodes.items[@as(usize, cc)];
            if (cn.node_type == NodeType.Element && @as(usize, cc) < styles.len && @as(usize, cc) < rects.len) {
                const cst = &styles[@as(usize, cc)];
                if (!cst.display.isNone() && cst.display.isTableCell()) {
                    const span_n = pt_parseTableAttrSpan(doc, cc, "colspan");
                    if (c_idx + span_n > col_start && c_idx < col_end) {
                        const cr = rects[@as(usize, cc)];
                        if (cr.visible && cr.width > 0.0 && cr.height > 0.0) {
                            const x0 = cr.x - scroll_dx;
                            const y0 = cr.y - scroll_dy;
                            const x1 = x0 + cr.width;
                            const y1 = y0 + cr.height;
                            if (!out_any.*) {
                                out_min_x.* = x0;
                                out_min_y.* = y0;
                                out_max_x.* = x1;
                                out_max_y.* = y1;
                                out_any.* = true;
                            } else {
                                if (x0 < out_min_x.*) out_min_x.* = x0;
                                if (y0 < out_min_y.*) out_min_y.* = y0;
                                if (x1 > out_max_x.*) out_max_x.* = x1;
                                if (y1 > out_max_y.*) out_max_y.* = y1;
                            }
                        }
                    }
                    c_idx += span_n;
                }
            }
            cc = cn.next_sibling;
        }
    }
}

fn pt_paintSingleTableLayerBg(
    canvas: *Canvas,
    doc_url: []const u8,
    layer_st: *const ComputedStyle,
    cell_rect: Rect,
    layer_pos_rect: Rect,
    active_clip: ClipRect?,
    group_opacity: f32,
) {
    if (layer_st.background_color.a > 0 && cell_rect.width > 0.0 && cell_rect.height > 0.0) {
        const bg_c = if (group_opacity < 1.0) scaleColorAlpha(layer_st.background_color, group_opacity) else layer_st.background_color;
        // Match `paintBoxClipped`'s edge-snapping (`@round`) so table-layer
        // backgrounds (`colgroup`/`col`/`rowgroup`/`row`) never bleed 1px past
        // the cell/element box relative to `paintBoxClipped`.
        const rx0 = @round(cell_rect.x);
        const ry0 = @round(cell_rect.y);
        let rx1 = @round(cell_rect.x + cell_rect.width);
        let ry1 = @round(cell_rect.y + cell_rect.height);
        if (rx1 <= rx0) rx1 = rx0 + 1.0;
        if (ry1 <= ry0) ry1 = ry0 + 1.0;
        canvas.fillRectClipped(rx0, ry0, rx1 - rx0, ry1 - ry0, bg_c, active_clip);
    }
    if (layer_st.bg_image_url_len > 0) {
        const bg_fit = switch (layer_st.bg_size_kw) {
            .Auto => ObjectFit.Fill,
            .Contain => ObjectFit.Contain,
            .Cover => ObjectFit.Cover,
        };
        const bg_src = layer_st.bg_image_url_buf[0..layer_st.bg_image_url_len];
        if (std.mem.startsWith(u8, bg_src, "data:image/svg+xml") || std.mem.indexOf(u8, bg_src, ".svg") != null) {
            paintImgSvgBg(canvas, canvas.allocator, bg_src, doc_url, cell_rect, layer_pos_rect, active_clip, bg_fit, layer_st.bg_pos, layer_st.bg_size_w_kind, layer_st.bg_size_w_val, layer_st.bg_size_w_pct, layer_st.bg_size_h_kind, layer_st.bg_size_h_val, layer_st.bg_size_h_pct, layer_st.bg_repeat_x, layer_st.bg_repeat_y, false);
        } else {
            paintPngBg(canvas, canvas.allocator, bg_src, doc_url, cell_rect, layer_pos_rect, active_clip, bg_fit, layer_st.bg_pos, layer_st.bg_size_w_kind, layer_st.bg_size_w_val, layer_st.bg_size_w_pct, layer_st.bg_size_h_kind, layer_st.bg_size_h_val, layer_st.bg_size_h_pct, layer_st.bg_repeat_x, layer_st.bg_repeat_y, layer_st.bg_filter_chain);
        }
    }
}

pub fn pt_clampRectToGrid(r: Rect, gx0: f32, gy0: f32, gx1: f32, gy1: f32): Rect {
    const nx0 = @max(r.x, gx0);
    const ny0 = @max(r.y, gy0);
    const nx1 = @min(r.x + r.width, gx1);
    const ny1 = @min(r.y + r.height, gy1);
    return Rect{
        x: nx0,
        y: ny0,
        width: @max(0.0, nx1 - nx0),
        height: @max(0.0, ny1 - ny0),
        visible: r.visible && nx1 > nx0 && ny1 > ny0,
    };
}

pub fn pt_maxEdgeCellCollapsedBorders(
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    root_id: NodeId,
    scroll_dx: f32,
    scroll_dy: f32,
    all_min_x: f32,
    all_min_y: f32,
    all_max_x: f32,
    all_max_y: f32,
    out_t: *f32,
    out_r: *f32,
    out_b: *f32,
    out_l: *f32,
    depth: usize,
) {
    if (root_id == NULL_NODE || @as(usize, root_id) >= doc.nodes.items.len || depth > 8) return;
    let ch = doc.nodes.items[@as(usize, root_id)].first_child;
    while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, ch)];
        if (cn.node_type == NodeType.Element && @as(usize, ch) < styles.len && @as(usize, ch) < rects.len) {
            const cst = &styles[@as(usize, ch)];
            if (!cst.display.isNone()) {
                if (cst.display.isTableCell()) {
                    const cr = rects[@as(usize, ch)];
                    if (cr.visible && cr.width > 0.0 && cr.height > 0.0) {
                        const x0 = cr.x - scroll_dx;
                        const y0 = cr.y - scroll_dy;
                        const x1 = x0 + cr.width;
                        const y1 = y0 + cr.height;
                        if (y0 <= all_min_y + 0.5 && cst.border_top_style == 1 && cst.border_top_width > out_t.*) {
                            out_t.* = cst.border_top_width;
                        }
                        if (x1 >= all_max_x - 0.5 && cst.border_right_style == 1 && cst.border_right_width > out_r.*) {
                            out_r.* = cst.border_right_width;
                        }
                        if (y1 >= all_max_y - 0.5 && cst.border_bottom_style == 1 && cst.border_bottom_width > out_b.*) {
                            out_b.* = cst.border_bottom_width;
                        }
                        if (x0 <= all_min_x + 0.5 && cst.border_left_style == 1 && cst.border_left_width > out_l.*) {
                            out_l.* = cst.border_left_width;
                        }
                    }
                } else if (cst.display.isTableRow() || cst.display.isTableRowGroup()) {
                    pt_maxEdgeCellCollapsedBorders(doc, styles, rects, ch, scroll_dx, scroll_dy, all_min_x, all_min_y, all_max_x, all_max_y, out_t, out_r, out_b, out_l, depth + 1);
                }
            }
        }
        ch = cn.next_sibling;
    }
}

/// CSS 2.1 §17.5.1: Paints table layer backgrounds (`colgroup`, `col`, `rowgroup`, `row`)
/// clipped to `cell_rect`, anchored to each layer's union-of-cells bounding box.
pub fn paintTableLayersBehindCell(
    canvas: *Canvas,
    doc_url: []const u8,
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    cell_id: NodeId,
    cell_rect: Rect,
    scroll_dx: f32,
    scroll_dy: f32,
    active_clip: ClipRect?,
    group_opacity: f32,
) {
    const table_id = pt_findEnclosingTable(doc, styles, cell_id);
    if (table_id == NULL_NODE) return;

    const row_id = doc.nodes.items[@as(usize, cell_id)].parent;
    if (row_id == NULL_NODE || @as(usize, row_id) >= doc.nodes.items.len) return;
    const parent_is_row = (@as(usize, row_id) < styles.len && styles[@as(usize, row_id)].display.isTableRow());
    let rg_id: NodeId = NULL_NODE;
    if (parent_is_row) {
        const rp = doc.nodes.items[@as(usize, row_id)].parent;
        if (rp != NULL_NODE && @as(usize, rp) < styles.len && styles[@as(usize, rp)].display.isTableRowGroup()) {
            rg_id = rp;
        }
    } else if (@as(usize, row_id) < styles.len && styles[@as(usize, row_id)].display.isTableRowGroup()) {
        rg_id = row_id;
    }

    // Determine cell column index within its parent row.
    let col_idx: usize = 0;
    let sib = doc.nodes.items[@as(usize, row_id)].first_child;
    while (sib != NULL_NODE && @as(usize, sib) < doc.nodes.items.len) {
        if (sib == cell_id) break;
        const sn = &doc.nodes.items[@as(usize, sib)];
        if (sn.node_type == NodeType.Element && @as(usize, sib) < styles.len) {
            const sst = &styles[@as(usize, sib)];
            if (!sst.display.isNone()) {
                if (sst.display.isTableCell()) {
                    col_idx += pt_parseTableAttrSpan(doc, sib, "colspan");
                } else if (!parent_is_row) {
                    col_idx = 0;
                }
            }
        }
        sib = sn.next_sibling;
    }

    // Locate matching `<colgroup>` and `<col>` and their column ranges.
    let match_cg: NodeId = NULL_NODE;
    let cg_start: usize = 0;
    let cg_end: usize = 0;
    let match_col: NodeId = NULL_NODE;
    let col_start: usize = 0;
    let col_end: usize = 0;

    let cur_col: usize = 0;
    let tchild = doc.nodes.items[@as(usize, table_id)].first_child;
    while (tchild != NULL_NODE && @as(usize, tchild) < doc.nodes.items.len) {
        const tn = &doc.nodes.items[@as(usize, tchild)];
        if (tn.node_type == NodeType.Element && @as(usize, tchild) < styles.len) {
            const tst = &styles[@as(usize, tchild)];
            const is_col_el = !tst.display.isNone()
                && (tn.hasTag("col") || (!tst.display.is_keyword && tst.display.pair.inside == .TableColumn));
            const is_cg_el = !tst.display.isNone()
                && (tn.hasTag("colgroup") || (!tst.display.is_keyword && tst.display.pair.inside == .TableColumnGroup));
            if (is_col_el) {
                const span_n = pt_parseTableAttrSpan(doc, tchild, "span");
                if (col_idx >= cur_col && col_idx < cur_col + span_n) {
                    match_col = tchild;
                    col_start = cur_col;
                    col_end = cur_col + span_n;
                }
                cur_col += span_n;
            } else if (is_cg_el) {
                const this_cg_start = cur_col;
                let had_col = false;
                let gc = tn.first_child;
                while (gc != NULL_NODE && @as(usize, gc) < doc.nodes.items.len) {
                    const gn = &doc.nodes.items[@as(usize, gc)];
                    if (gn.node_type == NodeType.Element && @as(usize, gc) < styles.len) {
                        const gst = &styles[@as(usize, gc)];
                        const is_gcol = !gst.display.isNone()
                            && (gn.hasTag("col") || (!gst.display.is_keyword && gst.display.pair.inside == .TableColumn));
                        if (is_gcol) {
                            had_col = true;
                            const span_n = pt_parseTableAttrSpan(doc, gc, "span");
                            if (col_idx >= cur_col && col_idx < cur_col + span_n) {
                                match_col = gc;
                                col_start = cur_col;
                                col_end = cur_col + span_n;
                            }
                            cur_col += span_n;
                        }
                    }
                    gc = gn.next_sibling;
                }
                if (!had_col) {
                    const span_n = pt_parseTableAttrSpan(doc, tchild, "span");
                    cur_col += span_n;
                }
                if (col_idx >= this_cg_start && col_idx < cur_col) {
                    match_cg = tchild;
                    cg_start = this_cg_start;
                    cg_end = cur_col;
                }
            }
        }
        tchild = tn.next_sibling;
    }

    // CSS 2.1 §17.6.2: Under `border-collapse: collapse`, outer cells' layout boxes include
    // the full outer collapsed border; table layer backgrounds (colgroup, col, rowgroup, row)
    // must be bounded by and positioned relative to the table border grid (centerlines of
    // outer collapsed borders).
    let has_bc_grid = false;
    let bc_grid_x0: f32 = 0.0;
    let bc_grid_y0: f32 = 0.0;
    let bc_grid_x1: f32 = 0.0;
    let bc_grid_y1: f32 = 0.0;
    let eff_cell_rect = cell_rect;
    if (@as(usize, table_id) < styles.len && styles[@as(usize, table_id)].border_collapse == BorderCollapse.Collapse) {
        let all_min_x: f32 = 0.0;
        let all_min_y: f32 = 0.0;
        let all_max_x: f32 = 0.0;
        let all_max_y: f32 = 0.0;
        let all_any = false;
        pt_unionCellsInSubtree(doc, styles, rects, table_id, scroll_dx, scroll_dy, &all_min_x, &all_min_y, &all_max_x, &all_max_y, &all_any, 0);
        if (all_any) {
            const tbl_st = &styles[@as(usize, table_id)];
            let max_bt: f32 = if (tbl_st.border_top_style == 1) tbl_st.border_top_width else 0.0;
            let max_br: f32 = if (tbl_st.border_right_style == 1) tbl_st.border_right_width else 0.0;
            let max_bb: f32 = if (tbl_st.border_bottom_style == 1) tbl_st.border_bottom_width else 0.0;
            let max_bl: f32 = if (tbl_st.border_left_style == 1) tbl_st.border_left_width else 0.0;
            pt_maxEdgeCellCollapsedBorders(doc, styles, rects, table_id, scroll_dx, scroll_dy, all_min_x, all_min_y, all_max_x, all_max_y, &max_bt, &max_br, &max_bb, &max_bl, 0);
            bc_grid_x0 = all_min_x + max_bl * 0.5;
            bc_grid_y0 = all_min_y + max_bt * 0.5;
            bc_grid_x1 = all_max_x - max_br * 0.5;
            bc_grid_y1 = all_max_y - max_bb * 0.5;
            if (bc_grid_x1 > bc_grid_x0 && bc_grid_y1 > bc_grid_y0) {
                has_bc_grid = true;
                eff_cell_rect = pt_clampRectToGrid(cell_rect, bc_grid_x0, bc_grid_y0, bc_grid_x1, bc_grid_y1);
            }
        }
    }

    // Layer 2: Column group (`<colgroup>`)
    if (match_cg != NULL_NODE && @as(usize, match_cg) < styles.len) {
        const cg_st = &styles[@as(usize, match_cg)];
        if (cg_st.background_color.a > 0 || cg_st.bg_image_url_len > 0) {
            let min_x: f32 = 0.0;
            let min_y: f32 = 0.0;
            let max_x: f32 = 0.0;
            let max_y: f32 = 0.0;
            let has_any = false;
            pt_unionCellsForColRange(doc, styles, rects, table_id, cg_start, cg_end, scroll_dx, scroll_dy, &min_x, &min_y, &max_x, &max_y, &has_any);
            let pos_r = if (has_any) Rect{ x: min_x, y: min_y, width: max_x - min_x, height: max_y - min_y, visible: true } else eff_cell_rect;
            if (has_bc_grid) pos_r = pt_clampRectToGrid(pos_r, bc_grid_x0, bc_grid_y0, bc_grid_x1, bc_grid_y1);
            pt_paintSingleTableLayerBg(canvas, doc_url, cg_st, eff_cell_rect, pos_r, active_clip, group_opacity);
        }
    }

    // Layer 3: Column (`<col>`)
    if (match_col != NULL_NODE && @as(usize, match_col) < styles.len) {
        const col_st = &styles[@as(usize, match_col)];
        if (col_st.background_color.a > 0 || col_st.bg_image_url_len > 0) {
            let min_x: f32 = 0.0;
            let min_y: f32 = 0.0;
            let max_x: f32 = 0.0;
            let max_y: f32 = 0.0;
            let has_any = false;
            pt_unionCellsForColRange(doc, styles, rects, table_id, col_start, col_end, scroll_dx, scroll_dy, &min_x, &min_y, &max_x, &max_y, &has_any);
            let pos_r = if (has_any) Rect{ x: min_x, y: min_y, width: max_x - min_x, height: max_y - min_y, visible: true } else eff_cell_rect;
            if (has_bc_grid) pos_r = pt_clampRectToGrid(pos_r, bc_grid_x0, bc_grid_y0, bc_grid_x1, bc_grid_y1);
            pt_paintSingleTableLayerBg(canvas, doc_url, col_st, eff_cell_rect, pos_r, active_clip, group_opacity);
        }
    }

    // Layer 4: Row group (`<tbody>` / `<thead>` / `<tfoot>`)
    if (rg_id != NULL_NODE && @as(usize, rg_id) < styles.len) {
        const rg_st = &styles[@as(usize, rg_id)];
        if (rg_st.background_color.a > 0 || rg_st.bg_image_url_len > 0) {
            let min_x: f32 = 0.0;
            let min_y: f32 = 0.0;
            let max_x: f32 = 0.0;
            let max_y: f32 = 0.0;
            let has_any = false;
            pt_unionCellsInSubtree(doc, styles, rects, rg_id, scroll_dx, scroll_dy, &min_x, &min_y, &max_x, &max_y, &has_any, 0);
            let pos_r = if (has_any) Rect{ x: min_x, y: min_y, width: max_x - min_x, height: max_y - min_y, visible: true } else eff_cell_rect;
            if (has_bc_grid) pos_r = pt_clampRectToGrid(pos_r, bc_grid_x0, bc_grid_y0, bc_grid_x1, bc_grid_y1);
            pt_paintSingleTableLayerBg(canvas, doc_url, rg_st, eff_cell_rect, pos_r, active_clip, group_opacity);
        }
    }

    // Layer 5: Row (`<tr>`)
    if (parent_is_row && @as(usize, row_id) < styles.len) {
        const r_st = &styles[@as(usize, row_id)];
        if (r_st.background_color.a > 0 || r_st.bg_image_url_len > 0) {
            let min_x: f32 = 0.0;
            let min_y: f32 = 0.0;
            let max_x: f32 = 0.0;
            let max_y: f32 = 0.0;
            let has_any = false;
            pt_unionCellsInSubtree(doc, styles, rects, row_id, scroll_dx, scroll_dy, &min_x, &min_y, &max_x, &max_y, &has_any, 0);
            let pos_r = if (has_any) Rect{ x: min_x, y: min_y, width: max_x - min_x, height: max_y - min_y, visible: true } else eff_cell_rect;
            if (has_bc_grid) pos_r = pt_clampRectToGrid(pos_r, bc_grid_x0, bc_grid_y0, bc_grid_x1, bc_grid_y1);
            pt_paintSingleTableLayerBg(canvas, doc_url, r_st, eff_cell_rect, pos_r, active_clip, group_opacity);
        }
    }
}

fn applyTableColBackgroundToCell(
    doc: *const Document,
    styles: []const ComputedStyle,
    cell_id: NodeId,
    paint_style: *ResolvedPaintStyle,
) {
    if (paint_style.bg_color.a > 0) return;
    const table_id = pt_findEnclosingTable(doc, styles, cell_id);
    if (table_id == NULL_NODE) return;

    // Determine cell column index within its parent row (or contiguous anonymous row run).
    const row_id = doc.nodes.items[@as(usize, cell_id)].parent;
    if (row_id == NULL_NODE || @as(usize, row_id) >= doc.nodes.items.len) return;
    const parent_is_row = (@as(usize, row_id) < styles.len && styles[@as(usize, row_id)].display.isTableRow());
    let col_idx: usize = 0;
    let sib = doc.nodes.items[@as(usize, row_id)].first_child;
    while (sib != NULL_NODE && @as(usize, sib) < doc.nodes.items.len) {
        if (sib == cell_id) break;
        const sn = &doc.nodes.items[@as(usize, sib)];
        if (sn.node_type == NodeType.Element && @as(usize, sib) < styles.len) {
            const sst = &styles[@as(usize, sib)];
            if (!sst.display.isNone()) {
                if (sst.display.isTableCell()) {
                    col_idx += pt_parseTableAttrSpan(doc, sib, "colspan");
                } else if (!parent_is_row) {
                    col_idx = 0;
                }
            }
        }
        sib = sn.next_sibling;
    }

    // Walk `<col>`/`<colgroup>` and `display: table-column`/`table-column-group` children of the table.
    let cur_col: usize = 0;
    let tchild = doc.nodes.items[@as(usize, table_id)].first_child;
    while (tchild != NULL_NODE && @as(usize, tchild) < doc.nodes.items.len) {
        const tn = &doc.nodes.items[@as(usize, tchild)];
        if (tn.node_type == NodeType.Element && @as(usize, tchild) < styles.len) {
            const tst = &styles[@as(usize, tchild)];
            const is_col_el = !tst.display.isNone()
                && (tn.hasTag("col") || (!tst.display.is_keyword && tst.display.pair.inside == .TableColumn));
            const is_cg_el = !tst.display.isNone()
                && (tn.hasTag("colgroup") || (!tst.display.is_keyword && tst.display.pair.inside == .TableColumnGroup));
            if (is_col_el) {
                const span_n = pt_parseTableAttrSpan(doc, tchild, "span");
                if (col_idx >= cur_col && col_idx < cur_col + span_n) {
                    if (tst.background_color.a > 0) {
                        paint_style.bg_color = tst.background_color;
                        return;
                    }
                }
                cur_col += span_n;
            } else if (is_cg_el) {
                const cg_st = tst;
                let had_col = false;
                let gc = tn.first_child;
                while (gc != NULL_NODE && @as(usize, gc) < doc.nodes.items.len) {
                    const gn = &doc.nodes.items[@as(usize, gc)];
                    if (gn.node_type == NodeType.Element && @as(usize, gc) < styles.len) {
                        const gst = &styles[@as(usize, gc)];
                        const is_gcol = !gst.display.isNone()
                            && (gn.hasTag("col") || (!gst.display.is_keyword && gst.display.pair.inside == .TableColumn));
                        if (is_gcol) {
                            had_col = true;
                            const span_n = pt_parseTableAttrSpan(doc, gc, "span");
                            if (col_idx >= cur_col && col_idx < cur_col + span_n) {
                                if (gst.background_color.a > 0) {
                                    paint_style.bg_color = gst.background_color;
                                    return;
                                }
                                if (cg_st.background_color.a > 0) {
                                    paint_style.bg_color = cg_st.background_color;
                                    return;
                                }
                            }
                            cur_col += span_n;
                        }
                    }
                    gc = gn.next_sibling;
                }
                if (!had_col) {
                    const span_n = pt_parseTableAttrSpan(doc, tchild, "span");
                    if (col_idx >= cur_col && col_idx < cur_col + span_n) {
                        if (cg_st.background_color.a > 0) {
                            paint_style.bg_color = cg_st.background_color;
                            return;
                        }
                    }
                    cur_col += span_n;
                }
            }
        }
        tchild = tn.next_sibling;
    }
}

fn pt_sideBorderHidden(styles: []const ComputedStyle, nid: NodeId, side: u8): bool {
    if (nid == NULL_NODE || @as(usize, nid) >= styles.len) return false;
    const st = &styles[@as(usize, nid)];
    if (side == 0) return st.border_top_style == 2;
    if (side == 1) return st.border_right_style == 2;
    if (side == 2) return st.border_bottom_style == 2;
    return st.border_left_style == 2;
}

/// CSS 2.1 §17.6.2.1 Rule 4 element-type priority (higher wins):
/// cell=5, row=4, row_group=3, col=2, col_group=1, table=0.
fn pt_tryCollapsedBorderCandidate(
    styles: []const ComputedStyle,
    nid: NodeId,
    side: u8,
    prio: u8,
    best_w: *f32,
    best_prio: *u8,
    best_c: *CssColor,
    win_on_tie: bool,
) {
    if (nid == NULL_NODE || @as(usize, nid) >= styles.len) return;
    const st = &styles[@as(usize, nid)];
    const w = if (side == 0)
        st.border_top_width
    else if (side == 1)
        st.border_right_width
    else if (side == 2)
        st.border_bottom_width
    else
        st.border_left_width;
    if (w <= 0.0) return;
    const wins = (w > best_w.*)
        || (w == best_w.* && (prio > best_prio.* || (prio == best_prio.* && win_on_tie)));
    if (wins) {
        best_w.* = w;
        best_prio.* = prio;
        best_c.* = pt_resolvedSideBorderColor(st, side);
    }
}

/// CSS 2.1 §17.6.2.1: Resolves collapsed border widths and winning colors for a cell in a
/// `border-collapse: collapse` table so adjacent cells paint matching half-borders and
/// outer cells paint resolved outer borders.
pub fn applyCollapsedBorderPaintToCell(
    doc: *const Document,
    styles: []const ComputedStyle,
    cell_id: NodeId,
    paint_style: *ResolvedPaintStyle,
): CollapsedCornerColors? {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        const table_id = pt_findEnclosingTable(doc, styles, cell_id);
        if (table_id == NULL_NODE || @as(usize, table_id) >= styles.len) return null;
        const tbl_st = &styles[@as(usize, table_id)];
        const is_rtl = tbl_st.direction.isRtl();

        // Collect visual rows in CSS order: thead -> tbody/direct tr -> tfoot.
        let rows: [128]NodeId = [@as(NodeId, NULL_NODE); 128];
        let row_groups: [128]NodeId = [@as(NodeId, NULL_NODE); 128];
        let num_rows: usize = 0;
        let pass: u8 = 0;
        while (pass < 3) : (pass += 1) {
            let tc = doc.nodes.items[@as(usize, table_id)].first_child;
            while (tc != NULL_NODE && @as(usize, tc) < doc.nodes.items.len && num_rows < 128) {
                const tn = &doc.nodes.items[@as(usize, tc)];
                if (tn.node_type == NodeType.Element && @as(usize, tc) < styles.len) {
                    const tst = &styles[@as(usize, tc)];
                    if (!tst.display.isNone() && !tst.display.isTableCaption() && tst.position != CssPosition.Absolute && tst.position != CssPosition.Fixed) {
                        const is_head = tst.display.isTableHeaderGroup();
                        const is_foot = tst.display.isTableFooterGroup();
                        const is_body = tst.display.isTableRowGroup();
                        const match_pass = (pass == 0 && is_head) || (pass == 1 && !is_head && !is_foot) || (pass == 2 && is_foot);
                        if (match_pass) {
                            if (is_head || is_body || is_foot) {
                                if (tst.visibility != Visibility.Collapse) {
                                    let rc = tn.first_child;
                                    while (rc != NULL_NODE && @as(usize, rc) < doc.nodes.items.len && num_rows < 128) {
                                        const rn = &doc.nodes.items[@as(usize, rc)];
                                        if (rn.node_type == NodeType.Element && @as(usize, rc) < styles.len) {
                                            const rst = &styles[@as(usize, rc)];
                                            if (!rst.display.isNone() && rst.display.isTableRow() && rst.visibility != Visibility.Collapse) {
                                                rows[num_rows] = rc;
                                                row_groups[num_rows] = tc;
                                                num_rows += 1;
                                            }
                                        }
                                        rc = rn.next_sibling;
                                    }
                                }
                            } else if (tst.display.isTableRow() && tst.visibility != Visibility.Collapse) {
                                rows[num_rows] = tc;
                                row_groups[num_rows] = NULL_NODE;
                                num_rows += 1;
                            }
                        }
                    }
                }
                tc = tn.next_sibling;
            }
        }
        if (num_rows == 0) return null;

        // Build cell grid (max 64 columns per row) to locate target cell and its 4 neighbors.
        const MAX_C: usize = 64;
        let target_r: usize = 128;
        let target_c: usize = MAX_C;
        let target_rs: usize = 1;
        let target_cs: usize = 1;
        let max_cols: usize = 0;

        let row_cells: [128][64]NodeId = [[@as(NodeId, NULL_NODE); 64]; 128];
        let ri: usize = 0;
        while (ri < num_rows) : (ri += 1) {
            let cur_c: usize = 0;
            let cc = doc.nodes.items[@as(usize, rows[ri])].first_child;
            while (cc != NULL_NODE && @as(usize, cc) < doc.nodes.items.len) {
                const cn = &doc.nodes.items[@as(usize, cc)];
                if (cn.node_type == NodeType.Element && @as(usize, cc) < styles.len) {
                    const cst = &styles[@as(usize, cc)];
                    if (!cst.display.isNone() && cst.display.isTableCell()) {
                        while (cur_c < MAX_C && row_cells[ri][cur_c] != NULL_NODE) {
                            cur_c += 1;
                        }
                        if (cur_c >= MAX_C) break;
                        let cs = pt_parseTableAttrSpan(doc, cc, "colspan");
                        let rs = pt_parseTableAttrSpan(doc, cc, "rowspan");
                        if (ri + rs > num_rows) rs = num_rows - ri;
                        if (cur_c + cs > MAX_C) cs = MAX_C - cur_c;
                        if (cc == cell_id) {
                            target_r = ri;
                            target_c = cur_c;
                            target_rs = rs;
                            target_cs = cs;
                        }
                        let dr: usize = 0;
                        while (dr < rs) : (dr += 1) {
                            let dc: usize = 0;
                            while (dc < cs) : (dc += 1) {
                                row_cells[ri + dr][cur_c + dc] = cc;
                            }
                        }
                        if (cur_c + cs > max_cols) max_cols = cur_c + cs;
                        cur_c += cs;
                    }
                }
                cc = cn.next_sibling;
            }
        }
        if (target_r >= num_rows || target_c >= max_cols) return null;

        const cst = &styles[@as(usize, cell_id)];
        const c_bt = cst.border_top_width;
        const c_br = cst.border_right_width;
        const c_bb = cst.border_bottom_width;
        const c_bl = cst.border_left_width;
        const c_ct = pt_resolvedSideBorderColor(cst, 0);
        const c_cr = pt_resolvedSideBorderColor(cst, 1);
        const c_cb = pt_resolvedSideBorderColor(cst, 2);
        const c_cl = pt_resolvedSideBorderColor(cst, 3);

        // Collect `visibility: collapse` columns and col/colgroup nodes per track for border-conflict resolution.
        let col_collapsed: [64]bool = [false; 64];
        let col_nodes: [64]NodeId = [@as(NodeId, NULL_NODE); 64];
        let colgroup_nodes: [64]NodeId = [@as(NodeId, NULL_NODE); 64];
        {
            let col_idx_c: usize = 0;
            let t_ch = doc.nodes.items[@as(usize, table_id)].first_child;
            while (t_ch != NULL_NODE && @as(usize, t_ch) < doc.nodes.items.len && col_idx_c < MAX_C) {
                const dn = &doc.nodes.items[@as(usize, t_ch)];
                if (dn.node_type == NodeType.Element && @as(usize, t_ch) < styles.len) {
                    const dst = &styles[@as(usize, t_ch)];
                    const self_col = (dst.visibility == Visibility.Collapse);
                    if (dn.hasTag("col") || (!dst.display.is_keyword && dst.display.pair.inside == DisplayInside.TableColumn)) {
                        const sp = pt_parseTableAttrSpan(doc, t_ch, "span");
                        let si_c: usize = 0;
                        while (si_c < sp && col_idx_c < MAX_C) : (si_c += 1) {
                            col_collapsed[col_idx_c] = self_col;
                            col_nodes[col_idx_c] = t_ch;
                            col_idx_c += 1;
                        }
                    } else if (dn.hasTag("colgroup") || (!dst.display.is_keyword && dst.display.pair.inside == DisplayInside.TableColumnGroup)) {
                        let had_col = false;
                        let gc = dn.first_child;
                        while (gc != NULL_NODE && @as(usize, gc) < doc.nodes.items.len && col_idx_c < MAX_C) {
                            const gn = &doc.nodes.items[@as(usize, gc)];
                            if (gn.node_type == NodeType.Element && @as(usize, gc) < styles.len && (gn.hasTag("col") || styles[@as(usize, gc)].display.isTableColumn())) {
                                had_col = true;
                                const gcol = self_col || (styles[@as(usize, gc)].visibility == Visibility.Collapse);
                                const sp = pt_parseTableAttrSpan(doc, gc, "span");
                                let si_c: usize = 0;
                                while (si_c < sp && col_idx_c < MAX_C) : (si_c += 1) {
                                    col_collapsed[col_idx_c] = gcol;
                                    col_nodes[col_idx_c] = gc;
                                    colgroup_nodes[col_idx_c] = t_ch;
                                    col_idx_c += 1;
                                }
                            }
                            gc = gn.next_sibling;
                        }
                        if (!had_col) {
                            const sp = pt_parseTableAttrSpan(doc, t_ch, "span");
                            let si_c: usize = 0;
                            while (si_c < sp && col_idx_c < MAX_C) : (si_c += 1) {
                                col_collapsed[col_idx_c] = self_col;
                                colgroup_nodes[col_idx_c] = t_ch;
                                col_idx_c += 1;
                            }
                        }
                    }
                }
                t_ch = dn.next_sibling;
            }
        }

        let left_is_outer = (target_c == 0);
        if (!left_is_outer) {
            let all_prev_collapsed = true;
            let pc: usize = 0;
            while (pc < target_c) : (pc += 1) {
                if (!col_collapsed[pc]) {
                    all_prev_collapsed = false;
                    break;
                }
            }
            left_is_outer = all_prev_collapsed;
        }
        let right_is_outer = (target_c + target_cs >= max_cols);
        if (!right_is_outer) {
            let all_next_collapsed = true;
            let nc: usize = target_c + target_cs;
            while (nc < max_cols) : (nc += 1) {
                if (!col_collapsed[nc]) {
                    all_next_collapsed = false;
                    break;
                }
            }
            right_is_outer = all_next_collapsed;
        }

        const rc_end = target_c + target_cs - 1;
        const rr_end = target_r + target_rs - 1;
        let prev_vis_c: usize = target_c;
        let has_prev_vis_c = false;
        if (!left_is_outer) {
            let pc = target_c;
            while (pc > 0) {
                pc -= 1;
                if (!col_collapsed[pc]) {
                    prev_vis_c = pc;
                    has_prev_vis_c = true;
                    break;
                }
            }
        }
        let next_vis_c: usize = target_c + target_cs;
        let has_next_vis_c = false;
        if (!right_is_outer) {
            let nc = target_c + target_cs;
            while (nc < max_cols) : (nc += 1) {
                if (!col_collapsed[nc]) {
                    next_vis_c = nc;
                    has_next_vis_c = true;
                    break;
                }
            }
        }

        // Left edge (CSS 2.1 §17.6.2.1: cell > row > row-group > col > col-group > table)
        let win_l_w: f32 = c_bl;
        let win_l_p: u8 = 5;
        let win_l_c = c_cl;
        if (left_is_outer) {
            pt_tryCollapsedBorderCandidate(styles, col_nodes[target_c], 3, 2, &win_l_w, &win_l_p, &win_l_c, is_rtl);
            if (colgroup_nodes[target_c] != NULL_NODE && (target_c == 0 || colgroup_nodes[target_c - 1] != colgroup_nodes[target_c])) {
                pt_tryCollapsedBorderCandidate(styles, colgroup_nodes[target_c], 3, 1, &win_l_w, &win_l_p, &win_l_c, is_rtl);
            }
            pt_tryCollapsedBorderCandidate(styles, rows[target_r], 3, 4, &win_l_w, &win_l_p, &win_l_c, false);
            pt_tryCollapsedBorderCandidate(styles, row_groups[target_r], 3, 3, &win_l_w, &win_l_p, &win_l_c, false);
            pt_tryCollapsedBorderCandidate(styles, table_id, 3, 0, &win_l_w, &win_l_p, &win_l_c, false);
            paint_style.border_left_width = win_l_w;
            paint_style.border_left_color = win_l_c;
        } else {
            if (has_prev_vis_c) {
                pt_tryCollapsedBorderCandidate(styles, row_cells[target_r][prev_vis_c], 1, 5, &win_l_w, &win_l_p, &win_l_c, !is_rtl);
            }
            pt_tryCollapsedBorderCandidate(styles, col_nodes[target_c], 3, 2, &win_l_w, &win_l_p, &win_l_c, is_rtl);
            if (has_prev_vis_c) {
                pt_tryCollapsedBorderCandidate(styles, col_nodes[prev_vis_c], 1, 2, &win_l_w, &win_l_p, &win_l_c, !is_rtl);
            }
            if (colgroup_nodes[target_c] != NULL_NODE && (!has_prev_vis_c || colgroup_nodes[prev_vis_c] != colgroup_nodes[target_c])) {
                pt_tryCollapsedBorderCandidate(styles, colgroup_nodes[target_c], 3, 1, &win_l_w, &win_l_p, &win_l_c, is_rtl);
            }
            if (has_prev_vis_c && colgroup_nodes[prev_vis_c] != NULL_NODE && colgroup_nodes[prev_vis_c] != colgroup_nodes[target_c]) {
                pt_tryCollapsedBorderCandidate(styles, colgroup_nodes[prev_vis_c], 1, 1, &win_l_w, &win_l_p, &win_l_c, !is_rtl);
            }
            paint_style.border_left_width = win_l_w * 0.5;
            paint_style.border_left_color = win_l_c;
        }

        // Right edge (CSS 2.1 §17.6.2.1: cell > row > row-group > col > col-group > table)
        let win_r_w: f32 = c_br;
        let win_r_p: u8 = 5;
        let win_r_c = c_cr;
        if (right_is_outer) {
            pt_tryCollapsedBorderCandidate(styles, col_nodes[rc_end], 1, 2, &win_r_w, &win_r_p, &win_r_c, !is_rtl);
            if (colgroup_nodes[rc_end] != NULL_NODE && (target_c + target_cs >= max_cols || colgroup_nodes[target_c + target_cs] != colgroup_nodes[rc_end])) {
                pt_tryCollapsedBorderCandidate(styles, colgroup_nodes[rc_end], 1, 1, &win_r_w, &win_r_p, &win_r_c, !is_rtl);
            }
            pt_tryCollapsedBorderCandidate(styles, rows[target_r], 1, 4, &win_r_w, &win_r_p, &win_r_c, false);
            pt_tryCollapsedBorderCandidate(styles, row_groups[target_r], 1, 3, &win_r_w, &win_r_p, &win_r_c, false);
            pt_tryCollapsedBorderCandidate(styles, table_id, 1, 0, &win_r_w, &win_r_p, &win_r_c, false);
            paint_style.border_right_width = win_r_w;
            paint_style.border_right_color = win_r_c;
        } else {
            if (has_next_vis_c) {
                pt_tryCollapsedBorderCandidate(styles, row_cells[target_r][next_vis_c], 3, 5, &win_r_w, &win_r_p, &win_r_c, is_rtl);
            }
            pt_tryCollapsedBorderCandidate(styles, col_nodes[rc_end], 1, 2, &win_r_w, &win_r_p, &win_r_c, !is_rtl);
            if (has_next_vis_c) {
                pt_tryCollapsedBorderCandidate(styles, col_nodes[next_vis_c], 3, 2, &win_r_w, &win_r_p, &win_r_c, is_rtl);
            }
            if (colgroup_nodes[rc_end] != NULL_NODE && (!has_next_vis_c || colgroup_nodes[next_vis_c] != colgroup_nodes[rc_end])) {
                pt_tryCollapsedBorderCandidate(styles, colgroup_nodes[rc_end], 1, 1, &win_r_w, &win_r_p, &win_r_c, !is_rtl);
            }
            if (has_next_vis_c && colgroup_nodes[next_vis_c] != NULL_NODE && colgroup_nodes[next_vis_c] != colgroup_nodes[rc_end]) {
                pt_tryCollapsedBorderCandidate(styles, colgroup_nodes[next_vis_c], 3, 1, &win_r_w, &win_r_p, &win_r_c, is_rtl);
            }
            paint_style.border_right_width = win_r_w * 0.5;
            paint_style.border_right_color = win_r_c;
        }

        // Top edge (CSS 2.1 §17.6.2.1: cell > row > row-group > col > col-group > table)
        let win_t_w: f32 = c_bt;
        let win_t_p: u8 = 5;
        let win_t_c = c_ct;
        if (target_r == 0) {
            pt_tryCollapsedBorderCandidate(styles, rows[target_r], 0, 4, &win_t_w, &win_t_p, &win_t_c, false);
            pt_tryCollapsedBorderCandidate(styles, row_groups[target_r], 0, 3, &win_t_w, &win_t_p, &win_t_c, false);
            pt_tryCollapsedBorderCandidate(styles, col_nodes[target_c], 0, 2, &win_t_w, &win_t_p, &win_t_c, false);
            pt_tryCollapsedBorderCandidate(styles, colgroup_nodes[target_c], 0, 1, &win_t_w, &win_t_p, &win_t_c, false);
            pt_tryCollapsedBorderCandidate(styles, table_id, 0, 0, &win_t_w, &win_t_p, &win_t_c, false);
            paint_style.border_top_width = win_t_w;
            paint_style.border_top_color = win_t_c;
        } else {
            pt_tryCollapsedBorderCandidate(styles, row_cells[target_r - 1][target_c], 2, 5, &win_t_w, &win_t_p, &win_t_c, true);
            pt_tryCollapsedBorderCandidate(styles, rows[target_r], 0, 4, &win_t_w, &win_t_p, &win_t_c, false);
            pt_tryCollapsedBorderCandidate(styles, rows[target_r - 1], 2, 4, &win_t_w, &win_t_p, &win_t_c, true);
            if (row_groups[target_r] != NULL_NODE && row_groups[target_r - 1] != row_groups[target_r]) {
                pt_tryCollapsedBorderCandidate(styles, row_groups[target_r], 0, 3, &win_t_w, &win_t_p, &win_t_c, false);
            }
            if (row_groups[target_r - 1] != NULL_NODE && row_groups[target_r - 1] != row_groups[target_r]) {
                pt_tryCollapsedBorderCandidate(styles, row_groups[target_r - 1], 2, 3, &win_t_w, &win_t_p, &win_t_c, true);
            }
            paint_style.border_top_width = win_t_w * 0.5;
            paint_style.border_top_color = win_t_c;
        }

        // Bottom edge (CSS 2.1 §17.6.2.1: cell > row > row-group > col > col-group > table)
        let win_b_w: f32 = c_bb;
        let win_b_p: u8 = 5;
        let win_b_c = c_cb;
        if (target_r + target_rs >= num_rows) {
            pt_tryCollapsedBorderCandidate(styles, rows[rr_end], 2, 4, &win_b_w, &win_b_p, &win_b_c, true);
            pt_tryCollapsedBorderCandidate(styles, row_groups[rr_end], 2, 3, &win_b_w, &win_b_p, &win_b_c, true);
            pt_tryCollapsedBorderCandidate(styles, col_nodes[target_c], 2, 2, &win_b_w, &win_b_p, &win_b_c, false);
            pt_tryCollapsedBorderCandidate(styles, colgroup_nodes[target_c], 2, 1, &win_b_w, &win_b_p, &win_b_c, false);
            pt_tryCollapsedBorderCandidate(styles, table_id, 2, 0, &win_b_w, &win_b_p, &win_b_c, false);
            paint_style.border_bottom_width = win_b_w;
            paint_style.border_bottom_color = win_b_c;
        } else {
            pt_tryCollapsedBorderCandidate(styles, row_cells[target_r + target_rs][target_c], 0, 5, &win_b_w, &win_b_p, &win_b_c, false);
            pt_tryCollapsedBorderCandidate(styles, rows[rr_end], 2, 4, &win_b_w, &win_b_p, &win_b_c, true);
            pt_tryCollapsedBorderCandidate(styles, rows[target_r + target_rs], 0, 4, &win_b_w, &win_b_p, &win_b_c, false);
            if (row_groups[rr_end] != NULL_NODE && row_groups[target_r + target_rs] != row_groups[rr_end]) {
                pt_tryCollapsedBorderCandidate(styles, row_groups[rr_end], 2, 3, &win_b_w, &win_b_p, &win_b_c, true);
            }
            if (row_groups[target_r + target_rs] != NULL_NODE && row_groups[target_r + target_rs] != row_groups[rr_end]) {
                pt_tryCollapsedBorderCandidate(styles, row_groups[target_r + target_rs], 0, 3, &win_b_w, &win_b_p, &win_b_c, false);
            }
            paint_style.border_bottom_width = win_b_w * 0.5;
            paint_style.border_bottom_color = win_b_c;
        }

        // CSS 2.1 §17.6.2.1 Rule 1: `border-style: hidden` on any participating table layer
        // (cell, neighbor cell, row, row-group, col, col-group, table) suppresses all borders at that edge.

        let left_hidden = pt_sideBorderHidden(styles, cell_id, 3)
            || pt_sideBorderHidden(styles, col_nodes[target_c], 3)
            || (target_c > 0 && pt_sideBorderHidden(styles, col_nodes[target_c - 1], 1))
            || (colgroup_nodes[target_c] != NULL_NODE && (target_c == 0 || colgroup_nodes[target_c - 1] != colgroup_nodes[target_c]) && pt_sideBorderHidden(styles, colgroup_nodes[target_c], 3))
            || (target_c > 0 && colgroup_nodes[target_c - 1] != NULL_NODE && colgroup_nodes[target_c - 1] != colgroup_nodes[target_c] && pt_sideBorderHidden(styles, colgroup_nodes[target_c - 1], 1));
        if (left_is_outer) {
            if (pt_sideBorderHidden(styles, table_id, 3) || pt_sideBorderHidden(styles, rows[target_r], 3) || pt_sideBorderHidden(styles, row_groups[target_r], 3)) {
                left_hidden = true;
            }
        } else if (pt_sideBorderHidden(styles, row_cells[target_r][target_c - 1], 1)) {
            left_hidden = true;
        }

        let right_hidden = pt_sideBorderHidden(styles, cell_id, 1)
            || pt_sideBorderHidden(styles, col_nodes[rc_end], 1)
            || (target_c + target_cs < max_cols && pt_sideBorderHidden(styles, col_nodes[target_c + target_cs], 3))
            || (colgroup_nodes[rc_end] != NULL_NODE && (target_c + target_cs >= max_cols || colgroup_nodes[target_c + target_cs] != colgroup_nodes[rc_end]) && pt_sideBorderHidden(styles, colgroup_nodes[rc_end], 1))
            || (target_c + target_cs < max_cols && colgroup_nodes[target_c + target_cs] != NULL_NODE && colgroup_nodes[target_c + target_cs] != colgroup_nodes[rc_end] && pt_sideBorderHidden(styles, colgroup_nodes[target_c + target_cs], 3));
        if (right_is_outer) {
            if (pt_sideBorderHidden(styles, table_id, 1) || pt_sideBorderHidden(styles, rows[target_r], 1) || pt_sideBorderHidden(styles, row_groups[target_r], 1)) {
                right_hidden = true;
            }
        } else if (pt_sideBorderHidden(styles, row_cells[target_r][target_c + target_cs], 3)) {
            right_hidden = true;
        }

        let top_hidden = pt_sideBorderHidden(styles, cell_id, 0)
            || pt_sideBorderHidden(styles, rows[target_r], 0)
            || (target_r > 0 && pt_sideBorderHidden(styles, rows[target_r - 1], 2))
            || (row_groups[target_r] != NULL_NODE && (target_r == 0 || row_groups[target_r - 1] != row_groups[target_r]) && pt_sideBorderHidden(styles, row_groups[target_r], 0))
            || (target_r > 0 && row_groups[target_r - 1] != NULL_NODE && row_groups[target_r - 1] != row_groups[target_r] && pt_sideBorderHidden(styles, row_groups[target_r - 1], 2));
        if (target_r == 0) {
            if (pt_sideBorderHidden(styles, table_id, 0) || pt_sideBorderHidden(styles, col_nodes[target_c], 0) || pt_sideBorderHidden(styles, colgroup_nodes[target_c], 0)) {
                top_hidden = true;
            }
        } else if (pt_sideBorderHidden(styles, row_cells[target_r - 1][target_c], 2)) {
            top_hidden = true;
        }

        let bottom_hidden = pt_sideBorderHidden(styles, cell_id, 2)
            || pt_sideBorderHidden(styles, rows[rr_end], 2)
            || (target_r + target_rs < num_rows && pt_sideBorderHidden(styles, rows[target_r + target_rs], 0))
            || (row_groups[rr_end] != NULL_NODE && (target_r + target_rs >= num_rows || row_groups[target_r + target_rs] != row_groups[rr_end]) && pt_sideBorderHidden(styles, row_groups[rr_end], 2))
            || (target_r + target_rs < num_rows && row_groups[target_r + target_rs] != NULL_NODE && row_groups[target_r + target_rs] != row_groups[rr_end] && pt_sideBorderHidden(styles, row_groups[target_r + target_rs], 0));
        if (target_r + target_rs >= num_rows) {
            if (pt_sideBorderHidden(styles, table_id, 2) || pt_sideBorderHidden(styles, col_nodes[target_c], 2) || pt_sideBorderHidden(styles, colgroup_nodes[target_c], 2)) {
                bottom_hidden = true;
            }
        } else if (pt_sideBorderHidden(styles, row_cells[target_r + target_rs][target_c], 0)) {
            bottom_hidden = true;
        }

        if (left_hidden) { paint_style.border_left_width = 0.0; win_l_w = 0.0; }
        if (right_hidden) { paint_style.border_right_width = 0.0; win_r_w = 0.0; }
        if (top_hidden) { paint_style.border_top_width = 0.0; win_t_w = 0.0; }
        if (bottom_hidden) { paint_style.border_bottom_width = 0.0; win_b_w = 0.0; }

        const max_bw = @max(
            @max(paint_style.border_top_width, paint_style.border_right_width),
            @max(paint_style.border_bottom_width, paint_style.border_left_width),
        );
        paint_style.border_width = max_bw;
        if (paint_style.border_top_width > 0.0) {
            paint_style.border_color = paint_style.border_top_color;
        } else if (paint_style.border_right_width > 0.0) {
            paint_style.border_color = paint_style.border_right_color;
        } else if (paint_style.border_bottom_width > 0.0) {
            paint_style.border_color = paint_style.border_bottom_color;
        } else if (paint_style.border_left_width > 0.0) {
            paint_style.border_color = paint_style.border_left_color;
        }

        const corner_tr = if (win_t_w >= win_r_w) win_t_c else win_r_c;
        const corner_bl = if (win_l_w >= win_b_w) win_l_c else win_b_c;
        const corner_br = if (win_b_w >= win_r_w) win_b_c else win_r_c;
        let corner_tl = if (target_r == 0 && left_is_outer)
            (if (win_t_w >= win_l_w) win_t_c else win_l_c)
        else if (target_r == 0)
            (if (win_l_w >= win_t_w) win_l_c else win_t_c)
        else if (left_is_outer)
            (if (win_t_w >= win_l_w) win_t_c else win_l_c)
        else
            win_t_c;

        if (target_r > 0 && !left_is_outer) {
            let best_w = win_t_w;
            let best_c = win_t_c;
            if (win_l_w > best_w) {
                best_w = win_l_w;
                best_c = win_l_c;
            }
            const nw_cell = row_cells[target_r - 1][target_c - 1];
            const n_cell = row_cells[target_r - 1][target_c];
            const w_cell = row_cells[target_r][target_c - 1];

            let north_w: f32 = 0.0;
            let north_c = best_c;
            if (nw_cell != NULL_NODE && @as(usize, nw_cell) < styles.len) {
                const nwst = &styles[@as(usize, nw_cell)];
                north_w = nwst.border_right_width;
                north_c = pt_resolvedSideBorderColor(nwst, 1);
            }
            if (n_cell != NULL_NODE && @as(usize, n_cell) < styles.len) {
                const nst = &styles[@as(usize, n_cell)];
                const lw = nst.border_left_width;
                const l_wins = if (lw > north_w) true else (if (lw == north_w && lw > 0.0 && is_rtl) true else false);
                if (l_wins || nw_cell == NULL_NODE) {
                    north_w = lw;
                    north_c = pt_resolvedSideBorderColor(nst, 3);
                }
            }
            if (pt_sideBorderHidden(styles, nw_cell, 1) || pt_sideBorderHidden(styles, n_cell, 3)) {
                north_w = 0.0;
            }

            let west_w: f32 = 0.0;
            let west_c = best_c;
            if (nw_cell != NULL_NODE && @as(usize, nw_cell) < styles.len) {
                const nwst = &styles[@as(usize, nw_cell)];
                west_w = nwst.border_bottom_width;
                west_c = pt_resolvedSideBorderColor(nwst, 2);
            }
            if (w_cell != NULL_NODE && @as(usize, w_cell) < styles.len) {
                const wst = &styles[@as(usize, w_cell)];
                const tw = wst.border_top_width;
                if (tw > west_w || nw_cell == NULL_NODE) {
                    west_w = tw;
                    west_c = pt_resolvedSideBorderColor(wst, 0);
                }
            }
            if (pt_sideBorderHidden(styles, nw_cell, 2) || pt_sideBorderHidden(styles, w_cell, 0)) {
                west_w = 0.0;
            }

            if (west_w >= best_w && west_w > 0.0) {
                best_w = west_w;
                best_c = west_c;
            }
            if (north_w >= best_w && north_w > 0.0) {
                best_w = north_w;
                best_c = north_c;
            }
            corner_tl = best_c;
        }

        return CollapsedCornerColors{
            tl: corner_tl,
            tr: corner_tr,
            br: corner_br,
            bl: corner_bl,
        };
    } else {
        * = doc; * = styles; * = cell_id; * = paint_style;
        return null;
    }
}

pub fn paintCollapsedEmptyRowBorders(
    canvas: *Canvas,
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    row_id: NodeId,
    row_rect: Rect,
    scroll_dx: f32,
    active_clip: ClipRect?,
    group_opacity: f32,
) {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        if (row_rect.height <= 0.0 || group_opacity <= 0.0) return;
        const table_id = pt_findEnclosingTable(doc, styles, row_id);
        if (table_id == NULL_NODE || @as(usize, table_id) >= styles.len) return;

        let rows: [128]NodeId = [@as(NodeId, NULL_NODE); 128];
        let num_rows: usize = 0;
        let target_r: usize = 128;
        let pass: u8 = 0;
        while (pass < 3) : (pass += 1) {
            let tc = doc.nodes.items[@as(usize, table_id)].first_child;
            while (tc != NULL_NODE && @as(usize, tc) < doc.nodes.items.len && num_rows < 128) {
                const tn = &doc.nodes.items[@as(usize, tc)];
                if (tn.node_type == NodeType.Element && @as(usize, tc) < styles.len) {
                    const tst = &styles[@as(usize, tc)];
                    if (!tst.display.isNone() && !tst.display.isTableCaption() && tst.position != CssPosition.Absolute && tst.position != CssPosition.Fixed) {
                        const is_head = tst.display.isTableHeaderGroup();
                        const is_foot = tst.display.isTableFooterGroup();
                        const is_body = tst.display.isTableRowGroup();
                        const match_pass = (pass == 0 && is_head) || (pass == 1 && !is_head && !is_foot) || (pass == 2 && is_foot);
                        if (match_pass) {
                            if (is_head || is_body || is_foot) {
                                if (tst.visibility != Visibility.Collapse) {
                                    let rc = tn.first_child;
                                    while (rc != NULL_NODE && @as(usize, rc) < doc.nodes.items.len && num_rows < 128) {
                                        const rn = &doc.nodes.items[@as(usize, rc)];
                                        if (rn.node_type == NodeType.Element && @as(usize, rc) < styles.len) {
                                            const rst = &styles[@as(usize, rc)];
                                            if (!rst.display.isNone() && rst.display.isTableRow() && rst.visibility != Visibility.Collapse) {
                                                if (rc == row_id) target_r = num_rows;
                                                rows[num_rows] = rc;
                                                num_rows += 1;
                                            }
                                        }
                                        rc = rn.next_sibling;
                                    }
                                }
                            } else if (tst.display.isTableRow() && tst.visibility != Visibility.Collapse) {
                                if (tc == row_id) target_r = num_rows;
                                rows[num_rows] = tc;
                                num_rows += 1;
                            }
                        }
                    }
                }
                tc = tn.next_sibling;
            }
        }
        if (num_rows == 0 || target_r >= num_rows) return;

        const MAX_C: usize = 64;
        let row_cells: [128][64]NodeId = [[@as(NodeId, NULL_NODE); 64]; 128];
        let col_x: [64]f32 = [0.0; 64];
        let col_w: [64]f32 = [0.0; 64];
        let col_has_rect: [64]bool = [false; 64];
        let max_cols: usize = 0;

        let ri: usize = 0;
        while (ri < num_rows) : (ri += 1) {
            let cur_c: usize = 0;
            let cc = doc.nodes.items[@as(usize, rows[ri])].first_child;
            while (cc != NULL_NODE && @as(usize, cc) < doc.nodes.items.len) {
                const cn = &doc.nodes.items[@as(usize, cc)];
                if (cn.node_type == NodeType.Element && @as(usize, cc) < styles.len) {
                    const cst = &styles[@as(usize, cc)];
                    if (!cst.display.isNone() && cst.display.isTableCell()) {
                        while (cur_c < MAX_C && row_cells[ri][cur_c] != NULL_NODE) {
                            cur_c += 1;
                        }
                        if (cur_c >= MAX_C) break;
                        let cs = pt_parseTableAttrSpan(doc, cc, "colspan");
                        let rs = pt_parseTableAttrSpan(doc, cc, "rowspan");
                        if (ri + rs > num_rows) rs = num_rows - ri;
                        if (cur_c + cs > MAX_C) cs = MAX_C - cur_c;
                        if (cs == 1 && !col_has_rect[cur_c] && @as(usize, cc) < rects.len) {
                            const cr = rects[@as(usize, cc)];
                            if (cr.visible && cr.width > 0.0) {
                                col_x[cur_c] = cr.x + scroll_dx;
                                col_w[cur_c] = cr.width;
                                col_has_rect[cur_c] = true;
                            }
                        }
                        let dr: usize = 0;
                        while (dr < rs) : (dr += 1) {
                            let dc: usize = 0;
                            while (dc < cs) : (dc += 1) {
                                row_cells[ri + dr][cur_c + dc] = cc;
                            }
                        }
                        if (cur_c + cs > max_cols) max_cols = cur_c + cs;
                        cur_c += cs;
                    }
                }
                cc = cn.next_sibling;
            }
        }
        if (max_cols == 0) return;

        const r_st = &styles[@as(usize, rows[target_r])];
        let c: usize = 0;
        while (c < max_cols) : (c += 1) {
            if (row_cells[target_r][c] != NULL_NODE) continue;
            if (!col_has_rect[c]) continue;
            const cx = col_x[c];
            const cw = col_w[c];

            if (target_r > 0) {
                let win_w: f32 = 0.0;
                let win_c = CssColor.rgba(0, 0, 0, 0);
                let hidden = pt_sideBorderHidden(styles, rows[target_r], 0) || pt_sideBorderHidden(styles, rows[target_r - 1], 2);
                const above = row_cells[target_r - 1][c];
                if (above != NULL_NODE && @as(usize, above) < styles.len) {
                    if (pt_sideBorderHidden(styles, above, 2)) {
                        hidden = true;
                    } else {
                        const ast = &styles[@as(usize, above)];
                        if (ast.border_bottom_style == 1 && ast.border_bottom_width > win_w) {
                            win_w = ast.border_bottom_width;
                            win_c = pt_resolvedSideBorderColor(ast, 2);
                        }
                    }
                }
                const prev_rst = &styles[@as(usize, rows[target_r - 1])];
                if (prev_rst.border_bottom_style == 1 && prev_rst.border_bottom_width > win_w) {
                    win_w = prev_rst.border_bottom_width;
                    win_c = pt_resolvedSideBorderColor(prev_rst, 2);
                }
                if (r_st.border_top_style == 1 && r_st.border_top_width > win_w) {
                    win_w = r_st.border_top_width;
                    win_c = pt_resolvedSideBorderColor(r_st, 0);
                }
                if (!hidden && win_w > 0.0 && win_c.a > 0) {
                    const ext_h = @min(win_w * 0.5, row_rect.height);
                    const col_out = if (group_opacity < 1.0) scaleColorAlpha(win_c, group_opacity) else win_c;
                    canvas.fillRectClipped(cx, row_rect.y, cw, ext_h, col_out, active_clip);
                }
            }

            if (target_r + 1 < num_rows) {
                let win_w: f32 = 0.0;
                let win_c = CssColor.rgba(0, 0, 0, 0);
                let hidden = pt_sideBorderHidden(styles, rows[target_r], 2) || pt_sideBorderHidden(styles, rows[target_r + 1], 0);
                const below = row_cells[target_r + 1][c];
                if (below != NULL_NODE && @as(usize, below) < styles.len) {
                    if (pt_sideBorderHidden(styles, below, 0)) {
                        hidden = true;
                    } else {
                        const bst = &styles[@as(usize, below)];
                        if (bst.border_top_style == 1 && bst.border_top_width > win_w) {
                            win_w = bst.border_top_width;
                            win_c = pt_resolvedSideBorderColor(bst, 0);
                        }
                    }
                }
                if (r_st.border_bottom_style == 1 && r_st.border_bottom_width > win_w) {
                    win_w = r_st.border_bottom_width;
                    win_c = pt_resolvedSideBorderColor(r_st, 2);
                }
                const next_rst = &styles[@as(usize, rows[target_r + 1])];
                if (next_rst.border_top_style == 1 && next_rst.border_top_width > win_w) {
                    win_w = next_rst.border_top_width;
                    win_c = pt_resolvedSideBorderColor(next_rst, 0);
                }
                if (!hidden && win_w > 0.0 && win_c.a > 0) {
                    const ext_h = @min(win_w * 0.5, row_rect.height);
                    const col_out = if (group_opacity < 1.0) scaleColorAlpha(win_c, group_opacity) else win_c;
                    canvas.fillRectClipped(cx, row_rect.y + row_rect.height - ext_h, cw, ext_h, col_out, active_clip);
                }
            }
        }
    } else {
        * = canvas; * = doc; * = styles; * = rects; * = row_id; * = row_rect; * = scroll_dx; * = active_clip; * = group_opacity;
    }
}


pub fn paintElementListMarker(
    canvas: *Canvas,
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    node_id: NodeId,
    node: *const NodeData,
    style: *const ComputedStyle,
    r: Rect,
    effective_paint_style: ResolvedPaintStyle,
    paint_style: ResolvedPaintStyle,
    opts: *const ScreenshotOptions,
    eff_scroll_dx: f32,
    eff_scroll_dy: f32,
    vw: f32,
    vh: f32,
    active_clip: ClipRect?,
) {
        const is_effective_li = style.display.isListItem() || (node.hasTag("li") && style.weights[PROP_DISPLAY] == 0);
        const inside_handled_by_bidi = (style.list_style_position == ListStylePosition.Inside)
            && isBlockOrOutOfFlowForBidi(node, style)
            && needsBidiParagraphPaint(doc, styles, node_id);
        if (is_effective_li && !inside_handled_by_bidi && node.parent != NULL_NODE && @as(usize, node.parent) < doc.nodes.items.len) {
            let marker_buf: [128]u8 = undefined;
            const marker_str = formatListMarker(doc, styles, node_id, &marker_buf);
            if (marker_str.len > 0) {
                const fsz = if (style.font_size_px > 0.0) style.font_size_px else 16.0;
                const use_layout_marker = (@as(usize, node_id) < opts.layout_boxes.len)
                    && opts.layout_boxes[@as(usize, node_id)].has_list_marker_rect
                    && !opts.layout_boxes[@as(usize, node_id)].list_marker_outside
                    && opts.layout_boxes[@as(usize, node_id)].list_marker_w > 0.0
                    && opts.layout_boxes[@as(usize, node_id)].list_marker_h > 0.0;
                let marker_fsz = if (style.has_marker_font_size && style.marker_font_size_px > 0.0) style.marker_font_size_px else fsz;
                if (use_layout_marker && opts.layout_boxes[@as(usize, node_id)].list_marker_font_size > 0.0) {
                    marker_fsz = opts.layout_boxes[@as(usize, node_id)].list_marker_font_size;
                }
                const is_inline_li = !style.display.is_keyword && style.display.pair.outside == .Inline && style.display.pair.inside == .Flow;
                const is_inside = (style.list_style_position == ListStylePosition.Inside) || is_inline_li;
                const is_vert_m = style.writing_mode.isVertical();
                const pad_l = style.padding_left.resolvePx(r.width, fsz, 16.0, vw, vh);
                const pad_r = style.padding_right.resolvePx(r.width, fsz, 16.0, vw, vh);
                const pad_t = style.padding_top.resolvePx(r.height, fsz, 16.0, vw, vh);
                const is_ahem_m = (style.hasFontFamily("ahem") || style.webfont.is_ahem);
                const scaled_h_m = if (is_ahem_m) marker_fsz else (if (marker_fsz >= 14.0) (marker_fsz * 0.75) else 8.0);
                const marker_cols = countUtf8Cols(marker_str);
                const is_explicit_str = style.has_list_style_string || style.has_marker_content;
                const is_rtl_m = (style.direction == Direction.Rtl);
                const is_bullet_m = (style.list_style_type == ListStyleType.Disc || style.list_style_type == ListStyleType.Circle || style.list_style_type == ListStyleType.Square || style.list_style_type == ListStyleType.DisclosureOpen || style.list_style_type == ListStyleType.DisclosureClosed || std.mem.eql(u8, marker_str, "\xE2\x80\xA2") || std.mem.eql(u8, marker_str, "\xE2\x97\xA6") || std.mem.eql(u8, marker_str, "\xE2\x96\xAA") || std.mem.eql(u8, marker_str, "\xE2\x96\xBE") || std.mem.eql(u8, marker_str, "\xE2\x96\xB8")) && !is_explicit_str;
                const marker_color = if (style.has_marker_color) style.marker_color else (if (paint_style.has_text_fill_color) paint_style.text_fill_color else paint_style.text_color);
                const marker_w_px = @as(f32, @floatFromInt(marker_cols)) * scaled_h_m;
                let marker_y = r.y;
                let line_h = if (style.has_line_height) style.line_height_px else (if (style.font_size_px > 0.0) style.font_size_px * 1.2 else 19.2);
                let marker_x: f32 = r.x;
                let has_inline_marker_frag = false;
                const all_tf_m = pt_getTextRunFragments(opts);
                if (all_tf_m.len > 0 && @as(usize, node_id) < opts.layout_boxes.len) {
                    const mlb = &opts.layout_boxes[@as(usize, node_id)];
                    if (mlb.text_frag_count > 0) {
                        const tf_s = @as(usize, mlb.text_frag_start);
                        const tf_e = @min(all_tf_m.len, tf_s + @as(usize, mlb.text_frag_count));
                        let tfi = tf_s;
                        while (tfi < tf_e) : (tfi += 1) {
                            const mf = all_tf_m[tfi];
                            if (mf.is_list_marker && mf.marker_owner_dom == node_id) {
                                marker_x = mf.x - eff_scroll_dx;
                                marker_y = mf.y - eff_scroll_dy;
                                line_h = if (mf.height > 0.0) mf.height else line_h;
                                has_inline_marker_frag = true;
                                break;
                            }
                        }
                    }
                }
                if (has_inline_marker_frag) {
                    // Position already resolved from fragmented inline IFC text run record.
                } else if (use_layout_marker) {
                    const mlbox = &opts.layout_boxes[@as(usize, node_id)];
                    marker_x = r.x + mlbox.list_marker_x;
                    marker_y = r.y + mlbox.list_marker_y;
                    line_h = mlbox.list_marker_h;
                } else {
                    let first_text_x: f32? = null;
                    const has_before_li_marker = style.has_before_content && style.before_content_len > 0 && (if (bd := style.before_display) bd.isListItem() else false);
                    if (has_before_li_marker) {
                        if (!is_vert_m) {
                            marker_y = r.y + effective_paint_style.border_top_width + pad_t;
                            const nat_lh_m = if (style.hasFontFamily("monospace")) (@round(fsz * 0.80) + @round(fsz * 0.20)) else (@round(fsz * (17.0 / 16.0)) + @round(fsz * (5.0 / 16.0)));
                            line_h = if (style.has_line_height) style.line_height_px else nat_lh_m;
                        }
                    } else if (tr := findFirstTextRect(doc, styles, rects, node_id)) {
                        first_text_x = tr.x - eff_scroll_dx;
                        if (!is_vert_m) {
                            marker_y = tr.y - eff_scroll_dy;
                            line_h = tr.height;
                        }
                    }
                    let marker_x_vert_off: f32 = 0.0;
                    if (is_vert_m) {
                        if (is_inside) {
                            const li_asc = @round(fsz * (17.0 / 16.0));
                            const m_asc = @round(marker_fsz * (17.0 / 16.0));
                            const m_desc = @round(marker_fsz * (5.0 / 16.0));
                            const m_nat = m_asc + m_desc;
                            const baseline_x = @max(li_asc, m_asc);
                            const li_line_h = if (style.has_line_height) style.line_height_px else (fsz * 1.2);
                            line_h = @max(li_line_h, m_nat);
                            marker_y = r.y + effective_paint_style.border_top_width + pad_t;
                            marker_x_vert_off = baseline_x - m_asc;
                        } else {
                            const li_line_h = if (style.has_line_height) style.line_height_px else (fsz * 1.2);
                            line_h = @max(li_line_h, marker_fsz * 1.2);
                            marker_y = r.y - marker_w_px;
                        }
                    }
                    marker_x = if (is_vert_m && !is_inside)
                        (first_text_x ?? (r.x + effective_paint_style.border_left_width + pad_l))
                    else if (is_inside)
                        (if (is_rtl_m) (r.x + r.width - effective_paint_style.border_right_width - pad_r - marker_w_px - marker_x_vert_off) else (r.x + effective_paint_style.border_left_width + pad_l + marker_x_vert_off))
                    else if (is_rtl_m)
                        (if (is_explicit_str || marker_str[marker_str.len - 1] == ' ') (r.x + r.width) else (r.x + r.width + scaled_h_m))
                    else if (is_explicit_str || marker_str[marker_str.len - 1] == ' ')
                        (r.x - marker_w_px)
                    else if (!is_bullet_m)
                        (r.x - @as(f32, @floatFromInt(marker_cols + 1)) * scaled_h_m)
                    else
                        @max(2.0, r.x - 22.0);
                }
                if (marker_color.a > 0) {
                    if (textHasBidiSignal(marker_str) || (is_rtl_m && is_explicit_str)) {
                        let mitems: [128]BidiCharItem = [BidiCharItem{}; 128];
                        let mcnt: usize = 0;
                        let mti: usize = 0;
                        while (mti < marker_str.len && mcnt < 128) {
                            const mcp = decodeUtf8Next(marker_str, &mti);
                            mitems[mcnt] = BidiCharItem {
                                cp: mcp,
                                color: marker_color,
                                font_size: marker_fsz,
                                visible: true,
                                is_ahem: is_ahem_m,
                            };
                            mcnt += 1;
                        }
                        const draw_y = if (is_ahem_m || marker_fsz >= 14.0) (marker_y + @max(0.0, (line_h - scaled_h_m) * 0.5)) else (marker_y + 2.0);
                        drawBidiParagraphLine(canvas, mitems[0..mcnt], is_rtl_m, marker_x, draw_y, marker_fsz, active_clip);
                    } else if (is_ahem_m) {
                        const draw_y = marker_y + @max(0.0, (line_h - marker_fsz) * 0.5);
                        canvas.drawAhemTextClipped(marker_x, draw_y, marker_str, marker_fsz, marker_color, active_clip);
                    } else if (marker_fsz >= 14.0) {
                        const scaled_h = marker_fsz * 0.75;
                        const draw_y = marker_y + @max(0.0, (line_h - scaled_h) * 0.5);
                        const is_mono_m = !is_ahem_m && style.hasFontFamily("monospace");
                        if ((has_inline_marker_frag || use_layout_marker) && is_mono_m) {
                            canvas.drawScaledTextSteppedClipped(marker_x, draw_y, marker_str, scaled_h, marker_fsz * 0.6, marker_color, active_clip);
                        } else {
                            canvas.drawScaledTextClipped(marker_x, draw_y, marker_str, scaled_h, marker_color, active_clip);
                        }
                    } else {
                        canvas.drawTextClipped(marker_x, marker_y + 2.0, marker_str, marker_color, active_clip);
                    }
                }
            }
        }
}


pub fn paintElementFormsAndPseudos(
    canvas: *Canvas,
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    node_id: NodeId,
    node: *const NodeData,
    style: *const ComputedStyle,
    r: Rect,
    effective_paint_style: ResolvedPaintStyle,
    paint_style: ResolvedPaintStyle,
    opts: *const ScreenshotOptions,
    eff_scroll_dx: f32,
    eff_scroll_dy: f32,
    vw: f32,
    vh: f32,
    group_opacity: f32,
    is_self_visible: bool,
    active_clip: ClipRect?,
): bool {
        let display_text = node.text_content;
        const tag = node.tag_name;
        const is_input = std.ascii.eqlIgnoreCase(tag, "input");
        const is_textarea = std.ascii.eqlIgnoreCase(tag, "textarea");
        const is_form_text = is_input || is_textarea;

        let found_live_form: (*const FormControlValue)? = null;
        if (is_form_text) {
            let fi: usize = 0;
            while (fi < opts.form_values.len) : (fi += 1) {
                if (opts.form_values[fi].node_id == node_id) {
                    found_live_form = &opts.form_values[fi];
                    break;
                }
            }
        }

        const is_checkbox = is_input && std.ascii.eqlIgnoreCase(node.getAttribute("type") ?? "", "checkbox");
        if (is_checkbox) {
            const is_dark_scheme = style.color_scheme.isDarkUsed();
            let is_checked = node.hasAttribute("checked");
            if (lf := found_live_form) {
                is_checked = lf.checked;
            }
            if (r.width > 0.0 && r.height > 0.0) {
                if (is_checked) {
                    const accent = if (paint_style.has_accent_color) paint_style.accent_color else if (is_dark_scheme) CssColor.rgb(153, 200, 255) else CssColor.rgb(0, 117, 255);
                    const check_fg = if (is_dark_scheme) CssColor.rgb(59, 59, 59) else CssColor.rgb(255, 255, 255);
                    const chk_style = ResolvedPaintStyle{
                        bg_color: accent,
                        border_color: accent,
                        text_color: check_fg,
                        border_width: 1.0,
                        border_radius: 2.0,
                    };
                    canvas.paintBoxClipped(r, chk_style, active_clip);
                    const stroke_t = @max(1.5, @min(r.width, r.height) * 0.14);
                    // Draw checkmark in two segments: (0.22,0.52)->(0.42,0.72) and (0.42,0.72)->(0.78,0.28)
                    const steps1: usize = 8;
                    let si: usize = 0;
                    while (si <= steps1) : (si += 1) {
                        const t = @as(f32, @floatFromInt(si)) / @as(f32, @floatFromInt(steps1));
                        const cx = r.x + r.width * (0.22 + 0.20 * t);
                        const cy = r.y + r.height * (0.52 + 0.20 * t);
                        canvas.fillRectClipped(cx - stroke_t * 0.5, cy - stroke_t * 0.5, stroke_t, stroke_t, check_fg, active_clip);
                    }
                    const steps2: usize = 12;
                    si = 0;
                    while (si <= steps2) : (si += 1) {
                        const t = @as(f32, @floatFromInt(si)) / @as(f32, @floatFromInt(steps2));
                        const cx = r.x + r.width * (0.42 + 0.36 * t);
                        const cy = r.y + r.height * (0.72 - 0.44 * t);
                        canvas.fillRectClipped(cx - stroke_t * 0.5, cy - stroke_t * 0.5, stroke_t, stroke_t, check_fg, active_clip);
                    }
                } else {
                    const unchk_bg = if (is_dark_scheme) CssColor.rgb(59, 59, 59) else CssColor.rgb(255, 255, 255);
                    const unchk_border = if (is_dark_scheme) CssColor.rgb(133, 133, 133) else CssColor.rgb(118, 118, 118);
                    const unchk_text = if (is_dark_scheme) CssColor.rgb(255, 255, 255) else CssColor.rgb(0, 0, 0);
                    const unchk_style = ResolvedPaintStyle{
                        bg_color: unchk_bg,
                        border_color: unchk_border,
                        text_color: unchk_text,
                        border_width: 1.0,
                        border_radius: 2.0,
                    };
                    canvas.paintBoxClipped(r, unchk_style, active_clip);
                }
            }
            return true;
        }

        const is_range = is_input && std.ascii.eqlIgnoreCase(node.getAttribute("type") ?? "", "range");
        if (is_range) {
            let min_v: f32 = 0.0;
            let max_v: f32 = 100.0;
            if (min_attr := node.getAttribute("min")) {
                min_v = std.fmt.parseFloat(f32, std.mem.trim(u8, min_attr, " \t\r\n")) catch 0.0;
            }
            if (max_attr := node.getAttribute("max")) {
                max_v = std.fmt.parseFloat(f32, std.mem.trim(u8, max_attr, " \t\r\n")) catch 100.0;
            }
            if (lf := found_live_form) {
                if (lf.has_min) min_v = lf.min_val;
                if (lf.has_max) max_v = lf.max_val;
            }
            if (max_v <= min_v) max_v = min_v + 100.0;
            let cur_v: f32 = (min_v + max_v) * 0.5;
            if (lf := found_live_form) {
                if (lf.value.len > 0) {
                    cur_v = std.fmt.parseFloat(f32, std.mem.trim(u8, lf.value, " \t\r\n")) catch cur_v;
                }
            } else if (val_attr := node.getAttribute("value")) {
                cur_v = std.fmt.parseFloat(f32, std.mem.trim(u8, val_attr, " \t\r\n")) catch cur_v;
            }
            const ratio = std.math.clamp((cur_v - min_v) / (max_v - min_v), 0.0, 1.0);
            const accent = if (paint_style.has_accent_color) paint_style.accent_color else CssColor.rgb(0, 117, 255);
            const track_h: f32 = 4.0;
            const track_y = r.y + (r.height - track_h) * 0.5;
            if (r.width <= 0.0 || r.height <= 0.0) return true;
            const track_w = @max(r.width, 20.0);
            // Unfilled track
            canvas.fillRectClipped(r.x, track_y, track_w, track_h, CssColor.rgb(200, 200, 200), active_clip);
            // Filled track
            const thumb_d: f32 = @min(14.0, @max(r.height - 2.0, 8.0));
            const usable_w = @max(track_w - thumb_d, 0.0);
            const thumb_cx = r.x + thumb_d * 0.5 + ratio * usable_w;
            canvas.fillRectClipped(r.x, track_y, @max(thumb_cx - r.x, 0.0), track_h, accent, active_clip);
            // Thumb
            const thumb_rect = Rect{
                x: thumb_cx - thumb_d * 0.5,
                y: r.y + (r.height - thumb_d) * 0.5,
                width: thumb_d,
                height: thumb_d,
                visible: true,
            };
            const thumb_style = ResolvedPaintStyle{
                bg_color: accent,
                border_color: CssColor.rgb(255, 255, 255),
                text_color: accent,
                border_width: 1.0,
                border_radius: thumb_d * 0.5,
            };
            canvas.paintBoxClipped(thumb_rect, thumb_style, active_clip);
            return true;
        }

        if (std.ascii.eqlIgnoreCase(tag, "select")) {
            let sel_size: u32 = 0;
            if (sz_attr := node.getAttribute("size")) {
                const sz_trim = std.mem.trim(u8, sz_attr, " \t\r\n");
                sel_size = std.fmt.parseInt(u32, sz_trim, 10) catch 0;
            }
            const has_multiple = node.hasAttribute("multiple");
            if (sel_size == 0 && has_multiple) {
                sel_size = 4;
            }
            const is_listbox = sel_size > 1 || has_multiple;
            if (is_listbox && r.width > 0.0 && r.height > 0.0) {
                const bdr_l = paint_style.border_left_width;
                const bdr_r = paint_style.border_right_width;
                const bdr_t = paint_style.border_top_width;
                const bdr_b = paint_style.border_bottom_width;
                const pad_l = style.padding_left.resolvePx(r.width, style.font_size_px, 16.0, vw, vh);
                const pad_r = style.padding_right.resolvePx(r.width, style.font_size_px, 16.0, vw, vh);
                const pad_t = style.padding_top.resolvePx(r.height, style.font_size_px, 16.0, vw, vh);
                const pad_b = style.padding_bottom.resolvePx(r.height, style.font_size_px, 16.0, vw, vh);
                const inner_x = r.x + bdr_l + pad_l;
                const inner_y = r.y + bdr_t + pad_t;
                const inner_w = @max(0.0, r.width - bdr_l - bdr_r - pad_l - pad_r);
                const inner_h = @max(0.0, r.height - bdr_t - bdr_b - pad_t - pad_b);
                if (inner_w > 0.0 && inner_h > 0.0) {
                    const inner_clip_rect = ClipRect.fromRect(Rect{
                        x: inner_x,
                        y: inner_y,
                        width: inner_w,
                        height: inner_h,
                        visible: true,
                    });
                    let select_clip: ClipRect? = inner_clip_rect;
                    if (ac := active_clip) {
                        select_clip = ac.intersect(inner_clip_rect);
                    }
                    const fsz = if (style.font_size_px > 0.0) style.font_size_px else 16.0;
                    const lh = if (style.has_line_height && style.line_height_px > 0.0) style.line_height_px else fsz * 1.2;
                    const row_h = @max(lh, fsz) + 5.0;
                    const sel_bg = CssColor.rgb(0, 117, 255);
                    const sel_fg = CssColor.rgb(255, 255, 255);
                    const hr_col = CssColor.rgb(160, 160, 160);
                    let cur_y = inner_y;
                    let child_id = node.first_child;
                    while (child_id != NULL_NODE && @as(usize, child_id) < doc.nodes.items.len && cur_y < inner_y + inner_h) {
                        const ch = &doc.nodes.items[@as(usize, child_id)];
                        if (ch.node_type == NodeType.Element) {
                            if (std.ascii.eqlIgnoreCase(ch.tag_name, "hr")) {
                                const hr_y = cur_y + row_h * 0.5 - 0.5;
                                canvas.fillRectClipped(inner_x, hr_y, inner_w, 1.0, hr_col, select_clip);
                                cur_y += @max(row_h * 0.5, 4.0);
                            } else if (std.ascii.eqlIgnoreCase(ch.tag_name, "option")) {
                                const is_opt_sel = ch.hasAttribute("selected");
                                if (is_opt_sel) {
                                    // Paint selected highlight across the full visible row width
                                    // (anchored to listbox viewport so horizontal scroll keeps it visible).
                                    canvas.fillRectClipped(inner_x, cur_y, inner_w, row_h, sel_bg, select_clip);
                                }
                                let opt_label: []const u8 = "";
                                if (lbl := ch.getAttribute("label")) {
                                    opt_label = lbl;
                                } else {
                                    let tc = ch.first_child;
                                    while (tc != NULL_NODE && @as(usize, tc) < doc.nodes.items.len) {
                                        const tn = &doc.nodes.items[@as(usize, tc)];
                                        if (tn.node_type == NodeType.Text && tn.text_content.len > 0) {
                                            opt_label = std.mem.trim(u8, tn.text_content, " \t\r\n");
                                            break;
                                        }
                                        tc = tn.next_sibling;
                                    }
                                }
                                if (opt_label.len > 0) {
                                    const opt_fg = if (is_opt_sel) sel_fg else paint_style.text_color;
                                    const scaled_h = @max(fsz * 0.75, 8.0);
                                    const text_y = cur_y + @max(0.0, (row_h - scaled_h) * 0.5);
                                    canvas.drawScaledTextClipped(inner_x + 2.0, text_y, opt_label, scaled_h, opt_fg, select_clip);
                                }
                                cur_y += row_h;
                            } else if (std.ascii.eqlIgnoreCase(ch.tag_name, "optgroup")) {
                                let gch_id = ch.first_child;
                                while (gch_id != NULL_NODE && @as(usize, gch_id) < doc.nodes.items.len && cur_y < inner_y + inner_h) {
                                    const gch = &doc.nodes.items[@as(usize, gch_id)];
                                    if (gch.node_type == NodeType.Element) {
                                        if (std.ascii.eqlIgnoreCase(gch.tag_name, "hr")) {
                                            const hr_y = cur_y + row_h * 0.5 - 0.5;
                                            canvas.fillRectClipped(inner_x, hr_y, inner_w, 1.0, hr_col, select_clip);
                                            cur_y += @max(row_h * 0.5, 4.0);
                                        } else if (std.ascii.eqlIgnoreCase(gch.tag_name, "option")) {
                                            const is_opt_sel = gch.hasAttribute("selected");
                                            if (is_opt_sel) {
                                                canvas.fillRectClipped(inner_x, cur_y, inner_w, row_h, sel_bg, select_clip);
                                            }
                                            let opt_label: []const u8 = "";
                                            if (lbl := gch.getAttribute("label")) {
                                                opt_label = lbl;
                                            } else {
                                                let tc = gch.first_child;
                                                while (tc != NULL_NODE && @as(usize, tc) < doc.nodes.items.len) {
                                                    const tn = &doc.nodes.items[@as(usize, tc)];
                                                    if (tn.node_type == NodeType.Text && tn.text_content.len > 0) {
                                                        opt_label = std.mem.trim(u8, tn.text_content, " \t\r\n");
                                                        break;
                                                    }
                                                    tc = tn.next_sibling;
                                                }
                                            }
                                            if (opt_label.len > 0) {
                                                const opt_fg = if (is_opt_sel) sel_fg else paint_style.text_color;
                                                const scaled_h = @max(fsz * 0.75, 8.0);
                                                const text_y = cur_y + @max(0.0, (row_h - scaled_h) * 0.5);
                                                canvas.drawScaledTextClipped(inner_x + 6.0, text_y, opt_label, scaled_h, opt_fg, select_clip);
                                            }
                                            cur_y += row_h;
                                        }
                                    }
                                    gch_id = gch.next_sibling;
                                }
                            }
                        }
                        child_id = ch.next_sibling;
                    }
                }
                return true;
            }
            if (!is_listbox && r.width > 0.0 && r.height > 0.0) {
                const bdr_l = paint_style.border_left_width;
                const bdr_r = paint_style.border_right_width;
                const bdr_t = paint_style.border_top_width;
                const bdr_b = paint_style.border_bottom_width;
                const pad_l = style.padding_left.resolvePx(r.width, style.font_size_px, 16.0, vw, vh);
                const pad_r = style.padding_right.resolvePx(r.width, style.font_size_px, 16.0, vw, vh);
                const pad_t = style.padding_top.resolvePx(r.height, style.font_size_px, 16.0, vw, vh);
                const pad_b = style.padding_bottom.resolvePx(r.height, style.font_size_px, 16.0, vw, vh);
                const inner_x = r.x + bdr_l + pad_l;
                const inner_y = r.y + bdr_t + pad_t;
                const inner_w = @max(0.0, r.width - bdr_l - bdr_r - pad_l - pad_r);
                const inner_h = @max(0.0, r.height - bdr_t - bdr_b - pad_t - pad_b);
                if (inner_w > 0.0 && inner_h > 0.0) {
                    let first_opt_label: []const u8 = "";
                    let sel_opt_label: []const u8 = "";
                    let have_sel_opt = false;
                    let child_id = node.first_child;
                    while (child_id != NULL_NODE && @as(usize, child_id) < doc.nodes.items.len) {
                        const ch = &doc.nodes.items[@as(usize, child_id)];
                        if (ch.node_type == NodeType.Element) {
                            if (std.ascii.eqlIgnoreCase(ch.tag_name, "option")) {
                                let opt_label: []const u8 = "";
                                if (lbl := ch.getAttribute("label")) {
                                    opt_label = lbl;
                                } else {
                                    let tc = ch.first_child;
                                    while (tc != NULL_NODE && @as(usize, tc) < doc.nodes.items.len) {
                                        const tn = &doc.nodes.items[@as(usize, tc)];
                                        if (tn.node_type == NodeType.Text && tn.text_content.len > 0) {
                                            opt_label = std.mem.trim(u8, tn.text_content, " \t\r\n");
                                            break;
                                        }
                                        tc = tn.next_sibling;
                                    }
                                }
                                if (first_opt_label.len == 0) {
                                    first_opt_label = opt_label;
                                }
                                if (ch.hasAttribute("selected")) {
                                    sel_opt_label = opt_label;
                                    have_sel_opt = true;
                                }
                            } else if (std.ascii.eqlIgnoreCase(ch.tag_name, "optgroup")) {
                                let gch_id = ch.first_child;
                                while (gch_id != NULL_NODE && @as(usize, gch_id) < doc.nodes.items.len) {
                                    const gch = &doc.nodes.items[@as(usize, gch_id)];
                                    if (gch.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(gch.tag_name, "option")) {
                                        let opt_label: []const u8 = "";
                                        if (lbl := gch.getAttribute("label")) {
                                            opt_label = lbl;
                                        } else {
                                            let tc = gch.first_child;
                                            while (tc != NULL_NODE && @as(usize, tc) < doc.nodes.items.len) {
                                                const tn = &doc.nodes.items[@as(usize, tc)];
                                                if (tn.node_type == NodeType.Text && tn.text_content.len > 0) {
                                                    opt_label = std.mem.trim(u8, tn.text_content, " \t\r\n");
                                                    break;
                                                }
                                                tc = tn.next_sibling;
                                            }
                                        }
                                        if (first_opt_label.len == 0) {
                                            first_opt_label = opt_label;
                                        }
                                        if (gch.hasAttribute("selected")) {
                                            sel_opt_label = opt_label;
                                            have_sel_opt = true;
                                        }
                                    }
                                    gch_id = gch.next_sibling;
                                }
                            }
                        }
                        child_id = ch.next_sibling;
                    }
                    const draw_label = if (have_sel_opt) sel_opt_label else first_opt_label;
                    if (draw_label.len > 0 && paint_style.text_color.a > 0) {
                        const inner_clip_rect = ClipRect.fromRect(Rect{
                            x: inner_x,
                            y: inner_y,
                            width: inner_w,
                            height: inner_h,
                            visible: true,
                        });
                        let select_clip: ClipRect? = inner_clip_rect;
                        if (ac := active_clip) {
                            select_clip = ac.intersect(inner_clip_rect);
                        }
                        const fsz = if (style.font_size_px > 0.0) style.font_size_px else 16.0;
                        if (fsz >= 14.0) {
                            const scaled_h = fsz * 0.75;
                            let eff_lh = inner_h;
                            if (bdr_t == 0.0 && bdr_b == 0.0 && pad_t == 0.0 && pad_b == 0.0) {
                                const nat_lh = if (style.has_line_height && style.line_height_px > 0.0)
                                    style.line_height_px
                                else
                                    (@round(fsz * (17.0 / 16.0)) + @round(fsz * (5.0 / 16.0)));
                                if (nat_lh > eff_lh) eff_lh = nat_lh;
                            }
                            const draw_y = inner_y + @max(0.0, (eff_lh - scaled_h) * 0.5);
                            canvas.drawScaledTextClipped(inner_x, draw_y, draw_label, scaled_h, paint_style.text_color, select_clip);
                        } else {
                            canvas.drawTextClipped(inner_x + 1.0, inner_y + 2.0, draw_label, paint_style.text_color, select_clip);
                        }
                    }
                }
                return true;
            }
        }

        if (std.ascii.eqlIgnoreCase(tag, "details") && paint_style.text_color.a > 0) {
            let has_elem_child = false;
            let dcid = node.first_child;
            while (dcid != NULL_NODE && @as(usize, dcid) < doc.nodes.items.len) {
                if (doc.nodes.items[@as(usize, dcid)].node_type == NodeType.Element) {
                    has_elem_child = true;
                    break;
                }
                dcid = doc.nodes.items[@as(usize, dcid)].next_sibling;
            }
            if (!has_elem_child) {
                const fsz = if (style.font_size_px > 0.0) style.font_size_px else 16.0;
                const label: []const u8 = "Details";
                if (fsz >= 14.0) {
                    const scaled_h = fsz * 0.75;
                    const lh = if (style.has_line_height && style.line_height_px > 0.0) style.line_height_px else (fsz * 1.2);
                    const draw_y = r.y + @max(0.0, (lh - scaled_h) * 0.5);
                    canvas.drawScaledTextClipped(r.x, draw_y, label, scaled_h, paint_style.text_color, active_clip);
                } else {
                    canvas.drawTextClipped(r.x + 1.0, r.y + 2.0, label, paint_style.text_color, active_clip);
                }
                return true;
            }
        }

        let is_placeholder = false;
        if (is_form_text) {
            if (lf := found_live_form) {
                display_text = lf.value;
            } else if (is_input && display_text.len == 0) {
                if (v := node.getAttribute("value")) {
                    display_text = v;
                } else {
                    display_text = "";
                }
            } else if (is_textarea && display_text.len == 0) {
                let tc = node.first_child;
                while (tc != NULL_NODE && @as(usize, tc) < doc.nodes.items.len) {
                    const cn = &doc.nodes.items[@as(usize, tc)];
                    if (cn.node_type == NodeType.Text && cn.text_content.len > 0) {
                        display_text = cn.text_content;
                        break;
                    }
                    tc = cn.next_sibling;
                }
            }
            if (display_text.len == 0) {
                if (ph := node.getAttribute("placeholder")) {
                    if (ph.len > 0) {
                        display_text = ph;
                        is_placeholder = true;
                    }
                }
            }
        }

        if (is_form_text && display_text.len > 0 && !is_placeholder) {
            const pad_l = style.padding_left.resolvePx(r.width, style.font_size_px, 16.0, vw, vh);
            const pad_t = style.padding_top.resolvePx(r.height, style.font_size_px, 16.0, vw, vh);
            const bdr_l = paint_style.border_left_width;
            const bdr_t = paint_style.border_top_width;
            const fsz = if (style.font_size_px > 0.0) style.font_size_px else 16.0;
            const lh = if (style.has_line_height && style.line_height_px > 0.0) style.line_height_px else @max(fsz * 1.2, 14.0);
            let si: usize = 0;
            while (si < opts.selection_spans.len) : (si += 1) {
                const sp = opts.selection_spans[si];
                if (sp.node_id == node_id && sp.end_offset > sp.start_offset) {
                    const clamped_start = @min(sp.start_offset, display_text.len);
                    const clamped_end = @min(sp.end_offset, display_text.len);
                    if (clamped_end > clamped_start) {
                        const start_w = LayoutTree.measureTextSegmentWithTabs(display_text[0..clamped_start], style, 0.0);
                        const sel_w = LayoutTree.measureTextSegmentWithTabs(display_text[clamped_start..clamped_end], style, start_w);
                        const hx = r.x + bdr_l + pad_l + start_w;
                        const hy = r.y + bdr_t + pad_t;
                        const hh = @min(lh, @max(r.height - bdr_t - pad_t, 12.0));
                        canvas.fillRectClipped(hx, hy, @max(sel_w, 2.0), hh, CssColor.rgba(51, 144, 255, 110), active_clip);
                    }
                }
            }
        }

        if (display_text.len > 0) {
            const pad_l = style.padding_left.resolvePx(r.width, style.font_size_px, 16.0, vw, vh);
            const pad_t = style.padding_top.resolvePx(r.height, style.font_size_px, 16.0, vw, vh);
            const draw_color = if (is_placeholder) (if (style.has_placeholder_color) style.placeholder_color else CssColor.rgb(117, 117, 117)) else paint_style.text_color;
            if (style.hasFontFamily("ahem") || style.webfont.is_ahem) {
                const fsz = if (style.font_size_px > 0.0) style.font_size_px else 16.0;
                if (style.writing_mode.isVertical()) {
                    canvas.drawAhemTextVerticalClipped(r.x + pad_l, r.y + pad_t, display_text, fsz, draw_color, active_clip);
                } else {
                    const draw_y = r.y + pad_t + @max(0.0, (r.height - pad_t - fsz) * 0.5);
                    canvas.drawAhemTextClipped(r.x + pad_l, draw_y, display_text, fsz, draw_color, active_clip);
                }
            } else if (node.hasTag("textarea") && (textHasBidiSignal(display_text) || style.direction == Direction.Rtl || style.unicode_bidi != UnicodeBidi.Normal)) {
                const fsz = if (style.font_size_px > 0.0) style.font_size_px else 16.0;
                const line_h = style.resolvedLineHeight();
                const is_plaintext = (style.unicode_bidi == UnicodeBidi.Plaintext);
                const default_rtl = (style.direction == Direction.Rtl);
                let line_it = std.mem.splitScalar(u8, display_text, '\n');
                let cur_y = r.y + pad_t + 2.0;
                while (line_part := line_it.next()) {
                    const lp = std.mem.trimEnd(u8, line_part, "\r");
                    if (lp.len > 0) {
                        let line_items: [1024]BidiCharItem = undefined;
                        let line_cps: [1024]u32 = undefined;
                        let line_cnt: usize = 0;
                        let bi: usize = 0;
                        while (bi < lp.len && line_cnt < 1024) {
                            const cp = decodeUtf8Next(lp, &bi);
                            line_items[line_cnt] = BidiCharItem{ cp: cp, color: draw_color, font_size: fsz, visible: true };
                            line_cps[line_cnt] = cp;
                            line_cnt += 1;
                        }
                        if (line_cnt > 0) {
                            const base_rtl = if (is_plaintext) resolveParagraphFirstStrong(line_cps[0..line_cnt]).isRtl() else default_rtl;
                            drawBidiParagraphLine(canvas, line_items[0..line_cnt], base_rtl, r.x + pad_l + 2.0, cur_y, fsz, active_clip);
                        }
                    }
                    cur_y += line_h;
                }
            } else {
                canvas.drawTextClipped(r.x + pad_l + 2.0, r.y + pad_t + 2.0, display_text, draw_color, active_clip);
            }
        }

        let before_vis = is_self_visible;
        if (bd := style.before_display) {
            if (bd.isNone()) before_vis = false;
        }
        if (bv := style.before_visibility) {
            before_vis = before_vis && (bv == Visibility.Visible);
        }
        if (before_vis && r.visible && style.has_before_content && @as(usize, node_id) < opts.layout_boxes.len) {
            if (bbg := style.before_background_color) {
                if (bbg.a > 0) {
                    const blbox = &opts.layout_boxes[@as(usize, node_id)];
                    if (blbox.has_before_pseudo_rect && blbox.before_pseudo_w > 0.0 && blbox.before_pseudo_h > 0.0) {
                        const eff_bbg = if (group_opacity < 1.0) scaleColorAlpha(bbg, group_opacity) else bbg;
                        canvas.fillRectClipped(
                            r.x + blbox.before_pseudo_x,
                            r.y + blbox.before_pseudo_y,
                            blbox.before_pseudo_w,
                            blbox.before_pseudo_h,
                            eff_bbg,
                            active_clip,
                        );
                    }
                }
            }
        }
        const before_color = if (paint_style.has_text_fill_color) paint_style.text_fill_color else paint_style.text_color;
        let has_computed_before_x = false;
        let computed_before_x: f32 = 0.0;
        const before_is_ib_top = if (bd := style.before_display) (bd.isInlineBlock() || bd.isInlineFlex()) else false;
        const before_is_zero_w_top = !style.before_width.is_auto && !style.before_width.is_none && !style.before_width.is_calc && style.before_width.length.value == 0.0;
        const before_is_overflow_top = before_is_zero_w_top && (before_is_ib_top || style.before_direction != null);
        const before_handled_by_bidi = !before_is_overflow_top && isBlockOrOutOfFlowForBidi(node, style)
            && needsBidiParagraphPaint(doc, styles, node_id);
        if (before_vis && !before_handled_by_bidi && r.visible && style.has_before_content && style.before_content_len > 0 && before_color.a > 0) {
            const before_pseudo_txt = style.before_content_buf[0..style.before_content_len];
            const pad_l = style.padding_left.resolvePx(r.width, style.font_size_px, 16.0, vw, vh);
            const pad_r = style.padding_right.resolvePx(r.width, style.font_size_px, 16.0, vw, vh);
            const pad_t = style.padding_top.resolvePx(r.height, style.font_size_px, 16.0, vw, vh);
            const fsz = if (style.font_size_px > 0.0) style.font_size_px else 16.0;
            const before_is_li = if (bd := style.before_display) bd.isListItem() else false;
            const before_is_ib = if (bd := style.before_display) (bd.isInlineBlock() || bd.isInlineFlex()) else false;
            const before_is_zero_w = !style.before_width.is_auto && !style.before_width.is_none && !style.before_width.is_calc && style.before_width.length.value == 0.0;
            const before_dir = style.before_direction ?? style.direction;
            const before_is_row_rev = (style.before_flex_direction == FlexDirection.RowReverse);
            const before_overflow_marker = before_is_zero_w && (before_is_ib || style.before_direction != null);
            const before_is_inside = if (style.has_before_list_style_position) (style.before_list_style_position == ListStylePosition.Inside) else (style.list_style_position == ListStylePosition.Inside);
            const before_is_ahem = (style.hasFontFamily("ahem") || style.webfont.is_ahem);
            let eff_before_h = @max(0.0, r.height - pad_t);
            if (tr_b := findFirstTextRect(doc, styles, rects, node_id)) {
                if (tr_b.height > 0.0 && tr_b.height < eff_before_h && @abs((tr_b.y - eff_scroll_dy) - (r.y + pad_t)) < fsz * 1.5) {
                    eff_before_h = tr_b.height;
                }
            }
            if (before_is_ahem) {
                const draw_y = if (before_is_li) (r.y + pad_t) else (r.y + pad_t + @max(0.0, (eff_before_h - fsz) * 0.5));
                let before_x = r.x + pad_l;
                if (before_overflow_marker) {
                    const before_w_px = @as(f32, @floatFromInt(countUtf8Cols(before_pseudo_txt))) * fsz;
                    if (style.direction == Direction.Rtl) {
                        before_x = r.x + r.width - pad_r;
                    } else if (before_dir == Direction.Rtl || before_is_row_rev) {
                        before_x = r.x + pad_l - before_w_px;
                    }
                }
                if (before_is_li) {
                    before_x += paintPseudoListItemMarker(canvas, doc, node, style, r, before_x, draw_y, fsz, true, before_is_inside, style.has_before_marker_content, style.before_marker_content_buf[0..style.before_marker_content_len], style.has_before_resolved_list_item_val, style.before_resolved_list_item_val, before_color, active_clip);
                }
                computed_before_x = before_x;
                has_computed_before_x = true;
                if (before_overflow_marker && (textHasBidiSignal(before_pseudo_txt) || style.direction == Direction.Rtl)) {
                    let bitems: [128]BidiCharItem = [BidiCharItem{}; 128];
                    let bcnt: usize = 0;
                    let bti: usize = 0;
                    while (bti < before_pseudo_txt.len && bcnt < 128) {
                        const bcp = decodeUtf8Next(before_pseudo_txt, &bti);
                        bitems[bcnt] = BidiCharItem {
                            cp: bcp,
                            color: before_color,
                            font_size: fsz,
                            visible: true,
                            is_ahem: true,
                        };
                        bcnt += 1;
                    }
                    drawBidiParagraphLine(canvas, bitems[0..bcnt], style.direction == Direction.Rtl, computed_before_x, draw_y, fsz, active_clip);
                } else {
                    canvas.drawAhemTextClipped(computed_before_x, draw_y, before_pseudo_txt, fsz, before_color, active_clip);
                }
            } else if (fsz >= 14.0) {
                const scaled_h = fsz * 0.75;
                const is_mono_before = style.hasFontFamily("monospace");
                const before_step_x: f32 = if (is_mono_before) (fsz * 0.6) else 0.0;
                const before_adv_x: f32 = if (before_step_x > 0.0) before_step_x else scaled_h;
                const before_nat_lh = if (is_mono_before) (@round(fsz * 0.80) + @round(fsz * 0.20)) else (@round(fsz * (17.0 / 16.0)) + @round(fsz * (5.0 / 16.0)));
                const before_line_h = if (style.has_line_height) style.resolvedLineHeight() else before_nat_lh;
                const eff_before_lh = if (before_line_h > 0.0 && before_line_h < eff_before_h) before_line_h else eff_before_h;
                const draw_y = if (before_is_li) (r.y + effective_paint_style.border_top_width + pad_t + @max(0.0, (before_line_h - scaled_h) * 0.5)) else (r.y + pad_t + @max(0.0, (eff_before_lh - scaled_h) * 0.5));
                let before_x = r.x + pad_l;
                if (before_overflow_marker) {
                    const before_w_px = @as(f32, @floatFromInt(countUtf8Cols(before_pseudo_txt))) * before_adv_x;
                    if (style.direction == Direction.Rtl) {
                        before_x = r.x + r.width - pad_r;
                    } else if (before_dir == Direction.Rtl || before_is_row_rev) {
                        before_x = r.x + pad_l - before_w_px;
                    }
                } else if (!before_is_li && !style.display.is_keyword && style.display.pair.outside == .Inline && style.display.pair.inside == .Flow && node.parent != NULL_NODE) {
                    let ifc_root = node.parent;
                    let guard: usize = 0;
                    while (ifc_root != NULL_NODE && @as(usize, ifc_root) < doc.nodes.items.len && @as(usize, ifc_root) < styles.len && guard < 48) : (guard += 1) {
                        const ist = &styles[@as(usize, ifc_root)];
                        const is_ifc_transparent = ist.display.isContents() || (!ist.display.is_keyword && ist.display.pair.outside == .Inline && ist.display.pair.inside == .Flow);
                        if (!is_ifc_transparent) break;
                        const ip = doc.nodes.items[@as(usize, ifc_root)].parent;
                        if (ip == NULL_NODE) break;
                        ifc_root = ip;
                    }
                    let cur_ix: f32 = 0.0;
                    let have_ix = false;
                    if (advanceInlineScaledX(doc, styles, rects, ifc_root, node_id, r.y, fsz, before_adv_x, eff_scroll_dx, &cur_ix, &have_ix, 0)) {
                        if (have_ix) {
                            before_x = @max(before_x, cur_ix + pad_l);
                        }
                    }
                }
                if (before_is_li) {
                    before_x += paintPseudoListItemMarker(canvas, doc, node, style, r, before_x, draw_y, fsz, false, before_is_inside, style.has_before_marker_content, style.before_marker_content_buf[0..style.before_marker_content_len], style.has_before_resolved_list_item_val, style.before_resolved_list_item_val, before_color, active_clip);
                }
                computed_before_x = before_x;
                has_computed_before_x = true;
                if (before_overflow_marker && (textHasBidiSignal(before_pseudo_txt) || style.direction == Direction.Rtl)) {
                    let bitems: [128]BidiCharItem = [BidiCharItem{}; 128];
                    let bcnt: usize = 0;
                    let bti: usize = 0;
                    while (bti < before_pseudo_txt.len && bcnt < 128) {
                        const bcp = decodeUtf8Next(before_pseudo_txt, &bti);
                        bitems[bcnt] = BidiCharItem {
                            cp: bcp,
                            color: before_color,
                            font_size: fsz,
                            visible: true,
                            is_ahem: false,
                        };
                        bcnt += 1;
                    }
                    drawBidiParagraphLine(canvas, bitems[0..bcnt], style.direction == Direction.Rtl, before_x, draw_y, fsz, active_clip);
                } else {
                    canvas.drawScaledTextSteppedClipped(before_x, draw_y, before_pseudo_txt, scaled_h, before_step_x, before_color, active_clip);
                }
            } else {
                let before_x = r.x + pad_l + 1.0;
                const draw_y = r.y + pad_t + 2.0;
                if (before_is_li) {
                    before_x += paintPseudoListItemMarker(canvas, doc, node, style, r, before_x, draw_y, fsz, false, before_is_inside, style.has_before_marker_content, style.before_marker_content_buf[0..style.before_marker_content_len], style.has_before_resolved_list_item_val, style.before_resolved_list_item_val, before_color, active_clip);
                }
                canvas.drawTextClipped(before_x, draw_y, before_pseudo_txt, before_color, active_clip);
            }
        }
        let after_vis = is_self_visible;
        if (ad := style.after_display) {
            if (ad.isNone()) after_vis = false;
        }
        if (av := style.after_visibility) {
            after_vis = after_vis && (av == Visibility.Visible);
        }
        if (after_vis && r.visible && style.has_after_content && style.after_content_len > 0 && paint_style.text_color.a > 0) {
            let after_pseudo_txt = style.after_content_buf[0..style.after_content_len];
            const pad_l = style.padding_left.resolvePx(r.width, style.font_size_px, 16.0, vw, vh);
            const pad_t = style.padding_top.resolvePx(r.height, style.font_size_px, 16.0, vw, vh);
            const fsz = if (style.font_size_px > 0.0) style.font_size_px else 16.0;
            const is_ahem = (style.hasFontFamily("ahem") || style.webfont.is_ahem);
            const scaled_h = if (is_ahem) fsz else (if (fsz >= 14.0) (fsz * 0.75) else 8.0);
            const is_mono_after = !is_ahem && style.hasFontFamily("monospace");
            const after_step_x: f32 = if (is_mono_after && fsz >= 14.0) (fsz * 0.6) else 0.0;
            const after_adv_x: f32 = if (after_step_x > 0.0) after_step_x else scaled_h;
            let inline_end_x = r.x + pad_l;
            let has_inline_content = (before_vis && style.has_before_content && style.before_content_len > 0);
            let inline_ends_ws = false;
            if (is_ahem || fsz >= 14.0) {
                if (has_computed_before_x) {
                    inline_end_x = @max(inline_end_x, computed_before_x);
                } else if (!style.display.is_keyword && style.display.pair.outside == .Inline && style.display.pair.inside == .Flow && node.parent != NULL_NODE) {
                    let ifc_root = node.parent;
                    let guard: usize = 0;
                    while (ifc_root != NULL_NODE && @as(usize, ifc_root) < doc.nodes.items.len && @as(usize, ifc_root) < styles.len && guard < 48) : (guard += 1) {
                        const ist = &styles[@as(usize, ifc_root)];
                        const is_ifc_transparent = ist.display.isContents() || (!ist.display.is_keyword && ist.display.pair.outside == .Inline && ist.display.pair.inside == .Flow);
                        if (!is_ifc_transparent) break;
                        const ip = doc.nodes.items[@as(usize, ifc_root)].parent;
                        if (ip == NULL_NODE) break;
                        ifc_root = ip;
                    }
                    let pre_ix: f32 = 0.0;
                    let have_pre_ix = false;
                    if (advanceInlineScaledX(doc, styles, rects, ifc_root, node_id, r.y, fsz, after_adv_x, eff_scroll_dx, &pre_ix, &have_pre_ix, 0)) {
                        if (have_pre_ix) {
                            inline_end_x = @max(inline_end_x, pre_ix + pad_l);
                        }
                    }
                }
                if (has_inline_content) {
                    const before_txt = style.before_content_buf[0..style.before_content_len];
                    inline_end_x += @as(f32, @floatFromInt(countUtf8Cols(before_txt))) * after_adv_x;
                    const blast = before_txt[before_txt.len - 1];
                    inline_ends_ws = (blast == ' ' || blast == '\t' || blast == '\n' || blast == '\r');
                }
                let child_ix: f32 = inline_end_x;
                let have_child_ix = has_inline_content;
                * = advanceInlineScaledXWithWs(doc, styles, rects, node_id, NULL_NODE, r.y, fsz, after_adv_x, eff_scroll_dx, &child_ix, &have_child_ix, &inline_ends_ws, 0);
                if (have_child_ix) {
                    inline_end_x = @max(inline_end_x, child_ix);
                }
                if (inline_ends_ws && !style.white_space.preservesSpaces()) {
                    after_pseudo_txt = std.mem.trimStart(u8, after_pseudo_txt, " \t\r\n");
                }
            } else {
                if (has_inline_content) {
                    const before_txt = style.before_content_buf[0..style.before_content_len];
                    inline_end_x += LayoutTree.measureTextSegmentWithTabs(before_txt, style, 0.0);
                }
                let cid = node.first_child;
                while (cid != NULL_NODE && @as(usize, cid) < doc.nodes.items.len) {
                    const cnode = &doc.nodes.items[@as(usize, cid)];
                    if (cnode.node_type == NodeType.Text) {
                        const ctrimmed = std.mem.trim(u8, cnode.text_content, " \t\r\n");
                        if (ctrimmed.len > 0) {
                            has_inline_content = true;
                            const c_txt_w = LayoutTree.measureTextSegmentWithTabs(ctrimmed, style, 0.0);
                            let c_base_x = inline_end_x;
                            if (@as(usize, cid) < rects.len && rects[@as(usize, cid)].visible && rects[@as(usize, cid)].width > 0.0) {
                                c_base_x = @max(inline_end_x, rects[@as(usize, cid)].x - eff_scroll_dx);
                            }
                            inline_end_x = @max(inline_end_x, c_base_x + c_txt_w);
                        }
                    } else if (cnode.node_type == NodeType.Element && @as(usize, cid) < styles.len) {
                        const cst = &styles[@as(usize, cid)];
                        if (!cst.display.isNone() && !cst.display.is_keyword && cst.display.pair.outside == .Inline && @as(usize, cid) < rects.len) {
                            const cr = rects[@as(usize, cid)];
                            if (cr.visible) {
                                has_inline_content = true;
                                const c_elem_x = @max(inline_end_x, cr.x - eff_scroll_dx);
                                inline_end_x = @max(inline_end_x, c_elem_x + cr.width);
                            }
                        }
                    }
                    cid = cnode.next_sibling;
                }
            }
            const after_is_li = if (ad := style.after_display) ad.isListItem() else false;
            const after_is_inside = if (style.has_after_list_style_position) (style.after_list_style_position == ListStylePosition.Inside) else (style.list_style_position == ListStylePosition.Inside);
            const pad_l_a = style.padding_left.resolvePx(r.width, style.font_size_px, 16.0, vw, vh);
            const pad_t_a = style.padding_top.resolvePx(r.height, style.font_size_px, 16.0, vw, vh);
            let draw_x = if (after_is_li) (r.x + pad_l_a) else inline_end_x;
            if (is_ahem) {
                const draw_y = if (after_is_li) (r.y + @max(pad_t_a, r.height - fsz)) else (r.y + pad_t + @max(0.0, (r.height - pad_t - fsz) * 0.5));
                if (after_is_li) {
                    draw_x += paintPseudoListItemMarker(canvas, doc, node, style, r, draw_x, draw_y, fsz, true, after_is_inside, style.has_after_marker_content, style.after_marker_content_buf[0..style.after_marker_content_len], style.has_after_resolved_list_item_val, style.after_resolved_list_item_val, paint_style.text_color, active_clip);
                }
                canvas.drawAhemTextClipped(draw_x, draw_y, after_pseudo_txt, fsz, paint_style.text_color, active_clip);
            } else if (fsz >= 14.0) {
                const after_nat_lh = if (style.hasFontFamily("monospace")) (@round(fsz * 0.80) + @round(fsz * 0.20)) else (@round(fsz * (17.0 / 16.0)) + @round(fsz * (5.0 / 16.0)));
                const after_line_h = if (style.has_line_height) style.line_height_px else after_nat_lh;
                const draw_y = if (after_is_li) (r.y + @max(pad_t_a, r.height - after_line_h) + @max(0.0, (after_line_h - scaled_h) * 0.5)) else (r.y + pad_t + @max(0.0, (r.height - pad_t - scaled_h) * 0.5));
                if (after_is_li) {
                    draw_x += paintPseudoListItemMarker(canvas, doc, node, style, r, draw_x, draw_y, fsz, false, after_is_inside, style.has_after_marker_content, style.after_marker_content_buf[0..style.after_marker_content_len], style.has_after_resolved_list_item_val, style.after_resolved_list_item_val, paint_style.text_color, active_clip);
                }
                canvas.drawScaledTextSteppedClipped(draw_x, draw_y, after_pseudo_txt, scaled_h, after_step_x, paint_style.text_color, active_clip);
            } else {
                const draw_y = if (after_is_li) (r.y + @max(pad_t_a, r.height - fsz) + 2.0) else (r.y + pad_t + 2.0);
                if (after_is_li) {
                    draw_x += paintPseudoListItemMarker(canvas, doc, node, style, r, draw_x, draw_y, fsz, false, after_is_inside, style.has_after_marker_content, style.after_marker_content_buf[0..style.after_marker_content_len], style.has_after_resolved_list_item_val, style.after_resolved_list_item_val, paint_style.text_color, active_clip);
                } else {
                    draw_x += 1.0;
                }
                canvas.drawTextClipped(draw_x, draw_y, after_pseudo_txt, paint_style.text_color, active_clip);
            }
        }

        let is_contenteditable = false;
        if (ce_val := node.getAttribute("contenteditable")) {
            is_contenteditable = !std.ascii.eqlIgnoreCase(ce_val, "false");
        }
        const now_ms = getHostNowMs();
        const blink_elapsed = if (now_ms >= opts.caret_blink_epoch_ms) (now_ms - opts.caret_blink_epoch_ms) else 0;
        const caret_blink_on = ((blink_elapsed / 500) % 2) == 0;
        if (node_id == opts.focused_node && (is_form_text || is_contenteditable) && caret_blink_on) {
            const pad_l = style.padding_left.resolvePx(r.width, style.font_size_px, 16.0, vw, vh);
            const pad_t = style.padding_top.resolvePx(r.height, style.font_size_px, 16.0, vw, vh);
            const bdr_l = paint_style.border_left_width;
            const bdr_t = paint_style.border_top_width;
            const fsz = if (style.font_size_px > 0.0) style.font_size_px else 16.0;
            const lh = if (style.has_line_height && style.line_height_px > 0.0) style.line_height_px else @max(fsz * 1.2, 14.0);
            const caret_idx = @min(opts.caret_pos, display_text.len);
            let line_start: usize = 0;
            let line_idx: usize = 0;
            let ci: usize = 0;
            while (ci < caret_idx) : (ci += 1) {
                if (display_text[ci] == '\n') {
                    line_start = ci + 1;
                    line_idx += 1;
                }
            }
            const before_caret = display_text[line_start..caret_idx];
            const text_adv = LayoutTree.measureTextSegmentWithTabs(before_caret, style, 0.0);
            const caret_x = @round(r.x + bdr_l + pad_l + text_adv);
            const caret_y = @floor(r.y + bdr_t + pad_t + @as(f32, @floatFromInt(line_idx)) * lh);
            const caret_h = @max(12.0, @round(@max(fsz, lh * 0.8)));
            const caret_col = if (paint_style.has_caret_color) paint_style.caret_color else paint_style.text_color;
            if (caret_col.a > 0) {
                canvas.fillRectClipped(caret_x, caret_y, 2.0, caret_h, caret_col, active_clip);
            }
        }

        if (is_textarea) {
            return true;
        }
    return false;
}

