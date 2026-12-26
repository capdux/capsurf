// src/render/paint/canvas.cp
// Core 2D software canvas, clip shapes, corner math, raster/text/blit primitives,
// screenshot options, and paged print transform helpers.

import * as BuildProfile from "../../build_profile.cp";
import { Document, NodeData, NodeType, NodeId, NULL_NODE } from "../../dom/dom.cp";
import { ComputedStyle, ResolvedPaintStyle, CssPosition, CssTextAlign, CssUnit, CornerShape, Visibility, OverflowMode, BgGradientKind, BackgroundClip, MaskImageKind, MaskMode, CssMaskComposite, MaskClip, MaskPosAxis, BgGradient, FloatMode, FlexDirection, ListStyleType, ListStylePosition, ObjectFit, BgSizeKeyword, BgRepeatMode, ObjectPos, ObjectViewBox, ObjectViewBoxRect, ClipPath, ClipPathKind, ClipRadiusKind, ClipRefBox, CaptionSide, BorderCollapse, WhiteSpace, DisplayInside, FilterOpKind, FilterOp, FilterChain, CssFontVariantCaps, PROP_DISPLAY, PROP_LIST_STYLE_TYPE, formatListMarker } from "../../css/cascade.cp";
import { isBidiFormatControl } from "../../css/bidi.cp";
import { Rect, LayoutBox } from "../../layout/layout.cp";
import { InlineBoxFragmentRecord, TextRunFragmentRecord } from "../../layout/layout_model.cp";
import { CssColor } from "cap:css";

pub type Color = CssColor;
pub type PaintStyle = ResolvedPaintStyle;

pub struct CollapsedCornerColors {
    tl: CssColor = CssColor.rgba(0, 0, 0, 0),
    tr: CssColor = CssColor.rgba(0, 0, 0, 0),
    br: CssColor = CssColor.rgba(0, 0, 0, 0),
    bl: CssColor = CssColor.rgba(0, 0, 0, 0),
}

pub struct ClipRect {
    x0: i32 = 0;
    y0: i32 = 0;
    x1: i32 = 0;
    y1: i32 = 0;

    static fn fromRect(r: Rect): ClipRect {
        return ClipRect {
            x0: @as(i32, @intFromFloat(@floor(r.x))),
            y0: @as(i32, @intFromFloat(@floor(r.y))),
            x1: @as(i32, @intFromFloat(@ceil(r.x + r.width))),
            y1: @as(i32, @intFromFloat(@ceil(r.y + r.height))),
        };
    }

    fn intersect(other: ClipRect): ClipRect {
        return ClipRect {
            x0: @max(_.x0, other.x0),
            y0: @max(_.y0, other.y0),
            x1: @min(_.x1, other.x1),
            y1: @min(_.y1, other.y1),
        };
    }
}

pub struct ResolvedClipShape {
    kind: ClipPathKind = ClipPathKind.None;
    cx: f32 = 0.0;
    cy: f32 = 0.0;
    rx: f32 = 0.0;
    ry: f32 = 0.0;
    fill_rule_evenodd: bool = false;
    round_radius: f32 = 0.0;
    point_count: usize = 0;
    px: [32]f32 = [0.0; 32];
    py: [32]f32 = [0.0; 32];

    fn contains(x: i32, y: i32): bool {
        const fx = @as(f32, @floatFromInt(x)) + 0.5;
        const fy = @as(f32, @floatFromInt(y)) + 0.5;
        if (_.kind == ClipPathKind.Box) {
            if (_.round_radius > 0.0 && _.rx > 0.0 && _.ry > 0.0) {
                const rr = @min(_.round_radius, @min(_.rx * 0.5, _.ry * 0.5));
                const rcx = _.cx + _.rx * 0.5;
                const rcy = _.cy + _.ry * 0.5;
                const dx = @abs(fx - rcx) - (_.rx * 0.5 - rr);
                const dy = @abs(fy - rcy) - (_.ry * 0.5 - rr);
                const out_dist = @sqrt(@max(dx, 0.0) * @max(dx, 0.0) + @max(dy, 0.0) * @max(dy, 0.0)) + @min(@max(dx, dy), 0.0) - rr;
                return out_dist <= 0.0;
            }
            return fx >= _.cx && fx <= _.cx + _.rx && fy >= _.cy && fy <= _.cy + _.ry;
        }
        if (_.kind == ClipPathKind.Circle || _.kind == ClipPathKind.Ellipse) {
            if (_.rx <= 0.0 || _.ry <= 0.0) return false;
            const dx = (fx - _.cx) / _.rx;
            const dy = (fy - _.cy) / _.ry;
            return (dx * dx + dy * dy) <= 1.0;
        }
        if (_.kind == ClipPathKind.Polygon) {
            const count = _.point_count;
            if (count < 3) return false;
            if (_.round_radius > 0.0 && count == 4) {
                const min_x = @min(@min(_.px[0], _.px[1]), @min(_.px[2], _.px[3]));
                const max_x = @max(@max(_.px[0], _.px[1]), @max(_.px[2], _.px[3]));
                const min_y = @min(@min(_.py[0], _.py[1]), @min(_.py[2], _.py[3]));
                const max_y = @max(@max(_.py[0], _.py[1]), @max(_.py[2], _.py[3]));
                const is_rect = ((_.px[0] == min_x || _.px[0] == max_x) && (_.py[0] == min_y || _.py[0] == max_y)) &&
                    ((_.px[1] == min_x || _.px[1] == max_x) && (_.py[1] == min_y || _.py[1] == max_y)) &&
                    ((_.px[2] == min_x || _.px[2] == max_x) && (_.py[2] == min_y || _.py[2] == max_y)) &&
                    ((_.px[3] == min_x || _.px[3] == max_x) && (_.py[3] == min_y || _.py[3] == max_y));
                if (is_rect) {
                    const rw = max_x - min_x;
                    const rh = max_y - min_y;
                    if (rw <= 0.0 || rh <= 0.0) return false;
                    const rr = @min(_.round_radius, @min(rw * 0.5, rh * 0.5));
                    const rcx = min_x + rw * 0.5;
                    const rcy = min_y + rh * 0.5;
                    const dx = @abs(fx - rcx) - (rw * 0.5 - rr);
                    const dy = @abs(fy - rcy) - (rh * 0.5 - rr);
                    const out_dist = @sqrt(@max(dx, 0.0) * @max(dx, 0.0) + @max(dy, 0.0) * @max(dy, 0.0)) + @min(@max(dx, dy), 0.0) - rr;
                    return out_dist <= 0.0;
                }
            }
            if (_.fill_rule_evenodd) {
                let inside = false;
                let i: usize = 0;
                let j: usize = count - 1;
                while (i < count) : (i += 1) {
                    const xi = _.px[i];
                    const yi = _.py[i];
                    const xj = _.px[j];
                    const yj = _.py[j];
                    if ((yi > fy) != (yj > fy)) {
                        const intersect_x = xj + (fy - yj) * (xi - xj) / (yi - yj);
                        if (fx < intersect_x) {
                            inside = !inside;
                        }
                    }
                    j = i;
                }
                return inside;
            } else {
                let winding: i32 = 0;
                let i: usize = 0;
                let j: usize = count - 1;
                while (i < count) : (i += 1) {
                    const xj = _.px[j];
                    const yj = _.py[j];
                    const xi = _.px[i];
                    const yi = _.py[i];
                    if (yj <= fy) {
                        if (yi > fy) {
                            const cross = (xi - xj) * (fy - yj) - (fx - xj) * (yi - yj);
                            if (cross > 0.0) winding += 1;
                        }
                    } else {
                        if (yi <= fy) {
                            const cross = (xi - xj) * (fy - yj) - (fx - xj) * (yi - yj);
                            if (cross < 0.0) winding -= 1;
                        }
                    }
                    j = i;
                }
                return winding != 0;
            }
        }
        return true;
    }

    fn coverage(x: i32, y: i32): f32 {
        const fx = @as(f32, @floatFromInt(x)) + 0.5;
        const fy = @as(f32, @floatFromInt(y)) + 0.5;
        if (_.kind == ClipPathKind.Circle) {
            if (_.rx <= 0.0) return 0.0;
            const dx = fx - _.cx;
            const dy = fy - _.cy;
            const out_dist = @sqrt(dx * dx + dy * dy) - _.rx;
            return std.math.clamp(0.5 - out_dist, 0.0, 1.0);
        }
        if (_.kind == ClipPathKind.Ellipse) {
            if (_.rx <= 0.0 || _.ry <= 0.0) return 0.0;
            const nx = (fx - _.cx) / _.rx;
            const ny = (fy - _.cy) / _.ry;
            const len = @sqrt(nx * nx + ny * ny);
            if (len <= 0.0) return 1.0;
            const gx = nx / _.rx;
            const gy = ny / _.ry;
            const g = @sqrt(gx * gx + gy * gy);
            if (g <= 0.0) return 1.0;
            const out_dist = (len - 1.0) * len / g;
            return std.math.clamp(0.5 - out_dist, 0.0, 1.0);
        }
        if (_.kind == ClipPathKind.Box) {
            if (_.round_radius > 0.0 && _.rx > 0.0 && _.ry > 0.0) {
                const rr = @min(_.round_radius, @min(_.rx * 0.5, _.ry * 0.5));
                const rcx = _.cx + _.rx * 0.5;
                const rcy = _.cy + _.ry * 0.5;
                const dx = @abs(fx - rcx) - (_.rx * 0.5 - rr);
                const dy = @abs(fy - rcy) - (_.ry * 0.5 - rr);
                const out_dist = @sqrt(@max(dx, 0.0) * @max(dx, 0.0) + @max(dy, 0.0) * @max(dy, 0.0)) + @min(@max(dx, dy), 0.0) - rr;
                return std.math.clamp(0.5 - out_dist, 0.0, 1.0);
            }
            return if (fx >= _.cx && fx <= _.cx + _.rx && fy >= _.cy && fy <= _.cy + _.ry) 1.0 else 0.0;
        }
        if (_.kind == ClipPathKind.Polygon && _.round_radius > 0.0 && _.point_count == 4) {
            const min_x = @min(@min(_.px[0], _.px[1]), @min(_.px[2], _.px[3]));
            const max_x = @max(@max(_.px[0], _.px[1]), @max(_.px[2], _.px[3]));
            const min_y = @min(@min(_.py[0], _.py[1]), @min(_.py[2], _.py[3]));
            const max_y = @max(@max(_.py[0], _.py[1]), @max(_.py[2], _.py[3]));
            const is_rect = ((_.px[0] == min_x || _.px[0] == max_x) && (_.py[0] == min_y || _.py[0] == max_y)) &&
                ((_.px[1] == min_x || _.px[1] == max_x) && (_.py[1] == min_y || _.py[1] == max_y)) &&
                ((_.px[2] == min_x || _.px[2] == max_x) && (_.py[2] == min_y || _.py[2] == max_y)) &&
                ((_.px[3] == min_x || _.px[3] == max_x) && (_.py[3] == min_y || _.py[3] == max_y));
            if (is_rect) {
                const rw = max_x - min_x;
                const rh = max_y - min_y;
                if (rw <= 0.0 || rh <= 0.0) return 0.0;
                const rr = @min(_.round_radius, @min(rw * 0.5, rh * 0.5));
                const rcx = min_x + rw * 0.5;
                const rcy = min_y + rh * 0.5;
                const dx = @abs(fx - rcx) - (rw * 0.5 - rr);
                const dy = @abs(fy - rcy) - (rh * 0.5 - rr);
                const out_dist = @sqrt(@max(dx, 0.0) * @max(dx, 0.0) + @max(dy, 0.0) * @max(dy, 0.0)) + @min(@max(dx, dy), 0.0) - rr;
                return std.math.clamp(0.5 - out_dist, 0.0, 1.0);
            }
        }
        return if (_.contains(x, y)) 1.0 else 0.0;
    }
}

pub fn resolveClipRefBoxRect(
    ref_box: ClipRefBox,
    r: Rect,
    style: *const ComputedStyle,
    paint_style: ResolvedPaintStyle,
    vw: f32,
    vh: f32,
): Rect {
    if (ref_box == ClipRefBox.PaddingBox) {
        return computeNodePaddingRect(r, paint_style);
    }
    if (ref_box == ClipRefBox.ContentBox) {
        return computeNodeContentRect(r, style, paint_style, vw, vh);
    }
    if (ref_box == ClipRefBox.MarginBox) {
        const ml = style.margin_left.resolvePx(r.width, style.font_size_px, 16.0, vw, vh);
        const mr = style.margin_right.resolvePx(r.width, style.font_size_px, 16.0, vw, vh);
        const mt = style.margin_top.resolvePx(r.height, style.font_size_px, 16.0, vw, vh);
        const mb = style.margin_bottom.resolvePx(r.height, style.font_size_px, 16.0, vw, vh);
        return Rect {
            x: r.x - ml,
            y: r.y - mt,
            width: @max(0.0, r.width + ml + mr),
            height: @max(0.0, r.height + mt + mb),
            visible: r.visible,
        };
    }
    return r;
}

pub fn resolveClipShape(cp: ClipPath, r: Rect, font_size_px: f32, vw: f32, vh: f32): ResolvedClipShape {
    let out = ResolvedClipShape {
        kind: cp.kind,
        fill_rule_evenodd: cp.fill_rule_evenodd,
    };
    if (cp.kind == ClipPathKind.Box) {
        out.cx = r.x;
        out.cy = r.y;
        out.rx = r.width;
        out.ry = r.height;
    } else if (cp.kind == ClipPathKind.Circle) {
        const lcx = cp.cx.resolvePx(r.width, font_size_px, 16.0, vw, vh);
        const lcy = cp.cy.resolvePx(r.height, font_size_px, 16.0, vw, vh);
        out.cx = r.x + lcx;
        out.cy = r.y + lcy;
        const dx_l = @abs(lcx);
        const dx_r = @abs(r.width - lcx);
        const dy_t = @abs(lcy);
        const dy_b = @abs(r.height - lcy);
        let rad: f32 = 0.0;
        if (cp.rx.kind == ClipRadiusKind.ClosestSide) {
            rad = @min(@min(dx_l, dx_r), @min(dy_t, dy_b));
        } else if (cp.rx.kind == ClipRadiusKind.FarthestSide) {
            rad = @max(@max(dx_l, dx_r), @max(dy_t, dy_b));
        } else if (cp.rx.kind == ClipRadiusKind.ClosestCorner) {
            const d_tl = @sqrt(dx_l * dx_l + dy_t * dy_t);
            const d_tr = @sqrt(dx_r * dx_r + dy_t * dy_t);
            const d_bl = @sqrt(dx_l * dx_l + dy_b * dy_b);
            const d_br = @sqrt(dx_r * dx_r + dy_b * dy_b);
            rad = @min(@min(d_tl, d_tr), @min(d_bl, d_br));
        } else if (cp.rx.kind == ClipRadiusKind.FarthestCorner) {
            const d_tl = @sqrt(dx_l * dx_l + dy_t * dy_t);
            const d_tr = @sqrt(dx_r * dx_r + dy_t * dy_t);
            const d_bl = @sqrt(dx_l * dx_l + dy_b * dy_b);
            const d_br = @sqrt(dx_r * dx_r + dy_b * dy_b);
            rad = @max(@max(d_tl, d_tr), @max(d_bl, d_br));
        } else {
            const diag_ref = @sqrt(r.width * r.width + r.height * r.height) / @sqrt(@as(f32, 2.0));
            rad = @max(0.0, cp.rx.value.resolvePx(diag_ref, font_size_px, 16.0, vw, vh));
        }
        out.rx = rad;
        out.ry = rad;
    } else if (cp.kind == ClipPathKind.Ellipse) {
        const lcx = cp.cx.resolvePx(r.width, font_size_px, 16.0, vw, vh);
        const lcy = cp.cy.resolvePx(r.height, font_size_px, 16.0, vw, vh);
        out.cx = r.x + lcx;
        out.cy = r.y + lcy;
        const dx_l = @abs(lcx);
        const dx_r = @abs(r.width - lcx);
        const dy_t = @abs(lcy);
        const dy_b = @abs(r.height - lcy);
        const d_tl = @sqrt(dx_l * dx_l + dy_t * dy_t);
        const d_tr = @sqrt(dx_r * dx_r + dy_t * dy_t);
        const d_bl = @sqrt(dx_l * dx_l + dy_b * dy_b);
        const d_br = @sqrt(dx_r * dx_r + dy_b * dy_b);
        const min_corner = @min(@min(d_tl, d_tr), @min(d_bl, d_br));
        const max_corner = @max(@max(d_tl, d_tr), @max(d_bl, d_br));
        if (cp.rx.kind == ClipRadiusKind.ClosestSide) {
            out.rx = @min(dx_l, dx_r);
        } else if (cp.rx.kind == ClipRadiusKind.FarthestSide) {
            out.rx = @max(dx_l, dx_r);
        } else if (cp.rx.kind == ClipRadiusKind.ClosestCorner) {
            out.rx = min_corner;
        } else if (cp.rx.kind == ClipRadiusKind.FarthestCorner) {
            out.rx = max_corner;
        } else {
            out.rx = @max(0.0, cp.rx.value.resolvePx(r.width, font_size_px, 16.0, vw, vh));
        }
        if (cp.ry.kind == ClipRadiusKind.ClosestSide) {
            out.ry = @min(dy_t, dy_b);
        } else if (cp.ry.kind == ClipRadiusKind.FarthestSide) {
            out.ry = @max(dy_t, dy_b);
        } else if (cp.ry.kind == ClipRadiusKind.ClosestCorner) {
            out.ry = min_corner;
        } else if (cp.ry.kind == ClipRadiusKind.FarthestCorner) {
            out.ry = max_corner;
        } else {
            out.ry = @max(0.0, cp.ry.value.resolvePx(r.height, font_size_px, 16.0, vw, vh));
        }
    } else if (cp.kind == ClipPathKind.Polygon) {
        const cnt = @min(@as(usize, cp.point_count), 32);
        out.point_count = cnt;
        out.round_radius = @max(0.0, cp.round_radius.resolvePx(@min(r.width, r.height), font_size_px, 16.0, vw, vh));
        let i: usize = 0;
        while (i < cnt) : (i += 1) {
            out.px[i] = r.x + cp.points[i].x.resolvePx(r.width, font_size_px, 16.0, vw, vh);
            out.py[i] = r.y + cp.points[i].y.resolvePx(r.height, font_size_px, 16.0, vw, vh);
        }
    } else if (cp.kind == ClipPathKind.Xywh) {
        const x_px = cp.points[0].x.resolvePx(r.width, font_size_px, 16.0, vw, vh);
        const y_px = cp.points[0].y.resolvePx(r.height, font_size_px, 16.0, vw, vh);
        const w_px = @max(0.0, cp.points[1].x.resolvePx(r.width, font_size_px, 16.0, vw, vh));
        const h_px = @max(0.0, cp.points[1].y.resolvePx(r.height, font_size_px, 16.0, vw, vh));
        const x0 = r.x + x_px;
        const y0 = r.y + y_px;
        const x1 = x0 + w_px;
        const y1 = y0 + h_px;
        out.kind = ClipPathKind.Polygon;
        out.point_count = 4;
        out.round_radius = @max(0.0, cp.round_radius.resolvePx(@min(r.width, r.height), font_size_px, 16.0, vw, vh));
        out.px[0] = x0;
        out.py[0] = y0;
        out.px[1] = x1;
        out.py[1] = y0;
        out.px[2] = x1;
        out.py[2] = y1;
        out.px[3] = x0;
        out.py[3] = y1;
    } else if (cp.kind == ClipPathKind.Rect) {
        const t_px = if (cp.points[0].x.is_auto) 0.0 else cp.points[0].x.resolvePx(r.height, font_size_px, 16.0, vw, vh);
        const r_px_raw = if (cp.points[0].y.is_auto) r.width else cp.points[0].y.resolvePx(r.width, font_size_px, 16.0, vw, vh);
        const b_px_raw = if (cp.points[1].x.is_auto) r.height else cp.points[1].x.resolvePx(r.height, font_size_px, 16.0, vw, vh);
        const l_px = if (cp.points[1].y.is_auto) 0.0 else cp.points[1].y.resolvePx(r.width, font_size_px, 16.0, vw, vh);
        const r_px = @max(r_px_raw, l_px);
        const b_px = @max(b_px_raw, t_px);
        const x0 = r.x + l_px;
        const y0 = r.y + t_px;
        const x1 = r.x + r_px;
        const y1 = r.y + b_px;
        out.kind = ClipPathKind.Polygon;
        out.point_count = 4;
        out.round_radius = @max(0.0, cp.round_radius.resolvePx(@min(r.width, r.height), font_size_px, 16.0, vw, vh));
        out.px[0] = x0;
        out.py[0] = y0;
        out.px[1] = x1;
        out.py[1] = y0;
        out.px[2] = x1;
        out.py[2] = y1;
        out.px[3] = x0;
        out.py[3] = y1;
    }
    return out;
}

pub struct CanvasBitmap {
    node_id: NodeId = NULL_NODE,
    width: u32 = 0,
    height: u32 = 0,
    pixels: []const u8 = [],
}

pub struct SelectionSpan {
    node_id: NodeId = NULL_NODE,
    start_offset: usize = 0,
    end_offset: usize = 0,
}

pub struct FormControlValue {
    node_id: NodeId = NULL_NODE,
    value: []const u8 = "",
    min_val: f32 = 0.0,
    max_val: f32 = 100.0,
    has_min: bool = false,
    has_max: bool = false,
    checked: bool = false,
}

pub struct ScrollOffset {
    node_id: NodeId = NULL_NODE,
    scroll_left: f32 = 0.0,
    scroll_top: f32 = 0.0,
}

pub struct ScreenshotOptions {
    viewport_w: u32 = 1280;
    viewport_h: u32 = 720;
    /// PNG 压缩级别 (0 = 不压缩极速直出, 1 = 最快 RLE 级压缩, 6 = 默认平衡压缩, 9 = 最高极限压缩)
    compress_level: u8 = 6;
    clear_color: CssColor = CssColor.rgb(255, 255, 255);
    focused_node: NodeId = NULL_NODE;
    caret_pos: usize = 0;
    canvas_bitmaps: []const CanvasBitmap = [],
    selection_spans: []const SelectionSpan = [],
    form_values: []const FormControlValue = [],
    scroll_offsets: []const ScrollOffset = [],
    clip_x: i32 = 0;
    clip_y: i32 = 0;
    clip_w: u32 = 0;
    clip_h: u32 = 0;
    viewport_scroll_x: f32 = 0.0;
    viewport_scroll_y: f32 = 0.0;
    capture_beyond_viewport: bool = false,
    doc_url: []const u8 = "",
    caret_blink_epoch_ms: u64 = 0,
    layout_boxes: []const LayoutBox = [],
    inline_fragments: []const InlineBoxFragmentRecord = [],
    text_run_fragments: []const TextRunFragmentRecord = [],
    is_print_mode: bool = false,
    print_page_height: f32 = 0.0,
    print_page_index: i32 = -1,
}

const PT_EMPTY_INLINE_FRAGS: [0]InlineBoxFragmentRecord = [];
const PT_EMPTY_TEXT_FRAGS: [0]TextRunFragmentRecord = [];

pub fn pt_getInlineFragments(opts: *const ScreenshotOptions): []const InlineBoxFragmentRecord {
    if (opts.inline_fragments.len > 0) return opts.inline_fragments;
    if (opts.layout_boxes.len > 0) return opts.layout_boxes[0].all_inline_fragments;
    return PT_EMPTY_INLINE_FRAGS[0..0];
}

pub fn pt_getTextRunFragments(opts: *const ScreenshotOptions): []const TextRunFragmentRecord {
    if (opts.text_run_fragments.len > 0) return opts.text_run_fragments;
    if (opts.layout_boxes.len > 0) return opts.layout_boxes[0].all_text_run_fragments;
    return PT_EMPTY_TEXT_FRAGS[0..0];
}

pub struct PagedTransformFilter {
    active: bool = false,
    root_node_id: NodeId = NULL_NODE,
    page_top: f32 = 0.0,
    page_bot: f32 = 0.0,
    has_root_frag: bool = false,
    frag_y0: i32 = 0,
    frag_y1: i32 = 0,
}

pub struct PagedBoundsAcc {
    has_any: bool = false,
    min_x: f32 = 0.0,
    min_y: f32 = 0.0,
    max_x: f32 = 0.0,
    max_y: f32 = 0.0,
}

@tls let g_capture_beyond_viewport: bool = false;
@tls let g_paged_xform_filter: PagedTransformFilter = PagedTransformFilter{};

pub fn painterNodePreTransformY(rects: []const Rect, opts: *const ScreenshotOptions, cid: NodeId): f32 {
    const idx = @as(usize, cid);
    if (idx >= rects.len) return 0.0;
    const ry = rects[idx].y;
    if (idx < opts.layout_boxes.len && !opts.layout_boxes[idx].no_box) {
        const lb = &opts.layout_boxes[idx];
        return ry - (lb.rect.y - lb.pre_transform_y);
    }
    return ry;
}

pub fn painterNodeItselfTouchesPrintPage(
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    opts: *const ScreenshotOptions,
    cid: NodeId,
    page_top: f32,
    page_bot: f32,
): bool {
    comptime if (BuildProfile.ENABLE_PDF_PRINT) {
        const idx = @as(usize, cid);
        if (cid == NULL_NODE || idx >= doc.nodes.items.len || idx >= rects.len) return false;
        const nd = &doc.nodes.items[idx];
        if (nd.node_type == NodeType.Element) {
            if (idx < styles.len && styles[idx].display.isNone()) return false;
            const r_c = rects[idx];
            const pre_y = painterNodePreTransformY(rects, opts, cid);
            if (r_c.height > 0.001) {
                return (pre_y + r_c.height > page_top + 0.5) && (pre_y < page_bot - 0.5);
            }
            return (pre_y >= page_top - 0.5) && (pre_y < page_bot - 0.5);
        } else if (nd.node_type == NodeType.Text) {
            const r_c = rects[idx];
            if (!r_c.visible || r_c.height <= 0.001) return false;
            const pre_y = painterNodePreTransformY(rects, opts, cid);
            return (pre_y + r_c.height > page_top + 0.5) && (pre_y < page_bot - 0.5);
        }
        return false;
    } else {
        * = doc; * = styles; * = rects; * = opts; * = cid; * = page_top; * = page_bot;
        return false;
    }
}

pub fn painterSubtreeTouchesPrintPage(
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    opts: *const ScreenshotOptions,
    cid: NodeId,
    page_top: f32,
    page_bot: f32,
    depth: u32,
): bool {
    comptime if (BuildProfile.ENABLE_PDF_PRINT) {
        const idx = @as(usize, cid);
        if (depth > 64 || cid == NULL_NODE || idx >= doc.nodes.items.len) return false;
        const nd = &doc.nodes.items[idx];
        if (nd.node_type == NodeType.Element && idx < styles.len && styles[idx].display.isNone()) {
            return false;
        }
        if (painterNodeItselfTouchesPrintPage(doc, styles, rects, opts, cid, page_top, page_bot)) {
            return true;
        }
        let ch = nd.first_child;
        let guard: u32 = 0;
        while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len && guard < 4096) : (guard += 1) {
            if (painterSubtreeTouchesPrintPage(doc, styles, rects, opts, ch, page_top, page_bot, depth + 1)) {
                return true;
            }
            const next_ch = doc.nodes.items[@as(usize, ch)].next_sibling;
            if (next_ch == ch) break;
            ch = next_ch;
        }
        return false;
    } else {
        * = doc; * = styles; * = rects; * = opts; * = cid; * = page_top; * = page_bot; * = depth;
        return false;
    }
}

pub fn painterExpandPagedTransformBounds(
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    opts: *const ScreenshotOptions,
    parent_id: NodeId,
    scroll_dx: f32,
    scroll_dy: f32,
    abs_scroll_dx: f32,
    abs_scroll_dy: f32,
    page_top: f32,
    page_bot: f32,
    acc: *PagedBoundsAcc,
    depth: u32,
) {
    comptime if (BuildProfile.ENABLE_PDF_PRINT) {
        if (depth > 64 || parent_id == NULL_NODE || @as(usize, parent_id) >= doc.nodes.items.len) return;
        let ch = doc.nodes.items[@as(usize, parent_id)].first_child;
        let guard: u32 = 0;
        while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len && guard < 4096) : (guard += 1) {
            const cidx = @as(usize, ch);
            const cnode = &doc.nodes.items[cidx];
            let skip_sub = false;
            if (cnode.node_type == NodeType.Element && cidx < styles.len && styles[cidx].display.isNone()) {
                skip_sub = true;
            }
            if (!skip_sub) {
                if (cidx < rects.len && painterNodeItselfTouchesPrintPage(doc, styles, rects, opts, ch, page_top, page_bot)) {
                    const cr = rects[cidx];
                    if (cr.width > 0.0 && cr.height > 0.0) {
                        let cdx = scroll_dx;
                        let cdy = scroll_dy;
                        if (cnode.node_type == NodeType.Element && cidx < styles.len) {
                            if (styles[cidx].position == CssPosition.Fixed) {
                                cdx = 0.0;
                                cdy = 0.0;
                            } else if (styles[cidx].position == CssPosition.Absolute) {
                                cdx = abs_scroll_dx;
                                cdy = abs_scroll_dy;
                            }
                        }
                        const cx0 = cr.x - cdx;
                        const cy0 = cr.y - cdy;
                        const cx1 = cx0 + cr.width;
                        const cy1 = cy0 + cr.height;
                        if (!acc.has_any) {
                            acc.min_x = cx0;
                            acc.min_y = cy0;
                            acc.max_x = cx1;
                            acc.max_y = cy1;
                            acc.has_any = true;
                        } else {
                            if (cx0 < acc.min_x) acc.min_x = cx0;
                            if (cy0 < acc.min_y) acc.min_y = cy0;
                            if (cx1 > acc.max_x) acc.max_x = cx1;
                            if (cy1 > acc.max_y) acc.max_y = cy1;
                        }
                    }
                }
                painterExpandPagedTransformBounds(doc, styles, rects, opts, ch, scroll_dx, scroll_dy, abs_scroll_dx, abs_scroll_dy, page_top, page_bot, acc, depth + 1);
            }
            const next_ch = cnode.next_sibling;
            if (next_ch == ch) break;
            ch = next_ch;
        }
    } else {
        * = doc; * = styles; * = rects; * = opts; * = parent_id; * = scroll_dx; * = scroll_dy; * = abs_scroll_dx; * = abs_scroll_dy; * = page_top; * = page_bot; * = acc; * = depth;
    }
}

pub fn setCaptureBeyondViewport(enabled: bool) {
    g_capture_beyond_viewport = enabled;
}

pub fn getCaptureBeyondViewport(): bool {
    return g_capture_beyond_viewport;
}

pub fn getPagedTransformFilter(): PagedTransformFilter {
    return g_paged_xform_filter;
}

pub fn setPagedTransformFilter(f: PagedTransformFilter) {
    g_paged_xform_filter = f;
}


fn hasEmojiVariationSelector(bytes: []const u8, next_idx: usize): bool {
    if (next_idx + 2 >= bytes.len) return false;
    return bytes[next_idx] == 0xEF && bytes[next_idx + 1] == 0xB8 && bytes[next_idx + 2] == 0x8F;
}

fn isDefaultEmojiPresentation(cp: u32): bool {
    // SMP emoji blocks
    if (cp >= 0x1F000 && cp <= 0x1FAFF) return true;
    // BMP Emoji_Presentation=Yes codepoints (including U+2705 ✅, U+274C ❌)
    if (cp == 0x231A || cp == 0x231B) return true;
    if ((cp >= 0x23E9 && cp <= 0x23EC) || cp == 0x23F0 || cp == 0x23F3) return true;
    if (cp == 0x25FD || cp == 0x25FE) return true;
    if (cp == 0x2614 || cp == 0x2615 || (cp >= 0x2648 && cp <= 0x2653)) return true;
    if (cp == 0x267F || cp == 0x2693 || cp == 0x26A1 || cp == 0x26AA || cp == 0x26AB) return true;
    if (cp == 0x26BD || cp == 0x26BE || cp == 0x26C4 || cp == 0x26C5 || cp == 0x26CE) return true;
    if (cp == 0x26D4 || cp == 0x26EA || cp == 0x26F2 || cp == 0x26F3 || cp == 0x26F5 || cp == 0x26FA || cp == 0x26FD) return true;
    if (cp == 0x2705 || cp == 0x270A || cp == 0x270B || cp == 0x2728 || cp == 0x274C || cp == 0x274E) return true;
    if ((cp >= 0x2753 && cp <= 0x2755) || cp == 0x2757 || (cp >= 0x2795 && cp <= 0x2797) || cp == 0x27B0 || cp == 0x27BF) return true;
    if (cp == 0x2B1B || cp == 0x2B1C || cp == 0x2B50 || cp == 0x2B55) return true;
    return false;
}

fn isCjkCodepoint(cp: u32): bool {
    if (cp >= 0x2E80 && cp <= 0x9FFF) return true;
    if (cp >= 0xF900 && cp <= 0xFAFF) return true;
    if (cp >= 0xAC00 && cp <= 0xD7AF) return true;
    if (cp >= 0xFF00 && cp <= 0xFFEF) return true;
    if (cp >= 0x20000 && cp <= 0x2FA1F) return true;
    return false;
}

/// Deterministic 8x8 glyph bitmap for non-ASCII / CJK codepoints so software rasterization
/// renders visible, distinct stroke patterns without external font files.
pub fn fillNonAsciiGlyph8x8(cp: u32, out: *[8]u8) {
    if (cp == 0x2022) {
        out.*[0] = 0b00000000;
        out.*[1] = 0b00011000;
        out.*[2] = 0b00111100;
        out.*[3] = 0b01111110;
        out.*[4] = 0b01111110;
        out.*[5] = 0b00111100;
        out.*[6] = 0b00011000;
        out.*[7] = 0b00000000;
        return;
    }
    if (cp == 0x25E6) {
        out.*[0] = 0b00000000;
        out.*[1] = 0b00111100;
        out.*[2] = 0b01000010;
        out.*[3] = 0b01000010;
        out.*[4] = 0b01000010;
        out.*[5] = 0b01000010;
        out.*[6] = 0b00111100;
        out.*[7] = 0b00000000;
        return;
    }
    if (cp == 0x25AA) {
        out.*[0] = 0b00000000;
        out.*[1] = 0b00000000;
        out.*[2] = 0b00111100;
        out.*[3] = 0b00111100;
        out.*[4] = 0b00111100;
        out.*[5] = 0b00111100;
        out.*[6] = 0b00000000;
        out.*[7] = 0b00000000;
        return;
    }
    let h: u32 = cp ^ (cp >> 16);
    h = (h ^ (h >> 7)) *% 0x9E3779B1;
    h = h ^ (h >> 13);

    if (isCjkCodepoint(cp)) {
        out.*[0] = 0b01111110;
        out.*[1] = @as(u8, 0b01000010) | @as(u8, @intCast(((h >> 0) & 0x18)));
        out.*[2] = if (((h >> 2) & 1) == 1) 0b01111110 else 0b01011010;
        out.*[3] = @as(u8, 0b01000010) | @as(u8, @intCast(((h >> 4) & 0x3C)));
        out.*[4] = if (((h >> 6) & 1) == 1) 0b01111110 else 0b01010110;
        out.*[5] = @as(u8, 0b01000010) | @as(u8, @intCast(((h >> 8) & 0x3C)));
        out.*[6] = 0b01111110;
        out.*[7] = 0b00000000;
        if (((h >> 10) & 1) == 1) out.*[1] = @as(u8, 0b00011000) | (out.*[1] & @as(u8, 0b01100110));
        if (((h >> 11) & 1) == 1) out.*[6] = 0b01000010;
        if (((h >> 12) & 1) == 1) out.*[3] |= 0b00100100;
    } else {
        out.*[0] = 0b00111100;
        out.*[1] = 0b01000010;
        out.*[2] = @as(u8, 0b01000010) | @as(u8, @intCast(((h >> 0) & 0x18)));
        out.*[3] = 0b01111110;
        out.*[4] = @as(u8, 0b01000010) | @as(u8, @intCast(((h >> 4) & 0x18)));
        out.*[5] = 0b01000010;
        out.*[6] = 0b00111100;
        out.*[7] = 0b00000000;
    }
}

fn isInsideCornerBox(cx: f32, cy: f32, r: f32, cs: CornerShape): bool {
    if (r <= 0.0 || cx >= r || cy >= r) return true;
    const u = (r - cx) / r;
    const v = (r - cy) / r;
    return switch (cs) {
        .Round => (u * u + v * v) <= 1.0,
        .Bevel => (u + v) <= 1.0,
        .Scoop => (cx / r) * (cx / r) + (cy / r) * (cy / r) >= 1.0,
        .Squircle => (u * u * u * u + v * v * v * v) <= 1.0,
        .Notch => false,
    };
}

pub fn isInsideOuterShape(
    px: f32,
    py: f32,
    rx: f32,
    ry: f32,
    rw: f32,
    rh: f32,
    r_tl: f32,
    r_tr: f32,
    r_br: f32,
    r_bl: f32,
    cs_tl: CornerShape,
    cs_tr: CornerShape,
    cs_br: CornerShape,
    cs_bl: CornerShape,
): bool {
    if (px < rx || px > rx + rw || py < ry || py > ry + rh) return false;
    // Top-left
    if (!isInsideCornerBox(px - rx, py - ry, r_tl, cs_tl)) return false;
    // Top-right
    if (!isInsideCornerBox((rx + rw) - px, py - ry, r_tr, cs_tr)) return false;
    // Bottom-right
    if (!isInsideCornerBox((rx + rw) - px, (ry + rh) - py, r_br, cs_br)) return false;
    // Bottom-left
    if (!isInsideCornerBox(px - rx, (ry + rh) - py, r_bl, cs_bl)) return false;
    return true;
}

fn isInsideInnerCorner(cx: f32, cy: f32, r: f32, bx: f32, by: f32, cs: CornerShape): bool {
    if (r <= 0.0) return true;
    switch (cs) {
        .Round => {
            const irx = if (r > bx) (r - bx) else 0.0;
            const iry = if (r > by) (r - by) else 0.0;
            if (irx <= 0.0 || iry <= 0.0) return true;
            const icx = cx - bx;
            const icy = cy - by;
            if (icx >= irx || icy >= iry) return true;
            const u = (irx - icx) / irx;
            const v = (iry - icy) / iry;
            return (u * u + v * v) <= 1.0;
        },
        .Squircle => {
            const irx = if (r > bx) (r - bx) else 0.0;
            const iry = if (r > by) (r - by) else 0.0;
            if (irx <= 0.0 || iry <= 0.0) return true;
            const icx = cx - bx;
            const icy = cy - by;
            if (icx >= irx || icy >= iry) return true;
            const u = (irx - icx) / irx;
            const v = (iry - icy) / iry;
            return (u * u * u * u + v * v * v * v) <= 1.0;
        },
        .Bevel => {
            const offset = @sqrt((bx / r) * (bx / r) + (by / r) * (by / r));
            return (cx / r + cy / r) >= (1.0 + offset);
        },
        .Scoop => {
            const sx = cx / (r + bx);
            const sy = cy / (r + by);
            return (sx * sx + sy * sy) >= 1.0;
        },
        .Notch => {
            return !(cx < r + bx && cy < r + by);
        },
    }
}

fn isInsideInnerShape(
    px: f32,
    py: f32,
    rx: f32,
    ry: f32,
    rw: f32,
    rh: f32,
    bt: f32,
    br: f32,
    bb: f32,
    bl: f32,
    r_tl: f32,
    r_tr: f32,
    r_br: f32,
    r_bl: f32,
    cs_tl: CornerShape,
    cs_tr: CornerShape,
    cs_br: CornerShape,
    cs_bl: CornerShape,
): bool {
    if (px < rx + bl || px > rx + rw - br || py < ry + bt || py > ry + rh - bb) return false;
    if (!isInsideInnerCorner(px - rx, py - ry, r_tl, bl, bt, cs_tl)) return false;
    if (!isInsideInnerCorner((rx + rw) - px, py - ry, r_tr, br, bt, cs_tr)) return false;
    if (!isInsideInnerCorner((rx + rw) - px, (ry + rh) - py, r_br, br, bb, cs_br)) return false;
    if (!isInsideInnerCorner(px - rx, (ry + rh) - py, r_bl, bl, bb, cs_bl)) return false;
    return true;
}

pub fn scaleCornerRadii(rw: f32, rh: f32, r_tl: *f32, r_tr: *f32, r_br: *f32, r_bl: *f32) {
    let f: f32 = 1.0;
    const sum_t = r_tl.* + r_tr.*;
    if (sum_t > rw && sum_t > 0.0) f = @min(f, rw / sum_t);
    const sum_b = r_bl.* + r_br.*;
    if (sum_b > rw && sum_b > 0.0) f = @min(f, rw / sum_b);
    const sum_l = r_tl.* + r_bl.*;
    if (sum_l > rh && sum_l > 0.0) f = @min(f, rh / sum_l);
    const sum_r = r_tr.* + r_br.*;
    if (sum_r > rh && sum_r > 0.0) f = @min(f, rh / sum_r);
    if (f < 1.0) {
        r_tl.* *= f;
        r_tr.* *= f;
        r_br.* *= f;
        r_bl.* *= f;
    }
}

/// CSS Backgrounds 3 §7.1 outset box-shadow border-radius spread interpolation.
fn computeOutsetShadowRadius(br: f32, spread: f32, shape: CornerShape, bevel_factor: f32): f32 {
    if (br <= 0.0) return 0.0;
    if (shape == CornerShape.Bevel && spread > 0.0) {
        return br + spread * bevel_factor;
    }
    if (spread > 0.0 && br < spread) {
        const ratio = br / spread - 1.0;
        return br + spread * (1.0 + ratio * ratio * ratio);
    }
    if (spread < 0.0 && br < -spread) {
        const abs_s = -spread;
        const ratio = br / abs_s - 1.0;
        return @max(0.0, br + spread * (1.0 + ratio * ratio * ratio));
    }
    return @max(0.0, br + spread);
}

fn scaleCornerRadiiElliptical(
    rw: f32,
    rh: f32,
    rx_tl: *f32,
    rx_tr: *f32,
    rx_br: *f32,
    rx_bl: *f32,
    ry_tl: *f32,
    ry_tr: *f32,
    ry_br: *f32,
    ry_bl: *f32,
) {
    let f: f32 = 1.0;
    const sum_t = rx_tl.* + rx_tr.*;
    if (sum_t > rw && sum_t > 0.0) f = @min(f, rw / sum_t);
    const sum_b = rx_bl.* + rx_br.*;
    if (sum_b > rw && sum_b > 0.0) f = @min(f, rw / sum_b);
    const sum_l = ry_tl.* + ry_bl.*;
    if (sum_l > rh && sum_l > 0.0) f = @min(f, rh / sum_l);
    const sum_r = ry_tr.* + ry_br.*;
    if (sum_r > rh && sum_r > 0.0) f = @min(f, rh / sum_r);
    if (f < 1.0) {
        rx_tl.* *= f;
        rx_tr.* *= f;
        rx_br.* *= f;
        rx_bl.* *= f;
        ry_tl.* *= f;
        ry_tr.* *= f;
        ry_br.* *= f;
        ry_bl.* *= f;
    }
}

fn ellipticalCornerCoverage(cx: f32, cy: f32, rx_c: f32, ry_c: f32): f32 {
    if (rx_c <= 0.0 || ry_c <= 0.0 || cx >= rx_c || cy >= ry_c) return 1.0;
    const ux = rx_c - cx;
    const uy = ry_c - cy;
    const nx = ux / rx_c;
    const ny = uy / ry_c;
    const len = @sqrt(nx * nx + ny * ny);
    if (len <= 0.0) return 1.0;
    const gx = nx / rx_c;
    const gy = ny / ry_c;
    const g = @sqrt(gx * gx + gy * gy);
    if (g <= 0.0) return 1.0;
    const out_dist = (len - 1.0) * len / g;
    return std.math.clamp(0.5 - out_dist, 0.0, 1.0);
}

fn ellipticalOuterCoverage(
    px: f32,
    py: f32,
    rx: f32,
    ry: f32,
    rw: f32,
    rh: f32,
    rx_tl: f32,
    rx_tr: f32,
    rx_br: f32,
    rx_bl: f32,
    ry_tl: f32,
    ry_tr: f32,
    ry_br: f32,
    ry_bl: f32,
): f32 {
    if (px < rx || px > rx + rw || py < ry || py > ry + rh) return 0.0;
    let cov = ellipticalCornerCoverage(px - rx, py - ry, rx_tl, ry_tl);
    cov = @min(cov, ellipticalCornerCoverage((rx + rw) - px, py - ry, rx_tr, ry_tr));
    cov = @min(cov, ellipticalCornerCoverage((rx + rw) - px, (ry + rh) - py, rx_br, ry_br));
    cov = @min(cov, ellipticalCornerCoverage(px - rx, (ry + rh) - py, rx_bl, ry_bl));
    return cov;
}

pub struct CanvasMaskLayer {
    origin_x: i32 = 0;
    origin_y: i32 = 0;
    width: u32 = 0;
    height: u32 = 0;
    alpha: []const u8 = [];
}

pub struct Canvas {
    width: u32;
    height: u32;
    origin_x: i32 = 0;
    origin_y: i32 = 0;
    pixels: []u8;
    allocator: std.mem.Allocator;
    clip_shapes: [8]ResolvedClipShape = [ResolvedClipShape{}; 8];
    clip_shape_depth: usize = 0;
    mask_layers: [8]CanvasMaskLayer = [CanvasMaskLayer{}; 8];
    mask_layer_depth: usize = 0;

    static fn init(allocator: std.mem.Allocator, width: u32, height: u32, bg: CssColor): Canvas! {
        const byte_len = @as(usize, width) * @as(usize, height) * 4;
        let pixels = unsafe { allocator.alloc(u8, byte_len) }?;
        let idx: usize = 0;
        while (idx < byte_len) : (idx += 4) {
            pixels[idx] = bg.r;
            pixels[idx + 1] = bg.g;
            pixels[idx + 2] = bg.b;
            pixels[idx + 3] = bg.a;
        }
        return Canvas {
            width: width,
            height: height,
            pixels: pixels,
            allocator: allocator,
        };
    }

    fn deinit(*_) {
        unsafe { _.allocator.free(_.pixels); }
    }

    fn getPixel(x: i32, y: i32): CssColor {
        const lx = x - _.origin_x;
        const ly = y - _.origin_y;
        if (lx < 0 || ly < 0 || lx >= @as(i32, _.width) || ly >= @as(i32, _.height)) {
            return CssColor.rgba(0, 0, 0, 0);
        }
        const idx = (@as(usize, @intCast(ly)) * @as(usize, _.width) + @as(usize, @intCast(lx))) * 4;
        return CssColor.rgba(_.pixels[idx], _.pixels[idx + 1], _.pixels[idx + 2], _.pixels[idx + 3]);
    }

    fn pushClipShape(*_, shape: ResolvedClipShape) {
        if (_.clip_shape_depth < 8) {
            _.clip_shapes[_.clip_shape_depth] = shape;
            _.clip_shape_depth += 1;
        }
    }

    fn popClipShape(*_) {
        if (_.clip_shape_depth > 0) {
            _.clip_shape_depth -= 1;
        }
    }

    fn passesClipShapes(x: i32, y: i32): bool {
        if (_.clip_shape_depth == 0) return true;
        let i: usize = 0;
        while (i < _.clip_shape_depth) : (i += 1) {
            if (!_.clip_shapes[i].contains(x, y)) return false;
        }
        return true;
    }

    fn clipCoverage(x: i32, y: i32): f32 {
        if (_.clip_shape_depth == 0) return 1.0;
        let cov: f32 = 1.0;
        let i: usize = 0;
        while (i < _.clip_shape_depth) : (i += 1) {
            cov *= _.clip_shapes[i].coverage(x, y);
            if (cov <= 0.0) return 0.0;
        }
        return cov;
    }

    fn pushMaskLayer(*_, layer: CanvasMaskLayer) {
        if (_.mask_layer_depth < 8) {
            _.mask_layers[_.mask_layer_depth] = layer;
            _.mask_layer_depth += 1;
        }
    }

    fn popMaskLayer(*_) {
        if (_.mask_layer_depth > 0) {
            _.mask_layer_depth -= 1;
        }
    }

    fn maskCoverage(x: i32, y: i32): f32 {
        if (_.mask_layer_depth == 0) return 1.0;
        let cov: f32 = 1.0;
        let i: usize = 0;
        while (i < _.mask_layer_depth) : (i += 1) {
            const m = _.mask_layers[i];
            const lx = x - m.origin_x;
            const ly = y - m.origin_y;
            if (lx < 0 || ly < 0 || lx >= @as(i32, @intCast(m.width)) || ly >= @as(i32, @intCast(m.height))) {
                return 0.0;
            }
            const idx = @as(usize, @intCast(ly)) * @as(usize, m.width) + @as(usize, @intCast(lx));
            if (idx >= m.alpha.len) return 0.0;
            cov *= @as(f32, @floatFromInt(m.alpha[idx])) / 255.0;
            if (cov <= 0.0) return 0.0;
        }
        return cov;
    }

    fn blendPixel(*_, x: i32, y: i32, src: CssColor) {
        const lx = x - _.origin_x;
        const ly = y - _.origin_y;
        if (lx < 0 || ly < 0 || lx >= @as(i32, _.width) || ly >= @as(i32, _.height) || src.a == 0) {
            return;
        }
        let eff_a: u8 = src.a;
        if (_.clip_shape_depth > 0 || _.mask_layer_depth > 0) {
            let cov: f32 = 1.0;
            if (_.clip_shape_depth > 0) {
                cov *= _.clipCoverage(x, y);
            }
            if (cov > 0.0 && _.mask_layer_depth > 0) {
                cov *= _.maskCoverage(x, y);
            }
            if (cov <= 0.0) return;
            if (cov < 1.0) {
                eff_a = @as(u8, @intFromFloat(@as(f32, @floatFromInt(src.a)) * cov));
                if (eff_a == 0) return;
            }
        }
        const idx = (@as(usize, @intCast(ly)) * @as(usize, _.width) + @as(usize, @intCast(lx))) * 4;
        if (eff_a == 255) {
            _.pixels[idx] = src.r;
            _.pixels[idx + 1] = src.g;
            _.pixels[idx + 2] = src.b;
            _.pixels[idx + 3] = 255;
            return;
        }
        const a = @as(u32, eff_a);
        const inv_a = 255 - a;
        const dst_a = @as(u32, _.pixels[idx + 3]);
        const out_a = a + (dst_a * inv_a) / 255;
        if (out_a == 0) return;
        _.pixels[idx] = @as(u8, @intCast((@as(u32, src.r) * a + @as(u32, _.pixels[idx]) * dst_a * inv_a / 255) / out_a));
        _.pixels[idx + 1] = @as(u8, @intCast((@as(u32, src.g) * a + @as(u32, _.pixels[idx + 1]) * dst_a * inv_a / 255) / out_a));
        _.pixels[idx + 2] = @as(u8, @intCast((@as(u32, src.b) * a + @as(u32, _.pixels[idx + 2]) * dst_a * inv_a / 255) / out_a));
        _.pixels[idx + 3] = @as(u8, @intCast(out_a));
    }

    fn invertPixel(*_, x: i32, y: i32, amount: f32) {
        const lx = x - _.origin_x;
        const ly = y - _.origin_y;
        if (lx < 0 || ly < 0 || lx >= @as(i32, _.width) || ly >= @as(i32, _.height) || amount <= 0.0) {
            return;
        }
        const amt = @min(1.0, amount);
        const idx = (@as(usize, @intCast(ly)) * @as(usize, _.width) + @as(usize, @intCast(lx))) * 4;
        let ch: usize = 0;
        while (ch < 3) : (ch += 1) {
            const c = @as(f32, @floatFromInt(_.pixels[idx + ch]));
            const inv = (255.0 - c) * amt + c * (1.0 - amt);
            _.pixels[idx + ch] = @as(u8, @intFromFloat(@round(@max(0.0, @min(255.0, inv)))));
        }
    }

    fn invertScaledTextClipped(*_, x: f32, y: f32, text: []const u8, pixel_size: f32, amount: f32, clip: ClipRect?) {
        if (amount <= 0.0 || text.len == 0 || pixel_size <= 0.0) {
            return;
        }
        const scale = @max(1.0, pixel_size / 8.0);
        const step_x = 8.0 * scale;
        let cursor_x = x;

        let ti: usize = 0;
        while (ti < text.len) {
            const b0 = text[ti];
            let codepoint: u32 = @as(u32, b0);
            let step: usize = 1;
            if (b0 >= 0x80) {
                if ((b0 & 0xE0) == 0xC0 && ti + 1 < text.len) {
                    const b1 = text[ti + 1];
                    if ((b1 & 0xC0) == 0x80) {
                        codepoint = (@as(u32, b0 & 0x1F) << 6) | @as(u32, b1 & 0x3F);
                        step = 2;
                    }
                } else if ((b0 & 0xF0) == 0xE0 && ti + 2 < text.len) {
                    const b1 = text[ti + 1];
                    const b2 = text[ti + 2];
                    if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80) {
                        codepoint = (@as(u32, b0 & 0x0F) << 12) | (@as(u32, b1 & 0x3F) << 6) | @as(u32, b2 & 0x3F);
                        step = 3;
                    }
                } else if ((b0 & 0xF8) == 0xF0 && ti + 3 < text.len) {
                    const b1 = text[ti + 1];
                    const b2 = text[ti + 2];
                    const b3 = text[ti + 3];
                    if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80 && (b3 & 0xC0) == 0x80) {
                        codepoint = (@as(u32, b0 & 0x07) << 18) | (@as(u32, b1 & 0x3F) << 12) | (@as(u32, b2 & 0x3F) << 6) | @as(u32, b3 & 0x3F);
                        step = 4;
                    }
                }
            }
            ti += step;
            if (codepoint == '\n' || codepoint == '\r' || codepoint == 0xFE0F || codepoint == 0xFE0E || isBidiFormatControl(codepoint)) continue;
            if (codepoint < 128) {
                const ch: u8 = @intCast(codepoint);
                if (ch > 32 && ch < 127) {
                    const glyph = getAsciiGlyph8x8(ch);
                    let row: usize = 0;
                    while (row < 8) : (row += 1) {
                        const bits = glyph[row];
                        if (bits == 0) continue;
                        const gy0 = @as(i32, @intFromFloat(@floor(y + @as(f32, @floatFromInt(row)) * scale)));
                        const gy1 = @max(gy0 + 1, @as(i32, @intFromFloat(@floor(y + @as(f32, @floatFromInt(row + 1)) * scale))));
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
                                        _.invertPixel(px, py, amount);
                                    }
                                }
                            }
                        }
                    }
                }
                cursor_x += step_x;
            } else {
                cursor_x += step_x;
            }
        }
    }

    /// SDF 圆角抗锯齿矩形填充 + 四周边框一体绘制
    fn paintBox(*_, rect: Rect, style: ResolvedPaintStyle) {
        _.paintBoxClipped(rect, style, null);
    }

    fn paintOutsetShadow(*_, rect: Rect, style: ResolvedPaintStyle, clip: ClipRect?) {
        const sh = style.box_shadow;
        if (!sh.has_shadow || sh.inset || sh.color.a == 0 || !rect.visible || rect.width <= 0.0 || rect.height <= 0.0) {
            return;
        }
        const sx = rect.x + sh.offset_x - sh.spread;
        const sy = rect.y + sh.offset_y - sh.spread;
        const sw = rect.width + sh.spread * 2.0;
        const sh_h = rect.height + sh.spread * 2.0;
        if (sw <= 0.0 || sh_h <= 0.0) return;

        let x0 = @max(_.origin_x, @as(i32, @intFromFloat(@floor(sx))));
        let y0 = @max(_.origin_y, @as(i32, @intFromFloat(@floor(sy))));
        let x1 = @min(_.origin_x + @as(i32, _.width), @as(i32, @intFromFloat(@ceil(sx + sw))));
        let y1 = @min(_.origin_y + @as(i32, _.height), @as(i32, @intFromFloat(@ceil(sy + sh_h))));
        if (c := clip) {
            x0 = @max(x0, c.x0);
            y0 = @max(y0, c.y0);
            x1 = @min(x1, c.x1);
            y1 = @min(y1, c.y1);
        }
        if (x0 >= x1 || y0 >= y1) return;

        let br_tl = if (style.border_tl_radius > 0.0) style.border_tl_radius else style.border_radius;
        let br_tr = if (style.border_tr_radius > 0.0 || style.border_tl_radius > 0.0 || style.border_br_radius > 0.0 || style.border_bl_radius > 0.0) style.border_tr_radius else style.border_radius;
        let br_br = if (style.border_tr_radius > 0.0 || style.border_tl_radius > 0.0 || style.border_br_radius > 0.0 || style.border_bl_radius > 0.0) style.border_br_radius else style.border_radius;
        let br_bl = if (style.border_tr_radius > 0.0 || style.border_tl_radius > 0.0 || style.border_br_radius > 0.0 || style.border_bl_radius > 0.0) style.border_bl_radius else style.border_radius;
        scaleCornerRadii(rect.width, rect.height, &br_tl, &br_tr, &br_br, &br_bl);

        const bevel_factor: f32 = 0.5857864;
        let sr_tl: f32 = computeOutsetShadowRadius(br_tl, sh.spread, style.corner_shape_tl, bevel_factor);
        let sr_tr: f32 = computeOutsetShadowRadius(br_tr, sh.spread, style.corner_shape_tr, bevel_factor);
        let sr_br: f32 = computeOutsetShadowRadius(br_br, sh.spread, style.corner_shape_br, bevel_factor);
        let sr_bl: f32 = computeOutsetShadowRadius(br_bl, sh.spread, style.corner_shape_bl, bevel_factor);
        scaleCornerRadii(sw, sh_h, &sr_tl, &sr_tr, &sr_br, &sr_bl);

        let py = y0;
        while (py < y1) : (py += 1) {
            const py_f = @as(f32, @floatFromInt(py)) + 0.5;
            let px = x0;
            while (px < x1) : (px += 1) {
                const px_f = @as(f32, @floatFromInt(px)) + 0.5;
                if (isInsideOuterShape(px_f, py_f, sx, sy, sw, sh_h, sr_tl, sr_tr, sr_br, sr_bl, style.corner_shape_tl, style.corner_shape_tr, style.corner_shape_br, style.corner_shape_bl) &&
                    !isInsideOuterShape(px_f, py_f, rect.x, rect.y, rect.width, rect.height, br_tl, br_tr, br_br, br_bl, style.corner_shape_tl, style.corner_shape_tr, style.corner_shape_br, style.corner_shape_bl))
                {
                    _.blendPixel(px, py, sh.color);
                }
            }
        }
    }

    fn paintOutlineClipped(*_, rect: Rect, style: ResolvedPaintStyle, clip: ClipRect?) {
        if (!rect.visible || style.outline_width <= 0.0 || style.outline_color.a == 0) return;
        const ow = style.outline_width;
        const off = style.outline_offset;
        const ox = rect.x - off - ow;
        const oy = rect.y - off - ow;
        const o_w = rect.width + 2.0 * (off + ow);
        const o_h = rect.height + 2.0 * (off + ow);
        const ix0 = rect.x - off;
        const iy0 = rect.y - off;
        const ix1 = rect.x + rect.width + off;
        const iy1 = rect.y + rect.height + off;

        // Top, bottom, left, right strips of the outline ring
        _.fillRectClipped(ox, oy, o_w, ow, style.outline_color, clip);
        _.fillRectClipped(ox, iy1, o_w, ow, style.outline_color, clip);
        _.fillRectClipped(ox, iy0, ow, iy1 - iy0, style.outline_color, clip);
        _.fillRectClipped(ix1, iy0, ow, iy1 - iy0, style.outline_color, clip);
    }

    fn paintBoxClipped(*_, rect: Rect, style: ResolvedPaintStyle, clip: ClipRect?) {
        _.paintBoxClippedWithCorners(rect, style, clip, null);
    }

    fn paintBoxClippedWithCorners(*_, rect: Rect, style: ResolvedPaintStyle, clip: ClipRect?, collapsed_corners: CollapsedCornerColors?) {
        if (!rect.visible || rect.width <= 0.0 || rect.height <= 0.0) {
            return;
        }

        // Paint outset box-shadow behind the element box
        if (style.box_shadow.has_shadow && !style.box_shadow.inset) {
            _.paintOutsetShadow(rect, style, clip);
        }

        let x0 = @max(_.origin_x, @as(i32, @intFromFloat(@floor(rect.x))));
        let y0 = @max(_.origin_y, @as(i32, @intFromFloat(@floor(rect.y))));
        let x1 = @min(_.origin_x + @as(i32, _.width), @as(i32, @intFromFloat(@ceil(rect.x + rect.width - 0.001))));
        let y1 = @min(_.origin_y + @as(i32, _.height), @as(i32, @intFromFloat(@ceil(rect.y + rect.height - 0.001))));

        if (c := clip) {
            x0 = @max(x0, c.x0);
            y0 = @max(y0, c.y0);
            x1 = @min(x1, c.x1);
            y1 = @min(y1, c.y1);
        }
        if (x0 >= x1 || y0 >= y1) {
            return;
        }

        const has_per_corner_r = (style.border_tl_radius > 0.0 || style.border_tr_radius > 0.0 || style.border_br_radius > 0.0 || style.border_bl_radius > 0.0);
        let r_tl = if (has_per_corner_r) style.border_tl_radius else style.border_radius;
        let r_tr = if (has_per_corner_r) style.border_tr_radius else style.border_radius;
        let r_br = if (has_per_corner_r) style.border_br_radius else style.border_radius;
        let r_bl = if (has_per_corner_r) style.border_bl_radius else style.border_radius;
        let ry_tl = if (style.has_elliptical_border_radius) style.border_tl_radius_y else r_tl;
        let ry_tr = if (style.has_elliptical_border_radius) style.border_tr_radius_y else r_tr;
        let ry_br = if (style.has_elliptical_border_radius) style.border_br_radius_y else r_br;
        let ry_bl = if (style.has_elliptical_border_radius) style.border_bl_radius_y else r_bl;
        const has_elliptical_r = (ry_tl != r_tl || ry_tr != r_tr || ry_br != r_br || ry_bl != r_bl);
        if (has_elliptical_r) {
            scaleCornerRadiiElliptical(rect.width, rect.height, &r_tl, &r_tr, &r_br, &r_bl, &ry_tl, &ry_tr, &ry_br, &ry_bl);
        } else {
            scaleCornerRadii(rect.width, rect.height, &r_tl, &r_tr, &r_br, &r_bl);
            ry_tl = r_tl;
            ry_tr = r_tr;
            ry_br = r_br;
            ry_bl = r_bl;
        }

        const has_custom_shape = (style.corner_shape_tl != CornerShape.Round ||
            style.corner_shape_tr != CornerShape.Round ||
            style.corner_shape_br != CornerShape.Round ||
            style.corner_shape_bl != CornerShape.Round);
        const has_per_side_border = (style.border_top_width > 0.0 || style.border_right_width > 0.0 || style.border_bottom_width > 0.0 || style.border_left_width > 0.0);
        const bt = if (has_per_side_border) style.border_top_width else style.border_width;
        const br = if (has_per_side_border) style.border_right_width else style.border_width;
        const bb = if (has_per_side_border) style.border_bottom_width else style.border_width;
        const bl = if (has_per_side_border) style.border_left_width else style.border_width;
        const has_any_border = (bt > 0.0 || br > 0.0 || bb > 0.0 || bl > 0.0);
        const non_uniform_r = (r_tl != r_tr || r_tl != r_br || r_tl != r_bl);
        const non_uniform_b = (bt != br || bt != bb || bt != bl ||
            style.border_top_color.r != style.border_right_color.r || style.border_top_color.g != style.border_right_color.g || style.border_top_color.b != style.border_right_color.b ||
            style.border_top_color.r != style.border_bottom_color.r || style.border_top_color.g != style.border_bottom_color.g || style.border_top_color.b != style.border_bottom_color.b ||
            style.border_top_color.r != style.border_left_color.r || style.border_top_color.g != style.border_left_color.g || style.border_top_color.b != style.border_left_color.b);

        const has_conic = style.conic_gradient.has_gradient;
        const has_bg_grad = (style.bg_gradient.kind != BgGradientKind.None && style.bg_gradient.stop_count > 0 && !style.bg_gradient.clip_text);
        const has_mask_grad = (style.mask_image_kind == MaskImageKind.Gradient && style.mask_gradient.kind != BgGradientKind.None && style.mask_gradient.stop_count > 0);
        const bg_clip_pad = (style.background_clip == BackgroundClip.PaddingBox || style.background_clip == BackgroundClip.ContentBox);
        const bg_clip_content = (style.background_clip == BackgroundClip.ContentBox);
        const bg_clip_text = (style.background_clip == BackgroundClip.Text);
        const bg_x0 = rect.x + (if (bg_clip_pad) bl else 0.0) + (if (bg_clip_content) style.padding_left else 0.0);
        const bg_y0 = rect.y + (if (bg_clip_pad) bt else 0.0) + (if (bg_clip_content) style.padding_top else 0.0);
        const bg_x1 = rect.x + rect.width - (if (bg_clip_pad) br else 0.0) - (if (bg_clip_content) style.padding_right else 0.0);
        const bg_y1 = rect.y + rect.height - (if (bg_clip_pad) bb else 0.0) - (if (bg_clip_content) style.padding_bottom else 0.0);

        if ((has_elliptical_r || non_uniform_r) && !has_custom_shape && !has_any_border) {
            let py = y0;
            while (py < y1) : (py += 1) {
                const py_f = @as(f32, @floatFromInt(py)) + 0.5;
                let px = x0;
                while (px < x1) : (px += 1) {
                    const px_f = @as(f32, @floatFromInt(px)) + 0.5;
                    const edge_cov = ellipticalOuterCoverage(px_f, py_f, rect.x, rect.y, rect.width, rect.height, r_tl, r_tr, r_br, r_bl, ry_tl, ry_tr, ry_br, ry_bl);
                    if (edge_cov <= 0.0) continue;
                    if (!bg_clip_text && (!bg_clip_pad || (px_f >= bg_x0 && px_f < bg_x1 && py_f >= bg_y0 && py_f < bg_y1))) {
                        const base_c = if (has_conic)
                            style.conic_gradient.sampleAt(rect.x, rect.y, rect.width, rect.height, px_f, py_f)
                        else
                            style.bg_color;
                        if (base_c.a > 0) {
                            const blended_a = @as(u8, @intFromFloat(@as(f32, @floatFromInt(base_c.a)) * edge_cov));
                            if (blended_a > 0) _.blendPixel(px, py, CssColor.rgba(base_c.r, base_c.g, base_c.b, blended_a));
                        }
                        if (has_bg_grad) {
                            const gc = style.bg_gradient.sampleAt(rect.x, rect.y, rect.width, rect.height, px_f, py_f);
                            if (gc.a > 0) {
                                const blended_a = @as(u8, @intFromFloat(@as(f32, @floatFromInt(gc.a)) * edge_cov));
                                if (blended_a > 0) _.blendPixel(px, py, CssColor.rgba(gc.r, gc.g, gc.b, blended_a));
                            }
                        }
                    }
                }
            }
            return;
        }

        if (has_custom_shape || non_uniform_r || non_uniform_b || collapsed_corners != null) {
            const pad_cx = rect.x + bl + @max(0.0, rect.width - bl - br) * 0.5;
            const pad_cy = rect.y + bt + @max(0.0, rect.height - bt - bb) * 0.5;
            const use_rect_aa = (!has_custom_shape && r_tl == 0.0 && r_tr == 0.0 && r_br == 0.0 && r_bl == 0.0 && collapsed_corners == null);
            const aa_cx = rect.x + rect.width * 0.5;
            const aa_cy = rect.y + rect.height * 0.5;
            const aa_half_w = rect.width * 0.5;
            const aa_half_h = rect.height * 0.5;
            let py = y0;
            while (py < y1) : (py += 1) {
                const py_f = @as(f32, @floatFromInt(py)) + 0.5;
                let px = x0;
                while (px < x1) : (px += 1) {
                    const px_f = @as(f32, @floatFromInt(px)) + 0.5;
                    let edge_cov: f32 = 1.0;
                    if (use_rect_aa) {
                        const out_dist = @max(@abs(px_f - aa_cx) - aa_half_w, @abs(py_f - aa_cy) - aa_half_h);
                        if (out_dist >= 0.5) continue;
                        edge_cov = std.math.clamp(0.5 - out_dist, 0.0, 1.0);
                    } else if (!isInsideOuterShape(px_f, py_f, rect.x, rect.y, rect.width, rect.height, r_tl, r_tr, r_br, r_bl, style.corner_shape_tl, style.corner_shape_tr, style.corner_shape_br, style.corner_shape_bl)) {
                        continue;
                    }
                    let final_color = if (has_conic)
                        style.conic_gradient.sampleAt(rect.x, rect.y, rect.width, rect.height, px_f, py_f)
                    else
                        style.bg_color;

                    let in_border = false;
                    let side_col = style.border_color;
                    const in_border_region = if (use_rect_aa)
                        ((bt > 0.0 && py_f - rect.y < bt) || (bb > 0.0 && (rect.y + rect.height) - py_f < bb) || (bl > 0.0 && px_f - rect.x < bl) || (br > 0.0 && (rect.x + rect.width) - px_f < br))
                    else
                        !isInsideInnerShape(px_f, py_f, rect.x, rect.y, rect.width, rect.height, bt, br, bb, bl, r_tl, r_tr, r_br, r_bl, style.corner_shape_tl, style.corner_shape_tr, style.corner_shape_br, style.corner_shape_bl);
                    if (has_any_border && in_border_region) {
                        in_border = true;
                        const dx_l = px_f - rect.x;
                        const dx_r = (rect.x + rect.width) - px_f;
                        const dy_t = py_f - rect.y;
                        const dy_b = (rect.y + rect.height) - py_f;

                        if (cc := collapsed_corners) {
                            const in_t = (bt > 0.0 && dy_t < bt);
                            const in_r = (br > 0.0 && dx_r < br);
                            const in_b = (bb > 0.0 && dy_b < bb);
                            const in_l = (bl > 0.0 && dx_l < bl);
                            if (in_t && in_l) {
                                side_col = cc.tl;
                            } else if (in_t && in_r) {
                                side_col = cc.tr;
                            } else if (in_b && in_l) {
                                side_col = cc.bl;
                            } else if (in_b && in_r) {
                                side_col = cc.br;
                            } else if (in_t) {
                                side_col = style.border_top_color;
                            } else if (in_b) {
                                side_col = style.border_bottom_color;
                            } else if (in_l) {
                                side_col = style.border_left_color;
                            } else if (in_r) {
                                side_col = style.border_right_color;
                            }
                        } else {
                            let best_score: f32 = 1.0e9;
                            if (bt > 0.0 && (py_f < pad_cy || dy_t < bt)) {
                                const s = dy_t / bt;
                                if (s < best_score) { best_score = s; side_col = style.border_top_color; }
                            }
                            if (bb > 0.0 && (py_f >= pad_cy || dy_b < bb)) {
                                const s = dy_b / bb;
                                if (s < best_score) { best_score = s; side_col = style.border_bottom_color; }
                            }
                            if (bl > 0.0 && (px_f < pad_cx || dx_l < bl)) {
                                const s = dx_l / bl;
                                if (s < best_score) { best_score = s; side_col = style.border_left_color; }
                            }
                            if (br > 0.0 && (px_f >= pad_cx || dx_r < br)) {
                                const s = dx_r / br;
                                if (s < best_score) { best_score = s; side_col = style.border_right_color; }
                            }
                        }
                    }
                    if ((!in_border || side_col.a < 255) && !bg_clip_text && (!bg_clip_pad || (px_f >= bg_x0 && px_f < bg_x1 && py_f >= bg_y0 && py_f < bg_y1))) {
                        if (final_color.a > 0) {
                            const blended_a = if (edge_cov < 1.0) @as(u8, @intFromFloat(@round(@as(f32, @floatFromInt(final_color.a)) * edge_cov))) else final_color.a;
                            if (blended_a > 0) _.blendPixel(px, py, CssColor.rgba(final_color.r, final_color.g, final_color.b, blended_a));
                        }
                        if (has_bg_grad) {
                            const gc = style.bg_gradient.sampleAt(rect.x, rect.y, rect.width, rect.height, px_f, py_f);
                            if (gc.a > 0) {
                                const blended_a = if (edge_cov < 1.0) @as(u8, @intFromFloat(@round(@as(f32, @floatFromInt(gc.a)) * edge_cov))) else gc.a;
                                if (blended_a > 0) _.blendPixel(px, py, CssColor.rgba(gc.r, gc.g, gc.b, blended_a));
                            }
                        }
                    }
                    if (in_border && side_col.a > 0) {
                        const blended_a = if (edge_cov < 1.0) @as(u8, @intFromFloat(@round(@as(f32, @floatFromInt(side_col.a)) * edge_cov))) else side_col.a;
                        if (blended_a > 0) _.blendPixel(px, py, CssColor.rgba(side_col.r, side_col.g, side_col.b, blended_a));
                    }
                }
            }
            return;
        }

        // Fast path: axis-aligned rectangle with no border and no rounded corners
        if (r_tl <= 0.0 && !has_any_border) {
            if (bg_clip_text) return;
            const snap_rx0 = if (bg_clip_pad) bg_x0 else rect.x;
            const snap_ry0 = if (bg_clip_pad) bg_y0 else rect.y;
            const snap_rx1 = if (bg_clip_pad) bg_x1 else (rect.x + rect.width);
            const snap_ry1 = if (bg_clip_pad) bg_y1 else (rect.y + rect.height);
            let sx0 = @max(x0, @as(i32, @intFromFloat(@round(snap_rx0))));
            let sy0 = @max(y0, @as(i32, @intFromFloat(@round(snap_ry0))));
            let sx1 = @min(x1, @as(i32, @intFromFloat(@round(snap_rx1))));
            let sy1 = @min(y1, @as(i32, @intFromFloat(@round(snap_ry1))));
            if (snap_rx1 > snap_rx0 && sx1 <= sx0 && sx0 < x1) sx1 = sx0 + 1;
            if (snap_ry1 > snap_ry0 && sy1 <= sy0 && sy0 < y1) sy1 = sy0 + 1;
            x0 = sx0;
            y0 = sy0;
            x1 = sx1;
            y1 = sy1;
            if (x0 >= x1 || y0 >= y1) return;
            let py = y0;
            while (py < y1) : (py += 1) {
                const py_f = @as(f32, @floatFromInt(py)) + 0.5;
                let px = x0;
                while (px < x1) : (px += 1) {
                    const px_f = @as(f32, @floatFromInt(px)) + 0.5;
                    let base_c = if (has_conic)
                        style.conic_gradient.sampleAt(rect.x, rect.y, rect.width, rect.height, px_f, py_f)
                    else
                        style.bg_color;
                    let mask_f: f32 = 1.0;
                    if (has_mask_grad) {
                        const mc = style.mask_gradient.sampleAt(rect.x, rect.y, rect.width, rect.height, px_f, py_f);
                        mask_f = @as(f32, @floatFromInt(mc.a)) / 255.0;
                    }
                    if (base_c.a > 0 && mask_f > 0.0) {
                        const masked_a = if (has_mask_grad) @as(u8, @intFromFloat(@round(@as(f32, @floatFromInt(base_c.a)) * mask_f))) else base_c.a;
                        if (masked_a > 0) _.blendPixel(px, py, CssColor.rgba(base_c.r, base_c.g, base_c.b, masked_a));
                    }
                    if (has_bg_grad && mask_f > 0.0) {
                        const gc = style.bg_gradient.sampleAt(rect.x, rect.y, rect.width, rect.height, px_f, py_f);
                        if (gc.a > 0) {
                            const masked_ga = if (has_mask_grad) @as(u8, @intFromFloat(@round(@as(f32, @floatFromInt(gc.a)) * mask_f))) else gc.a;
                            if (masked_ga > 0) _.blendPixel(px, py, CssColor.rgba(gc.r, gc.g, gc.b, masked_ga));
                        }
                    }
                }
            }
            return;
        }

        const cx = rect.x + rect.width * 0.5;
        const cy = rect.y + rect.height * 0.5;
        const half_w = rect.width * 0.5;
        const half_h = rect.height * 0.5;
        const r = @min(r_tl, @min(half_w, half_h));
        const uniform_bc = style.border_top_color;

        let py = y0;
        while (py < y1) : (py += 1) {
            let px = x0;
            while (px < x1) : (px += 1) {
                const px_f = @as(f32, @floatFromInt(px)) + 0.5;
                const py_f = @as(f32, @floatFromInt(py)) + 0.5;
                const dx = @abs(px_f - cx) - (half_w - r);
                const dy = @abs(py_f - cy) - (half_h - r);
                const out_dist = @sqrt(@max(dx, 0.0) * @max(dx, 0.0) + @max(dy, 0.0) * @max(dy, 0.0)) + @min(@max(dx, dy), 0.0) - r;

                if (out_dist < 0.5) {
                    const edge_cov = std.math.clamp(0.5 - out_dist, 0.0, 1.0);
                    const neg_bw = 0.0 - style.border_width;
                    const in_u_border = (style.border_width > 0.0 && out_dist >= neg_bw);
                    if ((!in_u_border || uniform_bc.a < 255) && !bg_clip_text && (!bg_clip_pad || (px_f >= bg_x0 && px_f < bg_x1 && py_f >= bg_y0 && py_f < bg_y1))) {
                        const base_c = if (has_conic)
                            style.conic_gradient.sampleAt(rect.x, rect.y, rect.width, rect.height, px_f, py_f)
                        else
                            style.bg_color;
                        if (base_c.a > 0) {
                            const blended_a = @as(u8, @intFromFloat(@round(@as(f32, @floatFromInt(base_c.a)) * edge_cov)));
                            _.blendPixel(px, py, CssColor.rgba(base_c.r, base_c.g, base_c.b, blended_a));
                        }
                        if (has_bg_grad) {
                            const gc = style.bg_gradient.sampleAt(rect.x, rect.y, rect.width, rect.height, px_f, py_f);
                            if (gc.a > 0) {
                                const blended_a = @as(u8, @intFromFloat(@round(@as(f32, @floatFromInt(gc.a)) * edge_cov)));
                                _.blendPixel(px, py, CssColor.rgba(gc.r, gc.g, gc.b, blended_a));
                            }
                        }
                    }
                    if (in_u_border && uniform_bc.a > 0) {
                        const bc = uniform_bc;
                        const blended_a = @as(u8, @intFromFloat(@round(@as(f32, @floatFromInt(bc.a)) * edge_cov)));
                        _.blendPixel(px, py, CssColor.rgba(bc.r, bc.g, bc.b, blended_a));
                    }
                }
            }
        }
    }

    fn fillRectClipped(*_, rx: f32, ry: f32, rw: f32, rh: f32, color: CssColor, clip: ClipRect?) {
        if (color.a == 0 || rw <= 0.0 || rh <= 0.0) return;
        let x0 = @max(_.origin_x, @as(i32, @intFromFloat(@floor(rx))));
        let y0 = @max(_.origin_y, @as(i32, @intFromFloat(@floor(ry))));
        let x1 = @min(_.origin_x + @as(i32, _.width), @as(i32, @intFromFloat(@ceil(rx + rw))));
        let y1 = @min(_.origin_y + @as(i32, _.height), @as(i32, @intFromFloat(@ceil(ry + rh))));
        if (c := clip) {
            x0 = @max(x0, c.x0);
            y0 = @max(y0, c.y0);
            x1 = @min(x1, c.x1);
            y1 = @min(y1, c.y1);
        }
        if (x0 >= x1 || y0 >= y1) return;
        let py = y0;
        while (py < y1) : (py += 1) {
            let px = x0;
            while (px < x1) : (px += 1) {
                _.blendPixel(px, py, color);
            }
        }
    }

    fn drawColorEmojiClipped(*_, x: f32, y: f32, size: f32, codepoint: u32, alpha: u8, clip: ClipRect?) {
        comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
            if (alpha == 0 || size <= 0.0) return;
            const x0 = @as(i32, @intFromFloat(@floor(x)));
            const y0 = @as(i32, @intFromFloat(@floor(y)));
            const side = @max(8, @as(i32, @intFromFloat(@ceil(size))));
            const fside: f32 = @floatFromInt(side);

            if (codepoint == 0x2705) {
                // U+2705 ✅: Green rounded square with white check mark
                const bg = CssColor.rgba(46, 184, 92, alpha);
                const fg = CssColor.rgba(255, 255, 255, alpha);
                const pad = fside * 0.08;
                const rad = fside * 0.18;
                let dy: i32 = 0;
                while (dy < side) : (dy += 1) {
                    const py = y0 + dy;
                    if (c := clip) {
                        if (py < c.y0 || py >= c.y1) continue;
                    }
                    const fy: f32 = @as(f32, @floatFromInt(dy)) + 0.5;
                    if (fy < pad || fy > fside - pad) continue;
                    const ny = (fy - pad) / @max(1.0, fside - 2.0 * pad);
                    let dx: i32 = 0;
                    while (dx < side) : (dx += 1) {
                        const px = x0 + dx;
                        if (c := clip) {
                            if (px < c.x0 || px >= c.x1) continue;
                        }
                        const fx: f32 = @as(f32, @floatFromInt(dx)) + 0.5;
                        if (fx < pad || fx > fside - pad) continue;
                        // Rounded corner test
                        const lx = fx - pad;
                        const rx = (fside - pad) - fx;
                        const ty = fy - pad;
                        const by = (fside - pad) - fy;
                        const cx = @min(lx, rx);
                        const cy = @min(ty, by);
                        if (cx < rad && cy < rad) {
                            const ux = rad - cx;
                            const uy = rad - cy;
                            if (ux * ux + uy * uy > rad * rad) continue;
                        }
                        const nx = (fx - pad) / @max(1.0, fside - 2.0 * pad);
                        // Check mark stroke: segment1 (0.22,0.52)->(0.42,0.72), segment2 (0.42,0.72)->(0.78,0.28)
                        let is_check = false;
                        if (nx >= 0.20 && nx <= 0.44) {
                            const ty1 = 0.52 + (nx - 0.22);
                            if (@abs(ny - ty1) <= 0.085) is_check = true;
                        }
                        if (!is_check && nx >= 0.40 && nx <= 0.80) {
                            const ty2 = 0.72 - (nx - 0.42) * 1.22;
                            if (@abs(ny - ty2) <= 0.085) is_check = true;
                        }
                        _.blendPixel(px, py, if (is_check) fg else bg);
                    }
                }
                return;
            }

            if (codepoint == 0x274C) {
                // U+274C ❌: Bold red cross mark
                const red = CssColor.rgba(229, 57, 53, alpha);
                const pad = fside * 0.12;
                const span = @max(1.0, fside - 2.0 * pad);
                let dy: i32 = 0;
                while (dy < side) : (dy += 1) {
                    const py = y0 + dy;
                    if (c := clip) {
                        if (py < c.y0 || py >= c.y1) continue;
                    }
                    const fy: f32 = @as(f32, @floatFromInt(dy)) + 0.5;
                    if (fy < pad || fy > fside - pad) continue;
                    const ny = (fy - pad) / span;
                    let dx: i32 = 0;
                    while (dx < side) : (dx += 1) {
                        const px = x0 + dx;
                        if (c := clip) {
                            if (px < c.x0 || px >= c.x1) continue;
                        }
                        const fx: f32 = @as(f32, @floatFromInt(dx)) + 0.5;
                        if (fx < pad || fx > fside - pad) continue;
                        const nx = (fx - pad) / span;
                        if (@abs(nx - ny) <= 0.14 || @abs(nx + ny - 1.0) <= 0.14) {
                            _.blendPixel(px, py, red);
                        }
                    }
                }
                return;
            }

            // Generic color emoji fallback (saturated disc)
            const palette = codepoint % 5;
            const fill = if (palette == 0)
                CssColor.rgba(255, 202, 40, alpha)
            else if (palette == 1)
                CssColor.rgba(66, 165, 245, alpha)
            else if (palette == 2)
                CssColor.rgba(102, 187, 106, alpha)
            else if (palette == 3)
                CssColor.rgba(239, 83, 80, alpha)
            else
                CssColor.rgba(171, 71, 188, alpha);
            const half = fside * 0.5;
            const r = fside * 0.42;
            const r2 = r * r;
            let dy: i32 = 0;
            while (dy < side) : (dy += 1) {
                const py = y0 + dy;
                if (c := clip) {
                    if (py < c.y0 || py >= c.y1) continue;
                }
                const oy = (@as(f32, @floatFromInt(dy)) + 0.5) - half;
                let dx: i32 = 0;
                while (dx < side) : (dx += 1) {
                    const px = x0 + dx;
                    if (c := clip) {
                        if (px < c.x0 || px >= c.x1) continue;
                    }
                    const ox = (@as(f32, @floatFromInt(dx)) + 0.5) - half;
                    if (ox * ox + oy * oy <= r2) {
                        _.blendPixel(px, py, fill);
                    }
                }
            }

        } else {
            * = _.width; * = x; * = y; * = size; * = codepoint; * = alpha; * = clip;
        }
    }

    fn drawGlyph8x8ScaledClipped(*_, x: f32, y: f32, scale: f32, glyph: []const u8, color: CssColor, clip: ClipRect?) {
        let row: usize = 0;
        while (row < 8 && row < glyph.len) : (row += 1) {
            const bits = glyph[row];
            if (bits == 0) continue;
            const gy0 = @as(i32, @intFromFloat(@floor(y + @as(f32, @floatFromInt(row)) * scale)));
            const gy1 = @max(gy0 + 1, @as(i32, @intFromFloat(@floor(y + @as(f32, @floatFromInt(row + 1)) * scale))));
            let col: usize = 0;
            while (col < 8) : (col += 1) {
                const shift: u3 = @intCast(7 - col);
                if (((bits >> shift) & 1) == 1) {
                    const gx0 = @as(i32, @intFromFloat(@floor(x + @as(f32, @floatFromInt(col)) * scale)));
                    const gx1 = @max(gx0 + 1, @as(i32, @intFromFloat(@floor(x + @as(f32, @floatFromInt(col + 1)) * scale))));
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
                            _.blendPixel(px, py, color);
                        }
                    }
                }
            }
        }
    }

    fn drawTextClipped(*_, x: f32, y: f32, text: []const u8, color: CssColor, clip: ClipRect?) {
        if (color.a == 0 || text.len == 0) {
            return;
        }
        let cursor_x = @as(i32, @intFromFloat(x));
        const base_y = @as(i32, @intFromFloat(y));

        let ti: usize = 0;
        while (ti < text.len) {
            const b0 = text[ti];
            let codepoint: u32 = @as(u32, b0);
            let step: usize = 1;
            if (b0 >= 0x80) {
                if ((b0 & 0xE0) == 0xC0 && ti + 1 < text.len) {
                    const b1 = text[ti + 1];
                    if ((b1 & 0xC0) == 0x80) {
                        codepoint = (@as(u32, b0 & 0x1F) << 6) | @as(u32, b1 & 0x3F);
                        step = 2;
                    }
                } else if ((b0 & 0xF0) == 0xE0 && ti + 2 < text.len) {
                    const b1 = text[ti + 1];
                    const b2 = text[ti + 2];
                    if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80) {
                        codepoint = (@as(u32, b0 & 0x0F) << 12) | (@as(u32, b1 & 0x3F) << 6) | @as(u32, b2 & 0x3F);
                        step = 3;
                    }
                } else if ((b0 & 0xF8) == 0xF0 && ti + 3 < text.len) {
                    const b1 = text[ti + 1];
                    const b2 = text[ti + 2];
                    const b3 = text[ti + 3];
                    if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80 && (b3 & 0xC0) == 0x80) {
                        codepoint = (@as(u32, b0 & 0x07) << 18) | (@as(u32, b1 & 0x3F) << 12) | (@as(u32, b2 & 0x3F) << 6) | @as(u32, b3 & 0x3F);
                        step = 4;
                    }
                }
            }
            ti += step;
            if (codepoint == '\n' || codepoint == '\r' || codepoint == 0xFE0F || codepoint == 0xFE0E || isBidiFormatControl(codepoint)) continue;
            if (codepoint < 128) {
                const ch: u8 = @intCast(codepoint);
                if (ch > 32 && ch < 127) {
                    const glyph = getAsciiGlyph8x8(ch);
                    let row: usize = 0;
                    while (row < 8) : (row += 1) {
                        const bits = glyph[row];
                        let col: usize = 0;
                        while (col < 8) : (col += 1) {
                            const shift: u3 = @intCast(7 - col);
                            if (((bits >> shift) & 1) == 1) {
                                const px = cursor_x + @as(i32, @intCast(col));
                                const py = base_y + @as(i32, @intCast(row)) + 2;
                                if (c := clip) {
                                    if (px < c.x0 || px >= c.x1 || py < c.y0 || py >= c.y1) continue;
                                }
                                _.blendPixel(px, py, color);
                            }
                        }
                    }
                }
                cursor_x += 8;
            } else if (isDefaultEmojiPresentation(codepoint) || hasEmojiVariationSelector(text, ti)) {
                _.drawColorEmojiClipped(@floatFromInt(cursor_x), y, 10.0, codepoint, color.a, clip);
                cursor_x += 11;
            } else {
                if (codepoint != 0x3000 && codepoint != 0x00A0) {
                    let gbuf: [8]u8 = [0, 0, 0, 0, 0, 0, 0, 0];
                    fillNonAsciiGlyph8x8(codepoint, &gbuf);
                    _.drawGlyph8x8ScaledClipped(@floatFromInt(cursor_x), @floatFromInt(base_y + 2), 1.0, gbuf[0..8], color, clip);
                }
                cursor_x += 8;
            }
        }
    }

    fn drawText(*_, x: f32, y: f32, text: []const u8, color: CssColor) {
        _.drawTextClipped(x, y, text, color, null);
    }

    fn drawAhemTextClipped(*_, x: f32, y: f32, text: []const u8, font_size_px: f32, color: CssColor, clip: ClipRect?) {
        if (color.a == 0 || text.len == 0 || font_size_px <= 0.0) {
            return;
        }
        const step_x = font_size_px;
        const ry = @round(y);
        const rh = @round(y + font_size_px) - ry;
        let cursor_x = x;

        let ti: usize = 0;
        while (ti < text.len) {
            const b0 = text[ti];
            let codepoint: u32 = @as(u32, b0);
            let step: usize = 1;
            if (b0 >= 0x80) {
                if ((b0 & 0xE0) == 0xC0 && ti + 1 < text.len) {
                    const b1 = text[ti + 1];
                    if ((b1 & 0xC0) == 0x80) {
                        codepoint = (@as(u32, b0 & 0x1F) << 6) | @as(u32, b1 & 0x3F);
                        step = 2;
                    }
                } else if ((b0 & 0xF0) == 0xE0 && ti + 2 < text.len) {
                    const b1 = text[ti + 1];
                    const b2 = text[ti + 2];
                    if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80) {
                        codepoint = (@as(u32, b0 & 0x0F) << 12) | (@as(u32, b1 & 0x3F) << 6) | @as(u32, b2 & 0x3F);
                        step = 3;
                    }
                } else if ((b0 & 0xF8) == 0xF0 && ti + 3 < text.len) {
                    const b1 = text[ti + 1];
                    const b2 = text[ti + 2];
                    const b3 = text[ti + 3];
                    if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80 && (b3 & 0xC0) == 0x80) {
                        codepoint = (@as(u32, b0 & 0x07) << 18) | (@as(u32, b1 & 0x3F) << 12) | (@as(u32, b2 & 0x3F) << 6) | @as(u32, b3 & 0x3F);
                        step = 4;
                    }
                }
            }
            ti += step;
            if (codepoint == '\r' || codepoint == 0xFE0F || codepoint == 0xFE0E || isBidiFormatControl(codepoint)) continue;
            if (codepoint == ' ' || codepoint == '\t' || codepoint == '\n' || codepoint == 0x00A0 || codepoint == 0x3000) {
                cursor_x += step_x;
                continue;
            }
            const rx = @round(cursor_x);
            const rw = @round(cursor_x + step_x) - rx;
            _.fillRectClipped(rx, ry, rw, rh, color, clip);
            cursor_x += step_x;
        }
    }

    fn drawAhemTextVerticalClipped(*_, x: f32, y: f32, text: []const u8, font_size_px: f32, color: CssColor, clip: ClipRect?) {
        if (color.a == 0 || text.len == 0 || font_size_px <= 0.0) {
            return;
        }
        const step_y = font_size_px;
        const rx = @round(x);
        const rw = @round(x + font_size_px) - rx;
        let cursor_y = y;

        let ti: usize = 0;
        while (ti < text.len) {
            const b0 = text[ti];
            let cp: u32 = @as(u32, b0);
            let step: usize = 1;
            if (b0 >= 0x80) {
                if ((b0 & 0xE0) == 0xC0 && ti + 1 < text.len) {
                    const b1 = text[ti + 1];
                    if ((b1 & 0xC0) == 0x80) {
                        cp = (@as(u32, b0 & 0x1F) << 6) | @as(u32, b1 & 0x3F);
                        step = 2;
                    }
                } else if ((b0 & 0xF0) == 0xE0 && ti + 2 < text.len) {
                    const b1 = text[ti + 1];
                    const b2 = text[ti + 2];
                    if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80) {
                        cp = (@as(u32, b0 & 0x0F) << 12) | (@as(u32, b1 & 0x3F) << 6) | @as(u32, b2 & 0x3F);
                        step = 3;
                    }
                } else if ((b0 & 0xF8) == 0xF0 && ti + 3 < text.len) {
                    const b1 = text[ti + 1];
                    const b2 = text[ti + 2];
                    const b3 = text[ti + 3];
                    if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80 && (b3 & 0xC0) == 0x80) {
                        cp = (@as(u32, b0 & 0x07) << 18) | (@as(u32, b1 & 0x3F) << 12) | (@as(u32, b2 & 0x3F) << 6) | @as(u32, b3 & 0x3F);
                        step = 4;
                    }
                }
            }
            ti += step;
            if (cp == '\r' || cp == 0xFE0F || cp == 0xFE0E || isBidiFormatControl(cp)) continue;
            if (cp == ' ' || cp == '\t' || cp == '\n' || cp == 0x00A0 || cp == 0x3000) {
                cursor_y += step_y;
                continue;
            }
            const ry = @round(cursor_y);
            const rh = @round(cursor_y + step_y) - ry;
            _.fillRectClipped(rx, ry, rw, rh, color, clip);
            cursor_y += step_y;
        }
    }

    fn drawAhemTextWrappedClipped(
        *_,
        x: f32,
        y: f32,
        max_w: f32,
        line_h: f32,
        text: []const u8,
        font_size_px: f32,
        word_spacing_px: f32,
        color: CssColor,
        clip: ClipRect?,
    ) {
        if (color.a == 0 || text.len == 0 || font_size_px <= 0.0) return;
        const eff_lh = if (line_h > 0.0) line_h else font_size_px;
        const half_leading = @max(0.0, (eff_lh - font_size_px) * 0.5);
        let cur_line_w: f32 = 0.0;
        let pending_sp_w: f32 = 0.0;
        let line_idx: usize = 0;

        let ti: usize = 0;
        while (ti < text.len) {
            const b0 = text[ti];
            if (b0 == '\r') {
                ti += 1;
                continue;
            }
            if (b0 == '\n') {
                ti += 1;
                line_idx += 1;
                cur_line_w = 0.0;
                pending_sp_w = 0.0;
                continue;
            }
            if (b0 == ' ' || b0 == '\t') {
                ti += 1;
                if (cur_line_w > 0.0) {
                    pending_sp_w += @max(0.0, font_size_px + word_spacing_px);
                }
                continue;
            }
            const word_start = ti;
            let word_glyphs: usize = 0;
            while (ti < text.len) {
                const wb = text[ti];
                if (wb == ' ' || wb == '\t' || wb == '\n' || wb == '\r') break;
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
                if (cp == 0xFE0F || cp == 0xFE0E || isBidiFormatControl(cp)) continue;
                word_glyphs += 1;
            }
            const word_w = @as(f32, @floatFromInt(word_glyphs)) * font_size_px;
            if (cur_line_w > 0.0 && cur_line_w + pending_sp_w + word_w > max_w + 0.01) {
                line_idx += 1;
                cur_line_w = 0.0;
                pending_sp_w = 0.0;
            }
            const draw_x = x + cur_line_w + pending_sp_w;
            const draw_y = y + @as(f32, @floatFromInt(line_idx)) * eff_lh + half_leading;
            _.drawAhemTextClipped(draw_x, draw_y, text[word_start..ti], font_size_px, color, clip);
            cur_line_w += pending_sp_w + word_w;
            pending_sp_w = 0.0;
        }
    }

    fn drawAhemTextVerticalWrappedClipped(
        *_,
        x: f32,
        y: f32,
        box_w: f32,
        max_h: f32,
        line_h: f32,
        is_vrl: bool,
        text: []const u8,
        font_size_px: f32,
        color: CssColor,
        clip: ClipRect?,
    ) {
        if (color.a == 0 || text.len == 0 || font_size_px <= 0.0) return;
        const eff_lh = if (line_h > 0.0) line_h else font_size_px;
        const half_leading = @max(0.0, (eff_lh - font_size_px) * 0.5);
        let cur_col_h: f32 = 0.0;
        let pending_sp_h: f32 = 0.0;
        let col_idx: usize = 0;

        let ti: usize = 0;
        while (ti < text.len) {
            const b0 = text[ti];
            if (b0 == '\r') {
                ti += 1;
                continue;
            }
            if (b0 == '\n') {
                ti += 1;
                col_idx += 1;
                cur_col_h = 0.0;
                pending_sp_h = 0.0;
                continue;
            }
            if (b0 == ' ' || b0 == '\t') {
                ti += 1;
                if (cur_col_h > 0.0) {
                    pending_sp_h += font_size_px;
                }
                continue;
            }
            const word_start = ti;
            let word_glyphs: usize = 0;
            while (ti < text.len) {
                const wb = text[ti];
                if (wb == ' ' || wb == '\t' || wb == '\n' || wb == '\r') break;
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
                if (cp == 0xFE0F || cp == 0xFE0E || isBidiFormatControl(cp)) continue;
                word_glyphs += 1;
            }
            const word_h = @as(f32, @floatFromInt(word_glyphs)) * font_size_px;
            if (cur_col_h > 0.0 && cur_col_h + pending_sp_h + word_h > max_h + 0.01) {
                col_idx += 1;
                cur_col_h = 0.0;
                pending_sp_h = 0.0;
            }
            const col_off = @as(f32, @floatFromInt(col_idx)) * eff_lh;
            const draw_x = if (is_vrl) (x + box_w - col_off - eff_lh + half_leading) else (x + col_off + half_leading);
            const draw_y = y + cur_col_h + pending_sp_h;
            _.drawAhemTextVerticalClipped(draw_x, draw_y, text[word_start..ti], font_size_px, color, clip);
            cur_col_h += pending_sp_h + word_h;
            pending_sp_h = 0.0;
        }
    }

    fn drawScaledTextClipped(*_, x: f32, y: f32, text: []const u8, pixel_size: f32, color: CssColor, clip: ClipRect?) {
        _.drawScaledTextSteppedClipped(x, y, text, pixel_size, 0.0, color, clip);
    }

    fn drawScaledTextSteppedClipped(*_, x: f32, y: f32, text: []const u8, pixel_size: f32, step_x_override: f32, color: CssColor, clip: ClipRect?) {
        if (color.a == 0 || text.len == 0 || pixel_size <= 0.0) {
            return;
        }
        const scale = @max(1.0, pixel_size / 8.0);
        const step_x = if (step_x_override > 0.0) step_x_override else (8.0 * scale);
        const scale_x = if (step_x_override > 0.0) (step_x_override / 8.0) else scale;
        let cursor_x = x;

        let ti: usize = 0;
        while (ti < text.len) {
            const b0 = text[ti];
            let codepoint: u32 = @as(u32, b0);
            let step: usize = 1;
            if (b0 >= 0x80) {
                if ((b0 & 0xE0) == 0xC0 && ti + 1 < text.len) {
                    const b1 = text[ti + 1];
                    if ((b1 & 0xC0) == 0x80) {
                        codepoint = (@as(u32, b0 & 0x1F) << 6) | @as(u32, b1 & 0x3F);
                        step = 2;
                    }
                } else if ((b0 & 0xF0) == 0xE0 && ti + 2 < text.len) {
                    const b1 = text[ti + 1];
                    const b2 = text[ti + 2];
                    if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80) {
                        codepoint = (@as(u32, b0 & 0x0F) << 12) | (@as(u32, b1 & 0x3F) << 6) | @as(u32, b2 & 0x3F);
                        step = 3;
                    }
                } else if ((b0 & 0xF8) == 0xF0 && ti + 3 < text.len) {
                    const b1 = text[ti + 1];
                    const b2 = text[ti + 2];
                    const b3 = text[ti + 3];
                    if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80 && (b3 & 0xC0) == 0x80) {
                        codepoint = (@as(u32, b0 & 0x07) << 18) | (@as(u32, b1 & 0x3F) << 12) | (@as(u32, b2 & 0x3F) << 6) | @as(u32, b3 & 0x3F);
                        step = 4;
                    }
                }
            }
            ti += step;
            if (codepoint == '\n' || codepoint == '\r' || codepoint == 0xFE0F || codepoint == 0xFE0E || isBidiFormatControl(codepoint)) continue;
            if (codepoint < 128) {
                const ch: u8 = @intCast(codepoint);
                if (ch > 32 && ch < 127) {
                    const glyph = getAsciiGlyph8x8(ch);
                    let row: usize = 0;
                    while (row < 8) : (row += 1) {
                        const bits = glyph[row];
                        if (bits == 0) continue;
                        const gy0 = @as(i32, @intFromFloat(@floor(y + @as(f32, @floatFromInt(row)) * scale)));
                        const gy1 = @max(gy0 + 1, @as(i32, @intFromFloat(@floor(y + @as(f32, @floatFromInt(row + 1)) * scale))));
                        let col: usize = 0;
                        while (col < 8) : (col += 1) {
                            const shift: u3 = @intCast(7 - col);
                            if (((bits >> shift) & 1) == 1) {
                                const gx0 = @as(i32, @intFromFloat(@floor(cursor_x + @as(f32, @floatFromInt(col)) * scale_x + 2.0e-2)));
                                const gx1 = @max(gx0 + 1, @as(i32, @intFromFloat(@floor(cursor_x + @as(f32, @floatFromInt(col + 1)) * scale_x + 2.0e-2))));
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
                                        _.blendPixel(px, py, color);
                                    }
                                }
                            }
                        }
                    }
                }
                cursor_x += step_x;
            } else if (isDefaultEmojiPresentation(codepoint) || hasEmojiVariationSelector(text, ti)) {
                const emoji_sz = @max(8.0, pixel_size);
                _.drawColorEmojiClipped(cursor_x, y, emoji_sz, codepoint, color.a, clip);
                cursor_x += emoji_sz * 1.1;
            } else {
                if (codepoint != 0x3000 && codepoint != 0x00A0) {
                    let gbuf: [8]u8 = [0, 0, 0, 0, 0, 0, 0, 0];
                    fillNonAsciiGlyph8x8(codepoint, &gbuf);
                    _.drawGlyph8x8ScaledClipped(cursor_x, y, scale, gbuf[0..8], color, clip);
                }
                cursor_x += step_x;
            }
        }
    }

    fn drawScaledTextSteppedWrappedClipped(
        *_,
        x: f32,
        y: f32,
        max_w: f32,
        line_h: f32,
        text: []const u8,
        pixel_size: f32,
        step_x_override: f32,
        color: CssColor,
        clip: ClipRect?,
    ) {
        if (color.a == 0 || text.len == 0 || pixel_size <= 0.0) return;
        const scale = @max(1.0, pixel_size / 8.0);
        const step_x = if (step_x_override > 0.0) step_x_override else (8.0 * scale);
        const eff_lh = if (line_h > 0.0) line_h else pixel_size;
        const half_leading = @max(0.0, (eff_lh - pixel_size) * 0.5);
        let cur_line_w: f32 = 0.0;
        let pending_sp_w: f32 = 0.0;
        let line_idx: usize = 0;

        let ti: usize = 0;
        while (ti < text.len) {
            const b0 = text[ti];
            if (b0 == '\r') {
                ti += 1;
                continue;
            }
            if (b0 == '\n') {
                ti += 1;
                line_idx += 1;
                cur_line_w = 0.0;
                pending_sp_w = 0.0;
                continue;
            }
            if (b0 == ' ' || b0 == '\t') {
                ti += 1;
                if (cur_line_w > 0.0 && pending_sp_w == 0.0) {
                    pending_sp_w = step_x;
                }
                continue;
            }
            const word_start = ti;
            let word_glyphs: usize = 0;
            while (ti < text.len) {
                const wb = text[ti];
                if (wb == ' ' || wb == '\t' || wb == '\n' || wb == '\r') break;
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
                if (cp == 0xFE0F || cp == 0xFE0E || isBidiFormatControl(cp)) continue;
                word_glyphs += 1;
            }
            const word_w = @as(f32, @floatFromInt(word_glyphs)) * step_x;
            if (cur_line_w > 0.0 && cur_line_w + pending_sp_w + word_w > max_w + 0.01) {
                line_idx += 1;
                cur_line_w = 0.0;
                pending_sp_w = 0.0;
            }
            const draw_x = x + cur_line_w + pending_sp_w;
            const draw_y = y + @as(f32, @floatFromInt(line_idx)) * eff_lh + half_leading;
            _.drawScaledTextSteppedClipped(draw_x, draw_y, text[word_start..ti], pixel_size, step_x_override, color, clip);
            cur_line_w += pending_sp_w + word_w;
            pending_sp_w = 0.0;
        }
    }

    fn drawScaledTextWithGradientClipped(
        *_,
        x: f32,
        y: f32,
        text: []const u8,
        pixel_size: f32,
        box_rect: Rect,
        grad: *const ResolvedPaintStyle,
        clip: ClipRect?,
    ) {
        comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
            if (text.len == 0 || pixel_size <= 0.0) {
                return;
            }
            const scale = @max(1.0, pixel_size / 8.0);
            const step_x = 8.0 * scale;
            let cursor_x = x;

            let ti: usize = 0;
            while (ti < text.len) : (ti += 1) {
                const ch = text[ti];
                if (ch == '\n' || ch == '\r') continue;
                if (ch > 32 && ch < 127) {
                    const glyph = getAsciiGlyph8x8(ch);
                    let row: usize = 0;
                    while (row < 8) : (row += 1) {
                        const bits = glyph[row];
                        if (bits == 0) continue;
                        const gy0 = @as(i32, @intFromFloat(@floor(y + @as(f32, @floatFromInt(row)) * scale)));
                        const gy1 = @max(gy0 + 1, @as(i32, @intFromFloat(@floor(y + @as(f32, @floatFromInt(row + 1)) * scale))));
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
                                    const py_f = @as(f32, @floatFromInt(py)) + 0.5;
                                    let px = gx0;
                                    while (px < gx1) : (px += 1) {
                                        if (c := clip) {
                                            if (px < c.x0 || px >= c.x1) continue;
                                        }
                                        const px_f = @as(f32, @floatFromInt(px)) + 0.5;
                                        const gc = grad.bg_gradient.sampleAt(box_rect.x, box_rect.y, box_rect.width, box_rect.height, px_f, py_f);
                                        if (gc.a > 0) {
                                            _.blendPixel(px, py, gc);
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                cursor_x += step_x;
            }

        } else {
            * = _.width; * = x; * = y; * = text; * = pixel_size; * = box_rect; * = grad; * = clip;
        }
    }

    fn blitRgba(*_, dst_x: i32, dst_y: i32, src_pixels: []const u8, src_w: u32, src_h: u32) {
        let sy: u32 = 0;
        while (sy < src_h) : (sy += 1) {
            let py = dst_y + @as(i32, @intCast(sy));
            let ly = py - _.origin_y;
            if (ly < 0 || ly >= @as(i32, @intCast(_.height))) continue;
            let sx: u32 = 0;
            while (sx < src_w) : (sx += 1) {
                let px = dst_x + @as(i32, @intCast(sx));
                let lx = px - _.origin_x;
                if (lx < 0 || lx >= @as(i32, @intCast(_.width))) continue;
                let s_idx = (@as(usize, sy) * @as(usize, src_w) + @as(usize, sx)) * 4;
                if (s_idx + 3 >= src_pixels.len) break;
                let a = src_pixels[s_idx + 3];
                if (a == 0) continue;
                if (_.clip_shape_depth > 0 && !_.passesClipShapes(px, py)) continue;
                if (a == 255) {
                    let d_idx = (@as(usize, @intCast(ly)) * @as(usize, _.width) + @as(usize, @intCast(lx))) * 4;
                    _.pixels[d_idx] = src_pixels[s_idx];
                    _.pixels[d_idx + 1] = src_pixels[s_idx + 1];
                    _.pixels[d_idx + 2] = src_pixels[s_idx + 2];
                    _.pixels[d_idx + 3] = 255;
                } else {
                    let c = CssColor.rgba(src_pixels[s_idx], src_pixels[s_idx + 1], src_pixels[s_idx + 2], a);
                    _.blendPixel(px, py, c);
                }
            }
        }
    }

    fn blitScaledRgba(*_, dst_x: i32, dst_y: i32, dst_w: u32, dst_h: u32, src_pixels: []const u8, src_w: u32, src_h: u32) {
        if (dst_w == 0 || dst_h == 0 || src_w == 0 || src_h == 0) return;
        if (dst_w == src_w && dst_h == src_h) {
            _.blitRgba(dst_x, dst_y, src_pixels, src_w, src_h);
            return;
        }
        let dy: u32 = 0;
        while (dy < dst_h) : (dy += 1) {
            let py = dst_y + @as(i32, @intCast(dy));
            let ly = py - _.origin_y;
            if (ly < 0 || ly >= @as(i32, @intCast(_.height))) continue;
            let sy = (dy * src_h) / dst_h;
            let dx: u32 = 0;
            while (dx < dst_w) : (dx += 1) {
                let px = dst_x + @as(i32, @intCast(dx));
                let lx = px - _.origin_x;
                if (lx < 0 || lx >= @as(i32, @intCast(_.width))) continue;
                let sx = (dx * src_w) / dst_w;
                let s_idx = (@as(usize, sy) * @as(usize, src_w) + @as(usize, sx)) * 4;
                if (s_idx + 3 >= src_pixels.len) break;
                let a = src_pixels[s_idx + 3];
                if (a == 0) continue;
                if (_.clip_shape_depth > 0 && !_.passesClipShapes(px, py)) continue;
                if (a == 255) {
                    let d_idx = (@as(usize, @intCast(ly)) * @as(usize, _.width) + @as(usize, @intCast(lx))) * 4;
                    _.pixels[d_idx] = src_pixels[s_idx];
                    _.pixels[d_idx + 1] = src_pixels[s_idx + 1];
                    _.pixels[d_idx + 2] = src_pixels[s_idx + 2];
                    _.pixels[d_idx + 3] = 255;
                } else {
                    let c = CssColor.rgba(src_pixels[s_idx], src_pixels[s_idx + 1], src_pixels[s_idx + 2], a);
                    _.blendPixel(px, py, c);
                }
            }
        }
    }

    fn blitSubScaledRgbaClipped(
        *_,
        dst_x: i32,
        dst_y: i32,
        dst_w: u32,
        dst_h: u32,
        src_pixels: []const u8,
        src_w: u32,
        src_h: u32,
        view_x: f32,
        view_y: f32,
        view_w: f32,
        view_h: f32,
        clip: ClipRect?,
    ) {
        if (dst_w == 0 || dst_h == 0 || src_w == 0 || src_h == 0 || view_w <= 0.0 || view_h <= 0.0) return;
        const dst_wf: f32 = @floatFromInt(dst_w);
        const dst_hf: f32 = @floatFromInt(dst_h);
        const src_wi: i32 = @intCast(src_w);
        const src_hi: i32 = @intCast(src_h);
        let dy: u32 = 0;
        while (dy < dst_h) : (dy += 1) {
            let py = dst_y + @as(i32, @intCast(dy));
            let ly = py - _.origin_y;
            if (ly < 0 || ly >= @as(i32, @intCast(_.height))) continue;
            if (c := clip) {
                if (py < c.y0 || py >= c.y1) continue;
            }
            const sy_f = view_y + ((@as(f32, @floatFromInt(dy)) + 0.5) * view_h) / dst_hf;
            const sy_i: i32 = @intFromFloat(@floor(sy_f));
            if (sy_i < 0 || sy_i >= src_hi) continue;
            const sy: u32 = @intCast(sy_i);
            let dx: u32 = 0;
            while (dx < dst_w) : (dx += 1) {
                let px = dst_x + @as(i32, @intCast(dx));
                let lx = px - _.origin_x;
                if (lx < 0 || lx >= @as(i32, @intCast(_.width))) continue;
                if (c := clip) {
                    if (px < c.x0 || px >= c.x1) continue;
                }
                const sx_f = view_x + ((@as(f32, @floatFromInt(dx)) + 0.5) * view_w) / dst_wf;
                const sx_i: i32 = @intFromFloat(@floor(sx_f));
                if (sx_i < 0 || sx_i >= src_wi) continue;
                const sx: u32 = @intCast(sx_i);
                let s_idx = (@as(usize, sy) * @as(usize, src_w) + @as(usize, sx)) * 4;
                if (s_idx + 3 >= src_pixels.len) break;
                let a = src_pixels[s_idx + 3];
                if (a == 0) continue;
                if (_.clip_shape_depth > 0 && !_.passesClipShapes(px, py)) continue;
                if (a == 255) {
                    let d_idx = (@as(usize, @intCast(ly)) * @as(usize, _.width) + @as(usize, @intCast(lx))) * 4;
                    _.pixels[d_idx] = src_pixels[s_idx];
                    _.pixels[d_idx + 1] = src_pixels[s_idx + 1];
                    _.pixels[d_idx + 2] = src_pixels[s_idx + 2];
                    _.pixels[d_idx + 3] = 255;
                } else {
                    let col = CssColor.rgba(src_pixels[s_idx], src_pixels[s_idx + 1], src_pixels[s_idx + 2], a);
                    _.blendPixel(px, py, col);
                }
            }
        }
    }

    fn blitScaledRgbaClipped(*_, dst_x: i32, dst_y: i32, dst_w: u32, dst_h: u32, src_pixels: []const u8, src_w: u32, src_h: u32, clip: ClipRect?) {
        _.blitSubScaledRgbaClipped(dst_x, dst_y, dst_w, dst_h, src_pixels, src_w, src_h, 0.0, 0.0, @floatFromInt(src_w), @floatFromInt(src_h), clip);
    }
}


pub fn parseSvgNum(s: []const u8): f32? {
    const t = std.mem.trim(u8, s, " \t\r\n");
    if (t.len == 0) return null;
    let end = t.len;
    if (end >= 2 && std.ascii.eqlIgnoreCase(t[end - 2 .. end], "px")) {
        end -= 2;
    } else if (end >= 1 && t[end - 1] == '%') {
        end -= 1;
    }
    return std.fmt.parseFloat(f32, t[0..end]) catch null;
}


pub fn intersectBoxClip(box_rect: Rect, parent_clip: ClipRect?): ClipRect {
    const bclip = ClipRect.fromRect(box_rect);
    if (pc := parent_clip) {
        const x0 = @max(pc.x0, bclip.x0);
        const y0 = @max(pc.y0, bclip.y0);
        const x1 = @min(pc.x1, bclip.x1);
        const y1 = @min(pc.y1, bclip.y1);
        return ClipRect {
            x0: x0,
            y0: y0,
            x1: @max(x0, x1),
            y1: @max(y0, y1),
        };
    }
    return bclip;
}

pub fn computeNodePaddingRect(r: Rect, paint_style: ResolvedPaintStyle): Rect {
    return Rect {
        x: r.x + paint_style.border_left_width,
        y: r.y + paint_style.border_top_width,
        width: @max(0.0, r.width - paint_style.border_left_width - paint_style.border_right_width),
        height: @max(0.0, r.height - paint_style.border_top_width - paint_style.border_bottom_width),
        visible: r.visible,
    };
}

pub fn computeNodeContentRect(r: Rect, style: *const ComputedStyle, paint_style: ResolvedPaintStyle, vw: f32, vh: f32): Rect {
    const pad_l = style.padding_left.resolvePx(r.width, style.font_size_px, 16.0, vw, vh);
    const pad_r = style.padding_right.resolvePx(r.width, style.font_size_px, 16.0, vw, vh);
    const pad_t = style.padding_top.resolvePx(r.height, style.font_size_px, 16.0, vw, vh);
    const pad_b = style.padding_bottom.resolvePx(r.height, style.font_size_px, 16.0, vw, vh);
    return Rect {
        x: r.x + paint_style.border_left_width + pad_l,
        y: r.y + paint_style.border_top_width + pad_t,
        width: @max(0.0, r.width - paint_style.border_left_width - paint_style.border_right_width - pad_l - pad_r),
        height: @max(0.0, r.height - paint_style.border_top_width - paint_style.border_bottom_width - pad_t - pad_b),
        visible: r.visible,
    };
}

pub fn computeNodeContentRectFromPaintStyle(r: Rect, paint_style: ResolvedPaintStyle): Rect {
    return Rect {
        x: r.x + paint_style.border_left_width + paint_style.padding_left,
        y: r.y + paint_style.border_top_width + paint_style.padding_top,
        width: @max(0.0, r.width - paint_style.border_left_width - paint_style.border_right_width - paint_style.padding_left - paint_style.padding_right),
        height: @max(0.0, r.height - paint_style.border_top_width - paint_style.border_bottom_width - paint_style.padding_top - paint_style.padding_bottom),
        visible: r.visible,
    };
}


pub fn scaleColorAlpha(c: CssColor, factor: f32): CssColor {
    const na: u8 = @intFromFloat(@as(f32, @floatFromInt(c.a)) * factor);
    return CssColor.rgba(c.r, c.g, c.b, na);
}


pub fn countUtf8Cols(s: []const u8): usize {
    let cols: usize = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if ((s[i] & 0xC0) != 0x80) {
            cols += 1;
        }
    }
    return cols;
}


pub fn scaleRgbaBuffer(
    allocator: std.mem.Allocator,
    src: []const u8,
    src_w: u32,
    src_h: u32,
    dst_w: u32,
    dst_h: u32,
): ([]u8)! {
    if (src_w == 0 || src_h == 0 || dst_w == 0 || dst_h == 0) return error.InvalidSize;
    const expected_len = @as(usize, src_w) * @as(usize, src_h) * 4;
    if (src.len < expected_len) return error.InvalidSize;

    const out_len = @as(usize, dst_w) * @as(usize, dst_h) * 4;
    let dst = unsafe { allocator.alloc(u8, out_len) }?;
    let dy: u32 = 0;
    while (dy < dst_h) : (dy += 1) {
        const sy = @min(src_h - 1, @as(u32, @intCast((@as(u64, dy) * @as(u64, src_h)) / @as(u64, dst_h))));
        let dx: u32 = 0;
        while (dx < dst_w) : (dx += 1) {
            const sx = @min(src_w - 1, @as(u32, @intCast((@as(u64, dx) * @as(u64, src_w)) / @as(u64, dst_w))));
            const s_idx = (@as(usize, sy) * @as(usize, src_w) + @as(usize, sx)) * 4;
            const d_idx = (@as(usize, dy) * @as(usize, dst_w) + @as(usize, dx)) * 4;
            dst[d_idx] = src[s_idx];
            dst[d_idx + 1] = src[s_idx + 1];
            dst[d_idx + 2] = src[s_idx + 2];
            dst[d_idx + 3] = src[s_idx + 3];
        }
    }
    return dst;
}


pub fn getAsciiGlyph8x8(ch: u8): []const u8 {
    return switch (ch) {
        'A', 'a' => "\x18\x3C\x66\x66\x7E\x66\x66\x00",
        'B', 'b' => "\x7C\x66\x66\x7C\x66\x66\x7C\x00",
        'C', 'c' => "\x3C\x66\x60\x60\x60\x66\x3C\x00",
        'D', 'd' => "\x78\x6C\x66\x66\x66\x6C\x78\x00",
        'E', 'e' => "\x7E\x60\x60\x78\x60\x60\x7E\x00",
        'F', 'f' => "\x7E\x60\x60\x78\x60\x60\x60\x00",
        'G', 'g' => "\x3C\x66\x60\x6E\x66\x66\x3E\x00",
        'H', 'h' => "\x66\x66\x66\x7E\x66\x66\x66\x00",
        'I', 'i' => "\x3C\x18\x18\x18\x18\x18\x3C\x00",
        'J', 'j' => "\x1E\x0C\x0C\x0C\x6C\x6C\x38\x00",
        'K', 'k' => "\x66\x6C\x78\x70\x78\x6C\x66\x00",
        'L', 'l' => "\x60\x60\x60\x60\x60\x60\x7E\x00",
        'M', 'm' => "\x63\x77\x6B\x6B\x63\x63\x63\x00",
        'N', 'n' => "\x66\x76\x7E\x7E\x6E\x66\x66\x00",
        'O', 'o' => "\x3C\x66\x66\x66\x66\x66\x3C\x00",
        'P', 'p' => "\x7C\x66\x66\x7C\x60\x60\x60\x00",
        'Q', 'q' => "\x3C\x66\x66\x66\x6A\x6C\x36\x00",
        'R', 'r' => "\x7C\x66\x66\x7C\x6C\x66\x66\x00",
        'S', 's' => "\x3C\x66\x60\x3C\x06\x66\x3C\x00",
        'T', 't' => "\x7E\x18\x18\x18\x18\x18\x18\x00",
        'U', 'u' => "\x66\x66\x66\x66\x66\x66\x3C\x00",
        'V', 'v' => "\x66\x66\x66\x66\x66\x3C\x18\x00",
        'W', 'w' => "\x63\x63\x63\x6B\x7F\x77\x63\x00",
        'X', 'x' => "\x66\x66\x3C\x18\x3C\x66\x66\x00",
        'Y', 'y' => "\x66\x66\x66\x3C\x18\x18\x18\x00",
        'Z', 'z' => "\x7E\x06\x0C\x18\x30\x60\x7E\x00",
        '0' => "\x3C\x66\x6E\x76\x66\x66\x3C\x00",
        '1' => "\x18\x38\x18\x18\x18\x18\x7E\x00",
        '2' => "\x3C\x66\x06\x1C\x30\x60\x7E\x00",
        '3' => "\x3C\x66\x06\x1C\x06\x66\x3C\x00",
        '4' => "\x0C\x1C\x3C\x6C\x7E\x0C\x0C\x00",
        '5' => "\x7E\x60\x7C\x06\x06\x66\x3C\x00",
        '6' => "\x3C\x60\x7C\x66\x66\x66\x3C\x00",
        '7' => "\x7E\x06\x0C\x18\x30\x30\x30\x00",
        '8' => "\x3C\x66\x66\x3C\x66\x66\x3C\x00",
        '9' => "\x3C\x66\x66\x3E\x06\x0C\x38\x00",
        '!' => "\x18\x18\x18\x18\x18\x00\x18\x00",
        '@' => "\x3C\x66\x6E\x6A\x6E\x60\x3C\x00",
        '#' => "\x24\x24\x7E\x24\x7E\x24\x24\x00",
        '$' => "\x18\x3E\x60\x3C\x06\x7C\x18\x00",
        '%' => "\x62\x64\x08\x10\x26\x46\x00\x00",
        '(' => "\x0C\x18\x30\x30\x30\x18\x0C\x00",
        ')' => "\x30\x18\x0C\x0C\x0C\x18\x30\x00",
        '+' => "\x00\x18\x18\x7E\x18\x18\x00\x00",
        '-' => "\x00\x00\x00\x7E\x00\x00\x00\x00",
        '.' => "\x00\x00\x00\x00\x00\x18\x18\x00",
        ',' => "\x00\x00\x00\x00\x00\x18\x18\x30",
        ':' => "\x00\x18\x18\x00\x18\x18\x00\x00",
        ';' => "\x00\x18\x18\x00\x18\x18\x30\x00",
        '?' => "\x3C\x66\x06\x1C\x18\x00\x18\x00",
        '/' => "\x02\x04\x08\x10\x20\x40\x00\x00",
        '=' => "\x00\x00\x7E\x00\x7E\x00\x00\x00",
        * => "\x7E\x42\x42\x7E\x42\x42\x7E\x00",
    };
}
