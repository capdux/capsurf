// src/render/paint/text_bidi.cp
// BiDi paragraph/inline reordering & painting, pseudo list-item markers,
// inline scaled X advancement, skrifa vector webfont rasterization (gated on
// `BuildProfile.ENABLE_PAINTER_ADVANCED`), and text-node content & decoration painting.

import * as BuildProfile from "../../build_profile.cp";
import { Document, NodeData, NodeType, NodeId, NULL_NODE } from "../../dom/dom.cp";
import { ComputedStyle, ResolvedPaintStyle, CssPosition, CssTextAlign, Visibility, BgGradientKind, FloatMode, ListStyleType, ListStylePosition, WhiteSpace, DisplayInside, CssFontVariantCaps, PROP_DISPLAY, PROP_LIST_STYLE_TYPE, formatListMarker } from "../../css/cascade.cp";
import { getLoadedWebfontBytes } from "../../css/webfont_metrics.cp";
import * as skrifa from "skrifa";
import {
    Direction,
    UnicodeBidi,
    CP_LRE,
    CP_RLE,
    CP_PDF,
    CP_LRO,
    CP_RLO,
    CP_LRI,
    CP_RLI,
    CP_FSI,
    CP_PDI,
    decodeUtf8Next,
    isBidiFormatControl,
    textHasBidiSignal,
    resolveParagraphFirstStrong,
    bidiMirrorChar,
    reorderVisual,
    reorderVisualWithLevels,
} from "../../css/bidi.cp";
import { Rect, LayoutTree } from "../../layout/layout.cp";
import { CssColor } from "cap:css";
import { ManagedVec } from "cap:col";
import {
    Canvas,
    ClipRect,
    ScreenshotOptions,
    pt_getTextRunFragments,
    fillNonAsciiGlyph8x8,
    getAsciiGlyph8x8,
    scaleColorAlpha,
    countUtf8Cols,
} from "./canvas.cp";

fn findLastTextRect(doc: *const Document, styles: []const ComputedStyle, rects: []const Rect, node_id: NodeId): Rect? {
    let last: Rect? = null;
    let ch = doc.nodes.items[@as(usize, node_id)].first_child;
    while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, ch)];
        if (cn.node_type == NodeType.Text) {
            const trimmed = std.mem.trim(u8, cn.text_content, " \t\r\n");
            if (trimmed.len > 0 && @as(usize, ch) < rects.len && rects[@as(usize, ch)].visible) {
                last = rects[@as(usize, ch)];
            }
        } else if (cn.node_type == NodeType.Element) {
            if (@as(usize, ch) < styles.len && styles[@as(usize, ch)].display.isNone()) {
                ch = cn.next_sibling;
                continue;
            }
            if (tr := findLastTextRect(doc, styles, rects, ch)) {
                last = tr;
            }
        }
        ch = cn.next_sibling;
    }
    return last;
}

pub fn findFirstTextRect(doc: *const Document, styles: []const ComputedStyle, rects: []const Rect, node_id: NodeId): Rect? {
    let ch = doc.nodes.items[@as(usize, node_id)].first_child;
    while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, ch)];
        if (cn.node_type == NodeType.Text) {
            const trimmed = std.mem.trim(u8, cn.text_content, " \t\r\n");
            if (trimmed.len > 0 && @as(usize, ch) < rects.len && rects[@as(usize, ch)].visible) {
                return rects[@as(usize, ch)];
            }
        } else if (cn.node_type == NodeType.Element) {
            if (@as(usize, ch) < styles.len) {
                const cst = &styles[@as(usize, ch)];
                if (cst.display.isNone()) {
                    ch = cn.next_sibling;
                    continue;
                }
                if (cst.display.isInlineBlock() && cst.overflow_y == .Visible) {
                    if (tr := findLastTextRect(doc, styles, rects, ch)) {
                        return tr;
                    }
                }
            }
            if (tr := findFirstTextRect(doc, styles, rects, ch)) {
                return tr;
            }
        }
        ch = cn.next_sibling;
    }
    return null;
}

pub struct BidiCharItem {
    cp: u32 = 0,
    color: CssColor = CssColor.rgb(0, 0, 0),
    font_size: f32 = 16.0,
    visible: bool = true,
    is_ahem: bool = false,
    spacer_w: f32 = 0.0,
}

pub fn isSimpleLtrAsciiText(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        const is_alpha = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
        const is_ws = (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n');
        if (!is_alpha && !is_ws) return false;
    }
    return true;
}

fn findEnclosingShadowHostForBidi(doc: *const Document, node_id: NodeId): NodeId {
    let cur = doc.nodes.items[@as(usize, node_id)].parent;
    let hops: usize = 0;
    while (cur != NULL_NODE && @as(usize, cur) < doc.nodes.items.len && hops < 64) : (hops += 1) {
        const cn = &doc.nodes.items[@as(usize, cur)];
        if (cn.node_type == NodeType.Document && std.mem.eql(u8, cn.tag_name, "#shadow-root")) {
            return cn.parent;
        }
        cur = cn.parent;
    }
    return NULL_NODE;
}

fn hasSlotAssignedNodesForBidi(doc: *const Document, slot_id: NodeId): NodeId {
    if (slot_id == NULL_NODE || @as(usize, slot_id) >= doc.nodes.items.len) return NULL_NODE;
    const node = &doc.nodes.items[@as(usize, slot_id)];
    if (node.node_type != NodeType.Element || !node.hasTag("slot")) return NULL_NODE;
    const host_id = findEnclosingShadowHostForBidi(doc, slot_id);
    if (host_id == NULL_NODE || @as(usize, host_id) >= doc.nodes.items.len) return NULL_NODE;
    let lch = doc.nodes.items[@as(usize, host_id)].first_child;
    while (lch != NULL_NODE && @as(usize, lch) < doc.nodes.items.len) {
        const lcn = &doc.nodes.items[@as(usize, lch)];
        if ((lcn.node_type == NodeType.Element || lcn.node_type == NodeType.Text) && doc.resolveFlatTreeParent(lch) == slot_id) {
            return host_id;
        }
        lch = lcn.next_sibling;
    }
    return NULL_NODE;
}

fn firstFlatChildContainerForBidi(doc: *const Document, node_id: NodeId): NodeId {
    const node = &doc.nodes.items[@as(usize, node_id)];
    if (node.node_type == NodeType.Element && node.shadow_root != NULL_NODE && @as(usize, node.shadow_root) < doc.nodes.items.len) {
        return node.shadow_root;
    }
    return node_id;
}

fn subtreeNeedsBidiReorder(doc: *const Document, styles: []const ComputedStyle, node_id: NodeId, block_is_rtl: bool, depth: usize): bool {
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len || depth > 48) return false;
    const slot_host = hasSlotAssignedNodesForBidi(doc, node_id);
    const container_id = if (slot_host != NULL_NODE) slot_host else firstFlatChildContainerForBidi(doc, node_id);
    let ch = doc.nodes.items[@as(usize, container_id)].first_child;
    while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, ch)];
        if (slot_host != NULL_NODE) {
            if (!((cn.node_type == NodeType.Element || cn.node_type == NodeType.Text) && doc.resolveFlatTreeParent(ch) == node_id)) {
                ch = cn.next_sibling;
                continue;
            }
        }
        if (cn.node_type == NodeType.Text) {
            if (!isSimpleLtrAsciiText(cn.text_content)) return true;
        } else if (cn.node_type == NodeType.Element) {
            const cst = &styles[@as(usize, ch)];
            if (!isBlockOrOutOfFlowForBidi(cn, cst)) {
                const is_override = (cst.unicode_bidi == UnicodeBidi.BidiOverride || cst.unicode_bidi == UnicodeBidi.IsolateOverride || cst.unicode_bidi == UnicodeBidi.Plaintext);
                if (is_override || cst.is_dir_auto || (block_is_rtl && cst.unicode_bidi != UnicodeBidi.Normal)) return true;
                if (subtreeNeedsBidiReorder(doc, styles, ch, block_is_rtl, depth + 1)) return true;
            }
        }
        ch = cn.next_sibling;
    }
    return false;
}

pub fn isBlockOrOutOfFlowForBidi(node: *const NodeData, st: *const ComputedStyle): bool {
    if (st.display.isNone()) return true;
    if (st.display.isContents() || (node.hasTag("slot") && st.weights[PROP_DISPLAY] == 0)) return false;
    if (st.position == CssPosition.Absolute || st.position == CssPosition.Fixed) return true;
    if (st.float_mode != FloatMode.None) return true;
    if (!st.display.isInline()) return true;
    if (st.display.isInlineBlock() || st.display.isTable()) return true;
    if (node.hasTag("img") || node.hasTag("svg") || node.hasTag("canvas") || node.hasTag("input") || node.hasTag("textarea") || node.hasTag("select") || node.hasTag("button") || node.hasTag("iframe")) return true;
    return false;
}

fn subtreeHasInlineBidiSignal(doc: *const Document, styles: []const ComputedStyle, node_id: NodeId, depth: usize): bool {
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len || depth > 48) return false;
    const slot_host = hasSlotAssignedNodesForBidi(doc, node_id);
    const container_id = if (slot_host != NULL_NODE) slot_host else firstFlatChildContainerForBidi(doc, node_id);
    let ch = doc.nodes.items[@as(usize, container_id)].first_child;
    while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, ch)];
        if (slot_host != NULL_NODE) {
            if (!((cn.node_type == NodeType.Element || cn.node_type == NodeType.Text) && doc.resolveFlatTreeParent(ch) == node_id)) {
                ch = cn.next_sibling;
                continue;
            }
        }
        if (cn.node_type == NodeType.Text) {
            if (textHasBidiSignal(cn.text_content)) return true;
        } else if (cn.node_type == NodeType.Element) {
            const cst = &styles[@as(usize, ch)];
            if (!isBlockOrOutOfFlowForBidi(cn, cst)) {
                if (cst.direction == Direction.Rtl || cst.unicode_bidi != UnicodeBidi.Normal || cst.is_dir_auto) {
                    return true;
                }
                if (subtreeHasInlineBidiSignal(doc, styles, ch, depth + 1)) return true;
            }
        }
        ch = cn.next_sibling;
    }
    return false;
}

fn hasDirectInlineText(doc: *const Document, styles: []const ComputedStyle, node_id: NodeId, depth: usize): bool {
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len || depth > 48) return false;
    const slot_host = hasSlotAssignedNodesForBidi(doc, node_id);
    const container_id = if (slot_host != NULL_NODE) slot_host else firstFlatChildContainerForBidi(doc, node_id);
    let ch = doc.nodes.items[@as(usize, container_id)].first_child;
    while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, ch)];
        if (slot_host != NULL_NODE) {
            if (!((cn.node_type == NodeType.Element || cn.node_type == NodeType.Text) && doc.resolveFlatTreeParent(ch) == node_id)) {
                ch = cn.next_sibling;
                continue;
            }
        }
        if (cn.node_type == NodeType.Text && cn.text_content.len > 0) {
            return true;
        } else if (cn.node_type == NodeType.Element) {
            const cst = &styles[@as(usize, ch)];
            if (!isBlockOrOutOfFlowForBidi(cn, cst)) {
                if (hasDirectInlineText(doc, styles, ch, depth + 1)) return true;
            }
        }
        ch = cn.next_sibling;
    }
    return false;
}

pub fn needsBidiParagraphPaint(doc: *const Document, styles: []const ComputedStyle, block_id: NodeId): bool {
    const node = &doc.nodes.items[@as(usize, block_id)];
    if (node.node_type != NodeType.Element) return false;
    const st = &styles[@as(usize, block_id)];
    if (st.display.isNone() || st.display.isInline() || st.display.isContents() || (node.hasTag("slot") && st.weights[PROP_DISPLAY] == 0)) return false;
    if (st.writing_mode.isVertical()) return false;
    if (node.hasTag("svg") || node.hasTag("input") || node.hasTag("textarea") || node.hasTag("script") || node.hasTag("style")) return false;
    if (!hasDirectInlineText(doc, styles, block_id, 0)) return false;
    if (st.unicode_bidi == UnicodeBidi.BidiOverride || st.unicode_bidi == UnicodeBidi.IsolateOverride || st.unicode_bidi == UnicodeBidi.Plaintext) {
        return true;
    }
    if (st.direction == Direction.Rtl) {
        return subtreeNeedsBidiReorder(doc, styles, block_id, true, 0);
    }
    if (subtreeHasInlineBidiSignal(doc, styles, block_id, 0)) {
        return subtreeNeedsBidiReorder(doc, styles, block_id, false, 0);
    }
    const st_inline_li = !st.display.is_keyword && st.display.pair.outside == .Inline && st.display.pair.inside == .Flow;
    if ((st.display.isListItem() || (node.hasTag("li") && st.weights[PROP_DISPLAY] == 0)) && (st.list_style_position == ListStylePosition.Inside || st_inline_li)) {
        let mbuf: [128]u8 = undefined;
        const mstr = formatListMarker(doc, styles, block_id, &mbuf);
        if (mstr.len > 0 && textHasBidiSignal(mstr)) return true;
    }
    if (st.has_before_content && st.before_content_len > 0) {
        let b_not_none = true;
        if (bd := st.before_display) {
            if (bd.isNone()) b_not_none = false;
        }
        if (b_not_none && textHasBidiSignal(st.before_content_buf[0..st.before_content_len])) return true;
    }
    return false;
}

pub fn isSlottedUnderBidiBlock(doc: *const Document, styles: []const ComputedStyle, text_id: NodeId): bool {
    let cur = text_id;
    let crossed_slot = false;
    let hops: usize = 0;
    while (cur != NULL_NODE && @as(usize, cur) < doc.nodes.items.len && hops < 48) : (hops += 1) {
        const dom_p = doc.nodes.items[@as(usize, cur)].parent;
        const flat_p = doc.resolveFlatTreeParent(cur);
        if (flat_p == NULL_NODE || @as(usize, flat_p) >= doc.nodes.items.len) return false;
        if (flat_p != dom_p) {
            crossed_slot = true;
        }
        const fp_node = &doc.nodes.items[@as(usize, flat_p)];
        if (fp_node.node_type == NodeType.Element && @as(usize, flat_p) < styles.len) {
            const fp_st = &styles[@as(usize, flat_p)];
            if (isBlockOrOutOfFlowForBidi(fp_node, fp_st)) {
                if (!crossed_slot) return false;
                return needsBidiParagraphPaint(doc, styles, flat_p);
            }
        }
        cur = flat_p;
    }
    return false;
}

fn findFirstVisibleTextRect(doc: *const Document, styles: []const ComputedStyle, rects: []const Rect, node_id: NodeId, depth: usize): Rect? {
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len || depth > 48) return null;
    let best: Rect? = null;
    const slot_host = hasSlotAssignedNodesForBidi(doc, node_id);
    const container_id = if (slot_host != NULL_NODE) slot_host else firstFlatChildContainerForBidi(doc, node_id);
    let ch = doc.nodes.items[@as(usize, container_id)].first_child;
    while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, ch)];
        if (slot_host != NULL_NODE) {
            if (!((cn.node_type == NodeType.Element || cn.node_type == NodeType.Text) && doc.resolveFlatTreeParent(ch) == node_id)) {
                ch = cn.next_sibling;
                continue;
            }
        }
        if (cn.node_type == NodeType.Text) {
            if (@as(usize, ch) < rects.len && rects[@as(usize, ch)].visible && rects[@as(usize, ch)].width > 0.0) {
                const rc = rects[@as(usize, ch)];
                if (b := best) {
                    if (rc.x < b.x) best = rc;
                } else {
                    best = rc;
                }
            }
        } else if (cn.node_type == NodeType.Element) {
            const cst = &styles[@as(usize, ch)];
            if (!isBlockOrOutOfFlowForBidi(cn, cst)) {
                if (found := findFirstVisibleTextRect(doc, styles, rects, ch, depth + 1)) {
                    if (b := best) {
                        if (found.x < b.x) best = found;
                    } else {
                        best = found;
                    }
                }
            }
        }
        ch = cn.next_sibling;
    }
    return best;
}

fn pushBidiItem(buf: []BidiCharItem, count: *usize, item: BidiCharItem) {
    if (count.* < buf.len) {
        buf[count.*] = item;
        count.* += 1;
    }
}

fn collectInlineBidiItems(
    doc: *const Document,
    styles: []const ComputedStyle,
    node_id: NodeId,
    parent_style_id: NodeId,
    group_opacity: f32,
    block_w: f32,
    vw: f32,
    vh: f32,
    buf: []BidiCharItem,
    count: *usize,
    depth: usize,
) {
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len || depth > 48) return;
    const slot_host = hasSlotAssignedNodesForBidi(doc, node_id);
    const container_id = if (slot_host != NULL_NODE) slot_host else firstFlatChildContainerForBidi(doc, node_id);
    let ch = doc.nodes.items[@as(usize, container_id)].first_child;
    while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, ch)];
        if (slot_host != NULL_NODE) {
            if (!((cn.node_type == NodeType.Element || cn.node_type == NodeType.Text) && doc.resolveFlatTreeParent(ch) == node_id)) {
                ch = cn.next_sibling;
                continue;
            }
        }
        if (cn.node_type == NodeType.Text) {
            const ps = &styles[@as(usize, parent_style_id)];
            const raw_fill = if (ps.has_text_fill_color) ps.text_fill_color else ps.color;
            const col = if (group_opacity < 1.0) scaleColorAlpha(raw_fill, group_opacity) else raw_fill;
            const vis = (ps.visibility == Visibility.Visible);
            const fsz = if (ps.font_size_px > 0.0) ps.font_size_px else 16.0;
            const is_ahem = (ps.hasFontFamily("ahem") || ps.webfont.is_ahem);
            let ti: usize = 0;
            while (ti < cn.text_content.len) {
                const cp = decodeUtf8Next(cn.text_content, &ti);
                pushBidiItem(buf, count, BidiCharItem {
                    cp: cp,
                    color: col,
                    font_size: fsz,
                    visible: vis,
                    is_ahem: is_ahem,
                });
            }
        } else if (cn.node_type == NodeType.Element) {
            const cst = &styles[@as(usize, ch)];
            if (isBlockOrOutOfFlowForBidi(cn, cst)) {
                ch = cn.next_sibling;
                continue;
            }
            const is_contents_box = cst.display.isContents() || (cn.hasTag("slot") && cst.weights[PROP_DISPLAY] == 0);
            const cf = if (cst.font_size_px > 0.0) cst.font_size_px else 16.0;
            const left_inset = if (is_contents_box) 0.0 else (cst.margin_left.resolvePx(block_w, cf, 16.0, vw, vh)
                + cst.border_left_width
                + cst.padding_left.resolvePx(block_w, cf, 16.0, vw, vh));
            const right_inset = if (is_contents_box) 0.0 else (cst.padding_right.resolvePx(block_w, cf, 16.0, vw, vh)
                + cst.border_right_width
                + cst.margin_right.resolvePx(block_w, cf, 16.0, vw, vh));
            if (left_inset > 0.0) {
                pushBidiItem(buf, count, BidiCharItem { cp: 0xE001, visible: false, spacer_w: left_inset });
            }
            const ub = if (is_contents_box) UnicodeBidi.Normal else cst.unicode_bidi;
            const is_rtl = cst.direction.isRtl();
            // Open directional formatting codes per CSS Writing Modes / HTML rendering spec
            if (ub == UnicodeBidi.Isolate) {
                const open_cp = if (is_rtl) CP_RLI else CP_LRI;
                pushBidiItem(buf, count, BidiCharItem { cp: open_cp, visible: false });
            } else if (ub == UnicodeBidi.IsolateOverride) {
                const iso_cp = if (is_rtl) CP_RLI else CP_LRI;
                const ov_cp = if (is_rtl) CP_RLO else CP_LRO;
                pushBidiItem(buf, count, BidiCharItem { cp: iso_cp, visible: false });
                pushBidiItem(buf, count, BidiCharItem { cp: ov_cp, visible: false });
            } else if (ub == UnicodeBidi.BidiOverride) {
                const ov_cp = if (is_rtl) CP_RLO else CP_LRO;
                pushBidiItem(buf, count, BidiCharItem { cp: ov_cp, visible: false });
            } else if (ub == UnicodeBidi.Embed) {
                const emb_cp = if (is_rtl) CP_RLE else CP_LRE;
                pushBidiItem(buf, count, BidiCharItem { cp: emb_cp, visible: false });
            }

            collectInlineBidiItems(doc, styles, ch, ch, group_opacity, block_w, vw, vh, buf, count, depth + 1);

            if (ub == UnicodeBidi.Isolate) {
                pushBidiItem(buf, count, BidiCharItem { cp: CP_PDI, visible: false });
            } else if (ub == UnicodeBidi.IsolateOverride) {
                pushBidiItem(buf, count, BidiCharItem { cp: CP_PDF, visible: false });
                pushBidiItem(buf, count, BidiCharItem { cp: CP_PDI, visible: false });
            } else if (ub == UnicodeBidi.BidiOverride || ub == UnicodeBidi.Embed) {
                pushBidiItem(buf, count, BidiCharItem { cp: CP_PDF, visible: false });
            }
            if (right_inset > 0.0) {
                pushBidiItem(buf, count, BidiCharItem { cp: 0xE001, visible: false, spacer_w: right_inset });
            }
        }
        ch = cn.next_sibling;
    }
}

fn measureBidiLineWidth(items: []const BidiCharItem, fsz: f32): f32 {
    const use_scaled = (fsz >= 14.0);
    const scaled_h = if (use_scaled) (fsz * 0.75) else 8.0;
    const scale = @max(1.0, scaled_h / 8.0);
    const step_x = if (use_scaled) (8.0 * scale) else 8.0;
    let total_w: f32 = 0.0;
    let i: usize = 0;
    while (i < items.len) : (i += 1) {
        const it = items[i];
        if (it.spacer_w > 0.0) {
            total_w += it.spacer_w;
            continue;
        }
        const cp = it.cp;
        if (cp == '\n' || cp == '\r' || cp == 0xFE0F || cp == 0xFE0E || isBidiFormatControl(cp)) {
            continue;
        }
        if (it.is_ahem) {
            total_w += it.font_size;
        } else {
            total_w += step_x;
        }
    }
    return total_w;
}

pub fn drawBidiParagraphLine(
    canvas: *Canvas,
    items: []const BidiCharItem,
    base_rtl: bool,
    start_x: f32,
    draw_y: f32,
    fsz: f32,
    clip: ClipRect?,
) {
    if (items.len == 0) return;
    let cps: [1024]u32 = [0; 1024];
    let order: [1024]usize = [0; 1024];
    let levels: [1024]u8 = [0; 1024];
    const n = @min(items.len, @as(usize, 1024));
    let i: usize = 0;
    while (i < n) : (i += 1) {
        cps[i] = items[i].cp;
    }
    const vis_n = reorderVisualWithLevels(cps[0..n], base_rtl, order[0..n], levels[0..n]);

    const use_scaled = (fsz >= 14.0);
    const scaled_h = if (use_scaled) (fsz * 0.75) else 8.0;
    const scale = @max(1.0, scaled_h / 8.0);
    const step_x = if (use_scaled) (8.0 * scale) else 8.0;
    let cursor_x = start_x;

    let k: usize = 0;
    while (k < vis_n) : (k += 1) {
        const orig_idx = order[k];
        const it = items[orig_idx];
        if (it.spacer_w > 0.0) {
            cursor_x += it.spacer_w;
            continue;
        }
        let cp = it.cp;
        if (cp == '\n' || cp == '\r' || cp == 0xFE0F || cp == 0xFE0E || isBidiFormatControl(cp)) {
            continue;
        }
        // UAX #9 L4: Mirror Bidi_Mirrored characters at odd (RTL) resolved embedding levels
        if ((levels[orig_idx] & 1) == 1) {
            cp = bidiMirrorChar(cp);
        }
        if (it.is_ahem) {
            const ahem_adv = it.font_size;
            if (it.visible && it.color.a > 0 && cp > 32) {
                const rx = @round(cursor_x);
                const rw = @round(cursor_x + ahem_adv) - rx;
                const ry = @round(draw_y);
                const rh = @round(draw_y + ahem_adv) - ry;
                canvas.fillRectClipped(rx, ry, rw, rh, it.color, clip);
            }
            cursor_x += ahem_adv;
            continue;
        }
        if (cp < 128) {
            const ch: u8 = @intCast(cp);
            if (it.visible && it.color.a > 0 && ch > 32 && ch < 127) {
                const glyph = getAsciiGlyph8x8(ch);
                if (use_scaled) {
                    let row: usize = 0;
                    while (row < 8) : (row += 1) {
                        const bits = glyph[row];
                        if (bits == 0) continue;
                        const gy0 = @as(i32, @intFromFloat(@floor(draw_y + @as(f32, @floatFromInt(row)) * scale)));
                        const gy1 = @max(gy0 + 1, @as(i32, @intFromFloat(@floor(draw_y + @as(f32, @floatFromInt(row + 1)) * scale))));
                        let col: usize = 0;
                        while (col < 8) : (col += 1) {
                            const shift: u3 = @intCast(7 - col);
                            if (((bits >> shift) & 1) == 1) {
                                const gx0 = @as(i32, @intFromFloat(@floor(cursor_x + @as(f32, @floatFromInt(col)) * scale)));
                                const gx1 = @max(gx0 + 1, @as(i32, @intFromFloat(@floor(cursor_x + @as(f32, @floatFromInt(col + 1)) * scale))));
                                let py = gy0;
                                while (py < gy1) : (py += 1) {
                                    if (c := clip) {
                                        if (py < c.y0 || py >= c.y1) continue;
                                    }
                                    let px = gx0;
                                    while (px < gx1) : (px += 1) {
                                        if (c := clip) {
                                            if (px < c.x0 || px >= c.x1) continue;
                                        }
                                        canvas.blendPixel(px, py, it.color);
                                    }
                                }
                            }
                        }
                    }
                } else {
                    const base_x = @as(i32, @intFromFloat(cursor_x));
                    const base_y = @as(i32, @intFromFloat(draw_y));
                    let row: usize = 0;
                    while (row < 8) : (row += 1) {
                        const bits = glyph[row];
                        let col: usize = 0;
                        while (col < 8) : (col += 1) {
                            const shift: u3 = @intCast(7 - col);
                            if (((bits >> shift) & 1) == 1) {
                                const px = base_x + @as(i32, @intCast(col));
                                const py = base_y + @as(i32, @intCast(row)) + 2;
                                if (c := clip) {
                                    if (px < c.x0 || px >= c.x1 || py < c.y0 || py >= c.y1) continue;
                                }
                                canvas.blendPixel(px, py, it.color);
                            }
                        }
                    }
                }
            }
            cursor_x += step_x;
        } else {
            if (it.visible && it.color.a > 0 && (cp == 0x2022 || cp == 0x25E6 || cp == 0x25AA)) {
                let gbuf: [8]u8 = [0, 0, 0, 0, 0, 0, 0, 0];
                fillNonAsciiGlyph8x8(cp, &gbuf);
                if (use_scaled) {
                    let row: usize = 0;
                    while (row < 8) : (row += 1) {
                        const bits = gbuf[row];
                        if (bits == 0) continue;
                        const gy0 = @as(i32, @intFromFloat(@floor(draw_y + @as(f32, @floatFromInt(row)) * scale)));
                        const gy1 = @max(gy0 + 1, @as(i32, @intFromFloat(@floor(draw_y + @as(f32, @floatFromInt(row + 1)) * scale))));
                        let col: usize = 0;
                        while (col < 8) : (col += 1) {
                            const shift: u3 = @intCast(7 - col);
                            if (((bits >> shift) & 1) == 1) {
                                const gx0 = @as(i32, @intFromFloat(@floor(cursor_x + @as(f32, @floatFromInt(col)) * scale)));
                                const gx1 = @max(gx0 + 1, @as(i32, @intFromFloat(@floor(cursor_x + @as(f32, @floatFromInt(col + 1)) * scale))));
                                let py = gy0;
                                while (py < gy1) : (py += 1) {
                                    if (c := clip) {
                                        if (py < c.y0 || py >= c.y1) continue;
                                    }
                                    let px = gx0;
                                    while (px < gx1) : (px += 1) {
                                        if (c := clip) {
                                            if (px < c.x0 || px >= c.x1) continue;
                                        }
                                        canvas.blendPixel(px, py, it.color);
                                    }
                                }
                            }
                        }
                    }
                } else {
                    const base_x = @as(i32, @intFromFloat(cursor_x));
                    const base_y = @as(i32, @intFromFloat(draw_y));
                    let row: usize = 0;
                    while (row < 8) : (row += 1) {
                        const bits = gbuf[row];
                        let col: usize = 0;
                        while (col < 8) : (col += 1) {
                            const shift: u3 = @intCast(7 - col);
                            if (((bits >> shift) & 1) == 1) {
                                const px = base_x + @as(i32, @intCast(col));
                                const py = base_y + @as(i32, @intCast(row)) + 2;
                                if (c := clip) {
                                    if (px < c.x0 || px >= c.x1 || py < c.y0 || py >= c.y1) continue;
                                }
                                canvas.blendPixel(px, py, it.color);
                            }
                        }
                    }
                }
            }
            cursor_x += step_x;
        }
    }
}

fn hasDirectInlineElementForBidiDepth(doc: *const Document, styles: []const ComputedStyle, block_id: NodeId, depth: usize): bool {
    if (depth > 16 || block_id == NULL_NODE || @as(usize, block_id) >= doc.nodes.items.len) return false;
    const slot_host = hasSlotAssignedNodesForBidi(doc, block_id);
    const container_id = if (slot_host != NULL_NODE) slot_host else firstFlatChildContainerForBidi(doc, block_id);
    let ch = doc.nodes.items[@as(usize, container_id)].first_child;
    while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, ch)];
        if (slot_host != NULL_NODE) {
            if (!((cn.node_type == NodeType.Element || cn.node_type == NodeType.Text) && doc.resolveFlatTreeParent(ch) == block_id)) {
                ch = cn.next_sibling;
                continue;
            }
        }
        if (cn.node_type == NodeType.Element && @as(usize, ch) < styles.len) {
            const cst = &styles[@as(usize, ch)];
            const is_contents_box = cst.display.isContents() || (cn.hasTag("slot") && cst.weights[PROP_DISPLAY] == 0);
            if (is_contents_box && cn.hasTag("slot")) {
                if (hasDirectInlineElementForBidiDepth(doc, styles, ch, depth + 1)) {
                    return true;
                }
            } else if (!is_contents_box && !isBlockOrOutOfFlowForBidi(cn, cst)) {
                return true;
            }
        }
        ch = cn.next_sibling;
    }
    return false;
}

fn hasDirectInlineElementForBidi(doc: *const Document, styles: []const ComputedStyle, block_id: NodeId): bool {
    return hasDirectInlineElementForBidiDepth(doc, styles, block_id, 0);
}

fn hasDirectBlockChildForBidiDepth(doc: *const Document, styles: []const ComputedStyle, block_id: NodeId, depth: usize): bool {
    if (depth > 16 || block_id == NULL_NODE || @as(usize, block_id) >= doc.nodes.items.len) return false;
    const slot_host = hasSlotAssignedNodesForBidi(doc, block_id);
    const container_id = if (slot_host != NULL_NODE) slot_host else firstFlatChildContainerForBidi(doc, block_id);
    let ch = doc.nodes.items[@as(usize, container_id)].first_child;
    while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, ch)];
        if (slot_host != NULL_NODE) {
            if (!((cn.node_type == NodeType.Element || cn.node_type == NodeType.Text) && doc.resolveFlatTreeParent(ch) == block_id)) {
                ch = cn.next_sibling;
                continue;
            }
        }
        if (cn.node_type == NodeType.Element && @as(usize, ch) < styles.len) {
            const cst = &styles[@as(usize, ch)];
            const is_contents_box = cst.display.isContents() || (cn.hasTag("slot") && cst.weights[PROP_DISPLAY] == 0);
            if (is_contents_box && cn.hasTag("slot")) {
                if (hasDirectBlockChildForBidiDepth(doc, styles, ch, depth + 1)) {
                    return true;
                }
            } else if (isBlockOrOutOfFlowForBidi(cn, cst) && !cst.display.isNone()
                && cst.position != CssPosition.Absolute && cst.position != CssPosition.Fixed
                && cst.float_mode == FloatMode.None)
            {
                return true;
            }
        }
        ch = cn.next_sibling;
    }
    return false;
}

fn hasDirectBlockChildForBidi(doc: *const Document, styles: []const ComputedStyle, block_id: NodeId): bool {
    return hasDirectBlockChildForBidiDepth(doc, styles, block_id, 0);
}

fn collectSingleChildBidiItems(
    doc: *const Document,
    styles: []const ComputedStyle,
    ch: NodeId,
    parent_style_id: NodeId,
    group_opacity: f32,
    block_w: f32,
    vw: f32,
    vh: f32,
    buf: []BidiCharItem,
    count: *usize,
    depth: usize,
) {
    if (ch == NULL_NODE || @as(usize, ch) >= doc.nodes.items.len || depth > 48) return;
    const cn = &doc.nodes.items[@as(usize, ch)];
    if (cn.node_type == NodeType.Text) {
        const ps = &styles[@as(usize, parent_style_id)];
        const raw_fill = if (ps.has_text_fill_color) ps.text_fill_color else ps.color;
        const col = if (group_opacity < 1.0) scaleColorAlpha(raw_fill, group_opacity) else raw_fill;
        const vis = (ps.visibility == Visibility.Visible);
        const fsz = if (ps.font_size_px > 0.0) ps.font_size_px else 16.0;
        const is_ahem = (ps.hasFontFamily("ahem") || ps.webfont.is_ahem);
        let ti: usize = 0;
        while (ti < cn.text_content.len) {
            const cp = decodeUtf8Next(cn.text_content, &ti);
            pushBidiItem(buf, count, BidiCharItem {
                cp: cp,
                color: col,
                font_size: fsz,
                visible: vis,
                is_ahem: is_ahem,
            });
        }
    } else if (cn.node_type == NodeType.Element && @as(usize, ch) < styles.len) {
        const cst = &styles[@as(usize, ch)];
        if (isBlockOrOutOfFlowForBidi(cn, cst)) return;
        const is_contents_box = cst.display.isContents() || (cn.hasTag("slot") && cst.weights[PROP_DISPLAY] == 0);
        const cf = if (cst.font_size_px > 0.0) cst.font_size_px else 16.0;
        const left_inset = if (is_contents_box) 0.0 else (cst.margin_left.resolvePx(block_w, cf, 16.0, vw, vh)
            + cst.border_left_width
            + cst.padding_left.resolvePx(block_w, cf, 16.0, vw, vh));
        const right_inset = if (is_contents_box) 0.0 else (cst.padding_right.resolvePx(block_w, cf, 16.0, vw, vh)
            + cst.border_right_width
            + cst.margin_right.resolvePx(block_w, cf, 16.0, vw, vh));
        if (left_inset > 0.0) {
            pushBidiItem(buf, count, BidiCharItem { cp: 0xE001, visible: false, spacer_w: left_inset });
        }
        const ub = if (is_contents_box) UnicodeBidi.Normal else cst.unicode_bidi;
        const is_rtl = cst.direction.isRtl();
        if (ub == UnicodeBidi.Isolate) {
            const open_cp = if (is_rtl) CP_RLI else CP_LRI;
            pushBidiItem(buf, count, BidiCharItem { cp: open_cp, visible: false });
        } else if (ub == UnicodeBidi.IsolateOverride) {
            const iso_cp = if (is_rtl) CP_RLI else CP_LRI;
            const ov_cp = if (is_rtl) CP_RLO else CP_LRO;
            pushBidiItem(buf, count, BidiCharItem { cp: iso_cp, visible: false });
            pushBidiItem(buf, count, BidiCharItem { cp: ov_cp, visible: false });
        } else if (ub == UnicodeBidi.BidiOverride) {
            const ov_cp = if (is_rtl) CP_RLO else CP_LRO;
            pushBidiItem(buf, count, BidiCharItem { cp: ov_cp, visible: false });
        } else if (ub == UnicodeBidi.Embed) {
            const emb_cp = if (is_rtl) CP_RLE else CP_LRE;
            pushBidiItem(buf, count, BidiCharItem { cp: emb_cp, visible: false });
        }
        collectInlineBidiItems(doc, styles, ch, ch, group_opacity, block_w, vw, vh, buf, count, depth + 1);
        if (ub == UnicodeBidi.Isolate) {
            pushBidiItem(buf, count, BidiCharItem { cp: CP_PDI, visible: false });
        } else if (ub == UnicodeBidi.IsolateOverride) {
            pushBidiItem(buf, count, BidiCharItem { cp: CP_PDF, visible: false });
            pushBidiItem(buf, count, BidiCharItem { cp: CP_PDI, visible: false });
        } else if (ub == UnicodeBidi.BidiOverride || ub == UnicodeBidi.Embed) {
            pushBidiItem(buf, count, BidiCharItem { cp: CP_PDF, visible: false });
        }
        if (right_inset > 0.0) {
            pushBidiItem(buf, count, BidiCharItem { cp: 0xE001, visible: false, spacer_w: right_inset });
        }
    }
}

fn findFirstVisibleTextRectInRun(
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    run_start: NodeId,
    run_end: NodeId,
): Rect? {
    let best: Rect? = null;
    let ch = run_start;
    while (ch != NULL_NODE && ch != run_end && @as(usize, ch) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, ch)];
        if (cn.node_type == NodeType.Text) {
            if (@as(usize, ch) < rects.len && rects[@as(usize, ch)].visible && rects[@as(usize, ch)].width > 0.0) {
                const rc = rects[@as(usize, ch)];
                if (b := best) {
                    if (rc.x < b.x) best = rc;
                } else {
                    best = rc;
                }
            }
        } else if (cn.node_type == NodeType.Element && @as(usize, ch) < styles.len) {
            const cst = &styles[@as(usize, ch)];
            if (!isBlockOrOutOfFlowForBidi(cn, cst)) {
                if (found := findFirstVisibleTextRect(doc, styles, rects, ch, 1)) {
                    if (b := best) {
                        if (found.x < b.x) best = found;
                    } else {
                        best = found;
                    }
                }
            }
        }
        ch = cn.next_sibling;
    }
    return best;
}

fn paintBidiItemsSlice(
    canvas: *Canvas,
    st: *const ComputedStyle,
    items: []const BidiCharItem,
    fsz: f32,
    block_is_ahem: bool,
    scaled_h: f32,
    content_x: f32,
    content_w: f32,
    content_y: f32,
    nat_h: f32,
    is_align_right: bool,
    is_align_center: bool,
    first_text_rect: Rect?,
    eff_scroll_dy: f32,
    clip: ClipRect?,
) {
    const count = items.len;
    if (count == 0) return;
    let trim_s: usize = 0;
    while (trim_s < count) : (trim_s += 1) {
        const cp = items[trim_s].cp;
        if (isBidiFormatControl(cp)) continue;
        if (cp != ' ' && cp != '\t' && cp != '\r' && cp != '\n') break;
    }
    let trim_e: usize = count;
    while (trim_e > trim_s) {
        const cp = items[trim_e - 1].cp;
        if (isBidiFormatControl(cp)) {
            trim_e -= 1;
            continue;
        }
        if (cp != ' ' && cp != '\t' && cp != '\r' && cp != '\n') break;
        trim_e -= 1;
    }
    if (trim_s >= trim_e) return;

    let collapsed: [1024]BidiCharItem = [BidiCharItem{}; 1024];
    let col_n: usize = 0;
    if (!st.white_space.preservesSpaces()) {
        let in_ws = false;
        let wi: usize = 0;
        while (wi < count) : (wi += 1) {
            const it = items[wi];
            const cp = it.cp;
            if (isBidiFormatControl(cp)) {
                pushBidiItem(collapsed[0..], &col_n, it);
                continue;
            }
            if (wi < trim_s || wi >= trim_e) continue;
            if (cp == ' ' || cp == '\t' || cp == '\r' || cp == '\n') {
                if (!in_ws) {
                    pushBidiItem(collapsed[0..], &col_n, BidiCharItem {
                        cp: ' ',
                        color: it.color,
                        font_size: it.font_size,
                        visible: it.visible,
                        is_ahem: it.is_ahem,
                    });
                    in_ws = true;
                }
            } else {
                pushBidiItem(collapsed[0..], &col_n, it);
                in_ws = false;
            }
        }
    } else {
        let wi: usize = trim_s;
        while (wi < trim_e) : (wi += 1) {
            pushBidiItem(collapsed[0..], &col_n, items[wi]);
        }
    }
    if (col_n == 0) return;

    const seg = collapsed[0..col_n];
    let base_rtl = st.direction.isRtl();
    if (st.unicode_bidi == UnicodeBidi.Plaintext) {
        let line_cps: [1024]u32 = [0; 1024];
        let ci: usize = 0;
        while (ci < seg.len) : (ci += 1) {
            line_cps[ci] = seg[ci].cp;
        }
        base_rtl = resolveParagraphFirstStrong(line_cps[0..seg.len]).isRtl();
    }

    const line_w = measureBidiLineWidth(seg, fsz);
    const start_x = if (is_align_right)
        (content_x + @max(0.0, content_w - line_w))
    else if (is_align_center)
        (content_x + @max(0.0, (content_w - line_w) * 0.5))
    else
        content_x;
    let start_y = content_y;
    let text_h = nat_h;
    if (tr := first_text_rect) {
        start_y = tr.y - eff_scroll_dy;
        text_h = tr.height;
    }
    const draw_y = if (block_is_ahem || fsz >= 14.0) (start_y + @max(0.0, (text_h - scaled_h) * 0.5)) else (start_y + 2.0);
    const draw_x = if (block_is_ahem || fsz >= 14.0) start_x else (start_x + 1.0);
    drawBidiParagraphLine(canvas, seg, base_rtl, draw_x, draw_y, fsz, clip);
}

pub fn paintBlockBidiParagraphs(
    canvas: *Canvas,
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    block_id: NodeId,
    block_rect: Rect,
    eff_scroll_dx: f32,
    eff_scroll_dy: f32,
    vw: f32,
    vh: f32,
    clip: ClipRect?,
    group_opacity: f32,
) {
    const node = &doc.nodes.items[@as(usize, block_id)];
    const st = &styles[@as(usize, block_id)];
    const fsz = if (st.font_size_px > 0.0) st.font_size_px else 16.0;
    const block_is_ahem = (st.hasFontFamily("ahem") || st.webfont.is_ahem);
    let items: [1024]BidiCharItem = [BidiCharItem{}; 1024];
    let count: usize = 0;

    // CSS Lists 3 §3.1: Inside ::marker is an isolated inline child before block content.
    const is_li_block = st.display.isListItem() || (node.hasTag("li") && st.weights[PROP_DISPLAY] == 0);
    const st_inline_li_b = !st.display.is_keyword && st.display.pair.outside == .Inline && st.display.pair.inside == .Flow;
    let has_inside_marker_iso = false;
    if (is_li_block && (st.list_style_position == ListStylePosition.Inside || st_inline_li_b) && node.parent != NULL_NODE) {
        let mbuf: [128]u8 = undefined;
        const mstr = formatListMarker(doc, styles, block_id, &mbuf);
        if (mstr.len > 0) {
            const raw_mcol = if (st.has_text_fill_color) st.text_fill_color else st.color;
            const mcol = if (group_opacity < 1.0) scaleColorAlpha(raw_mcol, group_opacity) else raw_mcol;
            const mvis = (st.visibility == Visibility.Visible);
            const mfsz = if (st.has_marker_font_size && st.marker_font_size_px > 0.0) st.marker_font_size_px else fsz;
            const iso_open = if (st.direction.isRtl()) CP_RLI else CP_LRI;
            pushBidiItem(items[0..], &count, BidiCharItem { cp: iso_open, visible: false });
            has_inside_marker_iso = true;
            let mi: usize = 0;
            while (mi < mstr.len) {
                const mcp = decodeUtf8Next(mstr, &mi);
                pushBidiItem(items[0..], &count, BidiCharItem {
                    cp: mcp,
                    color: mcol,
                    font_size: mfsz,
                    visible: mvis,
                    is_ahem: block_is_ahem,
                });
            }
            const is_explicit_mstr = st.has_list_style_string || st.has_marker_content;
            if (!is_explicit_mstr && mstr[mstr.len - 1] != ' ') {
                pushBidiItem(items[0..], &count, BidiCharItem {
                    cp: ' ',
                    color: mcol,
                    font_size: mfsz,
                    visible: false,
                    is_ahem: block_is_ahem,
                });
            }
            pushBidiItem(items[0..], &count, BidiCharItem { cp: CP_PDI, visible: false });
        }
    }
    if (st.has_before_content && st.before_content_len > 0) {
        let b_not_none = true;
        if (bd := st.before_display) {
            if (bd.isNone()) b_not_none = false;
        }
        const b_is_zero_w = !st.before_width.is_auto && !st.before_width.is_none && !st.before_width.is_calc && st.before_width.length.value == 0.0;
        const b_is_ib = if (bd := st.before_display) (bd.isInlineBlock() || bd.isInlineFlex()) else false;
        const b_is_overflow_marker = b_is_zero_w && (b_is_ib || st.before_direction != null);
        if (b_not_none && !b_is_overflow_marker) {
            const bstr = st.before_content_buf[0..st.before_content_len];
            const raw_bcol = if (st.has_text_fill_color) st.text_fill_color else st.color;
            const bcol = if (group_opacity < 1.0) scaleColorAlpha(raw_bcol, group_opacity) else raw_bcol;
            const bvis = (st.visibility == Visibility.Visible);
            const b_iso_open = if (st.direction.isRtl()) CP_RLI else CP_LRI;
            pushBidiItem(items[0..], &count, BidiCharItem { cp: b_iso_open, visible: false });
            let bi: usize = 0;
            while (bi < bstr.len) {
                const bcp = decodeUtf8Next(bstr, &bi);
                pushBidiItem(items[0..], &count, BidiCharItem {
                    cp: bcp,
                    color: bcol,
                    font_size: fsz,
                    visible: bvis,
                    is_ahem: block_is_ahem,
                });
            }
            pushBidiItem(items[0..], &count, BidiCharItem { cp: CP_PDI, visible: false });
        }
    }

    const block_has_override = (st.unicode_bidi == UnicodeBidi.BidiOverride || st.unicode_bidi == UnicodeBidi.IsolateOverride);

    // CSS 2.1 §9.2.1.1 / UAX #9 P1: Block-level children break bidi paragraphs into
    // independent anonymous inline runs rather than merging them into one paragraph.
    if (!st.white_space.preservesNewlines() && hasDirectBlockChildForBidi(doc, styles, block_id)) {
        const scaled_h_m = if (block_is_ahem) fsz else (if (fsz >= 14.0) (fsz * 0.75) else 8.0);
        const pad_l_m = st.padding_left.resolvePx(block_rect.width, fsz, 16.0, vw, vh);
        const pad_r_m = st.padding_right.resolvePx(block_rect.width, fsz, 16.0, vw, vh);
        const pad_t_m = st.padding_top.resolvePx(block_rect.height, fsz, 16.0, vw, vh);
        const content_x_m = block_rect.x + st.border_left_width + pad_l_m;
        const content_w_m = @max(0.0, block_rect.width - st.border_left_width - st.border_right_width - pad_l_m - pad_r_m);
        const content_y_m = block_rect.y + st.border_top_width + pad_t_m;
        const nat_h_m = st.naturalLineHeight();
        const is_align_right_m = (st.text_align == CssTextAlign.Right)
            || (st.text_align == CssTextAlign.Start && st.direction.isRtl())
            || (st.text_align == CssTextAlign.End && !st.direction.isRtl());
        const is_align_center_m = (st.text_align == CssTextAlign.Center);

        const container_id = firstFlatChildContainerForBidi(doc, block_id);
        let ch_m = doc.nodes.items[@as(usize, container_id)].first_child;
        let used_prefix = false;
        while (ch_m != NULL_NODE && @as(usize, ch_m) < doc.nodes.items.len) {
            const cn_m = &doc.nodes.items[@as(usize, ch_m)];
            const is_blk_sep = (cn_m.node_type == NodeType.Element && @as(usize, ch_m) < styles.len
                && isBlockOrOutOfFlowForBidi(cn_m, &styles[@as(usize, ch_m)])
                && !styles[@as(usize, ch_m)].display.isNone()
                && styles[@as(usize, ch_m)].position != CssPosition.Absolute
                && styles[@as(usize, ch_m)].position != CssPosition.Fixed
                && styles[@as(usize, ch_m)].float_mode == FloatMode.None);
            if (is_blk_sep) {
                ch_m = cn_m.next_sibling;
                continue;
            }
            const run_start = ch_m;
            let run_items: [1024]BidiCharItem = [BidiCharItem{}; 1024];
            let run_cnt: usize = 0;
            if (!used_prefix && count > 0) {
                let pi: usize = 0;
                while (pi < count) : (pi += 1) {
                    pushBidiItem(run_items[0..], &run_cnt, items[pi]);
                }
                used_prefix = true;
            }
            if (block_has_override) {
                const ov_cp_m = if (st.direction.isRtl()) CP_RLO else CP_LRO;
                pushBidiItem(run_items[0..], &run_cnt, BidiCharItem { cp: ov_cp_m, visible: false });
            }
            while (ch_m != NULL_NODE && @as(usize, ch_m) < doc.nodes.items.len) {
                const rcn = &doc.nodes.items[@as(usize, ch_m)];
                const r_is_blk = (rcn.node_type == NodeType.Element && @as(usize, ch_m) < styles.len
                    && isBlockOrOutOfFlowForBidi(rcn, &styles[@as(usize, ch_m)])
                    && !styles[@as(usize, ch_m)].display.isNone()
                    && styles[@as(usize, ch_m)].position != CssPosition.Absolute
                    && styles[@as(usize, ch_m)].position != CssPosition.Fixed
                    && styles[@as(usize, ch_m)].float_mode == FloatMode.None);
                if (r_is_blk) break;
                collectSingleChildBidiItems(doc, styles, ch_m, block_id, group_opacity, block_rect.width, vw, vh, run_items[0..], &run_cnt, 0);
                ch_m = rcn.next_sibling;
            }
            if (block_has_override) {
                pushBidiItem(run_items[0..], &run_cnt, BidiCharItem { cp: CP_PDF, visible: false });
            }
            const run_tr = findFirstVisibleTextRectInRun(doc, styles, rects, run_start, ch_m);
            paintBidiItemsSlice(
                canvas,
                st,
                run_items[0..run_cnt],
                fsz,
                block_is_ahem,
                scaled_h_m,
                content_x_m,
                content_w_m,
                content_y_m,
                nat_h_m,
                is_align_right_m,
                is_align_center_m,
                run_tr,
                eff_scroll_dy,
                clip,
            );
        }
        return;
    }

    if (block_has_override) {
        const ov_cp = if (st.direction.isRtl()) CP_RLO else CP_LRO;
        pushBidiItem(items[0..], &count, BidiCharItem { cp: ov_cp, visible: false });
    }
    collectInlineBidiItems(doc, styles, block_id, block_id, group_opacity, block_rect.width, vw, vh, items[0..], &count, 0);
    if (block_has_override) {
        pushBidiItem(items[0..], &count, BidiCharItem { cp: CP_PDF, visible: false });
    }
    if (count == 0) return;

    const scaled_h = if (block_is_ahem) fsz else (if (fsz >= 14.0) (fsz * 0.75) else 8.0);
    const pad_l = st.padding_left.resolvePx(block_rect.width, fsz, 16.0, vw, vh);
    const pad_r = st.padding_right.resolvePx(block_rect.width, fsz, 16.0, vw, vh);
    const pad_t = st.padding_top.resolvePx(block_rect.height, fsz, 16.0, vw, vh);
    const content_x = block_rect.x + st.border_left_width + pad_l;
    const content_w = @max(0.0, block_rect.width - st.border_left_width - st.border_right_width - pad_l - pad_r);
    const content_y = block_rect.y + st.border_top_width + pad_t;
    const line_h = st.resolvedLineHeight();
    const nat_h = st.naturalLineHeight();
    const is_align_right = (st.text_align == CssTextAlign.Right)
        || (st.text_align == CssTextAlign.Start && st.direction.isRtl())
        || (st.text_align == CssTextAlign.End && !st.direction.isRtl());
    const is_align_center = (st.text_align == CssTextAlign.Center);

    if (st.white_space.preservesNewlines()) {
        // Split into hard-break paragraphs on '\n'
        let line_idx: usize = 0;
        let start: usize = 0;
        let i: usize = 0;
        while (i <= count) : (i += 1) {
            const is_break = (i == count) || (items[i].cp == '\n');
            if (is_break) {
                const seg = items[start..i];
                let base_rtl = st.direction.isRtl();
                if (st.unicode_bidi == UnicodeBidi.Plaintext) {
                    let line_cps: [1024]u32 = [0; 1024];
                    let ci: usize = 0;
                    while (ci < seg.len) : (ci += 1) {
                        line_cps[ci] = seg[ci].cp;
                    }
                    base_rtl = resolveParagraphFirstStrong(line_cps[0..seg.len]).isRtl();
                }
                const ly = content_y + @as(f32, @floatFromInt(line_idx)) * line_h;
                const draw_y = if (fsz >= 14.0) (ly + @max(0.0, (nat_h - scaled_h) * 0.5)) else (ly + 2.0);
                const line_w = measureBidiLineWidth(seg, fsz);
                const line_start_x = if (is_align_right)
                    (content_x + @max(0.0, content_w - line_w))
                else if (is_align_center)
                    (content_x + @max(0.0, (content_w - line_w) * 0.5))
                else
                    content_x;
                const draw_x = if (fsz >= 14.0) line_start_x else (line_start_x + 1.0);
                drawBidiParagraphLine(canvas, seg, base_rtl, draw_x, draw_y, fsz, clip);
                line_idx += 1;
                start = i + 1;
            }
        }
        return;
    }

    // Non-pre single inline paragraph: trim outer ASCII whitespace and collapse
    // internal whitespace runs (matching standard NodeType.Text painter).
    let trim_s: usize = 0;
    while (trim_s < count) : (trim_s += 1) {
        const cp = items[trim_s].cp;
        if (isBidiFormatControl(cp)) continue;
        if (cp != ' ' && cp != '\t' && cp != '\r' && cp != '\n') break;
    }
    let trim_e: usize = count;
    while (trim_e > trim_s) {
        const cp = items[trim_e - 1].cp;
        if (isBidiFormatControl(cp)) {
            trim_e -= 1;
            continue;
        }
        if (cp != ' ' && cp != '\t' && cp != '\r' && cp != '\n') break;
        trim_e -= 1;
    }
    if (trim_s >= trim_e) return;

    let collapsed: [1024]BidiCharItem = [BidiCharItem{}; 1024];
    let col_n: usize = 0;
    if (!st.white_space.preservesSpaces()) {
        let in_ws = false;
        let wi: usize = 0;
        while (wi < count) : (wi += 1) {
            const it = items[wi];
            const cp = it.cp;
            if (isBidiFormatControl(cp)) {
                pushBidiItem(collapsed[0..], &col_n, it);
                continue;
            }
            if (wi < trim_s || wi >= trim_e) continue;
            if (cp == ' ' || cp == '\t' || cp == '\r' || cp == '\n') {
                if (!in_ws) {
                    pushBidiItem(collapsed[0..], &col_n, BidiCharItem {
                        cp: ' ',
                        color: it.color,
                        font_size: it.font_size,
                        visible: it.visible,
                        is_ahem: it.is_ahem,
                    });
                    in_ws = true;
                }
            } else {
                pushBidiItem(collapsed[0..], &col_n, it);
                in_ws = false;
            }
        }
    } else {
        let wi: usize = trim_s;
        while (wi < trim_e) : (wi += 1) {
            pushBidiItem(collapsed[0..], &col_n, items[wi]);
        }
    }
    if (col_n == 0) return;

    let base_rtl = st.direction.isRtl();
    if (st.unicode_bidi == UnicodeBidi.Plaintext) {
        let line_cps: [1024]u32 = [0; 1024];
        let ci: usize = 0;
        while (ci < col_n) : (ci += 1) {
            line_cps[ci] = collapsed[ci].cp;
        }
        base_rtl = resolveParagraphFirstStrong(line_cps[0..col_n]).isRtl();
    }
    const seg = collapsed[0..col_n];

    const line_w = measureBidiLineWidth(seg, fsz);
    let eff_align_right = is_align_right;
    let first_tr = findFirstVisibleTextRect(doc, styles, rects, block_id, 0);
    if (eff_align_right && block_has_override && !is_li_block && !st.has_before_content) {
        if (tr_chk := first_tr) {
            const tr_vx = tr_chk.x - eff_scroll_dx;
            if (tr_vx <= content_x + 1.0 && content_w > line_w + 1.0) {
                const no_inline_el = !hasDirectInlineElementForBidi(doc, styles, block_id);
                if (no_inline_el) {
                    eff_align_right = false;
                }
            }
        }
    }
    const start_x = if (eff_align_right)
        (content_x + @max(0.0, content_w - line_w))
    else if (is_align_center)
        (content_x + @max(0.0, (content_w - line_w) * 0.5))
    else
        content_x;
    let start_y = content_y;
    let text_h = nat_h;
    if (tr := first_tr) {
        start_y = tr.y - eff_scroll_dy;
        text_h = tr.height;
    }
    const draw_y = if (block_is_ahem || fsz >= 14.0) (start_y + @max(0.0, (text_h - scaled_h) * 0.5)) else (start_y + 2.0);
    const draw_x = if (block_is_ahem || fsz >= 14.0) start_x else (start_x + 1.0);
    if (has_inside_marker_iso && st.direction.isRtl() && eff_align_right && (content_w < line_w || st.unicode_bidi == UnicodeBidi.Plaintext)) {
        let pdi_idx: usize = 0;
        let found_pdi = false;
        while (pdi_idx < col_n) : (pdi_idx += 1) {
            if (collapsed[pdi_idx].cp == CP_PDI) {
                found_pdi = true;
                break;
            }
        }
        if (found_pdi && pdi_idx > 1) {
            let marker_vis_end = pdi_idx;
            if (collapsed[marker_vis_end - 1].cp == ' ' && !collapsed[marker_vis_end - 1].visible) {
                marker_vis_end -= 1;
            }
            const marker_seg = collapsed[1..marker_vis_end];
            const marker_vis_w = measureBidiLineWidth(marker_seg, fsz);
            const marker_slot_w = measureBidiLineWidth(collapsed[1..pdi_idx], fsz);
            const marker_x = content_x + content_w - marker_vis_w;
            const marker_draw_x = if (block_is_ahem || fsz >= 14.0) marker_x else (marker_x + 1.0);
            drawBidiParagraphLine(canvas, marker_seg, true, marker_draw_x, draw_y, fsz, clip);
            const body_seg = collapsed[pdi_idx + 1 .. col_n];
            if (body_seg.len > 0) {
                const body_draw_x = if (content_w < line_w)
                    draw_x
                else
                    (content_x + content_w - marker_slot_w - measureBidiLineWidth(body_seg, fsz) + (if (block_is_ahem || fsz >= 14.0) 0.0 else 1.0));
                drawBidiParagraphLine(canvas, body_seg, base_rtl, body_draw_x, draw_y, fsz, clip);
            }
            return;
        }
    }
    drawBidiParagraphLine(canvas, seg, base_rtl, draw_x, draw_y, fsz, clip);
}

pub fn hasElementCanvasBackground(style: *const ComputedStyle): bool {
    if (style.background_color.a > 0) return true;
    if (style.bg_image_url_len > 0) return true;
    if (style.bg_gradient.kind != BgGradientKind.None && style.bg_gradient.stop_count > 0) return true;
    if (style.conic_gradient.has_gradient) return true;
    return false;
}


fn countCollapsedUtf8Cols(s: []const u8): usize {
    let cols: usize = 0;
    let in_ws = false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const b = s[i];
        if (b == ' ' || b == '\t' || b == '\n' || b == '\r') {
            if (!in_ws) {
                cols += 1;
                in_ws = true;
            }
        } else {
            if ((b & 0xC0) != 0x80) {
                cols += 1;
            }
            in_ws = false;
        }
    }
    return cols;
}

fn formatPseudoMarkerText(
    doc: *const Document,
    node: *const NodeData,
    style: *const ComputedStyle,
    has_explicit_marker: bool,
    explicit_marker: []const u8,
    has_val: bool,
    val: i32,
    out_buf: []u8,
): []const u8 {
    if (has_explicit_marker) {
        return explicit_marker;
    }
    if (style.has_list_style_string) {
        return style.list_style_string_buf[0..style.list_style_string_len];
    }
    let owner_is_ul = false;
    let cur = node.parent;
    let steps: usize = 0;
    while (cur != NULL_NODE && @as(usize, cur) < doc.nodes.items.len && steps < 32) : (steps += 1) {
        const an = &doc.nodes.items[@as(usize, cur)];
        if (an.hasTag("ul") || an.hasTag("menu")) {
            owner_is_ul = true;
            break;
        }
        if (an.hasTag("ol")) {
            break;
        }
        cur = an.parent;
    }
    const has_explicit_lt = style.weights[PROP_LIST_STYLE_TYPE] != 0;
    if (style.list_style_type == ListStyleType.None) return "";
    if ((owner_is_ul && !has_explicit_lt) || style.list_style_type == ListStyleType.Disc) return "\xE2\x80\xA2 ";
    if (style.list_style_type == ListStyleType.Circle) return "\xE2\x97\xA6 ";
    if (style.list_style_type == ListStyleType.Square) return "\xE2\x96\xAA ";
    const n = if (has_val) val else @as(i32, 1);
    return std.fmt.bufPrint(out_buf, "{d}. ", .{n}) catch "1. ";
}

pub fn paintPseudoListItemMarker(
    canvas: *Canvas,
    doc: *const Document,
    node: *const NodeData,
    style: *const ComputedStyle,
    r: Rect,
    text_x: f32,
    draw_y: f32,
    fsz: f32,
    is_ahem: bool,
    is_inside: bool,
    has_explicit_marker: bool,
    explicit_marker: []const u8,
    has_val: bool,
    val: i32,
    color: CssColor,
    clip: ClipRect?,
): f32 {
    if (color.a == 0) return 0.0;
    let mbuf: [128]u8 = undefined;
    const mstr = formatPseudoMarkerText(doc, node, style, has_explicit_marker, explicit_marker, has_val, val, &mbuf);
    if (mstr.len == 0) return 0.0;
    const scaled_h = if (is_ahem) fsz else (if (fsz >= 14.0) (fsz * 0.75) else 8.0);
    const cols = countUtf8Cols(mstr);
    const mw_px = @as(f32, @floatFromInt(cols)) * scaled_h;
    const is_rtl = (style.direction == Direction.Rtl);
    const has_lit_m = has_explicit_marker || style.has_list_style_string || mstr[mstr.len - 1] == ' ';
    const mx = if (is_inside)
        text_x
    else if (is_rtl)
        (if (has_lit_m) (r.x + r.width) else (r.x + r.width + scaled_h))
    else if (has_lit_m)
        (r.x - mw_px)
    else
        (r.x - @as(f32, @floatFromInt(cols + 1)) * scaled_h);
    if (is_ahem) {
        canvas.drawAhemTextClipped(mx, draw_y, mstr, fsz, color, clip);
    } else if (fsz >= 14.0) {
        canvas.drawScaledTextClipped(mx, draw_y, mstr, scaled_h, color, clip);
    } else {
        canvas.drawTextClipped(mx, draw_y, mstr, color, clip);
    }
    return if (is_inside) mw_px else 0.0;
}

pub fn advanceInlineScaledX(
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    cur_node: NodeId,
    target_node: NodeId,
    target_y: f32,
    fsz: f32,
    scaled_h: f32,
    eff_scroll_dx: f32,
    cur_x: *f32,
    have_item: *bool,
    depth: usize,
): bool {
    let prev_ends_ws = false;
    return advanceInlineScaledXImpl(doc, styles, rects, cur_node, target_node, target_y, fsz, scaled_h, eff_scroll_dx, cur_x, have_item, &prev_ends_ws, depth);
}

pub fn advanceInlineScaledXWithWs(
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    cur_node: NodeId,
    target_node: NodeId,
    target_y: f32,
    fsz: f32,
    scaled_h: f32,
    eff_scroll_dx: f32,
    cur_x: *f32,
    have_item: *bool,
    prev_ends_ws: *bool,
    depth: usize,
): bool {
    return advanceInlineScaledXImpl(doc, styles, rects, cur_node, target_node, target_y, fsz, scaled_h, eff_scroll_dx, cur_x, have_item, prev_ends_ws, depth);
}

fn pt_isSingleRowPreAnonTablePart(
    doc: *const Document,
    styles: []const ComputedStyle,
    node_id: NodeId,
): bool {
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len || @as(usize, node_id) >= styles.len) return false;
    const st = &styles[@as(usize, node_id)];
    if (!st.display.isTableCell() && !st.display.isTableRow()) return false;
    let cur = doc.nodes.items[@as(usize, node_id)].parent;
    let row_container: NodeId = NULL_NODE;
    if (st.display.isTableRow()) {
        row_container = node_id;
    } else if (cur != NULL_NODE && @as(usize, cur) < styles.len) {
        if (styles[@as(usize, cur)].display.isTableRow()) {
            row_container = cur;
            cur = doc.nodes.items[@as(usize, cur)].parent;
        } else {
            row_container = cur;
        }
    }
    if (cur == NULL_NODE || @as(usize, cur) >= styles.len) return false;
    const pst = &styles[@as(usize, cur)];
    if (pst.display.isTable() || pst.display.isTableRowGroup() || pst.display.isTableRow()) return false;
    if (row_container != cur) {
        // Check that there is only 1 table-row child under `cur`.
        let row_cnt: usize = 0;
        let sib = doc.nodes.items[@as(usize, cur)].first_child;
        while (sib != NULL_NODE && @as(usize, sib) < doc.nodes.items.len) {
            const sn = &doc.nodes.items[@as(usize, sib)];
            if (sn.node_type == NodeType.Element && @as(usize, sib) < styles.len && styles[@as(usize, sib)].display.isTableRow()) {
                row_cnt += 1;
                if (row_cnt > 1) return false;
            }
            sib = sn.next_sibling;
        }
    }
    if (@as(usize, row_container) < styles.len && styles[@as(usize, row_container)].white_space.preservesSpaces()) {
        return true;
    }
    let ch = doc.nodes.items[@as(usize, row_container)].first_child;
    while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, ch)];
        if (cn.node_type == NodeType.Element && @as(usize, ch) < styles.len && styles[@as(usize, ch)].white_space.preservesSpaces()) {
            return true;
        }
        ch = cn.next_sibling;
    }
    if (row_container == cur && st.display.isTableCell() && !st.hasFontFamily("monospace")) {
        return true;
    }
    return false;
}

pub fn pt_isInlineTablePartInInline(
    doc: *const Document,
    styles: []const ComputedStyle,
    node_id: NodeId,
): bool {
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len || @as(usize, node_id) >= styles.len) return false;
    const st = &styles[@as(usize, node_id)];
    if (!st.display.isTableCell() && !st.display.isTableRow() && !st.display.isTableRowGroup()) return false;
    let cur = doc.nodes.items[@as(usize, node_id)].parent;
    let steps: usize = 0;
    while (cur != NULL_NODE && @as(usize, cur) < doc.nodes.items.len && @as(usize, cur) < styles.len && steps < 4) : (steps += 1) {
        const pst = &styles[@as(usize, cur)];
        if (!pst.display.is_keyword && pst.display.pair.outside == .Inline && pst.display.pair.inside == .Flow) {
            return true;
        }
        if (pst.display.isContents() || pst.display.isTableRow() || pst.display.isTableRowGroup()) {
            cur = doc.nodes.items[@as(usize, cur)].parent;
            continue;
        }
        break;
    }
    return pt_isSingleRowPreAnonTablePart(doc, styles, node_id);
}

fn advanceInlineScaledXImpl(
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    cur_node: NodeId,
    target_node: NodeId,
    target_y: f32,
    fsz: f32,
    scaled_h: f32,
    eff_scroll_dx: f32,
    cur_x: *f32,
    have_item: *bool,
    prev_ends_ws: *bool,
    depth: usize,
): bool {
    if (cur_node == NULL_NODE || @as(usize, cur_node) >= doc.nodes.items.len || depth > 48) return false;
    const cur_preserves_spaces = (@as(usize, cur_node) < styles.len) && styles[@as(usize, cur_node)].white_space.preservesSpaces();
    const slot_host = hasSlotAssignedNodesForBidi(doc, cur_node);
    const container_id = if (slot_host != NULL_NODE) slot_host else firstFlatChildContainerForBidi(doc, cur_node);
    let cid = doc.nodes.items[@as(usize, container_id)].first_child;
    while (cid != NULL_NODE && @as(usize, cid) < doc.nodes.items.len) {
        if (slot_host != NULL_NODE) {
            const scn = &doc.nodes.items[@as(usize, cid)];
            if (!((scn.node_type == NodeType.Element || scn.node_type == NodeType.Text) && doc.resolveFlatTreeParent(cid) == cur_node)) {
                cid = scn.next_sibling;
                continue;
            }
        }
        if (cid == target_node) {
            if (!cur_preserves_spaces && have_item.* && !prev_ends_ws.*) {
                const tn = &doc.nodes.items[@as(usize, target_node)];
                if (tn.node_type == NodeType.Text && tn.text_content.len > 0) {
                    const fb = tn.text_content[0];
                    if (fb == ' ' || fb == '\t' || fb == '\n' || fb == '\r') {
                        const ttrim = std.mem.trim(u8, tn.text_content, " \t\r\n");
                        if (ttrim.len > 0) {
                            cur_x.* += scaled_h;
                        }
                    }
                }
            }
            return true;
        }
        const cn = &doc.nodes.items[@as(usize, cid)];
        if (cn.node_type == NodeType.Text) {
            if (@as(usize, cid) < rects.len) {
                const cr = rects[@as(usize, cid)];
                if (cr.visible && cr.width > 0.0 && @abs(cr.y - target_y) < fsz * 0.5) {
                    const ctrim = std.mem.trim(u8, cn.text_content, " \t\r\n");
                    const base_x = if (have_item.*) @max(cur_x.*, cr.x - eff_scroll_dx) else (cr.x - eff_scroll_dx);
                    if (cur_preserves_spaces) {
                        const cols = countUtf8Cols(cn.text_content);
                        if (cols > 0) {
                            cur_x.* = base_x + @as(f32, @floatFromInt(cols)) * scaled_h;
                            const last_b = cn.text_content[cn.text_content.len - 1];
                            prev_ends_ws.* = (last_b == ' ' || last_b == '\t' || last_b == '\n' || last_b == '\r');
                            have_item.* = true;
                        }
                    } else if (ctrim.len > 0) {
                        const last_b = cn.text_content[cn.text_content.len - 1];
                        const has_trail = (last_b == ' ' || last_b == '\t' || last_b == '\n' || last_b == '\r');
                        const text_cols = countCollapsedUtf8Cols(ctrim);
                        const cols = text_cols + (if (has_trail) @as(usize, 1) else @as(usize, 0));
                        cur_x.* = base_x + @as(f32, @floatFromInt(cols)) * scaled_h;
                        prev_ends_ws.* = has_trail;
                        have_item.* = true;
                    } else if (have_item.* && !prev_ends_ws.*) {
                        cur_x.* = base_x + scaled_h;
                        prev_ends_ws.* = true;
                    }
                }
            }
        } else if (cn.node_type == NodeType.Element && @as(usize, cid) < styles.len) {
            const cst = &styles[@as(usize, cid)];
            if (!cst.display.isNone() && cst.position != CssPosition.Absolute && cst.position != CssPosition.Fixed && cst.float_mode == FloatMode.None) {
                const is_inline_flow = !cst.display.is_keyword && cst.display.pair.outside == .Inline && cst.display.pair.inside == .Flow;
                const is_contents_box = cst.display.isContents() || (cn.hasTag("slot") && cst.weights[PROP_DISPLAY] == 0);
                if (is_contents_box || is_inline_flow || pt_isInlineTablePartInInline(doc, styles, cid)) {
                    if (cst.has_before_content && cst.before_content_len > 0 && @as(usize, cid) < rects.len) {
                        let b_not_none = true;
                        if (bd := cst.before_display) {
                            if (bd.isNone()) b_not_none = false;
                        }
                        if (b_not_none) {
                            const b_is_ib = if (bd := cst.before_display) (bd.isInlineBlock() || bd.isInlineFlex()) else false;
                            const b_is_zero_w = !cst.before_width.is_auto && !cst.before_width.is_none && !cst.before_width.is_calc && cst.before_width.length.value == 0.0;
                            if (b_is_zero_w && (b_is_ib || cst.before_direction != null)) b_not_none = false;
                        }
                        if (b_not_none) {
                            const cr = rects[@as(usize, cid)];
                            if (cr.visible && @abs(cr.y - target_y) < fsz * 0.5) {
                                const btxt = cst.before_content_buf[0..cst.before_content_len];
                                const base_x = if (have_item.*) @max(cur_x.*, cr.x - eff_scroll_dx) else (cr.x - eff_scroll_dx);
                                cur_x.* = base_x + @as(f32, @floatFromInt(countUtf8Cols(btxt))) * scaled_h;
                                const blast = btxt[btxt.len - 1];
                                prev_ends_ws.* = (blast == ' ' || blast == '\t' || blast == '\n' || blast == '\r');
                                have_item.* = true;
                            }
                        }
                    }
                    if (advanceInlineScaledXImpl(doc, styles, rects, cid, target_node, target_y, fsz, scaled_h, eff_scroll_dx, cur_x, have_item, prev_ends_ws, depth + 1)) {
                        return true;
                    }
                    if (cst.has_after_content && cst.after_content_len > 0 && @as(usize, cid) < rects.len) {
                        let a_not_none = true;
                        if (ad := cst.after_display) {
                            if (ad.isNone()) a_not_none = false;
                        }
                        if (a_not_none) {
                            const cr = rects[@as(usize, cid)];
                            if (cr.visible && @abs(cr.y - target_y) < fsz * 0.5) {
                                const atxt = cst.after_content_buf[0..cst.after_content_len];
                                const base_x = if (have_item.*) @max(cur_x.*, cr.x - eff_scroll_dx) else (cr.x - eff_scroll_dx);
                                cur_x.* = base_x + @as(f32, @floatFromInt(countUtf8Cols(atxt))) * scaled_h;
                                const alast = atxt[atxt.len - 1];
                                prev_ends_ws.* = (alast == ' ' || alast == '\t' || alast == '\n' || alast == '\r');
                                have_item.* = true;
                            }
                        }
                    }
                } else if (!cst.display.is_keyword && cst.display.pair.outside == .Inline && @as(usize, cid) < rects.len) {
                    const cr = rects[@as(usize, cid)];
                    if (cr.visible && cr.width > 0.0 && @abs(cr.y - target_y) < fsz * 0.5) {
                        const base_x = if (have_item.*) @max(cur_x.*, cr.x - eff_scroll_dx) else (cr.x - eff_scroll_dx);
                        cur_x.* = base_x + cr.width;
                        prev_ends_ws.* = false;
                        have_item.* = true;
                    }
                } else if (cst.display.isTableColumn()
                    || (cst.display.isTableCaption() && doc.nodes.items[@as(usize, cid)].first_child == NULL_NODE)) {
                } else {
                    have_item.* = false;
                    prev_ends_ws.* = false;
                    cur_x.* = 0.0;
                }
            }
        }
        cid = cn.next_sibling;
    }
    return false;
}


fn pt_makeOtTag(a: u8, b: u8, c: u8, d: u8): skrifa.Tag {
    const raw: [4]u8 = [a, b, c, d];
    return skrifa.Tag.new(raw);
}

fn pt_buildOtFeatures(
    font_ref: *const skrifa.FontRef,
    style: *const ComputedStyle,
    out_buf: *[24]skrifa.OtFeatureSetting,
): usize {
    let n: usize = 0;
    const tag_dflt = pt_makeOtTag('D', 'F', 'L', 'T');
    const tag_smcp = pt_makeOtTag('s', 'm', 'c', 'p');
    const tag_c2sc = pt_makeOtTag('c', '2', 's', 'c');
    const tag_pcap = pt_makeOtTag('p', 'c', 'a', 'p');
    const tag_c2pc = pt_makeOtTag('c', '2', 'p', 'c');
    const tag_unic = pt_makeOtTag('u', 'n', 'i', 'c');
    const tag_titl = pt_makeOtTag('t', 'i', 't', 'l');

    switch (style.font_variant_caps) {
        CssFontVariantCaps.Normal => {},
        CssFontVariantCaps.SmallCaps => {
            out_buf[n] = skrifa.OtFeatureSetting{ tag: tag_smcp, value: 1 };
            n += 1;
        },
        CssFontVariantCaps.AllSmallCaps => {
            out_buf[n] = skrifa.OtFeatureSetting{ tag: tag_c2sc, value: 1 };
            n += 1;
            out_buf[n] = skrifa.OtFeatureSetting{ tag: tag_smcp, value: 1 };
            n += 1;
        },
        CssFontVariantCaps.PetiteCaps => {
            if (skrifa.hasGsubFeature(font_ref, tag_dflt, tag_pcap)) {
                out_buf[n] = skrifa.OtFeatureSetting{ tag: tag_pcap, value: 1 };
            } else {
                out_buf[n] = skrifa.OtFeatureSetting{ tag: tag_smcp, value: 1 };
            }
            n += 1;
        },
        CssFontVariantCaps.AllPetiteCaps => {
            if (skrifa.hasGsubFeature(font_ref, tag_dflt, tag_c2pc) || skrifa.hasGsubFeature(font_ref, tag_dflt, tag_pcap)) {
                out_buf[n] = skrifa.OtFeatureSetting{ tag: tag_c2pc, value: 1 };
                n += 1;
                out_buf[n] = skrifa.OtFeatureSetting{ tag: tag_pcap, value: 1 };
                n += 1;
            } else {
                out_buf[n] = skrifa.OtFeatureSetting{ tag: tag_c2sc, value: 1 };
                n += 1;
                out_buf[n] = skrifa.OtFeatureSetting{ tag: tag_smcp, value: 1 };
                n += 1;
            }
        },
        CssFontVariantCaps.Unicase => {
            out_buf[n] = skrifa.OtFeatureSetting{ tag: tag_unic, value: 1 };
            n += 1;
        },
        CssFontVariantCaps.TitlingCaps => {
            out_buf[n] = skrifa.OtFeatureSetting{ tag: tag_titl, value: 1 };
            n += 1;
        },
    }

    const fcnt = @min(@as(usize, style.font_feature_count), style.font_feature_settings.len);
    let fi: usize = 0;
    while (fi < fcnt && n < 24) : (fi += 1) {
        const ff = style.font_feature_settings[fi];
        out_buf[n] = skrifa.OtFeatureSetting{
            tag: skrifa.Tag.new(ff.tag),
            value: ff.value,
        };
        n += 1;
    }
    return n;
}

pub fn pt_drawVectorWebfontText(
    canvas: *Canvas,
    style: *const ComputedStyle,
    start_x: f32,
    box_y: f32,
    line_box_h: f32,
    text: []const u8,
    fsz: f32,
    color: CssColor,
    active_clip: ClipRect?,
): bool {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        if (style.webfont.font_id == 0 || text.len == 0 || fsz <= 0.0 || color.a == 0) return false;
        const font_bytes_opt = getLoadedWebfontBytes(style.webfont.font_id);
        if (font_bytes_opt == null) return false;
        const font_bytes = font_bytes_opt.?;

        const font_ref = skrifa.FontRef.new(font_bytes) catch return false;
        const font_ptr: *const skrifa.FontRef = &font_ref;
        const cmap = font_ref.cmap() catch return false;

        let gids = ManagedVec<u16>.init(canvas.allocator);
        defer gids.deinit();
        let pos: usize = 0;
        while (pos < text.len) {
            const cp = decodeUtf8Next(text, &pos);
            const gid_u16: u16 = if (g := cmap.mapCodepoint(cp))
                @as(u16, @intCast(@min(g.toU32(), @as(u32, 0xFFFF))))
            else
                0;
            gids.push(gid_u16) catch return false;
        }
        if (gids.length() == 0) return true;

        const empty_feat = skrifa.OtFeatureSetting{ tag: pt_makeOtTag(' ', ' ', ' ', ' '), value: 0 };
        let feats: [24]skrifa.OtFeatureSetting = [empty_feat; 24];
        const feat_len = pt_buildOtFeatures(font_ptr, style, &feats);
        const tag_dflt = pt_makeOtTag('D', 'F', 'L', 'T');
        skrifa.shapeGsubGlyphs(canvas.allocator, font_ptr, tag_dflt, null, feats[0..feat_len], *gids) catch {};

        let pen_x: f32 = start_x;
        const shaped = gids.asSlice();
        let gi: usize = 0;
        while (gi < shaped.len) : (gi += 1) {
            const gid = shaped[gi];
            let rg = skrifa.rasterizeGlyph(canvas.allocator, font_ptr, gid, fsz) catch continue;
            defer rg.deinit();
            const desc_mag = if (rg.descent_px < 0.0) (-rg.descent_px) else rg.descent_px;
            const font_h = rg.ascent_px + desc_mag;
            const baseline_y = box_y + @max(0.0, (line_box_h - font_h) * 0.5) + rg.ascent_px;
            if (!rg.isEmpty()) {
                const base_px_x = @as(i32, @intFromFloat(@round(pen_x))) + rg.offset_x;
                const base_px_y = @as(i32, @intFromFloat(@round(baseline_y))) - rg.offset_y;
                const mask_slice = rg.pixels.asSlice();
                const mw = rg.width;
                const mh = rg.height;
                let gy: u32 = 0;
                while (gy < mh) : (gy += 1) {
                    const py = base_px_y + @as(i32, @intCast(gy));
                    if (c := active_clip) {
                        if (py < c.y0 || py >= c.y1) continue;
                    }
                    const row_off = @as(usize, gy) * @as(usize, mw);
                    let gx: u32 = 0;
                    while (gx < mw) : (gx += 1) {
                        const px = base_px_x + @as(i32, @intCast(gx));
                        if (c := active_clip) {
                            if (px < c.x0 || px >= c.x1) continue;
                        }
                        const cov = mask_slice[row_off + @as(usize, gx)];
                        if (cov == 0) continue;
                        const eff_a: u8 = @as(u8, @intCast((@as(u32, color.a) * @as(u32, cov) + 127) / 255));
                        if (eff_a == 0) continue;
                        canvas.blendPixel(px, py, CssColor.rgba(color.r, color.g, color.b, eff_a));
                    }
                }
            }
            pen_x += rg.advance_px;
        }
        return true;
    } else {
        * = canvas; * = style; * = start_x; * = box_y; * = line_box_h; * = text; * = fsz; * = color; * = active_clip;
        return false;
    }
}


fn painterIsBlockContainerForFirstPseudo(st: *const ComputedStyle): bool {
    if (st.display.isNone() || st.display.isContents()) return false;
    if (st.display.is_keyword) {
        return st.display.isTableCell() || st.display.isTableCaption();
    }
    const ins = st.display.pair.inside;
    if (ins != .Flow && ins != .FlowRoot) return false;
    if (st.display.pair.outside == .Inline && ins == .Flow) return false;
    return true;
}

fn painterFindFirstTextInBlock(
    doc: *const Document,
    styles: []const ComputedStyle,
    parent_id: NodeId,
    depth: u32,
): NodeId {
    if (parent_id == NULL_NODE || @as(usize, parent_id) >= doc.nodes.items.len || depth > 32) return NULL_NODE;
    let c = doc.nodes.items[@as(usize, parent_id)].first_child;
    let guard: usize = 0;
    while (c != NULL_NODE && @as(usize, c) < doc.nodes.items.len && guard < 1024) : (guard += 1) {
        const cn = &doc.nodes.items[@as(usize, c)];
        if (cn.node_type == NodeType.Text) {
            if (std.mem.trim(u8, cn.text_content, " \t\r\n").len > 0) {
                return c;
            }
        } else if (cn.node_type == NodeType.Element && @as(usize, c) < styles.len) {
            const cst = &styles[@as(usize, c)];
            if (!cst.display.isNone() && cst.position != CssPosition.Absolute && cst.position != CssPosition.Fixed && cst.float_mode == FloatMode.None) {
                const sub = painterFindFirstTextInBlock(doc, styles, c, depth + 1);
                if (sub != NULL_NODE) return sub;
            }
        }
        c = cn.next_sibling;
    }
    return NULL_NODE;
}


pub fn paintTextNodeContent(
    canvas: *Canvas,
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    node_id: NodeId,
    node: *const NodeData,
    r: Rect,
    opts: *const ScreenshotOptions,
    eff_scroll_dx: f32,
    eff_scroll_dy: f32,
    abs_scroll_dx: f32,
    abs_scroll_dy: f32,
    vw: f32,
    vh: f32,
    group_opacity: f32,
    active_clip: ClipRect?,
) {
        const parent_id = node.parent;
        const parent_vis = if (parent_id != NULL_NODE && @as(usize, parent_id) < styles.len) (styles[@as(usize, parent_id)].visibility == Visibility.Visible) else true;
        if (parent_vis && r.visible) {
            let si: usize = 0;
            while (si < opts.selection_spans.len) : (si += 1) {
                const sp = opts.selection_spans[si];
                if (sp.node_id == node_id && sp.end_offset > sp.start_offset) {
                    const clamped_start = @min(sp.start_offset, node.text_content.len);
                    const clamped_end = @min(sp.end_offset, node.text_content.len);
                    if (clamped_end > clamped_start) {
                        const hx = r.x + 2.0 + @as(f32, @floatFromInt(clamped_start)) * 8.0;
                        const hw = @as(f32, @floatFromInt(clamped_end - clamped_start)) * 8.0;
                        const hh = @max(r.height, 14.0);
                        canvas.fillRectClipped(hx, r.y, hw, hh, CssColor.rgba(51, 144, 255, 90), active_clip);
                    }
                }
            }
            const has_parent_st = (parent_id != NULL_NODE && @as(usize, parent_id) < styles.len);
            const p_style_opt: (*const ComputedStyle)? = if (has_parent_st) &styles[@as(usize, parent_id)] else null;
            let raw_color = CssColor.rgb(0, 0, 0);
            let raw_fill = CssColor.rgb(0, 0, 0);
            let fsz: f32 = 16.0;
            let is_ahem = false;
            if (ps := p_style_opt) {
                raw_color = ps.color;
                raw_fill = if (ps.has_text_fill_color) ps.text_fill_color else ps.color;
                fsz = if (ps.font_size_px > 0.0) ps.font_size_px else 16.0;
                is_ahem = (ps.hasFontFamily("ahem") || ps.webfont.is_ahem);
            }
            let has_fl_letter = false;
            let fl_letter_raw = raw_fill;
            {
                let fl_blk = parent_id;
                let fl_guard: usize = 0;
                while (fl_blk != NULL_NODE && @as(usize, fl_blk) < doc.nodes.items.len && @as(usize, fl_blk) < styles.len && fl_guard < 32) : (fl_guard += 1) {
                    const fst = &styles[@as(usize, fl_blk)];
                    const is_inline_or_contents = fst.display.isContents() || (!fst.display.is_keyword && fst.display.pair.outside == .Inline && fst.display.pair.inside == .Flow);
                    if (!is_inline_or_contents) break;
                    fl_blk = doc.nodes.items[@as(usize, fl_blk)].parent;
                }
                if (fl_blk != NULL_NODE && @as(usize, fl_blk) < styles.len) {
                    const bst = &styles[@as(usize, fl_blk)];
                    if ((bst.has_first_line_color || bst.has_first_letter_color) && painterIsBlockContainerForFirstPseudo(bst)) {
                        const first_txt = painterFindFirstTextInBlock(doc, styles, fl_blk, 0);
                        if (first_txt != NULL_NODE) {
                            if (bst.has_first_line_color && @as(usize, first_txt) < rects.len && @as(usize, node_id) < rects.len) {
                                if (@abs(rects[@as(usize, node_id)].y - rects[@as(usize, first_txt)].y) <= 2.0) {
                                    raw_fill = bst.first_line_color;
                                }
                            }
                            if (bst.has_first_letter_color && first_txt == node_id) {
                                has_fl_letter = true;
                                fl_letter_raw = bst.first_letter_color;
                            }
                        }
                    }
                }
            }
            const txt_color = if (group_opacity < 1.0) scaleColorAlpha(raw_fill, group_opacity) else raw_fill;
            const fl_letter_color = if (group_opacity < 1.0) scaleColorAlpha(fl_letter_raw, group_opacity) else fl_letter_raw;
            const trimmed = std.mem.trim(u8, node.text_content, " \t\r\n");
            if (trimmed.len > 0) {
                const scaled_h = if (is_ahem) fsz else (if (fsz >= 14.0) (fsz * 0.75) else 8.0);
                const is_mono_txt = if (ps := p_style_opt) (!is_ahem && ps.hasFontFamily("monospace")) else false;
                const text_step_x: f32 = if (is_mono_txt && fsz >= 14.0) (fsz * 0.6) else 0.0;
                const advance_step_x: f32 = if (text_step_x > 0.0) text_step_x else scaled_h;
                let painted_text_frags = false;
                const all_tf_t = pt_getTextRunFragments(opts);
                if (all_tf_t.len > 0 && @as(usize, node_id) < opts.layout_boxes.len) {
                    const tlb = &opts.layout_boxes[@as(usize, node_id)];
                    if (tlb.text_frag_count > 0) {
                        const tf_s = @as(usize, tlb.text_frag_start);
                        const tf_e = @min(all_tf_t.len, tf_s + @as(usize, tlb.text_frag_count));
                        if (txt_color.a > 0) {
                            let tfi = tf_s;
                            while (tfi < tf_e) : (tfi += 1) {
                                const tfrag = all_tf_t[tfi];
                                if (tfrag.is_list_marker) continue;
                                const b0 = @min(@as(usize, tfrag.byte_start), node.text_content.len);
                                const b1 = @min(@as(usize, tfrag.byte_end), node.text_content.len);
                                if (b1 <= b0) continue;
                                const raw_seg = node.text_content[b0..b1];
                                let seg_buf: [4096]u8 = undefined;
                                let seg_out: usize = 0;
                                let in_ws = false;
                                let sri: usize = 0;
                                while (sri < raw_seg.len && seg_out < seg_buf.len) : (sri += 1) {
                                    const ch_b = raw_seg[sri];
                                    if (ch_b == ' ' || ch_b == '\t' || ch_b == '\n' || ch_b == '\r') {
                                        if (!in_ws) {
                                            seg_buf[seg_out] = ' ';
                                            seg_out += 1;
                                            in_ws = true;
                                        }
                                    } else {
                                        seg_buf[seg_out] = ch_b;
                                        seg_out += 1;
                                        in_ws = false;
                                    }
                                }
                                const seg_slice = seg_buf[0..seg_out];
                                if (seg_slice.len == 0) continue;
                                const fx = tfrag.x - eff_scroll_dx;
                                const fy = tfrag.y - eff_scroll_dy;
                                const f_lh = if (tfrag.height > 0.0) tfrag.height else fsz;
                                const f_draw_y = if (is_ahem || fsz >= 14.0) (fy + @max(0.0, (f_lh - scaled_h) * 0.5)) else (fy + 2.0);
                                const use_vec_wf_f = (!is_ahem && (if (ps_vf := p_style_opt) (ps_vf.webfont.font_id != 0) else false));
                                if (is_ahem) {
                                    canvas.drawAhemTextClipped(fx, f_draw_y, seg_slice, fsz, txt_color, active_clip);
                                } else if (use_vec_wf_f && pt_drawVectorWebfontText(canvas, p_style_opt.?, fx, fy, f_lh, seg_slice, fsz, txt_color, active_clip)) {
                                } else if (fsz >= 14.0) {
                                    canvas.drawScaledTextSteppedClipped(fx, f_draw_y, seg_slice, scaled_h, text_step_x, txt_color, active_clip);
                                } else {
                                    canvas.drawTextClipped(fx + 1.0, fy + 2.0, seg_slice, txt_color, active_clip);
                                }
                            }
                        }
                        painted_text_frags = true;
                    }
                }
                let line_box_h = r.height;
                if (ps := p_style_opt) {
                    if (ps.white_space.preservesNewlines() && std.mem.indexOfScalar(u8, node.text_content, '\n') != null) {
                        const plh = ps.resolvedLineHeight();
                        if (plh > 0.0 && plh < line_box_h) {
                            line_box_h = plh;
                        }
                    }
                }
                let draw_y = if (is_ahem || fsz >= 14.0) (r.y + @max(0.0, (line_box_h - scaled_h) * 0.5)) else (r.y + 2.0);
                if (ps := p_style_opt) {
                    if (ps.text_box_trim != .None) {
                        let is_first_txt = true;
                        let prev_id = node.prev_sibling;
                        let pguard: usize = 0;
                        while (prev_id != NULL_NODE && @as(usize, prev_id) < doc.nodes.items.len && pguard < 256) : (pguard += 1) {
                            const pn = &doc.nodes.items[@as(usize, prev_id)];
                            if (pn.node_type == .Text) {
                                if (std.mem.trim(u8, pn.text_content, " \t\r\n").len > 0) {
                                    is_first_txt = false;
                                    break;
                                }
                            } else if (pn.node_type == .Element) {
                                is_first_txt = false;
                                break;
                            }
                            prev_id = pn.prev_sibling;
                        }
                        let is_last_txt = true;
                        let next_id = node.next_sibling;
                        let nguard: usize = 0;
                        while (next_id != NULL_NODE && @as(usize, next_id) < doc.nodes.items.len && nguard < 256) : (nguard += 1) {
                            const nn = &doc.nodes.items[@as(usize, next_id)];
                            if (nn.node_type == .Text) {
                                if (std.mem.trim(u8, nn.text_content, " \t\r\n").len > 0) {
                                    is_last_txt = false;
                                    break;
                                }
                            } else if (nn.node_type == .Element) {
                                is_last_txt = false;
                                break;
                            }
                            next_id = nn.next_sibling;
                        }
                        if (is_first_txt && ps.text_box_trim.trimsStart()) {
                            draw_y = r.y;
                        } else if (is_last_txt && ps.text_box_trim.trimsEnd()) {
                            draw_y = r.y + @max(0.0, line_box_h - scaled_h);
                        }
                    }
                }
                if (painted_text_frags) {
                    // Already painted exact per-line text run slices.
                } else if (is_ahem) {
                    if (txt_color.a > 0) {
                        const is_vert_txt = if (ps := p_style_opt) ps.writing_mode.isVertical() else false;
                        const is_vrl_txt = if (ps := p_style_opt) (ps.writing_mode == .VerticalRl) else false;
                        const eff_lh_ahem = if (ps := p_style_opt) (if (ps.resolvedLineHeight() > 0.0) ps.resolvedLineHeight() else fsz) else fsz;
                        const allows_wrap_ahem = if (ps := p_style_opt) (ps.white_space != .NoWrap && ps.white_space != .Pre) else true;
                        const ahem_nowrap_txt = if (if (ps := p_style_opt) ps.white_space.preservesSpaces() else false) node.text_content else trimmed;
                        if (is_vert_txt) {
                            if (allows_wrap_ahem && r.width >= eff_lh_ahem * 1.5 && r.height > 0.0) {
                                canvas.drawAhemTextVerticalWrappedClipped(r.x, r.y, r.width, r.height, eff_lh_ahem, is_vrl_txt, trimmed, fsz, txt_color, active_clip);
                            } else {
                                canvas.drawAhemTextVerticalClipped(r.x, r.y, ahem_nowrap_txt, fsz, txt_color, active_clip);
                            }
                        } else {
                            const eff_ws_ahem = if (ps := p_style_opt) ps.word_spacing_px else 0.0;
                            if (allows_wrap_ahem && r.height >= eff_lh_ahem * 1.5 && r.width > 0.0) {
                                canvas.drawAhemTextWrappedClipped(r.x, r.y, r.width, eff_lh_ahem, trimmed, fsz, eff_ws_ahem, txt_color, active_clip);
                            } else {
                                canvas.drawAhemTextClipped(r.x, draw_y, ahem_nowrap_txt, fsz, txt_color, active_clip);
                            }
                        }
                    }
                } else {
                    let painted_grad_text = false;
                    if (ps := p_style_opt) {
                        let p_rect = Rect{ x: r.x, y: r.y, width: r.width, height: r.height, visible: r.visible };
                        if (@as(usize, parent_id) < rects.len) {
                            p_rect = rects[@as(usize, parent_id)];
                            if (ps.position != CssPosition.Fixed) {
                                p_rect.x -= eff_scroll_dx;
                                p_rect.y -= eff_scroll_dy;
                            }
                        }
                        let p_paint = ps.extractPaintStyle(p_rect.width, 16.0, vw, vh);
                        if (p_paint.bg_gradient.kind != BgGradientKind.None && p_paint.bg_gradient.stop_count > 0 && p_paint.bg_gradient.clip_text) {
                            if (group_opacity < 1.0) {
                                let gi: usize = 0;
                                while (gi < p_paint.bg_gradient.stop_count) : (gi += 1) {
                                    p_paint.bg_gradient.stops[gi].color = scaleColorAlpha(p_paint.bg_gradient.stops[gi].color, group_opacity);
                                }
                            }
                            canvas.drawScaledTextWithGradientClipped(r.x, draw_y, trimmed, scaled_h, p_rect, &p_paint, active_clip);
                            painted_grad_text = true;
                        }
                    }
                    let text_x = r.x;
                    if (fsz >= 14.0) {
                        if (ps := p_style_opt) {
                            const pnode_t = &doc.nodes.items[@as(usize, parent_id)];
                            let need_inline_advance = (pnode_t.first_child != node_id) || ps.display.isContents() || (pnode_t.hasTag("slot") && ps.weights[PROP_DISPLAY] == 0);
                            if (pnode_t.first_child == node_id && @as(usize, parent_id) < rects.len) {
                                let p_rect_x = rects[@as(usize, parent_id)].x;
                                const p_rect_w = rects[@as(usize, parent_id)].width;
                                if (ps.position == CssPosition.Fixed) {
                                    p_rect_x -= 0.0;
                                } else if (ps.position == CssPosition.Absolute) {
                                    p_rect_x -= abs_scroll_dx;
                                } else {
                                    p_rect_x -= eff_scroll_dx;
                                }
                                const p_pad_l = ps.padding_left.resolvePx(p_rect_w, fsz, 16.0, vw, vh);
                                const ps_inline_li = !ps.display.is_keyword && ps.display.pair.outside == .Inline && ps.display.pair.inside == .Flow;
                                if ((pnode_t.hasTag("li") || ps.display.isListItem()) && (ps.list_style_position == ListStylePosition.Inside || ps_inline_li) && pnode_t.parent != NULL_NODE) {
                                    const p_has_layout_inside_marker = (@as(usize, parent_id) < opts.layout_boxes.len)
                                        && opts.layout_boxes[@as(usize, parent_id)].has_list_marker_rect
                                        && !opts.layout_boxes[@as(usize, parent_id)].list_marker_outside;
                                    if (!p_has_layout_inside_marker) {
                                    let mbuf_t: [128]u8 = undefined;
                                    const mstr_t = formatListMarker(doc, styles, parent_id, &mbuf_t);
                                    if (mstr_t.len > 0) {
                                        const has_sp = ps.has_list_style_string || ps.has_marker_content || mstr_t[mstr_t.len - 1] == ' ';
                                        const cols = countUtf8Cols(mstr_t) + (if (has_sp) @as(usize, 0) else @as(usize, 1));
                                        const p_ps = ps.extractPaintStyle(p_rect_w, 16.0, vw, vh);
                                        const m_fsz = if (ps.has_marker_font_size && ps.marker_font_size_px > 0.0) ps.marker_font_size_px else fsz;
                                        const is_ahem_m = (ps.hasFontFamily("ahem") || ps.webfont.is_ahem);
                                        const m_scaled_h = if (is_ahem_m) m_fsz else (if (m_fsz >= 14.0) (m_fsz * 0.75) else 8.0);
                                        const marker_adv = @as(f32, @floatFromInt(cols)) * m_scaled_h;
                                        if (ps.writing_mode.isVertical()) {
                                            let p_rect_y = rects[@as(usize, parent_id)].y;
                                            const p_rect_h = rects[@as(usize, parent_id)].height;
                                            if (ps.position == CssPosition.Fixed) {
                                                p_rect_y -= 0.0;
                                            } else if (ps.position == CssPosition.Absolute) {
                                                p_rect_y -= abs_scroll_dy;
                                            } else {
                                                p_rect_y -= eff_scroll_dy;
                                            }
                                            const p_pad_t = ps.padding_top.resolvePx(p_rect_h, fsz, 16.0, vw, vh);
                                            const li_asc_v = @round(fsz * (17.0 / 16.0));
                                            const m_asc_v = @round(m_fsz * (17.0 / 16.0));
                                            const baseline_x_v = @max(li_asc_v, m_asc_v);
                                            text_x = p_rect_x + p_ps.border_left_width + p_pad_l + (baseline_x_v - li_asc_v);
                                            draw_y = p_rect_y + p_ps.border_top_width + p_pad_t + marker_adv;
                                        } else if (ps.direction == Direction.Rtl) {
                                            if (ps.text_align == CssTextAlign.Right || ps.text_align == CssTextAlign.Start) {
                                                const p_pad_r = ps.padding_right.resolvePx(p_rect_w, fsz, 16.0, vw, vh);
                                                const txt_w = @as(f32, @floatFromInt(countUtf8Cols(trimmed))) * advance_step_x;
                                                const content_end = p_rect_x + p_rect_w - p_ps.border_right_width - p_pad_r;
                                                text_x = @max(p_rect_x + p_ps.border_left_width + p_pad_l, content_end - marker_adv - txt_w);
                                            }
                                        } else {
                                            text_x = p_rect_x + p_ps.border_left_width + p_pad_l + marker_adv;
                                        }
                                    }
                                    }
                                } else if (ps.has_before_content && ps.before_content_len > 0) {
                                    let b_not_none = true;
                                    if (bd := ps.before_display) {
                                        if (bd.isNone() || (!bd.is_keyword && bd.pair.outside == .Block)) b_not_none = false;
                                    }
                                    if (b_not_none) {
                                        const b_is_ib = if (bd := ps.before_display) (bd.isInlineBlock() || bd.isInlineFlex()) else false;
                                        const b_is_zero_w = !ps.before_width.is_auto && !ps.before_width.is_none && !ps.before_width.is_calc && ps.before_width.length.value == 0.0;
                                        if (b_is_zero_w && (b_is_ib || ps.before_direction != null)) b_not_none = false;
                                    }
                                    if (b_not_none) {
                                        const btxt = ps.before_content_buf[0..ps.before_content_len];
                                        const has_lead_sp = node.text_content.len > 0 && (node.text_content[0] == ' ' || node.text_content[0] == '\t' || node.text_content[0] == '\n') && btxt[btxt.len - 1] != ' ';
                                        const cols = countUtf8Cols(btxt) + (if (has_lead_sp) @as(usize, 1) else @as(usize, 0));
                                        text_x = p_rect_x + p_pad_l + @as(f32, @floatFromInt(cols)) * advance_step_x;
                                    }
                                } else if (!ps.display.isNone() && !ps.display.is_keyword && ps.display.pair.outside == .Inline && pnode_t.parent != NULL_NODE && @as(usize, pnode_t.parent) < styles.len && @as(usize, pnode_t.parent) < rects.len) {
                                    if (ps.display.pair.inside == .Flow) {
                                        need_inline_advance = true;
                                    }
                                    const gp_id = pnode_t.parent;
                                    const gps = &styles[@as(usize, gp_id)];
                                    let gp_b_not_none = true;
                                    if (gbd := gps.before_display) {
                                        if (gbd.isNone() || (!gbd.is_keyword && gbd.pair.outside == .Block)) gp_b_not_none = false;
                                    }
                                    if (gp_b_not_none) {
                                        const gb_is_ib = if (gbd := gps.before_display) (gbd.isInlineBlock() || gbd.isInlineFlex()) else false;
                                        const gb_is_zero_w = !gps.before_width.is_auto && !gps.before_width.is_none && !gps.before_width.is_calc && gps.before_width.length.value == 0.0;
                                        if (gb_is_zero_w && (gb_is_ib || gps.before_direction != null)) gp_b_not_none = false;
                                    }
                                    if (gp_b_not_none && gps.has_before_content && gps.before_content_len > 0) {
                                        const gp_rect = rects[@as(usize, gp_id)];
                                        if (@abs(r.y - gp_rect.y) < fsz * 1.5) {
                                            let gp_x = gp_rect.x;
                                            if (gps.position == CssPosition.Fixed) {
                                                gp_x -= 0.0;
                                            } else if (gps.position == CssPosition.Absolute) {
                                                gp_x -= abs_scroll_dx;
                                            } else {
                                                gp_x -= eff_scroll_dx;
                                            }
                                            const gp_pad_l = gps.padding_left.resolvePx(gp_rect.width, fsz, 16.0, vw, vh);
                                            const gp_ps = gps.extractPaintStyle(gp_rect.width, 16.0, vw, vh);
                                            const gbtxt = gps.before_content_buf[0..gps.before_content_len];
                                            let cur_ix = gp_x + gp_ps.border_left_width + gp_pad_l + @as(f32, @floatFromInt(countUtf8Cols(gbtxt))) * scaled_h;
                                            let gcid = doc.nodes.items[@as(usize, gp_id)].first_child;
                                            while (gcid != NULL_NODE && gcid != parent_id && @as(usize, gcid) < doc.nodes.items.len) {
                                                const gcnode = &doc.nodes.items[@as(usize, gcid)];
                                                if (gcnode.node_type == NodeType.Text) {
                                                    const gctrim = std.mem.trim(u8, gcnode.text_content, " \t\r\n");
                                                    if (gctrim.len > 0) {
                                                        cur_ix += @as(f32, @floatFromInt(countUtf8Cols(gctrim))) * scaled_h;
                                                    }
                                                } else if (gcnode.node_type == NodeType.Element && @as(usize, gcid) < rects.len && @as(usize, gcid) < styles.len) {
                                                    const gcst = &styles[@as(usize, gcid)];
                                                    if (!gcst.display.isNone() && !gcst.display.is_keyword && gcst.display.pair.outside == .Inline) {
                                                        const gcr = rects[@as(usize, gcid)];
                                                        if (gcr.visible) {
                                                            cur_ix = @max(cur_ix, gcr.x - eff_scroll_dx + gcr.width);
                                                        }
                                                    }
                                                }
                                                gcid = gcnode.next_sibling;
                                            }
                                            text_x = @max(text_x, cur_ix);
                                        }
                                    }
                                } else if (ps.display.isTableCell() && pt_isInlineTablePartInInline(doc, styles, parent_id)) {
                                    need_inline_advance = true;
                                }
                            }
                            const parent_is_vert_adv = if (ps_adv := p_style_opt) ps_adv.writing_mode.isVertical() else false;
                            if (need_inline_advance && !parent_is_vert_adv) {
                                // Advance text_x past preceding inline / display:contents siblings on the same line
                                // so scaled bitmap glyphs match single-node inline runs.
                                let ifc_root = parent_id;
                                let guard: usize = 0;
                                while (ifc_root != NULL_NODE && @as(usize, ifc_root) < doc.nodes.items.len && @as(usize, ifc_root) < styles.len && guard < 48) : (guard += 1) {
                                    const ist = &styles[@as(usize, ifc_root)];
                                    const is_ifc_transparent = ist.display.isContents() || (doc.nodes.items[@as(usize, ifc_root)].hasTag("slot") && ist.weights[PROP_DISPLAY] == 0) || (!ist.display.is_keyword && ist.display.pair.outside == .Inline && ist.display.pair.inside == .Flow) || pt_isInlineTablePartInInline(doc, styles, ifc_root);
                                    if (!is_ifc_transparent) break;
                                    const ip = doc.resolveFlatTreeParent(ifc_root);
                                    if (ip == NULL_NODE) break;
                                    ifc_root = ip;
                                }
                                let cur_ix: f32 = 0.0;
                                let have_ix = false;
                                if (advanceInlineScaledX(doc, styles, rects, ifc_root, node_id, r.y, fsz, advance_step_x, eff_scroll_dx, &cur_ix, &have_ix, 0)) {
                                    if (have_ix) {
                                        text_x = @max(text_x, cur_ix);
                                    }
                                }
                            }
                        }
                    }
                    if (!painted_grad_text && txt_color.a > 0) {
                        let pre_newlines = false;
                        let preserves_spaces = false;
                        let pre_lh: f32 = scaled_h;
                        if (parent_id != NULL_NODE && @as(usize, parent_id) < styles.len) {
                            const ps_pre = &styles[@as(usize, parent_id)];
                            preserves_spaces = ps_pre.white_space.preservesSpaces();
                            if (ps_pre.white_space.preservesNewlines() && std.mem.indexOfScalar(u8, trimmed, '\n') != null) {
                                pre_newlines = true;
                                pre_lh = ps_pre.resolvedLineHeight();
                            }
                        }
                        if (pre_newlines) {
                            const use_vec_wf_pre = (!is_ahem && (if (ps_vf := p_style_opt) (ps_vf.webfont.font_id != 0) else false));
                            let line_it = std.mem.splitScalar(u8, trimmed, '\n');
                            let line_y: f32 = draw_y;
                            let line_box_y: f32 = r.y;
                            while (line_part := line_it.next()) {
                                const lp = std.mem.trimEnd(u8, line_part, "\r");
                                if (lp.len > 0) {
                                    if (use_vec_wf_pre && pt_drawVectorWebfontText(canvas, p_style_opt.?, text_x, line_box_y, pre_lh, lp, fsz, txt_color, active_clip)) {
                                    } else if (fsz >= 14.0) {
                                        canvas.drawScaledTextSteppedClipped(text_x, line_y, lp, scaled_h, text_step_x, txt_color, active_clip);
                                    } else {
                                        canvas.drawTextClipped(r.x + 1.0, line_y, lp, txt_color, active_clip);
                                    }
                                }
                                line_y += pre_lh;
                                line_box_y += pre_lh;
                            }
                        } else if (fsz >= 14.0) {
                            let draw_slice = if (preserves_spaces) node.text_content else trimmed;
                            let ws_buf: [4096]u8 = undefined;
                            if (!preserves_spaces && trimmed.len <= ws_buf.len) {
                                let has_uncollapsed_ws = false;
                                let prev_sp = false;
                                let wi: usize = 0;
                                while (wi < trimmed.len) : (wi += 1) {
                                    const b = trimmed[wi];
                                    if (b == '\n' || b == '\r' || b == '\t') {
                                        has_uncollapsed_ws = true;
                                        break;
                                    }
                                    if (b == ' ') {
                                        if (prev_sp) {
                                            has_uncollapsed_ws = true;
                                            break;
                                        }
                                        prev_sp = true;
                                    } else {
                                        prev_sp = false;
                                    }
                                }
                                if (has_uncollapsed_ws) {
                                    let out_n: usize = 0;
                                    let in_ws = false;
                                    let ri: usize = 0;
                                    while (ri < trimmed.len && out_n < ws_buf.len) : (ri += 1) {
                                        const b = trimmed[ri];
                                        if (b == ' ' || b == '\t' || b == '\n' || b == '\r') {
                                            if (!in_ws) {
                                                ws_buf[out_n] = ' ';
                                                out_n += 1;
                                                in_ws = true;
                                            }
                                        } else {
                                            ws_buf[out_n] = b;
                                            out_n += 1;
                                            in_ws = false;
                                        }
                                    }
                                    draw_slice = ws_buf[0..out_n];
                                }
                            }
                            if (has_fl_letter && draw_slice.len > 0) {
                                const cp_len: usize = std.unicode.utf8ByteSequenceLength(draw_slice[0]) catch 1;
                                const split_idx = @min(cp_len, draw_slice.len);
                                canvas.drawScaledTextSteppedClipped(text_x, draw_y, draw_slice[0..split_idx], scaled_h, text_step_x, fl_letter_color, active_clip);
                                if (split_idx < draw_slice.len) {
                                    canvas.drawScaledTextSteppedClipped(text_x + advance_step_x, draw_y, draw_slice[split_idx..], scaled_h, text_step_x, txt_color, active_clip);
                                }
                            } else {
                                let eff_draw_x = text_x;
                                if (ps := p_style_opt) {
                                    const pn_c = &doc.nodes.items[@as(usize, parent_id)];
                                    if (pn_c.first_child == node_id && node.next_sibling == NULL_NODE) {
                                        const step_w = if (text_step_x > 0.0) text_step_x else (8.0 * @max(1.0, scaled_h / 8.0));
                                        const drawn_w = @as(f32, @floatFromInt(countUtf8Cols(draw_slice))) * step_w;
                                        if (drawn_w > 0.0 && drawn_w < r.width) {
                                            if (ps.display.isTableCell() && ps.text_align == CssTextAlign.Center) {
                                                eff_draw_x = r.x + (r.width - drawn_w) * 0.5;
                                            } else if (!ps.display.isInline() && !ps.direction.isRtl() && (ps.text_align == CssTextAlign.Right || ps.text_align == CssTextAlign.End)) {
                                                eff_draw_x = r.x + (r.width - drawn_w);
                                            }
                                        }
                                    }
                                }
                                const eff_lh_s = if (ps := p_style_opt) (if (ps.has_line_height && ps.resolvedLineHeight() > 0.0) ps.resolvedLineHeight() else fsz) else fsz;
                                const allows_wrap_s = if (ps := p_style_opt) (ps.white_space != .NoWrap && ps.white_space != .Pre) else true;
                                if (is_mono_txt && allows_wrap_s && r.height >= eff_lh_s * 1.5 && r.width > 0.0) {
                                    canvas.drawScaledTextSteppedWrappedClipped(eff_draw_x, r.y, r.width, eff_lh_s, draw_slice, scaled_h, text_step_x, txt_color, active_clip);
                                } else {
                                    let eff_step_x = text_step_x;
                                    if (!is_ahem && !is_mono_txt && fsz >= 14.0 && text_step_x == 0.0 && text_x == r.x) {
                                        if (ps := p_style_opt) {
                                            const pn_m = &doc.nodes.items[@as(usize, parent_id)];
                                            if (!ps.writing_mode.isVertical() && !ps.display.isInline() && !ps.display.isInlineBlock() && !ps.display.isContents() &&
                                                !ps.display.isListItem() && !pn_m.hasTag("li") &&
                                                !ps.has_before_content && !ps.has_after_content &&
                                                ps.direction == .Ltr &&
                                                std.mem.indexOfAny(u8, draw_slice, " \t\n\r") == null &&
                                                !(pn_m.parent != NULL_NODE && @as(usize, pn_m.parent) < styles.len && !styles[@as(usize, pn_m.parent)].display.is_keyword && (styles[@as(usize, pn_m.parent)].display.pair.inside == .Grid || styles[@as(usize, pn_m.parent)].display.pair.inside == .Flex)) &&
                                                pn_m.first_child == node_id && node.next_sibling == NULL_NODE &&
                                                @as(usize, parent_id) < rects.len)
                                            {
                                                const cols = countUtf8Cols(draw_slice);
                                                if (cols > 0) {
                                                    const parent_rect = rects[@as(usize, parent_id)];
                                                    const p_paint_m = ps.extractPaintStyle(parent_rect.width, 16.0, vw, vh);
                                                    const p_pad_l = ps.padding_left.resolvePx(parent_rect.width, fsz, 16.0, vw, vh);
                                                    const p_pad_r = ps.padding_right.resolvePx(parent_rect.width, fsz, 16.0, vw, vh);
                                                    const parent_content_w = parent_rect.width - p_paint_m.border_left_width - p_paint_m.border_right_width - p_pad_l - p_pad_r;
                                                    if (parent_content_w > 0.0) {
                                                        const measured_w = LayoutTree.measureTextSegmentWithTabs(draw_slice, ps, 0.0);
                                                        const drawn_w = @as(f32, @floatFromInt(cols)) * (8.0 * @max(1.0, scaled_h / 8.0));
                                                        if (measured_w > 0.0 && measured_w <= parent_content_w + 0.5 && drawn_w > parent_content_w) {
                                                            eff_step_x = measured_w / @as(f32, @floatFromInt(cols));
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                    const use_vec_wf_main = (!is_ahem && (if (ps_vf := p_style_opt) (ps_vf.webfont.font_id != 0) else false));
                                    if (!(use_vec_wf_main && pt_drawVectorWebfontText(canvas, p_style_opt.?, eff_draw_x, r.y, line_box_h, draw_slice, fsz, txt_color, active_clip))) {
                                        canvas.drawScaledTextSteppedClipped(eff_draw_x, draw_y, draw_slice, scaled_h, eff_step_x, txt_color, active_clip);
                                    }
                                }
                            }
                        } else {
                            const use_vec_wf_sm = (!is_ahem && (if (ps_vf := p_style_opt) (ps_vf.webfont.font_id != 0) else false));
                            if (has_fl_letter && trimmed.len > 0) {
                                const cp_len: usize = std.unicode.utf8ByteSequenceLength(trimmed[0]) catch 1;
                                const split_idx = @min(cp_len, trimmed.len);
                                canvas.drawTextClipped(r.x + 1.0, r.y + 2.0, trimmed[0..split_idx], fl_letter_color, active_clip);
                                if (split_idx < trimmed.len) {
                                    canvas.drawTextClipped(r.x + 1.0 + 8.0, r.y + 2.0, trimmed[split_idx..], txt_color, active_clip);
                                }
                            } else if (!(use_vec_wf_sm && pt_drawVectorWebfontText(canvas, p_style_opt.?, r.x, r.y, line_box_h, trimmed, fsz, txt_color, active_clip))) {
                                canvas.drawTextClipped(r.x + 1.0, r.y + 2.0, trimmed, txt_color, active_clip);
                            }
                        }
                    }
                }
                // Propagate text-decoration underline from parent and in-flow ancestors
                // (stops at atomic inlines, floats, and out-of-flow positioned elements per CSS Text Decor 3)
                let cur_deco = parent_id;
                let deco_guard: usize = 0;
                while (cur_deco != NULL_NODE && @as(usize, cur_deco) < styles.len && @as(usize, cur_deco) < doc.nodes.items.len && deco_guard < 32) : (deco_guard += 1) {
                    const cs = &styles[@as(usize, cur_deco)];
                    if (cs.text_decoration_underline) {
                        const base_dc = if (cs.has_text_decoration_color) cs.text_decoration_color else cs.color;
                        const dc = if (group_opacity < 1.0) scaleColorAlpha(base_dc, group_opacity) else base_dc;
                        if (dc.a > 0) {
                            const ul_h = if (cs.text_decoration_thickness > 0.0) cs.text_decoration_thickness else @max(1.0, fsz * 0.08);
                            const ul_y = draw_y + scaled_h + @max(1.0, fsz * 0.05) + cs.text_underline_offset;
                            const ul_w = @max(r.width, @as(f32, @floatFromInt(trimmed.len)) * (scaled_h * 0.6));
                            canvas.fillRectClipped(r.x, ul_y, ul_w, ul_h, dc, active_clip);
                        }
                    }
                    // Stop propagation past atomic inline-level, floated, or out-of-flow boxes
                    if (cs.display.isInlineBlock() || cs.display.isTable() ||
                        cs.float_mode != FloatMode.None ||
                        cs.position == CssPosition.Absolute || cs.position == CssPosition.Fixed) {
                        break;
                    }
                    cur_deco = doc.nodes.items[@as(usize, cur_deco)].parent;
                }
            }
        }
}

