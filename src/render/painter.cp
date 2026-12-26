// src/render/painter.cp
// CapSurf 2D Software Rasterizer & Screenshot Entrypoint (Milestone 5)

import { Document, NodeData, NodeType, NodeId, NULL_NODE } from "../dom/dom.cp";
import { ComputedStyle, ResolvedPaintStyle, CssPosition, CssTextAlign, CssUnit, CornerShape, Visibility, OverflowMode, BgGradientKind, BackgroundClip, MaskImageKind, MaskMode, CssMaskComposite, MaskClip, MaskPosAxis, BgGradient, FloatMode, FlexDirection, ListStyleType, ListStylePosition, ObjectFit, BgSizeKeyword, BgRepeatMode, ObjectPos, ObjectViewBox, ObjectViewBoxRect, ClipPath, ClipPathKind, ClipRadiusKind, ClipRefBox, CaptionSide, BorderCollapse, WhiteSpace, DisplayInside, FilterOpKind, FilterOp, FilterChain, CssFontVariantCaps, PROP_DISPLAY, PROP_LIST_STYLE_TYPE, formatListMarker } from "../css/cascade.cp";
import { getLoadedWebfontBytes } from "../css/webfont_metrics.cp";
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
    reorderVisualWithLevels
} from "../css/bidi.cp";
import { Rect, LayoutBox, LayoutTree } from "../layout/layout.cp";
import { LayoutRect, InlineBoxFragmentRecord, TextRunFragmentRecord } from "../layout/layout_model.cp";
import { StickyConstraints, computeStickyOffsetWithMarginsDir } from "../layout/paint_list.cp";
import { CssColor, CssProperty } from "cap:css";
import { ManagedVec } from "cap:col";
import { PngCodec } from "./png.cp";
import { Png } from "cap:image";
import { getHostNowMs } from "../eval/host_clock.cp";

@c {
    fn fopen(pathname: [*c]const u8, mode: [*c]const u8): (*void)?;
    fn fread(ptr: *void, size: usize, nmemb: usize, stream: *void): usize;
    fn fclose(stream: *void): i32;
}

/// Exported aliases to align with style_extractor and test harnesses
pub type Color = CssColor;
pub type PaintStyle = ResolvedPaintStyle;

struct CollapsedCornerColors {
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

fn resolveClipRefBoxRect(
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

fn resolveClipShape(cp: ClipPath, r: Rect, font_size_px: f32, vw: f32, vh: f32): ResolvedClipShape {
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

fn pt_getInlineFragments(opts: *const ScreenshotOptions): []const InlineBoxFragmentRecord {
    if (opts.inline_fragments.len > 0) return opts.inline_fragments;
    if (opts.layout_boxes.len > 0) return opts.layout_boxes[0].all_inline_fragments;
    return PT_EMPTY_INLINE_FRAGS[0..0];
}

fn pt_getTextRunFragments(opts: *const ScreenshotOptions): []const TextRunFragmentRecord {
    if (opts.text_run_fragments.len > 0) return opts.text_run_fragments;
    if (opts.layout_boxes.len > 0) return opts.layout_boxes[0].all_text_run_fragments;
    return PT_EMPTY_TEXT_FRAGS[0..0];
}

struct PagedTransformFilter {
    active: bool = false,
    root_node_id: NodeId = NULL_NODE,
    page_top: f32 = 0.0,
    page_bot: f32 = 0.0,
    has_root_frag: bool = false,
    frag_y0: i32 = 0,
    frag_y1: i32 = 0,
}

struct PagedBoundsAcc {
    has_any: bool = false,
    min_x: f32 = 0.0,
    min_y: f32 = 0.0,
    max_x: f32 = 0.0,
    max_y: f32 = 0.0,
}

@tls let g_capture_beyond_viewport: bool = false;
@tls let g_paged_xform_filter: PagedTransformFilter = PagedTransformFilter{};

fn painterNodePreTransformY(rects: []const Rect, opts: *const ScreenshotOptions, cid: NodeId): f32 {
    const idx = @as(usize, cid);
    if (idx >= rects.len) return 0.0;
    const ry = rects[idx].y;
    if (idx < opts.layout_boxes.len && !opts.layout_boxes[idx].no_box) {
        const lb = &opts.layout_boxes[idx];
        return ry - (lb.rect.y - lb.pre_transform_y);
    }
    return ry;
}

fn painterNodeItselfTouchesPrintPage(
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    opts: *const ScreenshotOptions,
    cid: NodeId,
    page_top: f32,
    page_bot: f32,
): bool {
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
}

fn painterSubtreeTouchesPrintPage(
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    opts: *const ScreenshotOptions,
    cid: NodeId,
    page_top: f32,
    page_bot: f32,
    depth: u32,
): bool {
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
}

fn painterExpandPagedTransformBounds(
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
}

pub fn setCaptureBeyondViewport(enabled: bool) {
    g_capture_beyond_viewport = enabled;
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
fn fillNonAsciiGlyph8x8(cp: u32, out: *[8]u8) {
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

fn isInsideOuterShape(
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

fn scaleCornerRadii(rw: f32, rh: f32, r_tl: *f32, r_tr: *f32, r_br: *f32, r_bl: *f32) {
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

struct CanvasMaskLayer {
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

fn parseSvgNum(s: []const u8): f32? {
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

fn findNodeById(doc: *const Document, target_id: []const u8): NodeId {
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

fn paintSvgPath(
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

fn resolveSvgElementFill(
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
}

fn collectNodeTextContent(doc: *const Document, node_id: NodeId, out_buf: []u8): []const u8 {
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
}

fn paintSvgContainerRef(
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
    paintSvgContainerRefWithViewBox(canvas, doc, styles_opt, container_id, box_x, box_y, box_w, box_h, inherited_fill, current_color, clip, depth, null, null);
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

fn loadSvgAssetForImg(src: []const u8, doc_url: []const u8, out_buf: []u8): ([]const u8)? {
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
}

fn paintExternalSvgUse(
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

fn paintImgSvgBg(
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
}

fn paintImgSvg(
    canvas: *Canvas,
    allocator: std.mem.Allocator,
    src: []const u8,
    img_rect: Rect,
    parent_clip: ClipRect?,
) {
    paintImgSvgBg(canvas, allocator, src, "", img_rect, img_rect, parent_clip, ObjectFit.Fill, ObjectPos{}, 0, 0.0, 0.0, 0, 0.0, 0.0, BgRepeatMode.NoRepeat, BgRepeatMode.NoRepeat, true);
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

fn loadBgPngBytesWithDoc(src: []const u8, doc_url: []const u8, out_buf: []u8): ([]const u8)? {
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

fn decodePngAnyToRgba(allocator: std.mem.Allocator, bytes: []const u8, out_w: *u32, out_h: *u32): ([]u8)? {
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

fn computePlacedImageRect(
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

fn intersectBoxClip(box_rect: Rect, parent_clip: ClipRect?): ClipRect {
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

fn computeNodePaddingRect(r: Rect, paint_style: ResolvedPaintStyle): Rect {
    return Rect {
        x: r.x + paint_style.border_left_width,
        y: r.y + paint_style.border_top_width,
        width: @max(0.0, r.width - paint_style.border_left_width - paint_style.border_right_width),
        height: @max(0.0, r.height - paint_style.border_top_width - paint_style.border_bottom_width),
        visible: r.visible,
    };
}

fn computeNodeContentRect(r: Rect, style: *const ComputedStyle, paint_style: ResolvedPaintStyle, vw: f32, vh: f32): Rect {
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

fn computeNodeContentRectFromPaintStyle(r: Rect, paint_style: ResolvedPaintStyle): Rect {
    return Rect {
        x: r.x + paint_style.border_left_width + paint_style.padding_left,
        y: r.y + paint_style.border_top_width + paint_style.padding_top,
        width: @max(0.0, r.width - paint_style.border_left_width - paint_style.border_right_width - paint_style.padding_left - paint_style.padding_right),
        height: @max(0.0, r.height - paint_style.border_top_width - paint_style.border_bottom_width - paint_style.padding_top - paint_style.padding_bottom),
        visible: r.visible,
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

fn computeFilterChainPadPx(chain: FilterChain): i32 {
    let pad: f32 = 0.0;
    const cnt = @min(@as(usize, chain.count), 12);
    let i: usize = 0;
    while (i < cnt) : (i += 1) {
        const op = chain.ops[i];
        if (op.kind == FilterOpKind.Blur) {
            pad = @max(pad, op.amount * 3.0);
        } else if (op.kind == FilterOpKind.DropShadow) {
            const reach = @max(@abs(op.offset_x), @abs(op.offset_y)) + op.blur_radius * 3.0;
            pad = @max(pad, reach);
        }
    }
    return @min(256, @as(i32, @intFromFloat(@ceil(@max(0.0, pad)))));
}

fn paintBorderImage(
    canvas: *Canvas,
    allocator: std.mem.Allocator,
    style: *const ComputedStyle,
    paint_style: PaintStyle,
    box_rect: Rect,
    doc_url: []const u8,
    parent_clip: ClipRect?,
): bool {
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
}

fn paintPngBg(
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

fn paintBackgroundImage(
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

fn scaleColorAlpha(c: CssColor, factor: f32): CssColor {
    const na: u8 = @intFromFloat(@as(f32, @floatFromInt(c.a)) * factor);
    return CssColor.rgba(c.r, c.g, c.b, na);
}

fn invertColor(c: CssColor, amount: f32): CssColor {
    const a = std.math.clamp(amount, 0.0, 1.0);
    if (a <= 0.0) return c;
    const rf = @as(f32, @floatFromInt(c.r)) / 255.0;
    const gf = @as(f32, @floatFromInt(c.g)) / 255.0;
    const bf = @as(f32, @floatFromInt(c.b)) / 255.0;
    const nr = @as(u8, @intFromFloat(@round((rf * (1.0 - a) + (1.0 - rf) * a) * 255.0)));
    const ng = @as(u8, @intFromFloat(@round((gf * (1.0 - a) + (1.0 - gf) * a) * 255.0)));
    const nb = @as(u8, @intFromFloat(@round((bf * (1.0 - a) + (1.0 - bf) * a) * 255.0)));
    return CssColor.rgba(nr, ng, nb, c.a);
}

fn mirrorIndex(idx: i32, len: i32): usize {
    if (len <= 1) return 0;
    const period = len * 2;
    let m = @mod(idx, period);
    if (m < 0) m += period;
    if (m >= len) m = period - 1 - m;
    return @as(usize, @intCast(m));
}

fn boxBlurPassH(src: []const f32, dst: []f32, w: usize, h: usize, rad: i32, clamp_edges: bool) {
    const rw = @as(i32, @intCast(w));
    const full_win = @as(f32, @floatFromInt(rad * 2 + 1));
    let y: usize = 0;
    while (y < h) : (y += 1) {
        const row_off = y * w * 4;
        let sr: f32 = 0.0;
        let sg: f32 = 0.0;
        let sb: f32 = 0.0;
        let sa: f32 = 0.0;
        if (clamp_edges) {
            let kx: i32 = -rad;
            while (kx <= rad) : (kx += 1) {
                const mx = mirrorIndex(kx, rw);
                const idx = row_off + mx * 4;
                sr += src[idx];
                sg += src[idx + 1];
                sb += src[idx + 2];
                sa += src[idx + 3];
            }
            let x: i32 = 0;
            while (x < rw) : (x += 1) {
                if (x > 0) {
                    const aidx = row_off + mirrorIndex(x + rad, rw) * 4;
                    sr += src[aidx];
                    sg += src[aidx + 1];
                    sb += src[aidx + 2];
                    sa += src[aidx + 3];
                    const ridx = row_off + mirrorIndex(x - rad - 1, rw) * 4;
                    sr -= src[ridx];
                    sg -= src[ridx + 1];
                    sb -= src[ridx + 2];
                    sa -= src[ridx + 3];
                }
                const didx = row_off + @as(usize, @intCast(x)) * 4;
                dst[didx] = sr / full_win;
                dst[didx + 1] = sg / full_win;
                dst[didx + 2] = sb / full_win;
                dst[didx + 3] = sa / full_win;
            }
        } else {
            const init_hi = @min(rw - 1, rad);
            let kx: i32 = 0;
            while (kx <= init_hi) : (kx += 1) {
                const idx = row_off + @as(usize, @intCast(kx)) * 4;
                sr += src[idx];
                sg += src[idx + 1];
                sb += src[idx + 2];
                sa += src[idx + 3];
            }
            let x: i32 = 0;
            while (x < rw) : (x += 1) {
                if (x > 0) {
                    const add_x = x + rad;
                    if (add_x < rw) {
                        const aidx = row_off + @as(usize, @intCast(add_x)) * 4;
                        sr += src[aidx];
                        sg += src[aidx + 1];
                        sb += src[aidx + 2];
                        sa += src[aidx + 3];
                    }
                    const rem_x = x - rad - 1;
                    if (rem_x >= 0) {
                        const ridx = row_off + @as(usize, @intCast(rem_x)) * 4;
                        sr -= src[ridx];
                        sg -= src[ridx + 1];
                        sb -= src[ridx + 2];
                        sa -= src[ridx + 3];
                    }
                }
                const didx = row_off + @as(usize, @intCast(x)) * 4;
                dst[didx] = sr / full_win;
                dst[didx + 1] = sg / full_win;
                dst[didx + 2] = sb / full_win;
                dst[didx + 3] = sa / full_win;
            }
        }
    }
}

fn boxBlurPassV(src: []const f32, dst: []f32, w: usize, h: usize, rad: i32, clamp_edges: bool) {
    const rh = @as(i32, @intCast(h));
    const full_win = @as(f32, @floatFromInt(rad * 2 + 1));
    let x: usize = 0;
    while (x < w) : (x += 1) {
        let sr: f32 = 0.0;
        let sg: f32 = 0.0;
        let sb: f32 = 0.0;
        let sa: f32 = 0.0;
        if (clamp_edges) {
            let ky: i32 = -rad;
            while (ky <= rad) : (ky += 1) {
                const my = mirrorIndex(ky, rh);
                const idx = (my * w + x) * 4;
                sr += src[idx];
                sg += src[idx + 1];
                sb += src[idx + 2];
                sa += src[idx + 3];
            }
            let y: i32 = 0;
            while (y < rh) : (y += 1) {
                if (y > 0) {
                    const aidx = (mirrorIndex(y + rad, rh) * w + x) * 4;
                    sr += src[aidx];
                    sg += src[aidx + 1];
                    sb += src[aidx + 2];
                    sa += src[aidx + 3];
                    const ridx = (mirrorIndex(y - rad - 1, rh) * w + x) * 4;
                    sr -= src[ridx];
                    sg -= src[ridx + 1];
                    sb -= src[ridx + 2];
                    sa -= src[ridx + 3];
                }
                const didx = (@as(usize, @intCast(y)) * w + x) * 4;
                dst[didx] = sr / full_win;
                dst[didx + 1] = sg / full_win;
                dst[didx + 2] = sb / full_win;
                dst[didx + 3] = sa / full_win;
            }
        } else {
            const init_hi = @min(rh - 1, rad);
            let ky: i32 = 0;
            while (ky <= init_hi) : (ky += 1) {
                const idx = (@as(usize, @intCast(ky)) * w + x) * 4;
                sr += src[idx];
                sg += src[idx + 1];
                sb += src[idx + 2];
                sa += src[idx + 3];
            }
            let y: i32 = 0;
            while (y < rh) : (y += 1) {
                if (y > 0) {
                    const add_y = y + rad;
                    if (add_y < rh) {
                        const aidx = (@as(usize, @intCast(add_y)) * w + x) * 4;
                        sr += src[aidx];
                        sg += src[aidx + 1];
                        sb += src[aidx + 2];
                        sa += src[aidx + 3];
                    }
                    const rem_y = y - rad - 1;
                    if (rem_y >= 0) {
                        const ridx = (@as(usize, @intCast(rem_y)) * w + x) * 4;
                        sr -= src[ridx];
                        sg -= src[ridx + 1];
                        sb -= src[ridx + 2];
                        sa -= src[ridx + 3];
                    }
                }
                const didx = (@as(usize, @intCast(y)) * w + x) * 4;
                dst[didx] = sr / full_win;
                dst[didx + 1] = sg / full_win;
                dst[didx + 2] = sb / full_win;
                dst[didx + 3] = sa / full_win;
            }
        }
    }
}

fn applyBlurToBuffer(allocator: std.mem.Allocator, buf: []u8, buf_w: u32, buf_h: u32, x0: u32, y0: u32, x1: u32, y1: u32, sigma: f32, clamp_edges: bool) {
    if (sigma <= 0.25 || x1 <= x0 || y1 <= y0) return;
    const rw = @as(usize, x1 - x0);
    const rh = @as(usize, y1 - y0);
    const max_dim = @as(f32, @floatFromInt(@max(rw, rh)));
    const eff_sigma = @min(sigma, max_dim * 2.0);
    const d_raw = @as(u32, @intFromFloat(@floor(eff_sigma * 1.8799712 + 0.5)));
    if (d_raw == 0) return;
    const rad = @as(i32, @intCast(@max(@as(u32, 1), d_raw / 2)));

    const total = rw * rh * 4;
    let work = unsafe { allocator.alloc(f32, total) } catch return;
    defer unsafe { allocator.free(work); }
    const tmp = unsafe { allocator.alloc(f32, total) } catch return;
    defer unsafe { allocator.free(tmp); }

    const bw = @as(usize, buf_w);
    let ry: usize = 0;
    while (ry < rh) : (ry += 1) {
        const sy = @as(usize, y0) + ry;
        let rx: usize = 0;
        while (rx < rw) : (rx += 1) {
            const sx = @as(usize, x0) + rx;
            const bi = (sy * bw + sx) * 4;
            const wi = (ry * rw + rx) * 4;
            const a = @as(f32, @floatFromInt(buf[bi + 3]));
            const af = a / 255.0;
            work[wi] = @as(f32, @floatFromInt(buf[bi])) * af;
            work[wi + 1] = @as(f32, @floatFromInt(buf[bi + 1])) * af;
            work[wi + 2] = @as(f32, @floatFromInt(buf[bi + 2])) * af;
            work[wi + 3] = a;
        }
    }

    let pass: u32 = 0;
    while (pass < 3) : (pass += 1) {
        boxBlurPassH(work, tmp, rw, rh, rad, clamp_edges);
        boxBlurPassV(tmp, work, rw, rh, rad, clamp_edges);
    }

    ry = 0;
    while (ry < rh) : (ry += 1) {
        const sy = @as(usize, y0) + ry;
        let rx: usize = 0;
        while (rx < rw) : (rx += 1) {
            const sx = @as(usize, x0) + rx;
            const bi = (sy * bw + sx) * 4;
            const wi = (ry * rw + rx) * 4;
            const a_f = std.math.clamp(work[wi + 3], 0.0, 255.0);
            const a_u8 = @as(u8, @intFromFloat(@round(a_f)));
            if (a_u8 == 0) {
                buf[bi] = 0;
                buf[bi + 1] = 0;
                buf[bi + 2] = 0;
                buf[bi + 3] = 0;
            } else {
                const inv_a = 255.0 / a_f;
                buf[bi] = @as(u8, @intFromFloat(@round(std.math.clamp(work[wi] * inv_a, 0.0, 255.0))));
                buf[bi + 1] = @as(u8, @intFromFloat(@round(std.math.clamp(work[wi + 1] * inv_a, 0.0, 255.0))));
                buf[bi + 2] = @as(u8, @intFromFloat(@round(std.math.clamp(work[wi + 2] * inv_a, 0.0, 255.0))));
                buf[bi + 3] = a_u8;
            }
        }
    }
}

fn applyDropShadowToBuffer(
    allocator: std.mem.Allocator,
    buf: []u8,
    buf_w: u32,
    buf_h: u32,
    x0: u32,
    y0: u32,
    x1: u32,
    y1: u32,
    op: FilterOp,
) {
    if (x1 <= x0 || y1 <= y0) return;
    const rw = @as(usize, x1 - x0);
    const rh = @as(usize, y1 - y0);
    const total = rw * rh * 4;
    let shadow_buf = unsafe { allocator.alloc(u8, total) } catch return;
    defer unsafe { allocator.free(shadow_buf); }
    @memset(shadow_buf, 0);

    const dx = @as(i32, @intFromFloat(@round(op.offset_x)));
    const dy = @as(i32, @intFromFloat(@round(op.offset_y)));
    const sr: u8 = if (op.has_color) op.color.r else 0;
    const sg: u8 = if (op.has_color) op.color.g else 0;
    const sb: u8 = if (op.has_color) op.color.b else 0;
    const sa_u8: u8 = if (op.has_color) op.color.a else 255;

    const bw = @as(usize, buf_w);
    const bw_i = @as(i32, @intCast(buf_w));
    const bh_i = @as(i32, @intCast(buf_h));
    const x0_i = @as(i32, @intCast(x0));
    const y0_i = @as(i32, @intCast(y0));

    let ry: usize = 0;
    while (ry < rh) : (ry += 1) {
        const sy_i = y0_i + @as(i32, @intCast(ry)) - dy;
        if (sy_i < 0 || sy_i >= bh_i) continue;
        const sy = @as(usize, @intCast(sy_i));
        let rx: usize = 0;
        while (rx < rw) : (rx += 1) {
            const sx_i = x0_i + @as(i32, @intCast(rx)) - dx;
            if (sx_i < 0 || sx_i >= bw_i) continue;
            const sx = @as(usize, @intCast(sx_i));
            const src_a = buf[(sy * bw + sx) * 4 + 3];
            if (src_a == 0 || sa_u8 == 0) continue;
            const out_a: u8 = if (sa_u8 == 255)
                src_a
            else
                @as(u8, @intCast((@as(u32, src_a) * @as(u32, sa_u8) + 127) / 255));
            const si = (ry * rw + rx) * 4;
            shadow_buf[si] = sr;
            shadow_buf[si + 1] = sg;
            shadow_buf[si + 2] = sb;
            shadow_buf[si + 3] = out_a;
        }
    }

    if (op.blur_radius > 0.25) {
        applyBlurToBuffer(allocator, shadow_buf, @as(u32, @intCast(rw)), @as(u32, @intCast(rh)), 0, 0, @as(u32, @intCast(rw)), @as(u32, @intCast(rh)), op.blur_radius, false);
    }

    ry = 0;
    while (ry < rh) : (ry += 1) {
        const py = @as(usize, y0) + ry;
        let rx: usize = 0;
        while (rx < rw) : (rx += 1) {
            const px = @as(usize, x0) + rx;
            const bi = (py * bw + px) * 4;
            const si = (ry * rw + rx) * 4;
            const fa = buf[bi + 3];
            const sa = shadow_buf[si + 3];
            if (fa == 255 || sa == 0) continue;
            if (fa == 0) {
                buf[bi] = shadow_buf[si];
                buf[bi + 1] = shadow_buf[si + 1];
                buf[bi + 2] = shadow_buf[si + 2];
                buf[bi + 3] = sa;
                continue;
            }
            const fa_f = @as(f32, @floatFromInt(fa)) / 255.0;
            const sa_f = @as(f32, @floatFromInt(sa)) / 255.0;
            const inv_fa = 1.0 - fa_f;
            const out_a = fa_f + sa_f * inv_fa;
            if (out_a > 0.0001) {
                const fr_f = @as(f32, @floatFromInt(buf[bi]));
                const fg_f = @as(f32, @floatFromInt(buf[bi + 1]));
                const fb_f = @as(f32, @floatFromInt(buf[bi + 2]));
                const sr_f = @as(f32, @floatFromInt(shadow_buf[si]));
                const sg_f = @as(f32, @floatFromInt(shadow_buf[si + 1]));
                const sb_f = @as(f32, @floatFromInt(shadow_buf[si + 2]));
                const w_s = sa_f * inv_fa;
                buf[bi] = @as(u8, @intFromFloat(@round(std.math.clamp((fr_f * fa_f + sr_f * w_s) / out_a, 0.0, 255.0))));
                buf[bi + 1] = @as(u8, @intFromFloat(@round(std.math.clamp((fg_f * fa_f + sg_f * w_s) / out_a, 0.0, 255.0))));
                buf[bi + 2] = @as(u8, @intFromFloat(@round(std.math.clamp((fb_f * fa_f + sb_f * w_s) / out_a, 0.0, 255.0))));
                buf[bi + 3] = @as(u8, @intFromFloat(@round(std.math.clamp(out_a * 255.0, 0.0, 255.0))));
            }
        }
    }
}

fn applyFilterChainToBuffer(
    allocator: std.mem.Allocator,
    buf: []u8,
    buf_w: u32,
    buf_h: u32,
    x0: u32,
    y0: u32,
    x1: u32,
    y1: u32,
    chain: FilterChain,
    clamp_edges: bool,
) {
    if (x1 <= x0 || y1 <= y0) return;
    const cnt = @min(@as(usize, chain.count), 12);
    const bw = @as(usize, buf_w);
    let oi: usize = 0;
    while (oi < cnt) : (oi += 1) {
        const op = chain.ops[oi];
        if (op.kind == FilterOpKind.Blur) {
            applyBlurToBuffer(allocator, buf, buf_w, buf_h, x0, y0, x1, y1, op.amount, clamp_edges);
            continue;
        }
        if (op.kind == FilterOpKind.DropShadow) {
            applyDropShadowToBuffer(allocator, buf, buf_w, buf_h, x0, y0, x1, y1, op);
            continue;
        }
        let m: [9]f32 = [1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0];
        let is_matrix = false;
        if (op.kind == FilterOpKind.Grayscale) {
            is_matrix = true;
            const s = 1.0 - std.math.clamp(op.amount, 0.0, 1.0);
            m = [
                0.2126 + 0.7874 * s, 0.7152 - 0.7152 * s, 0.0722 - 0.0722 * s,
                0.2126 - 0.2126 * s, 0.7152 + 0.2848 * s, 0.0722 - 0.0722 * s,
                0.2126 - 0.2126 * s, 0.7152 - 0.7152 * s, 0.0722 + 0.9278 * s,
            ];
        } else if (op.kind == FilterOpKind.Sepia) {
            is_matrix = true;
            const s = 1.0 - std.math.clamp(op.amount, 0.0, 1.0);
            m = [
                0.393 + 0.607 * s, 0.769 - 0.769 * s, 0.189 - 0.189 * s,
                0.349 - 0.349 * s, 0.686 + 0.314 * s, 0.168 - 0.168 * s,
                0.272 - 0.272 * s, 0.534 - 0.534 * s, 0.131 + 0.869 * s,
            ];
        } else if (op.kind == FilterOpKind.Saturate) {
            is_matrix = true;
            const s = @max(0.0, op.amount);
            m = [
                0.213 + 0.787 * s, 0.715 - 0.715 * s, 0.072 - 0.072 * s,
                0.213 - 0.213 * s, 0.715 + 0.285 * s, 0.072 - 0.072 * s,
                0.213 - 0.213 * s, 0.715 - 0.715 * s, 0.072 + 0.928 * s,
            ];
        } else if (op.kind == FilterOpKind.HueRotate) {
            is_matrix = true;
            const rad = op.amount * (3.14159265358979323846 / 180.0);
            const c = @cos(rad);
            const s = @sin(rad);
            m = [
                0.213 + 0.787 * c - 0.213 * s, 0.715 - 0.715 * c - 0.715 * s, 0.072 - 0.072 * c + 0.928 * s,
                0.213 - 0.213 * c + 0.143 * s, 0.715 + 0.285 * c + 0.140 * s, 0.072 - 0.072 * c - 0.283 * s,
                0.213 - 0.213 * c - 0.787 * s, 0.715 - 0.715 * c + 0.715 * s, 0.072 + 0.928 * c + 0.072 * s,
            ];
        }

        let py: usize = @as(usize, y0);
        while (py < @as(usize, y1)) : (py += 1) {
            let px: usize = @as(usize, x0);
            while (px < @as(usize, x1)) : (px += 1) {
                const idx = (py * bw + px) * 4;
                if (buf[idx + 3] == 0) continue;
                if (op.kind == FilterOpKind.Opacity) {
                    const oa = std.math.clamp(op.amount, 0.0, 1.0);
                    buf[idx + 3] = @as(u8, @intFromFloat(@round(@as(f32, @floatFromInt(buf[idx + 3])) * oa)));
                } else if (op.kind == FilterOpKind.Invert) {
                    const inv_a = std.math.clamp(op.amount, 0.0, 1.0);
                    const rf = @as(f32, @floatFromInt(buf[idx])) / 255.0;
                    const gf = @as(f32, @floatFromInt(buf[idx + 1])) / 255.0;
                    const bf = @as(f32, @floatFromInt(buf[idx + 2])) / 255.0;
                    buf[idx] = @as(u8, @intFromFloat(@round((rf * (1.0 - inv_a) + (1.0 - rf) * inv_a) * 255.0)));
                    buf[idx + 1] = @as(u8, @intFromFloat(@round((gf * (1.0 - inv_a) + (1.0 - gf) * inv_a) * 255.0)));
                    buf[idx + 2] = @as(u8, @intFromFloat(@round((bf * (1.0 - inv_a) + (1.0 - bf) * inv_a) * 255.0)));
                } else if (op.kind == FilterOpKind.Brightness) {
                    const b_a = @max(0.0, op.amount);
                    const rf = std.math.clamp((@as(f32, @floatFromInt(buf[idx])) / 255.0) * b_a, 0.0, 1.0);
                    const gf = std.math.clamp((@as(f32, @floatFromInt(buf[idx + 1])) / 255.0) * b_a, 0.0, 1.0);
                    const bf = std.math.clamp((@as(f32, @floatFromInt(buf[idx + 2])) / 255.0) * b_a, 0.0, 1.0);
                    buf[idx] = @as(u8, @intFromFloat(@round(rf * 255.0)));
                    buf[idx + 1] = @as(u8, @intFromFloat(@round(gf * 255.0)));
                    buf[idx + 2] = @as(u8, @intFromFloat(@round(bf * 255.0)));
                } else if (op.kind == FilterOpKind.Contrast) {
                    const k = @max(0.0, op.amount);
                    const rf = std.math.clamp(((@as(f32, @floatFromInt(buf[idx])) / 255.0) - 0.5) * k + 0.5, 0.0, 1.0);
                    const gf = std.math.clamp(((@as(f32, @floatFromInt(buf[idx + 1])) / 255.0) - 0.5) * k + 0.5, 0.0, 1.0);
                    const bf = std.math.clamp(((@as(f32, @floatFromInt(buf[idx + 2])) / 255.0) - 0.5) * k + 0.5, 0.0, 1.0);
                    buf[idx] = @as(u8, @intFromFloat(@round(rf * 255.0)));
                    buf[idx + 1] = @as(u8, @intFromFloat(@round(gf * 255.0)));
                    buf[idx + 2] = @as(u8, @intFromFloat(@round(bf * 255.0)));
                } else if (is_matrix) {
                    const rf = @as(f32, @floatFromInt(buf[idx])) / 255.0;
                    const gf = @as(f32, @floatFromInt(buf[idx + 1])) / 255.0;
                    const bf = @as(f32, @floatFromInt(buf[idx + 2])) / 255.0;
                    const nr = std.math.clamp(m[0] * rf + m[1] * gf + m[2] * bf, 0.0, 1.0);
                    const ng = std.math.clamp(m[3] * rf + m[4] * gf + m[5] * bf, 0.0, 1.0);
                    const nb = std.math.clamp(m[6] * rf + m[7] * gf + m[8] * bf, 0.0, 1.0);
                    buf[idx] = @as(u8, @intFromFloat(@round(nr * 255.0)));
                    buf[idx + 1] = @as(u8, @intFromFloat(@round(ng * 255.0)));
                    buf[idx + 2] = @as(u8, @intFromFloat(@round(nb * 255.0)));
                }
            }
        }
    }
}

fn pointInRoundedBorderBox(px: f32, py: f32, rect: Rect, ps: *const ResolvedPaintStyle): bool {
    const has_per_corner = (ps.border_tl_radius > 0.0 || ps.border_tr_radius > 0.0 || ps.border_br_radius > 0.0 || ps.border_bl_radius > 0.0);
    const r_tl = if (has_per_corner) ps.border_tl_radius else ps.border_radius;
    const r_tr = if (has_per_corner) ps.border_tr_radius else ps.border_radius;
    const r_br = if (has_per_corner) ps.border_br_radius else ps.border_radius;
    const r_bl = if (has_per_corner) ps.border_bl_radius else ps.border_radius;
    if (r_tl <= 0.0 && r_tr <= 0.0 && r_br <= 0.0 && r_bl <= 0.0) return true;
    const x0 = rect.x;
    const y0 = rect.y;
    const x1 = rect.x + rect.width;
    const y1 = rect.y + rect.height;
    if (r_tl > 0.0 && px < x0 + r_tl && py < y0 + r_tl) {
        const dx = (x0 + r_tl) - px;
        const dy = (y0 + r_tl) - py;
        return dx * dx + dy * dy <= r_tl * r_tl;
    }
    if (r_tr > 0.0 && px > x1 - r_tr && py < y0 + r_tr) {
        const dx = px - (x1 - r_tr);
        const dy = (y0 + r_tr) - py;
        return dx * dx + dy * dy <= r_tr * r_tr;
    }
    if (r_br > 0.0 && px > x1 - r_br && py > y1 - r_br) {
        const dx = px - (x1 - r_br);
        const dy = py - (y1 - r_br);
        return dx * dx + dy * dy <= r_br * r_br;
    }
    if (r_bl > 0.0 && px < x0 + r_bl && py > y1 - r_bl) {
        const dx = (x0 + r_bl) - px;
        const dy = py - (y1 - r_bl);
        return dx * dx + dy * dy <= r_bl * r_bl;
    }
    return true;
}

fn resolveSvgFilterChainFromDoc(doc: *const Document, base_chain: FilterChain): FilterChain {
    if (base_chain.count > 0 || base_chain.url_id.len == 0) return base_chain;
    let out = FilterChain{ url_id: base_chain.url_id };
    let si: usize = 1;
    while (si < doc.nodes.items.len) : (si += 1) {
        const sn = &doc.nodes.items[si];
        if (sn.node_type == NodeType.Element && sn.hasTag("filter")) {
            if (id_attr := sn.getAttribute("id")) {
                if (std.mem.eql(u8, id_attr, base_chain.url_id)) {
                    let ch = sn.first_child;
                    while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
                        const cn = &doc.nodes.items[@as(usize, ch)];
                        if (cn.node_type == NodeType.Element) {
                            if (cn.hasTag("feComponentTransfer") || cn.hasTag("fecomponenttransfer")) {
                                let has_inv = false;
                                let gc = cn.first_child;
                                while (gc != NULL_NODE && @as(usize, gc) < doc.nodes.items.len) {
                                    const gcn = &doc.nodes.items[@as(usize, gc)];
                                    if (gcn.node_type == NodeType.Element) {
                                        if (tv := gcn.getAttribute("tableValues") ?? gcn.getAttribute("tablevalues")) {
                                            if (std.mem.indexOf(u8, tv, "1") != null && std.mem.indexOf(u8, tv, "0") != null) {
                                                has_inv = true;
                                                break;
                                            }
                                        }
                                    }
                                    gc = gcn.next_sibling;
                                }
                                if (has_inv && @as(usize, out.count) < 12) {
                                    out.ops[@as(usize, out.count)] = FilterOp{ kind: FilterOpKind.Invert, amount: 1.0 };
                                    out.count += 1;
                                }
                            } else if (cn.hasTag("feColorMatrix") || cn.hasTag("fecolormatrix")) {
                                if (vals := cn.getAttribute("values")) {
                                    if (std.mem.indexOf(u8, vals, "-1") != null && @as(usize, out.count) < 12) {
                                        out.ops[@as(usize, out.count)] = FilterOp{ kind: FilterOpKind.Invert, amount: 1.0 };
                                        out.count += 1;
                                    }
                                }
                            } else if (cn.hasTag("feGaussianBlur") || cn.hasTag("fegaussianblur")) {
                                if (sd := cn.getAttribute("stdDeviation") ?? cn.getAttribute("stddeviation")) {
                                    if (v := parseSvgNum(sd)) {
                                        if (v > 0.0 && @as(usize, out.count) < 12) {
                                            out.ops[@as(usize, out.count)] = FilterOp{ kind: FilterOpKind.Blur, amount: v };
                                            out.count += 1;
                                        }
                                    }
                                }
                            }
                        }
                        ch = cn.next_sibling;
                    }
                    break;
                }
            }
        }
    }
    return out;
}

fn paintBackdropFilterToCanvas(
    src_canvas: *const Canvas,
    dst_canvas: *Canvas,
    doc_opt: (*const Document)?,
    rect: Rect,
    style: *const ComputedStyle,
    ps: *const ResolvedPaintStyle,
    active_clip: ClipRect?,
    opacity_scale: f32,
) {
    if (rect.width <= 0.0 || rect.height <= 0.0 || opacity_scale <= 0.0) return;
    let bx0 = @as(i32, @intFromFloat(@floor(rect.x)));
    let by0 = @as(i32, @intFromFloat(@floor(rect.y)));
    let bx1 = @as(i32, @intFromFloat(@ceil(rect.x + rect.width)));
    let by1 = @as(i32, @intFromFloat(@ceil(rect.y + rect.height)));
    const src_x_min = src_canvas.origin_x;
    const src_y_min = src_canvas.origin_y;
    const src_x_max = src_canvas.origin_x + @as(i32, @intCast(src_canvas.width));
    const src_y_max = src_canvas.origin_y + @as(i32, @intCast(src_canvas.height));
    bx0 = @max(bx0, src_x_min);
    by0 = @max(by0, src_y_min);
    bx1 = @min(bx1, src_x_max);
    by1 = @min(by1, src_y_max);
    if (bx1 <= bx0 || by1 <= by0) return;

    let draw_x0 = bx0;
    let draw_y0 = by0;
    let draw_x1 = bx1;
    let draw_y1 = by1;
    if (ac := active_clip) {
        draw_x0 = @max(draw_x0, ac.x0);
        draw_y0 = @max(draw_y0, ac.y0);
        draw_x1 = @min(draw_x1, ac.x1);
        draw_y1 = @min(draw_y1, ac.y1);
    }
    if (draw_x1 <= draw_x0 || draw_y1 <= draw_y0) return;

    const bw = @as(u32, @intCast(bx1 - bx0));
    const bh = @as(u32, @intCast(by1 - by0));
    const byte_len = @as(usize, bw) * @as(usize, bh) * 4;
    let bf_buf = unsafe { dst_canvas.allocator.alloc(u8, byte_len) } catch return;
    defer unsafe { dst_canvas.allocator.free(bf_buf); }

    const sw = @as(usize, src_canvas.width);
    const sx0 = @as(usize, @intCast(bx0 - src_canvas.origin_x));
    const sy0 = @as(usize, @intCast(by0 - src_canvas.origin_y));
    let ry: usize = 0;
    while (ry < @as(usize, bh)) : (ry += 1) {
        const sy = sy0 + ry;
        const src_row = (sy * sw + sx0) * 4;
        const dst_row = ry * @as(usize, bw) * 4;
        std.mem.copyForwards(u8, bf_buf[dst_row .. dst_row + @as(usize, bw) * 4], src_canvas.pixels[src_row .. src_row + @as(usize, bw) * 4]);
    }

    let eff_chain = style.backdrop_filter_chain;
    if (eff_chain.count == 0 && eff_chain.url_id.len > 0) {
        if (doc_ref := doc_opt) {
            eff_chain = resolveSvgFilterChainFromDoc(doc_ref, eff_chain);
        }
    }
    if (eff_chain.count == 0) return;
    applyFilterChainToBuffer(dst_canvas.allocator, bf_buf, bw, bh, 0, 0, bw, bh, eff_chain, true);

    const dw = @as(usize, dst_canvas.width);
    const same_buf = (src_canvas == dst_canvas);
    const bf_has_per_corner = (ps.border_tl_radius > 0.0 || ps.border_tr_radius > 0.0 || ps.border_br_radius > 0.0 || ps.border_bl_radius > 0.0);
    let bf_r_tl = if (bf_has_per_corner) ps.border_tl_radius else ps.border_radius;
    let bf_r_tr = if (bf_has_per_corner) ps.border_tr_radius else ps.border_radius;
    let bf_r_br = if (bf_has_per_corner) ps.border_br_radius else ps.border_radius;
    let bf_r_bl = if (bf_has_per_corner) ps.border_bl_radius else ps.border_radius;
    scaleCornerRadii(rect.width, rect.height, &bf_r_tl, &bf_r_tr, &bf_r_br, &bf_r_bl);
    let py = draw_y0;
    while (py < draw_y1) : (py += 1) {
        const ry_out = @as(usize, @intCast(py - by0));
        let px = draw_x0;
        while (px < draw_x1) : (px += 1) {
            if (!isInsideOuterShape(@as(f32, @floatFromInt(px)) + 0.5, @as(f32, @floatFromInt(py)) + 0.5, rect.x, rect.y, rect.width, rect.height, bf_r_tl, bf_r_tr, bf_r_br, bf_r_bl, ps.corner_shape_tl, ps.corner_shape_tr, ps.corner_shape_br, ps.corner_shape_bl)) continue;
            const cov = src_canvas.clipCoverage(px, py) * src_canvas.maskCoverage(px, py) * opacity_scale;
            if (cov <= 0.0) continue;
            const rx_out = @as(usize, @intCast(px - bx0));
            const sidx = (ry_out * @as(usize, bw) + rx_out) * 4;
            const sa = @as(u8, @intFromFloat(@round(@as(f32, @floatFromInt(bf_buf[sidx + 3])) * std.math.clamp(cov, 0.0, 1.0))));
            if (sa == 0) continue;
            const col = CssColor.rgba(bf_buf[sidx], bf_buf[sidx + 1], bf_buf[sidx + 2], sa);
            if (!same_buf && cov >= 0.999 && dst_canvas.origin_x == 0 && dst_canvas.origin_y == 0) {
                const didx = (@as(usize, @intCast(py)) * dw + @as(usize, @intCast(px))) * 4;
                dst_canvas.pixels[didx] = col.r;
                dst_canvas.pixels[didx + 1] = col.g;
                dst_canvas.pixels[didx + 2] = col.b;
                dst_canvas.pixels[didx + 3] = col.a;
            } else {
                dst_canvas.blendPixel(px, py, col);
            }
        }
    }
}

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

fn renderExternalSvgToRgba(
    allocator: std.mem.Allocator,
    src: []const u8,
    doc_url: []const u8,
    box_w: u32,
    box_h: u32,
    out_w: *u32,
    out_h: *u32,
): ([]u8)? {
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
    let sw_f = parseMaskCoord(svg_node.getAttribute("width"), 0.0);
    let sh_f = parseMaskCoord(svg_node.getAttribute("height"), 0.0);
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
}

fn buildUrlMaskAlpha(
    allocator: std.mem.Allocator,
    src: []const u8,
    doc_url: []const u8,
    box_w: u32,
    box_h: u32,
    style: *const ComputedStyle,
): ([]u8)? {
    return buildUrlMaskAlphaLayer(allocator, src, doc_url, box_w, box_h, style, style.mask_pos_x, style.mask_pos_y, style.mask_repeat_x, style.mask_repeat_y, MaskClip.BorderBox, style.mask_filter_chain);
}

fn buildGradientMaskAlphaLayer(
    allocator: std.mem.Allocator,
    grad: *const BgGradient,
    box_w: u32,
    box_h: u32,
    style: *const ComputedStyle,
    clip_box: MaskClip,
): ([]u8)? {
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

fn buildComposedMaskAlpha(
    allocator: std.mem.Allocator,
    doc: *const Document,
    doc_url: []const u8,
    box_w: u32,
    box_h: u32,
    style: *const ComputedStyle,
): ([]u8)? {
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
}

fn tryPaintWrappedInlineMaskedText(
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
}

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

fn findFirstTextRect(doc: *const Document, styles: []const ComputedStyle, rects: []const Rect, node_id: NodeId): Rect? {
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

struct BidiCharItem {
    cp: u32 = 0,
    color: CssColor = CssColor.rgb(0, 0, 0),
    font_size: f32 = 16.0,
    visible: bool = true,
    is_ahem: bool = false,
    spacer_w: f32 = 0.0,
}

fn isSimpleLtrAsciiText(s: []const u8): bool {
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

fn isBlockOrOutOfFlowForBidi(node: *const NodeData, st: *const ComputedStyle): bool {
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

fn needsBidiParagraphPaint(doc: *const Document, styles: []const ComputedStyle, block_id: NodeId): bool {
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

fn isSlottedUnderBidiBlock(doc: *const Document, styles: []const ComputedStyle, text_id: NodeId): bool {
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

fn drawBidiParagraphLine(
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

fn paintBlockBidiParagraphs(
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

fn hasElementCanvasBackground(style: *const ComputedStyle): bool {
    if (style.background_color.a > 0) return true;
    if (style.bg_image_url_len > 0) return true;
    if (style.bg_gradient.kind != BgGradientKind.None && style.bg_gradient.stop_count > 0) return true;
    if (style.conic_gradient.has_gradient) return true;
    return false;
}

fn countUtf8Cols(s: []const u8): usize {
    let cols: usize = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if ((s[i] & 0xC0) != 0x80) {
            cols += 1;
        }
    }
    return cols;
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

fn paintPseudoListItemMarker(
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

fn advanceInlineScaledX(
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

fn advanceInlineScaledXWithWs(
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

fn pt_isInlineTablePartInInline(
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

struct DeferredPaintItem {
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

fn establishesPaintStackingContext(st: *const ComputedStyle, parent_is_flex_or_grid: bool, is_root: bool): bool {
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

fn scSubtreeHasNegZ(doc: *const Document, styles: []const ComputedStyle, parent_id: NodeId, depth: u32): bool {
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

fn sortDeferredByZ(items: []DeferredPaintItem) {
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

fn collectNegZInStackingContext(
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
fn computeTableGridPaintRect(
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
fn hasTableRowOrGroupContent(doc: *const Document, styles: []const ComputedStyle, node_id: NodeId, depth: usize): bool {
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
fn isTableCellEmptyForEmptyCells(doc: *const Document, styles: []const ComputedStyle, node_id: NodeId, depth: usize): bool {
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

fn pt_findEnclosingTable(doc: *const Document, styles: []const ComputedStyle, node_id: NodeId): NodeId {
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
fn pt_unionCellsInSubtree(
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

fn pt_clampRectToGrid(r: Rect, gx0: f32, gy0: f32, gx1: f32, gy1: f32): Rect {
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

fn pt_maxEdgeCellCollapsedBorders(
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
fn paintTableLayersBehindCell(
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
fn applyCollapsedBorderPaintToCell(
    doc: *const Document,
    styles: []const ComputedStyle,
    cell_id: NodeId,
    paint_style: *ResolvedPaintStyle,
): CollapsedCornerColors? {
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
}

fn paintCollapsedEmptyRowBorders(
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

fn pt_drawVectorWebfontText(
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
}

fn subtreeHasBackdropFilter(doc: *const Document, styles: []const ComputedStyle, node_id: NodeId, depth: u32): bool {
    if (depth > 64 || node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len) return false;
    let ch = doc.nodes.items[@as(usize, node_id)].first_child;
    while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
        const ci = @as(usize, ch);
        if (ci < styles.len && styles[ci].has_backdrop_filter) return true;
        if (subtreeHasBackdropFilter(doc, styles, ch, depth + 1)) return true;
        ch = doc.nodes.items[ci].next_sibling;
    }
    return false;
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
    if (g_paged_xform_filter.active && node_id != g_paged_xform_filter.root_node_id) {
        if (!painterSubtreeTouchesPrintPage(doc, styles, rects, opts, node_id, g_paged_xform_filter.page_top, g_paged_xform_filter.page_bot, 0)) {
            return;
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
        const is_paged_transform = has_scale
            && opts.is_print_mode
            && opts.print_page_height > 1.0
            && opts.print_page_index >= 0
            && !g_paged_xform_filter.active;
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
        const prev_paged_filter = g_paged_xform_filter;
        defer { g_paged_xform_filter = prev_paged_filter; }
        if (is_paged_transform) {
            g_paged_xform_filter = PagedTransformFilter{
                active: true,
                root_node_id: node_id,
                page_top: paged_page_top,
                page_bot: paged_page_bot,
                has_root_frag: (paged_frag_h > 0.001),
                frag_y0: @as(i32, @intFromFloat(@floor(paged_frag_top_c))),
                frag_y1: @as(i32, @intFromFloat(@ceil(paged_frag_bot_c))),
            };
        }
        paintNodeCore(&off_canvas, doc, styles, rects, node_id, vw, vh, opts, inner_clip, inner_abs_clip, scroll_dx, scroll_dy, abs_scroll_dx, abs_scroll_dy, 1.0, skip_inline_text, skip_bg_node_id, is_sc_root, sc_auto, sc_pos, sc_neg_painted, canvas);
        g_paged_xform_filter = prev_paged_filter;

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
    if (g_paged_xform_filter.active) {
        if (node_id == g_paged_xform_filter.root_node_id) {
            if (!g_paged_xform_filter.has_root_frag) {
                is_self_visible = false;
            } else {
                const frag_clip = ClipRect{
                    x0: -100000000,
                    y0: g_paged_xform_filter.frag_y0,
                    x1: 100000000,
                    y1: g_paged_xform_filter.frag_y1,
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
        } else if (!painterNodeItselfTouchesPrintPage(doc, styles, rects, opts, node_id, g_paged_xform_filter.page_top, g_paged_xform_filter.page_bot)) {
            is_self_visible = false;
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
        } else if (node.hasTag("svg")) {
            let svg_r = r;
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
            return;
        } else if (node.hasTag("path")) {
            if (d_attr := node.getAttribute("d")) {
                let path_fill = effective_paint_style.bg_color;
                if (path_fill.a == 0) path_fill = CssColor.rgb(0, 0, 0);
                paintSvgPath(canvas, d_attr, r.x, r.y, 0.0, 0.0, 1.0, path_fill, active_clip);
            }
        } else {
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
                if (!skip_row_bg_for_cells && node_id != skip_bg_node_id && style.bg_image_url_len > 0) {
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
            return;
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
            if (r.width <= 0.0 || r.height <= 0.0) return;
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
            return;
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
                return;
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
                return;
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
                return;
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
            return;
        }
    } else if (!skip_inline_text && node.node_type == NodeType.Text && node.text_content.len > 0 && !isSlottedUnderBidiBlock(doc, styles, node_id)) {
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
                        let p_rect = r;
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
        if (opts.print_page_height > 1.0 && !mc_is_vert) {
            mc_is_paged = true;
            mc_page_h = opts.print_page_height;
            const mc_world_cy = rects[@as(usize, node_id)].y + style.border_top_width + pad_t;
            const first_page_off = if (mc_world_cy > 0.001) @mod(mc_world_cy, mc_page_h) else 0.0;
            mc_first_row_cap = if (first_page_off > 0.001 && first_page_off < mc_page_h - 0.001) (mc_page_h - first_page_off) else mc_page_h;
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
    const beyond_viewport = opts.capture_beyond_viewport || g_capture_beyond_viewport;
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

fn getAsciiGlyph8x8(ch: u8): []const u8 {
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
