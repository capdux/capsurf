// src/render/paint/filters.cp
// Box blur, drop-shadow, CSS/SVG filter chains, and backdrop-filter compositing.
// Statically eliminated under `--profile=lite` via `BuildProfile.ENABLE_PAINTER_ADVANCED`.

import * as BuildProfile from "../../build_profile.cp";
import { Document, NodeType, NodeId, NULL_NODE } from "../../dom/dom.cp";
import { ComputedStyle, ResolvedPaintStyle, FilterOpKind, FilterOp, FilterChain } from "../../css/cascade.cp";
import { Rect } from "../../layout/layout.cp";
import { CssColor } from "cap:css";
import {
    Canvas,
    ClipRect,
    isInsideOuterShape,
    scaleCornerRadii,
    parseSvgNum,
} from "./canvas.cp";

pub fn computeFilterChainPadPx(chain: FilterChain): i32 {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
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
    } else {
        * = chain;
        return 0;
    }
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
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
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
    } else {
        * = allocator; * = buf; * = buf_w; * = buf_h; * = x0; * = y0; * = x1; * = y1; * = sigma; * = clamp_edges;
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
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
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
    } else {
        * = allocator; * = buf; * = buf_w; * = buf_h; * = x0; * = y0; * = x1; * = y1; * = op;
    }
}

pub fn applyFilterChainToBuffer(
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
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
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
    } else {
        * = allocator; * = buf; * = buf_w; * = buf_h; * = x0; * = y0; * = x1; * = y1; * = chain; * = clamp_edges;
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

pub fn resolveSvgFilterChainFromDoc(doc: *const Document, base_chain: FilterChain): FilterChain {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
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
    } else {
        * = doc; * = base_chain;
        return base_chain;
    }
}

pub fn paintBackdropFilterToCanvas(
    src_canvas: *const Canvas,
    dst_canvas: *Canvas,
    doc_opt: (*const Document)?,
    rect: Rect,
    style: *const ComputedStyle,
    ps: *const ResolvedPaintStyle,
    active_clip: ClipRect?,
    opacity_scale: f32,
) {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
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
    } else {
        * = src_canvas; * = dst_canvas; * = doc_opt; * = rect; * = style; * = ps; * = active_clip; * = opacity_scale;
    }
}

