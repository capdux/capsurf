// src/js/impl/anim/anim_compose.cp
// WAAPI add/accumulate value composition and keyframe value normalization.

import { OwnedBytes } from "cap:col";
import {
    JSContext,
} from "../../qjs_engine.cp";
import {
    angleToDeg,
    appendSuffix,
    asciiLowerAlloc,
    dupeStr,
    eqlIgnoreCase,
    expandQuadTokens,
    formatAnimNum,
    formatCollapsedQuad,
    formatLinearLengthTerms,
    freeRegisteredPropInfo,
    freeSlice,
    getRegisteredAnimProp,
    isMaskBorderQuadProp,
    linearTermsAdd,
    linearTermsEmpty,
    parseAnimColor,
    parseF64,
    parseLinearLengthTerms,
    parseMaskBorderQuad,
    parseNumberUnitPrefix,
    resToDppx,
    splitTopLevelCommas,
    splitTopLevelSpaces,
    startsWithIgnoreCase,
    timeToSec,
    trimAscii,
} from "./anim_core_values.cp";
import {
    animFormatCalcSize,
    animParseCalcSizeVal,
    formatRgbaString,
    freeTfList,
    getAnimAllowSizeKw,
    isAlphaOrSlashTok,
    isAnimIntrinsicKw,
    isAnimSizingProp,
    parseTfList,
    splitSingleFnCall,
    splitTrailingGeometryBox,
} from "./anim_interp.cp";

fn composeCustomPropToken(
    alloc: std.mem.Allocator,
    ty: []const u8,
    u_val: []const u8,
    k_val: []const u8,
    composite: []const u8,
): ([]u8)? {
    const a = trimAscii(u_val);
    const b = trimAscii(k_val);
    if (std.mem.eql(u8, ty, "<color>")) {
        let c1: [4]f64 = [0.0; 4];
        let c2: [4]f64 = [0.0; 4];
        if (parseAnimColor(a, &c1) && parseAnimColor(b, &c2)) {
            const r = @min(255.0, @max(0.0, @round(c1[0] + c2[0])));
            const g = @min(255.0, @max(0.0, @round(c1[1] + c2[1])));
            const bl = @min(255.0, @max(0.0, @round(c1[2] + c2[2])));
            const al = @min(1.0, @max(0.0, c1[3] + c2[3]));
            return formatRgbaString(alloc, r, g, bl, al);
        }
    }
    if (std.mem.eql(u8, ty, "<angle>")) {
        if (d1 := angleToDeg(a)) {
            if (d2 := angleToDeg(b)) {
                const ns = formatAnimNum(alloc, d1 + d2) ?? return null;
                defer freeSlice(alloc, ns);
                return appendSuffix(alloc, ns, "deg");
            }
        }
    }
    if (std.mem.eql(u8, ty, "<time>")) {
        if (t1 := timeToSec(a)) {
            if (t2 := timeToSec(b)) {
                const ns = formatAnimNum(alloc, t1 + t2) ?? return null;
                defer freeSlice(alloc, ns);
                return appendSuffix(alloc, ns, "s");
            }
        }
    }
    if (std.mem.eql(u8, ty, "<resolution>")) {
        if (r1 := resToDppx(a)) {
            if (r2 := resToDppx(b)) {
                const ns = formatAnimNum(alloc, r1 + r2) ?? return null;
                defer freeSlice(alloc, ns);
                return appendSuffix(alloc, ns, "dppx");
            }
        }
    }
    if (std.mem.eql(u8, ty, "<integer>") || std.mem.eql(u8, ty, "<number>")) {
        if (n1 := parseF64(a)) {
            if (n2 := parseF64(b)) {
                if (std.mem.eql(u8, ty, "<integer>")) {
                    let iv: i64 = @intFromFloat(@floor(n1 + n2 + 0.5));
                    let buf: [64]u8 = [0; 64];
                    const s = std.fmt.bufPrint(&buf, "{d}", .{iv}) catch return null;
                    return dupeStr(alloc, s);
                }
                return formatAnimNum(alloc, n1 + n2);
            }
        }
    }
    if (std.mem.eql(u8, ty, "<length>") || std.mem.eql(u8, ty, "<length-percentage>") || std.mem.eql(u8, ty, "<percentage>")) {
        let t_u = linearTermsEmpty();
        let t_k = linearTermsEmpty();
        if (parseLinearLengthTerms(a, "--x", &t_u) && parseLinearLengthTerms(b, "--x", &t_k)) {
            let sum = linearTermsEmpty();
            let i: usize = 0;
            while (i < t_u.len) : (i += 1) {
                linearTermsAdd(&sum, t_u.items[i].unit[0..@as(usize, t_u.items[i].unit_len)], t_u.items[i].val);
            }
            i = 0;
            while (i < t_k.len) : (i += 1) {
                linearTermsAdd(&sum, t_k.items[i].unit[0..@as(usize, t_k.items[i].unit_len)], t_k.items[i].val);
            }
            return formatLinearLengthTerms(alloc, &sum, false, true);
        }
    }
    if (std.mem.eql(u8, ty, "<transform-list>")) {
        if (std.mem.eql(u8, composite, "accumulate") && !std.mem.eql(u8, a, "none") && !std.mem.eql(u8, b, "none")) {
            let l1 = parseTfList(alloc, a);
            defer freeTfList(alloc, &l1);
            let l2 = parseTfList(alloc, b);
            defer freeTfList(alloc, &l2);
            if (l1.items.len > 0 && l1.items.len == l2.items.len) {
                let buf = OwnedBytes.init(alloc);
                let ok = true;
                let i: usize = 0;
                while (i < l1.items.len) : (i += 1) {
                    if (!eqlIgnoreCase(l1.items[i].fn_name, l2.items[i].fn_name) || l1.items[i].args.items.len != l2.items[i].args.items.len) {
                        ok = false;
                        break;
                    }
                    if (i > 0) * = buf.appendByte(' ') catch {};
                    * = buf.appendSlice(l1.items[i].fn_name) catch {};
                    * = buf.appendByte('(') catch {};
                    const is_scale = startsWithIgnoreCase(l1.items[i].fn_name, "scale");
                    let j: usize = 0;
                    while (j < l1.items[i].args.items.len) : (j += 1) {
                        if (j > 0) * = buf.appendSlice(", ") catch {};
                        let v1: f64 = 0.0;
                        let unit1: []const u8 = "";
                        let c1: usize = 0;
                        let v2: f64 = 0.0;
                        let unit2: []const u8 = "";
                        let c2: usize = 0;
                        const a1 = l1.items[i].args.items[j];
                        const a2 = l2.items[i].args.items[j];
                        if (!parseNumberUnitPrefix(a1, &v1, &unit1, &c1) || c1 != a1.len || !parseNumberUnitPrefix(a2, &v2, &unit2, &c2) || c2 != a2.len || !eqlIgnoreCase(unit1, unit2)) {
                            ok = false;
                            break;
                        }
                        const sum_v = v1 + v2 - (if (is_scale) @as(f64, 1.0) else @as(f64, 0.0));
                        const ns_opt = formatAnimNum(alloc, sum_v);
                        if (ns_opt == null) {
                            ok = false;
                            break;
                        }
                        const ns = ns_opt.?;
                        defer freeSlice(alloc, ns);
                        * = buf.appendSlice(ns) catch {};
                        const low_u_opt = asciiLowerAlloc(alloc, unit1);
                        if (low_u_opt == null) {
                            ok = false;
                            break;
                        }
                        const low_u = low_u_opt.?;
                        defer freeSlice(alloc, low_u);
                        * = buf.appendSlice(low_u) catch {};
                    }
                    if (!ok) break;
                    * = buf.appendByte(')') catch {};
                }
                if (ok) return buf.toOwnedSlice() catch null;
                buf.deinit();
            }
        }
        if (!std.mem.eql(u8, a, "none") && !std.mem.eql(u8, b, "none")) {
            let buf = OwnedBytes.init(alloc);
            * = buf.appendSlice(a) catch {};
            * = buf.appendByte(' ') catch {};
            * = buf.appendSlice(b) catch {};
            return buf.toOwnedSlice() catch null;
        }
        return dupeStr(alloc, if (!std.mem.eql(u8, a, "none")) a else b);
    }
    return dupeStr(alloc, k_val);
}

fn composeLengthOrCalcToken(alloc: std.mem.Allocator, prop: []const u8, ua: []const u8, ka: []const u8): ([]u8)? {
    let vu: f64 = 0.0;
    let uu: []const u8 = "";
    let cu: usize = 0;
    let vk: f64 = 0.0;
    let uk: []const u8 = "";
    let ck: usize = 0;
    if (parseNumberUnitPrefix(ua, &vu, &uu, &cu) && cu == ua.len &&
        parseNumberUnitPrefix(ka, &vk, &uk, &ck) && ck == ka.len &&
        std.mem.eql(u8, uu, uk)) {
        const ns = formatAnimNum(alloc, vu + vk) ?? return null;
        defer freeSlice(alloc, ns);
        return appendSuffix(alloc, ns, uu);
    }
    let t_u = linearTermsEmpty();
    let t_k = linearTermsEmpty();
    if (parseLinearLengthTerms(ua, prop, &t_u) && parseLinearLengthTerms(ka, prop, &t_k)) {
        let sum = linearTermsEmpty();
        let i: usize = 0;
        while (i < t_u.len) : (i += 1) {
            linearTermsAdd(&sum, t_u.items[i].unit[0..@as(usize, t_u.items[i].unit_len)], t_u.items[i].val);
        }
        i = 0;
        while (i < t_k.len) : (i += 1) {
            linearTermsAdd(&sum, t_k.items[i].unit[0..@as(usize, t_k.items[i].unit_len)], t_k.items[i].val);
        }
        return formatLinearLengthTerms(alloc, &sum, false, false);
    }
    return null;
}

fn normPosKeywordPct(tok: []const u8): []const u8 {
    if (eqlIgnoreCase(tok, "left") || eqlIgnoreCase(tok, "top")) return "0%";
    if (eqlIgnoreCase(tok, "center")) return "50%";
    if (eqlIgnoreCase(tok, "right") || eqlIgnoreCase(tok, "bottom")) return "100%";
    return tok;
}

fn splitInsetRound(items: []const []const u8, box_out: *[]const []const u8, round_out: *[]const []const u8, has_round_out: *bool) {
    has_round_out.* = false;
    let i: usize = 0;
    while (i < items.len) : (i += 1) {
        if (eqlIgnoreCase(items[i], "round")) {
            box_out.* = items[0..i];
            round_out.* = items[i + 1 .. items.len];
            has_round_out.* = true;
            return;
        }
    }
    box_out.* = items;
    round_out.* = items[0..0];
}

fn splitRoundSlash(items: []const []const u8, h_out: *[]const []const u8, v_out: *[]const []const u8, has_v_out: *bool) {
    has_v_out.* = false;
    let i: usize = 0;
    while (i < items.len) : (i += 1) {
        if (std.mem.eql(u8, items[i], "/")) {
            h_out.* = items[0..i];
            v_out.* = items[i + 1 .. items.len];
            has_v_out.* = true;
            return;
        }
    }
    h_out.* = items;
    v_out.* = items[0..0];
}

fn composeQuadTokens(
    alloc: std.mem.Allocator,
    prop: []const u8,
    uq: *const [4][]const u8,
    kq: *const [4][]const u8,
    owned_out: *[4][]u8,
    out_q: *[4][]const u8,
): bool {
    let i: usize = 0;
    while (i < 4) : (i += 1) {
        const composed = composeLengthOrCalcToken(alloc, prop, uq[i], kq[i]);
        if (composed == null) {
            let j: usize = 0;
            while (j < i) : (j += 1) freeSlice(alloc, owned_out[j]);
            return false;
        }
        owned_out[i] = composed.?;
        out_q[i] = owned_out[i];
    }
    return true;
}

fn normalizeClipPathPosKeywords(alloc: std.mem.Allocator, val: []const u8): ([]u8)? {
    let shape: []const u8 = val;
    let box: []const u8 = "";
    splitTrailingGeometryBox(val, &shape, &box);
    let fn_name: []const u8 = "";
    let fn_body: []const u8 = "";
    if (!splitSingleFnCall(shape, &fn_name, &fn_body)) return null;
    if (eqlIgnoreCase(fn_name, "polygon")) {
        const body_trim = trimAscii(fn_body);
        if (body_trim.len > 7 && eqlIgnoreCase(body_trim[0..7], "nonzero")) {
            let rest = trimAscii(body_trim[7..]);
            if (rest.len > 0 && rest[0] == ',') {
                rest = trimAscii(rest[1..]);
                let buf = OwnedBytes.init(alloc);
                * = buf.appendSlice("polygon(") catch {};
                * = buf.appendSlice(rest) catch {};
                * = buf.appendByte(')') catch {};
                if (box.len > 0) {
                    if (bl := asciiLowerAlloc(alloc, box)) {
                        defer freeSlice(alloc, bl);
                        * = buf.appendByte(' ') catch {};
                        * = buf.appendSlice(bl) catch {};
                    }
                }
                return buf.toOwnedSlice() catch {
                    buf.deinit();
                    return null;
                };
            }
        }
        return null;
    }
    if (!eqlIgnoreCase(fn_name, "circle") && !eqlIgnoreCase(fn_name, "ellipse")) return null;
    const fn_low = asciiLowerAlloc(alloc, fn_name) ?? return null;
    defer freeSlice(alloc, fn_low);
    let args = splitTopLevelSpaces(alloc, trimAscii(fn_body));
    defer args.deinit();
    if (args.items.len == 0) return null;
    let changed = false;
    let seen_at = false;
    let buf = OwnedBytes.init(alloc);
    * = buf.appendSlice(fn_low) catch {};
    * = buf.appendByte('(') catch {};
    let i: usize = 0;
    while (i < args.items.len) : (i += 1) {
        if (i > 0) * = buf.appendByte(' ') catch {};
        const tok = args.items[i];
        if (eqlIgnoreCase(tok, "at")) {
            seen_at = true;
            * = buf.appendSlice("at") catch {};
            continue;
        }
        if (seen_at) {
            const norm = normPosKeywordPct(tok);
            if (!std.mem.eql(u8, norm, tok)) changed = true;
            * = buf.appendSlice(norm) catch {};
        } else {
            * = buf.appendSlice(tok) catch {};
        }
    }
    if (!changed) {
        buf.deinit();
        return null;
    }
    * = buf.appendByte(')') catch {};
    if (box.len > 0) {
        if (bl := asciiLowerAlloc(alloc, box)) {
            defer freeSlice(alloc, bl);
            * = buf.appendByte(' ') catch {};
            * = buf.appendSlice(bl) catch {};
        }
    }
    return buf.toOwnedSlice() catch {
        buf.deinit();
        return null;
    };
}

fn composeClipPathBasicShape(alloc: std.mem.Allocator, u_val: []const u8, k_val: []const u8): ([]u8)? {
    let u_shape: []const u8 = u_val;
    let k_shape: []const u8 = k_val;
    let u_box: []const u8 = "";
    let k_box: []const u8 = "";
    splitTrailingGeometryBox(u_val, &u_shape, &u_box);
    splitTrailingGeometryBox(k_val, &k_shape, &k_box);
    if (!eqlIgnoreCase(u_box, k_box)) return null;

    let u_fn: []const u8 = "";
    let u_body: []const u8 = "";
    let k_fn: []const u8 = "";
    let k_body: []const u8 = "";
    if (!splitSingleFnCall(u_shape, &u_fn, &u_body) || !splitSingleFnCall(k_shape, &k_fn, &k_body)) return null;
    if (!eqlIgnoreCase(u_fn, k_fn)) return null;

    const fn_low = asciiLowerAlloc(alloc, u_fn) ?? return null;
    defer freeSlice(alloc, fn_low);

    if (std.mem.eql(u8, fn_low, "circle") || std.mem.eql(u8, fn_low, "ellipse")) {
        let ua = splitTopLevelSpaces(alloc, trimAscii(u_body));
        defer ua.deinit();
        let ka = splitTopLevelSpaces(alloc, trimAscii(k_body));
        defer ka.deinit();
        if (ua.items.len == 0 || ua.items.len != ka.items.len) return null;
        let buf = OwnedBytes.init(alloc);
        * = buf.appendSlice(fn_low) catch {};
        * = buf.appendByte('(') catch {};
        let seen_at = false;
        let i: usize = 0;
        while (i < ua.items.len) : (i += 1) {
            if (i > 0) * = buf.appendByte(' ') catch {};
            let t1 = ua.items[i];
            let t2 = ka.items[i];
            if (eqlIgnoreCase(t1, "at") && eqlIgnoreCase(t2, "at")) {
                seen_at = true;
                * = buf.appendSlice("at") catch {};
                continue;
            }
            if (seen_at) {
                t1 = normPosKeywordPct(t1);
                t2 = normPosKeywordPct(t2);
            }
            const c_opt = composeLengthOrCalcToken(alloc, "clip-path", t1, t2);
            if (c_opt == null) {
                buf.deinit();
                return null;
            }
            const c = c_opt.?;
            defer freeSlice(alloc, c);
            * = buf.appendSlice(c) catch {};
        }
        * = buf.appendByte(')') catch {};
        if (u_box.len > 0) {
            if (bl := asciiLowerAlloc(alloc, u_box)) {
                defer freeSlice(alloc, bl);
                * = buf.appendByte(' ') catch {};
                * = buf.appendSlice(bl) catch {};
            }
        }
        return buf.toOwnedSlice() catch {
            buf.deinit();
            return null;
        };
    }

    if (std.mem.eql(u8, fn_low, "inset")) {
        let ua = splitTopLevelSpaces(alloc, trimAscii(u_body));
        defer ua.deinit();
        let ka = splitTopLevelSpaces(alloc, trimAscii(k_body));
        defer ka.deinit();
        let u_box_args: []const []const u8 = ua.items[0..0];
        let u_rnd_args: []const []const u8 = ua.items[0..0];
        let u_has_rnd = false;
        let k_box_args: []const []const u8 = ka.items[0..0];
        let k_rnd_args: []const []const u8 = ka.items[0..0];
        let k_has_rnd = false;
        splitInsetRound(ua.items, &u_box_args, &u_rnd_args, &u_has_rnd);
        splitInsetRound(ka.items, &k_box_args, &k_rnd_args, &k_has_rnd);
        let uq: [4][]const u8 = ["", "", "", ""];
        let kq: [4][]const u8 = ["", "", "", ""];
        if (!expandQuadTokens(u_box_args, &uq) || !expandQuadTokens(k_box_args, &kq)) return null;

        let owned_b: [4][]u8 = ["", "", "", ""];
        let out_b: [4][]const u8 = ["", "", "", ""];
        if (!composeQuadTokens(alloc, "clip-path", &uq, &kq, &owned_b, &out_b)) return null;
        defer {
            freeSlice(alloc, owned_b[0]);
            freeSlice(alloc, owned_b[1]);
            freeSlice(alloc, owned_b[2]);
            freeSlice(alloc, owned_b[3]);
        }
        const b_str = formatCollapsedQuad(alloc, &out_b, false) ?? return null;
        defer freeSlice(alloc, b_str);

        let buf = OwnedBytes.init(alloc);
        * = buf.appendSlice("inset(") catch {};
        * = buf.appendSlice(b_str) catch {};

        if (u_has_rnd || k_has_rnd) {
            const z: [1][]const u8 = ["0px"];
            let uh_args: []const []const u8 = z[0..1];
            let uv_args: []const []const u8 = z[0..1];
            let u_has_v = false;
            if (u_has_rnd && u_rnd_args.len > 0) {
                splitRoundSlash(u_rnd_args, &uh_args, &uv_args, &u_has_v);
            }
            let kh_args: []const []const u8 = z[0..1];
            let kv_args: []const []const u8 = z[0..1];
            let k_has_v = false;
            if (k_has_rnd && k_rnd_args.len > 0) {
                splitRoundSlash(k_rnd_args, &kh_args, &kv_args, &k_has_v);
            }
            let uhq: [4][]const u8 = ["0px", "0px", "0px", "0px"];
            let khq: [4][]const u8 = ["0px", "0px", "0px", "0px"];
            if (!expandQuadTokens(uh_args, &uhq) || !expandQuadTokens(kh_args, &khq)) {
                buf.deinit();
                return null;
            }
            let owned_h: [4][]u8 = ["", "", "", ""];
            let out_h: [4][]const u8 = ["", "", "", ""];
            if (!composeQuadTokens(alloc, "clip-path", &uhq, &khq, &owned_h, &out_h)) {
                buf.deinit();
                return null;
            }
            defer {
                freeSlice(alloc, owned_h[0]);
                freeSlice(alloc, owned_h[1]);
                freeSlice(alloc, owned_h[2]);
                freeSlice(alloc, owned_h[3]);
            }
            const h_str_opt = formatCollapsedQuad(alloc, &out_h, false);
            if (h_str_opt == null) {
                buf.deinit();
                return null;
            }
            const h_str = h_str_opt.?;
            defer freeSlice(alloc, h_str);
            * = buf.appendSlice(" round ") catch {};
            * = buf.appendSlice(h_str) catch {};

            if (u_has_v || k_has_v) {
                let uvq: [4][]const u8 = ["0px", "0px", "0px", "0px"];
                let kvq: [4][]const u8 = ["0px", "0px", "0px", "0px"];
                if (!expandQuadTokens(if (u_has_v) uv_args else uh_args, &uvq) ||
                    !expandQuadTokens(if (k_has_v) kv_args else kh_args, &kvq)) {
                    buf.deinit();
                    return null;
                }
                let owned_v: [4][]u8 = ["", "", "", ""];
                let out_v: [4][]const u8 = ["", "", "", ""];
                if (!composeQuadTokens(alloc, "clip-path", &uvq, &kvq, &owned_v, &out_v)) {
                    buf.deinit();
                    return null;
                }
                defer {
                    freeSlice(alloc, owned_v[0]);
                    freeSlice(alloc, owned_v[1]);
                    freeSlice(alloc, owned_v[2]);
                    freeSlice(alloc, owned_v[3]);
                }
                const v_str_opt = formatCollapsedQuad(alloc, &out_v, false);
                if (v_str_opt == null) {
                    buf.deinit();
                    return null;
                }
                const v_str = v_str_opt.?;
                defer freeSlice(alloc, v_str);
                * = buf.appendSlice(" / ") catch {};
                * = buf.appendSlice(v_str) catch {};
            }
        }
        * = buf.appendByte(')') catch {};
        if (u_box.len > 0) {
            if (bl := asciiLowerAlloc(alloc, u_box)) {
                defer freeSlice(alloc, bl);
                * = buf.appendByte(' ') catch {};
                * = buf.appendSlice(bl) catch {};
            }
        }
        return buf.toOwnedSlice() catch {
            buf.deinit();
            return null;
        };
    }

    if (std.mem.eql(u8, fn_low, "polygon")) {
        let s1 = splitTopLevelCommas(alloc, trimAscii(u_body));
        defer s1.deinit();
        let s2 = splitTopLevelCommas(alloc, trimAscii(k_body));
        defer s2.deinit();
        if (s1.items.len == 0 || s1.items.len != s2.items.len) return null;
        let buf = OwnedBytes.init(alloc);
        * = buf.appendSlice("polygon(") catch {};
        let si: usize = 0;
        while (si < s1.items.len) : (si += 1) {
            if (si > 0) * = buf.appendSlice(", ") catch {};
            let a1 = splitTopLevelSpaces(alloc, trimAscii(s1.items[si]));
            defer a1.deinit();
            let a2 = splitTopLevelSpaces(alloc, trimAscii(s2.items[si]));
            defer a2.deinit();
            if (a1.items.len == 0 || a1.items.len != a2.items.len) {
                buf.deinit();
                return null;
            }
            let idx: usize = 0;
            while (idx < a1.items.len) : (idx += 1) {
                if (idx > 0) * = buf.appendByte(' ') catch {};
                const t1 = a1.items[idx];
                const t2 = a2.items[idx];
                if (eqlIgnoreCase(t1, t2) && isAlphaOrSlashTok(t1)) {
                    const tl_opt = asciiLowerAlloc(alloc, t1);
                    if (tl_opt == null) {
                        buf.deinit();
                        return null;
                    }
                    const tl = tl_opt.?;
                    defer freeSlice(alloc, tl);
                    * = buf.appendSlice(tl) catch {};
                    continue;
                }
                const c_opt = composeLengthOrCalcToken(alloc, "clip-path", t1, t2);
                if (c_opt == null) {
                    buf.deinit();
                    return null;
                }
                const c = c_opt.?;
                defer freeSlice(alloc, c);
                * = buf.appendSlice(c) catch {};
            }
        }
        * = buf.appendByte(')') catch {};
        if (u_box.len > 0) {
            if (bl := asciiLowerAlloc(alloc, u_box)) {
                defer freeSlice(alloc, bl);
                * = buf.appendByte(' ') catch {};
                * = buf.appendSlice(bl) catch {};
            }
        }
        return buf.toOwnedSlice() catch {
            buf.deinit();
            return null;
        };
    }

    return null;
}

pub fn composeAnimValue(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    prop: []const u8,
    underlying_opt: ([]const u8)?,
    keyframe_opt: ([]const u8)?,
    composite: []const u8,
): ([]u8)? {
    if (keyframe_opt == null) {
        if (u := underlying_opt) return dupeStr(alloc, u);
        return null;
    }
    const k_val = keyframe_opt.?;
    if (composite.len == 0 || std.mem.eql(u8, composite, "replace")) {
        return dupeStr(alloc, k_val);
    }
    if (std.mem.eql(u8, composite, "add") || std.mem.eql(u8, composite, "accumulate")) {
        const u_val = underlying_opt ?? return dupeStr(alloc, k_val);
        if (std.mem.startsWith(u8, prop, "--")) {
            if (reg_info := getRegisteredAnimProp(ctx, alloc, prop)) {
                let info = reg_info;
                defer freeRegisteredPropInfo(alloc, &info);
                const syn = trimAscii(info.syntax);
                if (syn.len > 0 && !std.mem.eql(u8, syn, "*")) {
                    if (syn[syn.len - 1] == '#') {
                        const base_ty = trimAscii(syn[0 .. syn.len - 1]);
                        let u_list = splitTopLevelCommas(alloc, u_val);
                        defer u_list.deinit();
                        let k_list = splitTopLevelCommas(alloc, k_val);
                        defer k_list.deinit();
                        if (u_list.items.len == k_list.items.len && u_list.items.len > 0) {
                            let buf = OwnedBytes.init(alloc);
                            let idx: usize = 0;
                            while (idx < u_list.items.len) : (idx += 1) {
                                if (idx > 0) * = buf.appendSlice(", ") catch {};
                                const tok = composeCustomPropToken(alloc, base_ty, u_list.items[idx], k_list.items[idx], composite) ?? continue;
                                defer freeSlice(alloc, tok);
                                * = buf.appendSlice(tok) catch {};
                            }
                            return buf.toOwnedSlice() catch null;
                        }
                    } else if (syn[syn.len - 1] == '+') {
                        const base_ty = trimAscii(syn[0 .. syn.len - 1]);
                        let u_list = splitTopLevelSpaces(alloc, trimAscii(u_val));
                        defer u_list.deinit();
                        let k_list = splitTopLevelSpaces(alloc, trimAscii(k_val));
                        defer k_list.deinit();
                        if (u_list.items.len == k_list.items.len && u_list.items.len > 0) {
                            let buf = OwnedBytes.init(alloc);
                            let idx: usize = 0;
                            while (idx < u_list.items.len) : (idx += 1) {
                                if (idx > 0) * = buf.appendByte(' ') catch {};
                                const tok = composeCustomPropToken(alloc, base_ty, u_list.items[idx], k_list.items[idx], composite) ?? continue;
                                defer freeSlice(alloc, tok);
                                * = buf.appendSlice(tok) catch {};
                            }
                            return buf.toOwnedSlice() catch null;
                        }
                    } else {
                        return composeCustomPropToken(alloc, syn, u_val, k_val, composite);
                    }
                }
            }
        }
        if (isAnimSizingProp(prop)) {
            const ut = trimAscii(u_val);
            const kt = trimAscii(k_val);
            const u_cs = startsWithIgnoreCase(ut, "calc-size(");
            const k_cs = startsWithIgnoreCase(kt, "calc-size(");
            const u_kw = isAnimIntrinsicKw(ut);
            const k_kw = isAnimIntrinsicKw(kt);
            if (u_cs || k_cs || (getAnimAllowSizeKw() && (u_kw || k_kw))) {
                const eff_kw = getAnimAllowSizeKw() || u_cs || k_cs;
                const uv = animParseCalcSizeVal(ut, eff_kw);
                const kv = animParseCalcSizeVal(kt, eff_kw);
                if (uv.ok && kv.ok && (eqlIgnoreCase(uv.basis, kv.basis) || eqlIgnoreCase(uv.basis, "any") || eqlIgnoreCase(kv.basis, "any"))) {
                    const res_basis = if (eqlIgnoreCase(uv.basis, "any")) kv.basis else uv.basis;
                    return animFormatCalcSize(
                        alloc,
                        res_basis,
                        uv.has_pct || kv.has_pct,
                        uv.pct + kv.pct,
                        uv.has_px || kv.has_px,
                        uv.px + kv.px,
                        uv.has_size || kv.has_size,
                        uv.size_coeff + kv.size_coeff,
                    );
                }
                return dupeStr(alloc, k_val);
            }
        }
        if (std.mem.eql(u8, prop, "clip-path")) {
            if (cp_out := composeClipPathBasicShape(alloc, u_val, k_val)) {
                return cp_out;
            }
            if (norm_out := normalizeClipPathPosKeywords(alloc, k_val)) {
                return norm_out;
            }
            return dupeStr(alloc, k_val);
        }
        if (isMaskBorderQuadProp(prop)) {
            let uq: [4][]const u8 = ["", "", "", ""];
            let kq: [4][]const u8 = ["", "", "", ""];
            let u_fill = false;
            let k_fill = false;
            if (parseMaskBorderQuad(alloc, prop, u_val, &uq, &u_fill) &&
                parseMaskBorderQuad(alloc, prop, k_val, &kq, &k_fill) &&
                u_fill == k_fill) {
                let owned: [4][]u8 = ["", "", "", ""];
                let out_q: [4][]const u8 = ["", "", "", ""];
                let all_ok = true;
                let qi: usize = 0;
                while (qi < 4) : (qi += 1) {
                    let vu: f64 = 0.0;
                    let uu: []const u8 = "";
                    let cu: usize = 0;
                    let vk: f64 = 0.0;
                    let uk: []const u8 = "";
                    let ck: usize = 0;
                    if (!parseNumberUnitPrefix(uq[qi], &vu, &uu, &cu) || cu != uq[qi].len ||
                        !parseNumberUnitPrefix(kq[qi], &vk, &uk, &ck) || ck != kq[qi].len ||
                        !std.mem.eql(u8, uu, uk)) {
                        all_ok = false;
                        break;
                    }
                    const ns_opt = formatAnimNum(alloc, vu + vk);
                    if (ns_opt == null) {
                        all_ok = false;
                        break;
                    }
                    const ns = ns_opt.?;
                    defer freeSlice(alloc, ns);
                    const full_opt = appendSuffix(alloc, ns, uu);
                    if (full_opt == null) {
                        all_ok = false;
                        break;
                    }
                    owned[qi] = full_opt.?;
                    out_q[qi] = owned[qi];
                }
                if (all_ok) {
                    defer {
                        freeSlice(alloc, owned[0]);
                        freeSlice(alloc, owned[1]);
                        freeSlice(alloc, owned[2]);
                        freeSlice(alloc, owned[3]);
                    }
                    return formatCollapsedQuad(alloc, &out_q, u_fill);
                }
                let j: usize = 0;
                while (j < qi) : (j += 1) freeSlice(alloc, owned[j]);
            }
            return dupeStr(alloc, k_val);
        }
        let u_fn: []const u8 = "";
        let u_body: []const u8 = "";
        let k_fn: []const u8 = "";
        let k_body: []const u8 = "";
        if (std.mem.eql(u8, prop, "clip") && splitSingleFnCall(u_val, &u_fn, &u_body) && splitSingleFnCall(k_val, &k_fn, &k_body)) {
            if (eqlIgnoreCase(u_fn, "rect") && eqlIgnoreCase(k_fn, "rect")) {
                let u_args = splitTopLevelSpaces(alloc, trimAscii(u_body));
                defer u_args.deinit();
                let k_args = splitTopLevelSpaces(alloc, trimAscii(k_body));
                defer k_args.deinit();
                if (u_args.items.len == 4 && k_args.items.len == 4) {
                    let buf = OwnedBytes.init(alloc);
                    * = buf.appendSlice("rect(") catch {};
                    let all_ok = true;
                    let idx: usize = 0;
                    while (idx < 4) : (idx += 1) {
                        if (idx > 0) * = buf.appendByte(' ') catch {};
                        const ua = u_args.items[idx];
                        const ka = k_args.items[idx];
                        if (eqlIgnoreCase(ua, "auto") && eqlIgnoreCase(ka, "auto")) {
                            * = buf.appendSlice("auto") catch {};
                            continue;
                        }
                        let vu: f64 = 0.0;
                        let uu: []const u8 = "";
                        let cu: usize = 0;
                        let vk: f64 = 0.0;
                        let uk: []const u8 = "";
                        let ck: usize = 0;
                        if (!parseNumberUnitPrefix(ua, &vu, &uu, &cu) || cu != ua.len ||
                            !parseNumberUnitPrefix(ka, &vk, &uk, &ck) || ck != ka.len ||
                            !std.mem.eql(u8, uu, uk)) {
                            all_ok = false;
                            break;
                        }
                        const ns_opt = formatAnimNum(alloc, vu + vk);
                        if (ns_opt == null) {
                            all_ok = false;
                            break;
                        }
                        const ns = ns_opt.?;
                        defer freeSlice(alloc, ns);
                        * = buf.appendSlice(ns) catch {};
                        * = buf.appendSlice(uu) catch {};
                    }
                    if (all_ok) {
                        * = buf.appendByte(')') catch {};
                        return buf.toOwnedSlice() catch null;
                    }
                    buf.deinit();
                    return dupeStr(alloc, k_val);
                }
            }
        }
        let t_u = linearTermsEmpty();
        let t_k = linearTermsEmpty();
        if (parseLinearLengthTerms(u_val, prop, &t_u) && parseLinearLengthTerms(k_val, prop, &t_k)) {
            let sum = linearTermsEmpty();
            let i: usize = 0;
            while (i < t_u.len) : (i += 1) {
                linearTermsAdd(&sum, t_u.items[i].unit[0..@as(usize, t_u.items[i].unit_len)], t_u.items[i].val);
            }
            i = 0;
            while (i < t_k.len) : (i += 1) {
                linearTermsAdd(&sum, t_k.items[i].unit[0..@as(usize, t_k.items[i].unit_len)], t_k.items[i].val);
            }
            return formatLinearLengthTerms(alloc, &sum, false, false);
        }
        if (n_u := parseF64(u_val)) {
            if (n_k := parseF64(k_val)) {
                return formatAnimNum(alloc, n_u + n_k);
            }
        }
    }
    return dupeStr(alloc, k_val);
}
