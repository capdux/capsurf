// src/js/impl/anim/anim_interp.cp
// CSS & WAAPI property interpolation (calc-size, transform, clip-path, filter,
// shadow, color, font-palette/variation-settings, registered custom properties).

import { OwnedBytes, ManagedVec } from "cap:col";
import {
    CssMathInterpOptions,
    canInterpolateCalcSize,
    interpolateCalcSize,
    interpolateCalcStringWithOptions,
} from "cap:css";
import {
    JSContext,
    JSValue,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_FreeValue,
    JS_Call,
    JS_IsFunction,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    jsNull,
    jsUndefined,
    jsFloat,
    jsIsException,
} from "../../qjs_engine.cp";
import {
    angleToDeg,
    animHasViewport,
    animViewportUnitScale,
    appendSuffix,
    asciiLowerAlloc,
    clearPendingException,
    dupeStr,
    emptyMutU8,
    eqlIgnoreCase,
    fontStretchToPct,
    fontStyleToObliqueDeg,
    formatAnimNum,
    formatCollapsedQuad,
    formatLinearLengthTerms,
    formatLinearLengthTermsOpt,
    freeRegisteredPropInfo,
    freeSlice,
    getRegisteredAnimProp,
    isAsciiSpace,
    isMaskBorderQuadProp,
    jsValToDupeStr,
    lengthToPx,
    linearTermsAdd,
    linearTermsEmpty,
    linearTermsGet,
    linearTermsHas,
    mapGetStr,
    mapSetStr,
    newJsStr,
    parseAnimColor,
    parseF64,
    parseLinearLengthTerms,
    parseMaskBorderQuad,
    parseNumberUnitPrefix,
    parsePctOnly,
    resToDppx,
    resolveAnimCalcInValue,
    resolveVarString,
    splitTopLevelCommas,
    splitTopLevelSpaces,
    startsWithIgnoreCase,
    timeToSec,
    trimAscii,
} from "./anim_core_values.cp";

fn parsePaletteMixArg(alloc: std.mem.Allocator, raw_arg: []const u8, name_out: *[]const u8, pct_out: *f64, has_pct_out: *bool): bool {
    let toks = splitTopLevelSpaces(alloc, trimAscii(raw_arg));
    defer toks.deinit();
    if (toks.items.len == 1) {
        name_out.* = toks.items[0];
        has_pct_out.* = false;
        return true;
    }
    if (toks.items.len == 2) {
        if (p1 := parsePctOnly(toks.items[1])) {
            name_out.* = toks.items[0];
            pct_out.* = p1;
            has_pct_out.* = true;
            return true;
        }
        if (p0 := parsePctOnly(toks.items[0])) {
            name_out.* = toks.items[1];
            pct_out.* = p0;
            has_pct_out.* = true;
            return true;
        }
    }
    return false;
}

fn normalizePaletteMixStr(alloc: std.mem.Allocator, val: []const u8): ([]u8)? {
    const s = trimAscii(val);
    if (s.len < 13 || !startsWithIgnoreCase(s, "palette-mix(") || s[s.len - 1] != ')') {
        return dupeStr(alloc, s);
    }
    const inner = s[12 .. s.len - 1];
    let parts = splitTopLevelCommas(alloc, inner);
    defer parts.deinit();
    if (parts.items.len != 3) return dupeStr(alloc, s);
    const cs = trimAscii(parts.items[0]);
    let n1: []const u8 = "";
    let p1: f64 = 0.0;
    let has_p1: bool = false;
    let n2: []const u8 = "";
    let p2: f64 = 0.0;
    let has_p2: bool = false;
    if (!parsePaletteMixArg(alloc, parts.items[1], &n1, &p1, &has_p1) || !parsePaletteMixArg(alloc, parts.items[2], &n2, &p2, &has_p2)) {
        return dupeStr(alloc, s);
    }
    let eff_p1: f64 = 50.0;
    let eff_p2: f64 = 50.0;
    if (has_p1 && has_p2) {
        eff_p1 = p1;
        eff_p2 = p2;
    } else if (has_p1) {
        eff_p1 = p1;
        eff_p2 = 100.0 - eff_p1;
    } else if (has_p2) {
        eff_p2 = p2;
        eff_p1 = 100.0 - eff_p2;
    }
    const p1_s = formatAnimNum(alloc, eff_p1) ?? return dupeStr(alloc, s);
    defer freeSlice(alloc, p1_s);
    const p2_s = formatAnimNum(alloc, eff_p2) ?? return dupeStr(alloc, s);
    defer freeSlice(alloc, p2_s);
    let buf = OwnedBytes.init(alloc);
    * = buf.appendSlice("palette-mix(") catch {};
    * = buf.appendSlice(cs) catch {};
    * = buf.appendSlice(", ") catch {};
    * = buf.appendSlice(n1) catch {};
    * = buf.appendByte(' ') catch {};
    * = buf.appendSlice(p1_s) catch {};
    * = buf.appendSlice("%, ") catch {};
    * = buf.appendSlice(n2) catch {};
    * = buf.appendByte(' ') catch {};
    * = buf.appendSlice(p2_s) catch {};
    * = buf.appendSlice("%)") catch {};
    return buf.toOwnedSlice() catch null;
}

fn interpolateFontPalette(alloc: std.mem.Allocator, from_val: []const u8, to_val: []const u8, p: f64): ([]u8)? {
    const na = normalizePaletteMixStr(alloc, from_val) ?? return null;
    defer freeSlice(alloc, na);
    const nb = normalizePaletteMixStr(alloc, to_val) ?? return null;
    defer freeSlice(alloc, nb);
    if (p <= 0.0 || eqlIgnoreCase(na, nb)) return dupeStr(alloc, na);
    if (p >= 1.0) return dupeStr(alloc, nb);
    let buf = OwnedBytes.init(alloc);
    * = buf.appendSlice("palette-mix(in oklab, ") catch {};
    * = buf.appendSlice(na) catch {};
    if (@abs(p - 0.5) >= 1e-6) {
        const p1_s_opt = formatAnimNum(alloc, (1.0 - p) * 100.0);
        if (p1_s_opt == null) {
            buf.deinit();
            return null;
        }
        const p1_s = p1_s_opt.?;
        defer freeSlice(alloc, p1_s);
        * = buf.appendByte(' ') catch {};
        * = buf.appendSlice(p1_s) catch {};
        * = buf.appendByte('%') catch {};
    }
    * = buf.appendSlice(", ") catch {};
    * = buf.appendSlice(nb) catch {};
    if (@abs(p - 0.5) >= 1e-6) {
        const p2_s_opt = formatAnimNum(alloc, p * 100.0);
        if (p2_s_opt == null) {
            buf.deinit();
            return null;
        }
        const p2_s = p2_s_opt.?;
        defer freeSlice(alloc, p2_s);
        * = buf.appendByte(' ') catch {};
        * = buf.appendSlice(p2_s) catch {};
        * = buf.appendByte('%') catch {};
    }
    * = buf.appendByte(')') catch {};
    return buf.toOwnedSlice() catch null;
}

struct FontVarAxis {
    tag: [4]u8,
    val: f64,
}

fn parseFontVariationAxes(alloc: std.mem.Allocator, raw: []const u8): ManagedVec<FontVarAxis>? {
    const s = trimAscii(raw);
    if (s.len == 0 || eqlIgnoreCase(s, "normal")) return null;
    let parts = splitTopLevelCommas(alloc, s);
    defer parts.deinit();
    if (parts.items.len == 0) return null;
    let out = ManagedVec<FontVarAxis>.init(alloc);
    for (part of parts.items) {
        let toks = splitTopLevelSpaces(alloc, trimAscii(part));
        defer toks.deinit();
        if (toks.items.len != 2) {
            out.deinit();
            return null;
        }
        const t = toks.items[0];
        if (t.len != 6 || (t[0] != '\'' && t[0] != '"') || t[5] != t[0]) {
            out.deinit();
            return null;
        }
        const v_opt = parseF64(toks.items[1]);
        if (v_opt == null) {
            out.deinit();
            return null;
        }
        let axis = FontVarAxis{ tag: [0, 0, 0, 0], val: v_opt.? };
        axis.tag[0] = t[1];
        axis.tag[1] = t[2];
        axis.tag[2] = t[3];
        axis.tag[3] = t[4];
        out.push(axis) catch {
            out.deinit();
            return null;
        };
    }
    return out;
}

fn interpolateFontVariationSettings(alloc: std.mem.Allocator, from_val: []const u8, to_val: []const u8, p: f64): ([]u8)? {
    let a1 = parseFontVariationAxes(alloc, from_val) ?? return null;
    defer a1.deinit();
    let a2 = parseFontVariationAxes(alloc, to_val) ?? return null;
    defer a2.deinit();
    if (a1.items.len == 0 || a1.items.len != a2.items.len) return null;
    let buf = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < a1.items.len) : (i += 1) {
        let match_idx: usize? = null;
        let j: usize = 0;
        while (j < a2.items.len) : (j += 1) {
            if (std.mem.eql(u8, &a1.items[i].tag, &a2.items[j].tag)) {
                match_idx = j;
                break;
            }
        }
        if (match_idx == null) {
            buf.deinit();
            return null;
        }
        const v = a1.items[i].val + (a2.items[match_idx.?].val - a1.items[i].val) * p;
        const ns_opt = formatAnimNum(alloc, v);
        if (ns_opt == null) {
            buf.deinit();
            return null;
        }
        const ns = ns_opt.?;
        defer freeSlice(alloc, ns);
        if (i > 0) * = buf.appendSlice(", ") catch {};
        * = buf.appendByte('"') catch {};
        * = buf.appendSlice(&a1.items[i].tag) catch {};
        * = buf.appendSlice("\" ") catch {};
        * = buf.appendSlice(ns) catch {};
    }
    return buf.toOwnedSlice() catch null;
}

fn canonicalizeRegisteredTokenAlloc(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    ty: []const u8,
    raw: []const u8,
    fs_px: f64,
): ([]u8)? {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_canonicalizeRegisteredPropVal") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return null;

    const js_syn = newJsStr(ctx, ty);
    defer JS_FreeValue(ctx, js_syn);
    const js_raw = newJsStr(ctx, raw);
    defer JS_FreeValue(ctx, js_raw);
    const js_fs = jsFloat(fs_px);
    let args: [5]JSValue = [js_syn, js_raw, js_fs, jsUndefined(), jsUndefined()];
    const res = unsafe { JS_Call(ctx, fn_val, global, 5, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, res);
    if (res.tag != JS_TAG_STRING) return null;
    const out = jsValToDupeStr(ctx, res, alloc) ?? return null;
    if (out.len == 0) {
        freeSlice(alloc, out);
        return null;
    }
    return out;
}

fn interpolateCustomPropToken(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    ty: []const u8,
    from_val: []const u8,
    to_val: []const u8,
    p: f64,
    fs_px: f64,
): ([]u8)? {
    const a = trimAscii(from_val);
    const b = trimAscii(to_val);
    if (std.mem.eql(u8, ty, "<color>")) {
        if (p <= 1.0e-9 && startsWithIgnoreCase(a, "color(srgb ") && a.len >= 13 && a[a.len - 1] == ')' &&
            std.mem.indexOf(u8, a, "var(") == null &&
            std.mem.indexOf(u8, a, "from ") == null)
        {
            if (std.mem.indexOf(u8, a, "calc(") == null) {
                return dupeStr(alloc, a);
            }
            if (resolved := resolveAnimCalcInValue(ctx, alloc, a, fs_px)) {
                if (std.mem.indexOf(u8, resolved, "calc(") == null) {
                    return resolved;
                }
                freeSlice(alloc, resolved);
            }
        }
        if (p >= 1.0 - 1.0e-9 && startsWithIgnoreCase(b, "color(srgb ") && b.len >= 13 && b[b.len - 1] == ')' &&
            std.mem.indexOf(u8, b, "var(") == null &&
            std.mem.indexOf(u8, b, "from ") == null)
        {
            if (std.mem.indexOf(u8, b, "calc(") == null) {
                return dupeStr(alloc, b);
            }
            if (resolved := resolveAnimCalcInValue(ctx, alloc, b, fs_px)) {
                if (std.mem.indexOf(u8, resolved, "calc(") == null) {
                    return resolved;
                }
                freeSlice(alloc, resolved);
            }
        }
        return interpolateAnimValue(ctx, alloc, "color", a, b, p, fs_px);
    }
    if (std.mem.eql(u8, ty, "<transform-function>") || std.mem.eql(u8, ty, "<transform-list>")) {
        return interpolateAnimValue(ctx, alloc, "transform", a, b, p, fs_px);
    }
    let a_canon_opt: ([]u8)? = null;
    let b_canon_opt: ([]u8)? = null;
    defer {
        if (ac := a_canon_opt) freeSlice(alloc, ac);
        if (bc := b_canon_opt) freeSlice(alloc, bc);
    }
    if (std.mem.indexOfScalar(u8, a, '(') != null) {
        a_canon_opt = canonicalizeRegisteredTokenAlloc(ctx, alloc, ty, a, fs_px);
    }
    if (std.mem.indexOfScalar(u8, b, '(') != null) {
        b_canon_opt = canonicalizeRegisteredTokenAlloc(ctx, alloc, ty, b, fs_px);
    }
    let ca: []const u8 = a;
    if (ac := a_canon_opt) ca = ac;
    let cb: []const u8 = b;
    if (bc := b_canon_opt) cb = bc;
    if (std.mem.eql(u8, ty, "<number>") || std.mem.eql(u8, ty, "<integer>")) {
        if (n1 := parseF64(ca)) {
            if (n2 := parseF64(cb)) {
                const v = n1 + (n2 - n1) * p;
                if (std.mem.eql(u8, ty, "<integer>")) {
                    let iv: i64 = @intFromFloat(@floor(v + 0.5));
                    let buf: [64]u8 = [0; 64];
                    const s = std.fmt.bufPrint(&buf, "{d}", .{iv}) catch return null;
                    return dupeStr(alloc, s);
                }
                return formatAnimNum(alloc, v);
            }
        }
    }
    if (std.mem.eql(u8, ty, "<percentage>")) {
        if (p1 := parsePctOnly(ca)) {
            if (p2 := parsePctOnly(cb)) {
                const ns = formatAnimNum(alloc, p1 + (p2 - p1) * p) ?? return null;
                defer freeSlice(alloc, ns);
                return appendSuffix(alloc, ns, "%");
            }
        }
    }
    if (std.mem.eql(u8, ty, "<angle>")) {
        if (d1 := angleToDeg(ca)) {
            if (d2 := angleToDeg(cb)) {
                const ns = formatAnimNum(alloc, d1 + (d2 - d1) * p) ?? return null;
                defer freeSlice(alloc, ns);
                return appendSuffix(alloc, ns, "deg");
            }
        }
    }
    if (std.mem.eql(u8, ty, "<time>")) {
        if (t1 := timeToSec(ca)) {
            if (t2 := timeToSec(cb)) {
                const ns = formatAnimNum(alloc, t1 + (t2 - t1) * p) ?? return null;
                defer freeSlice(alloc, ns);
                return appendSuffix(alloc, ns, "s");
            }
        }
    }
    if (std.mem.eql(u8, ty, "<resolution>")) {
        if (r1 := resToDppx(ca)) {
            if (r2 := resToDppx(cb)) {
                const ns = formatAnimNum(alloc, r1 + (r2 - r1) * p) ?? return null;
                defer freeSlice(alloc, ns);
                return appendSuffix(alloc, ns, "dppx");
            }
        }
    }
    if (std.mem.eql(u8, ty, "<length>") || std.mem.eql(u8, ty, "<length-percentage>")) {
        if (p1 := parsePctOnly(ca)) {
            if (p2 := parsePctOnly(cb)) {
                const ns = formatAnimNum(alloc, p1 + (p2 - p1) * p) ?? return null;
                defer freeSlice(alloc, ns);
                return appendSuffix(alloc, ns, "%");
            }
        }
        if (l1 := lengthToPx(ca, fs_px)) {
            if (l2 := lengthToPx(cb, fs_px)) {
                const ns = formatAnimNum(alloc, l1 + (l2 - l1) * p) ?? return null;
                defer freeSlice(alloc, ns);
                return appendSuffix(alloc, ns, "px");
            }
        }
        let t_a = linearTermsEmpty();
        let t_b = linearTermsEmpty();
        if (parseLinearLengthTerms(ca, "--x", &t_a) && parseLinearLengthTerms(cb, "--x", &t_b)) {
            let mixed = linearTermsEmpty();
            let i: usize = 0;
            while (i < t_a.len) : (i += 1) {
                const u = t_a.items[i].unit[0..@as(usize, t_a.items[i].unit_len)];
                const v = t_a.items[i].val * (1.0 - p) + linearTermsGet(&t_b, u) * p;
                if (@abs(v) > 1e-9 || (t_a.len == 1 && t_b.len <= 1)) linearTermsAdd(&mixed, u, v);
            }
            i = 0;
            while (i < t_b.len) : (i += 1) {
                const u = t_b.items[i].unit[0..@as(usize, t_b.items[i].unit_len)];
                if (!linearTermsHas(&t_a, u)) {
                    const v = t_b.items[i].val * p;
                    if (@abs(v) > 1e-9) linearTermsAdd(&mixed, u, v);
                }
            }
            if (mixed.len == 0) linearTermsAdd(&mixed, "px", 0.0);
            return formatLinearLengthTerms(alloc, &mixed, false, true);
        }
    }
    return dupeStr(alloc, if (p < 0.5) ca else cb);
}

fn normTfName(alloc: std.mem.Allocator, name: []const u8): ([]u8)? {
    if (eqlIgnoreCase(name, "translatex")) return dupeStr(alloc, "translateX");
    if (eqlIgnoreCase(name, "translatey")) return dupeStr(alloc, "translateY");
    if (eqlIgnoreCase(name, "translatez")) return dupeStr(alloc, "translateZ");
    if (eqlIgnoreCase(name, "scalex")) return dupeStr(alloc, "scaleX");
    if (eqlIgnoreCase(name, "scaley")) return dupeStr(alloc, "scaleY");
    if (eqlIgnoreCase(name, "scalez")) return dupeStr(alloc, "scaleZ");
    if (eqlIgnoreCase(name, "rotatex")) return dupeStr(alloc, "rotateX");
    if (eqlIgnoreCase(name, "rotatey")) return dupeStr(alloc, "rotateY");
    if (eqlIgnoreCase(name, "rotatez")) return dupeStr(alloc, "rotateZ");
    if (eqlIgnoreCase(name, "skewx")) return dupeStr(alloc, "skewX");
    if (eqlIgnoreCase(name, "skewy")) return dupeStr(alloc, "skewY");
    return asciiLowerAlloc(alloc, name);
}

struct TfItem {
    fn_name: []u8,
    args: ManagedVec<[]u8>,
}

pub fn freeTfList(alloc: std.mem.Allocator, list: *ManagedVec<TfItem>) {
    for (*it of list.items) {
        freeSlice(alloc, it.fn_name);
        for (a of it.args.items) freeSlice(alloc, a);
        it.args.deinit();
    }
    list.deinit();
}

pub fn parseTfList(alloc: std.mem.Allocator, s: []const u8): ManagedVec<TfItem> {
    let out = ManagedVec<TfItem>.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        while (i < s.len && isAsciiSpace(s[i])) : (i += 1) {}
        if (i >= s.len) break;
        const name_start = i;
        while (i < s.len && ((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= '0' && s[i] <= '9') || s[i] == '_' || s[i] == '-')) : (i += 1) {}
        const raw_name = s[name_start..i];
        while (i < s.len && isAsciiSpace(s[i])) : (i += 1) {}
        if (i >= s.len || s[i] != '(' || raw_name.len == 0) {
            i += 1;
            continue;
        }
        i += 1; // skip '('
        const args_start = i;
        while (i < s.len && s[i] != ')') : (i += 1) {}
        if (i >= s.len) break;
        const args_body = s[args_start..i];
        i += 1; // skip ')'

        const norm_name = normTfName(alloc, raw_name) ?? continue;
        let args = ManagedVec<[]u8>.init(alloc);
        let raw_args = splitTopLevelCommas(alloc, args_body);
        defer raw_args.deinit();
        for (ra of raw_args.items) {
            if (d := dupeStr(alloc, ra)) {
                * = args.push(d) catch freeSlice(alloc, d);
            }
        }
        * = out.push(TfItem{ fn_name: norm_name, args: args }) catch {};
    }
    return out;
}

fn interpolateTransformLists(alloc: std.mem.Allocator, f1: []const u8, f2: []const u8, p: f64): ([]u8)? {
    let list1 = parseTfList(alloc, f1);
    defer freeTfList(alloc, &list1);
    let list2 = parseTfList(alloc, f2);
    defer freeTfList(alloc, &list2);

    if (list1.items.len == 0 || list2.items.len == 0) return null;

    if (list1.items.len != list2.items.len) {
        if (list1.items.len < list2.items.len) {
            let is_match = true;
            let k: usize = 0;
            while (k < list1.items.len) : (k += 1) {
                if (!std.mem.eql(u8, list1.items[k].fn_name, list2.items[k].fn_name) || list1.items[k].args.items.len != list2.items[k].args.items.len) {
                    is_match = false;
                    break;
                }
            }
            if (is_match) {
                while (k < list2.items.len) : (k += 1) {
                    const src = &list2.items[k];
                    const fn_copy = dupeStr(alloc, src.fn_name) ?? return null;
                    let id_args = ManagedVec<[]u8>.init(alloc);
                    const is_scale = std.mem.eql(u8, src.fn_name, "scale") || std.mem.eql(u8, src.fn_name, "scaleX") || std.mem.eql(u8, src.fn_name, "scaleY") || std.mem.eql(u8, src.fn_name, "scaleZ") || std.mem.eql(u8, src.fn_name, "scale3d");
                    for (sa of src.args.items) {
                        if (is_scale) {
                            * = id_args.push(dupeStr(alloc, "1") ?? emptyMutU8()) catch {};
                        } else {
                            let nv: f64 = 0.0;
                            let u: []const u8 = "";
                            let c: usize = 0;
                            if (parseNumberUnitPrefix(sa, &nv, &u, &c)) {
                                * = id_args.push(appendSuffix(alloc, "0", u) ?? emptyMutU8()) catch {};
                            } else {
                                * = id_args.push(dupeStr(alloc, "0") ?? emptyMutU8()) catch {};
                            }
                        }
                    }
                    * = list1.push(TfItem{ fn_name: fn_copy, args: id_args }) catch {};
                }
            }
        } else {
            let is_match = true;
            let k: usize = 0;
            while (k < list2.items.len) : (k += 1) {
                if (!std.mem.eql(u8, list2.items[k].fn_name, list1.items[k].fn_name) || list2.items[k].args.items.len != list1.items[k].args.items.len) {
                    is_match = false;
                    break;
                }
            }
            if (is_match) {
                while (k < list1.items.len) : (k += 1) {
                    const src = &list1.items[k];
                    const fn_copy = dupeStr(alloc, src.fn_name) ?? return null;
                    let id_args = ManagedVec<[]u8>.init(alloc);
                    const is_scale = std.mem.eql(u8, src.fn_name, "scale") || std.mem.eql(u8, src.fn_name, "scaleX") || std.mem.eql(u8, src.fn_name, "scaleY") || std.mem.eql(u8, src.fn_name, "scaleZ") || std.mem.eql(u8, src.fn_name, "scale3d");
                    for (sa of src.args.items) {
                        if (is_scale) {
                            * = id_args.push(dupeStr(alloc, "1") ?? emptyMutU8()) catch {};
                        } else {
                            let nv: f64 = 0.0;
                            let u: []const u8 = "";
                            let c: usize = 0;
                            if (parseNumberUnitPrefix(sa, &nv, &u, &c)) {
                                * = id_args.push(appendSuffix(alloc, "0", u) ?? emptyMutU8()) catch {};
                            } else {
                                * = id_args.push(dupeStr(alloc, "0") ?? emptyMutU8()) catch {};
                            }
                        }
                    }
                    * = list2.push(TfItem{ fn_name: fn_copy, args: id_args }) catch {};
                }
            }
        }
    }

    if (list1.items.len != list2.items.len) return null;

    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < list1.items.len) : (i += 1) {
        if (!std.mem.eql(u8, list1.items[i].fn_name, list2.items[i].fn_name) || list1.items[i].args.items.len != list2.items[i].args.items.len) {
            out.deinit();
            return null;
        }
        if (i > 0) {
            out.appendByte(' ') catch {
                out.deinit();
                return null;
            };
        }
        out.appendSlice(list1.items[i].fn_name) catch {
            out.deinit();
            return null;
        };
        out.appendByte('(') catch {
            out.deinit();
            return null;
        };
        let j: usize = 0;
        while (j < list1.items[i].args.items.len) : (j += 1) {
            if (j > 0) {
                out.appendSlice(", ") catch {
                    out.deinit();
                    return null;
                };
            }
            let v1: f64 = 0.0;
            let unit1: []const u8 = "";
            let c1: usize = 0;
            let v2: f64 = 0.0;
            let unit2: []const u8 = "";
            let c2: usize = 0;
            const a1 = list1.items[i].args.items[j];
            const a2 = list2.items[i].args.items[j];
            if (!parseNumberUnitPrefix(a1, &v1, &unit1, &c1) || c1 != a1.len || !parseNumberUnitPrefix(a2, &v2, &unit2, &c2) || c2 != a2.len) {
                out.deinit();
                return null;
            }
            const unit = if (unit1.len > 0) unit1 else unit2;
            const iv = v1 + (v2 - v1) * p;
            const ns = formatAnimNum(alloc, iv) ?? emptyMutU8();
            if (ns.len == 0) {
                out.deinit();
                return null;
            }
            defer freeSlice(alloc, ns);
            out.appendSlice(ns) catch {
                out.deinit();
                return null;
            };
            out.appendSlice(unit) catch {
                out.deinit();
                return null;
            };
        }
        out.appendByte(')') catch {
            out.deinit();
            return null;
        };
    }
    return out.toOwnedSlice() catch {
        out.deinit();
        return null;
    };
}

pub fn formatRgbaString(alloc: std.mem.Allocator, r_f: f64, g_f: f64, b_f: f64, a_f: f64): ([]u8)? {
    const r: i64 = @intFromFloat(@round(r_f));
    const g: i64 = @intFromFloat(@round(g_f));
    const b: i64 = @intFromFloat(@round(b_f));
    let buf: [128]u8 = [0; 128];
    if (a_f >= 1.0 - 1e-6) {
        const s = std.fmt.bufPrint(&buf, "rgb({d}, {d}, {d})", .{ r, g, b }) catch return null;
        return dupeStr(alloc, s);
    }
    const a_scaled = @round(a_f * 1000.0) / 1000.0;
    const s_raw = std.fmt.bufPrint(&buf, "rgba({d}, {d}, {d}, {d:.3})", .{ r, g, b, a_scaled }) catch return null;
    // Strip trailing zeros inside rgba(..., X.XXX)
    if (std.mem.lastIndexOfScalar(u8, s_raw, ',') != null) {
        let end = s_raw.len - 1; // before ')'
        if (std.mem.indexOfScalar(u8, s_raw, '.') != null) {
            while (end > 0 && s_raw[end - 1] == '0') : (end -= 1) {}
            if (end > 0 && s_raw[end - 1] == '.') end -= 1;
        }
        let out = unsafe { alloc.alloc(u8, end + 1) } catch return null;
        @memcpy(out[0..end], s_raw[0..end]);
        out[end] = ')';
        return out;
    }
    return dupeStr(alloc, s_raw);
}

pub fn isAlphaOrSlashTok(s: []const u8): bool {
    if (s.len == 0) return false;
    for (ch of s) {
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '/')) return false;
    }
    return true;
}

pub fn splitSingleFnCall(s: []const u8, name_out: *[]const u8, body_out: *[]const u8): bool {
    const t = trimAscii(s);
    if (t.len < 3 || t[t.len - 1] != ')') return false;
    const lp = std.mem.indexOfScalar(u8, t, '(') ?? return false;
    if (lp == 0) return false;
    let i: usize = 0;
    while (i < lp) : (i += 1) {
        const ch = t[i];
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')) return false;
    }
    const body = t[lp + 1 .. t.len - 1];
    let depth: usize = 0;
    let bi: usize = 0;
    while (bi < body.len) : (bi += 1) {
        if (body[bi] == '(') {
            depth += 1;
        } else if (body[bi] == ')') {
            if (depth == 0) return false;
            depth -= 1;
        }
    }
    if (depth != 0) return false;
    name_out.* = t[0..lp];
    body_out.* = body;
    return true;
}

fn isClipGeometryBox(s: []const u8): bool {
    return eqlIgnoreCase(s, "margin-box") ||
        eqlIgnoreCase(s, "padding-box") ||
        eqlIgnoreCase(s, "content-box") ||
        eqlIgnoreCase(s, "border-box") ||
        eqlIgnoreCase(s, "fill-box") ||
        eqlIgnoreCase(s, "stroke-box") ||
        eqlIgnoreCase(s, "view-box");
}

pub fn splitTrailingGeometryBox(s: []const u8, shape_out: *[]const u8, box_out: *[]const u8) {
    const t = trimAscii(s);
    let last_sp: usize = t.len;
    let i: usize = t.len;
    while (i > 0) {
        i -= 1;
        if (isAsciiSpace(t[i])) {
            last_sp = i;
            break;
        }
    }
    if (last_sp < t.len) {
        const tail = t[last_sp + 1 .. t.len];
        if (isClipGeometryBox(tail)) {
            const head = trimAscii(t[0..last_sp]);
            if (head.len > 0 && head[head.len - 1] == ')') {
                shape_out.* = head;
                box_out.* = tail;
                return;
            }
        }
    }
    shape_out.* = t;
    box_out.* = "";
}

@tls let g_anim_allow_size_kw: bool = false;

pub fn getAnimAllowSizeKw(): bool {
    return g_anim_allow_size_kw;
}

pub fn setAnimAllowSizeKw(v: bool) {
    g_anim_allow_size_kw = v;
}

const AnimCsVal = struct {
    ok: bool,
    basis: []const u8,
    has_pct: bool,
    pct: f64,
    has_px: bool,
    px: f64,
    has_size: bool,
    size_coeff: f64,
    is_num: bool,
    num: f64,
};

fn animCsFail(): AnimCsVal {
    return AnimCsVal{ ok: false, basis: "", has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: false, num: 0.0 };
}

pub fn isAnimSizingProp(k: []const u8): bool {
    return std.mem.eql(u8, k, "width") || std.mem.eql(u8, k, "height") ||
        std.mem.eql(u8, k, "min-width") || std.mem.eql(u8, k, "min-height") ||
        std.mem.eql(u8, k, "max-width") || std.mem.eql(u8, k, "max-height") ||
        std.mem.eql(u8, k, "block-size") || std.mem.eql(u8, k, "inline-size") ||
        std.mem.eql(u8, k, "min-block-size") || std.mem.eql(u8, k, "min-inline-size") ||
        std.mem.eql(u8, k, "max-block-size") || std.mem.eql(u8, k, "max-inline-size") ||
        std.mem.eql(u8, k, "flex-basis");
}

pub fn getSizingUnderlyingFallback(ctx: *JSContext, alloc: std.mem.Allocator, style_map: JSValue, prop: []const u8): ([]u8)? {
    if (!isAnimSizingProp(prop)) return null;
    let is_vert = false;
    if (wm := mapGetStr(ctx, alloc, style_map, "writing-mode")) {
        defer freeSlice(alloc, wm);
        const wmt = trimAscii(wm);
        is_vert = startsWithIgnoreCase(wmt, "vertical-") || startsWithIgnoreCase(wmt, "sideways-");
    }
    let phys: ([]const u8)? = null;
    if (std.mem.eql(u8, prop, "block-size")) phys = if (is_vert) "width" else "height"
    else if (std.mem.eql(u8, prop, "inline-size")) phys = if (is_vert) "height" else "width"
    else if (std.mem.eql(u8, prop, "min-block-size")) phys = if (is_vert) "min-width" else "min-height"
    else if (std.mem.eql(u8, prop, "max-block-size")) phys = if (is_vert) "max-width" else "max-height"
    else if (std.mem.eql(u8, prop, "min-inline-size")) phys = if (is_vert) "min-height" else "min-width"
    else if (std.mem.eql(u8, prop, "max-inline-size")) phys = if (is_vert) "max-height" else "max-width";
    if (pk := phys) {
        if (pv := mapGetStr(ctx, alloc, style_map, pk)) {
            return pv;
        }
    }
    return dupeStr(alloc, if (std.mem.startsWith(u8, prop, "max-")) "none" else "auto");
}

pub fn isMinSizingProp(prop: []const u8): bool {
    return std.mem.eql(u8, prop, "min-width") ||
        std.mem.eql(u8, prop, "min-height") ||
        std.mem.eql(u8, prop, "min-block-size") ||
        std.mem.eql(u8, prop, "min-inline-size");
}

pub fn getRawComputedMapReadonly(ctx: *JSContext, el: JSValue, pseudo_s: []const u8): JSValue {
    if (el.tag != JS_TAG_OBJECT) return jsNull();
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_win_collectRawComputedMapReadonly") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsNull();
    const jp = newJsStr(ctx, pseudo_s);
    defer JS_FreeValue(ctx, jp);
    let args: [2]JSValue = [el, jp];
    const res = unsafe { JS_Call(ctx, fn_val, global, 2, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        clearPendingException(ctx);
        return jsNull();
    }
    if (res.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, res);
        return jsNull();
    }
    return res;
}

fn isRawMinSizingTokenAuto(ctx: *JSContext, alloc: std.mem.Allocator, raw_val: []const u8, style_map: JSValue, raw_map: JSValue): bool {
    const tr = trimAscii(raw_val);
    if (tr.len == 0 || eqlIgnoreCase(tr, "auto") || eqlIgnoreCase(tr, "initial") || eqlIgnoreCase(tr, "unset")) {
        return true;
    }
    if (std.mem.indexOf(u8, tr, "var(") != null) {
        if (res_v := resolveVarString(ctx, alloc, tr, style_map, raw_map, 0)) {
            defer freeSlice(alloc, res_v);
            const rt = trimAscii(res_v);
            if (rt.len == 0 || eqlIgnoreCase(rt, "auto") || eqlIgnoreCase(rt, "initial") || eqlIgnoreCase(rt, "unset")) {
                return true;
            }
        }
    }
    return false;
}

pub fn isRawMinSizingAuto(ctx: *JSContext, alloc: std.mem.Allocator, raw_map: JSValue, style_map: JSValue, prop: []const u8): bool {
    if (raw_map.tag != JS_TAG_OBJECT) return false;
    let is_vert = false;
    if (wm := mapGetStr(ctx, alloc, style_map, "writing-mode")) {
        defer freeSlice(alloc, wm);
        const wmt = trimAscii(wm);
        is_vert = startsWithIgnoreCase(wmt, "vertical-") || startsWithIgnoreCase(wmt, "sideways-");
    }
    let counterpart: []const u8 = "";
    if (std.mem.eql(u8, prop, "min-width")) counterpart = if (is_vert) "min-block-size" else "min-inline-size"
    else if (std.mem.eql(u8, prop, "min-height")) counterpart = if (is_vert) "min-inline-size" else "min-block-size"
    else if (std.mem.eql(u8, prop, "min-block-size")) counterpart = if (is_vert) "min-width" else "min-height"
    else if (std.mem.eql(u8, prop, "min-inline-size")) counterpart = if (is_vert) "min-height" else "min-width";

    if (rv := mapGetStr(ctx, alloc, raw_map, prop)) {
        defer freeSlice(alloc, rv);
        return isRawMinSizingTokenAuto(ctx, alloc, rv, style_map, raw_map);
    }
    if (counterpart.len > 0) {
        if (cv := mapGetStr(ctx, alloc, raw_map, counterpart)) {
            defer freeSlice(alloc, cv);
            return isRawMinSizingTokenAuto(ctx, alloc, cv, style_map, raw_map);
        }
    }
    return true;
}

pub fn restoreAutoMinSizingInSnapshotWithRawMap(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, pseudo_s: []const u8, snapshot: JSValue, provided_raw_map: JSValue) {
    const min_props: [4][]const u8 = ["min-width", "min-height", "min-block-size", "min-inline-size"];
    let any_zero = false;
    for (mp of min_props) {
        if (v := mapGetStr(ctx, alloc, snapshot, mp)) {
            const is_z = eqlIgnoreCase(trimAscii(v), "0px");
            freeSlice(alloc, v);
            if (is_z) {
                any_zero = true;
                break;
            }
        }
    }
    if (!any_zero) return;

    let owned_raw_map = false;
    let raw_map = provided_raw_map;
    if (raw_map.tag != JS_TAG_OBJECT) {
        raw_map = getRawComputedMapReadonly(ctx, el, pseudo_s);
        if (raw_map.tag != JS_TAG_OBJECT) return;
        owned_raw_map = true;
    }
    defer if (owned_raw_map) JS_FreeValue(ctx, raw_map);

    for (mp of min_props) {
        if (v := mapGetStr(ctx, alloc, snapshot, mp)) {
            const is_z = eqlIgnoreCase(trimAscii(v), "0px");
            freeSlice(alloc, v);
            if (is_z && isRawMinSizingAuto(ctx, alloc, raw_map, snapshot, mp)) {
                mapSetStr(ctx, snapshot, mp, "auto");
            }
        }
    }
}

pub fn restoreAutoMinSizingInSnapshot(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, pseudo_s: []const u8, snapshot: JSValue) {
    restoreAutoMinSizingInSnapshotWithRawMap(ctx, alloc, el, pseudo_s, snapshot, jsNull());
}

fn sizingLogicalPhysicalCounterpart(prop: []const u8, is_vert: bool): []const u8 {
    if (std.mem.eql(u8, prop, "width")) return if (is_vert) "block-size" else "inline-size";
    if (std.mem.eql(u8, prop, "height")) return if (is_vert) "inline-size" else "block-size";
    if (std.mem.eql(u8, prop, "min-width")) return if (is_vert) "min-block-size" else "min-inline-size";
    if (std.mem.eql(u8, prop, "min-height")) return if (is_vert) "min-inline-size" else "min-block-size";
    if (std.mem.eql(u8, prop, "max-width")) return if (is_vert) "max-block-size" else "max-inline-size";
    if (std.mem.eql(u8, prop, "max-height")) return if (is_vert) "max-inline-size" else "max-block-size";
    if (std.mem.eql(u8, prop, "block-size")) return if (is_vert) "width" else "height";
    if (std.mem.eql(u8, prop, "inline-size")) return if (is_vert) "height" else "width";
    if (std.mem.eql(u8, prop, "min-block-size")) return if (is_vert) "min-width" else "min-height";
    if (std.mem.eql(u8, prop, "min-inline-size")) return if (is_vert) "min-height" else "min-width";
    if (std.mem.eql(u8, prop, "max-block-size")) return if (is_vert) "max-width" else "max-height";
    if (std.mem.eql(u8, prop, "max-inline-size")) return if (is_vert) "max-height" else "max-width";
    return "";
}

pub fn restorePreUsedCalcSizeInSnapshotWithRawMap(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, pseudo_s: []const u8, snapshot: JSValue, provided_raw_map: JSValue) {
    let owned_raw_map = false;
    let raw_map = provided_raw_map;
    if (raw_map.tag != JS_TAG_OBJECT) {
        raw_map = getRawComputedMapReadonly(ctx, el, pseudo_s);
        if (raw_map.tag != JS_TAG_OBJECT) return;
        owned_raw_map = true;
    }
    defer if (owned_raw_map) JS_FreeValue(ctx, raw_map);

    let is_vert = false;
    if (wm := mapGetStr(ctx, alloc, snapshot, "writing-mode")) {
        defer freeSlice(alloc, wm);
        const wmt = trimAscii(wm);
        is_vert = startsWithIgnoreCase(wmt, "vertical-") || startsWithIgnoreCase(wmt, "sideways-");
    }

    const sizing_props: [13][]const u8 = [
        "width", "height", "min-width", "min-height", "max-width", "max-height",
        "inline-size", "block-size", "min-inline-size", "min-block-size",
        "max-inline-size", "max-block-size", "flex-basis",
    ];
    for (sp of sizing_props) {
        const default_kw = if (std.mem.startsWith(u8, sp, "max-")) "none" else "auto";
        if (rv := mapGetStr(ctx, alloc, raw_map, sp)) {
            defer freeSlice(alloc, rv);
            const rt = trimAscii(rv);
            if (startsWithIgnoreCase(rt, "calc-size(") || isAnimIntrinsicKw(rt)) {
                mapSetStr(ctx, snapshot, sp, rt);
            } else if (eqlIgnoreCase(rt, "initial") || eqlIgnoreCase(rt, "unset")) {
                mapSetStr(ctx, snapshot, sp, default_kw);
            }
        } else {
            if (sv := mapGetStr(ctx, alloc, snapshot, sp)) {
                freeSlice(alloc, sv);
                let has_cp_val = false;
                const cp_prop = sizingLogicalPhysicalCounterpart(sp, is_vert);
                if (cp_prop.len > 0) {
                    if (cv := mapGetStr(ctx, alloc, raw_map, cp_prop)) {
                        defer freeSlice(alloc, cv);
                        const ct = trimAscii(cv);
                        if (!eqlIgnoreCase(ct, "initial") && !eqlIgnoreCase(ct, "unset")) {
                            has_cp_val = true;
                        }
                    }
                }
                if (!has_cp_val) {
                    mapSetStr(ctx, snapshot, sp, default_kw);
                }
            }
        }
    }
}

pub fn isAnimIntrinsicKw(s: []const u8): bool {
    return eqlIgnoreCase(s, "auto") || eqlIgnoreCase(s, "min-content") ||
        eqlIgnoreCase(s, "max-content") || eqlIgnoreCase(s, "fit-content") ||
        eqlIgnoreCase(s, "stretch") || eqlIgnoreCase(s, "contain") ||
        eqlIgnoreCase(s, "content");
}

fn animCsParseAdd(s_raw: []const u8): AnimCsVal {
    const s = trimAscii(s_raw);
    if (s.len == 0) return animCsFail();
    let depth: i32 = 0;
    let last_op_idx: usize? = null;
    let last_op_ch: u8 = '+';
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '(') depth += 1
        else if (c == ')' && depth > 0) depth -= 1
        else if (depth == 0 && (c == '+' || c == '-') && i > 0) {
            let p = i;
            while (p > 0 && (s[p - 1] == ' ' || s[p - 1] == '\t')) : (p -= 1) {}
            if (p > 0) {
                const prev = s[p - 1];
                if (prev != '(' && prev != '+' && prev != '-' && prev != '*' && prev != '/' && prev != 'e' && prev != 'E') {
                    last_op_idx = i;
                    last_op_ch = c;
                }
            }
        }
    }
    if (oi := last_op_idx) {
        let lhs = animCsParseAdd(s[0..oi]);
        let rhs = animCsParseMul(s[(oi + 1)..]);
        if (!lhs.ok || !rhs.ok) return animCsFail();
        if (lhs.is_num != rhs.is_num) {
            if (lhs.is_num && lhs.num == 0.0) {
                lhs = AnimCsVal{ ok: true, basis: "", has_pct: false, pct: 0.0, has_px: true, px: 0.0, has_size: false, size_coeff: 0.0, is_num: false, num: 0.0 };
            } else if (rhs.is_num && rhs.num == 0.0) {
                rhs = AnimCsVal{ ok: true, basis: "", has_pct: false, pct: 0.0, has_px: true, px: 0.0, has_size: false, size_coeff: 0.0, is_num: false, num: 0.0 };
            } else {
                return animCsFail();
            }
        }
        const sign: f64 = if (last_op_ch == '-') -1.0 else 1.0;
        if (lhs.is_num) {
            return AnimCsVal{ ok: true, basis: "", has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: true, num: lhs.num + sign * rhs.num };
        }
        return AnimCsVal{
            ok: true, basis: "",
            has_pct: lhs.has_pct || rhs.has_pct, pct: lhs.pct + sign * rhs.pct,
            has_px: lhs.has_px || rhs.has_px, px: lhs.px + sign * rhs.px,
            has_size: lhs.has_size || rhs.has_size, size_coeff: lhs.size_coeff + sign * rhs.size_coeff,
            is_num: false, num: 0.0,
        };
    }
    return animCsParseMul(s);
}

fn animCsParseMul(s_raw: []const u8): AnimCsVal {
    const s = trimAscii(s_raw);
    if (s.len == 0) return animCsFail();
    let depth: i32 = 0;
    let last_op_idx: usize? = null;
    let last_op_ch: u8 = '*';
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '(') depth += 1
        else if (c == ')' && depth > 0) depth -= 1
        else if (depth == 0 && (c == '*' || c == '/')) {
            last_op_idx = i;
            last_op_ch = c;
        }
    }
    if (oi := last_op_idx) {
        const lhs = animCsParseMul(s[0..oi]);
        const rhs = animCsParseAtom(s[(oi + 1)..]);
        if (!lhs.ok || !rhs.ok) return animCsFail();
        if (last_op_ch == '/') {
            if (!rhs.is_num || rhs.num == 0.0) return animCsFail();
            if (lhs.is_num) {
                return AnimCsVal{ ok: true, basis: "", has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: true, num: lhs.num / rhs.num };
            }
            return AnimCsVal{
                ok: true, basis: "",
                has_pct: lhs.has_pct, pct: lhs.pct / rhs.num,
                has_px: lhs.has_px, px: lhs.px / rhs.num,
                has_size: lhs.has_size, size_coeff: lhs.size_coeff / rhs.num,
                is_num: false, num: 0.0,
            };
        } else {
            if (lhs.is_num && rhs.is_num) {
                return AnimCsVal{ ok: true, basis: "", has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: true, num: lhs.num * rhs.num };
            }
            if (lhs.is_num && !rhs.is_num) {
                return AnimCsVal{
                    ok: true, basis: "",
                    has_pct: rhs.has_pct, pct: rhs.pct * lhs.num,
                    has_px: rhs.has_px, px: rhs.px * lhs.num,
                    has_size: rhs.has_size, size_coeff: rhs.size_coeff * lhs.num,
                    is_num: false, num: 0.0,
                };
            }
            if (!lhs.is_num && rhs.is_num) {
                return AnimCsVal{
                    ok: true, basis: "",
                    has_pct: lhs.has_pct, pct: lhs.pct * rhs.num,
                    has_px: lhs.has_px, px: lhs.px * rhs.num,
                    has_size: lhs.has_size, size_coeff: lhs.size_coeff * rhs.num,
                    is_num: false, num: 0.0,
                };
            }
            return animCsFail();
        }
    }
    return animCsParseAtom(s);
}

pub fn animCsParseAtom(s_raw: []const u8): AnimCsVal {
    const s = trimAscii(s_raw);
    if (s.len == 0) return animCsFail();
    if (s.len >= 6 && startsWithIgnoreCase(s, "calc(") && s[s.len - 1] == ')') {
        return animCsParseAdd(s[5 .. s.len - 1]);
    }
    if (s[0] == '(' && s[s.len - 1] == ')') {
        let d: i32 = 0;
        let wraps = true;
        let k: usize = 0;
        while (k < s.len) : (k += 1) {
            if (s[k] == '(') d += 1
            else if (s[k] == ')') {
                d -= 1;
                if (d == 0 && k + 1 < s.len) { wraps = false; break; }
            }
        }
        if (wraps && d == 0) return animCsParseAdd(s[1 .. s.len - 1]);
    }
    if (eqlIgnoreCase(s, "size")) {
        return AnimCsVal{ ok: true, basis: "", has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: true, size_coeff: 1.0, is_num: false, num: 0.0 };
    }
    if (s.len > 1 && s[0] == '-' && eqlIgnoreCase(s[1..], "size")) {
        return AnimCsVal{ ok: true, basis: "", has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: true, size_coeff: -1.0, is_num: false, num: 0.0 };
    }
    let end: usize = 0;
    if (end < s.len && (s[end] == '+' || s[end] == '-')) end += 1;
    let has_dig = false;
    while (end < s.len && s[end] >= '0' && s[end] <= '9') : (end += 1) has_dig = true;
    if (end < s.len && s[end] == '.') {
        end += 1;
        while (end < s.len && s[end] >= '0' && s[end] <= '9') : (end += 1) has_dig = true;
    }
    if (!has_dig) return animCsFail();
    if (end < s.len && (s[end] == 'e' || s[end] == 'E')) {
        let e_end = end + 1;
        if (e_end < s.len && (s[e_end] == '+' || s[e_end] == '-')) e_end += 1;
        let ed = false;
        while (e_end < s.len && s[e_end] >= '0' && s[e_end] <= '9') : (e_end += 1) ed = true;
        if (ed) end = e_end;
    }
    const num = std.fmt.parseFloat(f64, s[0..end]) catch return animCsFail();
    const unit = s[end..];
    if (unit.len == 0) {
        return AnimCsVal{ ok: true, basis: "", has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: true, num: num };
    }
    if (std.mem.eql(u8, unit, "%")) {
        return AnimCsVal{ ok: true, basis: "", has_pct: true, pct: num, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: false, num: 0.0 };
    }
    let px_mult: f64? = null;
    if (eqlIgnoreCase(unit, "px")) px_mult = 1.0
    else if (eqlIgnoreCase(unit, "in")) px_mult = 96.0
    else if (eqlIgnoreCase(unit, "cm")) px_mult = 96.0 / 2.54
    else if (eqlIgnoreCase(unit, "mm")) px_mult = 96.0 / 25.4
    else if (eqlIgnoreCase(unit, "q")) px_mult = 96.0 / 101.6
    else if (eqlIgnoreCase(unit, "pt")) px_mult = 96.0 / 72.0
    else if (eqlIgnoreCase(unit, "pc")) px_mult = 16.0;
    if (m := px_mult) {
        return AnimCsVal{ ok: true, basis: "", has_pct: false, pct: 0.0, has_px: true, px: num * m, has_size: false, size_coeff: 0.0, is_num: false, num: 0.0 };
    }
    return animCsFail();
}

pub fn animParseCalcSizeVal(raw: []const u8, allow_kw: bool): AnimCsVal {
    const s = trimAscii(raw);
    if (s.len == 0 || eqlIgnoreCase(s, "none")) return animCsFail();
    if (startsWithIgnoreCase(s, "calc-size(") && s.len >= 12 && s[s.len - 1] == ')') {
        const inner = trimAscii(s[10 .. s.len - 1]);
        let pd: i32 = 0;
        let comma_idx: usize? = null;
        let i: usize = 0;
        while (i < inner.len) : (i += 1) {
            if (inner[i] == '(') pd += 1
            else if (inner[i] == ')' && pd > 0) pd -= 1
            else if (inner[i] == ',' && pd == 0) {
                comma_idx = i;
                break;
            }
        }
        const ci = comma_idx orelse return animCsFail();
        const basis = trimAscii(inner[0..ci]);
        const expr = trimAscii(inner[(ci + 1)..]);
        let ev = animCsParseAdd(expr);
        if (!ev.ok) return animCsFail();
        if (ev.is_num) {
            if (ev.num != 0.0) return animCsFail();
            ev = AnimCsVal{ ok: true, basis: "", has_pct: false, pct: 0.0, has_px: true, px: 0.0, has_size: false, size_coeff: 0.0, is_num: false, num: 0.0 };
        }
        if (startsWithIgnoreCase(basis, "calc-size(")) {
            const bv = animParseCalcSizeVal(basis, true);
            if (!bv.ok) return animCsFail();
            return AnimCsVal{
                ok: true,
                basis: bv.basis,
                has_pct: ev.has_pct || (ev.has_size && bv.has_pct),
                pct: ev.pct + ev.size_coeff * bv.pct,
                has_px: ev.has_px || (ev.has_size && bv.has_px),
                px: ev.px + ev.size_coeff * bv.px,
                has_size: ev.has_size && bv.has_size,
                size_coeff: ev.size_coeff * bv.size_coeff,
                is_num: false,
                num: 0.0,
            };
        }
        let res = ev;
        res.basis = basis;
        return res;
    }
    if (isAnimIntrinsicKw(s)) {
        if (!allow_kw) return animCsFail();
        return AnimCsVal{ ok: true, basis: s, has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: true, size_coeff: 1.0, is_num: false, num: 0.0 };
    }
    const lv = animCsParseAdd(s);
    if (lv.ok && !lv.is_num && !lv.has_size) {
        let res = lv;
        res.basis = "any";
        return res;
    }
    if (lv.ok && lv.is_num && lv.num == 0.0) {
        return AnimCsVal{ ok: true, basis: "any", has_pct: false, pct: 0.0, has_px: true, px: 0.0, has_size: false, size_coeff: 0.0, is_num: false, num: 0.0 };
    }
    return animCsFail();
}

pub fn animFormatCalcSize(alloc: std.mem.Allocator, basis: []const u8, has_pct: bool, pct: f64, has_px: bool, px: f64, has_size: bool, size_coeff: f64): ([]u8)? {
    let buf = OwnedBytes.init(alloc);
    * = buf.appendSlice("calc-size(") catch return null;
    * = buf.appendSlice(basis) catch return null;
    * = buf.appendSlice(", ") catch return null;
    const emit_size = has_size && @abs(size_coeff) >= 1e-9;
    const emit_pct = has_pct;
    const emit_px = has_px || (!emit_pct && !emit_size);
    let count: usize = 0;
    if (emit_pct) {
        const ns = formatAnimNum(alloc, @round(pct * 1000000.0) / 1000000.0) ?? return null;
        defer freeSlice(alloc, ns);
        * = buf.appendSlice(ns) catch return null;
        * = buf.appendByte('%') catch return null;
        count += 1;
    }
    if (emit_px) {
        if (count > 0) * = buf.appendSlice(" + ") catch return null;
        const ns = formatAnimNum(alloc, @round(px * 1000000.0) / 1000000.0) ?? return null;
        defer freeSlice(alloc, ns);
        * = buf.appendSlice(ns) catch return null;
        * = buf.appendSlice("px") catch return null;
        count += 1;
    }
    if (emit_size) {
        if (count > 0) * = buf.appendSlice(" + ") catch return null;
        const sc_r = @round(size_coeff * 1000000.0) / 1000000.0;
        if (@abs(sc_r - 1.0) < 1e-6) {
            * = buf.appendSlice("size") catch return null;
        } else {
            const ns = formatAnimNum(alloc, sc_r) ?? return null;
            defer freeSlice(alloc, ns);
            if (count > 0) {
                * = buf.appendByte('(') catch return null;
                * = buf.appendSlice(ns) catch return null;
                * = buf.appendSlice(" * size)") catch return null;
            } else {
                * = buf.appendSlice(ns) catch return null;
                * = buf.appendSlice(" * size") catch return null;
            }
        }
    }
    * = buf.appendByte(')') catch return null;
    return buf.toOwnedSlice() catch null;
}

pub fn animCanInterpolateSizing(a_raw: []const u8, b_raw: []const u8, allow_kw: bool): bool {
    const a = trimAscii(a_raw);
    const b = trimAscii(b_raw);
    if (eqlIgnoreCase(a, "none") || eqlIgnoreCase(b, "none")) return false;
    const a_cs = startsWithIgnoreCase(a, "calc-size(");
    const b_cs = startsWithIgnoreCase(b, "calc-size(");
    const a_kw = isAnimIntrinsicKw(a);
    const b_kw = isAnimIntrinsicKw(b);
    if (!a_cs && !b_cs && !a_kw && !b_kw) return true;
    return canInterpolateCalcSize(std.heap.c_allocator, a, b, allow_kw);
}

pub fn interpolateAnimValue(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    prop: []const u8,
    from_val_raw: []const u8,
    to_val_raw: []const u8,
    p: f64,
    fs_px: f64,
): ([]u8)? {
    if (std.mem.startsWith(u8, prop, "--")) {
        if (reg_info := getRegisteredAnimProp(ctx, alloc, prop)) {
            let info = reg_info;
            defer freeRegisteredPropInfo(alloc, &info);
            const syn = trimAscii(info.syntax);
            if (syn.len > 0 && !std.mem.eql(u8, syn, "*")) {
                if (syn[syn.len - 1] == '#') {
                    const base_ty = trimAscii(syn[0 .. syn.len - 1]);
                    let a_list = splitTopLevelCommas(alloc, from_val_raw);
                    defer a_list.deinit();
                    let b_list = splitTopLevelCommas(alloc, to_val_raw);
                    defer b_list.deinit();
                    if (a_list.items.len == b_list.items.len && a_list.items.len > 0) {
                        let buf = OwnedBytes.init(alloc);
                        let idx: usize = 0;
                        while (idx < a_list.items.len) : (idx += 1) {
                            if (idx > 0) * = buf.appendSlice(", ") catch {};
                            const tok = interpolateCustomPropToken(ctx, alloc, base_ty, a_list.items[idx], b_list.items[idx], p, fs_px) ?? continue;
                            defer freeSlice(alloc, tok);
                            * = buf.appendSlice(tok) catch {};
                        }
                        return buf.toOwnedSlice() catch null;
                    }
                } else if (syn[syn.len - 1] == '+') {
                    const base_ty = trimAscii(syn[0 .. syn.len - 1]);
                    let a_list = splitTopLevelSpaces(alloc, trimAscii(from_val_raw));
                    defer a_list.deinit();
                    let b_list = splitTopLevelSpaces(alloc, trimAscii(to_val_raw));
                    defer b_list.deinit();
                    if (a_list.items.len == b_list.items.len && a_list.items.len > 0) {
                        let buf = OwnedBytes.init(alloc);
                        let idx: usize = 0;
                        while (idx < a_list.items.len) : (idx += 1) {
                            if (idx > 0) * = buf.appendByte(' ') catch {};
                            const tok = interpolateCustomPropToken(ctx, alloc, base_ty, a_list.items[idx], b_list.items[idx], p, fs_px) ?? continue;
                            defer freeSlice(alloc, tok);
                            * = buf.appendSlice(tok) catch {};
                        }
                        return buf.toOwnedSlice() catch null;
                    }
                } else {
                    return interpolateCustomPropToken(ctx, alloc, syn, from_val_raw, to_val_raw, p, fs_px);
                }
            }
        }
        return dupeStr(alloc, if (p < 0.5) from_val_raw else to_val_raw);
    }

    const k = asciiLowerAlloc(alloc, prop) ?? return dupeStr(alloc, if (p < 0.5) from_val_raw else to_val_raw);
    defer freeSlice(alloc, k);

    const from_resolved = resolveAnimCalcInValue(ctx, alloc, from_val_raw, fs_px);
    defer if (s := from_resolved) freeSlice(alloc, s);
    const to_resolved = resolveAnimCalcInValue(ctx, alloc, to_val_raw, fs_px);
    defer if (s := to_resolved) freeSlice(alloc, s);
    const from_val: []const u8 = from_resolved ?? from_val_raw;
    const to_val: []const u8 = to_resolved ?? to_val_raw;

    if (std.mem.eql(u8, k, "font-palette")) {
        if (fp_out := interpolateFontPalette(alloc, from_val, to_val, p)) {
            return fp_out;
        }
    }

    if (std.mem.eql(u8, k, "font-variation-settings")) {
        if (fvs_out := interpolateFontVariationSettings(alloc, from_val, to_val, p)) {
            return fvs_out;
        }
    }

    if (isAnimSizingProp(k)) {
        const ft = trimAscii(from_val);
        const tt = trimAscii(to_val);
        const f_cs = startsWithIgnoreCase(ft, "calc-size(");
        const t_cs = startsWithIgnoreCase(tt, "calc-size(");
        const f_kw = isAnimIntrinsicKw(ft);
        const t_kw = isAnimIntrinsicKw(tt);
        if (f_cs || t_cs || (g_anim_allow_size_kw && (f_kw || t_kw))) {
            const res = interpolateCalcSize(alloc, ft, tt, p, CssMathInterpOptions{
                allow_keywords: g_anim_allow_size_kw,
                font_size_px: fs_px,
            }) catch return dupeStr(alloc, if (p < 0.5) from_val else to_val);
            if (!res.discrete) {
                return dupeStr(alloc, res.serialized.asSlice());
            }
            return dupeStr(alloc, if (p < 0.5) from_val else to_val);
        }
    }

    if (std.mem.eql(u8, k, "color") || std.mem.endsWith(u8, k, "color")) {
        let c1: [4]f64 = [0.0; 4];
        let c2: [4]f64 = [0.0; 4];
        if (parseAnimColor(from_val, &c1) && parseAnimColor(to_val, &c2)) {
            const r = c1[0] + (c2[0] - c1[0]) * p;
            const g = c1[1] + (c2[1] - c1[1]) * p;
            const b = c1[2] + (c2[2] - c1[2]) * p;
            const a = c1[3] + (c2[3] - c1[3]) * p;
            return formatRgbaString(alloc, r, g, b, a);
        }
    }

    if (std.mem.eql(u8, k, "font-stretch") || std.mem.eql(u8, k, "font-width")) {
        const p1 = fontStretchToPct(from_val);
        const p2 = fontStretchToPct(to_val);
        if (p1 != null && p2 != null) {
            const v = p1.? + (p2.? - p1.?) * p;
            const rounded = @round(v * 1000.0) / 1000.0;
            const ns = formatAnimNum(alloc, rounded) ?? return null;
            defer freeSlice(alloc, ns);
            return appendSuffix(alloc, ns, "%");
        }
    }

    if (std.mem.eql(u8, k, "font-style")) {
        const a1 = fontStyleToObliqueDeg(from_val);
        const a2 = fontStyleToObliqueDeg(to_val);
        if (a1 != null && a2 != null) {
            const a = @round((a1.? + (a2.? - a1.?) * p) * 1000.0) / 1000.0;
            if (@abs(a) < 1e-6) return dupeStr(alloc, "normal");
            const ns = formatAnimNum(alloc, a) ?? return null;
            defer freeSlice(alloc, ns);
            let buf = OwnedBytes.init(alloc);
            * = buf.appendSlice("oblique ") catch {};
            * = buf.appendSlice(ns) catch {};
            * = buf.appendSlice("deg") catch {};
            return buf.toOwnedSlice() catch null;
        }
    }

    if (isMaskBorderQuadProp(k)) {
        let q1: [4][]const u8 = ["", "", "", ""];
        let q2: [4][]const u8 = ["", "", "", ""];
        let fill1 = false;
        let fill2 = false;
        if (parseMaskBorderQuad(alloc, k, from_val, &q1, &fill1) &&
            parseMaskBorderQuad(alloc, k, to_val, &q2, &fill2) &&
            fill1 == fill2) {
            let owned: [4][]u8 = ["", "", "", ""];
            let out_q: [4][]const u8 = ["", "", "", ""];
            let ok = true;
            let qi: usize = 0;
            while (qi < 4) : (qi += 1) {
                let v1: f64 = 0.0;
                let unit_a: []const u8 = "";
                let c1: usize = 0;
                let v2: f64 = 0.0;
                let unit_b: []const u8 = "";
                let c2: usize = 0;
                if (!parseNumberUnitPrefix(q1[qi], &v1, &unit_a, &c1) || c1 != q1[qi].len ||
                    !parseNumberUnitPrefix(q2[qi], &v2, &unit_b, &c2) || c2 != q2[qi].len ||
                    !std.mem.eql(u8, unit_a, unit_b)) {
                    ok = false;
                    break;
                }
                let v = v1 + (v2 - v1) * p;
                if (v < 0.0) v = 0.0;
                const ns_opt = formatAnimNum(alloc, v);
                if (ns_opt == null) {
                    ok = false;
                    break;
                }
                const ns = ns_opt.?;
                defer freeSlice(alloc, ns);
                const full_opt = appendSuffix(alloc, ns, unit_a);
                if (full_opt == null) {
                    ok = false;
                    break;
                }
                owned[qi] = full_opt.?;
                out_q[qi] = owned[qi];
            }
            if (ok) {
                defer {
                    freeSlice(alloc, owned[0]);
                    freeSlice(alloc, owned[1]);
                    freeSlice(alloc, owned[2]);
                    freeSlice(alloc, owned[3]);
                }
                return formatCollapsedQuad(alloc, &out_q, fill1);
            }
            let j: usize = 0;
            while (j < qi) : (j += 1) freeSlice(alloc, owned[j]);
            return dupeStr(alloc, if (p < 0.5) from_val else to_val);
        }
    }

    if (std.mem.eql(u8, k, "transform")) {
        if (tf_out := interpolateTransformLists(alloc, trimAscii(from_val), trimAscii(to_val), p)) {
            return tf_out;
        }
    }

    // Generic single function: fn(arg1 arg2 ...) [optional trailing clip-path <geometry-box>]
    let f_fn_src: []const u8 = from_val;
    let t_fn_src: []const u8 = to_val;
    let trailing_box: []const u8 = "";
    let can_try_fn = true;
    if (std.mem.eql(u8, k, "clip-path")) {
        let f_box: []const u8 = "";
        let t_box: []const u8 = "";
        splitTrailingGeometryBox(from_val, &f_fn_src, &f_box);
        splitTrailingGeometryBox(to_val, &t_fn_src, &t_box);
        if (f_box.len > 0 || t_box.len > 0) {
            if (eqlIgnoreCase(f_box, t_box)) {
                trailing_box = f_box;
            } else {
                can_try_fn = false;
            }
        }
    }

    let fn1_name: []const u8 = "";
    let fn1_body: []const u8 = "";
    let fn2_name: []const u8 = "";
    let fn2_body: []const u8 = "";
    if (can_try_fn && splitSingleFnCall(f_fn_src, &fn1_name, &fn1_body) && splitSingleFnCall(t_fn_src, &fn2_name, &fn2_body)) {
        if (eqlIgnoreCase(fn1_name, fn2_name)) {
            const fn_low = asciiLowerAlloc(alloc, fn1_name) ?? return null;
            defer freeSlice(alloc, fn_low);
            let s1 = splitTopLevelCommas(alloc, trimAscii(fn1_body));
            defer s1.deinit();
            let s2 = splitTopLevelCommas(alloc, trimAscii(fn2_body));
            defer s2.deinit();
            if (s1.items.len > 0 && s1.items.len == s2.items.len) {
                let buf = OwnedBytes.init(alloc);
                * = buf.appendSlice(fn_low) catch {};
                * = buf.appendByte('(') catch {};
                let all_ok = true;
                let seen_at = false;
                let seen_round = false;
                let si: usize = 0;
                while (si < s1.items.len && all_ok) : (si += 1) {
                    if (si > 0) * = buf.appendSlice(", ") catch {};
                    let a1 = splitTopLevelSpaces(alloc, trimAscii(s1.items[si]));
                    defer a1.deinit();
                    let a2 = splitTopLevelSpaces(alloc, trimAscii(s2.items[si]));
                    defer a2.deinit();
                    if (a1.items.len == 0 || a1.items.len != a2.items.len) {
                        all_ok = false;
                        break;
                    }
                    let idx: usize = 0;
                    while (idx < a1.items.len) : (idx += 1) {
                        if (idx > 0) * = buf.appendByte(' ') catch {};
                        const t1 = a1.items[idx];
                        const t2 = a2.items[idx];
                        if (eqlIgnoreCase(t1, t2) && isAlphaOrSlashTok(t1)) {
                            if (eqlIgnoreCase(t1, "at")) seen_at = true;
                            if (eqlIgnoreCase(t1, "round")) seen_round = true;
                            if ((std.mem.eql(u8, fn_low, "circle") || std.mem.eql(u8, fn_low, "ellipse")) && !seen_at &&
                                (eqlIgnoreCase(t1, "closest-side") || eqlIgnoreCase(t1, "farthest-side") ||
                                    eqlIgnoreCase(t1, "closest-corner") || eqlIgnoreCase(t1, "farthest-corner"))) {
                                all_ok = false;
                                break;
                            }
                            const tl_opt = asciiLowerAlloc(alloc, t1);
                            if (tl_opt == null) {
                                all_ok = false;
                                break;
                            }
                            const tl = tl_opt.?;
                            defer freeSlice(alloc, tl);
                            * = buf.appendSlice(tl) catch {};
                            continue;
                        }
                        let v1: f64 = 0.0;
                        let unit1: []const u8 = "";
                        let c1: usize = 0;
                        let v2: f64 = 0.0;
                        let unit2: []const u8 = "";
                        let c2: usize = 0;
                        const clamp_non_neg = ((std.mem.eql(u8, fn_low, "circle") || std.mem.eql(u8, fn_low, "ellipse")) && !seen_at) ||
                            ((std.mem.eql(u8, fn_low, "inset") || std.mem.eql(u8, fn_low, "xywh") || std.mem.eql(u8, fn_low, "rect")) && seen_round);
                        if (!parseNumberUnitPrefix(t1, &v1, &unit1, &c1) || c1 != t1.len || !parseNumberUnitPrefix(t2, &v2, &unit2, &c2) || c2 != t2.len || !std.mem.eql(u8, unit1, unit2)) {
                            let lt_a = linearTermsEmpty();
                            let lt_b = linearTermsEmpty();
                            if (parseLinearLengthTerms(t1, k, &lt_a) && parseLinearLengthTerms(t2, k, &lt_b)) {
                                let out_lt = linearTermsEmpty();
                                let li: usize = 0;
                                while (li < lt_a.len) : (li += 1) {
                                    const lu = lt_a.items[li].unit[0..@as(usize, lt_a.items[li].unit_len)];
                                    const lv = lt_a.items[li].val + (linearTermsGet(&lt_b, lu) - lt_a.items[li].val) * p;
                                    linearTermsAdd(&out_lt, lu, lv);
                                }
                                li = 0;
                                while (li < lt_b.len) : (li += 1) {
                                    const lu = lt_b.items[li].unit[0..@as(usize, lt_b.items[li].unit_len)];
                                    if (!linearTermsHas(&lt_a, lu)) {
                                        linearTermsAdd(&out_lt, lu, lt_b.items[li].val * p);
                                    }
                                }
                                const keep_zero_mixed = (out_lt.len > 1) && (p < 1.0);
                                const cs_opt = formatLinearLengthTermsOpt(alloc, &out_lt, clamp_non_neg, false, keep_zero_mixed);
                                if (cs_opt != null) {
                                    const cs = cs_opt.?;
                                    defer freeSlice(alloc, cs);
                                    * = buf.appendSlice(cs) catch {};
                                    continue;
                                }
                            }
                            all_ok = false;
                            break;
                        }
                        let v = v1 + (v2 - v1) * p;
                        if (clamp_non_neg && v < 0.0) {
                            v = 0.0;
                        }
                        const ns_opt = formatAnimNum(alloc, v);
                        if (ns_opt == null) {
                            all_ok = false;
                            break;
                        }
                        const ns = ns_opt.?;
                        defer freeSlice(alloc, ns);
                        * = buf.appendSlice(ns) catch {};
                        * = buf.appendSlice(unit1) catch {};
                    }
                }
                if (all_ok) {
                    * = buf.appendByte(')') catch {};
                    if (trailing_box.len > 0) {
                        if (tb_low := asciiLowerAlloc(alloc, trailing_box)) {
                            defer freeSlice(alloc, tb_low);
                            * = buf.appendByte(' ') catch {};
                            * = buf.appendSlice(tb_low) catch {};
                        }
                    }
                    return buf.toOwnedSlice() catch null;
                }
                buf.deinit();
            }
        }
    }

    const f_tr = trimAscii(from_val);
    const t_tr = trimAscii(to_val);
    if (std.mem.eql(u8, k, "interest-delay-start") || std.mem.eql(u8, k, "interest-delay-end")) {
        if (t1 := timeToSec(f_tr)) {
            if (t2 := timeToSec(t_tr)) {
                const v = @max(0.0, t1 + (t2 - t1) * p);
                const ns = formatAnimNum(alloc, v) ?? return null;
                defer freeSlice(alloc, ns);
                return appendSuffix(alloc, ns, "s");
            }
        }
        return dupeStr(alloc, if (p < 0.5) from_val else to_val);
    }

    // Single numeric + unit
    let n1_v: f64 = 0.0;
    let n1_u: []const u8 = "";
    let n1_c: usize = 0;
    let n2_v: f64 = 0.0;
    let n2_u: []const u8 = "";
    let n2_c: usize = 0;
    if (parseNumberUnitPrefix(f_tr, &n1_v, &n1_u, &n1_c) && n1_c == f_tr.len && parseNumberUnitPrefix(t_tr, &n2_v, &n2_u, &n2_c) && n2_c == t_tr.len) {
        if (std.mem.eql(u8, n1_u, n2_u) || (n1_v == 0.0 && n1_u.len == 0) || (n2_v == 0.0 && n2_u.len == 0)) {
            const unit = if (n1_u.len > 0) n1_u else n2_u;
            const v = n1_v + (n2_v - n1_v) * p;
            if (unit.len == 0 && (std.mem.eql(u8, k, "order") || std.mem.eql(u8, k, "z-index") || std.mem.eql(u8, k, "column-count") || std.mem.eql(u8, k, "orphans") || std.mem.eql(u8, k, "widows"))) {
                let r: i64 = @intFromFloat(@floor(v + 0.5));
                if (r == 0) r = 0;
                let buf: [64]u8 = [0; 64];
                const s = std.fmt.bufPrint(&buf, "{d}", .{r}) catch return null;
                return dupeStr(alloc, s);
            }
            if (animHasViewport()) {
                if (vp_scale := animViewportUnitScale(unit)) {
                    const ns = formatAnimNum(alloc, v * vp_scale) ?? return null;
                    defer freeSlice(alloc, ns);
                    return appendSuffix(alloc, ns, "px");
                }
            }
            const ns = formatAnimNum(alloc, v) ?? return null;
            defer freeSlice(alloc, ns);
            return appendSuffix(alloc, ns, unit);
        }
    }

    // Linear length terms (calc / mixed units)
    if (calc_res := interpolateCalcStringWithOptions(alloc, from_val, to_val, p, CssMathInterpOptions{
        font_size_px: fs_px,
    }) catch null) {
        if (!calc_res.discrete) {
            return dupeStr(alloc, calc_res.serialized.asSlice());
        }
    }
    let lt1 = linearTermsEmpty();
    let lt2 = linearTermsEmpty();
    if (parseLinearLengthTerms(from_val, k, &lt1) && parseLinearLengthTerms(to_val, k, &lt2)) {
        let out_terms = linearTermsEmpty();
        let i: usize = 0;
        while (i < lt1.len) : (i += 1) {
            const u = lt1.items[i].unit[0..@as(usize, lt1.items[i].unit_len)];
            const v = lt1.items[i].val + (linearTermsGet(&lt2, u) - lt1.items[i].val) * p;
            linearTermsAdd(&out_terms, u, v);
        }
        i = 0;
        while (i < lt2.len) : (i += 1) {
            const u = lt2.items[i].unit[0..@as(usize, lt2.items[i].unit_len)];
            if (!linearTermsHas(&lt1, u)) {
                linearTermsAdd(&out_terms, u, lt2.items[i].val * p);
            }
        }
        return formatLinearLengthTerms(alloc, &out_terms, false, false);
    }

    if (std.mem.eql(u8, k, "display")) {
        if (eqlIgnoreCase(f_tr, "none") && !eqlIgnoreCase(t_tr, "none")) {
            return dupeStr(alloc, if (p > 0.0) to_val else from_val);
        }
        if (eqlIgnoreCase(t_tr, "none") && !eqlIgnoreCase(f_tr, "none")) {
            return dupeStr(alloc, if (p < 1.0) from_val else to_val);
        }
    }

    return dupeStr(alloc, if (p < 0.5) from_val else to_val);
}
