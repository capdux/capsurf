// src/layout/td/ifc.cp
// Multi-line vertical and horizontal Inline Formatting Context (IFC) layout and inline fragmentation.

import { ManagedVec } from "cap:col";
import * as stylo from "cap:css/stylo";
import { NodeType, NULL_NODE } from "../../dom/dom.cp";
import { NULL_BOX_ID } from "../box_builder.cp";
import {
    MoliLayoutTree,
    LayoutRect,
    InlineBoxFragmentRecord,
    TextRunFragmentRecord,
    NULL_BOX,
    NULL_DOM_NODE,
} from "../layout_model.cp";
import {
    NULL_TAFFY_NODE,
    TaffyDriverCtx,
    td_getComputedValues,
    td_isAhemForDom,
    td_vifcBoxNodeForLbox,
    td_vifcIsIbSplitAnonBox,
    td_vifcDomIsDescendantOf,
    td_vifcParentHasIbSplitAnonChild,
    td_shiftSubtreeXY,
    td_computeInlineCbRect,
} from "./ctx_measure.cp";
import { td_resolveDimValue } from "./measure_replaced.cp";
import { td_resolveOofAxisPos, td_computeRelativeOffsets } from "./project_oof.cp";

struct VertIfcLeaf {
    box_id: u32 = NULL_BOX,
    dom_node: u32 = NULL_DOM_NODE,
    style_dom: u32 = NULL_DOM_NODE,
    parent_inline_idx: i32 = -1,
    is_br: bool = false,
    is_block: bool = false,
    is_pseudo: bool = false,
    pseudo_text: []const u8 = "",
    fsz: f32 = 16.0,
    line_w: f32 = 16.0,
    has_leading_ws: bool = false,
    has_trailing_ws: bool = false,
    word_count: u32 = 0,
    first_word_h: f32 = 0.0,
    start_line: u32 = 0,
    end_line: u32 = 0,
    start_inline: f32 = 0.0,
    end_inline: f32 = 0.0,
    first_inline_end: f32 = 0.0,
    last_inline_end: f32 = 0.0,
    is_multiline: bool = false,
    placed: bool = false,
}

struct VertIfcInlineSpan {
    box_id: u32 = NULL_BOX,
    owner_dom_node: u32 = NULL_DOM_NODE,
    parent_inline_idx: i32 = -1,
    is_rel_cb: bool = false,
    has_frag: bool = false,
    first_line: u32 = 0,
    last_line: u32 = 0,
    first_frag: LayoutRect = LayoutRect{ x: 0.0, y: 0.0, width: 0.0, height: 0.0 },
    last_frag: LayoutRect = LayoutRect{ x: 0.0, y: 0.0, width: 0.0, height: 0.0 },
    min_x: f32 = 0.0,
    min_y: f32 = 0.0,
    max_r: f32 = 0.0,
    max_b: f32 = 0.0,
}

fn td_vifcIsAsciiWs(b: u8): bool {
    return b == ' ' || b == '\t' || b == '\n' || b == '\r';
}

fn td_vifcCountWordGlyphs(text: []const u8, start_pos: usize, next_pos: *usize): u32 {
    let ti = start_pos;
    let glyphs: u32 = 0;
    while (ti < text.len) {
        const wb = text[ti];
        if (td_vifcIsAsciiWs(wb)) break;
        let cp: u32 = @as(u32, wb);
        let step: usize = 1;
        if (wb >= 0x80) {
            if ((wb & 0xE0) == 0xC0 && ti + 1 < text.len && (text[ti + 1] & 0xC0) == 0x80) {
                cp = (@as(u32, wb & 0x1F) << 6) | @as(u32, text[ti + 1] & 0x3F);
                step = 2;
            } else if ((wb & 0xF0) == 0xE0 && ti + 2 < text.len && (text[ti + 1] & 0xC0) == 0x80 && (text[ti + 2] & 0xC0) == 0x80) {
                cp = (@as(u32, wb & 0x0F) << 12) | (@as(u32, text[ti + 1] & 0x3F) << 6) | @as(u32, text[ti + 2] & 0x3F);
                step = 3;
            } else if ((wb & 0xF8) == 0xF0 && ti + 3 < text.len && (text[ti + 1] & 0xC0) == 0x80 && (text[ti + 2] & 0xC0) == 0x80 && (text[ti + 3] & 0xC0) == 0x80) {
                cp = (@as(u32, wb & 0x07) << 18) | (@as(u32, text[ti + 1] & 0x3F) << 12) | (@as(u32, text[ti + 2] & 0x3F) << 6) | @as(u32, text[ti + 3] & 0x3F);
                step = 4;
            }
        }
        ti += step;
        if (cp == 0xFE0F || cp == 0xFE0E) continue;
        glyphs += 1;
    }
    next_pos.* = ti;
    return glyphs;
}

fn td_vifcUnionRect(a: LayoutRect, b: LayoutRect): LayoutRect {
    const x0 = @min(a.x, b.x);
    const y0 = @min(a.y, b.y);
    const x1 = @max(a.right(), b.right());
    const y1 = @max(a.bottom(), b.bottom());
    return LayoutRect{
        x: x0,
        y: y0,
        width: @max(0.0, x1 - x0),
        height: @max(0.0, y1 - y0),
    };
}

fn td_vifcUnionLeafIntoInline(span: *VertIfcInlineSpan, start_line: u32, end_line: u32, leaf_rect: LayoutRect, f_frag: LayoutRect, l_frag: LayoutRect) {
    if (!span.has_frag) {
        span.has_frag = true;
        span.first_line = start_line;
        span.last_line = end_line;
        span.first_frag = f_frag;
        span.last_frag = l_frag;
        span.min_x = leaf_rect.x;
        span.min_y = leaf_rect.y;
        span.max_r = leaf_rect.right();
        span.max_b = leaf_rect.bottom();
    } else {
        if (start_line < span.first_line) {
            span.first_line = start_line;
            span.first_frag = f_frag;
        } else if (start_line == span.first_line) {
            span.first_frag = td_vifcUnionRect(span.first_frag, f_frag);
        }
        if (end_line > span.last_line) {
            span.last_line = end_line;
            span.last_frag = l_frag;
        } else if (end_line == span.last_line) {
            span.last_frag = td_vifcUnionRect(span.last_frag, l_frag);
        }
        if (leaf_rect.x < span.min_x) span.min_x = leaf_rect.x;
        if (leaf_rect.y < span.min_y) span.min_y = leaf_rect.y;
        if (leaf_rect.right() > span.max_r) span.max_r = leaf_rect.right();
        if (leaf_rect.bottom() > span.max_b) span.max_b = leaf_rect.bottom();
    }
}

fn td_vifcAppendPseudoTextLeaf(
    ctx: *const TaffyDriverCtx,
    box_id: u32,
    dom_node: u32,
    style_dom: u32,
    parent_inline_idx: i32,
    txt: []const u8,
    leaves: []VertIfcLeaf,
    leaf_count: *usize,
    total_inline_h: *f32,
): bool {
    if (txt.len == 0) return true;
    let fsz: f32 = 16.0;
    let lw: f32 = 16.0;
    if (lcv := td_getComputedValues(ctx.styles, style_dom)) {
        if (std.math.isFinite(lcv.inherited_font.font_size_px) && lcv.inherited_font.font_size_px > 0.0) {
            fsz = lcv.inherited_font.font_size_px;
        }
        if (!lcv.inherited_font.line_height_is_normal && std.math.isFinite(lcv.inherited_font.line_height_px) && lcv.inherited_font.line_height_px > 0.0) {
            lw = lcv.inherited_font.line_height_px;
        } else if (!td_isAhemForDom(ctx, style_dom)) {
            lw = @round(fsz * (17.0 / 16.0)) + @round(fsz * (5.0 / 16.0));
        } else {
            lw = fsz;
        }
    }
    const has_lead = td_vifcIsAsciiWs(txt[0]);
    const has_trail = td_vifcIsAsciiWs(txt[txt.len - 1]);
    let wc: u32 = 0;
    let first_wh: f32 = 0.0;
    let ti: usize = 0;
    const glyph_adv: f32 = if (!td_isAhemForDom(ctx, style_dom) && fsz >= 14.0) (fsz * 0.75) else fsz;
    while (ti < txt.len) {
        while (ti < txt.len && td_vifcIsAsciiWs(txt[ti])) : (ti += 1) {}
        if (ti >= txt.len) break;
        let next_ti: usize = ti;
        const g = td_vifcCountWordGlyphs(txt, ti, &next_ti);
        const wh = @as(f32, @floatFromInt(g)) * glyph_adv;
        if (wc == 0) {
            first_wh = wh;
        } else {
            total_inline_h.* += glyph_adv;
        }
        total_inline_h.* += wh;
        wc += 1;
        ti = next_ti;
    }
    if (leaf_count.* >= leaves.len) return false;
    leaves[leaf_count.*] = VertIfcLeaf{
        box_id: box_id,
        dom_node: dom_node,
        style_dom: style_dom,
        parent_inline_idx: parent_inline_idx,
        is_br: false,
        is_pseudo: true,
        pseudo_text: txt,
        fsz: fsz,
        line_w: lw,
        has_leading_ws: has_lead,
        has_trailing_ws: has_trail,
        word_count: wc,
        first_word_h: first_wh,
    };
    leaf_count.* += 1;
    return true;
}

fn td_vifcCollectSubtree(
    ctx: *const TaffyDriverCtx,
    layout_tree: *const MoliLayoutTree,
    parent_lbox_id: u32,
    parent_inline_idx: i32,
    style_dom: u32,
    leaves: []VertIfcLeaf,
    leaf_count: *usize,
    inlines: []VertIfcInlineSpan,
    inline_count: *usize,
    total_inline_h: *f32,
    has_inline_el: *bool,
    allow_ib_split_blocks: bool,
    depth: u32,
): bool {
    if (depth > 32 || !layout_tree.isValidBox(parent_lbox_id)) return true;
    const parent_has_ib_split = (depth == 0 && allow_ib_split_blocks && td_vifcParentHasIbSplitAnonChild(ctx, layout_tree, parent_lbox_id));
    let cid = layout_tree.boxes.items[@as(usize, parent_lbox_id)].first_child;
    let guard: u32 = 0;
    while (layout_tree.isValidBox(cid) && guard < 4096) : (guard += 1) {
        const cbox = layout_tree.boxes.items[@as(usize, cid)];
        const next_c = cbox.next_sibling;
        if (!cbox.is_out_of_flow && !cbox.is_fixed) {
            let is_br = false;
            if (cbox.dom_node != NULL_DOM_NODE && @as(usize, cbox.dom_node) < ctx.doc.nodes.items.len) {
                is_br = ctx.doc.nodes.items[@as(usize, cbox.dom_node)].hasTag("br");
            }
            if (is_br) {
                if (leaf_count.* >= leaves.len) return false;
                leaves[leaf_count.*] = VertIfcLeaf{
                    box_id: cid,
                    dom_node: cbox.dom_node,
                    style_dom: style_dom,
                    parent_inline_idx: parent_inline_idx,
                    is_br: true,
                };
                leaf_count.* += 1;
            } else if (cbox.kind == .TextRun) {
                if (cbox.dom_node == NULL_DOM_NODE || @as(usize, cbox.dom_node) >= ctx.doc.nodes.items.len) return false;
                const txt = ctx.doc.nodes.items[@as(usize, cbox.dom_node)].text_content;
                let fsz: f32 = 16.0;
                let lw: f32 = 16.0;
                if (lcv := td_getComputedValues(ctx.styles, style_dom)) {
                    if (std.math.isFinite(lcv.inherited_font.font_size_px) && lcv.inherited_font.font_size_px > 0.0) {
                        fsz = lcv.inherited_font.font_size_px;
                    }
                    if (!lcv.inherited_font.line_height_is_normal && std.math.isFinite(lcv.inherited_font.line_height_px) && lcv.inherited_font.line_height_px > 0.0) {
                        lw = lcv.inherited_font.line_height_px;
                    } else if (!td_isAhemForDom(ctx, style_dom)) {
                        lw = @round(fsz * (17.0 / 16.0)) + @round(fsz * (5.0 / 16.0));
                    } else {
                        lw = fsz;
                    }
                }
                const has_lead = txt.len > 0 && td_vifcIsAsciiWs(txt[0]);
                const has_trail = txt.len > 0 && td_vifcIsAsciiWs(txt[txt.len - 1]);
                let wc: u32 = 0;
                let first_wh: f32 = 0.0;
                let ti: usize = 0;
                const glyph_adv: f32 = if (!td_isAhemForDom(ctx, style_dom) && fsz >= 14.0) (fsz * 0.75) else fsz;
                while (ti < txt.len) {
                    while (ti < txt.len && td_vifcIsAsciiWs(txt[ti])) : (ti += 1) {}
                    if (ti >= txt.len) break;
                    let next_ti: usize = ti;
                    const g = td_vifcCountWordGlyphs(txt, ti, &next_ti);
                    const wh = @as(f32, @floatFromInt(g)) * glyph_adv;
                    if (wc == 0) {
                        first_wh = wh;
                    } else {
                        total_inline_h.* += glyph_adv;
                    }
                    total_inline_h.* += wh;
                    wc += 1;
                    ti = next_ti;
                }
                if (leaf_count.* >= leaves.len) return false;
                leaves[leaf_count.*] = VertIfcLeaf{
                    box_id: cid,
                    dom_node: cbox.dom_node,
                    style_dom: style_dom,
                    parent_inline_idx: parent_inline_idx,
                    is_br: false,
                    fsz: fsz,
                    line_w: lw,
                    has_leading_ws: has_lead,
                    has_trailing_ws: has_trail,
                    word_count: wc,
                    first_word_h: first_wh,
                };
                leaf_count.* += 1;
            } else if (cbox.kind == .Inline) {
                if (cbox.dom_node != NULL_DOM_NODE && @as(usize, cbox.dom_node) < ctx.doc.nodes.items.len) {
                    const idn = &ctx.doc.nodes.items[@as(usize, cbox.dom_node)];
                    if (idn.node_type == NodeType.Element && (idn.hasTag("ruby") || idn.hasTag("rt") || idn.hasTag("rtc"))) {
                        return false;
                    }
                }
                has_inline_el.* = true;
                if (inline_count.* >= inlines.len) return false;
                const my_idx: i32 = @intCast(inline_count.*);
                let eff_owner_dom: u32 = cbox.dom_node;
                if (eff_owner_dom == NULL_DOM_NODE) {
                    if (ibnode := td_vifcBoxNodeForLbox(ctx, cid)) {
                        if (ibnode.owner_dom_node != NULL_NODE) {
                            eff_owner_dom = ibnode.owner_dom_node;
                        }
                    }
                }
                let is_rel = false;
                const next_style_dom = if (eff_owner_dom != NULL_DOM_NODE) eff_owner_dom else style_dom;
                if (eff_owner_dom != NULL_DOM_NODE) {
                    if (icv := td_getComputedValues(ctx.styles, eff_owner_dom)) {
                        is_rel = (icv.position.position == .Relative || icv.position.position == .Sticky);
                    }
                }
                inlines[inline_count.*] = VertIfcInlineSpan{
                    box_id: cid,
                    owner_dom_node: eff_owner_dom,
                    parent_inline_idx: parent_inline_idx,
                    is_rel_cb: is_rel,
                };
                inline_count.* += 1;
                let has_inline_before = false;
                let inline_before_txt: []const u8 = "";
                let has_inline_after = false;
                let inline_after_txt: []const u8 = "";
                if (eff_owner_dom != NULL_DOM_NODE && @as(usize, eff_owner_dom) < ctx.grid_placements.len) {
                    const igp = ctx.grid_placements[@as(usize, eff_owner_dom)];
                    if (igp.has_before_content && igp.before_content.len > 0 && igp.before_display == .Inline) {
                        has_inline_before = true;
                        inline_before_txt = igp.before_content;
                    }
                    if (igp.has_after_content && igp.after_content.len > 0 && igp.after_display == .Inline) {
                        has_inline_after = true;
                        inline_after_txt = igp.after_content;
                    }
                }
                if (has_inline_before) {
                    if (!td_vifcAppendPseudoTextLeaf(
                        ctx,
                        cid,
                        eff_owner_dom,
                        next_style_dom,
                        my_idx,
                        inline_before_txt,
                        leaves,
                        leaf_count,
                        total_inline_h,
                    )) return false;
                }
                if (!td_vifcCollectSubtree(
                    ctx,
                    layout_tree,
                    cid,
                    my_idx,
                    next_style_dom,
                    leaves,
                    leaf_count,
                    inlines,
                    inline_count,
                    total_inline_h,
                    has_inline_el,
                    false,
                    depth + 1,
                )) return false;
                if (has_inline_after) {
                    if (!td_vifcAppendPseudoTextLeaf(
                        ctx,
                        cid,
                        eff_owner_dom,
                        next_style_dom,
                        my_idx,
                        inline_after_txt,
                        leaves,
                        leaf_count,
                        total_inline_h,
                    )) return false;
                }
            } else if (cbox.kind == .Block && (parent_inline_idx >= 0 || parent_has_ib_split)) {
                if (cbnode := td_vifcBoxNodeForLbox(ctx, cid)) {
                    if (cbnode.style.display.isInlineLevel()) {
                        return false;
                    }
                }
                if (leaf_count.* >= leaves.len) return false;
                leaves[leaf_count.*] = VertIfcLeaf{
                    box_id: cid,
                    dom_node: cbox.dom_node,
                    style_dom: if (cbox.dom_node != NULL_DOM_NODE) cbox.dom_node else style_dom,
                    parent_inline_idx: parent_inline_idx,
                    is_br: false,
                    is_block: true,
                };
                leaf_count.* += 1;
            } else if (cbox.kind == .AnonymousBlock && cbox.dom_node == NULL_DOM_NODE) {
                let is_ib_anon = false;
                if (abnode := td_vifcBoxNodeForLbox(ctx, cid)) {
                    is_ib_anon = td_vifcIsIbSplitAnonBox(abnode);
                }
                if (!is_ib_anon) return false;
                if (!td_vifcCollectSubtree(
                    ctx,
                    layout_tree,
                    cid,
                    parent_inline_idx,
                    style_dom,
                    leaves,
                    leaf_count,
                    inlines,
                    inline_count,
                    total_inline_h,
                    has_inline_el,
                    false,
                    depth + 1,
                )) return false;
            } else {
                return false;
            }
        }
        if (next_c == cid) break;
        cid = next_c;
    }
    return true;
}

fn td_vifcRepositionAbsDescendants(
    ctx: *const TaffyDriverCtx,
    layout_tree: *MoliLayoutTree,
    parent_lbox_id: u32,
    cb_rect: LayoutRect,
    depth: u32,
) {
    if (depth > 32 || !layout_tree.isValidBox(parent_lbox_id)) return;
    let cid = layout_tree.boxes.items[@as(usize, parent_lbox_id)].first_child;
    let guard: u32 = 0;
    while (layout_tree.isValidBox(cid) && guard < 4096) : (guard += 1) {
        const cbox = layout_tree.boxes.items[@as(usize, cid)];
        const next_c = cbox.next_sibling;
        if (cbox.is_out_of_flow && !cbox.is_fixed && cbox.dom_node != NULL_DOM_NODE) {
            if (cv := td_getComputedValues(ctx.styles, cbox.dom_node)) {
                const top_px = td_resolveDimValue(cv.position.top, cb_rect.height);
                const right_px = td_resolveDimValue(cv.position.right, cb_rect.width);
                const bottom_px = td_resolveDimValue(cv.position.bottom, cb_rect.height);
                const left_px = td_resolveDimValue(cv.position.left, cb_rect.width);
                const has_x_inset = (left_px != null || right_px != null);
                const has_y_inset = (top_px != null || bottom_px != null);
                if (has_x_inset || has_y_inset) {
                    const old_bb = cbox.border_box;
                    let new_w = old_bb.width;
                    let new_h = old_bb.height;
                    if (cv.box.width.kind == .Auto) {
                        if (l := left_px) {
                            if (r := right_px) {
                                new_w = @max(0.0, cb_rect.width - l - r - cbox.margin.left - cbox.margin.right);
                            }
                        }
                    }
                    if (cv.box.height.kind == .Auto) {
                        if (t := top_px) {
                            if (b := bottom_px) {
                                new_h = @max(0.0, cb_rect.height - t - b - cbox.margin.top - cbox.margin.bottom);
                            }
                        }
                    }
                    const new_x = if (has_x_inset)
                        td_resolveOofAxisPos(
                            cb_rect.x,
                            cb_rect.width,
                            old_bb.x,
                            left_px,
                            right_px,
                            cv.mpb.margin_left.kind == .Auto,
                            cv.mpb.margin_right.kind == .Auto,
                            cbox.margin.left,
                            cbox.margin.right,
                            new_w,
                        )
                    else
                        old_bb.x;
                    const new_y = if (has_y_inset)
                        td_resolveOofAxisPos(
                            cb_rect.y,
                            cb_rect.height,
                            old_bb.y,
                            top_px,
                            bottom_px,
                            cv.mpb.margin_top.kind == .Auto,
                            cv.mpb.margin_bottom.kind == .Auto,
                            cbox.margin.top,
                            cbox.margin.bottom,
                            new_h,
                        )
                    else
                        old_bb.y;
                    const dw = new_w - old_bb.width;
                    const dh = new_h - old_bb.height;
                    const dx = new_x - old_bb.x;
                    const dy = new_y - old_bb.y;
                    if (@abs(dw) > 0.01 || @abs(dh) > 0.01) {
                        let mb = *layout_tree.boxes.items[@as(usize, cid)];
                        mb.border_box.width = @max(0.0, mb.border_box.width + dw);
                        mb.border_box.height = @max(0.0, mb.border_box.height + dh);
                        mb.padding_box.width = @max(0.0, mb.padding_box.width + dw);
                        mb.padding_box.height = @max(0.0, mb.padding_box.height + dh);
                        mb.content_box.width = @max(0.0, mb.content_box.width + dw);
                        mb.content_box.height = @max(0.0, mb.content_box.height + dh);
                    }
                    if (@abs(dx) > 0.01 || @abs(dy) > 0.01) {
                        td_shiftSubtreeXY(layout_tree, cid, dx, dy, 0);
                    }
                }
            }
        } else if (!cbox.is_out_of_flow && !cbox.is_fixed && cbox.kind == .Inline) {
            let child_establishes_cb = false;
            if (cbox.dom_node != NULL_DOM_NODE) {
                if (icv := td_getComputedValues(ctx.styles, cbox.dom_node)) {
                    child_establishes_cb = (icv.position.position == .Relative || icv.position.position == .Sticky);
                }
            }
            if (!child_establishes_cb) {
                td_vifcRepositionAbsDescendants(ctx, layout_tree, cid, cb_rect, depth + 1);
            }
        }
        if (next_c == cid) break;
        cid = next_c;
    }
}

/// Step 4a1: Flows multi-line vertical IFC block containers containing nested `display: inline`
/// elements across vertical lines (preserving cross-span unbreakable words and RTL line alignment)
/// and recomputes CSS Position 3 §2.1 fragmented inline containing blocks for abspos descendants.
pub fn td_layoutVerticalMultiLineIfc(ctx: *const TaffyDriverCtx, layout_tree: *MoliLayoutTree) {
    const n_boxes = layout_tree.boxes.items.len;
    let bi: usize = 1;
    while (bi < n_boxes) : (bi += 1) {
        const b_lbox = layout_tree.boxes.items[bi];
        if (b_lbox.kind == .Inline || b_lbox.kind == .TextRun || b_lbox.kind == .Replaced) continue;
        if (b_lbox.dom_node == NULL_DOM_NODE) continue;
        const bcv = td_getComputedValues(ctx.styles, b_lbox.dom_node) ?? continue;
        if (bcv.box.display == .Flex || bcv.box.display == .InlineFlex || bcv.box.display == .Grid || bcv.box.display == .InlineGrid) continue;
        const wm = bcv.inherited_box.writing_mode;
        if (wm != .VerticalLr && wm != .VerticalRl) continue;
        const ws = bcv.inherited_text.white_space;
        if (ws == .NoWrap || ws == .Pre) continue;

        const b_cb = b_lbox.content_box;
        if (b_cb.height <= 0.0 || b_cb.width <= 0.0) continue;

        let is_multicol_v = false;
        let mcol_count_v: u32 = 1;
        let mcol_gap_v: f32 = 0.0;
        if (@as(usize, b_lbox.dom_node) < ctx.grid_placements.len) {
            const gp_v = ctx.grid_placements[@as(usize, b_lbox.dom_node)];
            if (gp_v.multicol_count >= 2) {
                is_multicol_v = true;
                mcol_count_v = gp_v.multicol_count;
                mcol_gap_v = @max(0.0, gp_v.multicol_gap_px);
            }
        }
        const col_inline_v: f32 = if (is_multicol_v)
            @max(0.0, (b_cb.height - @as(f32, @floatFromInt(mcol_count_v - 1)) * mcol_gap_v) / @as(f32, @floatFromInt(mcol_count_v)))
        else
            b_cb.height;
        const col_stride_v: f32 = col_inline_v + mcol_gap_v;

        let leaves: [256]VertIfcLeaf = undefined;
        let leaf_count: usize = 0;
        let inlines: [64]VertIfcInlineSpan = undefined;
        let inline_count: usize = 0;
        let total_inline_h: f32 = 0.0;
        let has_inline_el: bool = false;
        if (!td_vifcCollectSubtree(
            ctx,
            layout_tree,
            @intCast(bi),
            -1,
            b_lbox.dom_node,
            leaves[0..256],
            &leaf_count,
            inlines[0..64],
            &inline_count,
            &total_inline_h,
            &has_inline_el,
            is_multicol_v,
            0,
        )) continue;

        let has_br_leaf = false;
        let bri: usize = 0;
        while (bri < leaf_count) : (bri += 1) {
            if (leaves[bri].is_br || leaves[bri].is_block) {
                has_br_leaf = true;
                break;
            }
        }
        let eff_wrap_inline_v: f32 = col_inline_v;
        if (!is_multicol_v && bcv.box.height.kind == .Auto && bcv.box.max_height.kind == .Auto) {
            let anc_cap: f32 = ctx.viewport_h;
            let anc_bi = b_lbox.parent;
            let anc_guard: u32 = 0;
            while (anc_bi != NULL_BOX && layout_tree.isValidBox(anc_bi) && anc_guard < 32) : (anc_guard += 1) {
                const a_box = layout_tree.boxes.items[@as(usize, anc_bi)];
                if (a_box.dom_node != NULL_DOM_NODE) {
                    if (acv := td_getComputedValues(ctx.styles, a_box.dom_node)) {
                        if (acv.box.height.kind != .Auto || acv.box.max_height.kind != .Auto) {
                            if (a_box.content_box.height > 0.0) {
                                anc_cap = a_box.content_box.height;
                                break;
                            }
                        }
                    }
                }
                const next_anc = a_box.parent;
                if (next_anc == anc_bi) break;
                anc_bi = next_anc;
            }
            if (anc_cap > eff_wrap_inline_v) eff_wrap_inline_v = anc_cap;
        }
        if (!has_inline_el || leaf_count == 0 || (!has_br_leaf && total_inline_h <= eff_wrap_inline_v + 0.5)) continue;

        const avail_inline = col_inline_v;
        const is_vrl = (wm == .VerticalRl);
        const block_is_rtl = (bcv.inherited_box.direction == .Rtl);
        const block_ta = bcv.inherited_text.text_align;
        let base_lw: f32 = if (std.math.isFinite(bcv.inherited_font.font_size_px) && bcv.inherited_font.font_size_px > 0.0)
            bcv.inherited_font.font_size_px
        else
            16.0;
        if (!bcv.inherited_font.line_height_is_normal && std.math.isFinite(bcv.inherited_font.line_height_px) && bcv.inherited_font.line_height_px > 0.0) {
            base_lw = bcv.inherited_font.line_height_px;
        }
        let lines_per_col_v: u32 = 0;
        if (is_multicol_v && b_cb.width > 0.0 && base_lw > 0.0) {
            const raw_lpc_v = @floor((b_cb.width + 0.5) / base_lw);
            lines_per_col_v = if (raw_lpc_v >= 1.0) @as(u32, @intFromFloat(raw_lpc_v)) else 1;
        }

        let line_idx: u32 = 0;
        let cur_inline: f32 = 0.0;
        let pending_space: bool = false;
        let line_used: [64]f32 = [0.0; 64];

        let li: usize = 0;
        while (li < leaf_count) : (li += 1) {
            if (leaves[li].is_br) {
                if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                    line_used[@as(usize, line_idx)] = cur_inline;
                }
                line_idx += 1;
                cur_inline = 0.0;
                pending_space = false;
                continue;
            }
            if (leaves[li].is_block) {
                if (cur_inline > 0.0) {
                    if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                        line_used[@as(usize, line_idx)] = cur_inline;
                    }
                    line_idx += 1;
                    cur_inline = 0.0;
                }
                pending_space = false;
                const blk_bb = layout_tree.boxes.items[@as(usize, leaves[li].box_id)].border_box;
                const blk_w = @max(0.0, blk_bb.width);
                const blk_h = @max(0.0, blk_bb.height);
                const start_l = line_idx;
                if (blk_w > 0.0 && base_lw > 0.0) {
                    const blk_lines_f = @ceil((blk_w - 0.5) / base_lw);
                    const blk_lines: u32 = if (blk_lines_f >= 1.0) @as(u32, @intFromFloat(blk_lines_f)) else 1;
                    leaves[li].start_line = start_l;
                    leaves[li].end_line = start_l + blk_lines - 1;
                    leaves[li].start_inline = 0.0;
                    leaves[li].end_inline = blk_h;
                    leaves[li].first_inline_end = blk_h;
                    leaves[li].last_inline_end = blk_h;
                    leaves[li].line_w = if (blk_lines == 1) blk_w else base_lw;
                    leaves[li].is_multiline = (blk_lines > 1);
                    leaves[li].placed = true;
                    if (start_l < 64 && blk_h > line_used[@as(usize, start_l)]) {
                        line_used[@as(usize, start_l)] = blk_h;
                    }
                    line_idx += blk_lines;
                } else {
                    leaves[li].start_line = start_l;
                    leaves[li].end_line = start_l;
                    leaves[li].start_inline = 0.0;
                    leaves[li].end_inline = blk_h;
                    leaves[li].first_inline_end = blk_h;
                    leaves[li].last_inline_end = blk_h;
                    leaves[li].line_w = base_lw;
                    leaves[li].is_multiline = false;
                    leaves[li].placed = true;
                }
                cur_inline = 0.0;
                continue;
            }
            const txt = if (leaves[li].is_pseudo) leaves[li].pseudo_text else ctx.doc.nodes.items[@as(usize, leaves[li].dom_node)].text_content;
            if (leaves[li].word_count == 0) {
                if (txt.len > 0 && cur_inline > 0.0) {
                    pending_space = true;
                }
                continue;
            }
            const fsz = leaves[li].fsz;
            if (leaves[li].word_count == 1) {
                let sp_h: f32 = if (cur_inline > 0.0 && (pending_space || leaves[li].has_leading_ws)) fsz else 0.0;
                let atomic_h: f32 = leaves[li].first_word_h;
                if (!leaves[li].has_trailing_ws) {
                    let lk: usize = li + 1;
                    while (lk < leaf_count) : (lk += 1) {
                        if (leaves[lk].is_br || leaves[lk].is_block) break;
                        if (leaves[lk].word_count == 0) {
                            const ltxt = if (leaves[lk].is_pseudo) leaves[lk].pseudo_text else ctx.doc.nodes.items[@as(usize, leaves[lk].dom_node)].text_content;
                            if (ltxt.len > 0) break;
                            continue;
                        }
                        if (leaves[lk].has_leading_ws) break;
                        atomic_h += leaves[lk].first_word_h;
                        if (leaves[lk].word_count > 1 || leaves[lk].has_trailing_ws) break;
                    }
                }
                if (cur_inline > 0.0 && cur_inline + sp_h + atomic_h > avail_inline + 0.5) {
                    if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                        line_used[@as(usize, line_idx)] = cur_inline;
                    }
                    line_idx += 1;
                    cur_inline = 0.0;
                    sp_h = 0.0;
                }
                const s_in = cur_inline + sp_h;
                const e_in = s_in + leaves[li].first_word_h;
                leaves[li].start_line = line_idx;
                leaves[li].end_line = line_idx;
                leaves[li].start_inline = s_in;
                leaves[li].end_inline = e_in;
                leaves[li].first_inline_end = e_in;
                leaves[li].last_inline_end = e_in;
                leaves[li].is_multiline = false;
                leaves[li].placed = true;
                cur_inline = e_in;
                if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                    line_used[@as(usize, line_idx)] = cur_inline;
                }
                pending_space = leaves[li].has_trailing_ws;
            } else {
                let sp_h: f32 = if (cur_inline > 0.0 && (pending_space || leaves[li].has_leading_ws)) fsz else 0.0;
                if (cur_inline > 0.0 && cur_inline + sp_h + leaves[li].first_word_h > avail_inline + 0.5) {
                    if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                        line_used[@as(usize, line_idx)] = cur_inline;
                    }
                    line_idx += 1;
                    cur_inline = 0.0;
                    sp_h = 0.0;
                }
                const start_l = line_idx;
                const start_in = cur_inline + sp_h;
                let first_in_end: f32 = start_in;
                let wi: u32 = 0;
                let ti: usize = 0;
                while (ti < txt.len) {
                    while (ti < txt.len && td_vifcIsAsciiWs(txt[ti])) : (ti += 1) {}
                    if (ti >= txt.len) break;
                    let next_ti: usize = ti;
                    const g = td_vifcCountWordGlyphs(txt, ti, &next_ti);
                    const wh = @as(f32, @floatFromInt(g)) * fsz;
                    let w_sp: f32 = if (wi == 0) sp_h else if (cur_inline > 0.0) fsz else 0.0;
                    if (cur_inline > 0.0 && cur_inline + w_sp + wh > avail_inline + 0.5) {
                        if (line_idx == start_l) {
                            first_in_end = cur_inline;
                        }
                        if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                            line_used[@as(usize, line_idx)] = cur_inline;
                        }
                        line_idx += 1;
                        cur_inline = 0.0;
                        w_sp = 0.0;
                    }
                    cur_inline += w_sp + wh;
                    if (line_idx == start_l) {
                        first_in_end = cur_inline;
                    }
                    wi += 1;
                    ti = next_ti;
                }
                if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                    line_used[@as(usize, line_idx)] = cur_inline;
                }
                leaves[li].start_line = start_l;
                leaves[li].end_line = line_idx;
                leaves[li].start_inline = start_in;
                leaves[li].end_inline = cur_inline;
                leaves[li].first_inline_end = first_in_end;
                leaves[li].last_inline_end = cur_inline;
                leaves[li].is_multiline = (line_idx > start_l);
                leaves[li].placed = true;
                pending_space = leaves[li].has_trailing_ws;
            }
        }

        const total_lines: u32 = if (leaf_count > 0 && leaves[leaf_count - 1].is_block && line_idx > 0 && cur_inline == 0.0) line_idx else (line_idx + 1);
        let eff_cw: f32 = b_cb.width;
        if (bcv.box.width.kind == .Auto) {
            if (!is_multicol_v) {
                const new_cw = @as(f32, @floatFromInt(total_lines)) * base_lw;
                const dw = new_cw - b_cb.width;
                if (@abs(dw) > 0.5 && new_cw > 0.0) {
                    let mb = *layout_tree.boxes.items[bi];
                    mb.border_box.width = @max(0.0, mb.border_box.width + dw);
                    mb.padding_box.width = @max(0.0, mb.padding_box.width + dw);
                    mb.content_box.width = @max(0.0, mb.content_box.width + dw);
                    eff_cw = new_cw;
                    const p_id = mb.parent;
                    if (layout_tree.isValidBox(p_id)) {
                        const my_y = mb.border_box.y;
                        const my_b = mb.border_box.bottom();
                        let sib = mb.next_sibling;
                        let sguard: u32 = 0;
                        while (layout_tree.isValidBox(sib) && sguard < 512) : (sguard += 1) {
                            const sbox = layout_tree.boxes.items[@as(usize, sib)];
                            const next_s = sbox.next_sibling;
                            if (!sbox.is_out_of_flow && sbox.border_box.y < my_b - 0.5 && sbox.border_box.bottom() > my_y + 0.5) {
                                td_shiftSubtreeXY(layout_tree, sib, dw, 0.0, 0);
                            }
                            sib = next_s;
                        }
                    }
                }
            }
        }

        const mirror_rtl = td_ifcShouldMirrorRtl(ctx, bcv, leaves[0..leaf_count], leaf_count);
        const align_bottom = if (block_is_rtl)
            (!mirror_rtl && (block_ta == .Start || block_ta == .Right || block_ta == .Justify))
        else
            (block_ta == .Right || block_ta == .End);
        const align_center = (block_ta == .Center);
        li = 0;
        while (li < leaf_count) : (li += 1) {
            if (!leaves[li].placed) continue;
            const lf = leaves[li];
            const lw = if (lf.line_w > 0.0) lf.line_w else base_lw;
            const start_c_idx: u32 = if (is_multicol_v && lines_per_col_v > 0) (lf.start_line / lines_per_col_v) else 0;
            const start_r_idx: u32 = if (is_multicol_v && lines_per_col_v > 0) (lf.start_line % lines_per_col_v) else lf.start_line;
            const end_c_idx: u32 = if (is_multicol_v && lines_per_col_v > 0) (lf.end_line / lines_per_col_v) else 0;
            const end_r_idx: u32 = if (is_multicol_v && lines_per_col_v > 0) (lf.end_line % lines_per_col_v) else lf.end_line;
            const start_col_y: f32 = b_cb.y + @as(f32, @floatFromInt(start_c_idx)) * col_stride_v;
            const end_col_y: f32 = b_cb.y + @as(f32, @floatFromInt(end_c_idx)) * col_stride_v;
            const start_lx = if (is_vrl)
                (b_cb.x + eff_cw - @as(f32, @floatFromInt(start_r_idx + 1)) * lw)
            else
                (b_cb.x + @as(f32, @floatFromInt(start_r_idx)) * lw);
            const end_lx = if (is_vrl)
                (b_cb.x + eff_cw - @as(f32, @floatFromInt(end_r_idx + 1)) * lw)
            else
                (b_cb.x + @as(f32, @floatFromInt(end_r_idx)) * lw);

            let leaf_rect = LayoutRect{ x: start_lx, y: start_col_y, width: lw, height: 0.0 };
            let f_frag = leaf_rect;
            let l_frag = leaf_rect;

            if (lf.is_block) {
                const cur_bb = layout_tree.boxes.items[@as(usize, lf.box_id)].border_box;
                const blk_w = @max(0.0, cur_bb.width);
                const blk_h = @max(0.0, cur_bb.height);
                const blk_x = if (is_vrl)
                    (b_cb.x + eff_cw - @as(f32, @floatFromInt(start_r_idx)) * base_lw - blk_w)
                else
                    (b_cb.x + @as(f32, @floatFromInt(start_r_idx)) * base_lw);
                const blk_y = if (block_is_rtl) (start_col_y + avail_inline - blk_h) else start_col_y;
                if (blk_w > 0.0 || blk_h > 0.0) {
                    const dx = blk_x - cur_bb.x;
                    const dy = blk_y - cur_bb.y;
                    if (@abs(dx) > 0.01 || @abs(dy) > 0.01) {
                        td_shiftSubtreeXY(layout_tree, lf.box_id, dx, dy, 0);
                    }
                }
                leaf_rect = LayoutRect{
                    x: blk_x,
                    y: blk_y,
                    width: blk_w,
                    height: blk_h,
                    visible: cur_bb.visible,
                };
                if (!lf.is_multiline) {
                    f_frag = leaf_rect;
                    l_frag = leaf_rect;
                } else {
                    f_frag = LayoutRect{ x: start_lx, y: blk_y, width: base_lw, height: blk_h, visible: cur_bb.visible };
                    l_frag = LayoutRect{ x: end_lx, y: if (block_is_rtl) (end_col_y + avail_inline - blk_h) else end_col_y, width: base_lw, height: blk_h, visible: cur_bb.visible };
                }
            } else if (!lf.is_multiline) {
                const used_l = if (lf.start_line < 64) line_used[@as(usize, lf.start_line)] else avail_inline;
                const seg_h = @max(0.0, lf.end_inline - lf.start_inline);
                const ly: f32 = if (mirror_rtl)
                    (start_col_y + avail_inline - lf.end_inline)
                else if (align_center)
                    (start_col_y + lf.start_inline + @max(0.0, avail_inline - used_l) * 0.5)
                else if (align_bottom)
                    (start_col_y + lf.start_inline + @max(0.0, avail_inline - used_l))
                else
                    (start_col_y + lf.start_inline);
                leaf_rect = LayoutRect{
                    x: start_lx,
                    y: ly,
                    width: lw,
                    height: seg_h,
                };
                f_frag = leaf_rect;
                l_frag = leaf_rect;
            } else {
                const fh = @max(0.0, lf.first_inline_end - lf.start_inline);
                const lh_frag = @max(0.0, lf.last_inline_end);
                const f_used = if (lf.start_line < 64) line_used[@as(usize, lf.start_line)] else avail_inline;
                const l_used = if (lf.end_line < 64) line_used[@as(usize, lf.end_line)] else avail_inline;
                const f_shift = if (mirror_rtl) 0.0 else if (align_center) (@max(0.0, avail_inline - f_used) * 0.5) else if (align_bottom) @max(0.0, avail_inline - f_used) else 0.0;
                const l_shift = if (mirror_rtl) 0.0 else if (align_center) (@max(0.0, avail_inline - l_used) * 0.5) else if (align_bottom) @max(0.0, avail_inline - l_used) else 0.0;
                f_frag = LayoutRect{
                    x: start_lx,
                    y: if (mirror_rtl) (start_col_y + avail_inline - lf.first_inline_end) else (start_col_y + lf.start_inline + f_shift),
                    width: lw,
                    height: fh,
                };
                l_frag = LayoutRect{
                    x: end_lx,
                    y: if (mirror_rtl) (end_col_y + avail_inline - lf.last_inline_end) else (end_col_y + l_shift),
                    width: lw,
                    height: lh_frag,
                };
                if (start_c_idx == end_c_idx) {
                    const span_lines = @as(f32, @floatFromInt(lf.end_line - lf.start_line + 1));
                    leaf_rect = LayoutRect{
                        x: if (is_vrl) end_lx else start_lx,
                        y: start_col_y,
                        width: span_lines * lw,
                        height: avail_inline,
                    };
                } else {
                    leaf_rect = LayoutRect{
                        x: b_cb.x,
                        y: start_col_y,
                        width: eff_cw,
                        height: @max(0.0, (end_col_y + avail_inline) - start_col_y),
                    };
                }
            }

            let leaf_rel_dx: f32 = 0.0;
            let leaf_rel_dy: f32 = 0.0;
            if (!lf.is_block) {
                let rel_anc = lf.parent_inline_idx;
                let rel_guard: u32 = 0;
                while (rel_anc >= 0 && @as(usize, @intCast(rel_anc)) < inline_count && rel_guard < 64) : (rel_guard += 1) {
                    const rai: usize = @intCast(rel_anc);
                    const rdom = inlines[rai].owner_dom_node;
                    if (rdom != NULL_DOM_NODE) {
                        if (acv := td_getComputedValues(ctx.styles, rdom)) {
                            if (acv.position.position == .Relative) {
                                const rel = td_computeRelativeOffsets(acv, b_cb.width, b_cb.height);
                                leaf_rel_dx += rel.dx;
                                leaf_rel_dy += rel.dy;
                            }
                        }
                    }
                    rel_anc = inlines[rai].parent_inline_idx;
                }
                if (leaf_rel_dx != 0.0 || leaf_rel_dy != 0.0) {
                    leaf_rect.x += leaf_rel_dx;
                    leaf_rect.y += leaf_rel_dy;
                    f_frag.x += leaf_rel_dx;
                    f_frag.y += leaf_rel_dy;
                    l_frag.x += leaf_rel_dx;
                    l_frag.y += leaf_rel_dy;
                }
            }

            if (!lf.is_block && !lf.is_pseudo) {
                let lb = *layout_tree.boxes.items[@as(usize, lf.box_id)];
                leaf_rect.visible = lb.border_box.visible;
                lb.border_box = leaf_rect;
                lb.padding_box = leaf_rect;
                lb.content_box = leaf_rect;
            }

            let anc_idx = lf.parent_inline_idx;
            let aguard: u32 = 0;
            while (anc_idx >= 0 && @as(usize, @intCast(anc_idx)) < inline_count && aguard < 64) : (aguard += 1) {
                const ai: usize = @intCast(anc_idx);
                if (!inlines[ai].has_frag) {
                    inlines[ai].has_frag = true;
                    inlines[ai].first_line = lf.start_line;
                    inlines[ai].last_line = lf.end_line;
                    inlines[ai].first_frag = f_frag;
                    inlines[ai].last_frag = l_frag;
                    inlines[ai].min_x = leaf_rect.x;
                    inlines[ai].min_y = leaf_rect.y;
                    inlines[ai].max_r = leaf_rect.right();
                    inlines[ai].max_b = leaf_rect.bottom();
                } else {
                    if (lf.start_line < inlines[ai].first_line) {
                        inlines[ai].first_line = lf.start_line;
                        inlines[ai].first_frag = f_frag;
                    } else if (lf.start_line == inlines[ai].first_line) {
                        inlines[ai].first_frag = td_vifcUnionRect(inlines[ai].first_frag, f_frag);
                    }
                    if (lf.end_line > inlines[ai].last_line) {
                        inlines[ai].last_line = lf.end_line;
                        inlines[ai].last_frag = l_frag;
                    } else if (lf.end_line == inlines[ai].last_line) {
                        inlines[ai].last_frag = td_vifcUnionRect(inlines[ai].last_frag, l_frag);
                    }
                    if (leaf_rect.x < inlines[ai].min_x) inlines[ai].min_x = leaf_rect.x;
                    if (leaf_rect.y < inlines[ai].min_y) inlines[ai].min_y = leaf_rect.y;
                    if (leaf_rect.right() > inlines[ai].max_r) inlines[ai].max_r = leaf_rect.right();
                    if (leaf_rect.bottom() > inlines[ai].max_b) inlines[ai].max_b = leaf_rect.bottom();
                }
                anc_idx = inlines[ai].parent_inline_idx;
            }
            if (is_multicol_v && lf.parent_inline_idx < 0 && lf.dom_node != NULL_DOM_NODE) {
                let oi: usize = 0;
                while (oi < inline_count) : (oi += 1) {
                    if (inlines[oi].is_rel_cb && inlines[oi].owner_dom_node != NULL_DOM_NODE && td_vifcDomIsDescendantOf(ctx.doc, lf.dom_node, inlines[oi].owner_dom_node)) {
                        td_vifcUnionLeafIntoInline(&inlines[oi], lf.start_line, lf.end_line, leaf_rect, f_frag, l_frag);
                    }
                }
            }
        }

        let ii: usize = 0;
        while (ii < inline_count) : (ii += 1) {
            if (!inlines[ii].has_frag) continue;
            const span = inlines[ii];
            const ib_rect = LayoutRect{
                x: span.min_x,
                y: span.min_y,
                width: @max(0.0, span.max_r - span.min_x),
                height: @max(0.0, span.max_b - span.min_y),
                visible: layout_tree.boxes.items[@as(usize, span.box_id)].border_box.visible,
            };
            {
                let ib = *layout_tree.boxes.items[@as(usize, span.box_id)];
                ib.border_box = ib_rect;
                ib.padding_box = ib_rect;
                ib.content_box = ib_rect;
            }
            if (span.is_rel_cb) {
                const inl_pad = layout_tree.boxes.items[@as(usize, span.box_id)].padding;
                let merged_first_line = span.first_line;
                let merged_last_line = span.last_line;
                let f_frag_cb = span.first_frag;
                let l_frag_cb = span.last_frag;
                if (span.owner_dom_node != NULL_DOM_NODE) {
                    let oj: usize = 0;
                    while (oj < inline_count) : (oj += 1) {
                        if (oj == ii || !inlines[oj].has_frag) continue;
                        if (inlines[oj].owner_dom_node != span.owner_dom_node) continue;
                        if (inlines[oj].first_line < merged_first_line) {
                            merged_first_line = inlines[oj].first_line;
                            f_frag_cb = inlines[oj].first_frag;
                        } else if (inlines[oj].first_line == merged_first_line) {
                            f_frag_cb = td_vifcUnionRect(f_frag_cb, inlines[oj].first_frag);
                        }
                        if (inlines[oj].last_line > merged_last_line) {
                            merged_last_line = inlines[oj].last_line;
                            l_frag_cb = inlines[oj].last_frag;
                        } else if (inlines[oj].last_line == merged_last_line) {
                            l_frag_cb = td_vifcUnionRect(l_frag_cb, inlines[oj].last_frag);
                        }
                    }
                }
                if (is_multicol_v && lines_per_col_v > 0) {
                    const f_c_idx: u32 = merged_first_line / lines_per_col_v;
                    const l_c_idx: u32 = merged_last_line / lines_per_col_v;
                    f_frag_cb.y -= @as(f32, @floatFromInt(f_c_idx)) * col_stride_v;
                    l_frag_cb.y -= @as(f32, @floatFromInt(l_c_idx)) * col_stride_v;
                    if (is_vrl) {
                        f_frag_cb.x = b_cb.x + eff_cw - @as(f32, @floatFromInt(merged_first_line + 1)) * base_lw;
                        l_frag_cb.x = b_cb.x + eff_cw - @as(f32, @floatFromInt(merged_last_line + 1)) * base_lw;
                    } else {
                        f_frag_cb.x = b_cb.x + @as(f32, @floatFromInt(merged_first_line)) * base_lw;
                        l_frag_cb.x = b_cb.x + @as(f32, @floatFromInt(merged_last_line)) * base_lw;
                    }
                }
                const cb_rect = td_computeInlineCbRect(
                    f_frag_cb,
                    l_frag_cb,
                    inl_pad.left,
                    inl_pad.right,
                    inl_pad.top,
                    inl_pad.bottom,
                    block_is_rtl,
                    true,
                );
                td_vifcRepositionAbsDescendants(ctx, layout_tree, span.box_id, cb_rect, 0);
            }
        }
    }
}

fn td_ifcShouldMirrorRtl(ctx: *const TaffyDriverCtx, bcv: *const stylo.ComputedValues, leaves: []const VertIfcLeaf, leaf_count: usize): bool {
    if (bcv.inherited_box.direction != .Rtl) return false;
    if (bcv.text_extra.unicode_bidi == .BidiOverride || bcv.text_extra.unicode_bidi == .IsolateOverride) return true;
    let li: usize = 0;
    while (li < leaf_count) : (li += 1) {
        if (leaves[li].is_br || leaves[li].is_block || leaves[li].dom_node == NULL_DOM_NODE) continue;
        if (!leaves[li].is_pseudo && @as(usize, leaves[li].dom_node) >= ctx.doc.nodes.items.len) continue;
        const txt = if (leaves[li].is_pseudo) leaves[li].pseudo_text else ctx.doc.nodes.items[@as(usize, leaves[li].dom_node)].text_content;
        for (ch of txt) {
            if (ch >= 0x80) return true;
        }
    }
    return false;
}

fn td_hifcSeedInlineStartFrag(
    inlines: []VertIfcInlineSpan,
    inline_count: usize,
    parent_inline_idx: i32,
    line_idx: u32,
    frag_rect: LayoutRect,
) {
    let anc_idx = parent_inline_idx;
    let aguard: u32 = 0;
    while (anc_idx >= 0 && @as(usize, @intCast(anc_idx)) < inline_count && aguard < 64) : (aguard += 1) {
        const ai: usize = @intCast(anc_idx);
        // Only seed an inline start fragment on the preceding line for `position: relative/sticky`
        // containing blocks (CSS Position 3 §2.1); seeding static inlines pulls their `border_box.y`
        // up onto the previous line and misplaces wrapped `::before`/`::after` pseudo-elements.
        if (inlines[ai].is_rel_cb && !inlines[ai].has_frag) {
            inlines[ai].has_frag = true;
            inlines[ai].first_line = line_idx;
            inlines[ai].last_line = line_idx;
            inlines[ai].first_frag = frag_rect;
            inlines[ai].last_frag = frag_rect;
            inlines[ai].min_x = frag_rect.x;
            inlines[ai].min_y = frag_rect.y;
            inlines[ai].max_r = frag_rect.right();
            inlines[ai].max_b = frag_rect.bottom();
        }
        anc_idx = inlines[ai].parent_inline_idx;
    }
}

enum HifcTokKind {
    EnterInline,
    LeaveInline,
    Text,
    ListMarker,
    AtomicInline,
    Br,
}

struct HifcInlineInfo {
    box_id: u32 = NULL_BOX,
    owner_dom_node: u32 = NULL_DOM_NODE,
    parent_inline_idx: i32 = -1,
    bl: f32 = 0.0,
    br: f32 = 0.0,
    bt: f32 = 0.0,
    bb: f32 = 0.0,
    pl: f32 = 0.0,
    pr: f32 = 0.0,
    pt: f32 = 0.0,
    pb: f32 = 0.0,
    ml: f32 = 0.0,
    mr: f32 = 0.0,
    content_h: f32 = 16.0,
    ib_open_left: bool = false,
    ib_open_right: bool = false,
    is_ib_empty_tail: bool = false,
    is_inline_list_item: bool = false,
    has_visible_border: bool = false,
    child_tok_count: u32 = 0,
    has_bbox: bool = false,
    bbox: LayoutRect = LayoutRect{},
}

struct HifcToken {
    kind: HifcTokKind = .Text,
    inline_idx: u32 = 0,
    box_id: u32 = NULL_BOX,
    dom_node: u32 = NULL_DOM_NODE,
    marker_owner_dom: u32 = NULL_DOM_NODE,
    style_dom: u32 = NULL_DOM_NODE,
    fsz: f32 = 16.0,
    lh: f32 = 16.0,
    glyph_adv: f32 = 12.0,
    width: f32 = 0.0,
    height: f32 = 0.0,
    margin_left: f32 = 0.0,
    margin_top: f32 = 0.0,
    has_leading_ws: bool = false,
    has_trailing_ws: bool = false,
    word_count: u32 = 0,
    first_word_w: f32 = 0.0,
}

struct HifcActiveInline {
    inline_idx: u32 = 0,
    frag_start_x: f32 = 0.0,
    open_advance: f32 = 0.0,
    has_left_edge: bool = true,
    has_content: bool = false,
    opened_after_pending_space: bool = false,
}

struct HifcFragCollectFlags {
    has_inline_el: bool = false,
    has_inline_list_item: bool = false,
    has_ib_split_bordered_inline: bool = false,
    has_atomic_in_bordered_inline: bool = false,
    has_bordered_inline: bool = false,
    has_br: bool = false,
    total_inline_w: f32 = 0.0,
}

fn td_hifcGlyphAdvance(ctx: *const TaffyDriverCtx, style_dom: u32, fsz: f32): f32 {
    if (td_isAhemForDom(ctx, style_dom)) return fsz;
    if (style_dom != NULL_DOM_NODE && @as(usize, style_dom) < ctx.grid_placements.len) {
        if (ctx.grid_placements[@as(usize, style_dom)].is_monospace && fsz >= 14.0) {
            return fsz * 0.6;
        }
    }
    if (fsz >= 14.0) return fsz * 0.75;
    return fsz;
}

fn td_hifcResolveLineHeight(ctx: *const TaffyDriverCtx, style_dom: u32, fsz: f32): f32 {
    if (lcv := td_getComputedValues(ctx.styles, style_dom)) {
        if (!lcv.inherited_font.line_height_is_normal && std.math.isFinite(lcv.inherited_font.line_height_px) && lcv.inherited_font.line_height_px > 0.0) {
            return lcv.inherited_font.line_height_px;
        }
    }
    if (td_isAhemForDom(ctx, style_dom)) return fsz;
    if (style_dom != NULL_DOM_NODE && @as(usize, style_dom) < ctx.grid_placements.len) {
        if (ctx.grid_placements[@as(usize, style_dom)].is_monospace) {
            return @round(fsz * 0.80) + @round(fsz * 0.20);
        }
    }
    return @round(fsz * (17.0 / 16.0)) + @round(fsz * (5.0 / 16.0));
}

fn td_hifcCollectFragSubtree(
    ctx: *const TaffyDriverCtx,
    layout_tree: *const MoliLayoutTree,
    parent_lbox_id: u32,
    parent_inline_idx: i32,
    inside_bordered_inline: bool,
    style_dom: u32,
    tokens: *ManagedVec<HifcToken>,
    inlines: *ManagedVec<HifcInlineInfo>,
    flags: *HifcFragCollectFlags,
    depth: u32,
): bool {
    if (depth > 32 || !layout_tree.isValidBox(parent_lbox_id)) return true;
    let cid = layout_tree.boxes.items[@as(usize, parent_lbox_id)].first_child;
    let guard: u32 = 0;
    while (layout_tree.isValidBox(cid) && guard < 4096) : (guard += 1) {
        const cbox = layout_tree.boxes.items[@as(usize, cid)];
        const next_c = cbox.next_sibling;
        if (!cbox.is_out_of_flow && !cbox.is_fixed) {
            let is_br = false;
            if (cbox.dom_node != NULL_DOM_NODE && @as(usize, cbox.dom_node) < ctx.doc.nodes.items.len) {
                is_br = ctx.doc.nodes.items[@as(usize, cbox.dom_node)].hasTag("br");
            }
            if (is_br) {
                flags.has_br = true;
                tokens.push(HifcToken{
                    kind: .Br,
                    box_id: cid,
                    dom_node: cbox.dom_node,
                    style_dom: style_dom,
                }) catch return false;
            } else if (cbox.kind == .TextRun) {
                let handled_marker = false;
                if (mbnode := td_vifcBoxNodeForLbox(ctx, cid)) {
                    if (mbnode.kind == .ListMarker) {
                        if (mbnode.outside_list_marker) return false;
                        const eff_m_dom = if (mbnode.owner_dom_node != NULL_NODE) mbnode.owner_dom_node else style_dom;
                        let mw = @max(0.0, cbox.border_box.width);
                        let mh = @max(0.0, cbox.border_box.height);
                        if (mbnode.text_slice.len > 0) {
                            let m_fsz: f32 = 16.0;
                            if (mcv := td_getComputedValues(ctx.styles, eff_m_dom)) {
                                if (std.math.isFinite(mcv.inherited_font.font_size_px) && mcv.inherited_font.font_size_px > 0.0) {
                                    m_fsz = mcv.inherited_font.font_size_px;
                                }
                            }
                            const m_adv = td_hifcGlyphAdvance(ctx, eff_m_dom, m_fsz);
                            const m_lh = td_hifcResolveLineHeight(ctx, eff_m_dom, m_fsz);
                            let m_cols: u32 = 0;
                            let mi_b: usize = 0;
                            while (mi_b < mbnode.text_slice.len) {
                                const b0 = mbnode.text_slice[mi_b];
                                const seq_len: usize = if (b0 < 0x80) 1 else if ((b0 & 0xE0) == 0xC0) 2 else if ((b0 & 0xF0) == 0xE0) 3 else 4;
                                mi_b = @min(mbnode.text_slice.len, mi_b + seq_len);
                                m_cols += 1;
                            }
                            mw = @as(f32, @floatFromInt(m_cols)) * m_adv;
                            mh = m_lh;
                        }
                        flags.total_inline_w += mw;
                        tokens.push(HifcToken{
                            kind: .ListMarker,
                            box_id: cid,
                            dom_node: NULL_DOM_NODE,
                            marker_owner_dom: mbnode.owner_dom_node,
                            style_dom: eff_m_dom,
                            width: mw,
                            height: mh,
                        }) catch return false;
                        handled_marker = true;
                    } else if (mbnode.kind == .GeneratedContent) {
                        return false;
                    }
                }
                if (!handled_marker) {
                    if (cbox.dom_node == NULL_DOM_NODE || @as(usize, cbox.dom_node) >= ctx.doc.nodes.items.len) return false;
                    const txt = ctx.doc.nodes.items[@as(usize, cbox.dom_node)].text_content;
                    let fsz: f32 = 16.0;
                    if (lcv := td_getComputedValues(ctx.styles, style_dom)) {
                        if (std.math.isFinite(lcv.inherited_font.font_size_px) && lcv.inherited_font.font_size_px > 0.0) {
                            fsz = lcv.inherited_font.font_size_px;
                        }
                    }
                    const lh = td_hifcResolveLineHeight(ctx, style_dom, fsz);
                    const adv = td_hifcGlyphAdvance(ctx, style_dom, fsz);
                    const has_lead = txt.len > 0 && td_vifcIsAsciiWs(txt[0]);
                    const has_trail = txt.len > 0 && td_vifcIsAsciiWs(txt[txt.len - 1]);
                    let wc: u32 = 0;
                    let first_ww: f32 = 0.0;
                    let ti: usize = 0;
                    while (ti < txt.len) {
                        while (ti < txt.len && td_vifcIsAsciiWs(txt[ti])) : (ti += 1) {}
                        if (ti >= txt.len) break;
                        let next_ti: usize = ti;
                        const g = td_vifcCountWordGlyphs(txt, ti, &next_ti);
                        const ww = @as(f32, @floatFromInt(g)) * adv;
                        if (wc == 0) {
                            first_ww = ww;
                        } else {
                            flags.total_inline_w += adv;
                        }
                        flags.total_inline_w += ww;
                        wc += 1;
                        ti = next_ti;
                    }
                    if (wc == 0 && txt.len > 0) {
                        flags.total_inline_w += adv;
                    }
                    tokens.push(HifcToken{
                        kind: .Text,
                        box_id: cid,
                        dom_node: cbox.dom_node,
                        style_dom: style_dom,
                        fsz: fsz,
                        lh: lh,
                        glyph_adv: adv,
                        has_leading_ws: has_lead,
                        has_trailing_ws: has_trail,
                        word_count: wc,
                        first_word_w: first_ww,
                    }) catch return false;
                }
            } else if (cbox.kind == .Inline) {
                if (cbox.dom_node != NULL_DOM_NODE && @as(usize, cbox.dom_node) < ctx.doc.nodes.items.len) {
                    const idn = &ctx.doc.nodes.items[@as(usize, cbox.dom_node)];
                    if (idn.node_type == NodeType.Element && (idn.hasTag("ruby") || idn.hasTag("rt") || idn.hasTag("rtc"))) {
                        return false;
                    }
                }
                let eff_owner_dom: u32 = cbox.dom_node;
                let ib_open_l = false;
                let ib_open_r = false;
                let is_inl_li = false;
                let is_ib_cont = false;
                if (ibnode := td_vifcBoxNodeForLbox(ctx, cid)) {
                    if (eff_owner_dom == NULL_DOM_NODE && ibnode.owner_dom_node != NULL_NODE) {
                        eff_owner_dom = ibnode.owner_dom_node;
                    }
                    ib_open_l = ibnode.ib_open_left;
                    ib_open_r = ibnode.ib_open_right;
                    is_inl_li = ibnode.is_list_item && ibnode.style.display.isInlineFlow();
                    is_ib_cont = (ibnode.anonymous_reason == .InlineSplitContinuation);
                }
                if (eff_owner_dom != NULL_DOM_NODE && @as(usize, eff_owner_dom) < ctx.grid_placements.len) {
                    const igp = ctx.grid_placements[@as(usize, eff_owner_dom)];
                    if ((igp.has_before_content && igp.before_content.len > 0) || (igp.has_after_content && igp.after_content.len > 0)) {
                        return false;
                    }
                }
                const next_style_dom = if (eff_owner_dom != NULL_DOM_NODE) eff_owner_dom else style_dom;
                let ifsz: f32 = 16.0;
                if (icv := td_getComputedValues(ctx.styles, next_style_dom)) {
                    if (std.math.isFinite(icv.inherited_font.font_size_px) && icv.inherited_font.font_size_px > 0.0) {
                        ifsz = icv.inherited_font.font_size_px;
                    }
                    if (icv.position.position == .Relative || icv.position.position == .Sticky) {
                        return false;
                    }
                }
                const ilh = td_hifcResolveLineHeight(ctx, next_style_dom, ifsz);
                const has_vis_bdr = (cbox.border.top > 0.0 || cbox.border.bottom > 0.0 || cbox.border.left > 0.0 || cbox.border.right > 0.0);
                flags.has_inline_el = true;
                if (is_inl_li) flags.has_inline_list_item = true;
                if (has_vis_bdr) flags.has_bordered_inline = true;
                if (has_vis_bdr && (ib_open_l || ib_open_r || is_ib_cont)) {
                    flags.has_ib_split_bordered_inline = true;
                }
                flags.total_inline_w += cbox.margin.left + cbox.border.left + cbox.padding.left + cbox.padding.right + cbox.border.right + cbox.margin.right;

                const my_idx: u32 = @intCast(inlines.items.len);
                inlines.push(HifcInlineInfo{
                    box_id: cid,
                    owner_dom_node: eff_owner_dom,
                    parent_inline_idx: parent_inline_idx,
                    bl: cbox.border.left,
                    br: cbox.border.right,
                    bt: cbox.border.top,
                    bb: cbox.border.bottom,
                    pl: cbox.padding.left,
                    pr: cbox.padding.right,
                    pt: cbox.padding.top,
                    pb: cbox.padding.bottom,
                    ml: cbox.margin.left,
                    mr: cbox.margin.right,
                    content_h: ilh,
                    ib_open_left: ib_open_l,
                    ib_open_right: ib_open_r,
                    is_ib_empty_tail: false,
                    is_inline_list_item: is_inl_li,
                    has_visible_border: has_vis_bdr,
                }) catch return false;

                tokens.push(HifcToken{
                    kind: .EnterInline,
                    inline_idx: my_idx,
                    box_id: cid,
                    dom_node: eff_owner_dom,
                    style_dom: next_style_dom,
                }) catch return false;
                const tok_before = tokens.items.len;
                if (!td_hifcCollectFragSubtree(
                    ctx,
                    layout_tree,
                    cid,
                    @intCast(my_idx),
                    inside_bordered_inline || has_vis_bdr,
                    next_style_dom,
                    tokens,
                    inlines,
                    flags,
                    depth + 1,
                )) return false;
                const child_toks: u32 = @intCast(tokens.items.len - tok_before);
                inlines.items[@as(usize, my_idx)].child_tok_count = child_toks;
                if (child_toks == 0 && (ib_open_l || is_ib_cont) && (cbox.border.right > 0.0 || cbox.padding.right > 0.0)) {
                    inlines.items[@as(usize, my_idx)].is_ib_empty_tail = true;
                }
                tokens.push(HifcToken{
                    kind: .LeaveInline,
                    inline_idx: my_idx,
                    box_id: cid,
                    dom_node: eff_owner_dom,
                    style_dom: next_style_dom,
                }) catch return false;
            } else if (cbox.kind == .Block) {
                let is_ib_atomic = false;
                if (cbnode := td_vifcBoxNodeForLbox(ctx, cid)) {
                    if (cbnode.style.display == .InlineBlock) {
                        is_ib_atomic = true;
                    }
                }
                if (!is_ib_atomic) return false;
                if (inside_bordered_inline) {
                    flags.has_atomic_in_bordered_inline = true;
                }
                const aw = @max(0.0, cbox.border_box.width) + cbox.margin.left + cbox.margin.right;
                const ah = @max(0.0, cbox.border_box.height) + cbox.margin.top + cbox.margin.bottom;
                flags.total_inline_w += aw;
                tokens.push(HifcToken{
                    kind: .AtomicInline,
                    box_id: cid,
                    dom_node: cbox.dom_node,
                    style_dom: if (cbox.dom_node != NULL_DOM_NODE) cbox.dom_node else style_dom,
                    width: aw,
                    height: ah,
                    margin_left: cbox.margin.left,
                    margin_top: cbox.margin.top,
                }) catch return false;
            } else {
                return false;
            }
        }
        if (next_c == cid) break;
        cid = next_c;
    }
    return true;
}

fn td_hifcPropagateHeightDelta(
    ctx: *const TaffyDriverCtx,
    layout_tree: *MoliLayoutTree,
    box_id: u32,
    dh: f32,
) {
    if (@abs(dh) <= 0.5 || !layout_tree.isValidBox(box_id)) return;
    let cur = box_id;
    let depth: u32 = 0;
    while (layout_tree.isValidBox(cur) && depth < 32) : (depth += 1) {
        const old_bottom = layout_tree.boxes.items[@as(usize, cur)].border_box.bottom();
        {
            let mb = *layout_tree.boxes.items[@as(usize, cur)];
            mb.border_box.height = @max(0.0, mb.border_box.height + dh);
            mb.padding_box.height = @max(0.0, mb.padding_box.height + dh);
            mb.content_box.height = @max(0.0, mb.content_box.height + dh);
        }
        const p_id = layout_tree.boxes.items[@as(usize, cur)].parent;
        if (!layout_tree.isValidBox(p_id)) break;
        let sib = layout_tree.boxes.items[@as(usize, cur)].next_sibling;
        let sguard: u32 = 0;
        while (layout_tree.isValidBox(sib) && sguard < 512) : (sguard += 1) {
            const sbox = layout_tree.boxes.items[@as(usize, sib)];
            const next_s = sbox.next_sibling;
            const sib_check_y = if (!sbox.is_out_of_flow && sbox.margin.top < 0.0)
                (sbox.border_box.y - sbox.margin.top)
            else
                sbox.border_box.y;
            if (!sbox.is_fixed && sib_check_y >= old_bottom - 0.5) {
                let should_shift = !sbox.is_out_of_flow;
                if (!should_shift && sbox.dom_node != NULL_DOM_NODE) {
                    if (scv := td_getComputedValues(ctx.styles, sbox.dom_node)) {
                        should_shift = (scv.position.top.kind == .Auto && scv.position.bottom.kind == .Auto);
                    }
                }
                if (should_shift) {
                    td_shiftSubtreeXY(layout_tree, sib, 0.0, dh, 0);
                }
            }
            if (next_s == sib) break;
            sib = next_s;
        }
        const pbox = layout_tree.boxes.items[@as(usize, p_id)];
        if (pbox.kind != .Block && pbox.kind != .AnonymousBlock && pbox.kind != .ListItem) break;
        if (pbox.dom_node != NULL_DOM_NODE) {
            if (pcv := td_getComputedValues(ctx.styles, pbox.dom_node)) {
                if (pcv.box.display != .Block && pcv.box.display != .ListItem) break;
                if (pcv.box.height.kind != .Auto) break;
            }
        }
        cur = p_id;
    }
}

fn td_hifcLookaheadStickyWidth(
    tokens: []const HifcToken,
    inlines: []const HifcInlineInfo,
    from_idx: usize,
): f32 {
    let extra: f32 = 0.0;
    let k = from_idx;
    while (k < tokens.len) : (k += 1) {
        const t = tokens[k];
        if (t.kind == .LeaveInline) {
            const sp = inlines[@as(usize, t.inline_idx)];
            extra += sp.pr + sp.br;
            continue;
        }
        if (t.kind == .EnterInline) {
            const sp = inlines[@as(usize, t.inline_idx)];
            extra += sp.ml + sp.bl + sp.pl;
            continue;
        }
        if (t.kind == .Br) break;
        if (t.kind == .ListMarker || t.kind == .AtomicInline) {
            extra += t.width;
            continue;
        }
        if (t.kind == .Text) {
            if (t.word_count == 0) {
                // Whitespace-only text breaks stickiness.
                break;
            }
            if (t.has_leading_ws) break;
            extra += t.first_word_w;
            if (t.word_count > 1 || t.has_trailing_ws) break;
        }
    }
    return extra;
}

fn td_hifcRunFragmentedLayout(
    ctx: *const TaffyDriverCtx,
    layout_tree: *MoliLayoutTree,
    bi: usize,
    b_cb: LayoutRect,
    base_lh: f32,
    tokens: []const HifcToken,
    inlines: []HifcInlineInfo,
    raw_inline_frags: *ManagedVec<InlineBoxFragmentRecord>,
    raw_text_frags: *ManagedVec<TextRunFragmentRecord>,
) {
    const avail_inline = b_cb.width;
    let active_stack = ManagedVec<HifcActiveInline>.init(ctx.allocator);
    defer active_stack.deinit();
    let pending_closed_frags = ManagedVec<usize>.init(ctx.allocator);
    defer pending_closed_frags.deinit();

    let line_idx: u32 = 0;
    let cur_inline: f32 = 0.0;
    let cur_has_content: bool = false;
    let pending_space: bool = false;
    let pending_space_adv: f32 = 0.0;

    let ti: usize = 0;
    while (ti < tokens.len) : (ti += 1) {
        const tok = tokens[ti];
        const line_y = b_cb.y + @as(f32, @floatFromInt(line_idx)) * base_lh;

        if (tok.kind == .EnterInline) {
            const sp = inlines[@as(usize, tok.inline_idx)];
            const open_adv = sp.ml + sp.bl + sp.pl;
            const frag_sx = cur_inline + sp.ml;
            cur_inline += open_adv;
            active_stack.push(HifcActiveInline{
                inline_idx: tok.inline_idx,
                frag_start_x: frag_sx,
                open_advance: open_adv,
                has_left_edge: !sp.ib_open_left,
                has_content: sp.is_ib_empty_tail,
                opened_after_pending_space: pending_space,
            }) catch return;
            continue;
        }

        if (tok.kind == .LeaveInline) {
            if (active_stack.items.len == 0) continue;
            const st = active_stack.items[active_stack.items.len - 1];
            active_stack.len -= 1;
            active_stack.items = active_stack.buf[0..active_stack.len];
            const sp_idx = @as(usize, st.inline_idx);
            const sp = inlines[sp_idx];
            if (st.has_content || sp.is_ib_empty_tail) {
                cur_inline += sp.pr + sp.br;
                const frag_w = @max(0.0, cur_inline - st.frag_start_x);
                cur_inline += sp.mr;
                const frag_y = line_y - sp.bt - sp.pt;
                const frag_h = sp.content_h + sp.bt + sp.bb + sp.pt + sp.pb;
                const frag_x = b_cb.x + st.frag_start_x;
                const rec = InlineBoxFragmentRecord{
                    dom_node: sp.owner_dom_node,
                    line_index: line_idx,
                    x: frag_x,
                    y: frag_y,
                    width: frag_w,
                    height: frag_h,
                    has_left_edge: st.has_left_edge,
                    has_right_edge: !sp.ib_open_right,
                };
                const fidx = raw_inline_frags.items.len;
                raw_inline_frags.push(rec) catch return;
                if (pending_space) {
                    pending_closed_frags.push(fidx) catch {};
                }
                const frect = LayoutRect{ x: frag_x, y: frag_y, width: frag_w, height: frag_h, visible: true };
                if (!inlines[sp_idx].has_bbox) {
                    inlines[sp_idx].has_bbox = true;
                    inlines[sp_idx].bbox = frect;
                } else {
                    inlines[sp_idx].bbox = td_vifcUnionRect(inlines[sp_idx].bbox, frect);
                    inlines[sp_idx].bbox.visible = true;
                }
            } else {
                cur_inline = @max(0.0, cur_inline - st.open_advance);
            }
            continue;
        }

        if (tok.kind == .Br) {
            let si_br: usize = 0;
            while (si_br < active_stack.items.len) : (si_br += 1) {
                const st = active_stack.items[si_br];
                if (!st.has_content) continue;
                const sp_idx = @as(usize, st.inline_idx);
                const sp = inlines[sp_idx];
                const frag_w = @max(0.0, cur_inline - st.frag_start_x);
                const frag_y = line_y - sp.bt - sp.pt;
                const frag_h = sp.content_h + sp.bt + sp.bb + sp.pt + sp.pb;
                const frag_x = b_cb.x + st.frag_start_x;
                raw_inline_frags.push(InlineBoxFragmentRecord{
                    dom_node: sp.owner_dom_node,
                    line_index: line_idx,
                    x: frag_x,
                    y: frag_y,
                    width: frag_w,
                    height: frag_h,
                    has_left_edge: st.has_left_edge,
                    has_right_edge: false,
                }) catch return;
                const frect = LayoutRect{ x: frag_x, y: frag_y, width: frag_w, height: frag_h, visible: true };
                if (!inlines[sp_idx].has_bbox) {
                    inlines[sp_idx].has_bbox = true;
                    inlines[sp_idx].bbox = frect;
                } else {
                    inlines[sp_idx].bbox = td_vifcUnionRect(inlines[sp_idx].bbox, frect);
                    inlines[sp_idx].bbox.visible = true;
                }
                active_stack.items[si_br].frag_start_x = 0.0;
                active_stack.items[si_br].open_advance = 0.0;
                active_stack.items[si_br].has_left_edge = false;
                active_stack.items[si_br].has_content = false;
                active_stack.items[si_br].opened_after_pending_space = false;
            }
            line_idx += 1;
            cur_inline = 0.0;
            cur_has_content = false;
            pending_space = false;
            pending_closed_frags.clear();
            let si_re: usize = 0;
            while (si_re < active_stack.items.len) : (si_re += 1) {
                if (active_stack.items[si_re].open_advance > 0.0) {
                    const sp = inlines[@as(usize, active_stack.items[si_re].inline_idx)];
                    active_stack.items[si_re].frag_start_x = cur_inline + sp.ml;
                    cur_inline += active_stack.items[si_re].open_advance;
                }
            }
            continue;
        }

        if (tok.kind == .ListMarker || tok.kind == .AtomicInline) {
            const sp_w: f32 = if (cur_has_content && pending_space) pending_space_adv else 0.0;
            const sticky_w = td_hifcLookaheadStickyWidth(tokens, inlines, ti + 1);
            const check_w = tok.width + sticky_w;
            if (cur_has_content && cur_inline + sp_w + check_w > avail_inline + 0.5) {
                // Close filled active inlines; defer unfilled ones to next line.
                let deferred_adv: f32 = 0.0;
                let si_d = active_stack.items.len;
                while (si_d > 0) {
                    si_d -= 1;
                    if (!active_stack.items[si_d].has_content) {
                        deferred_adv += active_stack.items[si_d].open_advance;
                    } else {
                        break;
                    }
                }
                const close_x = @max(0.0, cur_inline - deferred_adv);
                let si_c: usize = 0;
                while (si_c < active_stack.items.len) : (si_c += 1) {
                    const st = active_stack.items[si_c];
                    if (!st.has_content) continue;
                    const sp_idx = @as(usize, st.inline_idx);
                    const sp = inlines[sp_idx];
                    const frag_w = @max(0.0, close_x - st.frag_start_x);
                    const frag_y = line_y - sp.bt - sp.pt;
                    const frag_h = sp.content_h + sp.bt + sp.bb + sp.pt + sp.pb;
                    const frag_x = b_cb.x + st.frag_start_x;
                    raw_inline_frags.push(InlineBoxFragmentRecord{
                        dom_node: sp.owner_dom_node,
                        line_index: line_idx,
                        x: frag_x,
                        y: frag_y,
                        width: frag_w,
                        height: frag_h,
                        has_left_edge: st.has_left_edge,
                        has_right_edge: false,
                    }) catch return;
                    const frect = LayoutRect{ x: frag_x, y: frag_y, width: frag_w, height: frag_h, visible: true };
                    if (!inlines[sp_idx].has_bbox) {
                        inlines[sp_idx].has_bbox = true;
                        inlines[sp_idx].bbox = frect;
                    } else {
                        inlines[sp_idx].bbox = td_vifcUnionRect(inlines[sp_idx].bbox, frect);
                        inlines[sp_idx].bbox.visible = true;
                    }
                    active_stack.items[si_c].frag_start_x = 0.0;
                    active_stack.items[si_c].open_advance = 0.0;
                    active_stack.items[si_c].has_left_edge = false;
                    active_stack.items[si_c].has_content = false;
                    active_stack.items[si_c].opened_after_pending_space = false;
                }
                line_idx += 1;
                cur_inline = 0.0;
                cur_has_content = false;
                pending_space = false;
                pending_closed_frags.clear();
                let si_r: usize = 0;
                while (si_r < active_stack.items.len) : (si_r += 1) {
                    active_stack.items[si_r].opened_after_pending_space = false;
                    if (active_stack.items[si_r].open_advance > 0.0) {
                        const sp = inlines[@as(usize, active_stack.items[si_r].inline_idx)];
                        active_stack.items[si_r].frag_start_x = cur_inline + sp.ml;
                        cur_inline += active_stack.items[si_r].open_advance;
                    } else {
                        active_stack.items[si_r].frag_start_x = cur_inline;
                    }
                }
            } else if (cur_has_content && pending_space) {
                for (pfi of pending_closed_frags.items) {
                    raw_inline_frags.items[pfi].width += pending_space_adv;
                }
                let si_s: usize = 0;
                while (si_s < active_stack.items.len) : (si_s += 1) {
                    if (active_stack.items[si_s].opened_after_pending_space && !active_stack.items[si_s].has_content) {
                        active_stack.items[si_s].frag_start_x += pending_space_adv;
                        active_stack.items[si_s].opened_after_pending_space = false;
                    }
                }
                cur_inline += pending_space_adv;
                pending_space = false;
                pending_closed_frags.clear();
            }

            const cur_ly = b_cb.y + @as(f32, @floatFromInt(line_idx)) * base_lh;
            let si_m: usize = 0;
            while (si_m < active_stack.items.len) : (si_m += 1) {
                active_stack.items[si_m].has_content = true;
                active_stack.items[si_m].opened_after_pending_space = false;
            }
            cur_has_content = true;

            if (tok.kind == .ListMarker) {
                const mh = if (tok.height > 0.0) tok.height else base_lh;
                raw_text_frags.push(TextRunFragmentRecord{
                    dom_node: NULL_DOM_NODE,
                    marker_owner_dom: tok.marker_owner_dom,
                    is_list_marker: true,
                    byte_start: 0,
                    byte_end: 0,
                    x: b_cb.x + cur_inline,
                    y: cur_ly,
                    width: tok.width,
                    height: mh,
                }) catch return;
                cur_inline += tok.width;
            } else {
                const old_bb = layout_tree.boxes.items[@as(usize, tok.box_id)].border_box;
                const target_x = b_cb.x + cur_inline + tok.margin_left;
                const target_y = cur_ly + tok.margin_top;
                const dx = target_x - old_bb.x;
                const dy = target_y - old_bb.y;
                if (@abs(dx) > 0.01 || @abs(dy) > 0.01) {
                    td_shiftSubtreeXY(layout_tree, tok.box_id, dx, dy, 0);
                }
                cur_inline += tok.width;
            }
            pending_space = false;
            pending_closed_frags.clear();
            continue;
        }

        // tok.kind == .Text
        const txt = ctx.doc.nodes.items[@as(usize, tok.dom_node)].text_content;
        if (tok.word_count == 0) {
            if (txt.len > 0 && cur_has_content && !pending_space) {
                pending_space = true;
                pending_space_adv = tok.glyph_adv;
                pending_closed_frags.clear();
            }
            continue;
        }

        const adv = tok.glyph_adv;
        const lh = if (tok.lh > 0.0) tok.lh else base_lh;
        let has_txt_bbox = false;
        let txt_bbox = LayoutRect{};

        let run_active = false;
        let run_line_idx: u32 = line_idx;
        let run_start_x: f32 = 0.0;
        let run_width: f32 = 0.0;
        let run_b_start: usize = 0;
        let run_b_end: usize = 0;

        let wi: u32 = 0;
        let pos: usize = 0;
        while (pos < txt.len) {
            while (pos < txt.len && td_vifcIsAsciiWs(txt[pos])) : (pos += 1) {}
            if (pos >= txt.len) break;
            const w_start = pos;
            let next_pos: usize = pos;
            const g = td_vifcCountWordGlyphs(txt, pos, &next_pos);
            const w_end = next_pos;
            const ww = @as(f32, @floatFromInt(g)) * adv;
            const is_last_word = (wi + 1 == tok.word_count);

            const has_sp = if (wi == 0) (pending_space || tok.has_leading_ws) else true;
            const sp_w: f32 = if (cur_has_content && has_sp)
                (if (wi == 0 && pending_space) pending_space_adv else adv)
            else
                0.0;
            let check_w = ww;
            if (is_last_word && !tok.has_trailing_ws) {
                check_w += td_hifcLookaheadStickyWidth(tokens, inlines, ti + 1);
            }

            if (cur_has_content && cur_inline + sp_w + check_w > avail_inline + 0.5) {
                if (run_active && run_b_end > run_b_start) {
                    const r_ly = b_cb.y + @as(f32, @floatFromInt(run_line_idx)) * base_lh;
                    const fx = b_cb.x + run_start_x;
                    raw_text_frags.push(TextRunFragmentRecord{
                        dom_node: tok.dom_node,
                        marker_owner_dom: NULL_DOM_NODE,
                        is_list_marker: false,
                        byte_start: @intCast(run_b_start),
                        byte_end: @intCast(run_b_end),
                        x: fx,
                        y: r_ly,
                        width: run_width,
                        height: lh,
                    }) catch return;
                    const rrect = LayoutRect{ x: fx, y: r_ly, width: run_width, height: lh, visible: true };
                    if (!has_txt_bbox) {
                        has_txt_bbox = true;
                        txt_bbox = rrect;
                    } else {
                        txt_bbox = td_vifcUnionRect(txt_bbox, rrect);
                        txt_bbox.visible = true;
                    }
                    run_active = false;
                }

                const cur_ly_close = b_cb.y + @as(f32, @floatFromInt(line_idx)) * base_lh;
                let deferred_adv: f32 = 0.0;
                let si_d = active_stack.items.len;
                while (si_d > 0) {
                    si_d -= 1;
                    if (!active_stack.items[si_d].has_content) {
                        deferred_adv += active_stack.items[si_d].open_advance;
                    } else {
                        break;
                    }
                }
                const close_x = @max(0.0, cur_inline - deferred_adv);
                let si_c: usize = 0;
                while (si_c < active_stack.items.len) : (si_c += 1) {
                    const st = active_stack.items[si_c];
                    if (!st.has_content) continue;
                    const sp_idx = @as(usize, st.inline_idx);
                    const sp = inlines[sp_idx];
                    const frag_w = @max(0.0, close_x - st.frag_start_x);
                    const frag_y = cur_ly_close - sp.bt - sp.pt;
                    const frag_h = sp.content_h + sp.bt + sp.bb + sp.pt + sp.pb;
                    const frag_x = b_cb.x + st.frag_start_x;
                    raw_inline_frags.push(InlineBoxFragmentRecord{
                        dom_node: sp.owner_dom_node,
                        line_index: line_idx,
                        x: frag_x,
                        y: frag_y,
                        width: frag_w,
                        height: frag_h,
                        has_left_edge: st.has_left_edge,
                        has_right_edge: false,
                    }) catch return;
                    const frect = LayoutRect{ x: frag_x, y: frag_y, width: frag_w, height: frag_h, visible: true };
                    if (!inlines[sp_idx].has_bbox) {
                        inlines[sp_idx].has_bbox = true;
                        inlines[sp_idx].bbox = frect;
                    } else {
                        inlines[sp_idx].bbox = td_vifcUnionRect(inlines[sp_idx].bbox, frect);
                        inlines[sp_idx].bbox.visible = true;
                    }
                    active_stack.items[si_c].frag_start_x = 0.0;
                    active_stack.items[si_c].open_advance = 0.0;
                    active_stack.items[si_c].has_left_edge = false;
                    active_stack.items[si_c].has_content = false;
                    active_stack.items[si_c].opened_after_pending_space = false;
                }
                line_idx += 1;
                cur_inline = 0.0;
                cur_has_content = false;
                pending_space = false;
                pending_closed_frags.clear();
                let si_r: usize = 0;
                while (si_r < active_stack.items.len) : (si_r += 1) {
                    active_stack.items[si_r].opened_after_pending_space = false;
                    if (active_stack.items[si_r].open_advance > 0.0) {
                        const sp = inlines[@as(usize, active_stack.items[si_r].inline_idx)];
                        active_stack.items[si_r].frag_start_x = cur_inline + sp.ml;
                        cur_inline += active_stack.items[si_r].open_advance;
                    } else {
                        active_stack.items[si_r].frag_start_x = cur_inline;
                    }
                }
            } else if (wi == 0 && cur_has_content && pending_space) {
                for (pfi of pending_closed_frags.items) {
                    raw_inline_frags.items[pfi].width += pending_space_adv;
                }
                let si_s: usize = 0;
                while (si_s < active_stack.items.len) : (si_s += 1) {
                    if (active_stack.items[si_s].opened_after_pending_space && !active_stack.items[si_s].has_content) {
                        active_stack.items[si_s].frag_start_x += pending_space_adv;
                        active_stack.items[si_s].opened_after_pending_space = false;
                    }
                }
                cur_inline += pending_space_adv;
                pending_space = false;
                pending_closed_frags.clear();
            } else if (wi == 0 && cur_has_content && !pending_space && tok.has_leading_ws) {
                cur_inline += adv;
            }

            if (!run_active) {
                run_active = true;
                run_line_idx = line_idx;
                run_start_x = cur_inline;
                run_b_start = w_start;
                run_b_end = w_end;
                run_width = ww;
                cur_inline += ww;
            } else {
                cur_inline += adv + ww;
                run_b_end = w_end;
                run_width += adv + ww;
            }

            let si_t: usize = 0;
            while (si_t < active_stack.items.len) : (si_t += 1) {
                active_stack.items[si_t].has_content = true;
                active_stack.items[si_t].opened_after_pending_space = false;
            }
            cur_has_content = true;
            pending_space = false;
            pending_closed_frags.clear();
            wi += 1;
            pos = w_end;
        }

        if (run_active && run_b_end > run_b_start) {
            const r_ly = b_cb.y + @as(f32, @floatFromInt(run_line_idx)) * base_lh;
            const fx = b_cb.x + run_start_x;
            raw_text_frags.push(TextRunFragmentRecord{
                dom_node: tok.dom_node,
                marker_owner_dom: NULL_DOM_NODE,
                is_list_marker: false,
                byte_start: @intCast(run_b_start),
                byte_end: @intCast(run_b_end),
                x: fx,
                y: r_ly,
                width: run_width,
                height: lh,
            }) catch return;
            const rrect = LayoutRect{ x: fx, y: r_ly, width: run_width, height: lh, visible: true };
            if (!has_txt_bbox) {
                has_txt_bbox = true;
                txt_bbox = rrect;
            } else {
                txt_bbox = td_vifcUnionRect(txt_bbox, rrect);
                txt_bbox.visible = true;
            }
        }
        if (has_txt_bbox && layout_tree.isValidBox(tok.box_id)) {
            let lb = *layout_tree.boxes.items[@as(usize, tok.box_id)];
            lb.border_box = txt_bbox;
            lb.padding_box = txt_bbox;
            lb.content_box = txt_bbox;
            lb.visible = true;
        }
        if (tok.has_trailing_ws && cur_has_content) {
            pending_space = true;
            pending_space_adv = adv;
            pending_closed_frags.clear();
        }
    }

    // Update bounding boxes for all fragmented inline spans (merging IB-split continuations
    // into their owner DOM node's principal LayoutBoxNode).
    let ii: usize = 0;
    while (ii < inlines.len) : (ii += 1) {
        if (!inlines[ii].has_bbox) continue;
        const sp = inlines[ii];
        if (layout_tree.isValidBox(sp.box_id)) {
            let ib = *layout_tree.boxes.items[@as(usize, sp.box_id)];
            ib.border_box = sp.bbox;
            ib.padding_box = sp.bbox;
            ib.content_box = sp.bbox;
            ib.visible = true;
        }
        if (sp.owner_dom_node != NULL_DOM_NODE) {
            const owner_box_id = layout_tree.boxForDomNode(sp.owner_dom_node);
            if (layout_tree.isValidBox(owner_box_id) && owner_box_id != sp.box_id) {
                let ob = *layout_tree.boxes.items[@as(usize, owner_box_id)];
                if (ob.border_box.width > 0.0 || ob.border_box.height > 0.0) {
                    ob.border_box = td_vifcUnionRect(ob.border_box, sp.bbox);
                } else {
                    ob.border_box = sp.bbox;
                }
                ob.border_box.visible = true;
                ob.padding_box = ob.border_box;
                ob.content_box = ob.border_box;
                ob.visible = true;
            }
        }
    }

    // Update container height and propagate delta to following siblings and auto-height ancestors.
    const total_lines: u32 = line_idx + 1;
    const b_lbox = layout_tree.boxes.items[bi];
    let can_resize_h = true;
    if (b_lbox.dom_node != NULL_DOM_NODE) {
        if (bcv_h := td_getComputedValues(ctx.styles, b_lbox.dom_node)) {
            can_resize_h = (bcv_h.box.height.kind == .Auto);
        }
    }
    if (can_resize_h) {
        const new_ch = @as(f32, @floatFromInt(total_lines)) * base_lh;
        const dh = new_ch - b_cb.height;
        if (@abs(dh) > 0.5 && new_ch > 0.0) {
            td_hifcPropagateHeightDelta(ctx, layout_tree, @intCast(bi), dh);
        }
    }
}

fn td_hifcFinalizeFragments(
    ctx: *const TaffyDriverCtx,
    layout_tree: *MoliLayoutTree,
    raw_inline_frags: []const InlineBoxFragmentRecord,
    raw_text_frags: []const TextRunFragmentRecord,
) {
    if (raw_inline_frags.len > 0) {
        let visited = ManagedVec<u8>.init(ctx.allocator);
        defer visited.deinit();
        visited.reserve(raw_inline_frags.len) catch return;
        let vi: usize = 0;
        while (vi < raw_inline_frags.len) : (vi += 1) {
            visited.push(0) catch return;
        }
        let i: usize = 0;
        while (i < raw_inline_frags.len) : (i += 1) {
            if (visited.items[i] != 0) continue;
            const dom = raw_inline_frags[i].dom_node;
            if (dom == NULL_DOM_NODE) {
                visited.items[i] = 1;
                continue;
            }
            const start_idx: u32 = @intCast(layout_tree.inline_fragments.items.len);
            let cnt: u32 = 0;
            let j: usize = i;
            while (j < raw_inline_frags.len) : (j += 1) {
                if (visited.items[j] == 0 && raw_inline_frags[j].dom_node == dom) {
                    visited.items[j] = 1;
                    layout_tree.inline_fragments.push(raw_inline_frags[j]) catch break;
                    cnt += 1;
                }
            }
            const bid = layout_tree.boxForDomNode(dom);
            if (layout_tree.isValidBox(bid) && cnt > 0) {
                let lb = *layout_tree.boxes.items[@as(usize, bid)];
                lb.inline_frag_start = start_idx;
                lb.inline_frag_count = @intCast(@min(cnt, @as(u32, 65535)));
            }
        }
    }

    if (raw_text_frags.len > 0) {
        let visited_t = ManagedVec<u8>.init(ctx.allocator);
        defer visited_t.deinit();
        visited_t.reserve(raw_text_frags.len) catch return;
        let vi: usize = 0;
        while (vi < raw_text_frags.len) : (vi += 1) {
            visited_t.push(0) catch return;
        }
        let i: usize = 0;
        while (i < raw_text_frags.len) : (i += 1) {
            if (visited_t.items[i] != 0) continue;
            const key_dom = if (raw_text_frags[i].is_list_marker) raw_text_frags[i].marker_owner_dom else raw_text_frags[i].dom_node;
            if (key_dom == NULL_DOM_NODE) {
                visited_t.items[i] = 1;
                continue;
            }
            const start_idx: u32 = @intCast(layout_tree.text_run_fragments.items.len);
            let cnt: u32 = 0;
            let j: usize = i;
            while (j < raw_text_frags.len) : (j += 1) {
                if (visited_t.items[j] != 0) continue;
                const j_key = if (raw_text_frags[j].is_list_marker) raw_text_frags[j].marker_owner_dom else raw_text_frags[j].dom_node;
                if (j_key == key_dom) {
                    visited_t.items[j] = 1;
                    layout_tree.text_run_fragments.push(raw_text_frags[j]) catch break;
                    cnt += 1;
                }
            }
            const bid = layout_tree.boxForDomNode(key_dom);
            if (layout_tree.isValidBox(bid) && cnt > 0) {
                let lb = *layout_tree.boxes.items[@as(usize, bid)];
                lb.text_frag_start = start_idx;
                lb.text_frag_count = @intCast(@min(cnt, @as(u32, 65535)));
            }
        }
    }
}

/// Step 4a1b: Flows multi-line horizontal IFC block containers containing nested `display: inline`
/// elements across lines (preventing Taffy from wrapping entire inline spans onto new lines)
/// and recomputes CSS Position 3 §2.1 fragmented inline containing blocks for abspos descendants.
pub fn td_layoutHorizontalMultiLineIfc(ctx: *const TaffyDriverCtx, layout_tree: *MoliLayoutTree) {
    let raw_inline_frags = ManagedVec<InlineBoxFragmentRecord>.init(ctx.allocator);
    defer raw_inline_frags.deinit();
    let raw_text_frags = ManagedVec<TextRunFragmentRecord>.init(ctx.allocator);
    defer raw_text_frags.deinit();

    const n_boxes = layout_tree.boxes.items.len;
    let bi: usize = 1;
    while (bi < n_boxes) : (bi += 1) {
        const b_lbox = layout_tree.boxes.items[bi];
        if (b_lbox.kind == .Inline || b_lbox.kind == .TextRun || b_lbox.kind == .Replaced) continue;
        if (b_bnode := td_vifcBoxNodeForLbox(ctx, @intCast(bi))) {
            if (td_vifcIsIbSplitAnonBox(b_bnode)) {
                let is_multicol_parent = false;
                const p_lbox = b_lbox.parent;
                if (layout_tree.isValidBox(p_lbox)) {
                    const p_dom = layout_tree.boxes.items[@as(usize, p_lbox)].dom_node;
                    if (p_dom != NULL_DOM_NODE && @as(usize, p_dom) < ctx.grid_placements.len) {
                        is_multicol_parent = (ctx.grid_placements[@as(usize, p_dom)].multicol_count >= 2);
                    }
                }
                if (is_multicol_parent) continue;
            }
        }
        let style_dom = b_lbox.dom_node;
        if (style_dom == NULL_DOM_NODE) {
            let pid = b_lbox.parent;
            let pguard: u32 = 0;
            while (layout_tree.isValidBox(pid) && pguard < 32) : (pguard += 1) {
                const pd = layout_tree.boxes.items[@as(usize, pid)].dom_node;
                if (pd != NULL_DOM_NODE) {
                    style_dom = pd;
                    break;
                }
                pid = layout_tree.boxes.items[@as(usize, pid)].parent;
            }
        }
        if (style_dom == NULL_DOM_NODE) continue;
        const bcv = td_getComputedValues(ctx.styles, style_dom) ?? continue;
        if (b_lbox.dom_node != NULL_DOM_NODE && (bcv.box.display == .Flex || bcv.box.display == .InlineFlex || bcv.box.display == .Grid || bcv.box.display == .InlineGrid)) continue;
        const wm = bcv.inherited_box.writing_mode;
        if (wm != .HorizontalTb) continue;
        const ws = bcv.inherited_text.white_space;
        if (ws == .NoWrap || ws == .Pre) continue;
        let is_multicol = false;
        let mcol_count: u32 = 1;
        let mcol_gap: f32 = 0.0;
        if (b_lbox.dom_node != NULL_DOM_NODE && @as(usize, b_lbox.dom_node) < ctx.grid_placements.len) {
            const gp = ctx.grid_placements[@as(usize, b_lbox.dom_node)];
            if (gp.multicol_count >= 2) {
                is_multicol = true;
                mcol_count = gp.multicol_count;
                mcol_gap = @max(0.0, gp.multicol_gap_px);
            }
        }

        const b_cb = b_lbox.content_box;
        if (b_cb.width <= 0.0) continue;

        const col_inline: f32 = if (is_multicol)
            @max(0.0, (b_cb.width - @as(f32, @floatFromInt(mcol_count - 1)) * mcol_gap) / @as(f32, @floatFromInt(mcol_count)))
        else
            b_cb.width;
        const col_stride: f32 = col_inline + mcol_gap;

        // Zero-regression gated fragmented horizontal IFC path for inline list-items,
        // IB-split bordered inline boxes, and bordered wrapping/atomic-inline spans.
        if (!is_multicol && bcv.inherited_box.direction != .Rtl && bcv.inherited_text.text_align == .Start) {
            let f_tokens = ManagedVec<HifcToken>.init(ctx.allocator);
            defer f_tokens.deinit();
            let f_inlines = ManagedVec<HifcInlineInfo>.init(ctx.allocator);
            defer f_inlines.deinit();
            let f_flags = HifcFragCollectFlags{};
            if (td_hifcCollectFragSubtree(
                ctx,
                layout_tree,
                @intCast(bi),
                -1,
                false,
                style_dom,
                &f_tokens,
                &f_inlines,
                &f_flags,
                0,
            )) {
                const has_bordered_wrapping = f_flags.has_bordered_inline && (f_flags.has_br || f_flags.total_inline_w > col_inline + 0.5);
                const should_frag = f_flags.has_inline_el
                    && (f_flags.has_inline_list_item
                        || f_flags.has_ib_split_bordered_inline
                        || f_flags.has_atomic_in_bordered_inline
                        || has_bordered_wrapping);
                if (should_frag) {
                    let f_base_fsz: f32 = if (std.math.isFinite(bcv.inherited_font.font_size_px) && bcv.inherited_font.font_size_px > 0.0)
                        bcv.inherited_font.font_size_px
                    else
                        16.0;
                    const f_base_lh = td_hifcResolveLineHeight(ctx, style_dom, f_base_fsz);
                    td_hifcRunFragmentedLayout(
                        ctx,
                        layout_tree,
                        bi,
                        b_cb,
                        f_base_lh,
                        f_tokens.items,
                        f_inlines.asMutSlice(),
                        &raw_inline_frags,
                        &raw_text_frags,
                    );
                    continue;
                }
            }
        }

        let leaves: [256]VertIfcLeaf = undefined;
        let leaf_count: usize = 0;
        let inlines: [64]VertIfcInlineSpan = undefined;
        let inline_count: usize = 0;
        let total_inline_w: f32 = 0.0;
        let has_inline_el: bool = false;
        if (!td_vifcCollectSubtree(
            ctx,
            layout_tree,
            @intCast(bi),
            -1,
            style_dom,
            leaves[0..256],
            &leaf_count,
            inlines[0..64],
            &inline_count,
            &total_inline_w,
            &has_inline_el,
            is_multicol,
            0,
        )) continue;

        let has_br_leaf = false;
        let bri: usize = 0;
        while (bri < leaf_count) : (bri += 1) {
            if (leaves[bri].is_br || leaves[bri].is_block) {
                has_br_leaf = true;
                break;
            }
        }
        if (!has_inline_el || leaf_count == 0 || (!has_br_leaf && total_inline_w <= col_inline + 0.5)) continue;
        if (!has_br_leaf && !is_multicol) {
            let any_ahem = false;
            let actual_inline_w: f32 = 0.0;
            let last_chk_box_id: u32 = NULL_BOX;
            let li_chk: usize = 0;
            while (li_chk < leaf_count) : (li_chk += 1) {
                const lf_chk = leaves[li_chk];
                if (lf_chk.is_br || lf_chk.is_block) continue;
                if (lf_chk.style_dom != NULL_DOM_NODE && @as(usize, lf_chk.style_dom) < ctx.grid_placements.len) {
                    if (ctx.grid_placements[@as(usize, lf_chk.style_dom)].is_ahem) {
                        any_ahem = true;
                        break;
                    }
                }
                if (lf_chk.is_pseudo && lf_chk.box_id == last_chk_box_id) continue;
                last_chk_box_id = lf_chk.box_id;
                const lbox_chk = &layout_tree.boxes.items[@as(usize, lf_chk.box_id)];
                actual_inline_w += lbox_chk.border_box.width;
            }
            if (!any_ahem && actual_inline_w > 0.0 && actual_inline_w < total_inline_w - 0.5 && (b_lbox.kind == .TableCell || actual_inline_w <= col_inline + 0.5)) {
                continue;
            }
        }

        const avail_inline = col_inline;
        const block_is_rtl = (bcv.inherited_box.direction == .Rtl);
        const block_ta = bcv.inherited_text.text_align;
        let base_fsz: f32 = if (std.math.isFinite(bcv.inherited_font.font_size_px) && bcv.inherited_font.font_size_px > 0.0)
            bcv.inherited_font.font_size_px
        else
            16.0;
        let base_lh: f32 = base_fsz;
        if (!bcv.inherited_font.line_height_is_normal && std.math.isFinite(bcv.inherited_font.line_height_px) && bcv.inherited_font.line_height_px > 0.0) {
            base_lh = bcv.inherited_font.line_height_px;
        } else if (!td_isAhemForDom(ctx, b_lbox.dom_node)) {
            base_lh = @round(base_fsz * (17.0 / 16.0)) + @round(base_fsz * (5.0 / 16.0));
        }
        let lines_per_col: u32 = 0;
        if (is_multicol && b_cb.height > 0.0 && base_lh > 0.0) {
            const raw_lpc = @floor((b_cb.height + 0.5) / base_lh);
            lines_per_col = if (raw_lpc >= 1.0) @as(u32, @intFromFloat(raw_lpc)) else 1;
        }

        let line_idx: u32 = 0;
        let cur_inline: f32 = 0.0;
        let pending_space: bool = false;
        let line_used: [64]f32 = [0.0; 64];

        let li: usize = 0;
        while (li < leaf_count) : (li += 1) {
            if (leaves[li].is_br) {
                if (leaves[li].parent_inline_idx >= 0) {
                    const seed_c_idx: u32 = if (is_multicol && lines_per_col > 0) (line_idx / lines_per_col) else 0;
                    const seed_r_idx: u32 = if (is_multicol && lines_per_col > 0) (line_idx % lines_per_col) else line_idx;
                    const seed_col_x: f32 = b_cb.x + @as(f32, @floatFromInt(seed_c_idx)) * col_stride;
                    const seed_x = if (block_is_rtl) (seed_col_x + avail_inline - cur_inline) else (seed_col_x + cur_inline);
                    const seed_y = b_cb.y + @as(f32, @floatFromInt(seed_r_idx)) * base_lh;
                    td_hifcSeedInlineStartFrag(
                        inlines[0..64],
                        inline_count,
                        leaves[li].parent_inline_idx,
                        line_idx,
                        LayoutRect{ x: seed_x, y: seed_y, width: 0.0, height: base_lh },
                    );
                }
                if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                    line_used[@as(usize, line_idx)] = cur_inline;
                }
                line_idx += 1;
                cur_inline = 0.0;
                pending_space = false;
                continue;
            }
            if (leaves[li].is_block) {
                if (cur_inline > 0.0) {
                    if (leaves[li].parent_inline_idx >= 0) {
                        const seed_c_idx: u32 = if (is_multicol && lines_per_col > 0) (line_idx / lines_per_col) else 0;
                        const seed_r_idx: u32 = if (is_multicol && lines_per_col > 0) (line_idx % lines_per_col) else line_idx;
                        const seed_col_x: f32 = b_cb.x + @as(f32, @floatFromInt(seed_c_idx)) * col_stride;
                        const seed_x = if (block_is_rtl) (seed_col_x + avail_inline - cur_inline) else (seed_col_x + cur_inline);
                        const seed_y = b_cb.y + @as(f32, @floatFromInt(seed_r_idx)) * base_lh;
                        td_hifcSeedInlineStartFrag(
                            inlines[0..64],
                            inline_count,
                            leaves[li].parent_inline_idx,
                            line_idx,
                            LayoutRect{ x: seed_x, y: seed_y, width: 0.0, height: base_lh },
                        );
                    }
                    if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                        line_used[@as(usize, line_idx)] = cur_inline;
                    }
                    line_idx += 1;
                    cur_inline = 0.0;
                }
                pending_space = false;
                const blk_bb = layout_tree.boxes.items[@as(usize, leaves[li].box_id)].border_box;
                const blk_w = @max(0.0, blk_bb.width);
                const blk_h = @max(0.0, blk_bb.height);
                const start_l = line_idx;
                if (blk_h > 0.0 && base_lh > 0.0) {
                    const blk_lines_f = @ceil((blk_h - 0.5) / base_lh);
                    const blk_lines: u32 = if (blk_lines_f >= 1.0) @as(u32, @intFromFloat(blk_lines_f)) else 1;
                    leaves[li].start_line = start_l;
                    leaves[li].end_line = start_l + blk_lines - 1;
                    leaves[li].start_inline = 0.0;
                    leaves[li].end_inline = blk_w;
                    leaves[li].first_inline_end = blk_w;
                    leaves[li].last_inline_end = blk_w;
                    leaves[li].line_w = if (blk_lines == 1) blk_h else base_lh;
                    leaves[li].is_multiline = (blk_lines > 1);
                    leaves[li].placed = true;
                    if (start_l < 64 && blk_w > line_used[@as(usize, start_l)]) {
                        line_used[@as(usize, start_l)] = blk_w;
                    }
                    line_idx += blk_lines;
                } else {
                    leaves[li].start_line = start_l;
                    leaves[li].end_line = start_l;
                    leaves[li].start_inline = 0.0;
                    leaves[li].end_inline = blk_w;
                    leaves[li].first_inline_end = blk_w;
                    leaves[li].last_inline_end = blk_w;
                    leaves[li].line_w = base_lh;
                    leaves[li].is_multiline = false;
                    leaves[li].placed = true;
                }
                cur_inline = 0.0;
                continue;
            }
            const txt = if (leaves[li].is_pseudo) leaves[li].pseudo_text else ctx.doc.nodes.items[@as(usize, leaves[li].dom_node)].text_content;
            if (leaves[li].word_count == 0) {
                if (txt.len > 0 && cur_inline > 0.0) {
                    pending_space = true;
                }
                continue;
            }
            const fsz = leaves[li].fsz;
            const lh = if (leaves[li].line_w > 0.0) leaves[li].line_w else base_lh;
            if (leaves[li].word_count == 1) {
                const sp_adv: f32 = if (!td_isAhemForDom(ctx, leaves[li].style_dom) && fsz >= 14.0) (fsz * 0.75) else fsz;
                let sp_w: f32 = if (cur_inline > 0.0 && (pending_space || leaves[li].has_leading_ws)) sp_adv else 0.0;
                let atomic_w: f32 = leaves[li].first_word_h;
                if (!leaves[li].has_trailing_ws) {
                    let lk: usize = li + 1;
                    while (lk < leaf_count) : (lk += 1) {
                        if (leaves[lk].is_br || leaves[lk].is_block) break;
                        if (leaves[lk].word_count == 0) {
                            const ltxt = if (leaves[lk].is_pseudo) leaves[lk].pseudo_text else ctx.doc.nodes.items[@as(usize, leaves[lk].dom_node)].text_content;
                            if (ltxt.len > 0) break;
                            continue;
                        }
                        if (leaves[lk].has_leading_ws) break;
                        atomic_w += leaves[lk].first_word_h;
                        if (leaves[lk].word_count > 1 || leaves[lk].has_trailing_ws) break;
                    }
                }
                if (cur_inline > 0.0 && cur_inline + sp_w + atomic_w > avail_inline + 0.5) {
                    if (leaves[li].parent_inline_idx >= 0) {
                        const seed_c_idx: u32 = if (is_multicol && lines_per_col > 0) (line_idx / lines_per_col) else 0;
                        const seed_r_idx: u32 = if (is_multicol && lines_per_col > 0) (line_idx % lines_per_col) else line_idx;
                        const seed_col_x: f32 = b_cb.x + @as(f32, @floatFromInt(seed_c_idx)) * col_stride;
                        const seed_x = if (block_is_rtl) (seed_col_x + avail_inline - cur_inline) else (seed_col_x + cur_inline);
                        const seed_y = b_cb.y + @as(f32, @floatFromInt(seed_r_idx)) * lh;
                        td_hifcSeedInlineStartFrag(
                            inlines[0..64],
                            inline_count,
                            leaves[li].parent_inline_idx,
                            line_idx,
                            LayoutRect{ x: seed_x, y: seed_y, width: 0.0, height: lh },
                        );
                    }
                    if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                        line_used[@as(usize, line_idx)] = cur_inline;
                    }
                    line_idx += 1;
                    cur_inline = 0.0;
                    sp_w = 0.0;
                }
                const s_in = cur_inline + sp_w;
                const e_in = s_in + leaves[li].first_word_h;
                leaves[li].start_line = line_idx;
                leaves[li].end_line = line_idx;
                leaves[li].start_inline = s_in;
                leaves[li].end_inline = e_in;
                leaves[li].first_inline_end = e_in;
                leaves[li].last_inline_end = e_in;
                leaves[li].is_multiline = false;
                leaves[li].placed = true;
                cur_inline = e_in;
                if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                    line_used[@as(usize, line_idx)] = cur_inline;
                }
                pending_space = leaves[li].has_trailing_ws;
            } else {
                const sp_adv: f32 = if (!td_isAhemForDom(ctx, leaves[li].style_dom) && fsz >= 14.0) (fsz * 0.75) else fsz;
                let sp_w: f32 = if (cur_inline > 0.0 && (pending_space || leaves[li].has_leading_ws)) sp_adv else 0.0;
                if (cur_inline > 0.0 && cur_inline + sp_w + leaves[li].first_word_h > avail_inline + 0.5) {
                    if (leaves[li].parent_inline_idx >= 0) {
                        const seed_c_idx: u32 = if (is_multicol && lines_per_col > 0) (line_idx / lines_per_col) else 0;
                        const seed_r_idx: u32 = if (is_multicol && lines_per_col > 0) (line_idx % lines_per_col) else line_idx;
                        const seed_col_x: f32 = b_cb.x + @as(f32, @floatFromInt(seed_c_idx)) * col_stride;
                        const seed_x = if (block_is_rtl) (seed_col_x + avail_inline - cur_inline) else (seed_col_x + cur_inline);
                        const seed_y = b_cb.y + @as(f32, @floatFromInt(seed_r_idx)) * lh;
                        td_hifcSeedInlineStartFrag(
                            inlines[0..64],
                            inline_count,
                            leaves[li].parent_inline_idx,
                            line_idx,
                            LayoutRect{ x: seed_x, y: seed_y, width: 0.0, height: lh },
                        );
                    }
                    if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                        line_used[@as(usize, line_idx)] = cur_inline;
                    }
                    line_idx += 1;
                    cur_inline = 0.0;
                    sp_w = 0.0;
                }
                const start_l = line_idx;
                const start_in = cur_inline + sp_w;
                let first_in_end: f32 = start_in;
                let wi: u32 = 0;
                let ti: usize = 0;
                while (ti < txt.len) {
                    while (ti < txt.len && td_vifcIsAsciiWs(txt[ti])) : (ti += 1) {}
                    if (ti >= txt.len) break;
                    let next_ti: usize = ti;
                    const g = td_vifcCountWordGlyphs(txt, ti, &next_ti);
                    const ww = @as(f32, @floatFromInt(g)) * sp_adv;
                    let w_sp: f32 = if (wi == 0) sp_w else if (cur_inline > 0.0) sp_adv else 0.0;
                    if (cur_inline > 0.0 && cur_inline + w_sp + ww > avail_inline + 0.5) {
                        if (line_idx == start_l) {
                            first_in_end = cur_inline;
                        }
                        if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                            line_used[@as(usize, line_idx)] = cur_inline;
                        }
                        line_idx += 1;
                        cur_inline = 0.0;
                        w_sp = 0.0;
                    }
                    cur_inline += w_sp + ww;
                    if (line_idx == start_l) {
                        first_in_end = cur_inline;
                    }
                    wi += 1;
                    ti = next_ti;
                }
                if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                    line_used[@as(usize, line_idx)] = cur_inline;
                }
                leaves[li].start_line = start_l;
                leaves[li].end_line = line_idx;
                leaves[li].start_inline = start_in;
                leaves[li].end_inline = cur_inline;
                leaves[li].first_inline_end = first_in_end;
                leaves[li].last_inline_end = cur_inline;
                leaves[li].is_multiline = (line_idx > start_l);
                leaves[li].placed = true;
                pending_space = leaves[li].has_trailing_ws;
            }
        }

        let is_flat_ifc_measured = false;
        if (bi < ctx.lbox_to_box.items.len) {
            const b_bid = ctx.lbox_to_box.items[bi];
            if (b_bid != NULL_BOX_ID && @as(usize, b_bid) < ctx.box_flat_ifc_flex.items.len) {
                is_flat_ifc_measured = (ctx.box_flat_ifc_flex.items[@as(usize, b_bid)] != NULL_TAFFY_NODE);
            }
        }
        const total_lines: u32 = if (leaf_count > 0 && leaves[leaf_count - 1].is_block && line_idx > 0 && cur_inline == 0.0) line_idx else (line_idx + 1);
        if (!is_multicol && !is_flat_ifc_measured && b_lbox.dom_node != NULL_DOM_NODE && bcv.box.height.kind == .Auto) {
            const new_ch = @as(f32, @floatFromInt(total_lines)) * base_lh;
            const dh = new_ch - b_cb.height;
            if (@abs(dh) > 0.5 && new_ch > 0.0) {
                let mb = *layout_tree.boxes.items[bi];
                mb.border_box.height = @max(0.0, mb.border_box.height + dh);
                mb.padding_box.height = @max(0.0, mb.padding_box.height + dh);
                mb.content_box.height = @max(0.0, mb.content_box.height + dh);
                const p_id = mb.parent;
                if (layout_tree.isValidBox(p_id)) {
                    let sib = mb.next_sibling;
                    let sguard: u32 = 0;
                    while (layout_tree.isValidBox(sib) && sguard < 512) : (sguard += 1) {
                        const sbox = layout_tree.boxes.items[@as(usize, sib)];
                        const next_s = sbox.next_sibling;
                        // For in-flow siblings with negative margin-top, compare against their
                        // un-pulled position (`border_box.y - margin.top`) so siblings following
                        // an expanded IFC block still shift downward.
                        const sib_check_y = if (!sbox.is_out_of_flow && sbox.margin.top < 0.0)
                            (sbox.border_box.y - sbox.margin.top)
                        else
                            sbox.border_box.y;
                        if (!sbox.is_fixed && sib_check_y >= b_lbox.border_box.bottom() - 0.5) {
                            let should_shift = !sbox.is_out_of_flow;
                            if (!should_shift && sbox.dom_node != NULL_DOM_NODE) {
                                if (scv := td_getComputedValues(ctx.styles, sbox.dom_node)) {
                                    should_shift = (scv.position.top.kind == .Auto && scv.position.bottom.kind == .Auto);
                                }
                            }
                            if (should_shift) {
                                td_shiftSubtreeXY(layout_tree, sib, 0.0, dh, 0);
                            }
                        }
                        sib = next_s;
                    }
                }
            }
        }

        const mirror_rtl = td_ifcShouldMirrorRtl(ctx, bcv, leaves[0..leaf_count], leaf_count);
        const align_right = if (block_is_rtl)
            (!mirror_rtl && (block_ta == .Start || block_ta == .Right || block_ta == .Justify))
        else
            (block_ta == .Right || block_ta == .End);
        const align_center = (block_ta == .Center);
        li = 0;
        while (li < leaf_count) : (li += 1) {
            if (!leaves[li].placed) continue;
            const lf = leaves[li];
            const lh = if (lf.line_w > 0.0) lf.line_w else base_lh;
            const start_c_idx: u32 = if (is_multicol && lines_per_col > 0) (lf.start_line / lines_per_col) else 0;
            const start_r_idx: u32 = if (is_multicol && lines_per_col > 0) (lf.start_line % lines_per_col) else lf.start_line;
            const end_c_idx: u32 = if (is_multicol && lines_per_col > 0) (lf.end_line / lines_per_col) else 0;
            const end_r_idx: u32 = if (is_multicol && lines_per_col > 0) (lf.end_line % lines_per_col) else lf.end_line;
            const start_col_x: f32 = b_cb.x + @as(f32, @floatFromInt(start_c_idx)) * col_stride;
            const end_col_x: f32 = b_cb.x + @as(f32, @floatFromInt(end_c_idx)) * col_stride;
            const start_ly = b_cb.y + @as(f32, @floatFromInt(start_r_idx)) * lh;
            const end_ly = b_cb.y + @as(f32, @floatFromInt(end_r_idx)) * lh;

            let leaf_rect = LayoutRect{ x: start_col_x, y: start_ly, width: 0.0, height: lh };
            let f_frag = leaf_rect;
            let l_frag = leaf_rect;

            if (lf.is_block) {
                const cur_bb = layout_tree.boxes.items[@as(usize, lf.box_id)].border_box;
                const blk_w = @max(0.0, cur_bb.width);
                const blk_h = @max(0.0, cur_bb.height);
                const blk_x = if (block_is_rtl) (start_col_x + avail_inline - blk_w) else start_col_x;
                const blk_y = start_ly;
                if (blk_w > 0.0 || blk_h > 0.0) {
                    const dx = blk_x - cur_bb.x;
                    const dy = blk_y - cur_bb.y;
                    if (@abs(dx) > 0.01 || @abs(dy) > 0.01) {
                        td_shiftSubtreeXY(layout_tree, lf.box_id, dx, dy, 0);
                    }
                }
                leaf_rect = LayoutRect{
                    x: blk_x,
                    y: blk_y,
                    width: blk_w,
                    height: blk_h,
                    visible: cur_bb.visible,
                };
                if (!lf.is_multiline) {
                    f_frag = leaf_rect;
                    l_frag = leaf_rect;
                } else {
                    f_frag = LayoutRect{ x: blk_x, y: start_ly, width: blk_w, height: base_lh, visible: cur_bb.visible };
                    l_frag = LayoutRect{ x: if (block_is_rtl) (end_col_x + avail_inline - blk_w) else end_col_x, y: end_ly, width: blk_w, height: base_lh, visible: cur_bb.visible };
                }
            } else if (!lf.is_multiline) {
                const used_l = if (lf.start_line < 64) line_used[@as(usize, lf.start_line)] else avail_inline;
                const seg_w = @max(0.0, lf.end_inline - lf.start_inline);
                const lx: f32 = if (mirror_rtl)
                    (start_col_x + avail_inline - lf.end_inline)
                else if (align_center)
                    (start_col_x + lf.start_inline + @max(0.0, avail_inline - used_l) * 0.5)
                else if (align_right)
                    (start_col_x + lf.start_inline + @max(0.0, avail_inline - used_l))
                else
                    (start_col_x + lf.start_inline);
                leaf_rect = LayoutRect{
                    x: lx,
                    y: start_ly,
                    width: seg_w,
                    height: lh,
                };
                f_frag = leaf_rect;
                l_frag = leaf_rect;
            } else {
                const fw = @max(0.0, lf.first_inline_end - lf.start_inline);
                const lw = @max(0.0, lf.last_inline_end);
                const f_used = if (lf.start_line < 64) line_used[@as(usize, lf.start_line)] else avail_inline;
                const l_used = if (lf.end_line < 64) line_used[@as(usize, lf.end_line)] else avail_inline;
                const f_shift = if (mirror_rtl) 0.0 else if (align_center) (@max(0.0, avail_inline - f_used) * 0.5) else if (align_right) @max(0.0, avail_inline - f_used) else 0.0;
                const l_shift = if (mirror_rtl) 0.0 else if (align_center) (@max(0.0, avail_inline - l_used) * 0.5) else if (align_right) @max(0.0, avail_inline - l_used) else 0.0;
                f_frag = LayoutRect{
                    x: if (mirror_rtl) (start_col_x + avail_inline - lf.first_inline_end) else (start_col_x + lf.start_inline + f_shift),
                    y: start_ly,
                    width: fw,
                    height: lh,
                };
                l_frag = LayoutRect{
                    x: if (mirror_rtl) (end_col_x + avail_inline - lf.last_inline_end) else (end_col_x + l_shift),
                    y: end_ly,
                    width: lw,
                    height: lh,
                };
                if (start_c_idx == end_c_idx) {
                    const span_lines = @as(f32, @floatFromInt(lf.end_line - lf.start_line + 1));
                    leaf_rect = LayoutRect{
                        x: start_col_x,
                        y: start_ly,
                        width: avail_inline,
                        height: span_lines * lh,
                    };
                } else {
                    leaf_rect = LayoutRect{
                        x: start_col_x,
                        y: b_cb.y,
                        width: @max(0.0, (end_col_x + avail_inline) - start_col_x),
                        height: b_cb.height,
                    };
                }
            }

            let leaf_rel_dx: f32 = 0.0;
            let leaf_rel_dy: f32 = 0.0;
            if (!lf.is_block) {
                let rel_anc = lf.parent_inline_idx;
                let rel_guard: u32 = 0;
                while (rel_anc >= 0 && @as(usize, @intCast(rel_anc)) < inline_count && rel_guard < 64) : (rel_guard += 1) {
                    const rai: usize = @intCast(rel_anc);
                    const rdom = inlines[rai].owner_dom_node;
                    if (rdom != NULL_DOM_NODE) {
                        if (acv := td_getComputedValues(ctx.styles, rdom)) {
                            if (acv.position.position == .Relative) {
                                const rel = td_computeRelativeOffsets(acv, b_cb.width, if (bcv.box.height.kind != .Auto) b_cb.height else null);
                                leaf_rel_dx += rel.dx;
                                leaf_rel_dy += rel.dy;
                            }
                        }
                    }
                    rel_anc = inlines[rai].parent_inline_idx;
                }
                if (leaf_rel_dx != 0.0 || leaf_rel_dy != 0.0) {
                    leaf_rect.x += leaf_rel_dx;
                    leaf_rect.y += leaf_rel_dy;
                    f_frag.x += leaf_rel_dx;
                    f_frag.y += leaf_rel_dy;
                    l_frag.x += leaf_rel_dx;
                    l_frag.y += leaf_rel_dy;
                }
            }

            if (!lf.is_block && !lf.is_pseudo) {
                let lb = *layout_tree.boxes.items[@as(usize, lf.box_id)];
                leaf_rect.visible = lb.border_box.visible;
                lb.border_box = leaf_rect;
                lb.padding_box = leaf_rect;
                lb.content_box = leaf_rect;
            }

            let anc_idx = lf.parent_inline_idx;
            let aguard: u32 = 0;
            while (anc_idx >= 0 && @as(usize, @intCast(anc_idx)) < inline_count && aguard < 64) : (aguard += 1) {
                const ai: usize = @intCast(anc_idx);
                if (!inlines[ai].has_frag) {
                    inlines[ai].has_frag = true;
                    inlines[ai].first_line = lf.start_line;
                    inlines[ai].last_line = lf.end_line;
                    inlines[ai].first_frag = f_frag;
                    inlines[ai].last_frag = l_frag;
                    inlines[ai].min_x = leaf_rect.x;
                    inlines[ai].min_y = leaf_rect.y;
                    inlines[ai].max_r = leaf_rect.right();
                    inlines[ai].max_b = leaf_rect.bottom();
                } else {
                    if (lf.start_line < inlines[ai].first_line) {
                        inlines[ai].first_line = lf.start_line;
                        inlines[ai].first_frag = f_frag;
                    } else if (lf.start_line == inlines[ai].first_line) {
                        inlines[ai].first_frag = td_vifcUnionRect(inlines[ai].first_frag, f_frag);
                    }
                    if (lf.end_line > inlines[ai].last_line) {
                        inlines[ai].last_line = lf.end_line;
                        inlines[ai].last_frag = l_frag;
                    } else if (lf.end_line == inlines[ai].last_line) {
                        inlines[ai].last_frag = td_vifcUnionRect(inlines[ai].last_frag, l_frag);
                    }
                    if (leaf_rect.x < inlines[ai].min_x) inlines[ai].min_x = leaf_rect.x;
                    if (leaf_rect.y < inlines[ai].min_y) inlines[ai].min_y = leaf_rect.y;
                    if (leaf_rect.right() > inlines[ai].max_r) inlines[ai].max_r = leaf_rect.right();
                    if (leaf_rect.bottom() > inlines[ai].max_b) inlines[ai].max_b = leaf_rect.bottom();
                }
                anc_idx = inlines[ai].parent_inline_idx;
            }
            if (is_multicol && lf.parent_inline_idx < 0 && lf.dom_node != NULL_DOM_NODE) {
                let oi: usize = 0;
                while (oi < inline_count) : (oi += 1) {
                    if (inlines[oi].is_rel_cb && inlines[oi].owner_dom_node != NULL_DOM_NODE && td_vifcDomIsDescendantOf(ctx.doc, lf.dom_node, inlines[oi].owner_dom_node)) {
                        td_vifcUnionLeafIntoInline(&inlines[oi], lf.start_line, lf.end_line, leaf_rect, f_frag, l_frag);
                    }
                }
            }
        }

        let ii: usize = 0;
        while (ii < inline_count) : (ii += 1) {
            if (!inlines[ii].has_frag) continue;
            const span = inlines[ii];
            const ib_rect = LayoutRect{
                x: span.min_x,
                y: span.min_y,
                width: @max(0.0, span.max_r - span.min_x),
                height: @max(0.0, span.max_b - span.min_y),
                visible: layout_tree.boxes.items[@as(usize, span.box_id)].border_box.visible,
            };
            {
                let ib = *layout_tree.boxes.items[@as(usize, span.box_id)];
                ib.border_box = ib_rect;
                ib.padding_box = ib_rect;
                ib.content_box = ib_rect;
            }
            if (span.is_rel_cb) {
                const inl_pad = layout_tree.boxes.items[@as(usize, span.box_id)].padding;
                let merged_first_line = span.first_line;
                let merged_last_line = span.last_line;
                let f_frag_cb = span.first_frag;
                let l_frag_cb = span.last_frag;
                if (span.owner_dom_node != NULL_DOM_NODE) {
                    let oj: usize = 0;
                    while (oj < inline_count) : (oj += 1) {
                        if (oj == ii || !inlines[oj].has_frag) continue;
                        if (inlines[oj].owner_dom_node != span.owner_dom_node) continue;
                        if (inlines[oj].first_line < merged_first_line) {
                            merged_first_line = inlines[oj].first_line;
                            f_frag_cb = inlines[oj].first_frag;
                        } else if (inlines[oj].first_line == merged_first_line) {
                            f_frag_cb = td_vifcUnionRect(f_frag_cb, inlines[oj].first_frag);
                        }
                        if (inlines[oj].last_line > merged_last_line) {
                            merged_last_line = inlines[oj].last_line;
                            l_frag_cb = inlines[oj].last_frag;
                        } else if (inlines[oj].last_line == merged_last_line) {
                            l_frag_cb = td_vifcUnionRect(l_frag_cb, inlines[oj].last_frag);
                        }
                    }
                }
                if (is_multicol && lines_per_col > 0) {
                    // Un-fragment multicol line coordinates back into the stitched single-column
                    // flow space so td_computeInlineCbRect computes the full-height inline CB.
                    const f_c_idx: u32 = merged_first_line / lines_per_col;
                    const l_c_idx: u32 = merged_last_line / lines_per_col;
                    f_frag_cb.x -= @as(f32, @floatFromInt(f_c_idx)) * col_stride;
                    f_frag_cb.y = b_cb.y + @as(f32, @floatFromInt(merged_first_line)) * base_lh;
                    l_frag_cb.x -= @as(f32, @floatFromInt(l_c_idx)) * col_stride;
                    l_frag_cb.y = b_cb.y + @as(f32, @floatFromInt(merged_last_line)) * base_lh;
                }
                const cb_rect = td_computeInlineCbRect(
                    f_frag_cb,
                    l_frag_cb,
                    inl_pad.left,
                    inl_pad.right,
                    inl_pad.top,
                    inl_pad.bottom,
                    block_is_rtl,
                    false,
                );
                td_vifcRepositionAbsDescendants(ctx, layout_tree, span.box_id, cb_rect, 0);
            }
        }
    }
    td_hifcFinalizeFragments(ctx, layout_tree, raw_inline_frags.items, raw_text_frags.items);
}
