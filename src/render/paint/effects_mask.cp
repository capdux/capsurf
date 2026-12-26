// src/render/paint/effects_mask.cp
// SVG/URL/gradient mask alpha composition, wrapped inline masked text,
// URL clip-path backdrop-invert, and SVG element tag dispatch.
// Re-exports filter/backdrop primitives from `./filters.cp`.
// All bodies are statically eliminated under `--profile=lite` via `BuildProfile.ENABLE_PAINTER_ADVANCED`.

import * as BuildProfile from "../../build_profile.cp";
import { Document, NodeData, NodeType, NodeId, NULL_NODE } from "../../dom/dom.cp";
import { ComputedStyle, ResolvedPaintStyle, CssUnit, MaskImageKind, MaskMode, CssMaskComposite, MaskClip, MaskPosAxis, BgGradientKind, BgGradient, BgRepeatMode, FilterOpKind, FilterChain } from "../../css/cascade.cp";
import { Rect } from "../../layout/layout.cp";
import { CssColor } from "cap:css";
import {
    Canvas,
    CanvasMaskLayer,
    ClipRect,
    parseSvgNum,
    scaleColorAlpha,
    countUtf8Cols,
    scaleRgbaBuffer,
} from "./canvas.cp";
import * as Filters from "./filters.cp";
import {
    findNodeById,
    paintSvgPath,
    resolveSvgElementFill,
    collectNodeTextContent,
    paintSvgContainerRef,
    paintExternalSvgUse,
    loadBgPngBytesWithDoc,
    decodePngAnyToRgba,
    renderExternalSvgToRgba,
} from "./svg_images.cp";

pub const computeFilterChainPadPx = Filters.computeFilterChainPadPx;
pub const applyFilterChainToBuffer = Filters.applyFilterChainToBuffer;
pub const resolveSvgFilterChainFromDoc = Filters.resolveSvgFilterChainFromDoc;
pub const paintBackdropFilterToCanvas = Filters.paintBackdropFilterToCanvas;

fn findMaskNodeById(doc: *const Document, target_id: []const u8): NodeId {
    if (target_id.len == 0) return NULL_NODE;
    let i: usize = 1;
    while (i < doc.nodes.items.len) : (i += 1) {
        const nd = &doc.nodes.items[i];
        if (nd.node_type == NodeType.Element) {
            if (nid := nd.getAttribute("id")) {
                if (std.mem.eql(u8, nid, target_id) && std.ascii.eqlIgnoreCase(nd.tag_name, "mask")) {
                    return @as(NodeId, @intCast(i));
                }
            }
        }
    }
    return NULL_NODE;
}

fn findMaskElementById(doc: *const Document, target_id: []const u8): bool {
    return findMaskNodeById(doc, target_id) != NULL_NODE;
}

fn getMaskInlineStyleProp(style_attr: []const u8, prop_name: []const u8): ([]const u8)? {
    let decls = std.mem.splitScalar(u8, style_attr, ';');
    while (raw_d := decls.next()) {
        const d = std.mem.trim(u8, raw_d, " \t\r\n");
        if (d.len == 0) continue;
        if (colon := std.mem.indexOfScalar(u8, d, ':')) {
            const k = std.mem.trim(u8, d[0..colon], " \t\r\n");
            if (std.ascii.eqlIgnoreCase(k, prop_name)) {
                return std.mem.trim(u8, d[colon + 1 ..], " \t\r\n");
            }
        }
    }
    return null;
}

fn parseMaskCoord(val_opt: ([]const u8)?, default_val: f32): f32 {
    if (raw := val_opt) {
        const t = std.mem.trim(u8, raw, " \t\r\npx");
        if (t.len == 0) return default_val;
        return std.fmt.parseFloat(f32, t) catch default_val;
    }
    return default_val;
}

fn buildSvgMaskAlpha(allocator: std.mem.Allocator, doc: *const Document, target_id: []const u8, box_w: u32, box_h: u32): ([]u8)? {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        if (box_w == 0 || box_h == 0 || box_w > 4096 || box_h > 4096) return null;
        const mask_id = findMaskNodeById(doc, target_id);
        if (mask_id == NULL_NODE) return null;
        const total = @as(usize, box_w) * @as(usize, box_h);
        let alpha = unsafe { allocator.alloc(u8, total) } catch return null;
        @memset(alpha, 0);

        let ch = doc.nodes.items[@as(usize, mask_id)].first_child;
        while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
            const cn = &doc.nodes.items[@as(usize, ch)];
            if (cn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(cn.tag_name, "rect")) {
                const rx = parseMaskCoord(cn.getAttribute("x"), 0.0);
                const ry = parseMaskCoord(cn.getAttribute("y"), 0.0);
                const rw = parseMaskCoord(cn.getAttribute("width"), 0.0);
                const rh = parseMaskCoord(cn.getAttribute("height"), 0.0);
                if (rw > 0.0 && rh > 0.0) {
                    let fill_str: []const u8 = "#000000";
                    if (fa := cn.getAttribute("fill")) {
                        fill_str = std.mem.trim(u8, fa, " \t\r\n");
                    }
                    if (sa := cn.getAttribute("style")) {
                        if (sf := getMaskInlineStyleProp(sa, "fill")) {
                            fill_str = sf;
                        }
                    }
                    if (!std.ascii.eqlIgnoreCase(fill_str, "none")) {
                        if (fc := CssColor.parse(fill_str)) {
                            let op_f: f32 = 1.0;
                            if (oa := cn.getAttribute("opacity")) {
                                op_f *= std.math.clamp(std.fmt.parseFloat(f32, std.mem.trim(u8, oa, " \t\r\n")) catch 1.0, 0.0, 1.0);
                            }
                            if (foa := cn.getAttribute("fill-opacity")) {
                                op_f *= std.math.clamp(std.fmt.parseFloat(f32, std.mem.trim(u8, foa, " \t\r\n")) catch 1.0, 0.0, 1.0);
                            }
                            const rf = @as(f32, @floatFromInt(fc.r));
                            const gf = @as(f32, @floatFromInt(fc.g));
                            const bf = @as(f32, @floatFromInt(fc.b));
                            const af = (@as(f32, @floatFromInt(fc.a)) / 255.0) * op_f;
                            const lum = std.math.clamp((0.2126 * rf + 0.7152 * gf + 0.0722 * bf) * af, 0.0, 255.0);
                            const lum_u8 = @as(u8, @intFromFloat(@round(lum)));
                            const ix0 = @max(0, @as(i32, @intFromFloat(@floor(rx))));
                            const iy0 = @max(0, @as(i32, @intFromFloat(@floor(ry))));
                            const ix1 = @min(@as(i32, @intCast(box_w)), @as(i32, @intFromFloat(@ceil(rx + rw))));
                            const iy1 = @min(@as(i32, @intCast(box_h)), @as(i32, @intFromFloat(@ceil(ry + rh))));
                            let py = iy0;
                            while (py < iy1) : (py += 1) {
                                const row_off = @as(usize, @intCast(py)) * @as(usize, box_w);
                                let px = ix0;
                                while (px < ix1) : (px += 1) {
                                    const idx = row_off + @as(usize, @intCast(px));
                                    if (lum_u8 > alpha[idx]) {
                                        alpha[idx] = lum_u8;
                                    }
                                }
                            }
                        }
                    }
                }
            }
            ch = cn.next_sibling;
        }
        return alpha;
    } else {
        * = allocator; * = doc; * = target_id; * = box_w; * = box_h;
        return null;
    }
}

fn resolveMaskAxisOrigin(box_len: f32, tile_len: f32, axis: MaskPosAxis): f32 {
    if (axis.is_percent) {
        const p = if (axis.from_end) 1.0 - (axis.value / 100.0) else (axis.value / 100.0);
        return (box_len - tile_len) * p;
    }
    if (axis.from_end) {
        return box_len - tile_len - axis.value;
    }
    return axis.value;
}


fn buildUrlMaskAlphaLayer(
    allocator: std.mem.Allocator,
    src: []const u8,
    doc_url: []const u8,
    box_w: u32,
    box_h: u32,
    style: *const ComputedStyle,
    pos_x: MaskPosAxis,
    pos_y: MaskPosAxis,
    rep_x: BgRepeatMode,
    rep_y: BgRepeatMode,
    clip_box: MaskClip,
    filter_chain: FilterChain,
): ([]u8)? {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        if (box_w == 0 || box_h == 0 || box_w > 4096 || box_h > 4096) return null;
        let img_w: u32 = 0;
        let img_h: u32 = 0;
        let rgba_opt: ([]u8)? = null;

        const is_svg = std.mem.startsWith(u8, src, "data:image/svg+xml") || std.mem.indexOf(u8, src, ".svg") != null;
        if (is_svg) {
            rgba_opt = renderExternalSvgToRgba(allocator, src, doc_url, box_w, box_h, &img_w, &img_h);
        } else {
            const file_buf = unsafe { allocator.alloc(u8, 512 * 1024) } catch return null;
            defer unsafe { allocator.free(file_buf); }
            if (png_bytes := loadBgPngBytesWithDoc(src, doc_url, file_buf)) {
                if (png_bytes.len >= 8) {
                    rgba_opt = decodePngAnyToRgba(allocator, png_bytes, &img_w, &img_h);
                }
            }
            if (rgba_opt == null) {
                rgba_opt = renderExternalSvgToRgba(allocator, src, doc_url, box_w, box_h, &img_w, &img_h);
            }
        }
        if (rgba_opt == null) return null;
        let rgba = rgba_opt.?;
        defer unsafe { allocator.free(rgba); }
        if (img_w == 0 || img_h == 0 || rgba.len < @as(usize, img_w) * @as(usize, img_h) * 4) return null;

        const box_wf = @as(f32, @floatFromInt(box_w));
        const box_hf = @as(f32, @floatFromInt(box_h));
        const img_wf = @as(f32, @floatFromInt(img_w));
        const img_hf = @as(f32, @floatFromInt(img_h));

        let tile_w = img_wf;
        let tile_h = img_hf;
        if (style.mask_size_w_kind == 3 && img_wf > 0.0 && img_hf > 0.0) {
            const scale = @min(box_wf / img_wf, box_hf / img_hf);
            tile_w = img_wf * scale;
            tile_h = img_hf * scale;
        } else if (style.mask_size_w_kind == 4 && img_wf > 0.0 && img_hf > 0.0) {
            const scale = @max(box_wf / img_wf, box_hf / img_hf);
            tile_w = img_wf * scale;
            tile_h = img_hf * scale;
        } else {
            const has_w = style.mask_size_w_kind != 0;
            const has_h = style.mask_size_h_kind != 0;
            if (has_w) {
                tile_w = if (style.mask_size_w_kind == 2) box_wf * (style.mask_size_w_val / 100.0) else style.mask_size_w_val;
            }
            if (has_h) {
                tile_h = if (style.mask_size_h_kind == 2) box_hf * (style.mask_size_h_val / 100.0) else style.mask_size_h_val;
            }
            if (has_w && !has_h && img_wf > 0.0) {
                tile_h = img_hf * (tile_w / img_wf);
            } else if (!has_w && has_h && img_hf > 0.0) {
                tile_w = img_wf * (tile_h / img_hf);
            }
        }
        if (tile_w <= 0.0 || tile_h <= 0.0) return null;

        let origin_x = resolveMaskAxisOrigin(box_wf, tile_w, pos_x);
        let origin_y = resolveMaskAxisOrigin(box_hf, tile_h, pos_y);
        if (rep_x == BgRepeatMode.Round) {
            const nx = @max(1.0, @round(box_wf / tile_w));
            tile_w = box_wf / nx;
            origin_x = 0.0;
        }
        if (rep_y == BgRepeatMode.Round) {
            const ny = @max(1.0, @round(box_hf / tile_h));
            tile_h = box_hf / ny;
            origin_y = 0.0;
        }

        let sample_pixels: []const u8 = rgba;
        let sample_w: u32 = img_w;
        let sample_h: u32 = img_h;
        let scaled_mask_opt: ([]u8)? = null;
        defer if (sm := scaled_mask_opt) unsafe { allocator.free(sm); }
        if (filter_chain.count > 0) {
            const tw_u32 = @as(u32, @intFromFloat(@max(1.0, @round(tile_w))));
            const th_u32 = @as(u32, @intFromFloat(@max(1.0, @round(tile_h))));
            if ((tw_u32 != img_w || th_u32 != img_h) && tw_u32 <= 4096 && th_u32 <= 4096) {
                if (sm := (scaleRgbaBuffer(allocator, rgba, img_w, img_h, tw_u32, th_u32) catch null)) {
                    scaled_mask_opt = sm;
                    applyFilterChainToBuffer(allocator, sm, tw_u32, th_u32, 0, 0, tw_u32, th_u32, filter_chain, false);
                    sample_pixels = sm;
                    sample_w = tw_u32;
                    sample_h = th_u32;
                } else {
                    applyFilterChainToBuffer(allocator, rgba, img_w, img_h, 0, 0, img_w, img_h, filter_chain, false);
                }
            } else {
                applyFilterChainToBuffer(allocator, rgba, img_w, img_h, 0, 0, img_w, img_h, filter_chain, false);
            }
        }
        const sample_wf = @as(f32, @floatFromInt(sample_w));
        const sample_hf = @as(f32, @floatFromInt(sample_h));
        const repeat_x = rep_x != BgRepeatMode.NoRepeat;
        const repeat_y = rep_y != BgRepeatMode.NoRepeat;
        const use_lum = style.mask_mode == MaskMode.Luminance;

        const clip_pad = (clip_box == MaskClip.PaddingBox || clip_box == MaskClip.ContentBox);
        const clip_content = (clip_box == MaskClip.ContentBox);
        const bt = style.border_top_width;
        const br = style.border_right_width;
        const bb = style.border_bottom_width;
        const bl = style.border_left_width;
        const pt = style.padding_top.resolvePx(box_hf, style.font_size_px, 16.0, box_wf, box_hf);
        const pr = style.padding_right.resolvePx(box_wf, style.font_size_px, 16.0, box_wf, box_hf);
        const pb = style.padding_bottom.resolvePx(box_hf, style.font_size_px, 16.0, box_wf, box_hf);
        const pl = style.padding_left.resolvePx(box_wf, style.font_size_px, 16.0, box_wf, box_hf);
        const cx0 = (if (clip_pad) bl else 0.0) + (if (clip_content) pl else 0.0);
        const cy0 = (if (clip_pad) bt else 0.0) + (if (clip_content) pt else 0.0);
        const cx1 = box_wf - (if (clip_pad) br else 0.0) - (if (clip_content) pr else 0.0);
        const cy1 = box_hf - (if (clip_pad) bb else 0.0) - (if (clip_content) pb else 0.0);

        const total = @as(usize, box_w) * @as(usize, box_h);
        let alpha = unsafe { allocator.alloc(u8, total) } catch return null;
        let py: u32 = 0;
        while (py < box_h) : (py += 1) {
            const py_f = @as(f32, @floatFromInt(py)) + 0.5;
            let ry = py_f - origin_y;
            const dst_row = @as(usize, py) * @as(usize, box_w);
            if ((clip_pad && (py_f < cy0 || py_f >= cy1)) || (!repeat_y && (ry < 0.0 || ry >= tile_h))) {
                @memset(alpha[dst_row .. dst_row + @as(usize, box_w)], 0);
                continue;
            }
            if (repeat_y) {
                ry = @mod(ry, tile_h);
                if (ry < 0.0) ry += tile_h;
            }
            const sy = @min(sample_h - 1, @as(u32, @intFromFloat(@max(0.0, @floor((ry / tile_h) * sample_hf)))));
            const src_row = @as(usize, sy) * @as(usize, sample_w) * 4;
            let px: u32 = 0;
            while (px < box_w) : (px += 1) {
                const px_f = @as(f32, @floatFromInt(px)) + 0.5;
                let rx = px_f - origin_x;
                if ((clip_pad && (px_f < cx0 || px_f >= cx1)) || (!repeat_x && (rx < 0.0 || rx >= tile_w))) {
                    alpha[dst_row + @as(usize, px)] = 0;
                    continue;
                }
                if (repeat_x) {
                    rx = @mod(rx, tile_w);
                    if (rx < 0.0) rx += tile_w;
                }
                const sx = @min(sample_w - 1, @as(u32, @intFromFloat(@max(0.0, @floor((rx / tile_w) * sample_wf)))));
                const si = src_row + @as(usize, sx) * 4;
                const sa = sample_pixels[si + 3];
                if (use_lum) {
                    const rf = @as(f32, @floatFromInt(sample_pixels[si]));
                    const gf = @as(f32, @floatFromInt(sample_pixels[si + 1]));
                    const bf = @as(f32, @floatFromInt(sample_pixels[si + 2]));
                    const af = @as(f32, @floatFromInt(sa)) / 255.0;
                    const lum = std.math.clamp((0.2126 * rf + 0.7152 * gf + 0.0722 * bf) * af, 0.0, 255.0);
                    alpha[dst_row + @as(usize, px)] = @as(u8, @intFromFloat(@round(lum)));
                } else {
                    alpha[dst_row + @as(usize, px)] = sa;
                }
            }
        }
        return alpha;
    } else {
        * = allocator; * = src; * = doc_url; * = box_w; * = box_h; * = style; * = pos_x; * = pos_y; * = rep_x; * = rep_y; * = clip_box; * = filter_chain;
        return null;
    }
}

fn buildUrlMaskAlpha(
    allocator: std.mem.Allocator,
    src: []const u8,
    doc_url: []const u8,
    box_w: u32,
    box_h: u32,
    style: *const ComputedStyle,
): ([]u8)? {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        return buildUrlMaskAlphaLayer(allocator, src, doc_url, box_w, box_h, style, style.mask_pos_x, style.mask_pos_y, style.mask_repeat_x, style.mask_repeat_y, MaskClip.BorderBox, style.mask_filter_chain);
    } else {
        * = allocator; * = src; * = doc_url; * = box_w; * = box_h; * = style;
        return null;
    }
}

fn buildGradientMaskAlphaLayer(
    allocator: std.mem.Allocator,
    grad: *const BgGradient,
    box_w: u32,
    box_h: u32,
    style: *const ComputedStyle,
    clip_box: MaskClip,
): ([]u8)? {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        if (box_w == 0 || box_h == 0 || box_w > 4096 || box_h > 4096) return null;
        if (grad.kind == BgGradientKind.None || grad.stop_count == 0) return null;
        const box_wf = @as(f32, @floatFromInt(box_w));
        const box_hf = @as(f32, @floatFromInt(box_h));
        const use_lum = style.mask_mode == MaskMode.Luminance;

        const clip_pad = (clip_box == MaskClip.PaddingBox || clip_box == MaskClip.ContentBox);
        const clip_content = (clip_box == MaskClip.ContentBox);
        const bt = style.border_top_width;
        const br = style.border_right_width;
        const bb = style.border_bottom_width;
        const bl = style.border_left_width;
        const pt = style.padding_top.resolvePx(box_hf, style.font_size_px, 16.0, box_wf, box_hf);
        const pr = style.padding_right.resolvePx(box_wf, style.font_size_px, 16.0, box_wf, box_hf);
        const pb = style.padding_bottom.resolvePx(box_hf, style.font_size_px, 16.0, box_wf, box_hf);
        const pl = style.padding_left.resolvePx(box_wf, style.font_size_px, 16.0, box_wf, box_hf);
        const cx0 = (if (clip_pad) bl else 0.0) + (if (clip_content) pl else 0.0);
        const cy0 = (if (clip_pad) bt else 0.0) + (if (clip_content) pt else 0.0);
        const cx1 = box_wf - (if (clip_pad) br else 0.0) - (if (clip_content) pr else 0.0);
        const cy1 = box_hf - (if (clip_pad) bb else 0.0) - (if (clip_content) pb else 0.0);

        const total = @as(usize, box_w) * @as(usize, box_h);
        let alpha = unsafe { allocator.alloc(u8, total) } catch return null;
        let py: u32 = 0;
        while (py < box_h) : (py += 1) {
            const py_f = @as(f32, @floatFromInt(py)) + 0.5;
            const dst_row = @as(usize, py) * @as(usize, box_w);
            if (clip_pad && (py_f < cy0 || py_f >= cy1)) {
                @memset(alpha[dst_row .. dst_row + @as(usize, box_w)], 0);
                continue;
            }
            let px: u32 = 0;
            while (px < box_w) : (px += 1) {
                const px_f = @as(f32, @floatFromInt(px)) + 0.5;
                if (clip_pad && (px_f < cx0 || px_f >= cx1)) {
                    alpha[dst_row + @as(usize, px)] = 0;
                    continue;
                }
                const mc = grad.sampleAt(0.0, 0.0, box_wf, box_hf, px_f, py_f);
                if (use_lum) {
                    const rf = @as(f32, @floatFromInt(mc.r));
                    const gf = @as(f32, @floatFromInt(mc.g));
                    const bf = @as(f32, @floatFromInt(mc.b));
                    const af = @as(f32, @floatFromInt(mc.a)) / 255.0;
                    const lum = std.math.clamp((0.2126 * rf + 0.7152 * gf + 0.0722 * bf) * af, 0.0, 255.0);
                    alpha[dst_row + @as(usize, px)] = @as(u8, @intFromFloat(@round(lum)));
                } else {
                    alpha[dst_row + @as(usize, px)] = mc.a;
                }
            }
        }
        return alpha;
    } else {
        * = allocator; * = grad; * = box_w; * = box_h; * = style; * = clip_box;
        return null;
    }
}

fn compositeMaskAlpha(dst: []u8, src: []const u8, op: CssMaskComposite) {
    const n = @min(dst.len, src.len);
    let i: usize = 0;
    while (i < n) : (i += 1) {
        const d = @as(f32, @floatFromInt(dst[i])) / 255.0;
        const s = @as(f32, @floatFromInt(src[i])) / 255.0;
        const out_f = switch (op) {
            .Add => s + d - s * d,
            .Subtract => s * (1.0 - d),
            .Intersect => d * s,
            .Exclude => d * (1.0 - s) + s * (1.0 - d),
        };
        dst[i] = @as(u8, @intFromFloat(@round(std.math.clamp(out_f, 0.0, 1.0) * 255.0)));
    }
}

pub fn buildComposedMaskAlpha(
    allocator: std.mem.Allocator,
    doc: *const Document,
    doc_url: []const u8,
    box_w: u32,
    box_h: u32,
    style: *const ComputedStyle,
): ([]u8)? {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        if (style.mask_image_kind == MaskImageKind.None) return null;
        const total_layers: usize = 1 + @as(usize, style.mask_extra_count);
        let acc_opt: ([]u8)? = null;
        // CSS Masking 1 §8.3.8: layer 0 is topmost; composite back-to-front so
        // layer[li] is source over the accumulated lower layers using mask-composite[li].
        let rem: usize = total_layers;
        while (rem > 0) {
            rem -= 1;
            const li = rem;
            const l_kind = if (li == 0) style.mask_image_kind else style.mask_extra_kinds[li - 1];
            if (l_kind == MaskImageKind.None) continue;
            const l_pos_x = if (style.mask_pos_count > 0) style.mask_pos_x_list[li % @as(usize, style.mask_pos_count)] else style.mask_pos_x;
            const l_pos_y = if (style.mask_pos_count > 0) style.mask_pos_y_list[li % @as(usize, style.mask_pos_count)] else style.mask_pos_y;
            const l_rep_x = if (style.mask_repeat_count > 0) style.mask_repeat_x_list[li % @as(usize, style.mask_repeat_count)] else style.mask_repeat_x;
            const l_rep_y = if (style.mask_repeat_count > 0) style.mask_repeat_y_list[li % @as(usize, style.mask_repeat_count)] else style.mask_repeat_y;
            const l_clip = if (style.mask_clip_count > 0) style.mask_clips[li % @as(usize, style.mask_clip_count)] else MaskClip.BorderBox;

            let layer_alpha_opt: ([]u8)? = null;
            if (l_kind == MaskImageKind.Url) {
                const murl = if (li == 0) style.mask_image_url else style.mask_extra_urls[li - 1];
                if (murl.len == 0) continue;
                const l_filter = if (li == 0) style.mask_filter_chain else style.mask_extra_filters[li - 1];
                layer_alpha_opt = if (murl[0] == '#')
                    buildSvgMaskAlpha(allocator, doc, murl[1..], box_w, box_h)
                else
                    buildUrlMaskAlphaLayer(allocator, murl, doc_url, box_w, box_h, style, l_pos_x, l_pos_y, l_rep_x, l_rep_y, l_clip, l_filter);
            } else if (l_kind == MaskImageKind.Gradient) {
                const grad_ptr = if (li == 0) &style.mask_gradient else &style.mask_extra_grads[li - 1];
                layer_alpha_opt = buildGradientMaskAlphaLayer(allocator, grad_ptr, box_w, box_h, style, l_clip);
            }
            if (layer_alpha := layer_alpha_opt) {
                if (acc := acc_opt) {
                    const op = if (style.mask_composite_count > 0)
                        style.mask_composites[li % @as(usize, style.mask_composite_count)]
                    else
                        CssMaskComposite.Add;
                    compositeMaskAlpha(acc, layer_alpha, op);
                    unsafe { allocator.free(layer_alpha); }
                } else {
                    acc_opt = layer_alpha;
                }
            }
        }
        return acc_opt;
    } else {
        * = allocator; * = doc; * = doc_url; * = box_w; * = box_h; * = style;
        return null;
    }
}

pub fn tryPaintWrappedInlineMaskedText(
    canvas: *Canvas,
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    node_id: NodeId,
    r: Rect,
    style: *const ComputedStyle,
    doc_url: []const u8,
    clip: ClipRect?,
    eff_op: f32,
): bool {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        const is_inline_flow = !style.display.is_keyword && style.display.pair.outside == .Inline && style.display.pair.inside == .Flow;
        if (!is_inline_flow) return false;
        if (style.white_space == .NoWrap || style.white_space == .Pre) return false;
        const fsz = if (style.font_size_px > 0.0) style.font_size_px else 16.0;
        if (fsz < 14.0) return false;
        if (style.hasFontFamily("ahem") || style.webfont.is_ahem) return false;

        const node = &doc.nodes.items[@as(usize, node_id)];
        const cid = node.first_child;
        if (cid == NULL_NODE || @as(usize, cid) >= doc.nodes.items.len) return false;
        const cnode = &doc.nodes.items[@as(usize, cid)];
        if (cnode.node_type != NodeType.Text || cnode.next_sibling != NULL_NODE) return false;
        const trimmed = std.mem.trim(u8, cnode.text_content, " \t\r\n");
        if (trimmed.len == 0 || std.mem.indexOfScalar(u8, trimmed, ' ') == null) return false;

        let cb_id = node.parent;
        let cb_w: f32 = 0.0;
        let cb_guard: usize = 0;
        while (cb_id != NULL_NODE && @as(usize, cb_id) < doc.nodes.items.len && @as(usize, cb_id) < styles.len && @as(usize, cb_id) < rects.len && cb_guard < 32) : (cb_guard += 1) {
            const cst = &styles[@as(usize, cb_id)];
            const c_inline = !cst.display.is_keyword && cst.display.pair.outside == .Inline && cst.display.pair.inside == .Flow;
            if (!cst.display.isContents() && !c_inline) {
                cb_w = rects[@as(usize, cb_id)].width;
                break;
            }
            cb_id = doc.nodes.items[@as(usize, cb_id)].parent;
        }
        if (cb_w <= 0.0) return false;

        const scaled_h = fsz * 0.75;
        const single_w = @as(f32, @floatFromInt(countUtf8Cols(trimmed))) * scaled_h;
        if (single_w <= cb_w) return false;

        let words: [64][]const u8 = [""; 64];
        let word_n: usize = 0;
        let it = std.mem.tokenizeScalar(u8, trimmed, ' ');
        while (w := it.next()) {
            if (word_n >= 64) break;
            words[word_n] = w;
            word_n += 1;
        }
        if (word_n < 2) return false;

        const line_h = @max(scaled_h, style.resolvedLineHeight());
        const mw = @as(u32, @intFromFloat(@max(1.0, @ceil(cb_w))));
        const mh = @as(u32, @intFromFloat(@max(1.0, @ceil(line_h))));
        const ma_opt = buildComposedMaskAlpha(canvas.allocator, doc, doc_url, mw, mh, style);
        if (ma_opt == null) return false;
        const ma = ma_opt.?;
        defer unsafe { canvas.allocator.free(ma); }

        const base_fill = if (style.has_text_fill_color) style.text_fill_color else style.color;
        const txt_color = if (eff_op < 1.0) scaleColorAlpha(base_fill, eff_op) else base_fill;
        const origin_x = @as(i32, @intFromFloat(@floor(r.x)));
        const vert_pad = @max(0.0, (line_h - scaled_h) * 0.5);

        let line_idx: usize = 0;
        let wi: usize = 0;
        while (wi < word_n) {
            const line_start = wi;
            let line_cols = countUtf8Cols(words[wi]);
            wi += 1;
            while (wi < word_n) {
                const next_cols = countUtf8Cols(words[wi]);
                const cand_w = @as(f32, @floatFromInt(line_cols + 1 + next_cols)) * scaled_h;
                if (cand_w <= cb_w) {
                    line_cols += 1 + next_cols;
                    wi += 1;
                } else {
                    break;
                }
            }
            const ly = r.y + @as(f32, @floatFromInt(line_idx)) * line_h;
            canvas.pushMaskLayer(CanvasMaskLayer{
                origin_x: origin_x,
                origin_y: @as(i32, @intFromFloat(@floor(ly))),
                width: mw,
                height: mh,
                alpha: ma,
            });
            if (txt_color.a > 0) {
                let lx = r.x;
                let k = line_start;
                while (k < wi) : (k += 1) {
                    canvas.drawScaledTextClipped(lx, ly + vert_pad, words[k], scaled_h, txt_color, clip);
                    lx += @as(f32, @floatFromInt(countUtf8Cols(words[k]) + 1)) * scaled_h;
                }
            }
            canvas.popMaskLayer();
            line_idx += 1;
        }
        return true;
    } else {
        * = canvas; * = doc; * = styles; * = rects; * = node_id; * = r; * = style; * = doc_url; * = clip; * = eff_op;
        return false;
    }
}


pub fn applyUrlClipPathBackdropInvert(
    canvas: *Canvas,
    backdrop_src: (*const Canvas)?,
    doc: *const Document,
    styles: []const ComputedStyle,
    r: Rect,
    style: *const ComputedStyle,
    is_self_visible: bool,
    active_clip: ClipRect?,
) {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        let bf_inv: f32 = 0.0;
        let bfi: usize = 0;
        while (bfi < @as(usize, style.backdrop_filter_chain.count)) : (bfi += 1) {
            if (style.backdrop_filter_chain.ops[bfi].kind == FilterOpKind.Invert) {
                bf_inv = style.backdrop_filter_chain.ops[bfi].amount;
                break;
            }
        }
        if (is_self_visible && bf_inv > 0.0 && style.clip_path.url_id.len > 0) {
            const bf_src = backdrop_src ?? canvas;
            const box_clip = ClipRect.fromRect(r);
            const bf_clip: ClipRect = if (cc := active_clip) cc.intersect(box_clip) else box_clip;
            let cp_id: NodeId = NULL_NODE;
            let si: usize = 1;
            while (si < doc.nodes.items.len) : (si += 1) {
                const sn = &doc.nodes.items[si];
                if (sn.node_type == NodeType.Element && sn.hasTag("clipPath")) {
                    if (id_attr := sn.getAttribute("id")) {
                        if (std.mem.eql(u8, id_attr, style.clip_path.url_id)) {
                            cp_id = @as(NodeId, @intCast(si));
                            break;
                        }
                    }
                }
            }
            if (cp_id != NULL_NODE) {
                let child = doc.nodes.items[cp_id].first_child;
                while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
                    const cnode = &doc.nodes.items[child];
                    if (cnode.node_type == NodeType.Element && cnode.hasTag("text")) {
                        let tx: f32 = 0.0;
                        let ty: f32 = 0.0;
                        let font_sz: f32 = 16.0;
                        if (a := cnode.getAttribute("x")) {
                            if (v := parseSvgNum(a)) tx = v;
                        }
                        if (a := cnode.getAttribute("y")) {
                            if (v := parseSvgNum(a)) ty = v;
                        }
                        if (a := cnode.getAttribute("font-size")) {
                            if (std.ascii.endsWithIgnoreCase(a, "rem")) {
                                if (v := parseSvgNum(a[0 .. a.len - 3])) {
                                    if (v > 0.0) font_sz = v * 16.0;
                                }
                            } else if (std.ascii.endsWithIgnoreCase(a, "em")) {
                                if (v := parseSvgNum(a[0 .. a.len - 2])) {
                                    if (v > 0.0) font_sz = v * 16.0;
                                }
                            } else if (v := parseSvgNum(a)) {
                                if (v > 0.0) font_sz = v;
                            }
                        } else if (@as(usize, child) < styles.len && styles[child].font_size_px > 0.0) {
                            font_sz = styles[child].font_size_px;
                        }
                        let txt_buf: [512]u8 = undefined;
                        const txt = collectNodeTextContent(doc, child, &txt_buf);
                        if (txt.len > 0) {
                            const sx = r.x + tx;
                            const sy_top = r.y + ty - font_sz * 0.8;
                            * = bf_src;
                            canvas.invertScaledTextClipped(sx, sy_top, txt, font_sz * 0.8, bf_inv, bf_clip);
                        }
                    }
                    child = cnode.next_sibling;
                }
            }
        }
    } else {
        * = canvas;
        * = backdrop_src;
        * = doc;
        * = styles;
        * = r;
        * = style;
        * = is_self_visible;
        * = active_clip;
    }
}


pub fn paintSvgElementNode(
    canvas: *Canvas,
    doc: *const Document,
    styles: []const ComputedStyle,
    node_id: NodeId,
    node: *const NodeData,
    style: *const ComputedStyle,
    r: Rect,
    effective_paint_style: ResolvedPaintStyle,
    active_clip: ClipRect?,
    child_clip: ClipRect?,
): u8 {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        if (node.hasTag("use")) {
            let href_opt = node.getAttribute("href");
            if (href_opt == null) {
                href_opt = node.getAttribute("xlink:href");
            }
            if (href := href_opt) {
                const t = std.mem.trim(u8, href, " \t\r\n");
                let use_fill = effective_paint_style.bg_color;
                if (use_fill.a == 0) {
                    if (style.has_fill_current_color) {
                        use_fill = style.color;
                    } else {
                        use_fill = CssColor.rgb(0, 0, 0);
                    }
                }
                use_fill = resolveSvgElementFill(doc, node, node_id, styles, use_fill, style.color);
                if (t.len > 1 && t[0] == '#') {
                    const target_id = findNodeById(doc, t[1..]);
                    if (target_id != NULL_NODE) {
                        paintSvgContainerRef(canvas, doc, styles, target_id, r.x, r.y, r.width, r.height, use_fill, style.color, active_clip, 0);
                    }
                } else if (hash_pos := std.mem.indexOfScalar(u8, t, '#')) {
                    if (hash_pos > 0 && hash_pos + 1 < t.len) {
                        paintExternalSvgUse(canvas, t[0..hash_pos], t[hash_pos + 1 ..], r.x, r.y, r.width, r.height, use_fill, style.color, active_clip, 0);
                    }
                }
            }
            return 1;
        } else if (node.hasTag("svg")) {
            let svg_r = Rect{ x: r.x, y: r.y, width: r.width, height: r.height, visible: r.visible };
            const eff_zoom = style.parent_zoom * style.zoom;
            if (eff_zoom != 1.0 && std.math.isFinite(eff_zoom) && eff_zoom > 0.0) {
                const has_css_w = !style.width.is_auto && !style.width.is_none && !style.width.is_calc && style.width.length.unit == CssUnit.Px;
                const has_css_h = !style.height.is_auto && !style.height.is_none && !style.height.is_calc && style.height.length.unit == CssUnit.Px;
                if (!has_css_w && !has_css_h) {
                    svg_r.width *= eff_zoom;
                    svg_r.height *= eff_zoom;
                } else if (!has_css_w && node.getAttribute("width") != null) {
                    svg_r.width *= eff_zoom;
                } else if (!has_css_h && node.getAttribute("height") != null) {
                    svg_r.height *= eff_zoom;
                }
            }
            canvas.paintBoxClipped(svg_r, effective_paint_style, active_clip);
            let svg_fill = CssColor.rgb(0, 0, 0);
            if (style.has_fill_current_color) {
                svg_fill = style.color;
            }
            paintSvgContainerRef(canvas, doc, styles, node_id, svg_r.x, svg_r.y, svg_r.width, svg_r.height, svg_fill, style.color, child_clip, 0);
            return 2;
        } else if (node.hasTag("path")) {
            if (d_attr := node.getAttribute("d")) {
                let path_fill = effective_paint_style.bg_color;
                if (path_fill.a == 0) path_fill = CssColor.rgb(0, 0, 0);
                paintSvgPath(canvas, d_attr, r.x, r.y, 0.0, 0.0, 1.0, path_fill, active_clip);
            }
            return 1;
        }
        return 0;
    } else {
        * = canvas;
        * = doc;
        * = styles;
        * = node_id;
        * = node;
        * = style;
        * = r;
        * = effective_paint_style;
        * = active_clip;
        * = child_clip;
        return 0;
    }
}

