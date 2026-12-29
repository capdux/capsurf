// src/render/paint/tree_render.cp
// Recursive DOM/layout tree painting, sticky positioning walk, RTL inline rect fix,
// full-document canvas rendering, and PNG/RGBA screenshot encoding entrypoints.
// Paged transform print paths are gated behind `BuildProfile.ENABLE_PDF_PRINT`;
// advanced filter/mask/SVG offscreen paths are gated behind `BuildProfile.ENABLE_PAINTER_ADVANCED`.

import * as BuildProfile from "../../build_profile.cp";
import { Document, NodeData, NodeType, NodeId, NULL_NODE } from "../../dom/dom.cp";
import { ComputedStyle, ResolvedPaintStyle, CssPosition, CssTextAlign, CssUnit, Visibility, OverflowMode, BgGradientKind, BackgroundClip, MaskImageKind, FloatMode, FlexDirection, ObjectFit, BgRepeatMode, ClipPathKind, ClipRefBox, BorderCollapse, FilterOpKind, FilterChain } from "../../css/cascade.cp";
import { Direction, UnicodeBidi } from "../../css/bidi.cp";
import { Rect, LayoutBox } from "../../layout/layout.cp";
import { LayoutRect } from "../../layout/layout_model.cp";
import { StickyConstraints, computeStickyOffsetWithMarginsDir } from "../../layout/paint_list.cp";
import { CssColor } from "cap:css";
import { ManagedVec } from "cap:col";
import { PngCodec } from "../png.cp";
import {
    CollapsedCornerColors,
    Canvas,
    CanvasMaskLayer,
    ClipRect,
    ResolvedClipShape,
    ScreenshotOptions,
    PagedTransformFilter,
    PagedBoundsAcc,
    pt_getInlineFragments,
    pt_getTextRunFragments,
    resolveClipRefBoxRect,
    resolveClipShape,
    getCaptureBeyondViewport,
    getPagedTransformFilter,
    setPagedTransformFilter,
    painterNodeItselfTouchesPrintPage,
    painterSubtreeTouchesPrintPage,
    painterExpandPagedTransformBounds,
    intersectBoxClip,
    computeNodePaddingRect,
    computeNodeContentRect,
    computeNodeContentRectFromPaintStyle,
    scaleColorAlpha,
} from "./canvas.cp";
import * as CanvasMod from "./canvas.cp";
import {
    computePlacedImageRect,
    paintBorderImage,
    paintImgSvgBg,
    paintPngBg,
    paintBackgroundImage,
} from "./svg_images.cp";
import {
    applyFilterChainToBuffer,
    resolveSvgFilterChainFromDoc,
    paintBackdropFilterToCanvas,
    buildComposedMaskAlpha,
    tryPaintWrappedInlineMaskedText,
    applyUrlClipPathBackdropInvert,
    paintSvgElementNode,
} from "./effects_mask.cp";
import {
    isSimpleLtrAsciiText,
    isBlockOrOutOfFlowForBidi,
    needsBidiParagraphPaint,
    isSlottedUnderBidiBlock,
    paintBlockBidiParagraphs,
    hasElementCanvasBackground,
    paintTextNodeContent,
    pt_drawVectorWebfontText,
} from "./text_bidi.cp";
import {
    DeferredPaintItem,
    establishesPaintStackingContext,
    scSubtreeHasNegZ,
    sortDeferredByZ,
    collectNegZInStackingContext,
    computeTableGridPaintRect,
    hasTableRowOrGroupContent,
    isTableCellEmptyForEmptyCells,
    pt_findEnclosingTable,
    pt_unionCellsInSubtree,
    pt_clampRectToGrid,
    pt_maxEdgeCellCollapsedBorders,
    paintTableLayersBehindCell,
    applyCollapsedBorderPaintToCell,
    paintCollapsedEmptyRowBorders,
    paintElementListMarker,
    paintElementFormsAndPseudos,
} from "./tables_forms.cp";

fn subtreeHasBackdropFilter(doc: *const Document, styles: []const ComputedStyle, node_id: NodeId, depth: u32): bool {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        if (depth > 64 || node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len) return false;
        let ch = doc.nodes.items[@as(usize, node_id)].first_child;
        while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
            const ci = @as(usize, ch);
            if (ci < styles.len && styles[ci].has_backdrop_filter) return true;
            if (subtreeHasBackdropFilter(doc, styles, ch, depth + 1)) return true;
            ch = doc.nodes.items[ci].next_sibling;
        }
        return false;
    } else {
        * = doc; * = styles; * = node_id; * = depth;
        return false;
    }
}

fn paintNodeRecursive(
    canvas: *Canvas,
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    node_id: NodeId,
    vw: f32,
    vh: f32,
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
    is_sc_root: bool,
    sc_auto: (*ManagedVec<DeferredPaintItem>)?,
    sc_pos: (*ManagedVec<DeferredPaintItem>)?,
    sc_neg_painted: bool,
) {
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len) return;
    if (group_opacity <= 0.0) return;
    comptime if (BuildProfile.ENABLE_PDF_PRINT) {
        const cur_pf = getPagedTransformFilter();
        if (cur_pf.active && node_id != cur_pf.root_node_id) {
            if (!painterSubtreeTouchesPrintPage(doc, styles, rects, opts, node_id, cur_pf.page_top, cur_pf.page_bot, 0)) {
                return;
            }
        }
    }
    const node = &doc.nodes.items[@as(usize, node_id)];
    const style = &styles[@as(usize, node_id)];
    if (node.node_type == NodeType.Element && style.display.isNone()) return;
    const own_op = if (node.node_type == NodeType.Element) std.math.clamp(style.opacity, 0.0, 1.0) else 1.0;
    const eff_op = group_opacity * own_op;
    if (eff_op <= 0.0) return;

    const is_backdrop_root_candidate = (node.node_type == NodeType.Element)
        && (own_op < 1.0
            || style.clip_path.kind != ClipPathKind.None
            || style.clip_path_inset.has_clip
            || style.mask_image_kind != MaskImageKind.None
            || style.isolation_isolate
            || style.has_mix_blend_mode);
    const has_scale = (node.node_type == NodeType.Element)
        && style.has_transform_scale
        && style.transform_sx != 0.0
        && style.transform_sy != 0.0
        && @as(usize, node_id) < rects.len;
    const needs_offscreen = (node.node_type == NodeType.Element)
        && (has_scale
            || style.has_filter_effect
            || style.has_backdrop_filter
            || style.will_change_backdrop_root
            || (own_op < 1.0 && node.first_child != NULL_NODE)
            || (is_backdrop_root_candidate && subtreeHasBackdropFilter(doc, styles, node_id, 0)));
    if (needs_offscreen) {
        let filter_pad: i32 = 0;
        comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
            if (style.has_filter_effect && style.filter_chain.count > 0) {
                let max_blur_pre: f32 = 0.0;
                let fi_pre: usize = 0;
                while (fi_pre < @as(usize, style.filter_chain.count)) : (fi_pre += 1) {
                    const fop = style.filter_chain.ops[fi_pre];
                    if (fop.kind == FilterOpKind.Blur) {
                        max_blur_pre = @max(max_blur_pre, fop.amount);
                    } else if (fop.kind == FilterOpKind.DropShadow) {
                        max_blur_pre = @max(max_blur_pre, fop.blur_radius + @max(@abs(fop.offset_x), @abs(fop.offset_y)));
                    }
                }
                if (max_blur_pre > 0.0) {
                    filter_pad = @as(i32, @intCast(@min(@as(u32, 300), @as(u32, @intFromFloat(@ceil(max_blur_pre * 3.0))) + 4)));
                }
            }
        }
        let r_node = if (has_scale) rects[@as(usize, node_id)] else Rect{ x: 0.0, y: 0.0, width: 0.0, height: 0.0, visible: false };
        let node_eff_scroll_dx: f32 = scroll_dx;
        let node_eff_scroll_dy: f32 = scroll_dy;
        if (has_scale) {
            node_eff_scroll_dx = if (style.position == CssPosition.Fixed)
                0.0
            else if (style.position == CssPosition.Absolute)
                abs_scroll_dx
            else
                scroll_dx;
            node_eff_scroll_dy = if (style.position == CssPosition.Fixed)
                0.0
            else if (style.position == CssPosition.Absolute)
                abs_scroll_dy
            else
                scroll_dy;
            r_node.x -= node_eff_scroll_dx;
            r_node.y -= node_eff_scroll_dy;
        }
        const is_paged_transform = if (comptime BuildProfile.ENABLE_PDF_PRINT)
            (has_scale
                && opts.is_print_mode
                && opts.print_page_height > 1.0
                && opts.print_page_index >= 0
                && !getPagedTransformFilter().active)
        else
            false;
        let paged_page_top: f32 = 0.0;
        let paged_page_bot: f32 = 0.0;
        let paged_frag_top_c: f32 = 0.0;
        let paged_frag_bot_c: f32 = 0.0;
        let paged_frag_h: f32 = 0.0;
        let paged_page_top_c: f32 = 0.0;

        let off_origin_x: i32 = canvas.origin_x - filter_pad;
        let off_origin_y: i32 = canvas.origin_y - filter_pad;
        let off_w: u32 = canvas.width + @as(u32, @intCast(filter_pad * 2));
        let off_h: u32 = canvas.height + @as(u32, @intCast(filter_pad * 2));
        let off_extends_outside: bool = false;
        if (is_paged_transform) {
            const page_h = opts.print_page_height;
            paged_page_top = @as(f32, @floatFromInt(opts.print_page_index)) * page_h;
            paged_page_bot = paged_page_top + page_h;
            const r_world = rects[@as(usize, node_id)];
            const frag_top_w = std.math.clamp(r_world.y, paged_page_top, paged_page_bot);
            const frag_bot_w = std.math.clamp(r_world.y + r_world.height, paged_page_top, paged_page_bot);
            paged_frag_h = @max(0.0, frag_bot_w - frag_top_w);
            paged_frag_top_c = frag_top_w - node_eff_scroll_dy;
            paged_frag_bot_c = frag_bot_w - node_eff_scroll_dy;
            paged_page_top_c = paged_page_top - node_eff_scroll_dy;

            let bounds_acc = PagedBoundsAcc{};
            if (paged_frag_h > 0.001 && r_world.width > 0.0) {
                bounds_acc.has_any = true;
                bounds_acc.min_x = r_node.x;
                bounds_acc.min_y = paged_frag_top_c;
                bounds_acc.max_x = r_node.x + r_world.width;
                bounds_acc.max_y = paged_frag_bot_c;
            }
            const child_abs_sdx = if (style.position != CssPosition.Static) node_eff_scroll_dx else abs_scroll_dx;
            const child_abs_sdy = if (style.position != CssPosition.Static) node_eff_scroll_dy else abs_scroll_dy;
            painterExpandPagedTransformBounds(
                doc,
                styles,
                rects,
                opts,
                node_id,
                node_eff_scroll_dx,
                node_eff_scroll_dy,
                child_abs_sdx,
                child_abs_sdy,
                paged_page_top,
                paged_page_bot,
                &bounds_acc,
                0,
            );
            if (!bounds_acc.has_any) return;
            const pad_i = filter_pad + 2;
            const rx0 = @as(i32, @intFromFloat(@floor(bounds_acc.min_x))) - pad_i;
            const ry0 = @as(i32, @intFromFloat(@floor(bounds_acc.min_y))) - pad_i;
            const rx1 = @as(i32, @intFromFloat(@ceil(bounds_acc.max_x))) + pad_i;
            const ry1 = @as(i32, @intFromFloat(@ceil(bounds_acc.max_y))) + pad_i;
            const raw_w = rx1 - rx0;
            const raw_h = ry1 - ry0;
            if (raw_w <= 0 || raw_h <= 0) return;
            off_origin_x = rx0;
            off_origin_y = ry0;
            off_w = @min(@as(u32, 8192), @as(u32, @intCast(raw_w)));
            off_h = @min(@as(u32, 8192), @as(u32, @intCast(raw_h)));
            off_extends_outside = true;
        } else if (has_scale && r_node.width > 0.0 && r_node.height > 0.0) {
            const c_x0 = canvas.origin_x;
            const c_y0 = canvas.origin_y;
            const c_x1 = c_x0 + @as(i32, @intCast(canvas.width));
            const c_y1 = c_y0 + @as(i32, @intCast(canvas.height));
            const rx0 = @as(i32, @intFromFloat(@floor(r_node.x))) - filter_pad;
            const ry0 = @as(i32, @intFromFloat(@floor(r_node.y))) - filter_pad;
            const rx1 = @as(i32, @intFromFloat(@ceil(r_node.x + r_node.width))) + filter_pad;
            const ry1 = @as(i32, @intFromFloat(@ceil(r_node.y + r_node.height))) + filter_pad;
            if (rx0 < c_x0 || ry0 < c_y0 || rx1 > c_x1 || ry1 > c_y1) {
                const raw_w = rx1 - rx0;
                const raw_h = ry1 - ry0;
                if (raw_w > 0 && raw_h > 0) {
                    off_origin_x = rx0;
                    off_origin_y = ry0;
                    off_w = @min(@as(u32, 2048), @as(u32, @intCast(raw_w)));
                    off_h = @min(@as(u32, 2048), @as(u32, @intCast(raw_h)));
                    off_extends_outside = true;
                }
            }
        }
        let off_canvas = Canvas.init(canvas.allocator, off_w, off_h, CssColor.rgba(0, 0, 0, 0)) catch return;
        defer off_canvas.deinit();
        off_canvas.origin_x = off_origin_x;
        off_canvas.origin_y = off_origin_y;
        off_canvas.clip_shapes = canvas.clip_shapes;
        off_canvas.clip_shape_depth = canvas.clip_shape_depth;
        off_canvas.mask_layers = canvas.mask_layers;
        off_canvas.mask_layer_depth = canvas.mask_layer_depth;

        const use_unclipped_inner = filter_pad > 0 || (has_scale && off_extends_outside);
        const inner_clip: ClipRect? = if (use_unclipped_inner) null else clip;
        const inner_abs_clip: ClipRect? = if (use_unclipped_inner) null else abs_clip;
        comptime if (BuildProfile.ENABLE_PDF_PRINT) {
            const prev_paged_filter = getPagedTransformFilter();
            defer { setPagedTransformFilter(prev_paged_filter); }
            if (is_paged_transform) {
                setPagedTransformFilter(PagedTransformFilter{
                    active: true,
                    root_node_id: node_id,
                    page_top: paged_page_top,
                    page_bot: paged_page_bot,
                    has_root_frag: (paged_frag_h > 0.001),
                    frag_y0: @as(i32, @intFromFloat(@floor(paged_frag_top_c))),
                    frag_y1: @as(i32, @intFromFloat(@ceil(paged_frag_bot_c))),
                });
            }
            paintNodeCore(&off_canvas, doc, styles, rects, node_id, vw, vh, opts, inner_clip, inner_abs_clip, scroll_dx, scroll_dy, abs_scroll_dx, abs_scroll_dy, 1.0, skip_inline_text, skip_bg_node_id, is_sc_root, sc_auto, sc_pos, sc_neg_painted, canvas);
            setPagedTransformFilter(prev_paged_filter);
        } else {
            paintNodeCore(&off_canvas, doc, styles, rects, node_id, vw, vh, opts, inner_clip, inner_abs_clip, scroll_dx, scroll_dy, abs_scroll_dx, abs_scroll_dy, 1.0, skip_inline_text, skip_bg_node_id, is_sc_root, sc_auto, sc_pos, sc_neg_painted, canvas);
        }

        comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
            if (style.has_filter_effect && style.filter_chain.count > 0) {
                const cw = off_canvas.width;
                const ch = off_canvas.height;
                let min_x: u32 = cw;
                let min_y: u32 = ch;
                let max_x: u32 = 0;
                let max_y: u32 = 0;
                let sy: u32 = 0;
                while (sy < ch) : (sy += 1) {
                    let sx: u32 = 0;
                    while (sx < cw) : (sx += 1) {
                        const idx = (@as(usize, sy) * @as(usize, cw) + @as(usize, sx)) * 4;
                        if (off_canvas.pixels[idx + 3] > 0) {
                            if (sx < min_x) min_x = sx;
                            if (sy < min_y) min_y = sy;
                            if (sx + 1 > max_x) max_x = sx + 1;
                            if (sy + 1 > max_y) max_y = sy + 1;
                        }
                    }
                }
                if (max_x > min_x && max_y > min_y) {
                    let max_blur: f32 = 0.0;
                    let fi: usize = 0;
                    while (fi < @as(usize, style.filter_chain.count)) : (fi += 1) {
                        const fop = style.filter_chain.ops[fi];
                        if (fop.kind == FilterOpKind.Blur) {
                            max_blur = @max(max_blur, fop.amount);
                        } else if (fop.kind == FilterOpKind.DropShadow) {
                            max_blur = @max(max_blur, fop.blur_radius + @max(@abs(fop.offset_x), @abs(fop.offset_y)));
                        }
                    }
                    const pad = @min(@as(u32, 300), @as(u32, @intFromFloat(@ceil(max_blur * 3.0))));
                    const bx0 = if (min_x > pad) (min_x - pad) else 0;
                    const by0 = if (min_y > pad) (min_y - pad) else 0;
                    const bx1 = @min(cw, max_x + pad);
                    const by1 = @min(ch, max_y + pad);
                    applyFilterChainToBuffer(off_canvas.allocator, off_canvas.pixels, cw, ch, bx0, by0, bx1, by1, style.filter_chain, false);
                }
            }
        }

        const off_w_u = @as(usize, off_canvas.width);
        const comp_clip: ClipRect? = if (style.position == CssPosition.Fixed)
            null
        else if (style.position == CssPosition.Absolute)
            abs_clip
        else
            clip;
        let y_start: i32 = canvas.origin_y;
        let y_end: i32 = canvas.origin_y + @as(i32, @intCast(canvas.height));
        let x_start: i32 = canvas.origin_x;
        let x_end: i32 = canvas.origin_x + @as(i32, @intCast(canvas.width));
        if (cc := comp_clip) {
            x_start = @max(x_start, cc.x0);
            y_start = @max(y_start, cc.y0);
            x_end = @min(x_end, cc.x1);
            y_end = @min(y_end, cc.y1);
        }
        if (has_scale) {
            const sx = style.transform_sx;
            const sy = style.transform_sy;
            const inv_sx: f32 = 1.0 / sx;
            const inv_sy: f32 = 1.0 / sy;
            const ox_local: f32 = if (style.transform_origin_x_is_px)
                style.transform_origin_x
            else
                r_node.width * style.transform_origin_x;
            const oy_local: f32 = if (style.transform_origin_y_is_px)
                style.transform_origin_y
            else if (is_paged_transform)
                paged_frag_h * style.transform_origin_y
            else
                r_node.height * style.transform_origin_y;
            const anchor_x: f32 = r_node.x + ox_local;
            const anchor_y: f32 = (if (is_paged_transform)
                (if (paged_frag_h > 0.001) paged_frag_top_c else paged_page_top_c)
            else
                r_node.y) + oy_local;
            const off_w_i = @as(i32, @intCast(off_canvas.width));
            const off_h_i = @as(i32, @intCast(off_canvas.height));
            let wy: i32 = y_start;
            while (wy < y_end) : (wy += 1) {
                const src_wy = anchor_y + ((@as(f32, @floatFromInt(wy)) + 0.5) - anchor_y) * inv_sy;
                const src_iy = @as(i32, @intFromFloat(@floor(src_wy))) - off_canvas.origin_y;
                if (src_iy < 0 || src_iy >= off_h_i) continue;
                const oy = @as(usize, @intCast(src_iy));
                let wx: i32 = x_start;
                while (wx < x_end) : (wx += 1) {
                    const src_wx = anchor_x + ((@as(f32, @floatFromInt(wx)) + 0.5) - anchor_x) * inv_sx;
                    const src_ix = @as(i32, @intFromFloat(@floor(src_wx))) - off_canvas.origin_x;
                    if (src_ix < 0 || src_ix >= off_w_i) continue;
                    const ox = @as(usize, @intCast(src_ix));
                    const idx = (oy * off_w_u + ox) * 4;
                    const oa = off_canvas.pixels[idx + 3];
                    if (oa == 0) continue;
                    const sa = if (eff_op < 1.0) @as(u8, @intFromFloat(@round(@as(f32, @floatFromInt(oa)) * eff_op))) else oa;
                    if (sa == 0) continue;
                    const col = CssColor.rgba(off_canvas.pixels[idx], off_canvas.pixels[idx + 1], off_canvas.pixels[idx + 2], sa);
                    canvas.blendPixel(wx, wy, col);
                }
            }
        } else {
            let wy: i32 = y_start;
            while (wy < y_end) : (wy += 1) {
                const oy = @as(usize, @intCast(wy - off_canvas.origin_y));
                let wx: i32 = x_start;
                while (wx < x_end) : (wx += 1) {
                    const ox = @as(usize, @intCast(wx - off_canvas.origin_x));
                    const idx = (oy * off_w_u + ox) * 4;
                    const oa = off_canvas.pixels[idx + 3];
                    if (oa == 0) continue;
                    const sa = if (eff_op < 1.0) @as(u8, @intFromFloat(@round(@as(f32, @floatFromInt(oa)) * eff_op))) else oa;
                    if (sa == 0) continue;
                    const col = CssColor.rgba(off_canvas.pixels[idx], off_canvas.pixels[idx + 1], off_canvas.pixels[idx + 2], sa);
                    canvas.blendPixel(wx, wy, col);
                }
            }
        }
        return;
    }

    paintNodeCore(canvas, doc, styles, rects, node_id, vw, vh, opts, clip, abs_clip, scroll_dx, scroll_dy, abs_scroll_dx, abs_scroll_dy, group_opacity, skip_inline_text, skip_bg_node_id, is_sc_root, sc_auto, sc_pos, sc_neg_painted, null);
}

/// Resolves paint style while ensuring vertical border-radius percentages resolve against `box_h`.
fn paintTextClipMaskSubtree(
    mask_canvas: *Canvas,
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    cur_id: NodeId,
    root_id: NodeId,
    opts: *const ScreenshotOptions,
    eff_scroll_dx: f32,
    eff_scroll_dy: f32,
    active_clip: ClipRect?,
    depth: u32,
) {
    if (depth >= 64 || cur_id == NULL_NODE || @as(usize, cur_id) >= doc.nodes.items.len) return;
    const node = &doc.nodes.items[@as(usize, cur_id)];
    if (node.node_type == NodeType.Element) {
        if (cur_id != root_id && @as(usize, cur_id) < styles.len) {
            const st = &styles[@as(usize, cur_id)];
            if (st.display.isNone()) return;
            if (st.position == CssPosition.Absolute || st.position == CssPosition.Fixed) return;
        }
        let child = node.first_child;
        while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
            paintTextClipMaskSubtree(mask_canvas, doc, styles, rects, child, root_id, opts, eff_scroll_dx, eff_scroll_dy, active_clip, depth + 1);
            child = doc.nodes.items[@as(usize, child)].next_sibling;
        }
        return;
    }
    if (node.node_type != NodeType.Text || node.text_content.len == 0) return;
    if (@as(usize, cur_id) >= rects.len) return;
    let r = rects[@as(usize, cur_id)];
    if (!r.visible) return;
    r.x -= eff_scroll_dx;
    r.y -= eff_scroll_dy;

    const parent_id = node.parent;
    const has_parent_st = (parent_id != NULL_NODE && @as(usize, parent_id) < styles.len);
    const p_style_opt: (*const ComputedStyle)? = if (has_parent_st) &styles[@as(usize, parent_id)] else null;
    if (ps := p_style_opt) {
        if (ps.visibility != Visibility.Visible) return;
    }
    const mask_col = CssColor.rgba(0, 0, 0, 255);
    let fsz: f32 = 16.0;
    let is_ahem = false;
    if (ps := p_style_opt) {
        fsz = if (ps.font_size_px > 0.0) ps.font_size_px else 16.0;
        is_ahem = (ps.hasFontFamily("ahem") || ps.webfont.is_ahem);
    }
    const trimmed = std.mem.trim(u8, node.text_content, " \t\r\n");
    if (trimmed.len == 0) return;
    const scaled_h = if (is_ahem) fsz else (if (fsz >= 14.0) (fsz * 0.75) else 8.0);
    const is_mono_txt = if (ps := p_style_opt) (!is_ahem && ps.hasFontFamily("monospace")) else false;
    const text_step_x: f32 = if (is_mono_txt && fsz >= 14.0) (fsz * 0.6) else 0.0;

    const all_tf = pt_getTextRunFragments(opts);
    if (all_tf.len > 0 && @as(usize, cur_id) < opts.layout_boxes.len) {
        const tlb = &opts.layout_boxes[@as(usize, cur_id)];
        if (tlb.text_frag_count > 0) {
            const tf_s = @as(usize, tlb.text_frag_start);
            const tf_e = @min(all_tf.len, tf_s + @as(usize, tlb.text_frag_count));
            let tfi = tf_s;
            while (tfi < tf_e) : (tfi += 1) {
                const tfrag = all_tf[tfi];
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
                    mask_canvas.drawAhemTextClipped(fx, f_draw_y, seg_slice, fsz, mask_col, active_clip);
                } else if (use_vec_wf_f && pt_drawVectorWebfontText(mask_canvas, p_style_opt.?, fx, fy, f_lh, seg_slice, fsz, mask_col, active_clip)) {
                } else if (fsz >= 14.0) {
                    mask_canvas.drawScaledTextSteppedClipped(fx, f_draw_y, seg_slice, scaled_h, text_step_x, mask_col, active_clip);
                } else {
                    mask_canvas.drawTextClipped(fx + 1.0, fy + 2.0, seg_slice, mask_col, active_clip);
                }
            }
            return;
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
    const draw_y = if (is_ahem || fsz >= 14.0) (r.y + @max(0.0, (line_box_h - scaled_h) * 0.5)) else (r.y + 2.0);
    const eff_lh = if (ps := p_style_opt) (if (ps.resolvedLineHeight() > 0.0) ps.resolvedLineHeight() else fsz) else fsz;
    const allows_wrap = if (ps := p_style_opt) ps.white_space.allowsWrap() else true;
    const use_vec_wf = (!is_ahem && (if (ps_v := p_style_opt) (ps_v.webfont.font_id != 0) else false));
    if (is_ahem) {
        const eff_ws_ahem = if (ps := p_style_opt) ps.word_spacing_px else 0.0;
        if (allows_wrap && r.height >= eff_lh * 1.5 && r.width > 0.0) {
            mask_canvas.drawAhemTextWrappedClipped(r.x, r.y, r.width, eff_lh, trimmed, fsz, eff_ws_ahem, mask_col, active_clip);
        } else {
            mask_canvas.drawAhemTextClipped(r.x, draw_y, trimmed, fsz, mask_col, active_clip);
        }
    } else if (use_vec_wf && pt_drawVectorWebfontText(mask_canvas, p_style_opt.?, r.x, r.y, eff_lh, trimmed, fsz, mask_col, active_clip)) {
    } else if (fsz >= 14.0) {
        if (allows_wrap && r.height >= eff_lh * 1.5 && r.width > 0.0) {
            mask_canvas.drawScaledTextSteppedWrappedClipped(r.x, r.y, r.width, eff_lh, trimmed, scaled_h, text_step_x, mask_col, active_clip);
        } else {
            mask_canvas.drawScaledTextSteppedClipped(r.x, draw_y, trimmed, scaled_h, text_step_x, mask_col, active_clip);
        }
    } else {
        mask_canvas.drawTextClipped(r.x + 1.0, r.y + 2.0, trimmed, mask_col, active_clip);
    }
}

/// Paints `background-clip: text` backgrounds (solid color, gradients, images) into an
/// isolated offscreen canvas and masks them against opaque in-flow glyph silhouettes
/// via `DestIn` alpha compositing.
fn cloneResolvedPaintStyle(s: ResolvedPaintStyle): ResolvedPaintStyle {
    return s;
}

fn paintBackgroundClipText(
    canvas: *Canvas,
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    node_id: NodeId,
    style: *const ComputedStyle,
    effective_paint_style: ResolvedPaintStyle,
    paint_box_r: Rect,
    opts: *const ScreenshotOptions,
    eff_scroll_dx: f32,
    eff_scroll_dy: f32,
    vw: f32,
    vh: f32,
    active_clip: ClipRect?,
    has_layout_bg_pad: bool,
    collapsed_tbl_bdr_t: f32,
    collapsed_tbl_bdr_r: f32,
    collapsed_tbl_bdr_b: f32,
    collapsed_tbl_bdr_l: f32,
) {
    const has_bg = (effective_paint_style.bg_color.a > 0)
        || effective_paint_style.conic_gradient.has_gradient
        || (effective_paint_style.bg_gradient.kind != BgGradientKind.None && effective_paint_style.bg_gradient.stop_count > 0)
        || (style.bg_image_url_len > 0);
    if (!has_bg) return;

    let bg_box_r = paint_box_r;
    const is_non_atomic_inl = !style.display.is_keyword && style.display.pair.outside == .Inline && style.display.pair.inside == .Flow;
    if (is_non_atomic_inl && @as(usize, node_id) < opts.layout_boxes.len) {
        const ilb = &opts.layout_boxes[@as(usize, node_id)];
        const all_if = pt_getInlineFragments(opts);
        if (ilb.inline_frag_count > 0 && all_if.len > 0) {
            const if_s = @as(usize, ilb.inline_frag_start);
            const if_e = @min(all_if.len, if_s + @as(usize, ilb.inline_frag_count));
            let min_x: f32 = 1.0e9;
            let min_y: f32 = 1.0e9;
            let max_x: f32 = -1.0e9;
            let max_y: f32 = -1.0e9;
            let any_f = false;
            let ifi = if_s;
            while (ifi < if_e) : (ifi += 1) {
                const frag = all_if[ifi];
                const fx0 = frag.x - eff_scroll_dx;
                const fy0 = frag.y - eff_scroll_dy;
                const fx1 = fx0 + frag.width;
                const fy1 = fy0 + frag.height;
                if (fx0 < min_x) min_x = fx0;
                if (fy0 < min_y) min_y = fy0;
                if (fx1 > max_x) max_x = fx1;
                if (fy1 > max_y) max_y = fy1;
                any_f = true;
            }
            if (any_f && max_x > min_x && max_y > min_y) {
                bg_box_r = Rect{ x: min_x, y: min_y, width: max_x - min_x, height: max_y - min_y, visible: true };
            }
        }
    }

    let bx0 = @max(canvas.origin_x, @as(i32, @intFromFloat(@floor(bg_box_r.x))));
    let by0 = @max(canvas.origin_y, @as(i32, @intFromFloat(@floor(bg_box_r.y))));
    let bx1 = @min(canvas.origin_x + @as(i32, @intCast(canvas.width)), @as(i32, @intFromFloat(@ceil(bg_box_r.x + bg_box_r.width))));
    let by1 = @min(canvas.origin_y + @as(i32, @intCast(canvas.height)), @as(i32, @intFromFloat(@ceil(bg_box_r.y + bg_box_r.height))));
    if (ac := active_clip) {
        bx0 = @max(bx0, ac.x0);
        by0 = @max(by0, ac.y0);
        bx1 = @min(bx1, ac.x1);
        by1 = @min(by1, ac.y1);
    }
    if (bx1 <= bx0 || by1 <= by0) return;
    const bw = @as(u32, @intCast(bx1 - bx0));
    const bh = @as(u32, @intCast(by1 - by0));
    if (bw == 0 || bh == 0 || bw > 4096 || bh > 4096) return;

    let bg_canvas = Canvas.init(canvas.allocator, bw, bh, CssColor.rgba(0, 0, 0, 0)) catch return;
    defer bg_canvas.deinit();
    bg_canvas.origin_x = bx0;
    bg_canvas.origin_y = by0;
    bg_canvas.clip_shapes = canvas.clip_shapes;
    bg_canvas.clip_shape_depth = canvas.clip_shape_depth;
    bg_canvas.mask_layers = canvas.mask_layers;
    bg_canvas.mask_layer_depth = canvas.mask_layer_depth;

    let bg_only = cloneResolvedPaintStyle(effective_paint_style);
    bg_only.border_width = 0.0;
    bg_only.border_top_width = 0.0;
    bg_only.border_right_width = 0.0;
    bg_only.border_bottom_width = 0.0;
    bg_only.border_left_width = 0.0;
    bg_only.outline_width = 0.0;
    bg_only.box_shadow.has_shadow = false;
    bg_only.background_clip = BackgroundClip.BorderBox;
    bg_only.bg_gradient.clip_text = false;
    bg_canvas.paintBoxClipped(bg_box_r, bg_only, active_clip);

    if (style.bg_image_url_len > 0) {
        const bg_fit = switch (style.bg_size_kw) {
            .Auto => ObjectFit.Fill,
            .Contain => ObjectFit.Contain,
            .Cover => ObjectFit.Cover,
        };
        const bg_src = style.bg_image_url_buf[0..style.bg_image_url_len];
        const bg_pos_rect = if (style.bg_attachment_fixed)
            Rect{ x: 0.0, y: 0.0, width: vw, height: vh, visible: true }
        else if (has_layout_bg_pad)
            computeNodeContentRectFromPaintStyle(bg_box_r, effective_paint_style)
        else if (style.display.isTable() && style.border_collapse == BorderCollapse.Collapse && (collapsed_tbl_bdr_t > 0.0 || collapsed_tbl_bdr_r > 0.0 || collapsed_tbl_bdr_b > 0.0 || collapsed_tbl_bdr_l > 0.0))
            Rect{
                x: bg_box_r.x + collapsed_tbl_bdr_l,
                y: bg_box_r.y + collapsed_tbl_bdr_t,
                width: @max(0.0, bg_box_r.width - collapsed_tbl_bdr_l - collapsed_tbl_bdr_r),
                height: @max(0.0, bg_box_r.height - collapsed_tbl_bdr_t - collapsed_tbl_bdr_b),
                visible: bg_box_r.visible,
            }
        else
            computeNodePaddingRect(bg_box_r, effective_paint_style);
        if (std.mem.startsWith(u8, bg_src, "data:image/svg+xml") || std.mem.indexOf(u8, bg_src, ".svg") != null) {
            paintImgSvgBg(&bg_canvas, canvas.allocator, bg_src, opts.doc_url, bg_box_r, bg_pos_rect, active_clip, bg_fit, style.bg_pos, style.bg_size_w_kind, style.bg_size_w_val, style.bg_size_w_pct, style.bg_size_h_kind, style.bg_size_h_val, style.bg_size_h_pct, style.bg_repeat_x, style.bg_repeat_y, false);
        } else {
            paintPngBg(&bg_canvas, canvas.allocator, bg_src, opts.doc_url, bg_box_r, bg_pos_rect, active_clip, bg_fit, style.bg_pos, style.bg_size_w_kind, style.bg_size_w_val, style.bg_size_w_pct, style.bg_size_h_kind, style.bg_size_h_val, style.bg_size_h_pct, style.bg_repeat_x, style.bg_repeat_y, style.bg_filter_chain);
        }
    }

    let mask_canvas = Canvas.init(canvas.allocator, bw, bh, CssColor.rgba(0, 0, 0, 0)) catch return;
    defer mask_canvas.deinit();
    mask_canvas.origin_x = bx0;
    mask_canvas.origin_y = by0;
    mask_canvas.clip_shapes = canvas.clip_shapes;
    mask_canvas.clip_shape_depth = canvas.clip_shape_depth;
    mask_canvas.mask_layers = canvas.mask_layers;
    mask_canvas.mask_layer_depth = canvas.mask_layer_depth;

    paintTextClipMaskSubtree(&mask_canvas, doc, styles, rects, node_id, node_id, opts, eff_scroll_dx, eff_scroll_dy, active_clip, 0);

    const bw_u = @as(usize, bw);
    let ly: u32 = 0;
    while (ly < bh) : (ly += 1) {
        const wy = by0 + @as(i32, @intCast(ly));
        let lx: u32 = 0;
        while (lx < bw) : (lx += 1) {
            const idx = (@as(usize, ly) * bw_u + @as(usize, lx)) * 4;
            const ma = mask_canvas.pixels[idx + 3];
            if (ma == 0) continue;
            const ba = bg_canvas.pixels[idx + 3];
            if (ba == 0) continue;
            const out_a = @as(u8, @intCast((@as(u32, ba) * @as(u32, ma) + 127) / 255));
            if (out_a == 0) continue;
            const wx = bx0 + @as(i32, @intCast(lx));
            canvas.blendPixel(wx, wy, CssColor.rgba(
                bg_canvas.pixels[idx],
                bg_canvas.pixels[idx + 1],
                bg_canvas.pixels[idx + 2],
                out_a,
            ));
        }
    }
}

/// Resolves paint style while ensuring vertical border-radius percentages resolve against `box_h`.
fn extractPaintStyleWithBox(
    style: *const ComputedStyle,
    box_w: f32,
    box_h: f32,
    root_font_px: f32,
    vw: f32,
    vh: f32,
): ResolvedPaintStyle {
    let ps = style.extractPaintStyle(box_w, root_font_px, vw, vh);
    if (style.has_border_tl_radius_y || style.has_border_tr_radius_y || style.has_border_br_radius_y || style.has_border_bl_radius_y) {
        if (style.has_border_tl_radius_y) {
            ps.border_tl_radius_y = style.border_tl_radius_y.resolvePx(box_h, style.font_size_px, root_font_px, vw, vh);
        }
        if (style.has_border_tr_radius_y) {
            ps.border_tr_radius_y = style.border_tr_radius_y.resolvePx(box_h, style.font_size_px, root_font_px, vw, vh);
        }
        if (style.has_border_br_radius_y) {
            ps.border_br_radius_y = style.border_br_radius_y.resolvePx(box_h, style.font_size_px, root_font_px, vw, vh);
        }
        if (style.has_border_bl_radius_y) {
            ps.border_bl_radius_y = style.border_bl_radius_y.resolvePx(box_h, style.font_size_px, root_font_px, vw, vh);
        }
        ps.has_elliptical_border_radius = (ps.border_tl_radius_y != ps.border_tl_radius ||
            ps.border_tr_radius_y != ps.border_tr_radius ||
            ps.border_br_radius_y != ps.border_br_radius ||
            ps.border_bl_radius_y != ps.border_bl_radius);
    }
    return ps;
}

fn paintFilteredReplacedContent(
    canvas: *Canvas,
    src: []const u8,
    doc_url: []const u8,
    content_rect: Rect,
    active_clip: ClipRect?,
    style: *const ComputedStyle,
    chain: FilterChain,
) {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        if (!content_rect.visible || content_rect.width <= 0.0 || content_rect.height <= 0.0 || chain.count == 0) return;
        let cfc_pad: i32 = 0;
        let max_blur: f32 = 0.0;
        let fi: usize = 0;
        while (fi < @as(usize, chain.count)) : (fi += 1) {
            const fop = chain.ops[fi];
            if (fop.kind == FilterOpKind.Blur) {
                max_blur = @max(max_blur, fop.amount);
            } else if (fop.kind == FilterOpKind.DropShadow) {
                max_blur = @max(max_blur, fop.blur_radius + @max(@abs(fop.offset_x), @abs(fop.offset_y)));
            }
        }
        if (max_blur > 0.0) {
            cfc_pad = @as(i32, @intCast(@min(@as(u32, 128), @as(u32, @intFromFloat(@ceil(max_blur * 3.0))) + 4)));
        }
        const cr_x0 = @as(i32, @intFromFloat(@floor(content_rect.x))) - cfc_pad;
        const cr_y0 = @as(i32, @intFromFloat(@floor(content_rect.y))) - cfc_pad;
        const cr_x1 = @as(i32, @intFromFloat(@ceil(content_rect.x + content_rect.width))) + cfc_pad;
        const cr_y1 = @as(i32, @intFromFloat(@ceil(content_rect.y + content_rect.height))) + cfc_pad;
        if (cr_x1 <= cr_x0 || cr_y1 <= cr_y0) return;
        const img_w_u = @as(u32, @intCast(cr_x1 - cr_x0));
        const img_h_u = @as(u32, @intCast(cr_y1 - cr_y0));
        if (img_w_u > 4096 || img_h_u > 4096) return;
        let img_canvas = Canvas.init(canvas.allocator, img_w_u, img_h_u, CssColor.rgba(0, 0, 0, 0)) catch return;
        defer img_canvas.deinit();
        img_canvas.origin_x = cr_x0;
        img_canvas.origin_y = cr_y0;
        if (std.mem.startsWith(u8, src, "data:image/svg+xml") || std.mem.indexOf(u8, src, ".svg") != null) {
            paintImgSvgBg(&img_canvas, img_canvas.allocator, src, doc_url, content_rect, content_rect, null, style.object_fit, style.object_pos, 0, 0.0, 0.0, 0, 0.0, 0.0, BgRepeatMode.NoRepeat, BgRepeatMode.NoRepeat, true);
        } else {
            paintBackgroundImage(&img_canvas, img_canvas.allocator, src, doc_url, content_rect, null, style.object_fit, style.object_pos, style.object_view_box);
        }
        applyFilterChainToBuffer(img_canvas.allocator, img_canvas.pixels, img_w_u, img_h_u, 0, 0, img_w_u, img_h_u, chain, false);
        let wy: i32 = cr_y0;
        while (wy < cr_y1) : (wy += 1) {
            if (ac := active_clip) {
                if (wy < ac.y0 || wy >= ac.y1) continue;
            }
            const oy = @as(usize, @intCast(wy - cr_y0));
            let wx: i32 = cr_x0;
            while (wx < cr_x1) : (wx += 1) {
                if (ac := active_clip) {
                    if (wx < ac.x0 || wx >= ac.x1) continue;
                }
                const ox = @as(usize, @intCast(wx - cr_x0));
                const idx = (oy * @as(usize, img_w_u) + ox) * 4;
                const oa = img_canvas.pixels[idx + 3];
                if (oa == 0) continue;
                const col = CssColor.rgba(img_canvas.pixels[idx], img_canvas.pixels[idx + 1], img_canvas.pixels[idx + 2], oa);
                canvas.blendPixel(wx, wy, col);
            }
        }
    } else {
        * = canvas; * = src; * = doc_url; * = content_rect; * = active_clip; * = style; * = chain;
        * = chain;
        paintBackgroundImage(canvas, canvas.allocator, src, doc_url, content_rect, active_clip, style.object_fit, style.object_pos, style.object_view_box);
    }
}


fn paintNodeCore(
    canvas: *Canvas,
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    node_id: NodeId,
    vw: f32,
    vh: f32,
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
    is_sc_root: bool,
    sc_auto: (*ManagedVec<DeferredPaintItem>)?,
    sc_pos: (*ManagedVec<DeferredPaintItem>)?,
    sc_neg_painted: bool,
    backdrop_src: (*const Canvas)?,
) {
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len) {
        return;
    }
    if (group_opacity <= 0.0) {
        return;
    }
    const node = &doc.nodes.items[@as(usize, node_id)];
    let r = rects[@as(usize, node_id)];
    const style = &styles[@as(usize, node_id)];
    if (node.node_type == NodeType.Element && style.display.isNone()) {
        return;
    }
    const eff_scroll_dx: f32 = if (node.node_type == NodeType.Element && style.position == CssPosition.Fixed)
        0.0
    else if (node.node_type == NodeType.Element && style.position == CssPosition.Absolute)
        abs_scroll_dx
    else
        scroll_dx;
    const eff_scroll_dy: f32 = if (node.node_type == NodeType.Element && style.position == CssPosition.Fixed)
        0.0
    else if (node.node_type == NodeType.Element && style.position == CssPosition.Absolute)
        abs_scroll_dy
    else
        scroll_dy;
    r.x -= eff_scroll_dx;
    r.y -= eff_scroll_dy;
    const own_op = if (backdrop_src == null && node.node_type == NodeType.Element) std.math.clamp(style.opacity, 0.0, 1.0) else 1.0;
    const eff_op = group_opacity * own_op;
    if (eff_op <= 0.0) {
        return;
    }
    if (node.node_type == NodeType.Text && !r.visible) {
        if (opts.selection_spans.len > 0 && node.text_content.len > 0) {
            // Text nodes may not have standalone layout boxes; resolve position from nearest visible ancestor
            let anc = node.parent;
            while (anc != NULL_NODE && @as(usize, anc) < rects.len) {
                const ar = rects[@as(usize, anc)];
                if (ar.visible && ar.width > 0.0 && ar.height > 0.0) {
                    // Estimate horizontal offset from preceding siblings within parent
                    let prefix_chars: usize = 0;
                    let sib = doc.nodes.items[@as(usize, node.parent)].first_child;
                    while (sib != NULL_NODE && sib != node_id && @as(usize, sib) < doc.nodes.items.len) {
                        const sn = &doc.nodes.items[@as(usize, sib)];
                        if (sn.node_type == NodeType.Text) {
                            prefix_chars += sn.text_content.len;
                        } else if (sn.node_type == NodeType.Element) {
                            let c = sn.first_child;
                            while (c != NULL_NODE && @as(usize, c) < doc.nodes.items.len) {
                                const cn = &doc.nodes.items[@as(usize, c)];
                                if (cn.node_type == NodeType.Text) prefix_chars += cn.text_content.len;
                                c = cn.next_sibling;
                            }
                        }
                        sib = sn.next_sibling;
                    }
                    let si: usize = 0;
                    while (si < opts.selection_spans.len) : (si += 1) {
                        const sp = opts.selection_spans[si];
                        if (sp.node_id == node_id && sp.end_offset > sp.start_offset) {
                            const clamped_start = @min(sp.start_offset, node.text_content.len);
                            const clamped_end = @min(sp.end_offset, node.text_content.len);
                            if (clamped_end > clamped_start) {
                                const base_x = ar.x + 2.0 + @as(f32, @floatFromInt(prefix_chars)) * 8.0;
                                const hx = base_x + @as(f32, @floatFromInt(clamped_start)) * 8.0;
                                const hw = @as(f32, @floatFromInt(clamped_end - clamped_start)) * 8.0;
                                const hh = @max(ar.height, 14.0);
                                canvas.fillRectClipped(hx, ar.y, hw, hh, CssColor.rgba(51, 144, 255, 90), clip);
                            }
                        }
                    }
                    break;
                }
                anc = doc.nodes.items[@as(usize, anc)].parent;
            }
        }
        return;
    }

    let is_self_visible = (node.node_type != NodeType.Element) || (style.visibility == Visibility.Visible && r.visible);
    if (node.node_type == NodeType.Element
        && node.hasAttribute("popover")
        && (node.popover_open || node.overlay_transition_out)
        && !node.overlay_transition_in)
    {
        const bd_vis = style.backdrop_visibility ?? style.visibility;
        if (bd_vis == Visibility.Visible && style.backdrop_background_color.a > 0) {
            let bd_col = style.backdrop_background_color;
            if (eff_op < 1.0) {
                bd_col.a = @as(u8, @intFromFloat(@round(@as(f32, @floatFromInt(bd_col.a)) * eff_op)));
            }
            canvas.fillRectClipped(0.0, 0.0, vw, vh, bd_col, clip);
        }
    }
    let paint_style = extractPaintStyleWithBox(style, r.width, r.height, 16.0, vw, vh);
    if (backdrop_src != null && style.opacity < 1.0) {
        let tmp_style = style.*;
        tmp_style.opacity = 1.0;
        paint_style = extractPaintStyleWithBox(&tmp_style, r.width, r.height, 16.0, vw, vh);
    }
    const has_layout_bg_pad = (style.background_clip == BackgroundClip.ContentBox && @as(usize, node_id) < opts.layout_boxes.len && !opts.layout_boxes[@as(usize, node_id)].no_box);
    if (has_layout_bg_pad) {
        const lbox = &opts.layout_boxes[@as(usize, node_id)];
        paint_style.padding_top = lbox.padding_top;
        paint_style.padding_right = lbox.padding_right;
        paint_style.padding_bottom = lbox.padding_bottom;
        paint_style.padding_left = lbox.padding_left;
    }
    let pushed_mask_layer = false;
    let owned_mask_alpha: ([]u8)? = null;
    defer {
        if (pushed_mask_layer) canvas.popMaskLayer();
        if (ma := owned_mask_alpha) unsafe { canvas.allocator.free(ma); }
    }
    if (node.node_type == NodeType.Element && style.mask_image_kind != MaskImageKind.None) {
        if (tryPaintWrappedInlineMaskedText(canvas, doc, styles, rects, node_id, r, style, opts.doc_url, clip, eff_op)) {
            return;
        }
        const mw = @as(u32, @intFromFloat(@max(0.0, @ceil(r.width))));
        const mh = @as(u32, @intFromFloat(@max(0.0, @ceil(r.height))));
        if (mw == 0 || mh == 0) {
            if (style.mask_image_kind == MaskImageKind.Url) return;
        } else if (ma := buildComposedMaskAlpha(canvas.allocator, doc, opts.doc_url, mw, mh, style)) {
            owned_mask_alpha = ma;
            canvas.pushMaskLayer(CanvasMaskLayer{
                origin_x: @as(i32, @intFromFloat(@floor(r.x))),
                origin_y: @as(i32, @intFromFloat(@floor(r.y))),
                width: mw,
                height: mh,
                alpha: ma,
            });
            pushed_mask_layer = true;
            paint_style.mask_image_kind = MaskImageKind.None;
        } else if (style.mask_image_kind == MaskImageKind.Url) {
            return;
        }
    }
    if (group_opacity < 1.0) {
        paint_style.bg_color = scaleColorAlpha(paint_style.bg_color, group_opacity);
        paint_style.text_color = scaleColorAlpha(paint_style.text_color, group_opacity);
        paint_style.border_color = scaleColorAlpha(paint_style.border_color, group_opacity);
        paint_style.border_top_color = scaleColorAlpha(paint_style.border_top_color, group_opacity);
        paint_style.border_right_color = scaleColorAlpha(paint_style.border_right_color, group_opacity);
        paint_style.border_bottom_color = scaleColorAlpha(paint_style.border_bottom_color, group_opacity);
        paint_style.border_left_color = scaleColorAlpha(paint_style.border_left_color, group_opacity);
        paint_style.outline_color = scaleColorAlpha(paint_style.outline_color, group_opacity);
        if (paint_style.box_shadow.has_shadow) {
            paint_style.box_shadow.color = scaleColorAlpha(paint_style.box_shadow.color, group_opacity);
        }
        if (paint_style.conic_gradient.has_gradient) {
            let si: usize = 0;
            while (si < paint_style.conic_gradient.stop_count) : (si += 1) {
                paint_style.conic_gradient.stops[si].color = scaleColorAlpha(paint_style.conic_gradient.stops[si].color, group_opacity);
            }
        }
        if (paint_style.bg_gradient.kind != BgGradientKind.None) {
            let gi: usize = 0;
            while (gi < paint_style.bg_gradient.stop_count) : (gi += 1) {
                paint_style.bg_gradient.stops[gi].color = scaleColorAlpha(paint_style.bg_gradient.stops[gi].color, group_opacity);
            }
        }
        paint_style.text_fill_color = scaleColorAlpha(paint_style.text_fill_color, group_opacity);
        if (paint_style.has_caret_color) {
            paint_style.caret_color = scaleColorAlpha(paint_style.caret_color, group_opacity);
        }
    }

    // Choose active clip based on CSS positioning containing-block rules:
    // - position: fixed escapes all ancestor overflow clips (uses viewport).
    // - position: absolute uses the clip established by its positioned containing block,
    //   escaping any static overflow:hidden ancestors in between.
    // - in-flow / relative uses the normal ancestor overflow clip.
    const base_clip: ClipRect? = if (style.position == CssPosition.Fixed)
        null
    else if (style.position == CssPosition.Absolute)
        abs_clip
    else
        clip;

    // Legacy `clip: rect(t, r, b, l)` applies to abs/fixed elements and wraps both outline and box
    let box_outer_clip = base_clip;
    if (node.node_type == NodeType.Element && style.legacy_clip.has_clip && (style.position == CssPosition.Absolute || style.position == CssPosition.Fixed)) {
        const lc = style.legacy_clip;
        const t_px = if (lc.top.is_auto) 0.0 else lc.top.resolvePx(r.height, style.font_size_px, 16.0, vw, vh);
        const r_px = if (lc.right.is_auto) r.width else lc.right.resolvePx(r.width, style.font_size_px, 16.0, vw, vh);
        const b_px = if (lc.bottom.is_auto) r.height else lc.bottom.resolvePx(r.height, style.font_size_px, 16.0, vw, vh);
        const l_px = if (lc.left.is_auto) 0.0 else lc.left.resolvePx(r.width, style.font_size_px, 16.0, vw, vh);
        const lx0 = @as(i32, @intFromFloat(@round(r.x + l_px)));
        const ly0 = @as(i32, @intFromFloat(@round(r.y + t_px)));
        const lx1 = @as(i32, @intFromFloat(@round(r.x + r_px)));
        const ly1 = @as(i32, @intFromFloat(@round(r.y + b_px)));
        const leg_rect = ClipRect{ x0: lx0, y0: ly0, x1: lx1, y1: ly1 };
        if (cc := box_outer_clip) {
            box_outer_clip = cc.intersect(leg_rect);
        } else {
            box_outer_clip = leg_rect;
        }
    }

    // Modern `clip-path: inset(t, r, b, l)` clips the box and its children
    let active_clip = box_outer_clip;
    if (node.node_type == NodeType.Element && style.clip_path_inset.has_clip) {
        const cp = style.clip_path_inset;
        const ref_r = resolveClipRefBoxRect(cp.ref_box, r, style, paint_style, vw, vh);
        const t_px = cp.top.resolvePx(ref_r.height, style.font_size_px, 16.0, vw, vh);
        const r_px = cp.right.resolvePx(ref_r.width, style.font_size_px, 16.0, vw, vh);
        const b_px = cp.bottom.resolvePx(ref_r.height, style.font_size_px, 16.0, vw, vh);
        const l_px = cp.left.resolvePx(ref_r.width, style.font_size_px, 16.0, vw, vh);
        const cx0 = @as(i32, @intFromFloat(@round(ref_r.x + l_px)));
        const cy0 = @as(i32, @intFromFloat(@round(ref_r.y + t_px)));
        const cx1 = @as(i32, @intFromFloat(@round(ref_r.x + ref_r.width - r_px)));
        const cy1 = @as(i32, @intFromFloat(@round(ref_r.y + ref_r.height - b_px)));
        const cp_rect = ClipRect{ x0: cx0, y0: cy0, x1: cx1, y1: cy1 };
        if (cc := active_clip) {
            active_clip = cc.intersect(cp_rect);
        } else {
            active_clip = cp_rect;
        }
    }

    let pushed_clip_shape = false;
    defer if (pushed_clip_shape) canvas.popClipShape();
    if (node.node_type == NodeType.Element && style.clip_path.kind == ClipPathKind.Url) {
        applyUrlClipPathBackdropInvert(canvas, backdrop_src, doc, styles, r, style, is_self_visible, active_clip);
    } else if (node.node_type == NodeType.Element && style.clip_path.kind != ClipPathKind.None) {
        const ref_r = resolveClipRefBoxRect(style.clip_path.ref_box, r, style, paint_style, vw, vh);
        let resolved_shape = resolveClipShape(style.clip_path, ref_r, style.font_size_px, vw, vh);
        if (style.clip_path.kind == ClipPathKind.Box && style.clip_path.ref_box == ClipRefBox.BorderBox) {
            resolved_shape.round_radius = paint_style.border_radius;
        }
        canvas.pushClipShape(resolved_shape);
        pushed_clip_shape = true;
    }

    if (node.node_type == NodeType.Element && node_id != doc.root_element && is_self_visible && style.has_backdrop_filter && (style.backdrop_filter_chain.count > 0 || style.backdrop_filter_chain.url_id.len > 0) && style.clip_path.kind != ClipPathKind.Url) {
        if (bsrc := backdrop_src) {
            paintBackdropFilterToCanvas(bsrc, canvas, doc, r, style, &paint_style, active_clip, 1.0);
        }
    }

    // Paint outline AFTER clip-path layer is pushed so clip-path clips outline as required by CSS Masking 1 §5.1.
    if (is_self_visible && node.node_type == NodeType.Element && paint_style.outline_width > 0.0 && paint_style.outline_color.a > 0) {
        canvas.paintOutlineClipped(r, paint_style, active_clip);
    }

    let effective_paint_style = paint_style;
    if (node_id == skip_bg_node_id) {
        effective_paint_style.bg_color = CssColor.rgba(0, 0, 0, 0);
        effective_paint_style.bg_gradient.kind = BgGradientKind.None;
        effective_paint_style.bg_gradient.stop_count = 0;
        effective_paint_style.conic_gradient.has_gradient = false;
    }
    if (node.hasTag("svg") && style.has_fill_current_color) {
        // `fill: currentColor` on <svg> applies to child shapes/<use>, not the <svg> box background itself
        effective_paint_style.bg_color = CssColor.rgba(0, 0, 0, 0);
    }
    if (effective_paint_style.bg_color.a == 0 && (node.hasTag("rect") || node.hasTag("circle") || node.hasTag("path") || node.hasTag("polygon"))) {
        if (fa := node.getAttribute("fill")) {
            if (std.ascii.eqlIgnoreCase(fa, "currentcolor")) {
                effective_paint_style.bg_color = style.color;
            } else if (c := CssColor.parse(fa)) {
                effective_paint_style.bg_color = c;
            }
        }
    }

    let child_clip = active_clip;
    let overflow_round_clip: ResolvedClipShape? = null;
    // CSS Overflow Level 3 §3.1: overflow on the root element propagates to the viewport,
    // and when the root element has `overflow: visible`, overflow on <body> propagates to the
    // viewport as well, so neither clips its own descendants to its padding box.
    let is_viewport_propagated_overflow = (node_id == doc.root_element || node.hasTag("html"));
    if (!is_viewport_propagated_overflow && node.hasTag("body") && node.parent == doc.root_element && @as(usize, doc.root_element) < styles.len) {
        const root_st = &styles[@as(usize, doc.root_element)];
        if (root_st.overflow_x == OverflowMode.Visible && root_st.overflow_y == OverflowMode.Visible) {
            is_viewport_propagated_overflow = true;
        }
    }
    const clip_x = !is_viewport_propagated_overflow && style.clipsOverflowX();
    const clip_y = !is_viewport_propagated_overflow && style.clipsOverflowY();
    if (node.node_type == NodeType.Element && (clip_x || clip_y) && r.width >= 0.0 && r.height >= 0.0) {
        const pad_r = Rect{
            x: r.x + style.border_left_width,
            y: r.y + style.border_top_width,
            width: @max(0.0, r.width - style.border_left_width - style.border_right_width),
            height: @max(0.0, r.height - style.border_top_width - style.border_bottom_width),
            visible: r.visible,
        };
        const box_clip = ClipRect.fromRect(pad_r);
        const own_clip = ClipRect {
            x0: if (clip_x) box_clip.x0 else -100000000,
            y0: if (clip_y) box_clip.y0 else -100000000,
            x1: if (clip_x) box_clip.x1 else 100000000,
            y1: if (clip_y) box_clip.y1 else 100000000,
        };
        if (cc := child_clip) {
            child_clip = cc.intersect(own_clip);
        } else {
            child_clip = own_clip;
        }
        if (clip_x && clip_y && pad_r.width > 0.0 && pad_r.height > 0.0) {
            let eff_br = paint_style.border_radius;
            if (eff_br <= 0.0 && (paint_style.border_tl_radius > 0.0 || paint_style.border_tr_radius > 0.0 || paint_style.border_br_radius > 0.0 || paint_style.border_bl_radius > 0.0)) {
                eff_br = @min(@min(paint_style.border_tl_radius, paint_style.border_tr_radius), @min(paint_style.border_br_radius, paint_style.border_bl_radius));
            }
            if (eff_br > 0.0) {
                const max_bw = @max(@max(style.border_left_width, style.border_right_width), @max(style.border_top_width, style.border_bottom_width));
                const inner_r = @max(0.0, eff_br - max_bw);
                if (inner_r > 0.0) {
                    overflow_round_clip = ResolvedClipShape {
                        kind: ClipPathKind.Box,
                        cx: pad_r.x,
                        cy: pad_r.y,
                        rx: pad_r.width,
                        ry: pad_r.height,
                        round_radius: inner_r,
                    };
                }
            }
        }
    }
    const child_abs_clip: ClipRect? = if (style.position != CssPosition.Static) child_clip else abs_clip;
    comptime if (BuildProfile.ENABLE_PDF_PRINT) {
        const cur_pf = getPagedTransformFilter();
        if (cur_pf.active) {
            if (node_id == cur_pf.root_node_id) {
                if (!cur_pf.has_root_frag) {
                    is_self_visible = false;
                } else {
                    const frag_clip = ClipRect{
                        x0: -100000000,
                        y0: cur_pf.frag_y0,
                        x1: 100000000,
                        y1: cur_pf.frag_y1,
                    };
                    if (cc := active_clip) {
                        active_clip = cc.intersect(frag_clip);
                    } else {
                        active_clip = frag_clip;
                    }
                    if (bc := box_outer_clip) {
                        box_outer_clip = bc.intersect(frag_clip);
                    } else {
                        box_outer_clip = frag_clip;
                    }
                }
            } else if (!painterNodeItselfTouchesPrintPage(doc, styles, rects, opts, node_id, cur_pf.page_top, cur_pf.page_bot)) {
                is_self_visible = false;
            }
        }
    }

    let own_scroll_l: f32 = 0.0;
    let own_scroll_t: f32 = 0.0;
    if (node.node_type == NodeType.Element && node_id != doc.root_element && !node.hasTag("html") && opts.scroll_offsets.len > 0) {
        let soi: usize = 0;
        while (soi < opts.scroll_offsets.len) : (soi += 1) {
            if (opts.scroll_offsets[soi].node_id == node_id) {
                own_scroll_l = opts.scroll_offsets[soi].scroll_left;
                own_scroll_t = opts.scroll_offsets[soi].scroll_top;
                break;
            }
        }
    }
    const child_scroll_dx = eff_scroll_dx + own_scroll_l;
    const child_scroll_dy = eff_scroll_dy + own_scroll_t;
    const child_abs_scroll_dx = if (style.position != CssPosition.Static) child_scroll_dx else abs_scroll_dx;
    const child_abs_scroll_dy = if (style.position != CssPosition.Static) child_scroll_dy else abs_scroll_dy;

    if (node.node_type == NodeType.Element && is_self_visible) {
        paintElementListMarker(canvas, doc, styles, rects, node_id, node, style, r, effective_paint_style, paint_style, opts, eff_scroll_dx, eff_scroll_dy, vw, vh, active_clip);
        const svg_handled = paintSvgElementNode(canvas, doc, styles, node_id, node, style, r, effective_paint_style, active_clip, child_clip);
        if (svg_handled == 2) {
            return;
        }
        if (svg_handled == 0) {
            let paint_box_r = r;
            let skip_table_box_paint = false;
            let collapsed_tbl_bdr_t: f32 = 0.0;
            let collapsed_tbl_bdr_r: f32 = 0.0;
            let collapsed_tbl_bdr_b: f32 = 0.0;
            let collapsed_tbl_bdr_l: f32 = 0.0;
            let skip_row_bg_for_cells = false;
            let collapsed_cell_corners: CollapsedCornerColors? = null;
            if (style.display.isTable()) {
                paint_box_r = computeTableGridPaintRect(doc, styles, rects, node_id, r, eff_scroll_dy, vw, vh);
                if (style.border_collapse == BorderCollapse.Collapse && hasTableRowOrGroupContent(doc, styles, node_id, 0)) {
                    collapsed_tbl_bdr_t = effective_paint_style.border_top_width * 0.5;
                    collapsed_tbl_bdr_r = effective_paint_style.border_right_width * 0.5;
                    collapsed_tbl_bdr_b = effective_paint_style.border_bottom_width * 0.5;
                    collapsed_tbl_bdr_l = effective_paint_style.border_left_width * 0.5;
                    // Outer cells paint resolved collapsed outer borders (CSS 2.1 §17.6.2.1).
                    effective_paint_style.border_width = 0.0;
                    effective_paint_style.border_top_width = 0.0;
                    effective_paint_style.border_right_width = 0.0;
                    effective_paint_style.border_bottom_width = 0.0;
                    effective_paint_style.border_left_width = 0.0;
                }
            } else if (style.border_collapse == BorderCollapse.Separate) {
                if (style.display.isTableRow() || style.display.isTableRowGroup()) {
                    // CSS 2.1 §17.6.1: Borders do not apply to rows/row-groups in separated borders model.
                    effective_paint_style.border_width = 0.0;
                    effective_paint_style.border_top_width = 0.0;
                    effective_paint_style.border_right_width = 0.0;
                    effective_paint_style.border_bottom_width = 0.0;
                    effective_paint_style.border_left_width = 0.0;
                    if (!hasTableRowOrGroupContent(doc, styles, node_id, 0)) {
                        skip_table_box_paint = true;
                    } else if (pt_findEnclosingTable(doc, styles, node_id) != NULL_NODE) {
                        // CSS 2.1 §17.5.1: Row & row-group backgrounds paint only behind cells.
                        effective_paint_style.bg_color = CssColor.rgba(0, 0, 0, 0);
                        skip_row_bg_for_cells = true;
                    }
                } else if (style.display.isTableCell() && style.empty_cells_hide) {
                    if (isTableCellEmptyForEmptyCells(doc, styles, node_id, 0)) {
                        skip_table_box_paint = true;
                    }
                }
            } else if (style.border_collapse == BorderCollapse.Collapse) {
                if (style.display.isTableCell()) {
                    collapsed_cell_corners = applyCollapsedBorderPaintToCell(doc, styles, node_id, &effective_paint_style);
                } else if ((style.display.isTableRow() || style.display.isTableRowGroup()) && hasTableRowOrGroupContent(doc, styles, node_id, 0) && pt_findEnclosingTable(doc, styles, node_id) != NULL_NODE) {
                    effective_paint_style.bg_color = CssColor.rgba(0, 0, 0, 0);
                    skip_row_bg_for_cells = true;
                } else if (style.display.isTableRow()) {
                    effective_paint_style.border_width = 0.0;
                    effective_paint_style.border_top_width = 0.0;
                    effective_paint_style.border_right_width = 0.0;
                    effective_paint_style.border_bottom_width = 0.0;
                    effective_paint_style.border_left_width = 0.0;
                }
            }
            if (style.display.isTableCell() && !skip_table_box_paint) {
                paintTableLayersBehindCell(canvas, opts.doc_url, doc, styles, rects, node_id, paint_box_r, eff_scroll_dx, eff_scroll_dy, active_clip, group_opacity);
            }
            if (!skip_table_box_paint) {
                let box_paint_style = effective_paint_style;
                if (style.border_image_source_url.len > 0) {
                    box_paint_style.border_color = CssColor.rgba(0, 0, 0, 0);
                    box_paint_style.border_top_color = CssColor.rgba(0, 0, 0, 0);
                    box_paint_style.border_right_color = CssColor.rgba(0, 0, 0, 0);
                    box_paint_style.border_bottom_color = CssColor.rgba(0, 0, 0, 0);
                    box_paint_style.border_left_color = CssColor.rgba(0, 0, 0, 0);
                }
                if (cc := collapsed_cell_corners) {
                    if (box_paint_style.bg_color.a > 0) {
                        const table_id_bg = pt_findEnclosingTable(doc, styles, node_id);
                        if (table_id_bg != NULL_NODE && @as(usize, table_id_bg) < styles.len) {
                            let all_min_x: f32 = 0.0;
                            let all_min_y: f32 = 0.0;
                            let all_max_x: f32 = 0.0;
                            let all_max_y: f32 = 0.0;
                            let all_any = false;
                            pt_unionCellsInSubtree(doc, styles, rects, table_id_bg, eff_scroll_dx, eff_scroll_dy, &all_min_x, &all_min_y, &all_max_x, &all_max_y, &all_any, 0);
                            if (all_any) {
                                const tbl_st_bg = &styles[@as(usize, table_id_bg)];
                                let max_bt: f32 = if (tbl_st_bg.border_top_style == 1) tbl_st_bg.border_top_width else 0.0;
                                let max_br: f32 = if (tbl_st_bg.border_right_style == 1) tbl_st_bg.border_right_width else 0.0;
                                let max_bb: f32 = if (tbl_st_bg.border_bottom_style == 1) tbl_st_bg.border_bottom_width else 0.0;
                                let max_bl: f32 = if (tbl_st_bg.border_left_style == 1) tbl_st_bg.border_left_width else 0.0;
                                pt_maxEdgeCellCollapsedBorders(doc, styles, rects, table_id_bg, eff_scroll_dx, eff_scroll_dy, all_min_x, all_min_y, all_max_x, all_max_y, &max_bt, &max_br, &max_bb, &max_bl, 0);
                                const bg_grid_x0 = all_min_x + max_bl * 0.5;
                                const bg_grid_y0 = all_min_y + max_bt * 0.5;
                                const bg_grid_x1 = all_max_x - max_br * 0.5;
                                const bg_grid_y1 = all_max_y - max_bb * 0.5;
                                if (bg_grid_x1 > bg_grid_x0 && bg_grid_y1 > bg_grid_y0) {
                                    const bg_r = pt_clampRectToGrid(paint_box_r, bg_grid_x0, bg_grid_y0, bg_grid_x1, bg_grid_y1);
                                    let bg_only = box_paint_style;
                                    bg_only.border_width = 0.0;
                                    bg_only.border_top_width = 0.0;
                                    bg_only.border_right_width = 0.0;
                                    bg_only.border_bottom_width = 0.0;
                                    bg_only.border_left_width = 0.0;
                                    canvas.paintBoxClipped(bg_r, bg_only, active_clip);
                                    box_paint_style.bg_color = CssColor.rgba(0, 0, 0, 0);
                                }
                            }
                        }
                    }
                    canvas.paintBoxClippedWithCorners(paint_box_r, box_paint_style, active_clip, cc);
                } else {
                    let painted_inline_frags = false;
                    const is_non_atomic_inl = !style.display.is_keyword && style.display.pair.outside == .Inline && style.display.pair.inside == .Flow;
                    if (is_non_atomic_inl && @as(usize, node_id) < opts.layout_boxes.len) {
                        const ilb = &opts.layout_boxes[@as(usize, node_id)];
                        const all_if = pt_getInlineFragments(opts);
                        if (ilb.inline_frag_count > 0 && all_if.len > 0) {
                            const if_s = @as(usize, ilb.inline_frag_start);
                            const if_e = @min(all_if.len, if_s + @as(usize, ilb.inline_frag_count));
                            let ifi = if_s;
                            while (ifi < if_e) : (ifi += 1) {
                                const frag = all_if[ifi];
                                const frag_r = Rect{
                                    x: frag.x - eff_scroll_dx,
                                    y: frag.y - eff_scroll_dy,
                                    width: frag.width,
                                    height: frag.height,
                                    visible: true,
                                };
                                let frag_style = box_paint_style;
                                if (!frag.has_left_edge || !frag.has_right_edge) {
                                    const has_psb = (frag_style.border_top_width > 0.0 || frag_style.border_right_width > 0.0 || frag_style.border_bottom_width > 0.0 || frag_style.border_left_width > 0.0);
                                    if (!has_psb && frag_style.border_width > 0.0) {
                                        frag_style.border_top_width = frag_style.border_width;
                                        frag_style.border_right_width = frag_style.border_width;
                                        frag_style.border_bottom_width = frag_style.border_width;
                                        frag_style.border_left_width = frag_style.border_width;
                                    }
                                    frag_style.border_width = 0.0;
                                    const has_pcr = (frag_style.border_tl_radius > 0.0 || frag_style.border_tr_radius > 0.0 || frag_style.border_br_radius > 0.0 || frag_style.border_bl_radius > 0.0);
                                    if (!has_pcr && frag_style.border_radius > 0.0) {
                                        frag_style.border_tl_radius = frag_style.border_radius;
                                        frag_style.border_tr_radius = frag_style.border_radius;
                                        frag_style.border_br_radius = frag_style.border_radius;
                                        frag_style.border_bl_radius = frag_style.border_radius;
                                    }
                                    frag_style.border_radius = 0.0;
                                    if (!frag.has_left_edge) {
                                        frag_style.border_left_width = 0.0;
                                        frag_style.border_tl_radius = 0.0;
                                        frag_style.border_bl_radius = 0.0;
                                    }
                                    if (!frag.has_right_edge) {
                                        frag_style.border_right_width = 0.0;
                                        frag_style.border_tr_radius = 0.0;
                                        frag_style.border_br_radius = 0.0;
                                    }
                                }
                                canvas.paintBoxClipped(frag_r, frag_style, active_clip);
                            }
                            painted_inline_frags = true;
                        }
                    }
                    if (!painted_inline_frags) {
                        canvas.paintBoxClipped(paint_box_r, box_paint_style, active_clip);
                    }
                }
                if (!skip_row_bg_for_cells && node_id != skip_bg_node_id && style.bg_image_url_len > 0 && style.background_clip != BackgroundClip.Text) {
                    const bg_fit = switch (style.bg_size_kw) {
                        .Auto => ObjectFit.Fill,
                        .Contain => ObjectFit.Contain,
                        .Cover => ObjectFit.Cover,
                    };
                    const has_vis_bdr = (effective_paint_style.border_top_width > 0.0 && effective_paint_style.border_top_color.a > 0 && style.border_top_style == 1)
                        || (effective_paint_style.border_right_width > 0.0 && effective_paint_style.border_right_color.a > 0 && style.border_right_style == 1)
                        || (effective_paint_style.border_bottom_width > 0.0 && effective_paint_style.border_bottom_color.a > 0 && style.border_bottom_style == 1)
                        || (effective_paint_style.border_left_width > 0.0 && effective_paint_style.border_left_color.a > 0 && style.border_left_style == 1);
                    const bg_rect = if (style.background_clip == BackgroundClip.ContentBox)
                        (if (has_layout_bg_pad) computeNodeContentRectFromPaintStyle(paint_box_r, effective_paint_style) else computeNodeContentRect(paint_box_r, style, effective_paint_style, vw, vh))
                    else if (style.background_clip == BackgroundClip.PaddingBox || has_vis_bdr)
                        computeNodePaddingRect(paint_box_r, effective_paint_style)
                    else
                        paint_box_r;
                    const bg_src = style.bg_image_url_buf[0..style.bg_image_url_len];
                    const bg_pos_rect = if (style.bg_attachment_fixed)
                        Rect{ x: 0.0, y: 0.0, width: vw, height: vh, visible: true }
                    else if (style.background_clip == BackgroundClip.ContentBox)
                        (if (has_layout_bg_pad) computeNodeContentRectFromPaintStyle(paint_box_r, effective_paint_style) else computeNodeContentRect(paint_box_r, style, effective_paint_style, vw, vh))
                    else if (style.display.isTable() && style.border_collapse == BorderCollapse.Collapse && (collapsed_tbl_bdr_t > 0.0 || collapsed_tbl_bdr_r > 0.0 || collapsed_tbl_bdr_b > 0.0 || collapsed_tbl_bdr_l > 0.0))
                        Rect{
                            x: paint_box_r.x + collapsed_tbl_bdr_l,
                            y: paint_box_r.y + collapsed_tbl_bdr_t,
                            width: @max(0.0, paint_box_r.width - collapsed_tbl_bdr_l - collapsed_tbl_bdr_r),
                            height: @max(0.0, paint_box_r.height - collapsed_tbl_bdr_t - collapsed_tbl_bdr_b),
                            visible: paint_box_r.visible,
                        }
                    else
                        computeNodePaddingRect(paint_box_r, effective_paint_style);
                    if (std.mem.startsWith(u8, bg_src, "data:image/svg+xml") || std.mem.indexOf(u8, bg_src, ".svg") != null) {
                        paintImgSvgBg(canvas, canvas.allocator, bg_src, opts.doc_url, bg_rect, bg_pos_rect, active_clip, bg_fit, style.bg_pos, style.bg_size_w_kind, style.bg_size_w_val, style.bg_size_w_pct, style.bg_size_h_kind, style.bg_size_h_val, style.bg_size_h_pct, style.bg_repeat_x, style.bg_repeat_y, false);
                    } else {
                        paintPngBg(canvas, canvas.allocator, bg_src, opts.doc_url, bg_rect, bg_pos_rect, active_clip, bg_fit, style.bg_pos, style.bg_size_w_kind, style.bg_size_w_val, style.bg_size_w_pct, style.bg_size_h_kind, style.bg_size_h_val, style.bg_size_h_pct, style.bg_repeat_x, style.bg_repeat_y, style.bg_filter_chain);
                    }
                }
                if (style.border_image_source_url.len > 0) {
                    * = paintBorderImage(canvas, canvas.allocator, style, effective_paint_style, paint_box_r, opts.doc_url, active_clip);
                }
                if (style.border_collapse == BorderCollapse.Collapse && style.display.isTableRow() && !hasTableRowOrGroupContent(doc, styles, node_id, 0) && paint_box_r.height > 0.0) {
                    paintCollapsedEmptyRowBorders(canvas, doc, styles, rects, node_id, paint_box_r, eff_scroll_dx, active_clip, eff_op);
                }
                if (!skip_row_bg_for_cells && node_id != skip_bg_node_id && style.background_clip == BackgroundClip.Text) {
                    paintBackgroundClipText(
                        canvas,
                        doc,
                        styles,
                        rects,
                        node_id,
                        style,
                        effective_paint_style,
                        paint_box_r,
                        opts,
                        eff_scroll_dx,
                        eff_scroll_dy,
                        vw,
                        vh,
                        active_clip,
                        has_layout_bg_pad,
                        collapsed_tbl_bdr_t,
                        collapsed_tbl_bdr_r,
                        collapsed_tbl_bdr_b,
                        collapsed_tbl_bdr_l,
                    );
                }
            }
        }

        let replaced_src: ([]const u8)? = if (style.content_url.len > 0) style.content_url else null;
        if (replaced_src == null && node.hasTag("img")) {
            replaced_src = node.getAttribute("src");
        }
        if (src := replaced_src) {
            const content_rect = computeNodeContentRect(r, style, effective_paint_style, vw, vh);
            let eff_cfc = style.content_filter_chain;
            if (eff_cfc.count == 0 && eff_cfc.url_id.len > 0) {
                eff_cfc = resolveSvgFilterChainFromDoc(doc, eff_cfc);
            }
            if (eff_cfc.count > 0) {
                paintFilteredReplacedContent(canvas, src, opts.doc_url, content_rect, active_clip, style, eff_cfc);
            } else if (std.mem.startsWith(u8, src, "data:image/svg+xml") || std.mem.indexOf(u8, src, ".svg") != null) {
                paintImgSvgBg(canvas, canvas.allocator, src, opts.doc_url, content_rect, content_rect, active_clip, style.object_fit, style.object_pos, 0, 0.0, 0.0, 0, 0.0, 0.0, BgRepeatMode.NoRepeat, BgRepeatMode.NoRepeat, true);
            } else {
                paintBackgroundImage(canvas, canvas.allocator, src, opts.doc_url, content_rect, active_clip, style.object_fit, style.object_pos, style.object_view_box);
            }
        }

        let cbi: usize = 0;
        while (cbi < opts.canvas_bitmaps.len) : (cbi += 1) {
            const cb = &opts.canvas_bitmaps[cbi];
            if (cb.node_id == node_id && cb.pixels.len >= @as(usize, cb.width) * @as(usize, cb.height) * 4) {
                const content_rect = computeNodeContentRect(r, style, effective_paint_style, vw, vh);
                const vb = style.object_view_box.computeRect(@as(f32, @floatFromInt(cb.width)), @as(f32, @floatFromInt(cb.height)));
                if (vb.width > 0.0 && vb.height > 0.0) {
                    const placed = computePlacedImageRect(content_rect, vb.width, vb.height, style.object_fit, style.object_pos);
                    const cclip = intersectBoxClip(content_rect, active_clip);
                    const dst_w = @as(u32, @intFromFloat(@max(1.0, @ceil(placed.width))));
                    const dst_h = @as(u32, @intFromFloat(@max(1.0, @ceil(placed.height))));
                    canvas.blitSubScaledRgbaClipped(@as(i32, @intFromFloat(@floor(placed.x))), @as(i32, @intFromFloat(@floor(placed.y))), dst_w, dst_h, cb.pixels, cb.width, cb.height, vb.x, vb.y, vb.width, vb.height, cclip);
                }
                break;
            }
        }
        
        if (paintElementFormsAndPseudos(canvas, doc, styles, rects, node_id, node, style, r, effective_paint_style, paint_style, opts, eff_scroll_dx, eff_scroll_dy, vw, vh, group_opacity, is_self_visible, active_clip)) {
            return;
        }
    } else if (!skip_inline_text && node.node_type == NodeType.Text && node.text_content.len > 0 && !isSlottedUnderBidiBlock(doc, styles, node_id)) {
        paintTextNodeContent(canvas, doc, styles, rects, node_id, node, r, opts, eff_scroll_dx, eff_scroll_dy, abs_scroll_dx, abs_scroll_dy, vw, vh, group_opacity, active_clip);
    }
    let pushed_overflow_round_clip = false;
    defer if (pushed_overflow_round_clip) canvas.popClipShape();
    if (orc := overflow_round_clip) {
        canvas.pushClipShape(orc);
        pushed_overflow_round_clip = true;
    }

    let child_skip_inline = skip_inline_text;
    if (node.node_type == NodeType.Element) {
        if (isBlockOrOutOfFlowForBidi(node, style)) {
            child_skip_inline = false;
            if (needsBidiParagraphPaint(doc, styles, node_id)) {
                paintBlockBidiParagraphs(canvas, doc, styles, rects, node_id, r, eff_scroll_dx, eff_scroll_dy, vw, vh, child_clip, eff_op);
                child_skip_inline = true;
            }
        }
    }

    const is_flex_or_grid_parent = node.node_type == NodeType.Element
        && !style.display.is_keyword
        && (style.display.pair.inside == .Flex || style.display.pair.inside == .Grid);

    let ordered_children = ManagedVec<NodeId>.init(canvas.allocator);
    let scan = node.first_child;
    while (scan != NULL_NODE) {
        ordered_children.push(scan) catch break;
        scan = doc.nodes.items[@as(usize, scan)].next_sibling;
    }

    if (is_flex_or_grid_parent && ordered_children.items.len > 1) {
        let oi: usize = 1;
        while (oi < ordered_children.items.len) : (oi += 1) {
            const key_id = ordered_children.items[oi];
            const key_ord: i32 = if (@as(usize, key_id) < styles.len && styles[@as(usize, key_id)].position != CssPosition.Absolute && styles[@as(usize, key_id)].position != CssPosition.Fixed)
                styles[@as(usize, key_id)].order
            else
                0;
            let oj: usize = oi;
            while (oj > 0) : (oj -= 1) {
                const prev_id = ordered_children.items[oj - 1];
                const prev_ord: i32 = if (@as(usize, prev_id) < styles.len && styles[@as(usize, prev_id)].position != CssPosition.Absolute && styles[@as(usize, prev_id)].position != CssPosition.Fixed)
                    styles[@as(usize, prev_id)].order
                else
                    0;
                if (prev_ord <= key_ord) break;
                ordered_children.items[oj] = prev_id;
            }
            ordered_children.items[oj] = key_id;
        }
    }

    const owns_auto_layer: bool = (sc_auto == null);
    const owns_sc: bool = is_sc_root || (sc_pos == null);

    // Layer 2: negative z-index child stacking contexts within this stacking context.
    if (owns_sc && scSubtreeHasNegZ(doc, styles, node_id, 0)) {
        let neg_items = ManagedVec<DeferredPaintItem>.init(canvas.allocator);
        collectNegZInStackingContext(
            canvas.allocator,
            doc,
            styles,
            rects,
            node_id,
            opts,
            child_clip,
            child_abs_clip,
            child_scroll_dx,
            child_scroll_dy,
            child_abs_scroll_dx,
            child_abs_scroll_dy,
            eff_op,
            child_skip_inline,
            skip_bg_node_id,
            &neg_items,
            0,
        );
        sortDeferredByZ(neg_items.items);
        for (item of neg_items.items) {
            paintNodeRecursive(canvas, doc, styles, rects, item.node_id, vw, vh, opts, item.clip, item.abs_clip, item.scroll_dx, item.scroll_dy, item.abs_scroll_dx, item.abs_scroll_dy, item.group_opacity, item.skip_inline_text, item.skip_bg_node_id, true, null, null, false);
        }
    }

    let local_auto = ManagedVec<DeferredPaintItem>.init(canvas.allocator);
    let local_pos = ManagedVec<DeferredPaintItem>.init(canvas.allocator);
    const active_neg_painted: bool = owns_sc || sc_neg_painted;
    const defer_rc: ResolvedClipShape? = if (!owns_auto_layer) overflow_round_clip else null;

    const is_multicol_parent: bool = node.node_type == NodeType.Element
        && style.column_count >= 2
        && ((!style.display.is_keyword && style.display.pair.outside == .Block && style.display.pair.inside == .Flow) || style.display.isFlowRoot() || style.display.isInlineBlock());
    let mc_cx: f32 = 0.0;
    let mc_cy: f32 = 0.0;
    let mc_cw: f32 = 0.0;
    let mc_ch: f32 = 0.0;
    let mc_col_inline: f32 = 0.0;
    let mc_col_block: f32 = 0.0;
    let mc_col_stride: f32 = 0.0;
    let mc_is_vert: bool = false;
    let mc_is_vrl: bool = false;
    let mc_is_paged: bool = false;
    let mc_page_h: f32 = 0.0;
    let mc_first_row_cap: f32 = 0.0;
    if (is_multicol_parent) {
        const root_fs_mc: f32 = if (doc.root_element != NULL_NODE && @as(usize, doc.root_element) < styles.len)
            styles[@as(usize, doc.root_element)].font_size_px
        else
            16.0;
        const pad_l = style.padding_left.resolvePx(r.width, style.font_size_px, root_fs_mc, vw, vh);
        const pad_r = style.padding_right.resolvePx(r.width, style.font_size_px, root_fs_mc, vw, vh);
        const pad_t = style.padding_top.resolvePx(r.width, style.font_size_px, root_fs_mc, vw, vh);
        const pad_b = style.padding_bottom.resolvePx(r.width, style.font_size_px, root_fs_mc, vw, vh);
        mc_cx = r.x + style.border_left_width + pad_l;
        mc_cy = r.y + style.border_top_width + pad_t;
        mc_cw = @max(0.0, r.width - style.border_left_width - style.border_right_width - pad_l - pad_r);
        mc_ch = @max(0.0, r.height - style.border_top_width - style.border_bottom_width - pad_t - pad_b);
        mc_is_vert = style.writing_mode.isVertical();
        mc_is_vrl = style.writing_mode == .VerticalRl;
        const mc_n = @as(f32, @floatFromInt(style.column_count));
        const mc_gap: f32 = if (style.column_gap_is_normal)
            style.font_size_px
        else if (std.math.isFinite(style.column_gap) && style.column_gap > 0.0)
            style.column_gap
        else
            0.0;
        mc_col_inline = if (mc_is_vert)
            @max(0.0, (mc_ch - (mc_n - 1.0) * mc_gap) / mc_n)
        else
            @max(0.0, (mc_cw - (mc_n - 1.0) * mc_gap) / mc_n);
        mc_col_block = if (mc_is_vert) mc_cw else mc_ch;
        mc_col_stride = @round((mc_col_inline + mc_gap) * 64.0) / 64.0;
        comptime if (BuildProfile.ENABLE_PDF_PRINT) {
            if (opts.print_page_height > 1.0 && !mc_is_vert) {
                mc_is_paged = true;
                mc_page_h = opts.print_page_height;
                const mc_world_cy = rects[@as(usize, node_id)].y + style.border_top_width + pad_t;
                const first_page_off = if (mc_world_cy > 0.001) @mod(mc_world_cy, mc_page_h) else 0.0;
                mc_first_row_cap = if (first_page_off > 0.001 && first_page_off < mc_page_h - 0.001) (mc_page_h - first_page_off) else mc_page_h;
            }
        }
    }

    // Defect C (position-absolute-in-inline-007a..012):
    // When painting an inline position: relative/sticky element inside a multicol container,
    // its text leaves are already placed in physical column coordinates by layout, while its
    // position: absolute descendants are positioned in stitched single-column flow coordinates
    // starting at the multicol content-box origin. Slice those abs descendants across column
    // fragmentainers here instead of double-translating the inline subtree itself.
    let has_abs_mc = false;
    let abs_mc_cx: f32 = 0.0;
    let abs_mc_cy: f32 = 0.0;
    let abs_mc_cw: f32 = 0.0;
    let abs_mc_ch: f32 = 0.0;
    let abs_mc_col_inline: f32 = 0.0;
    let abs_mc_col_block: f32 = 0.0;
    let abs_mc_col_stride: f32 = 0.0;
    let abs_mc_is_vert: bool = false;
    let abs_mc_is_vrl: bool = false;
    if (!is_multicol_parent
        && node.node_type == NodeType.Element
        && (style.position == CssPosition.Relative || style.position == CssPosition.Sticky)
        && !style.display.is_keyword
        && style.display.pair.outside == .Inline
        && style.display.pair.inside == .Flow)
    {
        let anc_id: NodeId = node.parent;
        let anc_guard: u32 = 0;
        while (anc_id != NULL_NODE && anc_guard < 32) : (anc_guard += 1) {
            if (@as(usize, anc_id) >= doc.nodes.items.len || @as(usize, anc_id) >= styles.len || @as(usize, anc_id) >= rects.len) break;
            const anc_node = &doc.nodes.items[@as(usize, anc_id)];
            const anc_st = &styles[@as(usize, anc_id)];
            if (anc_node.node_type == NodeType.Element
                && anc_st.column_count >= 2
                && ((!anc_st.display.is_keyword && anc_st.display.pair.outside == .Block && anc_st.display.pair.inside == .Flow) || anc_st.display.isFlowRoot() || anc_st.display.isInlineBlock()))
            {
                const mc_r = rects[@as(usize, anc_id)];
                const root_fs_amc: f32 = if (doc.root_element != NULL_NODE && @as(usize, doc.root_element) < styles.len)
                    styles[@as(usize, doc.root_element)].font_size_px
                else
                    16.0;
                const ap_l = anc_st.padding_left.resolvePx(mc_r.width, anc_st.font_size_px, root_fs_amc, vw, vh);
                const ap_r = anc_st.padding_right.resolvePx(mc_r.width, anc_st.font_size_px, root_fs_amc, vw, vh);
                const ap_t = anc_st.padding_top.resolvePx(mc_r.width, anc_st.font_size_px, root_fs_amc, vw, vh);
                const ap_b = anc_st.padding_bottom.resolvePx(mc_r.width, anc_st.font_size_px, root_fs_amc, vw, vh);
                abs_mc_cx = (mc_r.x - child_abs_scroll_dx) + anc_st.border_left_width + ap_l;
                abs_mc_cy = (mc_r.y - child_abs_scroll_dy) + anc_st.border_top_width + ap_t;
                abs_mc_cw = @max(0.0, mc_r.width - anc_st.border_left_width - anc_st.border_right_width - ap_l - ap_r);
                abs_mc_ch = @max(0.0, mc_r.height - anc_st.border_top_width - anc_st.border_bottom_width - ap_t - ap_b);
                abs_mc_is_vert = anc_st.writing_mode.isVertical();
                abs_mc_is_vrl = anc_st.writing_mode == .VerticalRl;
                const amc_n = @as(f32, @floatFromInt(anc_st.column_count));
                const amc_gap: f32 = if (anc_st.column_gap_is_normal)
                    anc_st.font_size_px
                else if (std.math.isFinite(anc_st.column_gap) && anc_st.column_gap > 0.0)
                    anc_st.column_gap
                else
                    0.0;
                abs_mc_col_inline = if (abs_mc_is_vert)
                    @max(0.0, (abs_mc_ch - (amc_n - 1.0) * amc_gap) / amc_n)
                else
                    @max(0.0, (abs_mc_cw - (amc_n - 1.0) * amc_gap) / amc_n);
                abs_mc_col_block = if (abs_mc_is_vert) abs_mc_cw else abs_mc_ch;
                abs_mc_col_stride = @round((abs_mc_col_inline + amc_gap) * 64.0) / 64.0;
                has_abs_mc = (abs_mc_col_block > 0.0 && abs_mc_col_inline > 0.0);
                break;
            }
            const anc_inline_or_contents = anc_st.display.isContents()
                || (!anc_st.display.is_keyword && anc_st.display.pair.outside == .Inline && anc_st.display.pair.inside == .Flow);
            if (!anc_inline_or_contents || anc_st.position != CssPosition.Static) break;
            anc_id = anc_node.parent;
        }
    }

    // Layers 3-5: normal-flow children in DOM/order; defer positioned & z-indexed descendants
    // to the enclosing stacking context per CSS 2.1 Appendix E.
    for (child of ordered_children.items) {
        let is_pos = false;
        let participates_z = false;
        let child_z: i32 = 0;
        let child_is_sc = false;
        if (@as(usize, child) < styles.len && @as(usize, child) < doc.nodes.items.len && doc.nodes.items[@as(usize, child)].node_type == NodeType.Element) {
            const cst = &styles[@as(usize, child)];
            is_pos = cst.position != CssPosition.Static;
            participates_z = cst.has_z_index && (is_pos || is_flex_or_grid_parent);
            child_z = cst.z_index;
            child_is_sc = establishesPaintStackingContext(cst, is_flex_or_grid_parent, false);
        }
        if (participates_z && child_z < 0) {
            if (!active_neg_painted) {
                paintNodeRecursive(canvas, doc, styles, rects, child, vw, vh, opts, child_clip, child_abs_clip, child_scroll_dx, child_scroll_dy, child_abs_scroll_dx, child_abs_scroll_dy, eff_op, child_skip_inline, skip_bg_node_id, true, null, null, false);
            }
        } else if (participates_z && child_z > 0) {
            const p_item = DeferredPaintItem {
                node_id: child,
                z_index: child_z,
                clip: child_clip,
                abs_clip: child_abs_clip,
                scroll_dx: child_scroll_dx,
                scroll_dy: child_scroll_dy,
                abs_scroll_dx: child_abs_scroll_dx,
                abs_scroll_dy: child_abs_scroll_dy,
                group_opacity: eff_op,
                skip_inline_text: child_skip_inline,
                skip_bg_node_id: skip_bg_node_id,
                parent_is_flex_or_grid: is_flex_or_grid_parent,
                round_clip: defer_rc,
            };
            if (sp_m := sc_pos) {
                sp_m.push(p_item) catch {};
            } else {
                local_pos.push(p_item) catch {};
            }
        } else if (is_pos || participates_z) {
            let deferred_mc_slices = false;
            const child_is_inline_flow: bool = @as(usize, child) < styles.len
                && !styles[@as(usize, child)].display.is_keyword
                && styles[@as(usize, child)].display.pair.outside == .Inline
                && styles[@as(usize, child)].display.pair.inside == .Flow;
            if (is_multicol_parent
                && !participates_z
                && !child_is_sc
                && !child_is_inline_flow
                && mc_col_block > 0.0
                && mc_col_inline > 0.0
                && @as(usize, child) < rects.len
                && @as(usize, child) < styles.len
                && (styles[@as(usize, child)].position == CssPosition.Relative || styles[@as(usize, child)].position == CssPosition.Sticky))
            {
                const cr_raw = rects[@as(usize, child)];
                const cr_x = cr_raw.x - child_scroll_dx;
                const cr_y = cr_raw.y - child_scroll_dy;
                const c_block = if (mc_is_vert) cr_raw.width else cr_raw.height;
                if (mc_is_paged) {
                    const rel_y = cr_y - mc_cy;
                    let cur_row_top: f32 = mc_cy;
                    let cur_row_cap: f32 = mc_first_row_cap;
                    if (rel_y >= mc_first_row_cap - 0.5) {
                        const extra_rows = @floor((rel_y - mc_first_row_cap + 0.5) / mc_page_h);
                        cur_row_top = mc_cy + mc_first_row_cap + extra_rows * mc_page_h;
                        cur_row_cap = mc_page_h;
                    }
                    const rem_mc_h = @max(0.0, (mc_cy + mc_ch) - cur_row_top);
                    let cur_row_h: f32 = if (rem_mc_h > 0.001) @min(cur_row_cap, rem_mc_h) else cur_row_cap;
                    const p_start_pos = cr_y - cur_row_top;
                    if (c_block > 0.0 && cur_row_h > 0.001 && p_start_pos >= -0.5 && p_start_pos + c_block > cur_row_h + 0.5) {
                        const start_col_idx: u32 = if (mc_col_stride > 0.0)
                            @as(u32, @intFromFloat(@max(0.0, @floor((cr_x - mc_cx + 0.5) / mc_col_stride))))
                        else
                            0;
                        const eff_start_pos: f32 = @max(0.0, p_start_pos);
                        let cur_col_idx: u32 = start_col_idx;
                        let consumed: f32 = 0.0;
                        let s_idx: u32 = 0;
                        while (consumed < c_block - 0.01 && s_idx < 64) : (s_idx += 1) {
                            const slice_cap = if (s_idx == 0) @max(0.0, cur_row_h - eff_start_pos) else cur_row_h;
                            const slice_len = @min(c_block - consumed, slice_cap);
                            if (slice_len <= 0.001) {
                                if (s_idx == 0) {
                                    if (cur_col_idx + 1 < style.column_count) {
                                        cur_col_idx += 1;
                                    } else {
                                        cur_col_idx = 0;
                                        cur_row_top += cur_row_h;
                                        const rem_next = @max(0.0, (mc_cy + mc_ch) - cur_row_top);
                                        cur_row_h = if (rem_next > 0.001) @min(mc_page_h, rem_next) else mc_page_h;
                                    }
                                    continue;
                                } else break;
                            }
                            const col_rect = Rect{
                                x: mc_cx + @as(f32, @floatFromInt(cur_col_idx)) * mc_col_stride,
                                y: cur_row_top,
                                width: mc_col_inline,
                                height: cur_row_h,
                                visible: true,
                            };
                            const col_clip_raw = ClipRect.fromRect(col_rect);
                            let slice_clip: ClipRect? = col_clip_raw;
                            if (cc := child_clip) {
                                slice_clip = cc.intersect(col_clip_raw);
                            }
                            const tx: f32 = if (s_idx == 0)
                                0.0
                            else
                                (@as(f32, @floatFromInt(cur_col_idx)) - @as(f32, @floatFromInt(start_col_idx))) * mc_col_stride;
                            const ty: f32 = if (s_idx == 0)
                                0.0
                            else
                                cur_row_top - (cr_y + consumed);
                            const a_item = DeferredPaintItem {
                                node_id: child,
                                z_index: child_z,
                                clip: slice_clip,
                                abs_clip: child_abs_clip,
                                scroll_dx: child_scroll_dx - tx,
                                scroll_dy: child_scroll_dy - ty,
                                abs_scroll_dx: child_abs_scroll_dx,
                                abs_scroll_dy: child_abs_scroll_dy,
                                group_opacity: eff_op,
                                skip_inline_text: child_skip_inline,
                                skip_bg_node_id: skip_bg_node_id,
                                parent_is_flex_or_grid: is_flex_or_grid_parent,
                                round_clip: defer_rc,
                            };
                            if (sa_m := sc_auto) {
                                sa_m.push(a_item) catch {};
                            } else {
                                local_auto.push(a_item) catch {};
                            }
                            consumed += slice_len;
                            if (consumed < c_block - 0.01) {
                                if (cur_col_idx + 1 < style.column_count) {
                                    cur_col_idx += 1;
                                } else {
                                    cur_col_idx = 0;
                                    cur_row_top += cur_row_h;
                                    const rem_next = @max(0.0, (mc_cy + mc_ch) - cur_row_top);
                                    cur_row_h = if (rem_next > 0.001) @min(mc_page_h, rem_next) else mc_page_h;
                                }
                            }
                        }
                        deferred_mc_slices = true;
                    }
                } else {
                const start_pos = if (mc_is_vert) (
                    if (mc_is_vrl) ((mc_cx + mc_cw) - (cr_x + cr_raw.width)) else (cr_x - mc_cx)
                ) else (cr_y - mc_cy);
                if (c_block > 0.0 && start_pos >= -0.5 && start_pos + c_block > mc_col_block + 0.5) {
                    const start_col_f: f32 = if (mc_col_stride > 0.0) (
                        if (mc_is_vert)
                            @floor((cr_y - mc_cy + 0.5) / mc_col_stride)
                        else
                            @floor((cr_x - mc_cx + 0.5) / mc_col_stride)
                    ) else 0.0;
                    const eff_start_pos: f32 = @max(0.0, start_pos);
                    let consumed: f32 = 0.0;
                    let s_idx: u32 = 0;
                    while (consumed < c_block - 0.01 && s_idx < 64) : (s_idx += 1) {
                        const s_f = @as(f32, @floatFromInt(s_idx));
                        const cur_col_f = start_col_f + s_f;
                        const slice_cap = if (s_idx == 0) @max(0.0, mc_col_block - eff_start_pos) else mc_col_block;
                        const slice_len = @min(c_block - consumed, slice_cap);
                        if (slice_len <= 0.001) {
                            if (s_idx == 0) continue else break;
                        }
                        const col_rect = if (mc_is_vert) Rect{
                            x: mc_cx,
                            y: mc_cy + cur_col_f * mc_col_stride,
                            width: mc_col_block,
                            height: mc_col_inline,
                            visible: true,
                        } else Rect{
                            x: mc_cx + cur_col_f * mc_col_stride,
                            y: mc_cy,
                            width: mc_col_inline,
                            height: mc_col_block,
                            visible: true,
                        };
                        const col_clip_raw = ClipRect.fromRect(col_rect);
                        let slice_clip: ClipRect? = col_clip_raw;
                        if (cc := child_clip) {
                            slice_clip = cc.intersect(col_clip_raw);
                        }
                        const tx: f32 = if (s_idx == 0) 0.0 else if (mc_is_vert) (
                            if (mc_is_vrl) (eff_start_pos + consumed) else -(eff_start_pos + consumed)
                        ) else (s_f * mc_col_stride);
                        const ty: f32 = if (s_idx == 0) 0.0 else if (mc_is_vert) (s_f * mc_col_stride) else -(eff_start_pos + consumed);
                        const a_item = DeferredPaintItem {
                            node_id: child,
                            z_index: child_z,
                            clip: slice_clip,
                            abs_clip: child_abs_clip,
                            scroll_dx: child_scroll_dx - tx,
                            scroll_dy: child_scroll_dy - ty,
                            abs_scroll_dx: child_abs_scroll_dx,
                            abs_scroll_dy: child_abs_scroll_dy,
                            group_opacity: eff_op,
                            skip_inline_text: child_skip_inline,
                            skip_bg_node_id: skip_bg_node_id,
                            parent_is_flex_or_grid: is_flex_or_grid_parent,
                            round_clip: defer_rc,
                        };
                        if (sa_m := sc_auto) {
                            sa_m.push(a_item) catch {};
                        } else {
                            local_auto.push(a_item) catch {};
                        }
                        consumed += slice_len;
                    }
                    deferred_mc_slices = true;
                }
                }
            } else if (has_abs_mc
                && !participates_z
                && !child_is_sc
                && @as(usize, child) < rects.len
                && @as(usize, child) < styles.len
                && styles[@as(usize, child)].position == CssPosition.Absolute)
            {
                const cr_raw = rects[@as(usize, child)];
                const cr_x = cr_raw.x - child_abs_scroll_dx;
                const cr_y = cr_raw.y - child_abs_scroll_dy;
                const c_block = if (abs_mc_is_vert) cr_raw.width else cr_raw.height;
                const start_pos = if (abs_mc_is_vert) (
                    if (abs_mc_is_vrl) ((abs_mc_cx + abs_mc_cw) - (cr_x + cr_raw.width)) else (cr_x - abs_mc_cx)
                ) else (cr_y - abs_mc_cy);
                if (c_block > 0.0 && start_pos >= -0.5 && start_pos + c_block > abs_mc_col_block + 0.5) {
                    const eff_start_pos: f32 = @max(0.0, start_pos);
                    const start_col_f: f32 = @floor(eff_start_pos / abs_mc_col_block);
                    const pos_in_col: f32 = eff_start_pos - start_col_f * abs_mc_col_block;
                    let consumed: f32 = 0.0;
                    let s_idx: u32 = 0;
                    while (consumed < c_block - 0.01 && s_idx < 64) : (s_idx += 1) {
                        const s_f = @as(f32, @floatFromInt(s_idx));
                        const cur_col_f = start_col_f + s_f;
                        const slice_cap = if (s_idx == 0) @max(0.0, abs_mc_col_block - pos_in_col) else abs_mc_col_block;
                        const slice_len = @min(c_block - consumed, slice_cap);
                        if (slice_len <= 0.001) {
                            if (s_idx == 0) continue else break;
                        }
                        const col_rect = if (abs_mc_is_vert) Rect{
                            x: abs_mc_cx,
                            y: abs_mc_cy + cur_col_f * abs_mc_col_stride,
                            width: abs_mc_col_block,
                            height: abs_mc_col_inline,
                            visible: true,
                        } else Rect{
                            x: abs_mc_cx + cur_col_f * abs_mc_col_stride,
                            y: abs_mc_cy,
                            width: abs_mc_col_inline,
                            height: abs_mc_col_block,
                            visible: true,
                        };
                        const col_clip_raw = ClipRect.fromRect(col_rect);
                        let slice_clip: ClipRect? = col_clip_raw;
                        if (cc := child_clip) {
                            slice_clip = cc.intersect(col_clip_raw);
                        }
                        let slice_abs_clip: ClipRect? = col_clip_raw;
                        if (ac := child_abs_clip) {
                            slice_abs_clip = ac.intersect(col_clip_raw);
                        }
                        const tx: f32 = if (abs_mc_is_vert) (
                            if (abs_mc_is_vrl) (cur_col_f * abs_mc_col_block) else -(cur_col_f * abs_mc_col_block)
                        ) else (cur_col_f * abs_mc_col_stride);
                        const ty: f32 = if (abs_mc_is_vert) (cur_col_f * abs_mc_col_stride) else -(cur_col_f * abs_mc_col_block);
                        const a_item2 = DeferredPaintItem {
                            node_id: child,
                            z_index: child_z,
                            clip: slice_clip,
                            abs_clip: slice_abs_clip,
                            scroll_dx: child_scroll_dx - tx,
                            scroll_dy: child_scroll_dy - ty,
                            abs_scroll_dx: child_abs_scroll_dx - tx,
                            abs_scroll_dy: child_abs_scroll_dy - ty,
                            group_opacity: eff_op,
                            skip_inline_text: child_skip_inline,
                            skip_bg_node_id: skip_bg_node_id,
                            parent_is_flex_or_grid: is_flex_or_grid_parent,
                            round_clip: defer_rc,
                        };
                        if (sa_m2 := sc_auto) {
                            sa_m2.push(a_item2) catch {};
                        } else {
                            local_auto.push(a_item2) catch {};
                        }
                        consumed += slice_len;
                    }
                    deferred_mc_slices = true;
                }
            }
            if (!deferred_mc_slices) {
                const a_item3 = DeferredPaintItem {
                    node_id: child,
                    z_index: child_z,
                    clip: child_clip,
                    abs_clip: child_abs_clip,
                    scroll_dx: child_scroll_dx,
                    scroll_dy: child_scroll_dy,
                    abs_scroll_dx: child_abs_scroll_dx,
                    abs_scroll_dy: child_abs_scroll_dy,
                    group_opacity: eff_op,
                    skip_inline_text: child_skip_inline,
                    skip_bg_node_id: skip_bg_node_id,
                    parent_is_flex_or_grid: is_flex_or_grid_parent,
                    round_clip: defer_rc,
                };
                if (sa_m3 := sc_auto) {
                    sa_m3.push(a_item3) catch {};
                } else {
                    local_auto.push(a_item3) catch {};
                }
            }
        } else if (child_is_sc) {
            paintNodeRecursive(canvas, doc, styles, rects, child, vw, vh, opts, child_clip, child_abs_clip, child_scroll_dx, child_scroll_dy, child_abs_scroll_dx, child_abs_scroll_dy, eff_op, child_skip_inline, skip_bg_node_id, true, null, null, false);
        } else {
            let painted_mc_slices = false;
            if (is_multicol_parent && mc_col_block > 0.0 && mc_col_inline > 0.0 && @as(usize, child) < rects.len) {
                const cr_raw = rects[@as(usize, child)];
                const cr_x = cr_raw.x - child_scroll_dx;
                const cr_y = cr_raw.y - child_scroll_dy;
                const c_block = if (mc_is_vert) cr_raw.width else cr_raw.height;
                if (mc_is_paged) {
                    const rel_y = cr_y - mc_cy;
                    let cur_row_top: f32 = mc_cy;
                    let cur_row_cap: f32 = mc_first_row_cap;
                    if (rel_y >= mc_first_row_cap - 0.5) {
                        const extra_rows = @floor((rel_y - mc_first_row_cap + 0.5) / mc_page_h);
                        cur_row_top = mc_cy + mc_first_row_cap + extra_rows * mc_page_h;
                        cur_row_cap = mc_page_h;
                    }
                    const rem_mc_h = @max(0.0, (mc_cy + mc_ch) - cur_row_top);
                    let cur_row_h: f32 = if (rem_mc_h > 0.001) @min(cur_row_cap, rem_mc_h) else cur_row_cap;
                    const p_start_pos = cr_y - cur_row_top;
                    if (c_block > 0.0 && cur_row_h > 0.001 && p_start_pos >= -0.5 && p_start_pos + c_block > cur_row_h + 0.5) {
                        const start_col_idx: u32 = if (mc_col_stride > 0.0)
                            @as(u32, @intFromFloat(@max(0.0, @floor((cr_x - mc_cx + 0.5) / mc_col_stride))))
                        else
                            0;
                        const eff_start_pos: f32 = @max(0.0, p_start_pos);
                        let cur_col_idx: u32 = start_col_idx;
                        let consumed: f32 = 0.0;
                        let s_idx: u32 = 0;
                        while (consumed < c_block - 0.01 && s_idx < 64) : (s_idx += 1) {
                            const slice_cap = if (s_idx == 0) @max(0.0, cur_row_h - eff_start_pos) else cur_row_h;
                            const slice_len = @min(c_block - consumed, slice_cap);
                            if (slice_len <= 0.001) {
                                if (s_idx == 0) {
                                    if (cur_col_idx + 1 < style.column_count) {
                                        cur_col_idx += 1;
                                    } else {
                                        cur_col_idx = 0;
                                        cur_row_top += cur_row_h;
                                        const rem_next = @max(0.0, (mc_cy + mc_ch) - cur_row_top);
                                        cur_row_h = if (rem_next > 0.001) @min(mc_page_h, rem_next) else mc_page_h;
                                    }
                                    continue;
                                } else break;
                            }
                            const col_rect = Rect{
                                x: mc_cx + @as(f32, @floatFromInt(cur_col_idx)) * mc_col_stride,
                                y: cur_row_top,
                                width: mc_col_inline,
                                height: cur_row_h,
                                visible: true,
                            };
                            const col_clip_raw = ClipRect.fromRect(col_rect);
                            let slice_clip: ClipRect? = col_clip_raw;
                            if (cc := child_clip) {
                                slice_clip = cc.intersect(col_clip_raw);
                            }
                            const tx: f32 = if (s_idx == 0)
                                0.0
                            else
                                (@as(f32, @floatFromInt(cur_col_idx)) - @as(f32, @floatFromInt(start_col_idx))) * mc_col_stride;
                            const ty: f32 = if (s_idx == 0)
                                0.0
                            else
                                cur_row_top - (cr_y + consumed);
                            paintNodeRecursive(
                                canvas,
                                doc,
                                styles,
                                rects,
                                child,
                                vw,
                                vh,
                                opts,
                                slice_clip,
                                child_abs_clip,
                                child_scroll_dx - tx,
                                child_scroll_dy - ty,
                                child_abs_scroll_dx,
                                child_abs_scroll_dy,
                                eff_op,
                                child_skip_inline,
                                skip_bg_node_id,
                                false,
                                if (sc_auto != null) sc_auto.? else &local_auto,
                                if (sc_pos != null) sc_pos.? else &local_pos,
                                active_neg_painted,
                            );
                            consumed += slice_len;
                            if (consumed < c_block - 0.01) {
                                if (cur_col_idx + 1 < style.column_count) {
                                    cur_col_idx += 1;
                                } else {
                                    cur_col_idx = 0;
                                    cur_row_top += cur_row_h;
                                    const rem_next = @max(0.0, (mc_cy + mc_ch) - cur_row_top);
                                    cur_row_h = if (rem_next > 0.001) @min(mc_page_h, rem_next) else mc_page_h;
                                }
                            }
                        }
                        painted_mc_slices = true;
                    }
                } else {
                const start_pos = if (mc_is_vert) (
                    if (mc_is_vrl) ((mc_cx + mc_cw) - (cr_x + cr_raw.width)) else (cr_x - mc_cx)
                ) else (cr_y - mc_cy);
                if (c_block > 0.0 && start_pos >= -0.5 && start_pos + c_block > mc_col_block + 0.5) {
                    const start_col_f: f32 = if (mc_col_stride > 0.0) (
                        if (mc_is_vert)
                            @floor((cr_y - mc_cy + 0.5) / mc_col_stride)
                        else
                            @floor((cr_x - mc_cx + 0.5) / mc_col_stride)
                    ) else 0.0;
                    const eff_start_pos: f32 = @max(0.0, start_pos);
                    let grid_breaks: [64]f32 = [0.0; 64];
                    let grid_break_cnt: usize = 0;
                    if (@as(usize, child) < styles.len && @as(usize, child) < doc.nodes.items.len) {
                        const c_st = &styles[@as(usize, child)];
                        if (!c_st.display.is_keyword && c_st.display.pair.inside == .Grid) {
                            let band_s: [64]f32 = [0.0; 64];
                            let band_e: [64]f32 = [0.0; 64];
                            let band_cnt: usize = 0;
                            let gc_id = doc.nodes.items[@as(usize, child)].first_child;
                            let gc_guard: u32 = 0;
                            while (gc_id != NULL_NODE && @as(usize, gc_id) < doc.nodes.items.len && gc_guard < 4096) : (gc_guard += 1) {
                                const gc_node = doc.nodes.items[@as(usize, gc_id)];
                                if (gc_node.node_type == NodeType.Element && @as(usize, gc_id) < rects.len) {
                                    let gc_oof = false;
                                    if (@as(usize, gc_id) < styles.len) {
                                        const gc_pos = styles[@as(usize, gc_id)].position;
                                        gc_oof = (gc_pos == CssPosition.Absolute || gc_pos == CssPosition.Fixed);
                                    }
                                    if (!gc_oof) {
                                        const gr = rects[@as(usize, gc_id)];
                                        const gb = if (mc_is_vert) gr.width else gr.height;
                                        if (gb > 0.0 && band_cnt < 64) {
                                            const rel_s_raw = if (mc_is_vert) (
                                                if (mc_is_vrl) ((cr_raw.x + cr_raw.width) - (gr.x + gr.width)) else (gr.x - cr_raw.x)
                                            ) else (gr.y - cr_raw.y);
                                            const rel_s = @max(0.0, rel_s_raw);
                                            const rel_e = @min(c_block, rel_s_raw + gb);
                                            if (rel_e > rel_s + 0.001) {
                                                let ins = band_cnt;
                                                while (ins > 0 && band_s[ins - 1] > rel_s) : (ins -= 1) {
                                                    band_s[ins] = band_s[ins - 1];
                                                    band_e[ins] = band_e[ins - 1];
                                                }
                                                band_s[ins] = rel_s;
                                                band_e[ins] = rel_e;
                                                band_cnt += 1;
                                            }
                                        }
                                    }
                                }
                                if (gc_node.next_sibling == gc_id) break;
                                gc_id = gc_node.next_sibling;
                            }
                            if (band_cnt > 0) {
                                let cur_e = band_e[0];
                                let bi_m: usize = 1;
                                while (bi_m < band_cnt) : (bi_m += 1) {
                                    if (band_s[bi_m] < cur_e - 0.5) {
                                        cur_e = @max(cur_e, band_e[bi_m]);
                                    } else {
                                        if (band_s[bi_m] > 0.5 && band_s[bi_m] < c_block - 0.5 && grid_break_cnt < 63) {
                                            grid_breaks[grid_break_cnt] = band_s[bi_m];
                                            grid_break_cnt += 1;
                                        }
                                        cur_e = band_e[bi_m];
                                    }
                                }
                                if (grid_break_cnt < 64) {
                                    grid_breaks[grid_break_cnt] = c_block;
                                    grid_break_cnt += 1;
                                }
                            }
                        }
                    }
                    let consumed: f32 = 0.0;
                    let s_idx: u32 = 0;
                    while (consumed < c_block - 0.01 && s_idx < 64) : (s_idx += 1) {
                        const s_f = @as(f32, @floatFromInt(s_idx));
                        const cur_col_f = start_col_f + s_f;
                        const slice_cap = if (s_idx == 0) @max(0.0, mc_col_block - eff_start_pos) else mc_col_block;
                        let slice_len = @min(c_block - consumed, slice_cap);
                        if (grid_break_cnt > 0) {
                            let best_bp: f32 = 0.0;
                            let bki: usize = 0;
                            while (bki < grid_break_cnt) : (bki += 1) {
                                const bp = grid_breaks[bki];
                                if (bp > consumed + 0.5 && bp - consumed <= slice_cap + 0.5) {
                                    best_bp = bp;
                                }
                            }
                            if (best_bp > consumed + 0.5) {
                                slice_len = best_bp - consumed;
                            }
                        }
                        if (slice_len <= 0.001) {
                            if (s_idx == 0) continue else break;
                        }
                        const slice_block_end = if (grid_break_cnt > 0)
                            @min(mc_col_block, (if (s_idx == 0) eff_start_pos else 0.0) + slice_len)
                        else
                            mc_col_block;
                        const col_rect = if (mc_is_vert) Rect{
                            x: if (mc_is_vrl) (mc_cx + mc_col_block - slice_block_end) else mc_cx,
                            y: mc_cy + cur_col_f * mc_col_stride,
                            width: slice_block_end,
                            height: mc_col_inline,
                            visible: true,
                        } else Rect{
                            x: mc_cx + cur_col_f * mc_col_stride,
                            y: mc_cy,
                            width: mc_col_inline,
                            height: slice_block_end,
                            visible: true,
                        };
                        const col_clip_raw = ClipRect.fromRect(col_rect);
                        let slice_clip: ClipRect? = col_clip_raw;
                        if (cc := child_clip) {
                            slice_clip = cc.intersect(col_clip_raw);
                        }
                        const tx: f32 = if (s_idx == 0) 0.0 else if (mc_is_vert) (
                            if (mc_is_vrl) (eff_start_pos + consumed) else -(eff_start_pos + consumed)
                        ) else (s_f * mc_col_stride);
                        const ty: f32 = if (s_idx == 0) 0.0 else if (mc_is_vert) (s_f * mc_col_stride) else -(eff_start_pos + consumed);
                        paintNodeRecursive(
                            canvas,
                            doc,
                            styles,
                            rects,
                            child,
                            vw,
                            vh,
                            opts,
                            slice_clip,
                            child_abs_clip,
                            child_scroll_dx - tx,
                            child_scroll_dy - ty,
                            child_abs_scroll_dx,
                            child_abs_scroll_dy,
                            eff_op,
                            child_skip_inline,
                            skip_bg_node_id,
                            false,
                            if (sc_auto != null) sc_auto.? else &local_auto,
                            if (sc_pos != null) sc_pos.? else &local_pos,
                            active_neg_painted,
                        );
                        consumed += slice_len;
                    }
                    painted_mc_slices = true;
                }
                }
            }
            if (!painted_mc_slices) {
                paintNodeRecursive(canvas, doc, styles, rects, child, vw, vh, opts, child_clip, child_abs_clip, child_scroll_dx, child_scroll_dy, child_abs_scroll_dx, child_abs_scroll_dy, eff_op, child_skip_inline, skip_bg_node_id, false, if (sc_auto != null) sc_auto.? else &local_auto, if (sc_pos != null) sc_pos.? else &local_pos, active_neg_painted);
            }
        }
    }
    if (node.shadow_root != NULL_NODE && @as(usize, node.shadow_root) < doc.nodes.items.len) {
        paintNodeRecursive(canvas, doc, styles, rects, node.shadow_root, vw, vh, opts, child_clip, child_abs_clip, child_scroll_dx, child_scroll_dy, child_abs_scroll_dx, child_abs_scroll_dy, eff_op, child_skip_inline, skip_bg_node_id, false, if (sc_auto != null) sc_auto.? else &local_auto, if (sc_pos != null) sc_pos.? else &local_pos, active_neg_painted);
    }

    // Layer 6: positioned descendants with z-index: auto/0 (and flex/grid items with z-index: 0) in tree order.
    if (owns_auto_layer && local_auto.items.len > 0) {
        for (item of local_auto.items) {
            let pushed_irc = false;
            if (irc := item.round_clip) {
                canvas.pushClipShape(irc);
                pushed_irc = true;
            }
            const item_is_sc = (@as(usize, item.node_id) < styles.len)
                && (@as(usize, item.node_id) < doc.nodes.items.len)
                && doc.nodes.items[@as(usize, item.node_id)].node_type == NodeType.Element
                && establishesPaintStackingContext(&styles[@as(usize, item.node_id)], item.parent_is_flex_or_grid, false);
            if (item_is_sc) {
                paintNodeRecursive(canvas, doc, styles, rects, item.node_id, vw, vh, opts, item.clip, item.abs_clip, item.scroll_dx, item.scroll_dy, item.abs_scroll_dx, item.abs_scroll_dy, item.group_opacity, item.skip_inline_text, item.skip_bg_node_id, true, null, null, false);
            } else {
                paintNodeRecursive(canvas, doc, styles, rects, item.node_id, vw, vh, opts, item.clip, item.abs_clip, item.scroll_dx, item.scroll_dy, item.abs_scroll_dx, item.abs_scroll_dy, item.group_opacity, item.skip_inline_text, item.skip_bg_node_id, false, null, if (sc_pos != null) sc_pos.? else &local_pos, true);
            }
            if (pushed_irc) {
                canvas.popClipShape();
            }
        }
    }

    // Layer 7: positive z-index child stacking contexts within this stacking context.
    if (owns_sc && local_pos.items.len > 0) {
        sortDeferredByZ(local_pos.items);
        for (item of local_pos.items) {
            let pushed_irc = false;
            if (irc := item.round_clip) {
                canvas.pushClipShape(irc);
                pushed_irc = true;
            }
            paintNodeRecursive(canvas, doc, styles, rects, item.node_id, vw, vh, opts, item.clip, item.abs_clip, item.scroll_dx, item.scroll_dy, item.abs_scroll_dx, item.abs_scroll_dy, item.group_opacity, item.skip_inline_text, item.skip_bg_node_id, true, null, null, false);
            if (pushed_irc) {
                canvas.popClipShape();
            }
        }
    }
}


fn cropCanvas(allocator: std.mem.Allocator, canvas: *const Canvas, opts: ScreenshotOptions): Canvas! {
    const cw = opts.clip_w;
    const ch = opts.clip_h;
    let cropped = Canvas.init(allocator, cw, ch, opts.clear_color)?;
    let dy: u32 = 0;
    while (dy < ch) : (dy += 1) {
        const sy = opts.clip_y + @as(i32, @intCast(dy));
        if (sy < 0 || sy >= @as(i32, @intCast(canvas.height))) continue;
        let dx: u32 = 0;
        while (dx < cw) : (dx += 1) {
            const sx = opts.clip_x + @as(i32, @intCast(dx));
            if (sx < 0 || sx >= @as(i32, @intCast(canvas.width))) continue;
            const s_idx = (@as(usize, @intCast(sy)) * @as(usize, canvas.width) + @as(usize, @intCast(sx))) * 4;
            const d_idx = (@as(usize, dy) * @as(usize, cw) + @as(usize, dx)) * 4;
            cropped.pixels[d_idx] = canvas.pixels[s_idx];
            cropped.pixels[d_idx + 1] = canvas.pixels[s_idx + 1];
            cropped.pixels[d_idx + 2] = canvas.pixels[s_idx + 2];
            cropped.pixels[d_idx + 3] = canvas.pixels[s_idx + 3];
        }
    }
    return cropped;
}

fn painterFindScrollOffset(opts: *const ScreenshotOptions, node_id: NodeId): [2]f32 {
    if (opts.scroll_offsets.len > 0) {
        let i: usize = 0;
        while (i < opts.scroll_offsets.len) : (i += 1) {
            if (opts.scroll_offsets[i].node_id == node_id) {
                const out: [2]f32 = [opts.scroll_offsets[i].scroll_left, opts.scroll_offsets[i].scroll_top];
                return out;
            }
        }
    }
    const zero: [2]f32 = [0.0, 0.0];
    return zero;
}


fn painterComputeScrollableContentSize(
    doc: *const Document,
    styles: []const ComputedStyle,
    base_rects: []const Rect,
    parent_id: NodeId,
    content_left: f32,
    content_top: f32,
    base_w: f32,
    base_h: f32,
    pad_r: f32,
    pad_b: f32,
): [2]f32 {
    let max_w = base_w;
    let max_h = base_h;
    const p_node = &doc.nodes.items[@as(usize, parent_id)];
    let c = p_node.first_child;
    while (c != NULL_NODE && @as(usize, c) < doc.nodes.items.len && @as(usize, c) < base_rects.len) {
        const cn = &doc.nodes.items[@as(usize, c)];
        let skip = false;
        let is_abs = false;
        if (cn.node_type == NodeType.Element && @as(usize, c) < styles.len) {
            const cst = &styles[@as(usize, c)];
            if (cst.display.isNone() || cst.position == CssPosition.Fixed) {
                skip = true;
            } else if (cst.position == CssPosition.Absolute) {
                is_abs = true;
            }
        }
        if (!skip) {
            const cr = base_rects[@as(usize, c)];
            if (cr.visible) {
                // CSS Positioned Layout 3 §3.3: When a sticky element's containing block is a
                // scroll container, the sticky-constraint rect is the scrollable overflow area
                // inset by the scroll container's padding. In-flow overflow includes trailing
                // padding (which cancels the inset), whereas abspos overflow does not.
                const cw = (cr.x + cr.width) - content_left - (if (is_abs) pad_r else 0.0);
                const ch = (cr.y + cr.height) - content_top - (if (is_abs) pad_b else 0.0);
                if (cw > max_w) max_w = cw;
                if (ch > max_h) max_h = ch;
            }
        }
        c = cn.next_sibling;
    }
    const out: [2]f32 = [max_w, max_h];
    return out;
}

fn painterApplyStickyWalk(
    doc: *const Document,
    styles: []const ComputedStyle,
    base_rects: []const Rect,
    adj_rects: *[]Rect,
    node_id: NodeId,
    vw: f32,
    vh: f32,
    opts: *const ScreenshotOptions,
    vsx: f32,
    vsy: f32,
    cum_scroll_x: f32,
    cum_scroll_y: f32,
    cum_sticky_x: f32,
    cum_sticky_y: f32,
    abs_scroll_x: f32,
    abs_scroll_y: f32,
    abs_sticky_x: f32,
    abs_sticky_y: f32,
    anc_ids: *[128]NodeId,
    anc_vp_x: *[128]f32,
    anc_vp_y: *[128]f32,
    anc_sl: *[128]f32,
    anc_st: *[128]f32,
    depth: usize,
) {
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len || @as(usize, node_id) >= base_rects.len) {
        return;
    }
    const nid_u = @as(usize, node_id);
    const node = &doc.nodes.items[nid_u];
    const base_r = base_rects[nid_u];

    if (node.node_type != NodeType.Element) {
        adj_rects[nid_u].x = base_r.x + cum_sticky_x;
        adj_rects[nid_u].y = base_r.y + cum_sticky_y;
        return;
    }
    if (nid_u >= styles.len) return;
    const style = &styles[nid_u];
    if (style.display.isNone()) return;

    const is_fixed = (style.position == CssPosition.Fixed);
    const is_abs = (style.position == CssPosition.Absolute);
    const eff_scroll_x: f32 = if (is_fixed) 0.0 else if (is_abs) abs_scroll_x else cum_scroll_x;
    const eff_scroll_y: f32 = if (is_fixed) 0.0 else if (is_abs) abs_scroll_y else cum_scroll_y;
    const eff_sticky_x: f32 = if (is_fixed) 0.0 else if (is_abs) abs_sticky_x else cum_sticky_x;
    const eff_sticky_y: f32 = if (is_fixed) 0.0 else if (is_abs) abs_sticky_y else cum_sticky_y;

    const base_x = base_r.x + eff_sticky_x - eff_scroll_x;
    const base_y = base_r.y + eff_sticky_y - eff_scroll_y;
    let sticky_dx: f32 = 0.0;
    let sticky_dy: f32 = 0.0;

    if (style.position == CssPosition.Sticky) {
        let sp_left: f32 = 0.0;
        let sp_top: f32 = 0.0;
        let sp_right: f32 = vw;
        let sp_bottom: f32 = vh;
        let found_sp_x = false;
        let found_sp_y = false;
        let skip_static_sp = false;

        let k: usize = depth;
        while (k > 0) {
            k -= 1;
            const anc_nid = anc_ids[k];
            const anc_u = @as(usize, anc_nid);
            const anc_node = &doc.nodes.items[anc_u];
            const anc_st_ref = &styles[anc_u];
            const anc_r = base_rects[anc_u];
            if (skip_static_sp) {
                if (!anc_node.hasTag("html") && anc_st_ref.position == CssPosition.Static) {
                    continue;
                }
                skip_static_sp = false;
            }
            if (!anc_node.hasTag("html") && !anc_node.hasTag("body")) {
                const ox = anc_st_ref.resolvedOverflowX();
                const oy = anc_st_ref.resolvedOverflowY();
                const x_scrolls = (ox == OverflowMode.Auto || ox == OverflowMode.Scroll || ox == OverflowMode.Hidden);
                const y_scrolls = (oy == OverflowMode.Auto || oy == OverflowMode.Scroll || oy == OverflowMode.Hidden);
                const a_font = if (std.math.isFinite(anc_st_ref.font_size_px) && anc_st_ref.font_size_px > 0.0) anc_st_ref.font_size_px else 16.0;
                if (!found_sp_x && x_scrolls) {
                    const a_pad_l = anc_st_ref.padding_left.resolvePx(anc_r.width, a_font, 16.0, vw, vh);
                    const a_pad_r = anc_st_ref.padding_right.resolvePx(anc_r.width, a_font, 16.0, vw, vh);
                    sp_left = anc_vp_x[k] + anc_st_ref.border_left_width + a_pad_l;
                    sp_right = anc_vp_x[k] + anc_r.width - anc_st_ref.border_right_width - a_pad_r;
                    found_sp_x = true;
                }
                if (!found_sp_y && y_scrolls) {
                    const a_pad_t = anc_st_ref.padding_top.resolvePx(anc_r.width, a_font, 16.0, vw, vh);
                    const a_pad_b = anc_st_ref.padding_bottom.resolvePx(anc_r.width, a_font, 16.0, vw, vh);
                    sp_top = anc_vp_y[k] + anc_st_ref.border_top_width + a_pad_t;
                    sp_bottom = anc_vp_y[k] + anc_r.height - anc_st_ref.border_bottom_width - a_pad_b;
                    found_sp_y = true;
                }
                if (found_sp_x && found_sp_y) break;
            }
            if (anc_st_ref.position == CssPosition.Fixed) break;
            if (anc_st_ref.position == CssPosition.Absolute) {
                skip_static_sp = true;
            }
        }

        let cb_left: f32 = -1000000.0;
        let cb_top: f32 = -1000000.0;
        let cb_right: f32 = 1000000.0;
        let cb_bottom: f32 = 1000000.0;
        let cb_is_rtl = false;
        let cb_ref_w: f32 = vw;

        const self_is_table_part = style.display.isTableRowGroup() || style.display.isTableRow() || style.display.isTableCell();
        if (depth > 0) {
            let p_idx: usize = depth - 1;
            while (p_idx > 0) {
                const cand_u = @as(usize, anc_ids[p_idx]);
                const cst = &styles[cand_u];
                const skip_tp = self_is_table_part && (cst.display.isTableRowGroup() || cst.display.isTableRow() || cst.display.isTableCell());
                if (!cst.display.isInline() && !cst.display.isContents() && !skip_tp) {
                    break;
                }
                p_idx -= 1;
            }
            const p_nid = anc_ids[p_idx];
            const p_u = @as(usize, p_nid);
            const p_node = &doc.nodes.items[p_u];
            const pst = &styles[p_u];
            const p_r = base_rects[p_u];
            cb_is_rtl = (pst.direction == Direction.Rtl);
            const p_font = if (std.math.isFinite(pst.font_size_px) && pst.font_size_px > 0.0) pst.font_size_px else 16.0;
            const pad_l = pst.padding_left.resolvePx(p_r.width, p_font, 16.0, vw, vh);
            const pad_r = pst.padding_right.resolvePx(p_r.width, p_font, 16.0, vw, vh);
            const pad_t = pst.padding_top.resolvePx(p_r.width, p_font, 16.0, vw, vh);
            const pad_b = pst.padding_bottom.resolvePx(p_r.width, p_font, 16.0, vw, vh);
            const content_w = @max(0.0, p_r.width - pst.border_left_width - pst.border_right_width - pad_l - pad_r);
            const content_h = @max(0.0, p_r.height - pst.border_top_width - pst.border_bottom_width - pad_t - pad_b);
            cb_ref_w = content_w;

            const pox = pst.resolvedOverflowX();
            const poy = pst.resolvedOverflowY();
            const p_is_scroller = (pox == OverflowMode.Auto || pox == OverflowMode.Scroll || pox == OverflowMode.Hidden ||
                poy == OverflowMode.Auto || poy == OverflowMode.Scroll || poy == OverflowMode.Hidden);

            if (p_node.hasTag("html") || p_node.hasTag("body")) {
                const raw_cl = p_r.x + pst.border_left_width + pad_l;
                const raw_ct = p_r.y + pst.border_top_width + pad_t;
                const sc_sz = painterComputeScrollableContentSize(doc, styles, base_rects, p_nid, raw_cl, raw_ct, content_w, content_h, pad_r, pad_b);
                cb_left = raw_cl - vsx;
                cb_top = raw_ct - vsy;
                cb_right = cb_left + sc_sz[0];
                cb_bottom = cb_top + sc_sz[1];
            } else if (p_is_scroller) {
                const raw_cl = p_r.x + pst.border_left_width + pad_l;
                const raw_ct = p_r.y + pst.border_top_width + pad_t;
                const sc_sz = painterComputeScrollableContentSize(doc, styles, base_rects, p_nid, raw_cl, raw_ct, content_w, content_h, pad_r, pad_b);
                cb_left = anc_vp_x[p_idx] + pst.border_left_width + pad_l - anc_sl[p_idx];
                cb_top = anc_vp_y[p_idx] + pst.border_top_width + pad_t - anc_st[p_idx];
                cb_right = cb_left + sc_sz[0];
                cb_bottom = cb_top + sc_sz[1];
            } else {
                cb_left = anc_vp_x[p_idx] + pst.border_left_width + pad_l;
                cb_top = anc_vp_y[p_idx] + pst.border_top_width + pad_t;
                cb_right = cb_left + content_w;
                cb_bottom = cb_top + content_h;
            }
        }

        const sp_w = @max(0.0, sp_right - sp_left);
        const sp_h = @max(0.0, sp_bottom - sp_top);
        const font_px: f32 = if (std.math.isFinite(style.font_size_px) && style.font_size_px > 0.0) style.font_size_px else 16.0;
        const c_top: f32? = if (!style.top.is_auto && !style.top.is_none) style.top.resolvePx(sp_h, font_px, 16.0, vw, vh) else null;
        const c_right: f32? = if (!style.right.is_auto && !style.right.is_none) style.right.resolvePx(sp_w, font_px, 16.0, vw, vh) else null;
        const c_bottom: f32? = if (!style.bottom.is_auto && !style.bottom.is_none) style.bottom.resolvePx(sp_h, font_px, 16.0, vw, vh) else null;
        const c_left: f32? = if (!style.left.is_auto && !style.left.is_none) style.left.resolvePx(sp_w, font_px, 16.0, vw, vh) else null;

        const constraints = StickyConstraints{
            top: c_top,
            right: c_right,
            bottom: c_bottom,
            left: c_left,
        };
        if (constraints.hasAny()) {
            const eff_mt: f32 = if (!style.margin_top.is_auto && !style.margin_top.is_none) style.margin_top.resolvePx(cb_ref_w, font_px, 16.0, vw, vh) else 0.0;
            const eff_mr: f32 = if (!style.margin_right.is_auto && !style.margin_right.is_none) style.margin_right.resolvePx(cb_ref_w, font_px, 16.0, vw, vh) else 0.0;
            const eff_mb: f32 = if (!style.margin_bottom.is_auto && !style.margin_bottom.is_none) style.margin_bottom.resolvePx(cb_ref_w, font_px, 16.0, vw, vh) else 0.0;
            const eff_ml: f32 = if (!style.margin_left.is_auto && !style.margin_left.is_none) style.margin_left.resolvePx(cb_ref_w, font_px, 16.0, vw, vh) else 0.0;
            const sticky_box_rect = LayoutRect.new(base_x, base_y, base_r.width, base_r.height);
            const sticky_cb_rect = LayoutRect.new(cb_left, cb_top, cb_right - cb_left, cb_bottom - cb_top);
            const sticky_sp_rect = LayoutRect.new(sp_left, sp_top, sp_w, sp_h);
            const delta = computeStickyOffsetWithMarginsDir(
                sticky_box_rect,
                sticky_cb_rect,
                sticky_sp_rect,
                constraints,
                eff_mt,
                eff_mr,
                eff_mb,
                eff_ml,
                cb_is_rtl,
            );
            sticky_dx = delta[0];
            sticky_dy = delta[1];
        }
    }

    const total_sticky_x = eff_sticky_x + sticky_dx;
    const total_sticky_y = eff_sticky_y + sticky_dy;
    adj_rects[nid_u].x = base_r.x + total_sticky_x;
    adj_rects[nid_u].y = base_r.y + total_sticky_y;

    let own_sl: f32 = 0.0;
    let own_st: f32 = 0.0;
    if (node_id != doc.root_element && !node.hasTag("html")) {
        const own_sc = painterFindScrollOffset(opts, node_id);
        own_sl = own_sc[0];
        own_st = own_sc[1];
    }

    const next_scroll_x = eff_scroll_x + own_sl;
    const next_scroll_y = eff_scroll_y + own_st;
    const is_abs_cb = (style.position != CssPosition.Static || style.has_filter_effect || style.has_transform_prop);
    const next_abs_scroll_x = if (is_abs_cb) next_scroll_x else abs_scroll_x;
    const next_abs_scroll_y = if (is_abs_cb) next_scroll_y else abs_scroll_y;
    const next_abs_sticky_x = if (is_abs_cb) total_sticky_x else abs_sticky_x;
    const next_abs_sticky_y = if (is_abs_cb) total_sticky_y else abs_sticky_y;

    if (depth < 128) {
        anc_ids[depth] = node_id;
        anc_vp_x[depth] = base_x + sticky_dx;
        anc_vp_y[depth] = base_y + sticky_dy;
        anc_sl[depth] = own_sl;
        anc_st[depth] = own_st;
    }
    const next_depth = if (depth < 128) depth + 1 else 128;

    let child = node.first_child;
    while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
        painterApplyStickyWalk(
            doc,
            styles,
            base_rects,
            adj_rects,
            child,
            vw,
            vh,
            opts,
            vsx,
            vsy,
            next_scroll_x,
            next_scroll_y,
            total_sticky_x,
            total_sticky_y,
            next_abs_scroll_x,
            next_abs_scroll_y,
            next_abs_sticky_x,
            next_abs_sticky_y,
            anc_ids,
            anc_vp_x,
            anc_vp_y,
            anc_sl,
            anc_st,
            next_depth,
        );
        child = doc.nodes.items[@as(usize, child)].next_sibling;
    }
    if (node.shadow_root != NULL_NODE && @as(usize, node.shadow_root) < doc.nodes.items.len) {
        painterApplyStickyWalk(
            doc,
            styles,
            base_rects,
            adj_rects,
            node.shadow_root,
            vw,
            vh,
            opts,
            vsx,
            vsy,
            next_scroll_x,
            next_scroll_y,
            total_sticky_x,
            total_sticky_y,
            next_abs_scroll_x,
            next_abs_scroll_y,
            next_abs_sticky_x,
            next_abs_sticky_y,
            anc_ids,
            anc_vp_x,
            anc_vp_y,
            anc_sl,
            anc_st,
            next_depth,
        );
    }
}

fn painterShiftSubtreeX(
    doc: *const Document,
    adj_rects: []Rect,
    node_id: NodeId,
    dx: f32,
    depth: usize,
) {
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len || @as(usize, node_id) >= adj_rects.len || depth > 48) return;
    adj_rects[@as(usize, node_id)].x += dx;
    let ch = doc.nodes.items[@as(usize, node_id)].first_child;
    while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
        painterShiftSubtreeX(doc, adj_rects, ch, dx, depth + 1);
        ch = doc.nodes.items[@as(usize, ch)].next_sibling;
    }
}

fn painterSubtreeIsPureLtrForRtlFix(
    doc: *const Document,
    styles: []const ComputedStyle,
    node_id: NodeId,
    depth: usize,
): bool {
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len || depth > 32) return true;
    let ch = doc.nodes.items[@as(usize, node_id)].first_child;
    while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, ch)];
        if (cn.node_type == NodeType.Text) {
            if (!isSimpleLtrAsciiText(cn.text_content)) return false;
        } else if (cn.node_type == NodeType.Element && @as(usize, ch) < styles.len) {
            const cst = &styles[@as(usize, ch)];
            if (cn.hasTag("br")) return false;
            if (isBlockOrOutOfFlowForBidi(cn, cst)) return false;
            if (cst.unicode_bidi != UnicodeBidi.Normal || cst.is_dir_auto) return false;
            if (!painterSubtreeIsPureLtrForRtlFix(doc, styles, ch, depth + 1)) return false;
        }
        ch = cn.next_sibling;
    }
    return true;
}

fn painterFixPureLtrRtlInlineRects(
    doc: *const Document,
    styles: []const ComputedStyle,
    adj_rects: []Rect,
    vw: f32,
    vh: f32,
) {
    const n = @min(doc.nodes.items.len, @min(styles.len, adj_rects.len));
    let blk_u: usize = 1;
    while (blk_u < n) : (blk_u += 1) {
        const blk_id: NodeId = @intCast(blk_u);
        const node = &doc.nodes.items[blk_u];
        if (node.node_type != NodeType.Element) continue;
        const st = &styles[blk_u];
        if (st.direction != Direction.Rtl) continue;
        if (st.display.isNone() || st.display.isInline() || st.display.isContents()) continue;
        if (st.writing_mode.isVertical()) continue;
        if (st.unicode_bidi != UnicodeBidi.Normal && st.unicode_bidi != UnicodeBidi.Embed) continue;
        if (needsBidiParagraphPaint(doc, styles, blk_id)) continue;

        const blk_r = adj_rects[blk_u];
        if (!blk_r.visible || blk_r.width <= 0.0) continue;

        let vis_ids: [64]NodeId = [NULL_NODE; 64];
        let vis_cnt: usize = 0;
        let has_inline_el = false;
        let valid = true;
        let min_y: f32 = 1.0e9;
        let max_y: f32 = -1.0e9;
        const fsz = if (st.font_size_px > 0.0) st.font_size_px else 16.0;

        let ch = node.first_child;
        while (ch != NULL_NODE && @as(usize, ch) < n) {
            const cn = &doc.nodes.items[@as(usize, ch)];
            if (cn.node_type == NodeType.Element) {
                const cst = &styles[@as(usize, ch)];
                if (cst.display.isNone()) {
                    ch = cn.next_sibling;
                    continue;
                }
                if (isBlockOrOutOfFlowForBidi(cn, cst)) {
                    valid = false;
                    break;
                }
                if (cst.unicode_bidi != UnicodeBidi.Normal || cst.is_dir_auto) {
                    valid = false;
                    break;
                }
                if (!painterSubtreeIsPureLtrForRtlFix(doc, styles, ch, 1)) {
                    valid = false;
                    break;
                }
                has_inline_el = true;
            } else if (cn.node_type == NodeType.Text) {
                if (!isSimpleLtrAsciiText(cn.text_content)) {
                    valid = false;
                    break;
                }
            }
            const cr = adj_rects[@as(usize, ch)];
            if (cr.visible && cr.width > 0.0) {
                if (vis_cnt >= 64) {
                    valid = false;
                    break;
                }
                vis_ids[vis_cnt] = ch;
                vis_cnt += 1;
                if (cr.height > fsz * 1.5) {
                    valid = false;
                    break;
                }
                if (cr.y < min_y) min_y = cr.y;
                if (cr.y > max_y) max_y = cr.y;
            }
            ch = cn.next_sibling;
        }
        if (!valid || !has_inline_el || vis_cnt < 2) continue;
        if (max_y - min_y > fsz * 1.2) continue;

        const pad_l = st.padding_left.resolvePx(blk_r.width, fsz, 16.0, vw, vh);
        const pad_r = st.padding_right.resolvePx(blk_r.width, fsz, 16.0, vw, vh);
        const content_x = blk_r.x + st.border_left_width + pad_l;
        const content_w = @max(0.0, blk_r.width - st.border_left_width - st.border_right_width - pad_l - pad_r);

        // Only adjust when Taffy placed pure-LTR inline siblings in reversed RTL order or misaligned left-aligned RTL block.
        let is_reversed = false;
        let ri: usize = 1;
        while (ri < vis_cnt) : (ri += 1) {
            if (adj_rects[@as(usize, vis_ids[ri - 1])].x > adj_rects[@as(usize, vis_ids[ri])].x + 0.5) {
                is_reversed = true;
                break;
            }
        }
        const is_left_misplaced = (st.text_align == CssTextAlign.Left && adj_rects[@as(usize, vis_ids[0])].x > content_x + 1.0);
        if (!is_reversed && !is_left_misplaced) continue;

        let total_w: f32 = 0.0;
        let ti: usize = 0;
        while (ti < vis_cnt) : (ti += 1) {
            const cid = vis_ids[ti];
            const cnode = &doc.nodes.items[@as(usize, cid)];
            let ml: f32 = 0.0;
            let mr: f32 = 0.0;
            if (cnode.node_type == NodeType.Element) {
                const cst = &styles[@as(usize, cid)];
                const cf = if (cst.font_size_px > 0.0) cst.font_size_px else fsz;
                ml = cst.margin_left.resolvePx(content_w, cf, 16.0, vw, vh);
                mr = cst.margin_right.resolvePx(content_w, cf, 16.0, vw, vh);
            }
            total_w += ml + adj_rects[@as(usize, cid)].width + mr;
        }

        const is_align_right = (st.text_align == CssTextAlign.Right)
            || (st.text_align == CssTextAlign.Start && st.direction.isRtl())
            || (st.text_align == CssTextAlign.End && !st.direction.isRtl());
        const is_align_center = (st.text_align == CssTextAlign.Center);
        let cur_x = if (is_align_right)
            (content_x + @max(0.0, content_w - total_w))
        else if (is_align_center)
            (content_x + @max(0.0, (content_w - total_w) * 0.5))
        else
            content_x;

        ti = 0;
        while (ti < vis_cnt) : (ti += 1) {
            const cid = vis_ids[ti];
            const cnode = &doc.nodes.items[@as(usize, cid)];
            let ml: f32 = 0.0;
            let mr: f32 = 0.0;
            if (cnode.node_type == NodeType.Element) {
                const cst = &styles[@as(usize, cid)];
                const cf = if (cst.font_size_px > 0.0) cst.font_size_px else fsz;
                ml = cst.margin_left.resolvePx(content_w, cf, 16.0, vw, vh);
                mr = cst.margin_right.resolvePx(content_w, cf, 16.0, vw, vh);
            }
            const target_x = cur_x + ml;
            const dx = target_x - adj_rects[@as(usize, cid)].x;
            if (@abs(dx) > 0.01) {
                painterShiftSubtreeX(doc, adj_rects, cid, dx, 0);
            }
            cur_x = target_x + adj_rects[@as(usize, cid)].width + mr;
        }
    }
}

fn renderDocumentToCanvas(
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    opts: ScreenshotOptions,
): Canvas! {
    const has_clip = (opts.clip_w > 0 && opts.clip_h > 0);
    const beyond_viewport = opts.capture_beyond_viewport || getCaptureBeyondViewport();
    const clip_out_of_vp = has_clip && (opts.clip_x < 0 || opts.clip_y < 0 ||
        (@as(i64, opts.clip_x) + @as(i64, opts.clip_w)) > @as(i64, opts.viewport_w) ||
        (@as(i64, opts.clip_y) + @as(i64, opts.clip_h)) > @as(i64, opts.viewport_h));
    const direct_clip = has_clip && (beyond_viewport || clip_out_of_vp);

    const canvas_w = if (direct_clip) opts.clip_w else opts.viewport_w;
    const canvas_h = if (direct_clip) opts.clip_h else opts.viewport_h;
    let canvas = Canvas.init(allocator, canvas_w, canvas_h, opts.clear_color)?;
    errdefer canvas.deinit();

    const vw: f32 = @floatFromInt(opts.viewport_w);
    const vh: f32 = @floatFromInt(opts.viewport_h);

    // CSS Backgrounds 3 §2.11.2: 根元素（<html> 或透明 <html> 时的首个 <body>）背景向整张视口画布传播
    const root_id = if (doc.root_element != NULL_NODE) doc.root_element else 1;
    let skip_bg_node_id: NodeId = NULL_NODE;
    if (root_id < doc.nodes.items.len && @as(usize, root_id) < styles.len) {
        const root_node = &doc.nodes.items[@as(usize, root_id)];
        const root_style = &styles[@as(usize, root_id)];
        if (root_node.node_type == NodeType.Element && root_node.hasTag("html") && !root_style.display.isNone()) {
            let bg_source_id: NodeId = NULL_NODE;
            if (hasElementCanvasBackground(root_style)) {
                bg_source_id = root_id;
            } else {
                let c = root_node.first_child;
                while (c != NULL_NODE && @as(usize, c) < doc.nodes.items.len) {
                    const cn = &doc.nodes.items[@as(usize, c)];
                    if (cn.node_type == NodeType.Element && cn.hasTag("body")) {
                        if (@as(usize, c) < styles.len && hasElementCanvasBackground(&styles[@as(usize, c)])) {
                            bg_source_id = c;
                        }
                        break;
                    }
                    c = cn.next_sibling;
                }
            }
            if (bg_source_id != NULL_NODE) {
                skip_bg_node_id = bg_source_id;
                const src_style = &styles[@as(usize, bg_source_id)];
                const canvas_w_f = @as(f32, @floatFromInt(canvas_w));
                const canvas_h_f = @as(f32, @floatFromInt(canvas_h));
                const canvas_rect = Rect{
                    x: 0.0,
                    y: 0.0,
                    width: canvas_w_f,
                    height: canvas_h_f,
                    visible: true,
                };
                const extracted = src_style.extractPaintStyle(canvas_w_f, 16.0, vw, vh);
                const bg_paint = ResolvedPaintStyle{
                    bg_color: extracted.bg_color,
                    conic_gradient: extracted.conic_gradient,
                    bg_gradient: extracted.bg_gradient,
                };
                canvas.paintBoxClipped(canvas_rect, bg_paint, null);
                if (src_style.bg_image_url_len > 0) {
                    const bg_fit = switch (src_style.bg_size_kw) {
                        .Auto => ObjectFit.Fill,
                        .Contain => ObjectFit.Contain,
                        .Cover => ObjectFit.Cover,
                    };
                    const bg_src = src_style.bg_image_url_buf[0..src_style.bg_image_url_len];
                    if (std.mem.startsWith(u8, bg_src, "data:image/svg+xml") || std.mem.indexOf(u8, bg_src, ".svg") != null) {
                        paintImgSvgBg(&canvas, allocator, bg_src, opts.doc_url, canvas_rect, canvas_rect, null, bg_fit, src_style.bg_pos, src_style.bg_size_w_kind, src_style.bg_size_w_val, src_style.bg_size_w_pct, src_style.bg_size_h_kind, src_style.bg_size_h_val, src_style.bg_size_h_pct, src_style.bg_repeat_x, src_style.bg_repeat_y, false);
                    } else {
                        paintPngBg(&canvas, allocator, bg_src, opts.doc_url, canvas_rect, canvas_rect, null, bg_fit, src_style.bg_pos, src_style.bg_size_w_kind, src_style.bg_size_w_val, src_style.bg_size_w_pct, src_style.bg_size_h_kind, src_style.bg_size_h_val, src_style.bg_size_h_pct, src_style.bg_repeat_x, src_style.bg_repeat_y, src_style.bg_filter_chain);
                    }
                }
            }
        }
    }

    // 从文档根元素开始前序遍历绘制整棵 DOM 树
    if (root_id < doc.nodes.items.len) {
        const vsx: f32 = if (direct_clip)
            (if (beyond_viewport) @as(f32, @floatFromInt(opts.clip_x)) else opts.viewport_scroll_x + @as(f32, @floatFromInt(opts.clip_x)))
        else
            opts.viewport_scroll_x;
        const vsy: f32 = if (direct_clip)
            (if (beyond_viewport) @as(f32, @floatFromInt(opts.clip_y)) else opts.viewport_scroll_y + @as(f32, @floatFromInt(opts.clip_y)))
        else
            opts.viewport_scroll_y;

        let has_any_sticky = false;
        let has_any_rtl_block = false;
        let si_chk: usize = 0;
        const chk_len = @min(styles.len, rects.len);
        while (si_chk < chk_len) : (si_chk += 1) {
            if (styles[si_chk].position == CssPosition.Sticky) {
                has_any_sticky = true;
            }
            if (styles[si_chk].direction == Direction.Rtl && !styles[si_chk].display.isInline()) {
                has_any_rtl_block = true;
            }
            if (has_any_sticky && has_any_rtl_block) break;
        }
        if ((has_any_sticky || has_any_rtl_block) && rects.len > 0) {
            let adj_rects = unsafe { allocator.alloc(Rect, rects.len) }?;
            defer unsafe { allocator.free(adj_rects); }
            @memcpy(adj_rects, rects);
            if (has_any_sticky) {
                let anc_ids: [128]NodeId = [NULL_NODE; 128];
                let anc_vp_x: [128]f32 = [0.0; 128];
                let anc_vp_y: [128]f32 = [0.0; 128];
                let anc_sl: [128]f32 = [0.0; 128];
                let anc_st: [128]f32 = [0.0; 128];
                painterApplyStickyWalk(
                    doc,
                    styles,
                    rects,
                    adj_rects,
                    root_id,
                    vw,
                    vh,
                    &opts,
                    vsx,
                    vsy,
                    vsx,
                    vsy,
                    0.0,
                    0.0,
                    vsx,
                    vsy,
                    0.0,
                    0.0,
                    &anc_ids,
                    &anc_vp_x,
                    &anc_vp_y,
                    &anc_sl,
                    &anc_st,
                    0,
                );
            }
            if (has_any_rtl_block) {
                painterFixPureLtrRtlInlineRects(doc, styles, adj_rects, vw, vh);
            }
            paintNodeRecursive(&canvas, doc, styles, adj_rects, root_id, vw, vh, &opts, null, null, vsx, vsy, vsx, vsy, 1.0, false, skip_bg_node_id, true, null, null, false);
        } else {
            paintNodeRecursive(&canvas, doc, styles, rects, root_id, vw, vh, &opts, null, null, vsx, vsy, vsx, vsy, 1.0, false, skip_bg_node_id, true, null, null, false);
        }
    }

    if (!direct_clip && root_id < doc.nodes.items.len && @as(usize, root_id) < styles.len) {
        const root_node = &doc.nodes.items[@as(usize, root_id)];
        const root_style = &styles[@as(usize, root_id)];
        if (root_node.node_type == NodeType.Element && root_node.hasTag("html") && !root_style.display.isNone()) {
            const eff_sb_w: u8 = if (root_style.scrollbar_width == 0 && root_style.webkit_scrollbar_hidden && !root_style.scrollbar_color_non_auto) 2 else root_style.scrollbar_width;
            const sb_thickness: f32 = if (eff_sb_w == 2) 0.0 else if (eff_sb_w == 1) 8.0 else 15.0;
            if (sb_thickness > 0.0) {
                const gutter_color = CssColor.rgba(0xf1, 0xf1, 0xf1, 255);
                const gutter_paint = ResolvedPaintStyle{ bg_color: gutter_color };
                const canvas_w_f = @as(f32, @floatFromInt(canvas_w));
                const canvas_h_f = @as(f32, @floatFromInt(canvas_h));
                if (root_style.overflow_y == OverflowMode.Scroll) {
                    const r_rect = Rect{
                        x: @max(0.0, canvas_w_f - sb_thickness),
                        y: 0.0,
                        width: @min(sb_thickness, canvas_w_f),
                        height: canvas_h_f,
                        visible: true,
                    };
                    canvas.paintBoxClipped(r_rect, gutter_paint, null);
                }
                if (root_style.overflow_x == OverflowMode.Scroll) {
                    const b_rect = Rect{
                        x: 0.0,
                        y: @max(0.0, canvas_h_f - sb_thickness),
                        width: canvas_w_f,
                        height: @min(sb_thickness, canvas_h_f),
                        visible: true,
                    };
                    canvas.paintBoxClipped(b_rect, gutter_paint, null);
                }
            }
        }
    }

    if (has_clip && !direct_clip) {
        const cropped = cropCanvas(allocator, &canvas, opts)?;
        canvas.deinit();
        return cropped;
    }

    return canvas;
}

/// 顶层一键截图入口：将 DOM + ComputedStyle + Layout Rect 光栅化并按指定 `compress_level` 编码为 PNG
pub fn renderDocumentToPng(
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    opts: ScreenshotOptions,
): ([]u8)! {
    let canvas = renderDocumentToCanvas(allocator, doc, styles, rects, opts)?;
    defer canvas.deinit();

    // 直接桥接到 png.cp 的编码函数并透传指定的 compress_level
    return encodeCanvasToPngWithLevel(allocator, &canvas, opts.compress_level);
}

/// 渲染整棵 DOM 树并返回原始 RGBA 像素缓冲（调用方负责释放）
pub fn renderDocumentToRgba(
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    opts: ScreenshotOptions,
): ([]u8)! {
    const canvas = renderDocumentToCanvas(allocator, doc, styles, rects, opts)?;
    return canvas.pixels;
}

/// 将 RGBA 缓冲的指定矩形区域编码为 PNG 字节流
pub fn encodeRgbaRectToPng(
    allocator: std.mem.Allocator,
    rgba: []const u8,
    full_w: u32,
    full_h: u32,
    clip_x: i32,
    clip_y: i32,
    clip_w: u32,
    clip_h: u32,
    compress_level: u8,
): ([]u8)! {
    const is_full = (clip_w == 0 || clip_h == 0 || (clip_x == 0 && clip_y == 0 && clip_w == full_w && clip_h == full_h));
    if (is_full) {
        const raw = PngCodec.encodeRgbaWithLevel(rgba, full_w, full_h, compress_level);
        if (raw.len == 0) return error.EncodeFailed;
        let res = unsafe { allocator.alloc(u8, raw.len) }?;
        @memcpy(res, raw);
        return res;
    }

    let cropped = Canvas.init(allocator, clip_w, clip_h, CssColor.rgba(0, 0, 0, 0))?;
    defer cropped.deinit();
    let dy: u32 = 0;
    while (dy < clip_h) : (dy += 1) {
        const sy = clip_y + @as(i32, @intCast(dy));
        if (sy < 0 || sy >= @as(i32, @intCast(full_h))) continue;
        let dx: u32 = 0;
        while (dx < clip_w) : (dx += 1) {
            const sx = clip_x + @as(i32, @intCast(dx));
            if (sx < 0 || sx >= @as(i32, @intCast(full_w))) continue;
            const s_idx = (@as(usize, @intCast(sy)) * @as(usize, full_w) + @as(usize, @intCast(sx))) * 4;
            const d_idx = (@as(usize, dy) * @as(usize, clip_w) + @as(usize, dx)) * 4;
            cropped.pixels[d_idx] = rgba[s_idx];
            cropped.pixels[d_idx + 1] = rgba[s_idx + 1];
            cropped.pixels[d_idx + 2] = rgba[s_idx + 2];
            cropped.pixels[d_idx + 3] = rgba[s_idx + 3];
        }
    }
    return encodeCanvasToPngWithLevel(allocator, &cropped, compress_level);
}

/// 将 Canvas 像素按指定的 compress_level (0..=9) 编码为 PNG 字节流
pub fn encodeCanvasToPngWithLevel(
    allocator: std.mem.Allocator,
    canvas: *const Canvas,
    compress_level: u8,
): ([]u8)! {
    const raw = PngCodec.encodeRgbaWithLevel(canvas.pixels, canvas.width, canvas.height, compress_level);
    if (raw.len == 0) return error.EncodeFailed;
    let res = unsafe { allocator.alloc(u8, raw.len) }?;
    @memcpy(res, raw);
    return res;
}

/// 将 RGBA 像素缓冲按最近邻缩放到指定目标尺寸 (dst_w x dst_h)

pub fn scaleRgbaBuffer(
    allocator: std.mem.Allocator,
    src: []const u8,
    src_w: u32,
    src_h: u32,
    dst_w: u32,
    dst_h: u32,
): ([]u8)! {
    return CanvasMod.scaleRgbaBuffer(allocator, src, src_w, src_h, dst_w, dst_h);
}
