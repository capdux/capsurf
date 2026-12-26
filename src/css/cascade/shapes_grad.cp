// src/css/cascade/shapes_grad.cp
// CSS Gradients (ConicGradient, BgGradient), ClipPath basic shapes parsers, and ResolvedPaintStyle.

import { CssColor, CssUnit, CssLength } from "cap:css";
import {
    BackgroundClip,
    CornerShape,
    Visibility,
    parseGradColor,
    parseGradPxToken,
    MaskImageKind,
    FilterChain,
    nextCssValueToken,
} from "./types.cp";
import {
    ClipRefBox,
    ClipPathKind,
    ClipRadiusKind,
    ClipRadius,
    ClipPolygonPoint,
    ClipPath,
    CssBoxShadow,
    LengthPercentageOrAuto,
    evalCalcLinearPxPct,
} from "./values.cp";

pub struct ConicGradientStop {
    color: CssColor = CssColor.rgba(0, 0, 0, 0);
    angle_deg: f32 = 0.0;
}

pub struct ConicGradient {
    has_gradient: bool = false;
    from_angle_deg: f32 = 0.0;
    center_x_pct: f32 = 50.0;
    center_y_pct: f32 = 50.0;
    center_x_px: f32 = 0.0;
    center_y_px: f32 = 0.0;
    center_x_is_px: bool = false;
    center_y_is_px: bool = false;
    stops: [16]ConicGradientStop = [ConicGradientStop{}; 16];
    stop_count: usize = 0;

    fn sampleAt(
        box_x: f32,
        box_y: f32,
        box_w: f32,
        box_h: f32,
        px: f32,
        py: f32,
    ): CssColor {
        if (!_.has_gradient || _.stop_count == 0) {
            return CssColor.rgba(0, 0, 0, 0);
        }
        if (_.stop_count == 1) {
            return _.stops[0].color;
        }

        const cx = if (_.center_x_is_px) (box_x + _.center_x_px) else (box_x + (_.center_x_pct / 100.0) * box_w);
        const cy = if (_.center_y_is_px) (box_y + _.center_y_px) else (box_y + (_.center_y_pct / 100.0) * box_h);

        const dx = px - cx;
        const dy = py - cy;

        if (@abs(dx) < 0.00001 && @abs(dy) < 0.00001) {
            return _.stops[0].color;
        }

        // CSS conic-gradient starts at 12 o'clock (0deg, up) and progresses clockwise.
        // Screen coordinates: +X is right, +Y is down (so up is negative Y).
        // sin(theta) = dx / r, cos(theta) = -dy / r.
        // atan2(y, x) takes (sin, cos) -> (dx, -dy).
        const rad = std.math.atan2(dx, 0.0 - dy);
        let deg = rad * 180.0 / std.math.pi;
        if (deg < 0.0) deg += 360.0;
        if (deg >= 360.0) deg -= 360.0;

        let rel_deg = deg - _.from_angle_deg;
        while (rel_deg < 0.0) rel_deg += 360.0;
        while (rel_deg >= 360.0) rel_deg -= 360.0;

        if (rel_deg <= _.stops[0].angle_deg) {
            return _.stops[0].color;
        }
        if (rel_deg >= _.stops[_.stop_count - 1].angle_deg) {
            return _.stops[_.stop_count - 1].color;
        }

        let i: usize = 1;
        while (i < _.stop_count) : (i += 1) {
            if (rel_deg <= _.stops[i].angle_deg) {
                const c0 = _.stops[i - 1].color;
                const c1 = _.stops[i].color;
                const span = _.stops[i].angle_deg - _.stops[i - 1].angle_deg;
                if (span <= 0.0001) {
                    return c1;
                }
                const t = (rel_deg - _.stops[i - 1].angle_deg) / span;
                return c0.mix(c1, @as(f64, t));
            }
        }

        return _.stops[_.stop_count - 1].color;
    }

    static fn parse(val_str: []const u8): ConicGradient? {
        let cg_pos: usize = 0;
        let found = false;
        if (pos := std.mem.indexOf(u8, val_str, "conic-gradient")) {
            cg_pos = pos;
            found = true;
        } else if (pos_upper := std.mem.indexOf(u8, val_str, "CONIC-GRADIENT")) {
            cg_pos = pos_upper;
            found = true;
        }
        if (!found) return null;

        const paren_open = std.mem.indexOfScalarPos(u8, val_str, cg_pos + 14, '(') orelse return null;
        const args_start = paren_open + 1;

        let paren_depth: usize = 1;
        let i = args_start;
        let args_end: usize = 0;
        while (i < val_str.len) : (i += 1) {
            if (val_str[i] == '(') {
                paren_depth += 1;
            } else if (val_str[i] == ')') {
                paren_depth -= 1;
                if (paren_depth == 0) {
                    args_end = i;
                    break;
                }
            }
        }
        if (args_end <= args_start) {
            return null;
        }

        const args_content = val_str[args_start..args_end];
        let items: [16][]const u8 = [""; 16];
        let item_count: usize = 0;

        let item_start: usize = 0;
        let pdepth: usize = 0;
        let idx: usize = 0;
        while (idx <= args_content.len) : (idx += 1) {
            const is_end = (idx == args_content.len);
            const c: u8 = if (is_end) 0 else args_content[idx];
            if (!is_end && c == '(') {
                pdepth += 1;
            } else if (!is_end && c == ')') {
                if (pdepth > 0) pdepth -= 1;
            } else if (is_end || (c == ',' && pdepth == 0)) {
                const item = std.mem.trim(u8, args_content[item_start..idx], " \t\r\n");
                if (item.len > 0 && item_count < 16) {
                    items[item_count] = item;
                    item_count += 1;
                }
                item_start = idx + 1;
            }
        }

        if (item_count == 0) {
            return null;
        }

        let cg = ConicGradient{
            has_gradient: true,
        };

        let first_is_header = false;
        const it0 = items[0];
        if (std.mem.startsWith(u8, it0, "from ") || std.mem.startsWith(u8, it0, "at ")) {
            first_is_header = true;
            let hit = std.mem.tokenizeAny(u8, it0, " \t\r\n");
            let in_from = false;
            let in_at = false;
            let at_dim: usize = 0;
            while (tok := hit.next()) {
                if (std.mem.eql(u8, tok, "from")) {
                    in_from = true;
                    in_at = false;
                    continue;
                }
                if (std.mem.eql(u8, tok, "at")) {
                    in_at = true;
                    in_from = false;
                    at_dim = 0;
                    continue;
                }
                if (in_from) {
                    if (std.mem.endsWith(u8, tok, "deg")) {
                        const deg_str = tok[0 .. tok.len - 3];
                        cg.from_angle_deg = std.fmt.parseFloat(f32, deg_str) catch 0.0;
                    } else if (std.mem.endsWith(u8, tok, "rad")) {
                        const rad_str = tok[0 .. tok.len - 3];
                        const rad_v = std.fmt.parseFloat(f32, rad_str) catch 0.0;
                        cg.from_angle_deg = rad_v * 180.0 / std.math.pi;
                    } else if (std.mem.endsWith(u8, tok, "turn")) {
                        const turn_str = tok[0 .. tok.len - 4];
                        const turn_v = std.fmt.parseFloat(f32, turn_str) catch 0.0;
                        cg.from_angle_deg = turn_v * 360.0;
                    } else {
                        cg.from_angle_deg = std.fmt.parseFloat(f32, tok) catch 0.0;
                    }
                    in_from = false;
                } else if (in_at) {
                    if (at_dim == 0) {
                        if (std.mem.eql(u8, tok, "left")) {
                            cg.center_x_pct = 0.0;
                            cg.center_x_is_px = false;
                        } else if (std.mem.eql(u8, tok, "center")) {
                            cg.center_x_pct = 50.0;
                            cg.center_x_is_px = false;
                        } else if (std.mem.eql(u8, tok, "right")) {
                            cg.center_x_pct = 100.0;
                            cg.center_x_is_px = false;
                        } else if (std.mem.endsWith(u8, tok, "%")) {
                            const pct_str = tok[0 .. tok.len - 1];
                            cg.center_x_pct = std.fmt.parseFloat(f32, pct_str) catch 50.0;
                            cg.center_x_is_px = false;
                        } else if (std.mem.endsWith(u8, tok, "px")) {
                            const px_str = tok[0 .. tok.len - 2];
                            cg.center_x_px = std.fmt.parseFloat(f32, px_str) catch 0.0;
                            cg.center_x_is_px = true;
                        }
                        at_dim = 1;
                    } else if (at_dim == 1) {
                        if (std.mem.eql(u8, tok, "top")) {
                            cg.center_y_pct = 0.0;
                            cg.center_y_is_px = false;
                        } else if (std.mem.eql(u8, tok, "center")) {
                            cg.center_y_pct = 50.0;
                            cg.center_y_is_px = false;
                        } else if (std.mem.eql(u8, tok, "bottom")) {
                            cg.center_y_pct = 100.0;
                            cg.center_y_is_px = false;
                        } else if (std.mem.endsWith(u8, tok, "%")) {
                            const pct_str = tok[0 .. tok.len - 1];
                            cg.center_y_pct = std.fmt.parseFloat(f32, pct_str) catch 50.0;
                            cg.center_y_is_px = false;
                        } else if (std.mem.endsWith(u8, tok, "px")) {
                            const px_str = tok[0 .. tok.len - 2];
                            cg.center_y_px = std.fmt.parseFloat(f32, px_str) catch 0.0;
                            cg.center_y_is_px = true;
                        }
                        at_dim = 2;
                    }
                }
            }
        }

        const stop_start: usize = if (first_is_header) 1 else 0;
        const total_stops = item_count - stop_start;
        if (total_stops == 0) {
            return null;
        }

        let stop_idx: usize = 0;
        let item_i = stop_start;
        while (item_i < item_count && stop_idx < 16) : (item_i += 1) {
            const raw_stop = items[item_i];
            let color_part: []const u8 = raw_stop;
            let angle_part: []const u8 = "";

            if (cp := std.mem.lastIndexOfScalar(u8, raw_stop, ')')) {
                color_part = std.mem.trim(u8, raw_stop[0 .. cp + 1], " \t\r\n");
                angle_part = std.mem.trim(u8, raw_stop[cp + 1 ..], " \t\r\n");
            } else if (ls := std.mem.lastIndexOfScalar(u8, raw_stop, ' ')) {
                const right_tok = std.mem.trim(u8, raw_stop[ls + 1 ..], " \t\r\n");
                if (std.mem.endsWith(u8, right_tok, "deg") ||
                    std.mem.endsWith(u8, right_tok, "turn") ||
                    std.mem.endsWith(u8, right_tok, "rad") ||
                    std.mem.endsWith(u8, right_tok, "%")) {
                    color_part = std.mem.trim(u8, raw_stop[0..ls], " \t\r\n");
                    angle_part = right_tok;
                }
            }

            const parsed_c = CssColor.parse(color_part) orelse CssColor.rgba(0, 0, 0, 255);
            let parsed_angle: f32 = 0.0;
            if (angle_part.len > 0) {
                if (std.mem.endsWith(u8, angle_part, "deg")) {
                    const deg_str = angle_part[0 .. angle_part.len - 3];
                    parsed_angle = std.fmt.parseFloat(f32, deg_str) catch 0.0;
                } else if (std.mem.endsWith(u8, angle_part, "turn")) {
                    const tv = std.fmt.parseFloat(f32, angle_part[0 .. angle_part.len - 4]) catch 0.0;
                    parsed_angle = tv * 360.0;
                } else if (std.mem.endsWith(u8, angle_part, "rad")) {
                    const rv = std.fmt.parseFloat(f32, angle_part[0 .. angle_part.len - 3]) catch 0.0;
                    parsed_angle = rv * 180.0 / std.math.pi;
                } else if (std.mem.endsWith(u8, angle_part, "%")) {
                    const pv = std.fmt.parseFloat(f32, angle_part[0 .. angle_part.len - 1]) catch 0.0;
                    parsed_angle = pv * 3.6;
                } else {
                    parsed_angle = std.fmt.parseFloat(f32, angle_part) catch 0.0;
                }
            } else {
                if (total_stops > 1) {
                    parsed_angle = (360.0 * @as(f32, @floatFromInt(stop_idx))) / @as(f32, @floatFromInt(total_stops - 1));
                } else {
                    parsed_angle = 0.0;
                }
            }

            cg.stops[stop_idx] = ConicGradientStop{
                color: parsed_c,
                angle_deg: parsed_angle,
            };
            stop_idx += 1;
        }

        cg.stop_count = stop_idx;
        return cg;
    }
}

pub enum BgGradientKind {
    None,
    Linear,
    Radial,
}

pub struct BgGradientStop {
    color: CssColor = CssColor.rgba(0, 0, 0, 0);
    pos_val: f32 = 0.0;
    is_px: bool = false;
    has_pos: bool = false;
    has_calc: bool = false;
    calc_px: f32 = 0.0;
    calc_pct: f32 = 0.0;
}


pub struct BgGradient {
    kind: BgGradientKind = BgGradientKind.None;
    angle_deg: f32 = 180.0;
    stops: [16]BgGradientStop = [BgGradientStop{}; 16];
    stop_count: usize = 0;
    tile_w: f32 = 0.0;
    tile_h: f32 = 0.0;
    pos_x: f32 = 0.0;
    pos_y: f32 = 0.0;
    no_repeat_x: bool = false;
    no_repeat_y: bool = false;
    clip_text: bool = false;

    fn hasGradient(): bool {
        return _.kind != BgGradientKind.None && _.stop_count > 0;
    }

    fn sampleAt(
        box_x: f32,
        box_y: f32,
        box_w: f32,
        box_h: f32,
        px: f32,
        py: f32,
    ): CssColor {
        if (_.kind == BgGradientKind.None || _.stop_count == 0) {
            return CssColor.rgba(0, 0, 0, 0);
        }
        if (_.stop_count == 1) {
            return _.stops[0].color;
        }
        const tw = if (_.tile_w > 0.0) _.tile_w else box_w;
        const th = if (_.tile_h > 0.0) _.tile_h else box_h;
        if (tw <= 0.0 || th <= 0.0) {
            return CssColor.rgba(0, 0, 0, 0);
        }

        let lx = px - box_x - _.pos_x;
        let ly = py - box_y - _.pos_y;
        if (_.tile_w > 0.0) {
            if (_.no_repeat_x) {
                if (lx < 0.0 || lx >= tw) return CssColor.rgba(0, 0, 0, 0);
            } else {
                lx = lx - @floor(lx / tw) * tw;
            }
        }
        if (_.tile_h > 0.0) {
            if (_.no_repeat_y) {
                if (ly < 0.0 || ly >= th) return CssColor.rgba(0, 0, 0, 0);
            } else {
                ly = ly - @floor(ly / th) * th;
            }
        }

        let sample_pos: f32 = 0.0;
        let axis_len: f32 = 1.0;

        if (_.kind == BgGradientKind.Radial) {
            const cx = tw * 0.5;
            const cy = th * 0.5;
            const dx = lx - cx;
            const dy = ly - cy;
            sample_pos = @sqrt(dx * dx + dy * dy);
            axis_len = @sqrt(cx * cx + cy * cy);
        } else {
            const rad = _.angle_deg * std.math.pi / 180.0;
            const dx = @sin(rad);
            const dy = 0.0 - @cos(rad);
            axis_len = @abs(tw * dx) + @abs(th * dy);
            if (axis_len <= 0.0001) axis_len = 1.0;
            sample_pos = (lx - tw * 0.5) * dx + (ly - th * 0.5) * dy + axis_len * 0.5;
        }

        let resolved_pos: [16]f32 = [0.0; 16];
        let si: usize = 0;
        while (si < _.stop_count) : (si += 1) {
            const st = _.stops[si];
            if (st.has_pos) {
                if (st.has_calc) {
                    resolved_pos[si] = st.calc_px + st.calc_pct * axis_len;
                } else {
                    resolved_pos[si] = if (st.is_px) st.pos_val else ((st.pos_val / 100.0) * axis_len);
                }
            } else if (_.stop_count == 1) {
                resolved_pos[si] = 0.0;
            } else {
                resolved_pos[si] = (@as(f32, @floatFromInt(si)) / @as(f32, @floatFromInt(_.stop_count - 1))) * axis_len;
            }
        }

        if (sample_pos <= resolved_pos[0]) {
            return _.stops[0].color;
        }
        if (sample_pos >= resolved_pos[_.stop_count - 1]) {
            return _.stops[_.stop_count - 1].color;
        }

        let i: usize = 1;
        while (i < _.stop_count) : (i += 1) {
            if (sample_pos <= resolved_pos[i]) {
                const c0 = _.stops[i - 1].color;
                const c1 = _.stops[i].color;
                const span = resolved_pos[i] - resolved_pos[i - 1];
                if (span <= 0.0001) {
                    return c1;
                }
                const t = (sample_pos - resolved_pos[i - 1]) / span;
                return c0.mix(c1, @as(f64, t));
            }
        }
        return _.stops[_.stop_count - 1].color;
    }

    static fn parse(val_str: []const u8): BgGradient? {
        let kind = BgGradientKind.None;
        let g_pos: usize = 0;
        let prefix_len: usize = 0;

        if (pos := std.mem.indexOf(u8, val_str, "radial-gradient")) {
            kind = BgGradientKind.Radial;
            g_pos = pos;
            prefix_len = 15;
        } else if (pos_l := std.mem.indexOf(u8, val_str, "linear-gradient")) {
            kind = BgGradientKind.Linear;
            g_pos = pos_l;
            prefix_len = 15;
        } else {
            return null;
        }

        const paren_opt = std.mem.indexOfScalarPos(u8, val_str, g_pos + prefix_len, '(');
        if (paren_opt == null) return null;
        const paren_open = paren_opt.?;
        const args_start = paren_open + 1;

        let paren_depth: usize = 1;
        let i = args_start;
        let args_end: usize = 0;
        while (i < val_str.len) : (i += 1) {
            if (val_str[i] == '(') {
                paren_depth += 1;
            } else if (val_str[i] == ')') {
                paren_depth -= 1;
                if (paren_depth == 0) {
                    args_end = i;
                    break;
                }
            }
        }
        if (args_end <= args_start) return null;

        const args_content = val_str[args_start..args_end];
        let items: [16][]const u8 = [""; 16];
        let item_count: usize = 0;
        let item_start: usize = 0;
        let pdepth: usize = 0;
        let idx: usize = 0;
        while (idx <= args_content.len) : (idx += 1) {
            const is_end = (idx == args_content.len);
            const c: u8 = if (is_end) 0 else args_content[idx];
            if (!is_end && c == '(') {
                pdepth += 1;
            } else if (!is_end && c == ')') {
                if (pdepth > 0) pdepth -= 1;
            } else if (is_end || (c == ',' && pdepth == 0)) {
                const item = std.mem.trim(u8, args_content[item_start..idx], " \t\r\n");
                if (item.len > 0 && item_count < 16) {
                    items[item_count] = item;
                    item_count += 1;
                }
                item_start = idx + 1;
            }
        }
        if (item_count == 0) return null;

        let bg = BgGradient{
            kind: kind,
            angle_deg: 180.0,
        };

        let start_idx: usize = 0;
        if (kind == BgGradientKind.Linear) {
            const it0 = items[0];
            if (std.ascii.startsWithIgnoreCase(it0, "to ")) {
                start_idx = 1;
                const has_top = std.mem.indexOf(u8, it0, "top") != null;
                const has_bottom = std.mem.indexOf(u8, it0, "bottom") != null;
                const has_left = std.mem.indexOf(u8, it0, "left") != null;
                const has_right = std.mem.indexOf(u8, it0, "right") != null;
                if (has_top && has_right) {
                    bg.angle_deg = 45.0;
                } else if (has_bottom && has_right) {
                    bg.angle_deg = 135.0;
                } else if (has_bottom && has_left) {
                    bg.angle_deg = 225.0;
                } else if (has_top && has_left) {
                    bg.angle_deg = 315.0;
                } else if (has_top) {
                    bg.angle_deg = 0.0;
                } else if (has_right) {
                    bg.angle_deg = 90.0;
                } else if (has_bottom) {
                    bg.angle_deg = 180.0;
                } else if (has_left) {
                    bg.angle_deg = 270.0;
                }
            } else if (std.ascii.endsWithIgnoreCase(it0, "deg") && it0.len > 3) {
                if (deg := std.fmt.parseFloat(f32, it0[0 .. it0.len - 3]) catch null) {
                    bg.angle_deg = deg;
                    start_idx = 1;
                }
            } else if (std.ascii.endsWithIgnoreCase(it0, "grad") && it0.len > 4) {
                if (grad := std.fmt.parseFloat(f32, it0[0 .. it0.len - 4]) catch null) {
                    bg.angle_deg = grad * 0.9;
                    start_idx = 1;
                }
            } else if (std.ascii.endsWithIgnoreCase(it0, "rad") && it0.len > 3) {
                if (rad := std.fmt.parseFloat(f32, it0[0 .. it0.len - 3]) catch null) {
                    bg.angle_deg = rad * (180.0 / 3.14159265358979323846);
                    start_idx = 1;
                }
            } else if (std.ascii.endsWithIgnoreCase(it0, "turn") && it0.len > 4) {
                if (turn := std.fmt.parseFloat(f32, it0[0 .. it0.len - 4]) catch null) {
                    bg.angle_deg = turn * 360.0;
                    start_idx = 1;
                }
            }
        } else if (kind == BgGradientKind.Radial) {
            const it0 = items[0];
            if (std.ascii.startsWithIgnoreCase(it0, "circle") ||
                std.ascii.startsWithIgnoreCase(it0, "ellipse") ||
                std.ascii.startsWithIgnoreCase(it0, "at ") ||
                std.ascii.startsWithIgnoreCase(it0, "closest-") ||
                std.ascii.startsWithIgnoreCase(it0, "farthest-")) {
                start_idx = 1;
            }
        }

        let stop_idx: usize = 0;
        let k = start_idx;
        while (k < item_count && stop_idx < 16) : (k += 1) {
            const stop_str = items[k];
            let pos: usize = 0;
            let color_opt: CssColor? = null;
            let has_pos = false;
            let pos_val: f32 = 0.0;
            let is_px = false;
            let has_calc = false;
            let calc_px: f32 = 0.0;
            let calc_pct: f32 = 0.0;
            let has_pos2 = false;
            let pos_val2: f32 = 0.0;
            let is_px2 = false;
            let has_calc2 = false;
            let calc_px2: f32 = 0.0;
            let calc_pct2: f32 = 0.0;

            while (tok := nextCssValueToken(stop_str, &pos)) {
                if (color_opt == null) {
                    if (c := parseGradColor(tok)) {
                        color_opt = c;
                        continue;
                    }
                }
                if (tok.len > 2 && std.ascii.endsWithIgnoreCase(tok, "px")) {
                    if (v := std.fmt.parseFloat(f32, tok[0 .. tok.len - 2]) catch null) {
                        if (!has_pos) {
                            pos_val = v;
                            is_px = true;
                            has_pos = true;
                        } else if (!has_pos2) {
                            pos_val2 = v;
                            is_px2 = true;
                            has_pos2 = true;
                        }
                    }
                } else if (tok.len > 1 && tok[tok.len - 1] == '%') {
                    if (v := std.fmt.parseFloat(f32, tok[0 .. tok.len - 1]) catch null) {
                        if (!has_pos) {
                            pos_val = v;
                            is_px = false;
                            has_pos = true;
                        } else if (!has_pos2) {
                            pos_val2 = v;
                            is_px2 = false;
                            has_pos2 = true;
                        }
                    }
                } else if (std.mem.eql(u8, tok, "0")) {
                    if (!has_pos) {
                        pos_val = 0.0;
                        is_px = true;
                        has_pos = true;
                    } else if (!has_pos2) {
                        pos_val2 = 0.0;
                        is_px2 = true;
                        has_pos2 = true;
                    }
                } else if (c_lin := evalCalcLinearPxPct(tok, 16.0, 16.0)) {
                    if (!has_pos) {
                        has_calc = true;
                        calc_px = c_lin.px;
                        calc_pct = c_lin.pct_ratio;
                        has_pos = true;
                    } else if (!has_pos2) {
                        has_calc2 = true;
                        calc_px2 = c_lin.px;
                        calc_pct2 = c_lin.pct_ratio;
                        has_pos2 = true;
                    }
                }
            }
            if (c := color_opt) {
                bg.stops[stop_idx] = BgGradientStop{
                    color: c,
                    pos_val: pos_val,
                    is_px: is_px,
                    has_pos: has_pos,
                    has_calc: has_calc,
                    calc_px: calc_px,
                    calc_pct: calc_pct,
                };
                stop_idx += 1;
                if (has_pos2 && stop_idx < 16) {
                    bg.stops[stop_idx] = BgGradientStop{
                        color: c,
                        pos_val: pos_val2,
                        is_px: is_px2,
                        has_pos: true,
                        has_calc: has_calc2,
                        calc_px: calc_px2,
                        calc_pct: calc_pct2,
                    };
                    stop_idx += 1;
                }
            } else if (!has_pos) {
                return null;
            }
        }
        if (stop_idx == 0) return null;
        bg.stop_count = stop_idx;

        // Parse trailing shorthand `pos_x pos_y / tile_w tile_h` after `)`
        if (args_end + 1 < val_str.len) {
            const tail = std.mem.trim(u8, val_str[args_end + 1 ..], " \t\r\n");
            if (slash := std.mem.indexOfScalar(u8, tail, '/')) {
                const pos_part = std.mem.trim(u8, tail[0..slash], " \t\r\n");
                let pit = std.mem.tokenizeAny(u8, pos_part, " \t\r\n");
                let pos_idx: usize = 0;
                while (tok := pit.next()) {
                    if (std.ascii.eqlIgnoreCase(tok, "no-repeat")) {
                        bg.no_repeat_x = true;
                        bg.no_repeat_y = true;
                        continue;
                    }
                    if (std.ascii.eqlIgnoreCase(tok, "repeat")
                        || std.ascii.eqlIgnoreCase(tok, "repeat-x")
                        || std.ascii.eqlIgnoreCase(tok, "repeat-y")
                        || std.ascii.eqlIgnoreCase(tok, "space")
                        || std.ascii.eqlIgnoreCase(tok, "round")
                        || std.ascii.eqlIgnoreCase(tok, "scroll")
                        || std.ascii.eqlIgnoreCase(tok, "fixed")
                        || std.ascii.eqlIgnoreCase(tok, "local")
                        || std.ascii.eqlIgnoreCase(tok, "border-box")
                        || std.ascii.eqlIgnoreCase(tok, "padding-box")
                        || std.ascii.eqlIgnoreCase(tok, "content-box"))
                    {
                        continue;
                    }
                    if (pos_idx < 2) {
                        if (v := parseGradPxToken(tok)) {
                            if (pos_idx == 0) {
                                bg.pos_x = v;
                            } else {
                                bg.pos_y = v;
                            }
                            pos_idx += 1;
                        }
                    }
                }

                const size_part = std.mem.trim(u8, tail[slash + 1 ..], " \t\r\n");
                let sit = std.mem.tokenizeAny(u8, size_part, " \t\r\n");
                if (s0 := sit.next()) {
                    if (v := parseGradPxToken(s0)) {
                        if (v > 0.0) {
                            bg.tile_w = v;
                            bg.tile_h = v;
                        }
                    }
                }
                if (s1 := sit.next()) {
                    if (v := parseGradPxToken(s1)) {
                        if (v > 0.0) {
                            bg.tile_h = v;
                        }
                    }
                }
            }
        }

        return bg;
    }
}

/// Resolved visual style ready for the 2D software rasterizer (`src/render/painter.cp`)

pub struct ResolvedPaintStyle {
    bg_color: CssColor = CssColor.rgba(0, 0, 0, 0);
    border_color: CssColor = CssColor.rgb(0, 0, 0);
    border_top_color: CssColor = CssColor.rgb(0, 0, 0);
    border_right_color: CssColor = CssColor.rgb(0, 0, 0);
    border_bottom_color: CssColor = CssColor.rgb(0, 0, 0);
    border_left_color: CssColor = CssColor.rgb(0, 0, 0);
    border_top_width: f32 = 0.0;
    border_right_width: f32 = 0.0;
    border_bottom_width: f32 = 0.0;
    border_left_width: f32 = 0.0;
    text_color: CssColor = CssColor.rgb(0, 0, 0);
    text_fill_color: CssColor = CssColor.rgb(0, 0, 0);
    has_text_fill_color: bool = false;
    text_decoration_underline: bool = false;
    text_decoration_line_through: bool = false;
    text_decoration_overline: bool = false;
    accent_color: CssColor = CssColor.rgba(0, 0, 0, 0);
    has_accent_color: bool = false;
    caret_color: CssColor = CssColor.rgba(0, 0, 0, 0);
    has_caret_color: bool = false;
    placeholder_color: CssColor = CssColor.rgb(117, 117, 117);
    has_placeholder_color: bool = false;
    backdrop_background_color: CssColor = CssColor.rgba(0, 0, 0, 0);
    backdrop_visibility: Visibility? = null;
    has_backdrop_rule: bool = false;
    border_width: f32 = 0.0;
    border_radius: f32 = 0.0;
    border_tl_radius: f32 = 0.0;
    border_tr_radius: f32 = 0.0;
    border_br_radius: f32 = 0.0;
    border_bl_radius: f32 = 0.0;
    border_tl_radius_y: f32 = 0.0;
    border_tr_radius_y: f32 = 0.0;
    border_br_radius_y: f32 = 0.0;
    border_bl_radius_y: f32 = 0.0;
    has_elliptical_border_radius: bool = false;
    corner_shape_tl: CornerShape = CornerShape.Round;
    corner_shape_tr: CornerShape = CornerShape.Round;
    corner_shape_br: CornerShape = CornerShape.Round;
    corner_shape_bl: CornerShape = CornerShape.Round;
    outline_width: f32 = 0.0;
    outline_color: CssColor = CssColor.rgba(0, 0, 0, 0);
    outline_offset: f32 = 0.0;
    box_shadow: CssBoxShadow = CssBoxShadow{};
    font_size_px: f32 = 16.0;
    conic_gradient: ConicGradient = ConicGradient{};
    bg_gradient: BgGradient = BgGradient{};
    bg_filter_chain: FilterChain = FilterChain{};
    background_clip: BackgroundClip = BackgroundClip.BorderBox;
    mask_image_kind: MaskImageKind = MaskImageKind.None;
    mask_gradient: BgGradient = BgGradient{};
    mask_image_url: []const u8 = "";
    mask_filter_chain: FilterChain = FilterChain{};
    padding_top: f32 = 0.0;
    padding_right: f32 = 0.0;
    padding_bottom: f32 = 0.0;
    padding_left: f32 = 0.0;
    bg_size_w_pct: f32 = 0.0; // used when bg_size_w_kind == 5 (mixed calc): percentage in [0..100] (ratio * 100.0), paired with bg_size_w_val (px)
    bg_size_h_pct: f32 = 0.0; // used when bg_size_h_kind == 5 (mixed calc): percentage in [0..100] (ratio * 100.0), paired with bg_size_h_val (px)
    transform_sx: f32 = 1.0;
    transform_sy: f32 = 1.0;
    has_transform_scale: bool = false;
    transform_origin_x: f32 = 0.5;
    transform_origin_y: f32 = 0.5;
    transform_origin_x_is_px: bool = false;
    transform_origin_y_is_px: bool = false;
    has_transform_origin: bool = false;
}

/// Paren-aware CSS value tokenizer: splits on whitespace at parenthesis depth 0.

pub fn findClipClosingParen(s: []const u8, open_idx: usize): usize? {
    if (open_idx >= s.len || s[open_idx] != '(') return null;
    let depth: i32 = 1;
    let i = open_idx + 1;
    while (i < s.len) : (i += 1) {
        if (s[i] == '(') {
            depth += 1;
        } else if (s[i] == ')') {
            depth -= 1;
            if (depth == 0) return i;
        }
    }
    return null;
}

pub fn parseCornerRadiusPair(
    val: []const u8,
    out_x: *LengthPercentageOrAuto,
    out_y: *LengthPercentageOrAuto,
    out_has_y: *bool,
): bool {
    let pos: usize = 0;
    let t0_opt = nextCssValueToken(val, &pos);
    while (t0_opt != null && std.mem.eql(u8, t0_opt.?, "/")) {
        t0_opt = nextCssValueToken(val, &pos);
    }
    const t0 = t0_opt ?? return false;
    const x_v = LengthPercentageOrAuto.parse(t0) ?? return false;
    out_x.* = x_v;
    let t1_opt = nextCssValueToken(val, &pos);
    while (t1_opt != null && std.mem.eql(u8, t1_opt.?, "/")) {
        t1_opt = nextCssValueToken(val, &pos);
    }
    if (t1 := t1_opt) {
        if (y_v := LengthPercentageOrAuto.parse(t1)) {
            out_y.* = y_v;
            out_has_y.* = true;
            return true;
        }
        return false;
    }
    out_y.* = x_v;
    out_has_y.* = false;
    return true;
}

pub fn parseClipRefBox(tok: []const u8): ClipRefBox? {
    if (std.ascii.eqlIgnoreCase(tok, "border-box")) return ClipRefBox.BorderBox;
    if (std.ascii.eqlIgnoreCase(tok, "padding-box")) return ClipRefBox.PaddingBox;
    if (std.ascii.eqlIgnoreCase(tok, "content-box")) return ClipRefBox.ContentBox;
    if (std.ascii.eqlIgnoreCase(tok, "margin-box")) return ClipRefBox.MarginBox;
    if (std.ascii.eqlIgnoreCase(tok, "fill-box")) return ClipRefBox.ContentBox;
    if (std.ascii.eqlIgnoreCase(tok, "stroke-box")) return ClipRefBox.BorderBox;
    if (std.ascii.eqlIgnoreCase(tok, "view-box")) return ClipRefBox.BorderBox;
    return null;
}

pub fn parseClipRadius(tok: []const u8): ClipRadius? {
    if (std.ascii.eqlIgnoreCase(tok, "closest-side")) {
        return ClipRadius { kind: ClipRadiusKind.ClosestSide };
    }
    if (std.ascii.eqlIgnoreCase(tok, "farthest-side")) {
        return ClipRadius { kind: ClipRadiusKind.FarthestSide };
    }
    if (std.ascii.eqlIgnoreCase(tok, "closest-corner")) {
        return ClipRadius { kind: ClipRadiusKind.ClosestCorner };
    }
    if (std.ascii.eqlIgnoreCase(tok, "farthest-corner")) {
        return ClipRadius { kind: ClipRadiusKind.FarthestCorner };
    }
    if (lpa := LengthPercentageOrAuto.parse(tok)) {
        if (!lpa.is_calc && lpa.length.value < 0.0) return null;
        return ClipRadius { kind: ClipRadiusKind.Length, value: lpa };
    }
    return null;
}

pub fn parseClipPosToken(tok: []const u8): LengthPercentageOrAuto? {
    if (std.ascii.eqlIgnoreCase(tok, "center")) {
        return LengthPercentageOrAuto { is_auto: false, length: CssLength { value: 50.0, unit: CssUnit.Percent } };
    }
    if (std.ascii.eqlIgnoreCase(tok, "left") || std.ascii.eqlIgnoreCase(tok, "top")) {
        return LengthPercentageOrAuto { is_auto: false, length: CssLength { value: 0.0, unit: CssUnit.Percent } };
    }
    if (std.ascii.eqlIgnoreCase(tok, "right") || std.ascii.eqlIgnoreCase(tok, "bottom")) {
        return LengthPercentageOrAuto { is_auto: false, length: CssLength { value: 100.0, unit: CssUnit.Percent } };
    }
    return LengthPercentageOrAuto.parse(tok);
}

pub fn isVerticalPosKeyword(tok: []const u8): bool {
    return std.ascii.eqlIgnoreCase(tok, "top") || std.ascii.eqlIgnoreCase(tok, "bottom");
}

pub fn isHorizontalPosKeyword(tok: []const u8): bool {
    return std.ascii.eqlIgnoreCase(tok, "left") || std.ascii.eqlIgnoreCase(tok, "right");
}

pub fn parseClipPosition(tok0: []const u8, tok1: []const u8, count: usize, out_cx: *LengthPercentageOrAuto, out_cy: *LengthPercentageOrAuto): bool {
    const fifty = LengthPercentageOrAuto { is_auto: false, length: CssLength { value: 50.0, unit: CssUnit.Percent } };
    if (count == 0) {
        out_cx.* = fifty;
        out_cy.* = fifty;
        return true;
    }
    if (count == 1) {
        if (v := parseClipPosToken(tok0)) {
            if (isVerticalPosKeyword(tok0)) {
                out_cx.* = fifty;
                out_cy.* = v;
            } else {
                out_cx.* = v;
                out_cy.* = fifty;
            }
            return true;
        }
        return false;
    }
    const v0 = parseClipPosToken(tok0);
    const v1 = parseClipPosToken(tok1);
    if (v0 == null || v1 == null) return false;
    if (isVerticalPosKeyword(tok0) || isHorizontalPosKeyword(tok1)) {
        out_cx.* = v1.?;
        out_cy.* = v0.?;
    } else {
        out_cx.* = v0.?;
        out_cy.* = v1.?;
    }
    return true;
}

pub fn parseClipCircle(inner: []const u8): ClipPath? {
    let rad_toks: [2][]const u8 = ["", ""];
    let rad_cnt: usize = 0;
    let pos_toks: [2][]const u8 = ["", ""];
    let pos_cnt: usize = 0;
    let seen_at = false;
    let pos: usize = 0;
    while (tok := nextCssValueToken(inner, &pos)) {
        if (std.ascii.eqlIgnoreCase(tok, "at")) {
            if (seen_at) return null;
            seen_at = true;
            continue;
        }
        if (!seen_at) {
            if (rad_cnt >= 1) return null;
            rad_toks[rad_cnt] = tok;
            rad_cnt += 1;
        } else {
            if (pos_cnt >= 2) return null;
            pos_toks[pos_cnt] = tok;
            pos_cnt += 1;
        }
    }
    if (seen_at && pos_cnt == 0) return null;
    let rx = ClipRadius { kind: ClipRadiusKind.ClosestSide };
    if (rad_cnt == 1) {
        if (parsed_r := parseClipRadius(rad_toks[0])) {
            rx = parsed_r;
        } else {
            return null;
        }
    }
    let cx = LengthPercentageOrAuto.zeroPx();
    let cy = LengthPercentageOrAuto.zeroPx();
    if (!parseClipPosition(pos_toks[0], pos_toks[1], pos_cnt, &cx, &cy)) return null;
    return ClipPath {
        kind: ClipPathKind.Circle,
        cx: cx,
        cy: cy,
        rx: rx,
        ry: rx,
    };
}

pub fn parseClipEllipse(inner: []const u8): ClipPath? {
    let rad_toks: [2][]const u8 = ["", ""];
    let rad_cnt: usize = 0;
    let pos_toks: [2][]const u8 = ["", ""];
    let pos_cnt: usize = 0;
    let seen_at = false;
    let pos: usize = 0;
    while (tok := nextCssValueToken(inner, &pos)) {
        if (std.ascii.eqlIgnoreCase(tok, "at")) {
            if (seen_at) return null;
            seen_at = true;
            continue;
        }
        if (!seen_at) {
            if (rad_cnt >= 2) return null;
            rad_toks[rad_cnt] = tok;
            rad_cnt += 1;
        } else {
            if (pos_cnt >= 2) return null;
            pos_toks[pos_cnt] = tok;
            pos_cnt += 1;
        }
    }
    if (seen_at && pos_cnt == 0) return null;
    if (rad_cnt == 1) return null;
    let rx = ClipRadius { kind: ClipRadiusKind.ClosestSide };
    let ry = ClipRadius { kind: ClipRadiusKind.ClosestSide };
    if (rad_cnt == 2) {
        const prx = parseClipRadius(rad_toks[0]);
        const pry = parseClipRadius(rad_toks[1]);
        if (prx == null || pry == null) return null;
        rx = prx.?;
        ry = pry.?;
    }
    let cx = LengthPercentageOrAuto.zeroPx();
    let cy = LengthPercentageOrAuto.zeroPx();
    if (!parseClipPosition(pos_toks[0], pos_toks[1], pos_cnt, &cx, &cy)) return null;
    return ClipPath {
        kind: ClipPathKind.Ellipse,
        cx: cx,
        cy: cy,
        rx: rx,
        ry: ry,
    };
}

pub fn parseClipPolygon(inner: []const u8): ClipPath? {
    let cp = ClipPath {
        kind: ClipPathKind.Polygon,
    };
    let i: usize = 0;
    let seg_start: usize = 0;
    let depth: i32 = 0;
    let seg_idx: usize = 0;
    while (i <= inner.len) : (i += 1) {
        const at_end = (i == inner.len);
        let is_comma = false;
        if (!at_end) {
            const c = inner[i];
            if (c == '(') { depth += 1; }
            else if (c == ')' && depth > 0) { depth -= 1; }
            else if (c == ',' && depth == 0) { is_comma = true; }
        }
        if (at_end || is_comma) {
            const seg = std.mem.trim(u8, inner[seg_start..i], " \t\r\n");
            seg_start = i + 1;
            if (seg_idx == 0) {
                if (std.ascii.eqlIgnoreCase(seg, "evenodd")) {
                    cp.fill_rule_evenodd = true;
                    seg_idx += 1;
                    continue;
                }
                if (std.ascii.eqlIgnoreCase(seg, "nonzero")) {
                    cp.fill_rule_evenodd = false;
                    seg_idx += 1;
                    continue;
                }
                if (std.ascii.startsWithIgnoreCase(seg, "round")) {
                    let rpos: usize = 0;
                    const rt0 = nextCssValueToken(seg, &rpos);
                    if (rt0 != null && std.ascii.eqlIgnoreCase(rt0.?, "round")) {
                        if (rt1 := nextCssValueToken(seg, &rpos)) {
                            if (rlpa := LengthPercentageOrAuto.parse(rt1)) {
                                cp.round_radius = rlpa;
                                seg_idx += 1;
                                continue;
                            }
                        }
                    }
                }
            }
            seg_idx += 1;
            if (seg.len == 0) return null;
            let pos: usize = 0;
            const tx = nextCssValueToken(seg, &pos);
            const ty = nextCssValueToken(seg, &pos);
            const extra = nextCssValueToken(seg, &pos);
            if (tx == null || ty == null || extra != null) return null;
            const px = LengthPercentageOrAuto.parse(tx.?);
            const py = LengthPercentageOrAuto.parse(ty.?);
            if (px == null || py == null) return null;
            if (cp.point_count < 32) {
                cp.points[@as(usize, cp.point_count)] = ClipPolygonPoint {
                    x: px.?,
                    y: py.?,
                };
                cp.point_count += 1;
            }
        }
    }
    if (cp.point_count == 0) return null;
    return cp;
}

pub fn parseClipXywh(inner: []const u8): ClipPath? {
    let args: [4]LengthPercentageOrAuto = [LengthPercentageOrAuto.zeroPx(); 4];
    let cnt: usize = 0;
    let pos: usize = 0;
    let round_rad = LengthPercentageOrAuto.zeroPx();
    while (tok := nextCssValueToken(inner, &pos)) {
        if (cnt < 4) {
            if (lpa := LengthPercentageOrAuto.parse(tok)) {
                if (lpa.is_auto || lpa.is_none) return null;
                args[cnt] = lpa;
                cnt += 1;
            } else {
                return null;
            }
        } else if (std.ascii.eqlIgnoreCase(tok, "round")) {
            if (rt := nextCssValueToken(inner, &pos)) {
                if (rlpa := LengthPercentageOrAuto.parse(rt)) {
                    if (rlpa.is_auto || rlpa.is_none) return null;
                    round_rad = rlpa;
                } else {
                    return null;
                }
            } else {
                return null;
            }
            break;
        } else {
            return null;
        }
    }
    if (cnt != 4) return null;
    let cp = ClipPath {
        kind: ClipPathKind.Xywh,
        round_radius: round_rad,
    };
    cp.points[0] = ClipPolygonPoint { x: args[0], y: args[1] };
    cp.points[1] = ClipPolygonPoint { x: args[2], y: args[3] };
    return cp;
}

pub fn parseClipRect(inner: []const u8): ClipPath? {
    let args: [4]LengthPercentageOrAuto = [LengthPercentageOrAuto.zeroPx(); 4];
    let cnt: usize = 0;
    let pos: usize = 0;
    let round_rad = LengthPercentageOrAuto.zeroPx();
    while (tok := nextCssValueToken(inner, &pos)) {
        if (cnt < 4) {
            if (lpa := LengthPercentageOrAuto.parse(tok)) {
                if (lpa.is_none) return null;
                args[cnt] = lpa;
                cnt += 1;
            } else {
                return null;
            }
        } else if (std.ascii.eqlIgnoreCase(tok, "round")) {
            if (rt := nextCssValueToken(inner, &pos)) {
                if (rlpa := LengthPercentageOrAuto.parse(rt)) {
                    if (rlpa.is_auto || rlpa.is_none) return null;
                    round_rad = rlpa;
                } else {
                    return null;
                }
            } else {
                return null;
            }
            break;
        } else {
            return null;
        }
    }
    if (cnt != 4) return null;
    let cp = ClipPath {
        kind: ClipPathKind.Rect,
        round_radius: round_rad,
    };
    cp.points[0] = ClipPolygonPoint { x: args[0], y: args[1] };
    cp.points[1] = ClipPolygonPoint { x: args[2], y: args[3] };
    return cp;
}

pub fn addClipCoord(base: LengthPercentageOrAuto, delta: LengthPercentageOrAuto): LengthPercentageOrAuto? {
    if (base.is_auto || base.is_none || base.is_calc) return null;
    if (delta.is_auto || delta.is_none || delta.is_calc) return null;
    if (base.length.unit == delta.length.unit) {
        return LengthPercentageOrAuto {
            is_auto: false,
            length: CssLength {
                value: base.length.value + delta.length.value,
                unit: base.length.unit,
            },
        };
    }
    if (base.length.value == 0.0) return delta;
    if (delta.length.value == 0.0) return base;
    return null;
}

pub fn parseClipShape(inner: []const u8): ClipPath? {
    let cp = ClipPath {
        kind: ClipPathKind.Polygon,
    };
    let cur_x = LengthPercentageOrAuto.zeroPx();
    let cur_y = LengthPercentageOrAuto.zeroPx();
    let start_x = LengthPercentageOrAuto.zeroPx();
    let start_y = LengthPercentageOrAuto.zeroPx();
    let has_start = false;

    let i: usize = 0;
    let seg_start: usize = 0;
    let depth: i32 = 0;
    let seg_idx: usize = 0;
    while (i <= inner.len) : (i += 1) {
        const at_end = (i == inner.len);
        let is_comma = false;
        if (!at_end) {
            const c = inner[i];
            if (c == '(') { depth += 1; }
            else if (c == ')' && depth > 0) { depth -= 1; }
            else if (c == ',' && depth == 0) { is_comma = true; }
        }
        if (!at_end && !is_comma) continue;
        const seg = std.mem.trim(u8, inner[seg_start..i], " \t\r\n");
        seg_start = i + 1;
        if (seg.len == 0) return null;

        let pos: usize = 0;
        const t0_opt = nextCssValueToken(seg, &pos);
        if (t0_opt == null) return null;
        let t0 = t0_opt.?;

        if (seg_idx == 0) {
            if (std.ascii.eqlIgnoreCase(t0, "evenodd")) {
                cp.fill_rule_evenodd = true;
                const next_opt = nextCssValueToken(seg, &pos);
                if (next_opt == null) return null;
                t0 = next_opt.?;
            } else if (std.ascii.eqlIgnoreCase(t0, "nonzero")) {
                cp.fill_rule_evenodd = false;
                const next_opt = nextCssValueToken(seg, &pos);
                if (next_opt == null) return null;
                t0 = next_opt.?;
            }
            if (!std.ascii.eqlIgnoreCase(t0, "from")) return null;
            let p_toks: [2][]const u8 = ["", ""];
            let p_cnt: usize = 0;
            while (pt := nextCssValueToken(seg, &pos)) {
                if (p_cnt >= 2) return null;
                p_toks[p_cnt] = pt;
                p_cnt += 1;
            }
            if (p_cnt == 0) return null;
            if (!parseClipPosition(p_toks[0], p_toks[1], p_cnt, &cur_x, &cur_y)) return null;
            start_x = cur_x;
            start_y = cur_y;
            has_start = true;
            if (cp.point_count < 32) {
                cp.points[@as(usize, cp.point_count)] = ClipPolygonPoint { x: cur_x, y: cur_y };
                cp.point_count += 1;
            }
            seg_idx += 1;
            continue;
        }

        if (!has_start) return null;
        seg_idx += 1;

        if (std.ascii.eqlIgnoreCase(t0, "close")) {
            if (nextCssValueToken(seg, &pos) != null) return null;
            cur_x = start_x;
            cur_y = start_y;
            continue;
        }

        if (std.ascii.eqlIgnoreCase(t0, "line") || std.ascii.eqlIgnoreCase(t0, "move")) {
            const is_move = std.ascii.eqlIgnoreCase(t0, "move");
            const mode_opt = nextCssValueToken(seg, &pos);
            if (mode_opt == null) return null;
            const mode = mode_opt.?;
            let p_toks: [2][]const u8 = ["", ""];
            let p_cnt: usize = 0;
            while (pt := nextCssValueToken(seg, &pos)) {
                if (p_cnt >= 2) return null;
                p_toks[p_cnt] = pt;
                p_cnt += 1;
            }
            if (std.ascii.eqlIgnoreCase(mode, "to")) {
                if (p_cnt == 0) return null;
                let nx = cur_x;
                let ny = cur_y;
                if (!parseClipPosition(p_toks[0], p_toks[1], p_cnt, &nx, &ny)) return null;
                cur_x = nx;
                cur_y = ny;
            } else if (std.ascii.eqlIgnoreCase(mode, "by")) {
                if (p_cnt != 2) return null;
                const dx_opt = LengthPercentageOrAuto.parse(p_toks[0]);
                const dy_opt = LengthPercentageOrAuto.parse(p_toks[1]);
                if (dx_opt == null || dy_opt == null) return null;
                const nx_opt = addClipCoord(cur_x, dx_opt.?);
                const ny_opt = addClipCoord(cur_y, dy_opt.?);
                if (nx_opt == null || ny_opt == null) return null;
                cur_x = nx_opt.?;
                cur_y = ny_opt.?;
            } else {
                return null;
            }
            if (is_move) {
                start_x = cur_x;
                start_y = cur_y;
            }
            if (cp.point_count < 32) {
                cp.points[@as(usize, cp.point_count)] = ClipPolygonPoint { x: cur_x, y: cur_y };
                cp.point_count += 1;
            }
            continue;
        }

        if (std.ascii.eqlIgnoreCase(t0, "hline")) {
            const mode_opt = nextCssValueToken(seg, &pos);
            const val_opt = nextCssValueToken(seg, &pos);
            if (mode_opt == null || val_opt == null) return null;
            if (nextCssValueToken(seg, &pos) != null) return null;
            const mode = mode_opt.?;
            const vtok = val_opt.?;
            if (std.ascii.eqlIgnoreCase(mode, "to")) {
                if (isVerticalPosKeyword(vtok)) return null;
                const vx_opt = parseClipPosToken(vtok);
                if (vx_opt == null) return null;
                cur_x = vx_opt.?;
            } else if (std.ascii.eqlIgnoreCase(mode, "by")) {
                const dx_opt = LengthPercentageOrAuto.parse(vtok);
                if (dx_opt == null) return null;
                const nx_opt = addClipCoord(cur_x, dx_opt.?);
                if (nx_opt == null) return null;
                cur_x = nx_opt.?;
            } else {
                return null;
            }
            if (cp.point_count < 32) {
                cp.points[@as(usize, cp.point_count)] = ClipPolygonPoint { x: cur_x, y: cur_y };
                cp.point_count += 1;
            }
            continue;
        }

        if (std.ascii.eqlIgnoreCase(t0, "vline")) {
            const mode_opt = nextCssValueToken(seg, &pos);
            const val_opt = nextCssValueToken(seg, &pos);
            if (mode_opt == null || val_opt == null) return null;
            if (nextCssValueToken(seg, &pos) != null) return null;
            const mode = mode_opt.?;
            const vtok = val_opt.?;
            if (std.ascii.eqlIgnoreCase(mode, "to")) {
                if (isHorizontalPosKeyword(vtok)) return null;
                const vy_opt = parseClipPosToken(vtok);
                if (vy_opt == null) return null;
                cur_y = vy_opt.?;
            } else if (std.ascii.eqlIgnoreCase(mode, "by")) {
                const dy_opt = LengthPercentageOrAuto.parse(vtok);
                if (dy_opt == null) return null;
                const ny_opt = addClipCoord(cur_y, dy_opt.?);
                if (ny_opt == null) return null;
                cur_y = ny_opt.?;
            } else {
                return null;
            }
            if (cp.point_count < 32) {
                cp.points[@as(usize, cp.point_count)] = ClipPolygonPoint { x: cur_x, y: cur_y };
                cp.point_count += 1;
            }
            continue;
        }

        // Unsupported shape() command
        return null;
    }

    if (cp.point_count < 3) return null;
    return cp;
}

pub fn skipSvgPathSep(d: []const u8, pos: *usize) {
    while (pos.* < d.len) {
        const c = d[pos.*];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == ',') {
            pos.* += 1;
        } else {
            break;
        }
    }
}

pub fn readSvgPathNumber(d: []const u8, pos: *usize): f32? {
    skipSvgPathSep(d, pos);
    if (pos.* >= d.len) return null;
    const start = pos.*;
    if (d[pos.*] == '+' || d[pos.*] == '-') {
        pos.* += 1;
    }
    let has_digit = false;
    while (pos.* < d.len && d[pos.*] >= '0' && d[pos.*] <= '9') {
        has_digit = true;
        pos.* += 1;
    }
    if (pos.* < d.len && d[pos.*] == '.') {
        pos.* += 1;
        while (pos.* < d.len && d[pos.*] >= '0' && d[pos.*] <= '9') {
            has_digit = true;
            pos.* += 1;
        }
    }
    if (!has_digit) {
        pos.* = start;
        return null;
    }
    if (pos.* < d.len && (d[pos.*] == 'e' || d[pos.*] == 'E')) {
        const exp_save = pos.*;
        pos.* += 1;
        if (pos.* < d.len && (d[pos.*] == '+' || d[pos.*] == '-')) {
            pos.* += 1;
        }
        let has_exp = false;
        while (pos.* < d.len && d[pos.*] >= '0' && d[pos.*] <= '9') {
            has_exp = true;
            pos.* += 1;
        }
        if (!has_exp) {
            pos.* = exp_save;
        }
    }
    const num_s = d[start..pos.*];
    const v = std.fmt.parseFloat(f32, num_s) catch return null;
    return v;
}

pub fn parseClipPathFn(inner: []const u8): ClipPath? {
    let cp = ClipPath {
        kind: ClipPathKind.Polygon,
    };
    let s = std.mem.trim(u8, inner, " \t\r\n");
    if (s.len == 0) return null;

    // Optional fill-rule: nonzero, / evenodd,
    if (comma_idx := std.mem.indexOfScalar(u8, s, ',')) {
        const head = std.mem.trim(u8, s[0..comma_idx], " \t\r\n");
        if (std.ascii.eqlIgnoreCase(head, "evenodd")) {
            cp.fill_rule_evenodd = true;
            s = std.mem.trim(u8, s[comma_idx + 1 ..], " \t\r\n");
        } else if (std.ascii.eqlIgnoreCase(head, "nonzero")) {
            cp.fill_rule_evenodd = false;
            s = std.mem.trim(u8, s[comma_idx + 1 ..], " \t\r\n");
        }
    }

    if (s.len < 2) return null;
    const quote = s[0];
    if (quote != '\'' && quote != '"') return null;
    if (s[s.len - 1] != quote) return null;
    const d = s[1 .. s.len - 1];

    let pos: usize = 0;
    let cmd: u8 = 0;
    let cur_x: f32 = 0.0;
    let cur_y: f32 = 0.0;
    let start_x: f32 = 0.0;
    let start_y: f32 = 0.0;

    while (true) {
        skipSvgPathSep(d, &pos);
        if (pos >= d.len) break;
        const c = d[pos];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
            cmd = c;
            pos += 1;
        } else if (cmd == 0) {
            return null;
        }

        if (cmd == 'Z' || cmd == 'z') {
            cur_x = start_x;
            cur_y = start_y;
            cmd = 0;
            continue;
        }

        if (cmd == 'M' || cmd == 'm') {
            const x_opt = readSvgPathNumber(d, &pos);
            const y_opt = readSvgPathNumber(d, &pos);
            if (x_opt == null || y_opt == null) return null;
            if (cmd == 'm') {
                cur_x += x_opt.?;
                cur_y += y_opt.?;
            } else {
                cur_x = x_opt.?;
                cur_y = y_opt.?;
            }
            start_x = cur_x;
            start_y = cur_y;
            if (cp.point_count < 32) {
                cp.points[@as(usize, cp.point_count)] = ClipPolygonPoint {
                    x: LengthPercentageOrAuto { is_auto: false, length: CssLength { value: cur_x, unit: CssUnit.Px } },
                    y: LengthPercentageOrAuto { is_auto: false, length: CssLength { value: cur_y, unit: CssUnit.Px } },
                };
                cp.point_count += 1;
            }
            // Subsequent coordinate pairs after M/m are treated as L/l
            cmd = if (cmd == 'm') 'l' else 'L';
            continue;
        }

        if (cmd == 'L' || cmd == 'l') {
            const x_opt = readSvgPathNumber(d, &pos);
            const y_opt = readSvgPathNumber(d, &pos);
            if (x_opt == null || y_opt == null) return null;
            if (cmd == 'l') {
                cur_x += x_opt.?;
                cur_y += y_opt.?;
            } else {
                cur_x = x_opt.?;
                cur_y = y_opt.?;
            }
            if (cp.point_count < 32) {
                cp.points[@as(usize, cp.point_count)] = ClipPolygonPoint {
                    x: LengthPercentageOrAuto { is_auto: false, length: CssLength { value: cur_x, unit: CssUnit.Px } },
                    y: LengthPercentageOrAuto { is_auto: false, length: CssLength { value: cur_y, unit: CssUnit.Px } },
                };
                cp.point_count += 1;
            }
            continue;
        }

        if (cmd == 'H' || cmd == 'h') {
            const x_opt = readSvgPathNumber(d, &pos);
            if (x_opt == null) return null;
            if (cmd == 'h') {
                cur_x += x_opt.?;
            } else {
                cur_x = x_opt.?;
            }
            if (cp.point_count < 32) {
                cp.points[@as(usize, cp.point_count)] = ClipPolygonPoint {
                    x: LengthPercentageOrAuto { is_auto: false, length: CssLength { value: cur_x, unit: CssUnit.Px } },
                    y: LengthPercentageOrAuto { is_auto: false, length: CssLength { value: cur_y, unit: CssUnit.Px } },
                };
                cp.point_count += 1;
            }
            continue;
        }

        if (cmd == 'V' || cmd == 'v') {
            const y_opt = readSvgPathNumber(d, &pos);
            if (y_opt == null) return null;
            if (cmd == 'v') {
                cur_y += y_opt.?;
            } else {
                cur_y = y_opt.?;
            }
            if (cp.point_count < 32) {
                cp.points[@as(usize, cp.point_count)] = ClipPolygonPoint {
                    x: LengthPercentageOrAuto { is_auto: false, length: CssLength { value: cur_x, unit: CssUnit.Px } },
                    y: LengthPercentageOrAuto { is_auto: false, length: CssLength { value: cur_y, unit: CssUnit.Px } },
                };
                cp.point_count += 1;
            }
            continue;
        }

        // Unsupported SVG path command
        return null;
    }

    if (cp.point_count < 3) return null;
    return cp;
}


pub fn parseClipPathValue(raw: []const u8): ClipPath? {
    let s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len == 0) return null;
    if (std.ascii.eqlIgnoreCase(s, "none")) return ClipPath{};

    let ref_box = ClipRefBox.BorderBox;
    let has_ref_box = false;
    let lead_pos: usize = 0;
    if (first_tok := nextCssValueToken(s, &lead_pos)) {
        if (rb := parseClipRefBox(first_tok)) {
            ref_box = rb;
            has_ref_box = true;
            s = std.mem.trim(u8, s[lead_pos..], " \t\r\n");
        }
    }
    if (s.len == 0 && has_ref_box) {
        return ClipPath {
            kind: ClipPathKind.Box,
            ref_box: ref_box,
        };
    }

    let cp_opt: ClipPath? = null;
    let open_idx: usize = 0;
    let kind_tag: u8 = 0;
    if (std.ascii.startsWithIgnoreCase(s, "shape(")) { open_idx = 5; kind_tag = 1; }
    else if (std.ascii.startsWithIgnoreCase(s, "path(")) { open_idx = 4; kind_tag = 2; }
    else if (std.ascii.startsWithIgnoreCase(s, "polygon(")) { open_idx = 7; kind_tag = 3; }
    else if (std.ascii.startsWithIgnoreCase(s, "circle(")) { open_idx = 6; kind_tag = 4; }
    else if (std.ascii.startsWithIgnoreCase(s, "ellipse(")) { open_idx = 7; kind_tag = 5; }
    else if (std.ascii.startsWithIgnoreCase(s, "xywh(")) { open_idx = 4; kind_tag = 6; }
    else if (std.ascii.startsWithIgnoreCase(s, "rect(")) { open_idx = 4; kind_tag = 7; }
    else return null;

    const close_idx = findClipClosingParen(s, open_idx) ?? return null;
    const tail = std.mem.trim(u8, s[close_idx + 1 ..], " \t\r\n");
    if (tail.len > 0) {
        if (has_ref_box) return null;
        if (rb := parseClipRefBox(tail)) {
            ref_box = rb;
        } else {
            return null;
        }
    }
    const inner = s[open_idx + 1 .. close_idx];
    if (kind_tag == 1) cp_opt = parseClipShape(inner)
    else if (kind_tag == 2) cp_opt = parseClipPathFn(inner)
    else if (kind_tag == 3) cp_opt = parseClipPolygon(inner)
    else if (kind_tag == 4) cp_opt = parseClipCircle(inner)
    else if (kind_tag == 5) cp_opt = parseClipEllipse(inner)
    else if (kind_tag == 6) cp_opt = parseClipXywh(inner)
    else if (kind_tag == 7) cp_opt = parseClipRect(inner);

    if (cp := cp_opt) {
        let cp_mut = cp;
        cp_mut.ref_box = ref_box;
        return cp_mut;
    }
    return null;
}

