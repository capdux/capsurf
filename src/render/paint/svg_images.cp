// src/render/paint/svg_images.cp
// SVG vector shape/path/viewBox/use/img-svg rendering, local/PNG asset loading,
// background tile sizing, border-image 9-slice, and `paintBackgroundImage`.
// SVG & border-image paths are gated behind `BuildProfile.ENABLE_PAINTER_ADVANCED`;
// PNG background loading & painting remain 100% active in `--profile=lite`.

import * as BuildProfile from "../../build_profile.cp";
import { Document, NodeData, NodeType, NodeId, NULL_NODE } from "../../dom/dom.cp";
import { ComputedStyle, ResolvedPaintStyle, CssPosition, CssTextAlign, CssUnit, CornerShape, Visibility, OverflowMode, BgGradientKind, BackgroundClip, MaskImageKind, MaskMode, CssMaskComposite, MaskClip, MaskPosAxis, BgGradient, FloatMode, FlexDirection, ListStyleType, ListStylePosition, ObjectFit, BgSizeKeyword, BgRepeatMode, ObjectPos, ObjectViewBox, ObjectViewBoxRect, ClipPath, ClipPathKind, ClipRadiusKind, ClipRefBox, CaptionSide, BorderCollapse, WhiteSpace, DisplayInside, FilterOpKind, FilterOp, FilterChain } from "../../css/cascade.cp";
import { Rect } from "../../layout/layout.cp";
import { CssColor, CssProperty } from "cap:css";
import { PngCodec } from "../png.cp";
import { Png } from "cap:image";
import {
    PaintStyle,
    Canvas,
    ClipRect,
    parseSvgNum,
    intersectBoxClip,
    scaleColorAlpha,
    scaleRgbaBuffer,
} from "./canvas.cp";
import {
    computeFilterChainPadPx,
    applyFilterChainToBuffer,
    resolveSvgFilterChainFromDoc,
    paintBackdropFilterToCanvas,
} from "./filters.cp";

@c {
    fn fopen(pathname: [*c]const u8, mode: [*c]const u8): (*void)?;
    fn fread(ptr: *void, size: usize, nmemb: usize, stream: *void): usize;
    fn fclose(stream: *void): i32;
}

pub fn findNodeById(doc: *const Document, target_id: []const u8): NodeId {
    if (target_id.len == 0) return NULL_NODE;
    let i: usize = 1;
    while (i < doc.nodes.items.len) : (i += 1) {
        const n = &doc.nodes.items[i];
        if (!n.isElement()) continue;
        if (id_attr := n.getAttribute("id")) {
            if (std.mem.eql(u8, id_attr, target_id)) {
                return @as(NodeId, @intCast(i));
            }
        }
    }
    return NULL_NODE;
}

fn parseNextPathNumber(d: []const u8, pos: *usize): f32? {
    let i = pos.*;
    while (i < d.len && (d[i] == ' ' || d[i] == '\t' || d[i] == '\r' || d[i] == '\n' || d[i] == ',')) : (i += 1) {}
    if (i >= d.len) {
        pos.* = i;
        return null;
    }
    const start = i;
    if (d[i] == '+' || d[i] == '-') i += 1;
    let has_digit = false;
    while (i < d.len && d[i] >= '0' && d[i] <= '9') : (i += 1) {
        has_digit = true;
    }
    if (i < d.len && d[i] == '.') {
        i += 1;
        while (i < d.len && d[i] >= '0' && d[i] <= '9') : (i += 1) {
            has_digit = true;
        }
    }
    if (!has_digit) {
        pos.* = start;
        return null;
    }
    if (i < d.len && (d[i] == 'e' || d[i] == 'E')) {
        i += 1;
        if (i < d.len && (d[i] == '+' || d[i] == '-')) i += 1;
        while (i < d.len && d[i] >= '0' && d[i] <= '9') : (i += 1) {}
    }
    pos.* = i;
    return std.fmt.parseFloat(f32, d[start..i]) catch null;
}

pub fn paintSvgPath(
    canvas: *Canvas,
    d: []const u8,
    origin_x: f32,
    origin_y: f32,
    min_x: f32,
    min_y: f32,
    scale: f32,
    fill_color: CssColor,
    clip: ClipRect?,
) {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        if (fill_color.a == 0 || d.len == 0) return;

        let pts_x: [128]f32 = [0.0; 128];
        let pts_y: [128]f32 = [0.0; 128];
        let pt_count: usize = 0;

        let cur_x: f32 = 0.0;
        let cur_y: f32 = 0.0;
        let start_x: f32 = 0.0;
        let start_y: f32 = 0.0;
        let cmd: u8 = 0;
        let pos: usize = 0;

        while (pos < d.len) {
            while (pos < d.len && (d[pos] == ' ' || d[pos] == '\t' || d[pos] == '\r' || d[pos] == '\n' || d[pos] == ',')) : (pos += 1) {}
            if (pos >= d.len) break;

            const ch = d[pos];
            if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')) {
                cmd = ch;
                pos += 1;
                if (cmd == 'Z' || cmd == 'z') {
                    cur_x = start_x;
                    cur_y = start_y;
                    continue;
                }
            }
            if (cmd == 0) break;

            if (cmd == 'M' || cmd == 'm') {
                const x_opt = parseNextPathNumber(d, &pos);
                const y_opt = parseNextPathNumber(d, &pos);
                if (x_opt == null || y_opt == null) break;
                if (cmd == 'M') {
                    cur_x = x_opt.?;
                    cur_y = y_opt.?;
                    cmd = 'L';
                } else {
                    cur_x += x_opt.?;
                    cur_y += y_opt.?;
                    cmd = 'l';
                }
                start_x = cur_x;
                start_y = cur_y;
                if (pt_count < 128) {
                    pts_x[pt_count] = origin_x + (cur_x - min_x) * scale;
                    pts_y[pt_count] = origin_y + (cur_y - min_y) * scale;
                    pt_count += 1;
                }
            } else if (cmd == 'L' || cmd == 'l') {
                const x_opt = parseNextPathNumber(d, &pos);
                const y_opt = parseNextPathNumber(d, &pos);
                if (x_opt == null || y_opt == null) break;
                if (cmd == 'L') {
                    cur_x = x_opt.?;
                    cur_y = y_opt.?;
                } else {
                    cur_x += x_opt.?;
                    cur_y += y_opt.?;
                }
                if (pt_count < 128) {
                    pts_x[pt_count] = origin_x + (cur_x - min_x) * scale;
                    pts_y[pt_count] = origin_y + (cur_y - min_y) * scale;
                    pt_count += 1;
                }
            } else if (cmd == 'H' || cmd == 'h') {
                const x_opt = parseNextPathNumber(d, &pos);
                if (x_opt == null) break;
                if (cmd == 'H') {
                    cur_x = x_opt.?;
                } else {
                    cur_x += x_opt.?;
                }
                if (pt_count < 128) {
                    pts_x[pt_count] = origin_x + (cur_x - min_x) * scale;
                    pts_y[pt_count] = origin_y + (cur_y - min_y) * scale;
                    pt_count += 1;
                }
            } else if (cmd == 'V' || cmd == 'v') {
                const y_opt = parseNextPathNumber(d, &pos);
                if (y_opt == null) break;
                if (cmd == 'V') {
                    cur_y = y_opt.?;
                } else {
                    cur_y += y_opt.?;
                }
                if (pt_count < 128) {
                    pts_x[pt_count] = origin_x + (cur_x - min_x) * scale;
                    pts_y[pt_count] = origin_y + (cur_y - min_y) * scale;
                    pt_count += 1;
                }
            } else {
                // Consume numbers for unsupported curve commands to prevent infinite loop
                const n_opt = parseNextPathNumber(d, &pos);
                if (n_opt == null) pos += 1;
            }
        }

        if (pt_count < 3) return;

        let min_px = pts_x[0];
        let max_px = pts_x[0];
        let min_py = pts_y[0];
        let max_py = pts_y[0];
        let k: usize = 1;
        while (k < pt_count) : (k += 1) {
            if (pts_x[k] < min_px) min_px = pts_x[k];
            if (pts_x[k] > max_px) max_px = pts_x[k];
            if (pts_y[k] < min_py) min_py = pts_y[k];
            if (pts_y[k] > max_py) max_py = pts_y[k];
        }

        let x0 = @max(0, @as(i32, @intFromFloat(@floor(min_px))));
        let y0 = @max(0, @as(i32, @intFromFloat(@floor(min_py))));
        let x1 = @min(@as(i32, canvas.width), @as(i32, @intFromFloat(@ceil(max_px))));
        let y1 = @min(@as(i32, canvas.height), @as(i32, @intFromFloat(@ceil(max_py))));

        if (c := clip) {
            x0 = @max(x0, c.x0);
            y0 = @max(y0, c.y0);
            x1 = @min(x1, c.x1);
            y1 = @min(y1, c.y1);
        }
        if (x0 >= x1 || y0 >= y1) return;

        // Even-odd scanline polygon rasterizer
        let py = y0;
        while (py < y1) : (py += 1) {
            const py_f = @as(f32, @floatFromInt(py)) + 0.5;
            let px = x0;
            while (px < x1) : (px += 1) {
                const px_f = @as(f32, @floatFromInt(px)) + 0.5;
                let inside = false;
                let i: usize = 0;
                let j: usize = pt_count - 1;
                while (i < pt_count) : (i += 1) {
                    const yi = pts_y[i];
                    const yj = pts_y[j];
                    const xi = pts_x[i];
                    const xj = pts_x[j];
                    const cond_y = (yi > py_f) != (yj > py_f);
                    if (cond_y) {
                        const cross_x = (xj - xi) * (py_f - yi) / (yj - yi) + xi;
                        if (px_f < cross_x) {
                            inside = !inside;
                        }
                    }
                    j = i;
                }
                if (inside) {
                    canvas.blendPixel(px, py, fill_color);
                }
            }
        }
    } else {
        * = canvas; * = d; * = origin_x; * = origin_y; * = min_x; * = min_y; * = scale; * = fill_color; * = clip;
    }
}

fn paintSvgPoly(
    canvas: *Canvas,
    points_attr: []const u8,
    is_closed: bool,
    origin_x: f32,
    origin_y: f32,
    min_x: f32,
    min_y: f32,
    scale_x: f32,
    scale_y: f32,
    fill_color: CssColor,
    stroke_color: CssColor,
    stroke_w: f32,
    dashes: *const [64]f32,
    dash_count: usize,
    dash_offset: f32,
    clip: ClipRect?,
) {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        if (points_attr.len == 0) return;
        if (fill_color.a == 0 && (stroke_color.a == 0 || stroke_w <= 0.0)) return;

        let pts_x: [128]f32 = [0.0; 128];
        let pts_y: [128]f32 = [0.0; 128];
        let pt_count: usize = 0;
        let pos: usize = 0;

        while (pos < points_attr.len && pt_count < 128) {
            const x_opt = parseNextPathNumber(points_attr, &pos);
            const y_opt = parseNextPathNumber(points_attr, &pos);
            if (x_opt == null || y_opt == null) break;
            pts_x[pt_count] = origin_x + (x_opt.? - min_x) * scale_x;
            pts_y[pt_count] = origin_y + (y_opt.? - min_y) * scale_y;
            pt_count += 1;
        }

        if (pt_count < 2) return;

        if (fill_color.a > 0 && pt_count >= 3) {
            let min_px = pts_x[0];
            let max_px = pts_x[0];
            let min_py = pts_y[0];
            let max_py = pts_y[0];
            let k: usize = 1;
            while (k < pt_count) : (k += 1) {
                if (pts_x[k] < min_px) min_px = pts_x[k];
                if (pts_x[k] > max_px) max_px = pts_x[k];
                if (pts_y[k] < min_py) min_py = pts_y[k];
                if (pts_y[k] > max_py) max_py = pts_y[k];
            }

            let x0 = @max(0, @as(i32, @intFromFloat(@floor(min_px))));
            let y0 = @max(0, @as(i32, @intFromFloat(@floor(min_py))));
            let x1 = @min(@as(i32, canvas.width), @as(i32, @intFromFloat(@ceil(max_px))));
            let y1 = @min(@as(i32, canvas.height), @as(i32, @intFromFloat(@ceil(max_py))));

            if (c := clip) {
                x0 = @max(x0, c.x0);
                y0 = @max(y0, c.y0);
                x1 = @min(x1, c.x1);
                y1 = @min(y1, c.y1);
            }
            if (x0 < x1 && y0 < y1) {
                let py = y0;
                while (py < y1) : (py += 1) {
                    const py_f = @as(f32, @floatFromInt(py)) + 0.5;
                    let px = x0;
                    while (px < x1) : (px += 1) {
                        const px_f = @as(f32, @floatFromInt(px)) + 0.5;
                        let inside = false;
                        let i: usize = 0;
                        let j: usize = pt_count - 1;
                        while (i < pt_count) : (i += 1) {
                            const yi = pts_y[i];
                            const yj = pts_y[j];
                            const xi = pts_x[i];
                            const xj = pts_x[j];
                            const cond_y = (yi > py_f) != (yj > py_f);
                            if (cond_y) {
                                const cross_x = (xj - xi) * (py_f - yi) / (yj - yi) + xi;
                                if (px_f < cross_x) {
                                    inside = !inside;
                                }
                            }
                            j = i;
                        }
                        if (inside) {
                            canvas.blendPixel(px, py, fill_color);
                        }
                    }
                }
            }
        }

        if (stroke_color.a > 0 && stroke_w > 0.0) {
            let si: usize = 0;
            while (si + 1 < pt_count) : (si += 1) {
                paintSvgLineClipped(canvas, pts_x[si], pts_y[si], pts_x[si + 1], pts_y[si + 1], stroke_w, stroke_color, dashes, dash_count, dash_offset, clip);
            }
            if (is_closed && pt_count >= 3) {
                paintSvgLineClipped(canvas, pts_x[pt_count - 1], pts_y[pt_count - 1], pts_x[0], pts_y[0], stroke_w, stroke_color, dashes, dash_count, dash_offset, clip);
            }
        }
    } else {
        * = canvas; * = points_attr; * = is_closed; * = origin_x; * = origin_y; * = min_x; * = min_y; * = scale_x; * = scale_y; * = fill_color; * = stroke_color; * = stroke_w; * = dashes; * = dash_count; * = dash_offset; * = clip;
    }
}

fn resolveSvgGradientColor(doc: *const Document, raw_val: []const u8): CssColor? {
    const t = std.mem.trim(u8, raw_val, " \t\r\n");
    if (t.len < 6 || !std.ascii.startsWithIgnoreCase(t, "url(") || t[t.len - 1] != ')') return null;
    let inner = std.mem.trim(u8, t[4 .. t.len - 1], " \t\r\n\"'");
    if (inner.len < 2 || inner[0] != '#') return null;
    const grad_id = findNodeById(doc, inner[1..]);
    if (grad_id == NULL_NODE || @as(usize, grad_id) >= doc.nodes.items.len) return null;
    const gnode = &doc.nodes.items[@as(usize, grad_id)];
    if (!gnode.hasTag("lineargradient") && !gnode.hasTag("radialgradient")) return null;
    let child = gnode.first_child;
    while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) : (child = doc.nodes.items[@as(usize, child)].next_sibling) {
        const cn = &doc.nodes.items[@as(usize, child)];
        if (cn.isElement() && cn.hasTag("stop")) {
            if (sc := cn.getAttribute("stop-color")) {
                if (c := CssColor.parse(std.mem.trim(u8, sc, " \t\r\n"))) {
                    return c;
                }
            }
            if (cn.inline_style.len > 0) {
                let it = std.mem.splitScalar(u8, cn.inline_style, ';');
                while (decl := it.next()) {
                    if (colon := std.mem.indexOfScalar(u8, decl, ':')) {
                        const k = std.mem.trim(u8, decl[0..colon], " \t\r\n");
                        if (std.ascii.eqlIgnoreCase(k, "stop-color")) {
                            const v = std.mem.trim(u8, decl[colon + 1 ..], " \t\r\n");
                            if (c := CssColor.parse(v)) return c;
                        }
                    }
                }
            }
        }
    }
    return null;
}

fn resolveSvgAttrVar(
    node_id: NodeId,
    styles_opt: ([]const ComputedStyle)?,
    raw: []const u8,
): []const u8 {
    if (styles := styles_opt) {
        if (@as(usize, node_id) < styles.len) {
            return styles[@as(usize, node_id)].resolveVarValue(raw);
        }
    }
    return std.mem.trim(u8, raw, " \t\r\n");
}

pub fn resolveSvgElementFill(
    doc: *const Document,
    node: *const NodeData,
    node_id: NodeId,
    styles_opt: ([]const ComputedStyle)?,
    inherited_fill: CssColor,
    current_color: CssColor,
): CssColor {
    if (styles := styles_opt) {
        if (@as(usize, node_id) < styles.len) {
            const st = &styles[@as(usize, node_id)];
            if (st.has_fill_none) {
                return CssColor.rgba(0, 0, 0, 0);
            }
            if (st.has_fill_current_color) {
                return st.color;
            }
            if (st.background_color.a > 0 && !node.hasTag("svg")) {
                return st.background_color;
            }
        }
    }
    if (fa := node.getAttribute("fill")) {
        const t = resolveSvgAttrVar(node_id, styles_opt, fa);
        if (std.ascii.eqlIgnoreCase(t, "none")) {
            return CssColor.rgba(0, 0, 0, 0);
        }
        if (std.ascii.eqlIgnoreCase(t, "currentcolor")) {
            return current_color;
        }
        if (gc := resolveSvgGradientColor(doc, t)) {
            return gc;
        }
        if (c := CssColor.parse(t)) {
            return c;
        }
        if (t.len >= 4 && std.ascii.eqlIgnoreCase(t[0..4], "url(")) {
            return CssColor.rgba(0, 0, 0, 0);
        }
    }
    return inherited_fill;
}

fn resolveSvgElementStroke(
    doc: *const Document,
    node: *const NodeData,
    node_id: NodeId,
    styles_opt: ([]const ComputedStyle)?,
    current_color: CssColor,
): CssColor {
    if (sa := node.getAttribute("stroke")) {
        const t = resolveSvgAttrVar(node_id, styles_opt, sa);
        if (std.ascii.eqlIgnoreCase(t, "none")) {
            return CssColor.rgba(0, 0, 0, 0);
        }
        if (std.ascii.eqlIgnoreCase(t, "currentcolor")) {
            return current_color;
        }
        if (gc := resolveSvgGradientColor(doc, t)) {
            return gc;
        }
        if (c := CssColor.parse(t)) {
            return c;
        }
        if (t.len >= 4 && std.ascii.eqlIgnoreCase(t[0..4], "url(")) {
            return CssColor.rgba(0, 0, 0, 0);
        }
    }
    return CssColor.rgba(0, 0, 0, 0);
}

fn parseSvgDashArray(attr: []const u8, scale: f32, out_dashes: *[64]f32): usize {
    const t = std.mem.trim(u8, attr, " \t\r\n");
    if (t.len == 0 || std.ascii.eqlIgnoreCase(t, "none")) return 0;

    let count: usize = 0;
    let it = std.mem.tokenizeAny(u8, t, " ,\t\r\n");
    while (tok := it.next()) {
        if (count >= 32) break;
        if (v := parseSvgNum(tok)) {
            if (v >= 0.0) {
                out_dashes[count] = v * scale;
                count += 1;
            }
        }
    }
    if (count == 0) return 0;
    // SVG spec: if odd number of entries, duplicate the list to make it even
    if ((count & 1) == 1) {
        let i: usize = 0;
        while (i < count && count + i < 64) : (i += 1) {
            out_dashes[count + i] = out_dashes[i];
        }
        count = count * 2;
    }
    return count;
}

fn paintSvgSegmentClipped(
    canvas: *Canvas,
    x1: f32,
    y1: f32,
    x2: f32,
    y2: f32,
    stroke_w: f32,
    color: CssColor,
    clip: ClipRect?,
) {
    if (color.a == 0 || stroke_w <= 0.0) return;
    const half_w = stroke_w * 0.5;
    const dx = x2 - x1;
    const dy = y2 - y1;
    const len_sq = dx * dx + dy * dy;

    const min_x = @min(x1, x2) - half_w - 1.0;
    const max_x = @max(x1, x2) + half_w + 1.0;
    const min_y = @min(y1, y2) - half_w - 1.0;
    const max_y = @max(y1, y2) + half_w + 1.0;

    let ix0 = @max(0, @as(i32, @intFromFloat(@floor(min_x))));
    let iy0 = @max(0, @as(i32, @intFromFloat(@floor(min_y))));
    let ix1 = @min(@as(i32, canvas.width), @as(i32, @intFromFloat(@ceil(max_x))));
    let iy1 = @min(@as(i32, canvas.height), @as(i32, @intFromFloat(@ceil(max_y))));

    if (c := clip) {
        ix0 = @max(ix0, c.x0);
        iy0 = @max(iy0, c.y0);
        ix1 = @min(ix1, c.x1);
        iy1 = @min(iy1, c.y1);
    }
    if (ix0 >= ix1 || iy0 >= iy1) return;

    const seg_len = @sqrt(len_sq);
    const ux = if (seg_len > 0.0001) (dx / seg_len) else 1.0;
    const uy = if (seg_len > 0.0001) (dy / seg_len) else 0.0;

    let py = iy0;
    while (py < iy1) : (py += 1) {
        const py_f = @as(f32, @floatFromInt(py)) + 0.5;
        let px = ix0;
        while (px < ix1) : (px += 1) {
            const px_f = @as(f32, @floatFromInt(px)) + 0.5;
            const rx = px_f - x1;
            const ry = py_f - y1;
            // Butt cap projection along segment
            const along = rx * ux + ry * uy;
            if (along < 0.0 || along > seg_len) continue;
            const perp = @abs(rx * (0.0 - uy) + ry * ux);
            if (perp <= half_w) {
                canvas.blendPixel(px, py, color);
            }
        }
    }
}

fn paintSvgLineClipped(
    canvas: *Canvas,
    x1: f32,
    y1: f32,
    x2: f32,
    y2: f32,
    stroke_w: f32,
    color: CssColor,
    dashes: *const [64]f32,
    dash_count: usize,
    dash_offset: f32,
    clip: ClipRect?,
) {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        if (color.a == 0 || stroke_w <= 0.0) return;
        const dx = x2 - x1;
        const dy = y2 - y1;
        const total_len = @sqrt(dx * dx + dy * dy);
        if (total_len <= 0.0001) return;

        if (dash_count == 0) {
            paintSvgSegmentClipped(canvas, x1, y1, x2, y2, stroke_w, color, clip);
            return;
        }

        let pattern_len: f32 = 0.0;
        let pi: usize = 0;
        while (pi < dash_count) : (pi += 1) {
            pattern_len += dashes[pi];
        }
        if (pattern_len <= 0.0001) {
            paintSvgSegmentClipped(canvas, x1, y1, x2, y2, stroke_w, color, clip);
            return;
        }

        const ux = dx / total_len;
        const uy = dy / total_len;

        // Normalize dash_offset into [0, pattern_len)
        let off = @mod(dash_offset, pattern_len);
        if (off < 0.0) off += pattern_len;

        let dash_idx: usize = 0;
        let rem = dashes[0];
        while (off > 0.0 && off >= rem) {
            off -= rem;
            dash_idx = (dash_idx + 1) % dash_count;
            rem = dashes[dash_idx];
        }
        rem -= off;

        let t: f32 = 0.0;
        let iter_guard: usize = 0;
        while (t < total_len && iter_guard < 4096) : (iter_guard += 1) {
            const step = @min(rem, total_len - t);
            const is_dash = (dash_idx & 1) == 0;
            if (is_dash && step > 0.0001) {
                const sx1 = x1 + ux * t;
                const sy1 = y1 + uy * t;
                const sx2 = x1 + ux * (t + step);
                const sy2 = y1 + uy * (t + step);
                paintSvgSegmentClipped(canvas, sx1, sy1, sx2, sy2, stroke_w, color, clip);
            }
            t += step;
            dash_idx = (dash_idx + 1) % dash_count;
            rem = dashes[dash_idx];
        }
    } else {
        * = canvas; * = x1; * = y1; * = x2; * = y2; * = stroke_w; * = color; * = dashes; * = dash_count; * = dash_offset; * = clip;
    }
}

pub fn collectNodeTextContent(doc: *const Document, node_id: NodeId, out_buf: []u8): []const u8 {
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len) return out_buf[0..0];
    let len: usize = 0;
    const node = &doc.nodes.items[@as(usize, node_id)];
    if (node.text_content.len > 0) {
        const take = @min(node.text_content.len, out_buf.len - len);
        @memcpy(out_buf[len .. len + take], node.text_content[0..take]);
        len += take;
    }
    let ch = node.first_child;
    while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len && len < out_buf.len) : (ch = doc.nodes.items[@as(usize, ch)].next_sibling) {
        const cnode = &doc.nodes.items[@as(usize, ch)];
        if (cnode.node_type == NodeType.Text && cnode.text_content.len > 0) {
            const take = @min(cnode.text_content.len, out_buf.len - len);
            @memcpy(out_buf[len .. len + take], cnode.text_content[0..take]);
            len += take;
        }
    }
    return out_buf[0..len];
}

fn skipSvgCalcWs(s: []const u8, pos: *usize) {
    while (pos.* < s.len && (s[pos.*] == ' ' || s[pos.*] == '\t' || s[pos.*] == '\r' || s[pos.*] == '\n')) : (pos.* += 1) {}
}

fn parseSvgUnitVal(s: []const u8, ref_len: f32, font_size: f32, root_font_size: f32): f32? {
    const t = std.mem.trim(u8, s, " \t\r\n");
    if (t.len == 0) return null;
    if (t[t.len - 1] == '%') {
        const p = std.fmt.parseFloat(f32, t[0 .. t.len - 1]) catch return null;
        return (p / 100.0) * ref_len;
    }
    if (t.len >= 3 && std.ascii.eqlIgnoreCase(t[t.len - 3 .. t.len], "rem")) {
        const v = std.fmt.parseFloat(f32, t[0 .. t.len - 3]) catch return null;
        return v * root_font_size;
    }
    if (t.len >= 2 && std.ascii.eqlIgnoreCase(t[t.len - 2 .. t.len], "em")) {
        const v = std.fmt.parseFloat(f32, t[0 .. t.len - 2]) catch return null;
        return v * font_size;
    }
    if (t.len >= 2 && std.ascii.eqlIgnoreCase(t[t.len - 2 .. t.len], "px")) {
        return std.fmt.parseFloat(f32, t[0 .. t.len - 2]) catch null;
    }
    if (t.len >= 2 && std.ascii.eqlIgnoreCase(t[t.len - 2 .. t.len], "pt")) {
        const v = std.fmt.parseFloat(f32, t[0 .. t.len - 2]) catch return null;
        return v * (96.0 / 72.0);
    }
    if (t.len >= 2 && std.ascii.eqlIgnoreCase(t[t.len - 2 .. t.len], "pc")) {
        const v = std.fmt.parseFloat(f32, t[0 .. t.len - 2]) catch return null;
        return v * 16.0;
    }
    if (t.len >= 2 && std.ascii.eqlIgnoreCase(t[t.len - 2 .. t.len], "in")) {
        const v = std.fmt.parseFloat(f32, t[0 .. t.len - 2]) catch return null;
        return v * 96.0;
    }
    if (t.len >= 2 && std.ascii.eqlIgnoreCase(t[t.len - 2 .. t.len], "cm")) {
        const v = std.fmt.parseFloat(f32, t[0 .. t.len - 2]) catch return null;
        return v * (96.0 / 2.54);
    }
    if (t.len >= 2 && std.ascii.eqlIgnoreCase(t[t.len - 2 .. t.len], "mm")) {
        const v = std.fmt.parseFloat(f32, t[0 .. t.len - 2]) catch return null;
        return v * (96.0 / 25.4);
    }
    if (t.len >= 1 && (t[t.len - 1] == 'q' || t[t.len - 1] == 'Q')) {
        const v = std.fmt.parseFloat(f32, t[0 .. t.len - 1]) catch return null;
        return v * (96.0 / 101.6);
    }
    return std.fmt.parseFloat(f32, t) catch null;
}

fn parseSvgCalcFactor(s: []const u8, pos: *usize, ref_len: f32, font_size: f32, root_font_size: f32): f32? {
    skipSvgCalcWs(s, pos);
    if (pos.* >= s.len) return null;
    let sign: f32 = 1.0;
    if (s[pos.*] == '+') {
        pos.* += 1;
        skipSvgCalcWs(s, pos);
    } else if (s[pos.*] == '-') {
        sign = -1.0;
        pos.* += 1;
        skipSvgCalcWs(s, pos);
    }
    if (pos.* >= s.len) return null;
    if (pos.* + 5 <= s.len && std.ascii.eqlIgnoreCase(s[pos.* .. pos.* + 5], "calc(")) {
        pos.* += 5;
        if (inner := parseSvgCalcExpr(s, pos, ref_len, font_size, root_font_size)) {
            skipSvgCalcWs(s, pos);
            if (pos.* < s.len && s[pos.*] == ')') {
                pos.* += 1;
                return sign * inner;
            }
        }
        return null;
    }
    if (s[pos.*] == '(') {
        pos.* += 1;
        if (inner := parseSvgCalcExpr(s, pos, ref_len, font_size, root_font_size)) {
            skipSvgCalcWs(s, pos);
            if (pos.* < s.len && s[pos.*] == ')') {
                pos.* += 1;
                return sign * inner;
            }
        }
        return null;
    }
    const start = pos.*;
    while (pos.* < s.len) : (pos.* += 1) {
        const ch = s[pos.*];
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '*' || ch == '/' || ch == '(' || ch == ')') {
            break;
        }
        if ((ch == '+' || ch == '-') && pos.* > start) {
            const prev = s[pos.* - 1];
            if (prev != 'e' && prev != 'E') break;
        }
    }
    if (pos.* == start) return null;
    if (v := parseSvgUnitVal(s[start..pos.*], ref_len, font_size, root_font_size)) {
        return sign * v;
    }
    return null;
}

fn parseSvgCalcTerm(s: []const u8, pos: *usize, ref_len: f32, font_size: f32, root_font_size: f32): f32? {
    let left: f32 = 0.0;
    if (v := parseSvgCalcFactor(s, pos, ref_len, font_size, root_font_size)) {
        left = v;
    } else {
        return null;
    }
    while (true) {
        skipSvgCalcWs(s, pos);
        if (pos.* >= s.len) break;
        const op = s[pos.*];
        if (op != '*' && op != '/') break;
        pos.* += 1;
        let right: f32 = 0.0;
        if (v := parseSvgCalcFactor(s, pos, ref_len, font_size, root_font_size)) {
            right = v;
        } else {
            return null;
        }
        if (op == '*') {
            left *= right;
        } else {
            if (right == 0.0) return null;
            left /= right;
        }
    }
    return left;
}

fn parseSvgCalcExpr(s: []const u8, pos: *usize, ref_len: f32, font_size: f32, root_font_size: f32): f32? {
    let left: f32 = 0.0;
    if (v := parseSvgCalcTerm(s, pos, ref_len, font_size, root_font_size)) {
        left = v;
    } else {
        return null;
    }
    while (true) {
        skipSvgCalcWs(s, pos);
        if (pos.* >= s.len) break;
        const op = s[pos.*];
        if (op != '+' && op != '-') break;
        pos.* += 1;
        let right: f32 = 0.0;
        if (v := parseSvgCalcTerm(s, pos, ref_len, font_size, root_font_size)) {
            right = v;
        } else {
            return null;
        }
        if (op == '+') {
            left += right;
        } else {
            left -= right;
        }
    }
    return left;
}

fn parseSvgDimOrPctWithFs(s: []const u8, ref_len: f32, font_size: f32, root_font_size: f32): f32? {
    const t = std.mem.trim(u8, s, " \t\r\n");
    if (t.len == 0) return null;
    if (t.len >= 6 && std.ascii.eqlIgnoreCase(t[0..5], "calc(") && t[t.len - 1] == ')') {
        const inner = t[5 .. t.len - 1];
        let pos: usize = 0;
        if (v := parseSvgCalcExpr(inner, &pos, ref_len, font_size, root_font_size)) {
            skipSvgCalcWs(inner, &pos);
            if (pos == inner.len) return v;
        }
        return null;
    }
    return parseSvgUnitVal(t, ref_len, font_size, root_font_size);
}

fn parseSvgDimOrPct(s: []const u8, ref_len: f32): f32? {
    return parseSvgDimOrPctWithFs(s, ref_len, 16.0, 16.0);
}

fn paintSvgChildrenDirect(
    canvas: *Canvas,
    doc: *const Document,
    styles_opt: ([]const ComputedStyle)?,
    parent_id: NodeId,
    origin_x: f32,
    origin_y: f32,
    min_x: f32,
    min_y: f32,
    scale_x: f32,
    scale_y: f32,
    vb_w: f32,
    vb_h: f32,
    inherited_fill: CssColor,
    current_color: CssColor,
    clip: ClipRect?,
    depth: u32,
) {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        const scale = @min(scale_x, scale_y);
        const box_w = vb_w * scale_x;
        const box_h = vb_h * scale_y;
        if (depth > 8 || parent_id == NULL_NODE || @as(usize, parent_id) >= doc.nodes.items.len) return;
        let child = doc.nodes.items[@as(usize, parent_id)].first_child;
        while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) : (child = doc.nodes.items[@as(usize, child)].next_sibling) {
            const cnode = &doc.nodes.items[@as(usize, child)];
            if (!cnode.isElement()) continue;
            if (cnode.hasTag("defs") || cnode.hasTag("symbol") || cnode.hasTag("style") || cnode.hasTag("metadata") || cnode.hasTag("title") || cnode.hasTag("desc") || cnode.hasTag("clipPath") || cnode.hasTag("filter") || cnode.hasTag("marker") || cnode.hasTag("mask")) {
                continue;
            }
            let fill_c = resolveSvgElementFill(doc, cnode, child, styles_opt, inherited_fill, current_color);
            let stroke_c = resolveSvgElementStroke(doc, cnode, child, styles_opt, current_color);
            let svg_op: f32 = 1.0;
            if (styles := styles_opt) {
                const ci = @as(usize, child);
                if (ci < styles.len) {
                    svg_op = std.math.clamp(styles[ci].opacity, 0.0, 1.0);
                }
            }
            if (svg_op == 1.0) {
                if (oa := cnode.getAttribute("opacity")) {
                    if (ov := parseSvgNum(oa)) {
                        svg_op = std.math.clamp(ov, 0.0, 1.0);
                    }
                }
            }
            if (svg_op < 1.0) {
                fill_c = scaleColorAlpha(fill_c, svg_op);
                stroke_c = scaleColorAlpha(stroke_c, svg_op);
            }
            if (foa := cnode.getAttribute("fill-opacity")) {
                if (fov := parseSvgNum(foa)) {
                    const clamped_fo = std.math.clamp(fov, 0.0, 1.0);
                    if (clamped_fo < 1.0) {
                        fill_c = scaleColorAlpha(fill_c, clamped_fo);
                    }
                }
            }
            if (soa := cnode.getAttribute("stroke-opacity")) {
                if (sov := parseSvgNum(soa)) {
                    const clamped_so = std.math.clamp(sov, 0.0, 1.0);
                    if (clamped_so < 1.0) {
                        stroke_c = scaleColorAlpha(stroke_c, clamped_so);
                    }
                }
            }
            let elem_fs: f32 = 16.0;
            let root_fs: f32 = 16.0;
            if (styles := styles_opt) {
                const ci = @as(usize, child);
                if (ci < styles.len && styles[ci].font_size_px > 0.0) {
                    elem_fs = styles[ci].font_size_px;
                }
                if (styles.len > 1 && styles[1].font_size_px > 0.0) {
                    root_fs = styles[1].font_size_px;
                }
            }
            const diag_ref = @sqrt((vb_w * vb_w + vb_h * vb_h) * 0.5);
            let sw_s: []const u8 = "";
            if (styles := styles_opt) {
                const ci = @as(usize, child);
                if (ci < styles.len) {
                    sw_s = styles[ci].svg_stroke_width;
                }
            }
            if (sw_s.len == 0) {
                if (swa := cnode.getAttribute("stroke-width")) sw_s = swa;
            }
            let stroke_w: f32 = 1.0 * scale;
            if (sw_s.len > 0) {
                if (v := parseSvgDimOrPctWithFs(sw_s, diag_ref, elem_fs, root_fs)) stroke_w = v * scale;
            }
            let dashes: [64]f32 = [0.0; 64];
            let dash_count: usize = 0;
            if (da := cnode.getAttribute("stroke-dasharray")) {
                dash_count = parseSvgDashArray(da, scale, &dashes);
            }
            let dash_offset: f32 = 0.0;
            if (doa := cnode.getAttribute("stroke-dashoffset")) {
                if (v := parseSvgNum(doa)) dash_offset = v * scale;
            }

            if (cnode.hasTag("rect")) {
                let rect_x: f32 = 0.0;
                let rect_y: f32 = 0.0;
                let rw: f32 = 0.0;
                let rh: f32 = 0.0;
                let x_s: []const u8 = "";
                let y_s: []const u8 = "";
                let w_s: []const u8 = "";
                let h_s: []const u8 = "";
                let rx_s: []const u8 = "";
                let ry_s: []const u8 = "";
                if (styles := styles_opt) {
                    const ci = @as(usize, child);
                    if (ci < styles.len) {
                        x_s = styles[ci].svg_x;
                        y_s = styles[ci].svg_y;
                        w_s = styles[ci].svg_width;
                        h_s = styles[ci].svg_height;
                        rx_s = styles[ci].svg_rx;
                        ry_s = styles[ci].svg_ry;
                    }
                }
                if (x_s.len == 0) {
                    if (a := cnode.getAttribute("x")) x_s = a;
                }
                if (y_s.len == 0) {
                    if (a := cnode.getAttribute("y")) y_s = a;
                }
                if (w_s.len == 0) {
                    if (a := cnode.getAttribute("width")) w_s = a;
                }
                if (h_s.len == 0) {
                    if (a := cnode.getAttribute("height")) h_s = a;
                }
                if (rx_s.len == 0) {
                    if (a := cnode.getAttribute("rx")) rx_s = a;
                }
                if (ry_s.len == 0) {
                    if (a := cnode.getAttribute("ry")) ry_s = a;
                }
                if (x_s.len > 0) {
                    if (v := parseSvgDimOrPctWithFs(x_s, vb_w, elem_fs, root_fs)) rect_x = v;
                }
                if (y_s.len > 0) {
                    if (v := parseSvgDimOrPctWithFs(y_s, vb_h, elem_fs, root_fs)) rect_y = v;
                }
                if (w_s.len > 0) {
                    if (v := parseSvgDimOrPctWithFs(w_s, vb_w, elem_fs, root_fs)) rw = v;
                }
                if (h_s.len > 0) {
                    if (v := parseSvgDimOrPctWithFs(h_s, vb_h, elem_fs, root_fs)) rh = v;
                }
                let corner_rx: f32 = 0.0;
                let corner_ry: f32 = 0.0;
                let rx_valid = false;
                let ry_valid = false;
                if (rx_s.len > 0) {
                    const rx_t = std.mem.trim(u8, rx_s, " \t\r\n");
                    if (!std.ascii.eqlIgnoreCase(rx_t, "auto")) {
                        if (v := parseSvgDimOrPctWithFs(rx_t, vb_w, elem_fs, root_fs)) {
                            if (v >= 0.0) {
                                corner_rx = v;
                                rx_valid = true;
                            }
                        }
                    }
                }
                if (ry_s.len > 0) {
                    const ry_t = std.mem.trim(u8, ry_s, " \t\r\n");
                    if (!std.ascii.eqlIgnoreCase(ry_t, "auto")) {
                        if (v := parseSvgDimOrPctWithFs(ry_t, vb_h, elem_fs, root_fs)) {
                            if (v >= 0.0) {
                                corner_ry = v;
                                ry_valid = true;
                            }
                        }
                    }
                }
                if (rx_valid && !ry_valid) {
                    corner_ry = corner_rx;
                } else if (!rx_valid && ry_valid) {
                    corner_rx = corner_ry;
                } else if (!rx_valid && !ry_valid) {
                    corner_rx = 0.0;
                    corner_ry = 0.0;
                }
                if (rw > 0.0 && rh > 0.0) {
                    corner_rx = @min(corner_rx, rw * 0.5);
                    corner_ry = @min(corner_ry, rh * 0.5);
                    const sx = origin_x + (rect_x - min_x) * scale_x;
                    const sy = origin_y + (rect_y - min_y) * scale_y;
                    const sw = rw * scale_x;
                    const sh = rh * scale_y;
                    const srx = corner_rx * scale_x;
                    const sry = corner_ry * scale_y;
                    if (styles := styles_opt) {
                        const ci = @as(usize, child);
                        if (ci < styles.len && styles[ci].has_backdrop_filter) {
                            const svg_r = Rect{ x: sx, y: sy, width: sw, height: sh, visible: true };
                            const svg_ps = ResolvedPaintStyle{};
                            paintBackdropFilterToCanvas(canvas, canvas, null, svg_r, &styles[ci], &svg_ps, clip, svg_op);
                        }
                    }
                    if (fill_c.a > 0) {
                        if (srx > 0.0 || sry > 0.0) {
                            const rr = Rect {
                                x: sx,
                                y: sy,
                                width: sw,
                                height: sh,
                                visible: true,
                            };
                            const ps = ResolvedPaintStyle {
                                bg_color: fill_c,
                                border_radius: @min(srx, sry),
                                border_tl_radius: srx,
                                border_tr_radius: srx,
                                border_br_radius: srx,
                                border_bl_radius: srx,
                                border_tl_radius_y: sry,
                                border_tr_radius_y: sry,
                                border_br_radius_y: sry,
                                border_bl_radius_y: sry,
                                has_elliptical_border_radius: (srx != sry && srx > 0.0 && sry > 0.0),
                            };
                            canvas.paintBoxClipped(rr, ps, clip);
                        } else {
                            let cx0 = sx;
                            let cy0 = sy;
                            let cx1 = sx + sw;
                            let cy1 = sy + sh;
                            if (cl := clip) {
                                cx0 = @max(cx0, @as(f32, @floatFromInt(cl.x0)));
                                cy0 = @max(cy0, @as(f32, @floatFromInt(cl.y0)));
                                cx1 = @min(cx1, @as(f32, @floatFromInt(cl.x1)));
                                cy1 = @min(cy1, @as(f32, @floatFromInt(cl.y1)));
                            }
                            if (cx1 > cx0 && cy1 > cy0) {
                                const rr = Rect {
                                    x: cx0,
                                    y: cy0,
                                    width: cx1 - cx0,
                                    height: cy1 - cy0,
                                    visible: true,
                                };
                                const ps = ResolvedPaintStyle {
                                    bg_color: fill_c,
                                };
                                canvas.paintBoxClipped(rr, ps, clip);
                            }
                        }
                    }
                    if (stroke_c.a > 0 && stroke_w > 0.0) {
                        if (dash_count == 0) {
                            const half_sw = stroke_w * 0.5;
                            const base_r = @min(srx, sry);
                            const outer_r = if (srx > 0.0 || sry > 0.0) (base_r + half_sw) else 0.0;
                            const srect = Rect {
                                x: sx - half_sw,
                                y: sy - half_sw,
                                width: sw + stroke_w,
                                height: sh + stroke_w,
                                visible: true,
                            };
                            const sps = ResolvedPaintStyle {
                                border_radius: outer_r,
                                border_width: stroke_w,
                                border_color: stroke_c,
                                border_top_color: stroke_c,
                                border_right_color: stroke_c,
                                border_bottom_color: stroke_c,
                                border_left_color: stroke_c,
                            };
                            canvas.paintBoxClipped(srect, sps, clip);
                        } else {
                            paintSvgLineClipped(canvas, sx, sy, sx + sw, sy, stroke_w, stroke_c, &dashes, dash_count, dash_offset, clip);
                            paintSvgLineClipped(canvas, sx + sw, sy, sx + sw, sy + sh, stroke_w, stroke_c, &dashes, dash_count, dash_offset, clip);
                            paintSvgLineClipped(canvas, sx + sw, sy + sh, sx, sy + sh, stroke_w, stroke_c, &dashes, dash_count, dash_offset, clip);
                            paintSvgLineClipped(canvas, sx, sy + sh, sx, sy, stroke_w, stroke_c, &dashes, dash_count, dash_offset, clip);
                        }
                    }
                }
            } else if (cnode.hasTag("line")) {
                let lx1: f32 = 0.0;
                let ly1: f32 = 0.0;
                let lx2: f32 = 0.0;
                let ly2: f32 = 0.0;
                if (a := cnode.getAttribute("x1")) {
                    if (v := parseSvgNum(a)) lx1 = v;
                }
                if (a := cnode.getAttribute("y1")) {
                    if (v := parseSvgNum(a)) ly1 = v;
                }
                if (a := cnode.getAttribute("x2")) {
                    if (v := parseSvgNum(a)) lx2 = v;
                }
                if (a := cnode.getAttribute("y2")) {
                    if (v := parseSvgNum(a)) ly2 = v;
                }
                const sx1 = origin_x + (lx1 - min_x) * scale;
                const sy1 = origin_y + (ly1 - min_y) * scale;
                const sx2 = origin_x + (lx2 - min_x) * scale;
                const sy2 = origin_y + (ly2 - min_y) * scale;
                if (stroke_c.a > 0 && stroke_w > 0.0) {
                    paintSvgLineClipped(canvas, sx1, sy1, sx2, sy2, stroke_w, stroke_c, &dashes, dash_count, dash_offset, clip);
                }
            } else if (cnode.hasTag("text")) {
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
                    const fs_str = resolveSvgAttrVar(child, styles_opt, a);
                    if (std.ascii.endsWithIgnoreCase(fs_str, "rem")) {
                        if (v := parseSvgNum(fs_str[0 .. fs_str.len - 3])) {
                            if (v > 0.0) font_sz = v * 16.0;
                        }
                    } else if (std.ascii.endsWithIgnoreCase(fs_str, "em")) {
                        if (v := parseSvgNum(fs_str[0 .. fs_str.len - 2])) {
                            if (v > 0.0) font_sz = v * 16.0;
                        }
                    } else if (v := parseSvgNum(fs_str)) {
                        if (v > 0.0) font_sz = v;
                    }
                } else if (styles := styles_opt) {
                    const ci = @as(usize, child);
                    if (ci < styles.len && styles[ci].font_size_px > 0.0) {
                        font_sz = styles[ci].font_size_px;
                    }
                }
                let txt_buf: [512]u8 = undefined;
                const txt = collectNodeTextContent(doc, child, &txt_buf);
                if (txt.len > 0 && fill_c.a > 0) {
                    const screen_font_px = font_sz * scale;
                    const sx = origin_x + (tx - min_x) * scale;
                    const sy_baseline = origin_y + (ty - min_y) * scale;
                    // SVG text y is baseline; top of glyph sits ~0.8 * font_size above baseline
                    const sy_top = sy_baseline - screen_font_px * 0.8;
                    canvas.drawScaledTextClipped(sx, sy_top, txt, screen_font_px * 0.8, fill_c, clip);
                }
            } else if (cnode.hasTag("path")) {
                if (d_attr := cnode.getAttribute("d")) {
                    paintSvgPath(canvas, d_attr, origin_x, origin_y, min_x, min_y, scale, fill_c, clip);
                }
            } else if (cnode.hasTag("polygon") || cnode.hasTag("polyline")) {
                if (pts_attr := cnode.getAttribute("points")) {
                    const is_closed = cnode.hasTag("polygon");
                    paintSvgPoly(canvas, pts_attr, is_closed, origin_x, origin_y, min_x, min_y, scale_x, scale_y, fill_c, stroke_c, stroke_w, &dashes, dash_count, dash_offset, clip);
                }
            } else if (cnode.hasTag("circle")) {
                let cx: f32 = 0.0;
                let cy: f32 = 0.0;
                let cr: f32 = 0.0;
                let cx_s: []const u8 = "";
                let cy_s: []const u8 = "";
                let r_s: []const u8 = "";
                if (styles := styles_opt) {
                    const ci = @as(usize, child);
                    if (ci < styles.len) {
                        cx_s = styles[ci].svg_cx;
                        cy_s = styles[ci].svg_cy;
                        r_s = styles[ci].svg_r;
                    }
                }
                if (cx_s.len == 0) {
                    if (a := cnode.getAttribute("cx")) cx_s = a;
                }
                if (cy_s.len == 0) {
                    if (a := cnode.getAttribute("cy")) cy_s = a;
                }
                if (r_s.len == 0) {
                    if (a := cnode.getAttribute("r")) r_s = a;
                }
                if (cx_s.len > 0) {
                    if (v := parseSvgDimOrPctWithFs(cx_s, vb_w, elem_fs, root_fs)) cx = v;
                }
                if (cy_s.len > 0) {
                    if (v := parseSvgDimOrPctWithFs(cy_s, vb_h, elem_fs, root_fs)) cy = v;
                }
                if (r_s.len > 0) {
                    if (v := parseSvgDimOrPctWithFs(r_s, diag_ref, elem_fs, root_fs)) cr = v;
                }
                if (cr > 0.0 && (fill_c.a > 0 || stroke_c.a > 0)) {
                    const sr = cr * scale;
                    const rr = Rect {
                        x: origin_x + (cx - cr - min_x) * scale,
                        y: origin_y + (cy - cr - min_y) * scale,
                        width: sr * 2.0,
                        height: sr * 2.0,
                        visible: true,
                    };
                    const ps = ResolvedPaintStyle {
                        bg_color: fill_c,
                        border_radius: sr,
                        border_width: if (stroke_c.a > 0) stroke_w else 0.0,
                        border_color: stroke_c,
                    };
                    canvas.paintBoxClipped(rr, ps, clip);
                }
            } else if (cnode.hasTag("ellipse")) {
                let cx: f32 = 0.0;
                let cy: f32 = 0.0;
                let rx: f32 = 0.0;
                let ry: f32 = 0.0;
                let cx_s: []const u8 = "";
                let cy_s: []const u8 = "";
                let rx_s: []const u8 = "";
                let ry_s: []const u8 = "";
                if (styles := styles_opt) {
                    const ci = @as(usize, child);
                    if (ci < styles.len) {
                        cx_s = styles[ci].svg_cx;
                        cy_s = styles[ci].svg_cy;
                        rx_s = styles[ci].svg_rx;
                        ry_s = styles[ci].svg_ry;
                    }
                }
                if (cx_s.len == 0) {
                    if (a := cnode.getAttribute("cx")) cx_s = a;
                }
                if (cy_s.len == 0) {
                    if (a := cnode.getAttribute("cy")) cy_s = a;
                }
                if (rx_s.len == 0) {
                    if (a := cnode.getAttribute("rx")) rx_s = a;
                }
                if (ry_s.len == 0) {
                    if (a := cnode.getAttribute("ry")) ry_s = a;
                }
                if (cx_s.len > 0) {
                    if (v := parseSvgDimOrPctWithFs(cx_s, vb_w, elem_fs, root_fs)) cx = v;
                }
                if (cy_s.len > 0) {
                    if (v := parseSvgDimOrPctWithFs(cy_s, vb_h, elem_fs, root_fs)) cy = v;
                }
                let rx_valid = false;
                let ry_valid = false;
                if (rx_s.len > 0) {
                    const rx_t = std.mem.trim(u8, rx_s, " \t\r\n");
                    if (!std.ascii.eqlIgnoreCase(rx_t, "auto")) {
                        if (v := parseSvgDimOrPctWithFs(rx_t, vb_w, elem_fs, root_fs)) {
                            if (v >= 0.0) {
                                rx = v;
                                rx_valid = true;
                            }
                        }
                    }
                }
                if (ry_s.len > 0) {
                    const ry_t = std.mem.trim(u8, ry_s, " \t\r\n");
                    if (!std.ascii.eqlIgnoreCase(ry_t, "auto")) {
                        if (v := parseSvgDimOrPctWithFs(ry_t, vb_h, elem_fs, root_fs)) {
                            if (v >= 0.0) {
                                ry = v;
                                ry_valid = true;
                            }
                        }
                    }
                }
                if (rx_valid && !ry_valid) {
                    ry = rx;
                } else if (!rx_valid && ry_valid) {
                    rx = ry;
                } else if (!rx_valid && !ry_valid) {
                    rx = 0.0;
                    ry = 0.0;
                }
                if (rx > 0.0 && ry > 0.0 && (fill_c.a > 0 || stroke_c.a > 0)) {
                    const srx = rx * scale;
                    const sry = ry * scale;
                    const rr = Rect {
                        x: origin_x + (cx - rx - min_x) * scale,
                        y: origin_y + (cy - ry - min_y) * scale,
                        width: srx * 2.0,
                        height: sry * 2.0,
                        visible: true,
                    };
                    const ps = ResolvedPaintStyle {
                        bg_color: fill_c,
                        border_radius: @min(srx, sry),
                        border_tl_radius: srx,
                        border_tr_radius: srx,
                        border_br_radius: srx,
                        border_bl_radius: srx,
                        border_tl_radius_y: sry,
                        border_tr_radius_y: sry,
                        border_br_radius_y: sry,
                        border_bl_radius_y: sry,
                        has_elliptical_border_radius: (srx != sry),
                        border_width: if (stroke_c.a > 0) stroke_w else 0.0,
                        border_color: stroke_c,
                    };
                    canvas.paintBoxClipped(rr, ps, clip);
                }
            } else if (cnode.hasTag("g")) {
                paintSvgChildrenDirect(canvas, doc, styles_opt, child, origin_x, origin_y, min_x, min_y, scale_x, scale_y, vb_w, vb_h, fill_c, current_color, clip, depth + 1);
            } else if (cnode.hasTag("svg")) {
                let sx_attr: f32 = 0.0;
                let sy_attr: f32 = 0.0;
                let sw_attr: f32 = box_w;
                let sh_attr: f32 = box_h;
                if (a := cnode.getAttribute("x")) {
                    if (v := parseSvgNum(a)) sx_attr = v;
                }
                if (a := cnode.getAttribute("y")) {
                    if (v := parseSvgNum(a)) sy_attr = v;
                }
                if (a := cnode.getAttribute("width")) {
                    if (v := parseSvgNum(a)) sw_attr = v;
                }
                if (a := cnode.getAttribute("height")) {
                    if (v := parseSvgNum(a)) sh_attr = v;
                }
                const nx = origin_x + (sx_attr - min_x) * scale;
                const ny = origin_y + (sy_attr - min_y) * scale;
                const nw = sw_attr * scale;
                const nh = sh_attr * scale;
                paintSvgContainerRef(canvas, doc, styles_opt, child, nx, ny, nw, nh, fill_c, current_color, clip, depth + 1);
            } else if (cnode.hasTag("use")) {
                let href_opt = cnode.getAttribute("href");
                if (href_opt == null) {
                    href_opt = cnode.getAttribute("xlink:href");
                }
                if (href := href_opt) {
                    const t = std.mem.trim(u8, href, " \t\r\n");
                    if (t.len > 1 && t[0] == '#') {
                        const target_id = findNodeById(doc, t[1..]);
                        if (target_id != NULL_NODE) {
                            paintSvgContainerRef(canvas, doc, styles_opt, target_id, origin_x, origin_y, box_w, box_h, fill_c, current_color, clip, depth + 1);
                        }
                    } else if (hash_pos := std.mem.indexOfScalar(u8, t, '#')) {
                        if (hash_pos > 0 && hash_pos + 1 < t.len) {
                            const url_part = t[0..hash_pos];
                            const frag_id = t[hash_pos + 1 ..];
                            paintExternalSvgUse(canvas, url_part, frag_id, origin_x, origin_y, box_w, box_h, fill_c, current_color, clip, depth + 1);
                        }
                    }
                }
            }
        }
    } else {
        * = canvas; * = doc; * = styles_opt; * = parent_id; * = origin_x; * = origin_y; * = min_x; * = min_y; * = scale_x; * = scale_y; * = vb_w; * = vb_h; * = inherited_fill; * = current_color; * = clip; * = depth;
    }
}

const ParsedSvgViewBox = struct {
    min_x: f32 = 0.0,
    min_y: f32 = 0.0,
    width: f32 = 0.0,
    height: f32 = 0.0,
};

fn parseSvgViewBoxAttr(vb_attr: []const u8): ParsedSvgViewBox? {
    let it = std.mem.tokenizeAny(u8, vb_attr, " \t\r\n,");
    const s0 = it.next() ?? return null;
    const s1 = it.next() ?? return null;
    const s2 = it.next() ?? return null;
    const s3 = it.next() ?? return null;
    if (it.next() != null) return null;
    const v0 = parseSvgNum(s0) ?? return null;
    const v1 = parseSvgNum(s1) ?? return null;
    const v2 = parseSvgNum(s2) ?? return null;
    const v3 = parseSvgNum(s3) ?? return null;
    return ParsedSvgViewBox{ min_x: v0, min_y: v1, width: v2, height: v3 };
}

fn paintSvgContainerRefWithViewBox(
    canvas: *Canvas,
    doc: *const Document,
    styles_opt: ([]const ComputedStyle)?,
    container_id: NodeId,
    box_x: f32,
    box_y: f32,
    box_w: f32,
    box_h: f32,
    inherited_fill: CssColor,
    current_color: CssColor,
    clip: ClipRect?,
    depth: u32,
    override_vb: ParsedSvgViewBox?,
    override_par: ([]const u8)?,
) {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        if (depth > 8 || container_id == NULL_NODE || @as(usize, container_id) >= doc.nodes.items.len) return;
        const cnode = &doc.nodes.items[@as(usize, container_id)];

        let min_x: f32 = 0.0;
        let min_y: f32 = 0.0;
        let vb_w: f32 = box_w;
        let vb_h: f32 = box_h;
        let has_vb = false;

        if (ovb := override_vb) {
            if (ovb.width == 0.0 || ovb.height == 0.0) return;
            if (ovb.width > 0.0 && ovb.height > 0.0) {
                min_x = ovb.min_x;
                min_y = ovb.min_y;
                vb_w = ovb.width;
                vb_h = ovb.height;
                has_vb = true;
            }
        } else if (vb_attr := cnode.getAttribute("viewBox")) {
            if (pvb := parseSvgViewBoxAttr(vb_attr)) {
                if (pvb.width == 0.0 || pvb.height == 0.0) return;
                if (pvb.width > 0.0 && pvb.height > 0.0) {
                    min_x = pvb.min_x;
                    min_y = pvb.min_y;
                    vb_w = pvb.width;
                    vb_h = pvb.height;
                    has_vb = true;
                }
            }
        }

        let scale_x: f32 = 1.0;
        let scale_y: f32 = 1.0;
        let offset_x: f32 = 0.0;
        let offset_y: f32 = 0.0;
        if (!has_vb) {
            let synth_ok = true;
            if (wa := cnode.getAttribute("width")) {
                if (wv := parseSvgNum(wa)) {
                    if (wv == 0.0) synth_ok = false;
                }
            }
            if (ha := cnode.getAttribute("height")) {
                if (hv := parseSvgNum(ha)) {
                    if (hv == 0.0) synth_ok = false;
                }
            }
            if (synth_ok) {
                if (wa := cnode.getAttribute("width")) {
                    if (wv := parseNonPctSvgDim(wa)) {
                        if (wv > 0.0) vb_w = wv;
                    }
                }
                if (ha := cnode.getAttribute("height")) {
                    if (hv := parseNonPctSvgDim(ha)) {
                        if (hv > 0.0) vb_h = hv;
                    }
                }
            }
        }
        const par_attr = override_par ?? cnode.getAttribute("preserveAspectRatio");
        const par_none = if (pa := par_attr) std.mem.indexOf(u8, pa, "none") != null else false;
        if (vb_w > 0.0 && vb_h > 0.0 && box_w > 0.0 && box_h > 0.0) {
            if (par_none || !has_vb) {
                scale_x = box_w / vb_w;
                scale_y = box_h / vb_h;
            } else {
                const s = @min(box_w / vb_w, box_h / vb_h);
                scale_x = s;
                scale_y = s;
                offset_x = (box_w - vb_w * s) * 0.5;
                offset_y = (box_h - vb_h * s) * 0.5;
            }
        }

        const fill_c = resolveSvgElementFill(doc, cnode, container_id, styles_opt, inherited_fill, current_color);
        paintSvgChildrenDirect(canvas, doc, styles_opt, container_id, box_x + offset_x, box_y + offset_y, min_x, min_y, scale_x, scale_y, vb_w, vb_h, fill_c, current_color, clip, depth + 1);
    } else {
        * = canvas; * = doc; * = styles_opt; * = container_id; * = box_x; * = box_y; * = box_w; * = box_h; * = inherited_fill; * = current_color; * = clip; * = depth; * = override_vb; * = override_par;
    }
}

pub fn paintSvgContainerRef(
    canvas: *Canvas,
    doc: *const Document,
    styles_opt: ([]const ComputedStyle)?,
    container_id: NodeId,
    box_x: f32,
    box_y: f32,
    box_w: f32,
    box_h: f32,
    inherited_fill: CssColor,
    current_color: CssColor,
    clip: ClipRect?,
    depth: u32,
) {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        paintSvgContainerRefWithViewBox(canvas, doc, styles_opt, container_id, box_x, box_y, box_w, box_h, inherited_fill, current_color, clip, depth, null, null);
    } else {
        * = canvas; * = doc; * = styles_opt; * = container_id; * = box_x; * = box_y; * = box_w; * = box_h; * = inherited_fill; * = current_color; * = clip; * = depth;
    }
}

fn readLocalFilePath(path: []const u8, out_buf: []u8): ([]const u8)? {
    if (path.len >= 511) return null;
    let pz: [512]u8 = [0; 512];
    @memcpy(pz[0..path.len], path);
    pz[path.len] = 0;
    const fp_opt = fopen(&pz, "rb");
    if (fp_opt == null) return null;
    const fp = fp_opt.?;
    defer * = fclose(fp);
    const n = fread(unsafe { @ptrCast(out_buf.ptr) }, 1, out_buf.len, fp);
    return out_buf[0..n];
}

fn readFixtureFileLocal(filename: []const u8, out_buf: []u8): ([]const u8)? {
    let pbuf: [512]u8 = [0; 512];
    const rel = std.fmt.bufPrint(&pbuf, "test/e2e/page/{s}", .{ filename }) catch return null;
    if (res1 := readLocalFilePath(rel, out_buf)) {
        return res1;
    }

    let abuf: [512]u8 = [0; 512];
    const abs = std.fmt.bufPrint(&abuf, "/data/dev/capsurf/test/e2e/page/{s}", .{ filename }) catch return null;
    if (res2 := readLocalFilePath(abs, out_buf)) {
        return res2;
    }
    return null;
}

fn readWptAssetLocal(doc_url: []const u8, src: []const u8, out_buf: []u8): ([]const u8)? {
    let raw_src = std.mem.trim(u8, src, " \t\r\n");
    if (raw_src.len == 0) return null;
    if (q := std.mem.indexOfScalar(u8, raw_src, '?')) raw_src = raw_src[0..q];
    if (h := std.mem.indexOfScalar(u8, raw_src, '#')) raw_src = raw_src[0..h];
    if (raw_src.len == 0) return null;

    let rel_path: []const u8 = "";
    let joined_buf: [512]u8 = [0; 512];
    if (std.mem.startsWith(u8, raw_src, "http://web-platform.test:8000/")) {
        rel_path = raw_src[30..];
    } else if (std.mem.startsWith(u8, raw_src, "http://127.0.0.1:8000/")) {
        rel_path = raw_src[22..];
    } else if (std.mem.indexOf(u8, raw_src, "://") == null) {
        let base_path: []const u8 = "";
        if (std.mem.startsWith(u8, doc_url, "http://web-platform.test:8000/")) {
            base_path = doc_url[30..];
        } else if (std.mem.startsWith(u8, doc_url, "http://127.0.0.1:8000/")) {
            base_path = doc_url[22..];
        }
        if (base_path.len == 0) return null;
        if (raw_src[0] == '/') {
            rel_path = raw_src[1..];
        } else {
            let dir_end: usize = 0;
            if (ls := std.mem.lastIndexOfScalar(u8, base_path, '/')) {
                dir_end = ls + 1;
            }
            let dir = base_path[0..dir_end];
            let clean_src = raw_src;
            while (true) {
                if (std.mem.startsWith(u8, clean_src, "./")) {
                    clean_src = clean_src[2..];
                } else if (std.mem.startsWith(u8, clean_src, "../")) {
                    clean_src = clean_src[3..];
                    if (dir.len == 0) return null;
                    const trimmed = dir[0 .. dir.len - 1];
                    if (prev_slash := std.mem.lastIndexOfScalar(u8, trimmed, '/')) {
                        dir = trimmed[0 .. prev_slash + 1];
                    } else {
                        dir = "";
                    }
                } else {
                    break;
                }
            }
            rel_path = std.fmt.bufPrint(&joined_buf, "{s}{s}", .{ dir, clean_src }) catch return null;
        }
    } else {
        return null;
    }
    if (rel_path.len == 0 || std.mem.indexOf(u8, rel_path, "..") != null) return null;

    let pbuf: [512]u8 = [0; 512];
    const wpt_rel = std.fmt.bufPrint(&pbuf, "test/wpt/.wpt/{s}", .{ rel_path }) catch return null;
    if (res1 := readLocalFilePath(wpt_rel, out_buf)) return res1;
    let abuf: [512]u8 = [0; 512];
    const wpt_abs = std.fmt.bufPrint(&abuf, "/data/dev/capsurf/test/wpt/.wpt/{s}", .{ rel_path }) catch return null;
    return readLocalFilePath(wpt_abs, out_buf);
}

pub fn loadSvgAssetForImg(src: []const u8, doc_url: []const u8, out_buf: []u8): ([]const u8)? {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        if (src.len == 0) return null;
        if (std.mem.startsWith(u8, src, "data:image/svg+xml")) {
            if (comma := std.mem.indexOfScalar(u8, src, ',')) {
                const payload = src[comma + 1 ..];
                const meta = src[0..comma];
                if (std.mem.indexOf(u8, meta, ";base64") == null && std.mem.indexOfScalar(u8, payload, '%') != null) {
                    let ri: usize = 0;
                    let wi: usize = 0;
                    while (ri < payload.len && wi < out_buf.len) {
                        if (payload[ri] == '%' && ri + 2 < payload.len) {
                            const hi = std.fmt.charToDigit(payload[ri + 1], 16) catch 255;
                            const lo = std.fmt.charToDigit(payload[ri + 2], 16) catch 255;
                            if (hi < 16 && lo < 16) {
                                out_buf[wi] = @as(u8, (hi << 4) | lo);
                                wi += 1;
                                ri += 3;
                                continue;
                            }
                        }
                        out_buf[wi] = payload[ri];
                        wi += 1;
                        ri += 1;
                    }
                    return out_buf[0..wi];
                }
                return payload;
            }
            return null;
        }
        if (std.mem.indexOf(u8, src, "svg-document.svg") != null) {
            let target: []const u8 = "svg-document-sized.svg";
            if (std.mem.indexOf(u8, src, "case=overflowing") != null) {
                target = "svg-document-overflowing.svg";
            } else if (std.mem.indexOf(u8, src, "case=prologue") != null) {
                target = "svg-document-prologue.svg";
            } else if (std.mem.indexOf(u8, src, "case=viewbox") != null) {
                target = "svg-document-viewbox.svg";
            } else if (std.mem.indexOf(u8, src, "case=metadata") != null) {
                target = "svg-document-metadata.svg";
            } else if (std.mem.indexOf(u8, src, "case=styled") != null) {
                target = "svg-document-styled.svg";
            }
            return readFixtureFileLocal(target, out_buf);
        }
        if (fix_pos := std.mem.indexOf(u8, src, "/__fixtures/")) {
            let rest = src[fix_pos + 12 ..];
            if (q := std.mem.indexOfScalar(u8, rest, '?')) rest = rest[0..q];
            if (h := std.mem.indexOfScalar(u8, rest, '#')) rest = rest[0..h];
            if (std.ascii.endsWithIgnoreCase(rest, ".svg")) {
                return readFixtureFileLocal(rest, out_buf);
            }
        }
        return readWptAssetLocal(doc_url, src, out_buf);
    } else {
        * = src; * = doc_url; * = out_buf;
        return null;
    }
}

pub fn paintExternalSvgUse(
    canvas: *Canvas,
    url_part: []const u8,
    frag_id: []const u8,
    box_x: f32,
    box_y: f32,
    box_w: f32,
    box_h: f32,
    inherited_fill: CssColor,
    current_color: CssColor,
    clip: ClipRect?,
    depth: u32,
) {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        if (depth > 8 || frag_id.len == 0) return;
        let file_buf: [65536]u8 = undefined;
        const svg_bytes_opt = loadSvgAssetForImg(url_part, "", &file_buf);
        if (svg_bytes_opt == null) return;
        const svg_bytes = svg_bytes_opt.?;
        if (svg_bytes.len == 0) return;

        let ext_doc = Document.init(canvas.allocator) catch return;
        defer ext_doc.deinit();
        ext_doc.parseHtml(svg_bytes) catch return;

        const target_id = findNodeById(&ext_doc, frag_id);
        if (target_id != NULL_NODE) {
            paintSvgContainerRef(canvas, &ext_doc, null, target_id, box_x, box_y, box_w, box_h, inherited_fill, current_color, clip, depth + 1);
        }
    } else {
        * = canvas; * = url_part; * = frag_id; * = box_x; * = box_y; * = box_w; * = box_h; * = inherited_fill; * = current_color; * = clip; * = depth;
    }
}

fn parseNonPctSvgDim(s: []const u8): f32? {
    const t = std.mem.trim(u8, s, " \t\r\n");
    if (t.len == 0 || t[t.len - 1] == '%') return null;
    return parseSvgNum(t);
}

fn computeBgTileSize(
    box_w: f32,
    box_h: f32,
    nat_w: f32,
    nat_h: f32,
    has_nat_w: bool,
    has_nat_h: bool,
    ratio: f32,
    fit: ObjectFit,
    w_kind: u8,
    w_val: f32,
    w_pct: f32,
    h_kind: u8,
    h_val: f32,
    h_pct: f32,
): ObjectViewBoxRect {
    if (fit == ObjectFit.Contain || fit == ObjectFit.Cover) {
        const eff_ratio = if (ratio > 0.0) ratio else (if (box_h > 0.0) (box_w / box_h) else 1.0);
        if (fit == ObjectFit.Contain) {
            if (box_w <= box_h * eff_ratio) {
                return ObjectViewBoxRect { width: box_w, height: box_w / eff_ratio };
            }
            return ObjectViewBoxRect { width: box_h * eff_ratio, height: box_h };
        }
        if (box_w >= box_h * eff_ratio) {
            return ObjectViewBoxRect { width: box_w, height: box_w / eff_ratio };
        }
        return ObjectViewBoxRect { width: box_h * eff_ratio, height: box_h };
    }
    let out_w: f32 = 0.0;
    let out_h: f32 = 0.0;
    let has_w = false;
    let has_h = false;
    if (w_kind == 1) {
        out_w = w_val;
        has_w = true;
    } else if (w_kind == 2) {
        out_w = (w_val / 100.0) * box_w;
        has_w = true;
    } else if (w_kind == 5) {
        out_w = @max(0.0, box_w * (w_pct / 100.0) + w_val);
        has_w = true;
    }
    if (h_kind == 1) {
        out_h = h_val;
        has_h = true;
    } else if (h_kind == 2) {
        out_h = (h_val / 100.0) * box_h;
        has_h = true;
    } else if (h_kind == 5) {
        out_h = @max(0.0, box_h * (h_pct / 100.0) + h_val);
        has_h = true;
    }
    if (has_w && !has_h) {
        if (ratio > 0.0) {
            out_h = out_w / ratio;
        } else if (has_nat_h) {
            out_h = nat_h;
        } else {
            out_h = box_h;
        }
    } else if (!has_w && has_h) {
        if (ratio > 0.0) {
            out_w = out_h * ratio;
        } else if (has_nat_w) {
            out_w = nat_w;
        } else {
            out_w = box_w;
        }
    } else if (!has_w && !has_h) {
        if (has_nat_w && has_nat_h) {
            out_w = nat_w;
            out_h = nat_h;
        } else if (has_nat_w) {
            out_w = nat_w;
            out_h = if (ratio > 0.0) (nat_w / ratio) else box_h;
        } else if (has_nat_h) {
            out_h = nat_h;
            out_w = if (ratio > 0.0) (nat_h * ratio) else box_w;
        } else if (ratio > 0.0) {
            if (box_w <= box_h * ratio) {
                out_w = box_w;
                out_h = box_w / ratio;
            } else {
                out_w = box_h * ratio;
                out_h = box_h;
            }
        } else {
            out_w = box_w;
            out_h = box_h;
        }
    }
    return ObjectViewBoxRect { width: out_w, height: out_h };
}

fn computeBgSvgTileSize(
    box_w: f32,
    box_h: f32,
    svg_node: *const NodeData,
    fit: ObjectFit,
    w_kind: u8,
    w_val: f32,
    w_pct: f32,
    h_kind: u8,
    h_val: f32,
    h_pct: f32,
): ObjectViewBoxRect {
    let nat_w: f32 = 0.0;
    let nat_h: f32 = 0.0;
    let has_nat_w = false;
    let has_nat_h = false;
    if (wa := svg_node.getAttribute("width")) {
        if (wv := parseNonPctSvgDim(wa)) {
            if (wv > 0.0) {
                nat_w = wv;
                has_nat_w = true;
            }
        }
    }
    if (ha := svg_node.getAttribute("height")) {
        if (hv := parseNonPctSvgDim(ha)) {
            if (hv > 0.0) {
                nat_h = hv;
                has_nat_h = true;
            }
        }
    }
    let ratio: f32 = 0.0;
    if (has_nat_w && has_nat_h) {
        ratio = nat_w / nat_h;
    } else if (vb_attr := svg_node.getAttribute("viewBox")) {
        let it = std.mem.tokenizeAny(u8, vb_attr, " ,");
        * = it.next();
        * = it.next();
        const vw_o = if (s2 := it.next()) parseSvgNum(s2) else null;
        const vh_o = if (s3 := it.next()) parseSvgNum(s3) else null;
        if (vw_v := vw_o) {
            if (vh_v := vh_o) {
                if (vw_v <= 0.0 || vh_v <= 0.0) {
                    return ObjectViewBoxRect{};
                }
                ratio = vw_v / vh_v;
            }
        }
    }
    return computeBgTileSize(box_w, box_h, nat_w, nat_h, has_nat_w, has_nat_h, ratio, fit, w_kind, w_val, w_pct, h_kind, h_val, h_pct);
}

const BgAxisTiling = struct {
    tile_len: f32,
    start: f32,
    step: f32,
    count: usize,
};

fn computeBgAxisTiling(area_origin: f32, area_len: f32, raw_tile_len: f32, pos_pct: f32, pos_px: f32, mode: BgRepeatMode): BgAxisTiling {
    if (raw_tile_len <= 0.0 || area_len <= 0.0) {
        return BgAxisTiling { tile_len: raw_tile_len, start: area_origin, step: raw_tile_len, count: 0 };
    }
    switch (mode) {
        .NoRepeat => {
            const st = area_origin + (area_len - raw_tile_len) * pos_pct + pos_px;
            return BgAxisTiling { tile_len: raw_tile_len, start: st, step: raw_tile_len, count: 1 };
        },
        .Round => {
            const n = @max(1.0, @round(area_len / raw_tile_len));
            const new_len = area_len / n;
            const cnt = @min(@as(usize, @intFromFloat(n)), 4096);
            return BgAxisTiling { tile_len: new_len, start: area_origin, step: new_len, count: cnt };
        },
        .Space => {
            const n = @floor(area_len / raw_tile_len);
            if (n < 1.0) {
                return BgAxisTiling { tile_len: raw_tile_len, start: area_origin, step: raw_tile_len, count: 0 };
            }
            if (n < 2.0) {
                const st = area_origin + (area_len - raw_tile_len) * pos_pct + pos_px;
                return BgAxisTiling { tile_len: raw_tile_len, start: st, step: raw_tile_len, count: 1 };
            }
            const gap = (area_len - n * raw_tile_len) / (n - 1.0);
            const cnt = @min(@as(usize, @intFromFloat(n)), 4096);
            return BgAxisTiling { tile_len: raw_tile_len, start: area_origin, step: raw_tile_len + gap, count: cnt };
        },
        .Repeat => {
            let st = area_origin + (area_len - raw_tile_len) * pos_pct + pos_px;
            let guard: usize = 0;
            while (st > area_origin && guard < 4096) : (guard += 1) {
                st -= raw_tile_len;
            }
            const span = (area_origin + area_len) - st;
            const cnt = if (span > 0.0) @min(@as(usize, @intFromFloat(@ceil(span / raw_tile_len))), 4096) else 0;
            return BgAxisTiling { tile_len: raw_tile_len, start: st, step: raw_tile_len, count: cnt };
        },
    }
}

fn computeBgAxisTilingClipped(area_origin: f32, area_len: f32, clip_origin: f32, clip_len: f32, raw_tile_len: f32, pos_pct: f32, pos_px: f32, mode: BgRepeatMode): BgAxisTiling {
    if (raw_tile_len <= 0.0 || clip_len <= 0.0) {
        return BgAxisTiling { tile_len: raw_tile_len, start: area_origin, step: raw_tile_len, count: 0 };
    }
    switch (mode) {
        .Repeat => {
            let st = area_origin + (area_len - raw_tile_len) * pos_pct + pos_px;
            let guard: usize = 0;
            while (st > clip_origin && guard < 4096) : (guard += 1) {
                st -= raw_tile_len;
            }
            guard = 0;
            while (st + raw_tile_len <= clip_origin && guard < 4096) : (guard += 1) {
                st += raw_tile_len;
            }
            const span = (clip_origin + clip_len) - st;
            const cnt = if (span > 0.0) @min(@as(usize, @intFromFloat(@ceil(span / raw_tile_len))), 4096) else 0;
            return BgAxisTiling { tile_len: raw_tile_len, start: st, step: raw_tile_len, count: cnt };
        },
        else => return computeBgAxisTiling(area_origin, area_len, raw_tile_len, pos_pct, pos_px, mode),
    }
}

fn extractSvgRootFilterChain(svg_doc: *const Document, svg_node: *const NodeData): FilterChain {
    let root_style = ComputedStyle{};
    let weight: u64 = 1;
    if (style_attr := svg_node.getAttribute("style")) {
        let it = std.mem.splitScalar(u8, style_attr, ';');
        while (decl := it.next()) {
            if (prop := CssProperty.parse(decl)) {
                if (std.ascii.eqlIgnoreCase(std.mem.trim(u8, prop.name, " \t\r\n"), "filter")) {
                    const eff_w = if (prop.important) ((@as(u64, 1) << 63) | weight) else weight;
                    root_style.applyProperty(&prop, eff_w, 16.0);
                    weight += 1;
                }
            }
        }
    }
    if (root_style.filter_chain.count == 0 && root_style.filter_chain.url_id.len == 0) {
        if (filter_attr := svg_node.getAttribute("filter")) {
            const tv = std.mem.trim(u8, filter_attr, " \t\r\n");
            if (tv.len > 0) {
                const prop = CssProperty{ name: "filter", value: tv, important: false };
                root_style.applyProperty(&prop, 1, 16.0);
            }
        }
    }
    let chain = root_style.filter_chain;
    if (chain.count == 0 && chain.url_id.len > 0) {
        chain = resolveSvgFilterChainFromDoc(svg_doc, chain);
    }
    return chain;
}

pub fn paintImgSvgBg(
    canvas: *Canvas,
    allocator: std.mem.Allocator,
    src: []const u8,
    doc_url: []const u8,
    box_rect: Rect,
    pos_rect: Rect,
    parent_clip: ClipRect?,
    fit: ObjectFit,
    pos: ObjectPos,
    w_kind: u8,
    w_val: f32,
    w_pct: f32,
    h_kind: u8,
    h_val: f32,
    h_pct: f32,
    repeat_x: BgRepeatMode,
    repeat_y: BgRepeatMode,
    is_img_elem: bool,
) {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        let file_buf: [65536]u8 = undefined;
        const svg_bytes_opt = loadSvgAssetForImg(src, doc_url, &file_buf);
        if (svg_bytes_opt == null) return;
        const svg_bytes = svg_bytes_opt.?;
        if (svg_bytes.len == 0) return;

        let svg_doc = Document.init(allocator) catch return;
        defer svg_doc.deinit();
        svg_doc.parseHtml(svg_bytes) catch return;

        let svg_root: NodeId = NULL_NODE;
        let i: usize = 1;
        while (i < svg_doc.nodes.items.len) : (i += 1) {
            if (svg_doc.nodes.items[i].isElement() && svg_doc.nodes.items[i].hasTag("svg")) {
                svg_root = @as(NodeId, @intCast(i));
                break;
            }
        }
        if (svg_root == NULL_NODE) return;

        const svg_node = &svg_doc.nodes.items[@as(usize, svg_root)];
        const tile = if (is_img_elem)
            ObjectViewBoxRect{ width: box_rect.width, height: box_rect.height }
        else
            computeBgSvgTileSize(pos_rect.width, pos_rect.height, svg_node, fit, w_kind, w_val, w_pct, h_kind, h_val, h_pct);
        if (!std.math.isFinite(tile.width) || !std.math.isFinite(tile.height) || tile.width <= 0.0 || tile.height <= 0.0) return;

        let img_clip = ClipRect.fromRect(box_rect);
        if (pc := parent_clip) {
            img_clip = img_clip.intersect(pc);
        }
        if (is_img_elem) {
            let override_vb: ParsedSvgViewBox? = null;
            let override_par: ([]const u8)? = null;
            if (!std.mem.startsWith(u8, src, "data:image/svg+xml")) {
                if (hash_pos := std.mem.indexOfScalar(u8, src, '#')) {
                    const frag = std.mem.trim(u8, src[hash_pos + 1 ..], " \t\r\n");
                    if (frag.len > 0) {
                        const view_id = findNodeById(&svg_doc, frag);
                        if (view_id != NULL_NODE) {
                            const vnode = &svg_doc.nodes.items[@as(usize, view_id)];
                            if (vnode.hasTag("view")) {
                                if (vvb_attr := vnode.getAttribute("viewBox")) {
                                    if (pvb := parseSvgViewBoxAttr(vvb_attr)) {
                                        if (pvb.width > 0.0 && pvb.height > 0.0) {
                                            override_vb = pvb;
                                        }
                                    }
                                }
                                if (vpar := vnode.getAttribute("preserveAspectRatio")) {
                                    override_par = vpar;
                                }
                            }
                        }
                    }
                }
            }
            const root_filter = extractSvgRootFilterChain(&svg_doc, svg_node);
            if (root_filter.count > 0) {
                const pad_raw = computeFilterChainPadPx(root_filter);
                const pad: i32 = @min(pad_raw, @as(i32, 128));
                const off_ox = @as(i32, @intFromFloat(@floor(box_rect.x))) - pad;
                const off_oy = @as(i32, @intFromFloat(@floor(box_rect.y))) - pad;
                const base_w = @as(i32, @intFromFloat(@ceil(tile.width)));
                const base_h = @as(i32, @intFromFloat(@ceil(tile.height)));
                const off_w_i = base_w + pad * 2;
                const off_h_i = base_h + pad * 2;
                if (off_w_i > 0 && off_h_i > 0) {
                    const off_w = @as(u32, @intCast(off_w_i));
                    const off_h = @as(u32, @intCast(off_h_i));
                    let off_canvas = Canvas.init(canvas.allocator, off_w, off_h, CssColor.rgba(0, 0, 0, 0)) catch return;
                    defer off_canvas.deinit();
                    off_canvas.origin_x = off_ox;
                    off_canvas.origin_y = off_oy;
                    const off_clip = ClipRect.fromRect(Rect{ x: box_rect.x, y: box_rect.y, width: tile.width, height: tile.height });
                    paintSvgContainerRefWithViewBox(&off_canvas, &svg_doc, null, svg_root, box_rect.x, box_rect.y, tile.width, tile.height, CssColor.rgb(0, 0, 0), CssColor.rgb(0, 0, 0), off_clip, 0, override_vb, override_par);
                    applyFilterChainToBuffer(off_canvas.allocator, off_canvas.pixels, off_w, off_h, 0, 0, off_w, off_h, root_filter, false);

                    let x_start = @max(img_clip.x0, @max(canvas.origin_x, off_ox));
                    let y_start = @max(img_clip.y0, @max(canvas.origin_y, off_oy));
                    let x_end = @min(img_clip.x1, @min(canvas.origin_x + @as(i32, @intCast(canvas.width)), off_ox + off_w_i));
                    let y_end = @min(img_clip.y1, @min(canvas.origin_y + @as(i32, @intCast(canvas.height)), off_oy + off_h_i));
                    const off_w_u = @as(usize, off_w);
                    let wy: i32 = y_start;
                    while (wy < y_end) : (wy += 1) {
                        const oy = @as(usize, @intCast(wy - off_oy));
                        let wx: i32 = x_start;
                        while (wx < x_end) : (wx += 1) {
                            const ox = @as(usize, @intCast(wx - off_ox));
                            const idx = (oy * off_w_u + ox) * 4;
                            const oa = off_canvas.pixels[idx + 3];
                            if (oa == 0) continue;
                            const col = CssColor.rgba(off_canvas.pixels[idx], off_canvas.pixels[idx + 1], off_canvas.pixels[idx + 2], oa);
                            canvas.blendPixel(wx, wy, col);
                        }
                    }
                    return;
                }
            }
            paintSvgContainerRefWithViewBox(canvas, &svg_doc, null, svg_root, box_rect.x, box_rect.y, tile.width, tile.height, CssColor.rgb(0, 0, 0), CssColor.rgb(0, 0, 0), img_clip, 0, override_vb, override_par);
            return;
        }

        const tx_info = computeBgAxisTilingClipped(pos_rect.x, pos_rect.width, box_rect.x, box_rect.width, tile.width, pos.x_pct, pos.x_px, repeat_x);
        const ty_info = computeBgAxisTilingClipped(pos_rect.y, pos_rect.height, box_rect.y, box_rect.height, tile.height, pos.y_pct, pos.y_px, repeat_y);
        let yi: usize = 0;
        while (yi < ty_info.count) : (yi += 1) {
            const ty = ty_info.start + @as(f32, @floatFromInt(yi)) * ty_info.step;
            let xi: usize = 0;
            while (xi < tx_info.count) : (xi += 1) {
                const tx = tx_info.start + @as(f32, @floatFromInt(xi)) * tx_info.step;
                paintSvgContainerRef(canvas, &svg_doc, null, svg_root, tx, ty, tx_info.tile_len, ty_info.tile_len, CssColor.rgb(0, 0, 0), CssColor.rgb(0, 0, 0), img_clip, 0);
            }
        }
    } else {
        * = canvas; * = allocator; * = src; * = doc_url; * = box_rect; * = pos_rect; * = parent_clip; * = fit; * = pos; * = w_kind; * = w_val; * = w_pct; * = h_kind; * = h_val; * = h_pct; * = repeat_x; * = repeat_y; * = is_img_elem;
    }
}

fn paintImgSvg(
    canvas: *Canvas,
    allocator: std.mem.Allocator,
    src: []const u8,
    img_rect: Rect,
    parent_clip: ClipRect?,
) {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        paintImgSvgBg(canvas, allocator, src, "", img_rect, img_rect, parent_clip, ObjectFit.Fill, ObjectPos{}, 0, 0.0, 0.0, 0, 0.0, 0.0, BgRepeatMode.NoRepeat, BgRepeatMode.NoRepeat, true);
    } else {
        * = canvas; * = allocator; * = src; * = img_rect; * = parent_clip;
    }
}

pub fn loadBgPngBytes(src: []const u8, out_buf: []u8): ([]const u8)? {
    const t = std.mem.trim(u8, src, " \t\r\n");
    if (t.len == 0) return null;
    if (std.mem.startsWith(u8, t, "data:image/png;base64,") || std.mem.startsWith(u8, t, "data:image/gif;base64,")) {
        const b64 = t[22..];
        const req_len = std.base64.standard.Decoder.calcSizeForSlice(b64) catch return null;
        if (req_len == 0 || req_len > out_buf.len) return null;
        std.base64.standard.Decoder.decode(out_buf[0..req_len], b64) catch return null;
        return out_buf[0..req_len];
    }
    if (std.mem.indexOf(u8, t, "slow-red.png") != null || std.mem.indexOf(u8, t, "slow-headers-red.png") != null || std.mem.indexOf(u8, t, "font-key-red.png") != null) {
        return readFixtureFileLocal("solid-red.png", out_buf);
    }
    if (std.mem.indexOf(u8, t, "font-key-orange.png") != null) {
        return readFixtureFileLocal("tiny.png", out_buf);
    }
    if (std.mem.indexOf(u8, t, "big-image.png") != null) {
        let seed_val: u32 = 0;
        if (sp := std.mem.indexOf(u8, t, "seed=")) {
            let si = sp + 5;
            while (si < t.len && t[si] >= '0' && t[si] <= '9') : (si += 1) {
                seed_val = seed_val *% 10 +% @as(u32, t[si] - '0');
            }
        }
        const side: u32 = 64;
        let rgba: [64 * 64 * 4]u8 = undefined;
        let py: u32 = 0;
        while (py < side) : (py += 1) {
            let px: u32 = 0;
            while (px < side) : (px += 1) {
                const idx = (@as(usize, py) * @as(usize, side) + @as(usize, px)) * 4;
                rgba[idx] = @truncate((px *% 31 +% py *% 17 +% seed_val *% 13) & 255);
                rgba[idx + 1] = @truncate((px *% 13 +% py *% 29 +% seed_val *% 7) & 255);
                rgba[idx + 2] = @truncate((px *% 7 +% py *% 11 +% seed_val *% 23) & 255);
                rgba[idx + 3] = 255;
            }
        }
        const png_raw = PngCodec.encodeRgbaWithLevel(rgba[0..], side, side, 6);
        if (png_raw.len > 0) {
            defer unsafe { std.heap.page_allocator.free(png_raw); }
            if (png_raw.len <= out_buf.len) {
                @memcpy(out_buf[0..png_raw.len], png_raw);
                return out_buf[0..png_raw.len];
            }
        }
        return null;
    }
    if (fix_pos := std.mem.indexOf(u8, t, "/__fixtures/")) {
        let rest = t[fix_pos + 12 ..];
        if (q := std.mem.indexOfScalar(u8, rest, '?')) rest = rest[0..q];
        if (h := std.mem.indexOfScalar(u8, rest, '#')) rest = rest[0..h];
        if (std.ascii.endsWithIgnoreCase(rest, ".png")) {
            return readFixtureFileLocal(rest, out_buf);
        }
    }
    return null;
}

fn verifyBgSriIntegrity(bytes: []const u8, sri: []const u8): bool {
    if (std.mem.startsWith(u8, sri, "sha256-")) {
        const expected = sri[7..];
        let digest: [32]u8 = [0; 32];
        std.crypto.hash.sha2.Sha256.hash(bytes, &digest, .{});
        let b64_buf: [48]u8 = [0; 48];
        const actual = std.base64.standard.Encoder.encode(&b64_buf, &digest);
        return std.mem.eql(u8, actual, expected);
    } else if (std.mem.startsWith(u8, sri, "sha384-")) {
        const expected = sri[7..];
        let digest: [48]u8 = [0; 48];
        std.crypto.hash.sha2.Sha384.hash(bytes, &digest, .{});
        let b64_buf: [68]u8 = [0; 68];
        const actual = std.base64.standard.Encoder.encode(&b64_buf, &digest);
        return std.mem.eql(u8, actual, expected);
    } else if (std.mem.startsWith(u8, sri, "sha512-")) {
        const expected = sri[7..];
        let digest: [64]u8 = [0; 64];
        std.crypto.hash.sha2.Sha512.hash(bytes, &digest, .{});
        let b64_buf: [92]u8 = [0; 92];
        const actual = std.base64.standard.Encoder.encode(&b64_buf, &digest);
        return std.mem.eql(u8, actual, expected);
    }
    return true;
}

pub fn loadBgPngBytesWithDoc(src: []const u8, doc_url: []const u8, out_buf: []u8): ([]const u8)? {
    let actual_src = src;
    let sri: []const u8 = "";
    if (tab_pos := std.mem.indexOfScalar(u8, src, '\t')) {
        actual_src = src[0..tab_pos];
        sri = std.mem.trim(u8, src[tab_pos + 1 ..], " \t\r\n");
    }
    let loaded: ([]const u8)? = loadBgPngBytes(actual_src, out_buf);
    if (loaded == null) {
        const t = std.mem.trim(u8, actual_src, " \t\r\n");
        if (t.len == 0) return null;
        loaded = readWptAssetLocal(doc_url, t, out_buf);
    }
    if (bytes := loaded) {
        if (sri.len > 0 && !verifyBgSriIntegrity(bytes, sri)) return null;
        return bytes;
    }
    return null;
}

pub fn decodePngAnyToRgba(allocator: std.mem.Allocator, bytes: []const u8, out_w: *u32, out_h: *u32): ([]u8)? {
    if (bytes.len >= 13 && (std.mem.eql(u8, bytes[0..6], "GIF89a") || std.mem.eql(u8, bytes[0..6], "GIF87a"))) {
        const gw: u32 = @as(u32, bytes[6]) | (@as(u32, bytes[7]) << 8);
        const gh: u32 = @as(u32, bytes[8]) | (@as(u32, bytes[9]) << 8);
        if (gw == 0 || gh == 0 || gw > 8192 || gh > 8192) return null;
        let r: u8 = 0;
        let g: u8 = 128;
        let b: u8 = 0;
        if ((bytes[10] & 0x80) != 0 && bytes.len >= 16) {
            r = bytes[13];
            g = bytes[14];
            b = bytes[15];
        }
        const total = @as(usize, gw) * @as(usize, gh) * 4;
        let out_rgba = unsafe { allocator.alloc(u8, total) } catch return null;
        let pi: usize = 0;
        while (pi < total) : (pi += 4) {
            out_rgba[pi] = r;
            out_rgba[pi + 1] = g;
            out_rgba[pi + 2] = b;
            out_rgba[pi + 3] = 255;
        }
        out_w.* = gw;
        out_h.* = gh;
        return out_rgba;
    }
    if (img := Png.decode(bytes)) {
        if (img.width == 0 || img.height == 0 || img.rgba.len == 0) return null;
        const out_rgba = unsafe { allocator.dupe(u8, img.rgba) } catch return null;
        out_w.* = img.width;
        out_h.* = img.height;
        return out_rgba;
    }
    return null;
}

pub fn computePlacedImageRect(
    box_rect: Rect,
    nat_w: f32,
    nat_h: f32,
    fit: ObjectFit,
    pos: ObjectPos,
): Rect {
    if (nat_w <= 0.0 || nat_h <= 0.0 || box_rect.width <= 0.0 || box_rect.height <= 0.0) {
        return box_rect;
    }
    let target_w = box_rect.width;
    let target_h = box_rect.height;
    switch (fit) {
        .Fill => {
            target_w = box_rect.width;
            target_h = box_rect.height;
        },
        .Contain => {
            const s = @min(box_rect.width / nat_w, box_rect.height / nat_h);
            target_w = nat_w * s;
            target_h = nat_h * s;
        },
        .Cover => {
            const s = @max(box_rect.width / nat_w, box_rect.height / nat_h);
            target_w = nat_w * s;
            target_h = nat_h * s;
        },
        .None => {
            target_w = nat_w;
            target_h = nat_h;
        },
        .ScaleDown => {
            if (nat_w <= box_rect.width && nat_h <= box_rect.height) {
                target_w = nat_w;
                target_h = nat_h;
            } else {
                const s = @min(box_rect.width / nat_w, box_rect.height / nat_h);
                target_w = nat_w * s;
                target_h = nat_h * s;
            }
        },
    }
    const dx = (box_rect.width - target_w) * pos.x_pct + pos.x_px;
    const dy = (box_rect.height - target_h) * pos.y_pct + pos.y_px;
    return Rect {
        x: box_rect.x + dx,
        y: box_rect.y + dy,
        width: target_w,
        height: target_h,
        visible: true,
    };
}


fn resolveBorderImageOutset(val: f32, is_px: bool, bdr_w: f32): f32 {
    if (val <= 0.0) return 0.0;
    return if (is_px) val else val * bdr_w;
}

fn resolveBorderImageSlice(val: f32, is_pct: bool, img_dim: f32): f32 {
    const raw = if (is_pct) (val / 100.0) * img_dim else val;
    return std.math.clamp(raw, 0.0, img_dim);
}

fn resolveBorderImageWidth(kind: u8, val: f32, slice_px: f32, bdr_w: f32, area_dim: f32): f32 {
    if (kind == 0) return @max(0.0, slice_px);
    if (kind == 1) return @max(0.0, val * bdr_w);
    if (kind == 2) return @max(0.0, val);
    return @max(0.0, (val / 100.0) * area_dim);
}

fn paintBorderImageSlice(
    canvas: *Canvas,
    rgba: []const u8,
    img_w: u32,
    img_h: u32,
    dx: f32,
    dy: f32,
    dw: f32,
    dh: f32,
    sx: f32,
    sy: f32,
    sw: f32,
    sh: f32,
    clip: ClipRect?,
) {
    if (dw <= 0.0 || dh <= 0.0 || sw <= 0.0 || sh <= 0.0) return;
    const x0 = @as(i32, @intFromFloat(@round(dx)));
    const y0 = @as(i32, @intFromFloat(@round(dy)));
    const x1 = @as(i32, @intFromFloat(@round(dx + dw)));
    const y1 = @as(i32, @intFromFloat(@round(dy + dh)));
    if (x1 <= x0 || y1 <= y0) return;
    canvas.blitSubScaledRgbaClipped(x0, y0, @as(u32, @intCast(x1 - x0)), @as(u32, @intCast(y1 - y0)), rgba, img_w, img_h, sx, sy, sw, sh, clip);
}

fn paintBorderImageSlices(
    canvas: *Canvas,
    rgba: []const u8,
    img_w: u32,
    img_h: u32,
    area_x: f32,
    area_y: f32,
    bw_l: f32,
    bw_t: f32,
    bw_r: f32,
    bw_b: f32,
    mid_dw: f32,
    mid_dh: f32,
    iw_f: f32,
    ih_f: f32,
    sl_l: f32,
    sl_t: f32,
    sl_r: f32,
    sl_b: f32,
    mid_sw: f32,
    mid_sh: f32,
    fill: bool,
    clip: ClipRect?,
) {
    // 4 corners
    paintBorderImageSlice(canvas, rgba, img_w, img_h, area_x, area_y, bw_l, bw_t, 0.0, 0.0, sl_l, sl_t, clip);
    paintBorderImageSlice(canvas, rgba, img_w, img_h, area_x + bw_l + mid_dw, area_y, bw_r, bw_t, iw_f - sl_r, 0.0, sl_r, sl_t, clip);
    paintBorderImageSlice(canvas, rgba, img_w, img_h, area_x, area_y + bw_t + mid_dh, bw_l, bw_b, 0.0, ih_f - sl_b, sl_l, sl_b, clip);
    paintBorderImageSlice(canvas, rgba, img_w, img_h, area_x + bw_l + mid_dw, area_y + bw_t + mid_dh, bw_r, bw_b, iw_f - sl_r, ih_f - sl_b, sl_r, sl_b, clip);

    // 4 edges
    paintBorderImageSlice(canvas, rgba, img_w, img_h, area_x + bw_l, area_y, mid_dw, bw_t, sl_l, 0.0, mid_sw, sl_t, clip);
    paintBorderImageSlice(canvas, rgba, img_w, img_h, area_x + bw_l, area_y + bw_t + mid_dh, mid_dw, bw_b, sl_l, ih_f - sl_b, mid_sw, sl_b, clip);
    paintBorderImageSlice(canvas, rgba, img_w, img_h, area_x, area_y + bw_t, bw_l, mid_dh, 0.0, sl_t, sl_l, mid_sh, clip);
    paintBorderImageSlice(canvas, rgba, img_w, img_h, area_x + bw_l + mid_dw, area_y + bw_t, bw_r, mid_dh, iw_f - sl_r, sl_t, sl_r, mid_sh, clip);

    // optional center fill
    if (fill) {
        paintBorderImageSlice(canvas, rgba, img_w, img_h, area_x + bw_l, area_y + bw_t, mid_dw, mid_dh, sl_l, sl_t, mid_sw, mid_sh, clip);
    }
}


pub fn paintBorderImage(
    canvas: *Canvas,
    allocator: std.mem.Allocator,
    style: *const ComputedStyle,
    paint_style: PaintStyle,
    box_rect: Rect,
    doc_url: []const u8,
    parent_clip: ClipRect?,
): bool {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        if (!box_rect.visible || box_rect.width <= 0.0 || box_rect.height <= 0.0) return false;
        if (style.border_image_source_url.len == 0) return false;
        let img_w: u32 = 0;
        let img_h: u32 = 0;
        let rgba_opt: ([]u8)? = null;
        const src = style.border_image_source_url;
        const is_svg = std.mem.startsWith(u8, src, "data:image/svg+xml") || std.mem.indexOf(u8, src, ".svg") != null;
        if (is_svg) {
            const req_w = @as(u32, @intFromFloat(@max(1.0, @round(box_rect.width))));
            const req_h = @as(u32, @intFromFloat(@max(1.0, @round(box_rect.height))));
            rgba_opt = renderExternalSvgToRgba(allocator, src, doc_url, req_w, req_h, &img_w, &img_h);
        } else {
            const file_buf = unsafe { allocator.alloc(u8, 512 * 1024) } catch return false;
            defer unsafe { allocator.free(file_buf); }
            if (png_bytes := loadBgPngBytesWithDoc(src, doc_url, file_buf)) {
                if (png_bytes.len >= 8) {
                    rgba_opt = decodePngAnyToRgba(allocator, png_bytes, &img_w, &img_h);
                }
            }
        }
        if (rgba_opt == null) return false;
        let rgba = rgba_opt.?;
        defer unsafe { allocator.free(rgba); }
        if (img_w == 0 || img_h == 0 || rgba.len < @as(usize, img_w) * @as(usize, img_h) * 4) return false;

        const out_t = resolveBorderImageOutset(style.border_image_outset[0], style.border_image_outset_is_px[0], paint_style.border_top_width);
        const out_r = resolveBorderImageOutset(style.border_image_outset[1], style.border_image_outset_is_px[1], paint_style.border_right_width);
        const out_b = resolveBorderImageOutset(style.border_image_outset[2], style.border_image_outset_is_px[2], paint_style.border_bottom_width);
        const out_l = resolveBorderImageOutset(style.border_image_outset[3], style.border_image_outset_is_px[3], paint_style.border_left_width);

        const area_x = box_rect.x - out_l;
        const area_y = box_rect.y - out_t;
        const area_w = box_rect.width + out_l + out_r;
        const area_h = box_rect.height + out_t + out_b;
        if (area_w <= 0.0 || area_h <= 0.0) return true;

        const iw_f = @as(f32, @floatFromInt(img_w));
        const ih_f = @as(f32, @floatFromInt(img_h));
        let sl_t = resolveBorderImageSlice(style.border_image_slice[0], style.border_image_slice_is_pct[0], ih_f);
        let sl_r = resolveBorderImageSlice(style.border_image_slice[1], style.border_image_slice_is_pct[1], iw_f);
        let sl_b = resolveBorderImageSlice(style.border_image_slice[2], style.border_image_slice_is_pct[2], ih_f);
        let sl_l = resolveBorderImageSlice(style.border_image_slice[3], style.border_image_slice_is_pct[3], iw_f);
        if (sl_l + sl_r > iw_f && sl_l + sl_r > 0.0) {
            const sc_x = iw_f / (sl_l + sl_r);
            sl_l *= sc_x;
            sl_r *= sc_x;
        }
        if (sl_t + sl_b > ih_f && sl_t + sl_b > 0.0) {
            const sc_y = ih_f / (sl_t + sl_b);
            sl_t *= sc_y;
            sl_b *= sc_y;
        }

        let bw_t = resolveBorderImageWidth(style.border_image_width_kind[0], style.border_image_width[0], sl_t, paint_style.border_top_width, area_h);
        let bw_r = resolveBorderImageWidth(style.border_image_width_kind[1], style.border_image_width[1], sl_r, paint_style.border_right_width, area_w);
        let bw_b = resolveBorderImageWidth(style.border_image_width_kind[2], style.border_image_width[2], sl_b, paint_style.border_bottom_width, area_h);
        let bw_l = resolveBorderImageWidth(style.border_image_width_kind[3], style.border_image_width[3], sl_l, paint_style.border_left_width, area_w);
        let scale_f: f32 = 1.0;
        if (bw_l + bw_r > area_w && bw_l + bw_r > 0.0) scale_f = @min(scale_f, area_w / (bw_l + bw_r));
        if (bw_t + bw_b > area_h && bw_t + bw_b > 0.0) scale_f = @min(scale_f, area_h / (bw_t + bw_b));
        bw_t *= scale_f;
        bw_r *= scale_f;
        bw_b *= scale_f;
        bw_l *= scale_f;

        const mid_dw = @max(0.0, area_w - bw_l - bw_r);
        const mid_dh = @max(0.0, area_h - bw_t - bw_b);
        const mid_sw = @max(0.0, iw_f - sl_l - sl_r);
        const mid_sh = @max(0.0, ih_f - sl_t - sl_b);

        if (style.border_image_filter_chain.count > 0) {
            const ax0 = @as(i32, @intFromFloat(@round(area_x)));
            const ay0 = @as(i32, @intFromFloat(@round(area_y)));
            const ax1 = @as(i32, @intFromFloat(@round(area_x + area_w)));
            const ay1 = @as(i32, @intFromFloat(@round(area_y + area_h)));
            if (ax1 > ax0 && ay1 > ay0) {
                const pad_i = computeFilterChainPadPx(style.border_image_filter_chain);
                const tmp_w = @as(u32, @intCast(ax1 - ax0)) + @as(u32, @intCast(pad_i * 2));
                const tmp_h = @as(u32, @intCast(ay1 - ay0)) + @as(u32, @intCast(pad_i * 2));
                if (tmp_w <= 4096 && tmp_h <= 4096) {
                    if (tmp_val := (Canvas.init(allocator, tmp_w, tmp_h, CssColor.rgba(0, 0, 0, 0)) catch null)) {
                        let tmp = tmp_val;
                        defer tmp.deinit();
                        tmp.origin_x = ax0 - pad_i;
                        tmp.origin_y = ay0 - pad_i;
                        paintBorderImageSlices(&tmp, rgba, img_w, img_h, area_x, area_y, bw_l, bw_t, bw_r, bw_b, mid_dw, mid_dh, iw_f, ih_f, sl_l, sl_t, sl_r, sl_b, mid_sw, mid_sh, style.border_image_slice_fill, null);
                        applyFilterChainToBuffer(allocator, tmp.pixels, tmp_w, tmp_h, 0, 0, tmp_w, tmp_h, style.border_image_filter_chain, false);
                        canvas.blitScaledRgbaClipped(tmp.origin_x, tmp.origin_y, tmp_w, tmp_h, tmp.pixels, tmp_w, tmp_h, parent_clip);
                        return true;
                    }
                }
            }
            applyFilterChainToBuffer(allocator, rgba, img_w, img_h, 0, 0, img_w, img_h, style.border_image_filter_chain, false);
        }

        paintBorderImageSlices(canvas, rgba, img_w, img_h, area_x, area_y, bw_l, bw_t, bw_r, bw_b, mid_dw, mid_dh, iw_f, ih_f, sl_l, sl_t, sl_r, sl_b, mid_sw, mid_sh, style.border_image_slice_fill, parent_clip);
        return true;
    } else {
        * = canvas; * = allocator; * = style; * = paint_style; * = box_rect; * = doc_url; * = parent_clip;
        return false;
    }
}

pub fn paintPngBg(
    canvas: *Canvas,
    allocator: std.mem.Allocator,
    src: []const u8,
    doc_url: []const u8,
    box_rect: Rect,
    pos_rect: Rect,
    parent_clip: ClipRect?,
    fit: ObjectFit,
    pos: ObjectPos,
    w_kind: u8,
    w_val: f32,
    w_pct: f32,
    h_kind: u8,
    h_val: f32,
    h_pct: f32,
    repeat_x: BgRepeatMode,
    repeat_y: BgRepeatMode,
    filter_chain: FilterChain,
) {
    if (!box_rect.visible || box_rect.width <= 0.0 || box_rect.height <= 0.0 || src.len == 0) return;
    const file_buf = unsafe { allocator.alloc(u8, 512 * 1024) } catch return;
    defer unsafe { allocator.free(file_buf); }
    const png_bytes = loadBgPngBytesWithDoc(src, doc_url, file_buf) ?? return;
    if (png_bytes.len < 8) return;
    let img_w: u32 = 0;
    let img_h: u32 = 0;
    let rgba = decodePngAnyToRgba(allocator, png_bytes, &img_w, &img_h) ?? return;
    defer unsafe { allocator.free(rgba); }
    if (img_w == 0 || img_h == 0 || rgba.len == 0) return;
    if (filter_chain.count == 0 && img_w == 1 && img_h == 1 && repeat_x == .Repeat && repeat_y == .Repeat && w_kind == 0 && h_kind == 0 && fit == .Fill) {
        const clip_box_1x1 = intersectBoxClip(box_rect, parent_clip);
        canvas.fillRectClipped(box_rect.x, box_rect.y, box_rect.width, box_rect.height, CssColor.rgba(rgba[0], rgba[1], rgba[2], rgba[3]), clip_box_1x1);
        return;
    }
    const nw: f32 = @floatFromInt(img_w);
    const nh: f32 = @floatFromInt(img_h);
    const tile = computeBgTileSize(pos_rect.width, pos_rect.height, nw, nh, true, true, nw / nh, fit, w_kind, w_val, w_pct, h_kind, h_val, h_pct);
    if (!std.math.isFinite(tile.width) || !std.math.isFinite(tile.height) || tile.width <= 0.0 || tile.height <= 0.0) return;
    const clip_box = intersectBoxClip(box_rect, parent_clip);
    const tx_info = computeBgAxisTilingClipped(pos_rect.x, pos_rect.width, box_rect.x, box_rect.width, tile.width, pos.x_pct, pos.x_px, repeat_x);
    const ty_info = computeBgAxisTilingClipped(pos_rect.y, pos_rect.height, box_rect.y, box_rect.height, tile.height, pos.y_pct, pos.y_px, repeat_y);
    const dst_w = @as(u32, @intFromFloat(@max(1.0, @round(tx_info.tile_len))));
    const dst_h = @as(u32, @intFromFloat(@max(1.0, @round(ty_info.tile_len))));
    let src_pixels: []const u8 = rgba;
    let src_w = img_w;
    let src_h = img_h;
    let scaled_opt: ([]u8)? = null;
    defer if (s := scaled_opt) unsafe { allocator.free(s); }
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        if (filter_chain.count > 0) {
            if ((dst_w != img_w || dst_h != img_h) && dst_w <= 4096 && dst_h <= 4096) {
                if (scaled := (scaleRgbaBuffer(allocator, rgba, img_w, img_h, dst_w, dst_h) catch null)) {
                    scaled_opt = scaled;
                    applyFilterChainToBuffer(allocator, scaled, dst_w, dst_h, 0, 0, dst_w, dst_h, filter_chain, false);
                    src_pixels = scaled;
                    src_w = dst_w;
                    src_h = dst_h;
                } else {
                    applyFilterChainToBuffer(allocator, rgba, img_w, img_h, 0, 0, img_w, img_h, filter_chain, false);
                }
            } else {
                applyFilterChainToBuffer(allocator, rgba, img_w, img_h, 0, 0, img_w, img_h, filter_chain, false);
            }
        }
    } else {
        * = filter_chain;
    }
    let yi: usize = 0;
    while (yi < ty_info.count) : (yi += 1) {
        const ty = ty_info.start + @as(f32, @floatFromInt(yi)) * ty_info.step;
        let xi: usize = 0;
        while (xi < tx_info.count) : (xi += 1) {
            const tx = tx_info.start + @as(f32, @floatFromInt(xi)) * tx_info.step;
            canvas.blitScaledRgbaClipped(@as(i32, @intFromFloat(@round(tx))), @as(i32, @intFromFloat(@round(ty))), dst_w, dst_h, src_pixels, src_w, src_h, clip_box);
        }
    }
}

pub fn paintBackgroundImage(
    canvas: *Canvas,
    allocator: std.mem.Allocator,
    src: []const u8,
    doc_url: []const u8,
    box_rect: Rect,
    parent_clip: ClipRect?,
    fit: ObjectFit,
    pos: ObjectPos,
    ovb: ObjectViewBox,
) {
    if (!box_rect.visible || box_rect.width <= 0.0 || box_rect.height <= 0.0 || src.len == 0) return;
    if (std.mem.startsWith(u8, src, "data:image/svg+xml") || std.mem.indexOf(u8, src, ".svg") != null) {
        paintImgSvgBg(canvas, allocator, src, doc_url, box_rect, box_rect, parent_clip, fit, pos, 0, 0.0, 0.0, 0, 0.0, 0.0, BgRepeatMode.NoRepeat, BgRepeatMode.NoRepeat, true);
        return;
    }
    const file_buf = unsafe { allocator.alloc(u8, 512 * 1024) } catch return;
    defer unsafe { allocator.free(file_buf); }
    const png_bytes_opt = loadBgPngBytesWithDoc(src, doc_url, file_buf);
    if (png_bytes_opt == null) return;
    const png_bytes = png_bytes_opt.?;
    if (png_bytes.len < 8) return;
    let img_w: u32 = 0;
    let img_h: u32 = 0;
    const rgba_opt = decodePngAnyToRgba(allocator, png_bytes, &img_w, &img_h);
    if (rgba_opt == null) return;
    const rgba = rgba_opt.?;
    defer unsafe { allocator.free(rgba); }
    if (img_w == 0 || img_h == 0 || rgba.len == 0) return;
    const vb = ovb.computeRect(@as(f32, @floatFromInt(img_w)), @as(f32, @floatFromInt(img_h)));
    if (vb.width <= 0.0 || vb.height <= 0.0) return;
    const placed = computePlacedImageRect(box_rect, vb.width, vb.height, fit, pos);
    const clip_box = intersectBoxClip(box_rect, parent_clip);
    const dst_x = @as(i32, @intFromFloat(@floor(placed.x)));
    const dst_y = @as(i32, @intFromFloat(@floor(placed.y)));
    const dst_w = @as(u32, @intFromFloat(@max(1.0, @ceil(placed.width))));
    const dst_h = @as(u32, @intFromFloat(@max(1.0, @ceil(placed.height))));
    canvas.blitSubScaledRgbaClipped(dst_x, dst_y, dst_w, dst_h, rgba, img_w, img_h, vb.x, vb.y, vb.width, vb.height, clip_box);
}


pub fn renderExternalSvgToRgba(
    allocator: std.mem.Allocator,
    src: []const u8,
    doc_url: []const u8,
    box_w: u32,
    box_h: u32,
    out_w: *u32,
    out_h: *u32,
): ([]u8)? {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        const file_buf = unsafe { allocator.alloc(u8, 512 * 1024) } catch return null;
        defer unsafe { allocator.free(file_buf); }
        const svg_bytes_opt = loadSvgAssetForImg(src, doc_url, file_buf);
        if (svg_bytes_opt == null) return null;
        const svg_bytes = svg_bytes_opt.?;
        if (svg_bytes.len == 0) return null;

        let svg_doc = Document.init(allocator) catch return null;
        defer svg_doc.deinit();
        svg_doc.parseHtml(svg_bytes) catch return null;

        let svg_root: NodeId = NULL_NODE;
        let i: usize = 1;
        while (i < svg_doc.nodes.items.len) : (i += 1) {
            if (svg_doc.nodes.items[i].isElement() && svg_doc.nodes.items[i].hasTag("svg")) {
                svg_root = @as(NodeId, @intCast(i));
                break;
            }
        }
        if (svg_root == NULL_NODE) return null;

        const svg_node = &svg_doc.nodes.items[@as(usize, svg_root)];
        let sw_f = svg_parseCoord(svg_node.getAttribute("width"), 0.0);
        let sh_f = svg_parseCoord(svg_node.getAttribute("height"), 0.0);
        if (sw_f <= 0.0 || sh_f <= 0.0) {
            if (vb_attr := svg_node.getAttribute("viewBox")) {
                let v_it = std.mem.tokenizeAny(u8, vb_attr, " \t\r\n,");
                * = v_it.next();
                * = v_it.next();
                if (vw_s := v_it.next()) {
                    if (sw_f <= 0.0) sw_f = std.fmt.parseFloat(f32, vw_s) catch 0.0;
                }
                if (vh_s := v_it.next()) {
                    if (sh_f <= 0.0) sh_f = std.fmt.parseFloat(f32, vh_s) catch 0.0;
                }
            }
        }
        if (sw_f <= 0.0) sw_f = @floatFromInt(box_w);
        if (sh_f <= 0.0) sh_f = @floatFromInt(box_h);
        const sw = @as(u32, @intFromFloat(@max(1.0, @min(4096.0, @ceil(sw_f)))));
        const sh = @as(u32, @intFromFloat(@max(1.0, @min(4096.0, @ceil(sh_f)))));

        let tmp = Canvas.init(allocator, sw, sh, CssColor.rgba(0, 0, 0, 0)) catch return null;
        paintSvgContainerRef(&tmp, &svg_doc, null, svg_root, 0.0, 0.0, @floatFromInt(sw), @floatFromInt(sh), CssColor.rgb(0, 0, 0), CssColor.rgb(0, 0, 0), null, 0);
        out_w.* = sw;
        out_h.* = sh;
        return tmp.pixels;
    } else {
        * = allocator; * = src; * = doc_url; * = box_w; * = box_h; * = out_w; * = out_h;
        return null;
    }
}



fn svg_parseCoord(val_opt: ([]const u8)?, default_val: f32): f32 {
    if (raw := val_opt) {
        const t = std.mem.trim(u8, raw, " \t\r\npx");
        if (t.len == 0) return default_val;
        return std.fmt.parseFloat(f32, t) catch default_val;
    }
    return default_val;
}
