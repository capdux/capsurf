// src/js/impl/cssom_impl.cp
// Native CP helpers for CSSOM (@supports & named colors via cap:css + cascade.cp) (Phase 1318B)

import { CssColor, CssEasingFunction } from "cap:css";
import { cssEvalSupports, cssEvalSupportsDecl } from "../../css/cascade.cp";
import {
    JSContext,
    JSValue,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToFloat64,
    jsBool,
    jsFloat,
    jsNull,
    jsNewString,
    defineMethod,
} from "../qjs_engine.cp";

@c fn qjs_css_eval_supports(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return jsBool(false);
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    let empty_ns: [0][]const u8 = [];
    return jsBool(cssEvalSupports(s, empty_ns[0..0]));
}

@c fn qjs_css_decl_supported(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsBool(false);
    let p_len: usize = 0;
    const p_ptr = JS_ToCStringLen2(ctx, &p_len, unsafe { argv[0] }, 0);
    if (p_ptr == null) return jsBool(false);
    defer JS_FreeCString(ctx, p_ptr);
    let v_len: usize = 0;
    const v_ptr = JS_ToCStringLen2(ctx, &v_len, unsafe { argv[1] }, 0);
    if (v_ptr == null) return jsBool(false);
    defer JS_FreeCString(ctx, v_ptr);
    const prop = unsafe { p_ptr.?[0..p_len] };
    const val = unsafe { v_ptr.?[0..v_len] };
    let empty_ns: [0][]const u8 = [];
    return jsBool(cssEvalSupportsDecl(prop, val, empty_ns[0..0]));
}

@c fn qjs_named_color_rgb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return jsNull();
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    if (s.len == 0) return jsNull();
    for (ch of s) {
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z'))) return jsNull();
    }
    if (std.ascii.eqlIgnoreCase(s, "transparent")) {
        return jsNewString(ctx, "rgba(0, 0, 0, 0)");
    }
    if (c := CssColor.parse(s)) {
        if (c.a == 255) {
            let buf: [32]u8 = undefined;
            const formatted = std.fmt.bufPrint(buf[0..], "rgb({d}, {d}, {d})", .{ c.r, c.g, c.b }) catch return jsNull();
            return jsNewString(ctx, formatted);
        }
    }
    return jsNull();
}

@c fn qjs_validate_easing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return jsBool(false);
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    const ef = CssEasingFunction.parse(s) catch return jsBool(false);
    * = ef;
    return jsBool(true);
}

@c fn qjs_eval_easing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNull();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return jsNull();
    defer JS_FreeCString(ctx, ptr);
    let t: f64 = 0.0;
    if (JS_ToFloat64(ctx, &t, unsafe { argv[1] }) != 0) return jsNull();
    const s = unsafe { ptr.?[0..len] };
    const ef = CssEasingFunction.parse(s) catch return jsNull();
    return jsFloat(ef.sample(t));
}

// ==================== CSS Color 4 + System Colors ====================

struct SysColorEntry {
    name: []const u8;
    rgb: []const u8;
}

const SYS_COLOR_TABLE: [44]SysColorEntry = [
    SysColorEntry { name: "activetext", rgb: "rgb(255, 0, 0)" },
    SysColorEntry { name: "buttonborder", rgb: "rgb(118, 118, 118)" },
    SysColorEntry { name: "buttonface", rgb: "rgb(239, 239, 239)" },
    SysColorEntry { name: "buttontext", rgb: "rgb(0, 0, 0)" },
    SysColorEntry { name: "canvas", rgb: "rgb(255, 255, 255)" },
    SysColorEntry { name: "canvastext", rgb: "rgb(0, 0, 0)" },
    SysColorEntry { name: "field", rgb: "rgb(255, 255, 255)" },
    SysColorEntry { name: "fieldtext", rgb: "rgb(0, 0, 0)" },
    SysColorEntry { name: "graytext", rgb: "rgb(109, 109, 109)" },
    SysColorEntry { name: "highlight", rgb: "rgb(0, 120, 215)" },
    SysColorEntry { name: "highlighttext", rgb: "rgb(255, 255, 255)" },
    SysColorEntry { name: "linktext", rgb: "rgb(0, 0, 238)" },
    SysColorEntry { name: "mark", rgb: "rgb(255, 255, 0)" },
    SysColorEntry { name: "marktext", rgb: "rgb(0, 0, 0)" },
    SysColorEntry { name: "selecteditem", rgb: "rgb(0, 120, 215)" },
    SysColorEntry { name: "selecteditemtext", rgb: "rgb(255, 255, 255)" },
    SysColorEntry { name: "visitedtext", rgb: "rgb(85, 26, 139)" },
    SysColorEntry { name: "accentcolor", rgb: "rgb(0, 120, 215)" },
    SysColorEntry { name: "accentcolortext", rgb: "rgb(255, 255, 255)" },
    SysColorEntry { name: "activeborder", rgb: "rgb(118, 118, 118)" },
    SysColorEntry { name: "activecaption", rgb: "rgb(0, 0, 0)" },
    SysColorEntry { name: "appworkspace", rgb: "rgb(255, 255, 255)" },
    SysColorEntry { name: "background", rgb: "rgb(255, 255, 255)" },
    SysColorEntry { name: "buttonhighlight", rgb: "rgb(239, 239, 239)" },
    SysColorEntry { name: "buttonshadow", rgb: "rgb(239, 239, 239)" },
    SysColorEntry { name: "captiontext", rgb: "rgb(0, 0, 0)" },
    SysColorEntry { name: "inactiveborder", rgb: "rgb(255, 255, 255)" },
    SysColorEntry { name: "inactivecaption", rgb: "rgb(255, 255, 255)" },
    SysColorEntry { name: "inactivecaptiontext", rgb: "rgb(109, 109, 109)" },
    SysColorEntry { name: "infobackground", rgb: "rgb(255, 255, 255)" },
    SysColorEntry { name: "infotext", rgb: "rgb(0, 0, 0)" },
    SysColorEntry { name: "menu", rgb: "rgb(255, 255, 255)" },
    SysColorEntry { name: "menutext", rgb: "rgb(0, 0, 0)" },
    SysColorEntry { name: "scrollbar", rgb: "rgb(255, 255, 255)" },
    SysColorEntry { name: "threeddarkshadow", rgb: "rgb(118, 118, 118)" },
    SysColorEntry { name: "threedface", rgb: "rgb(239, 239, 239)" },
    SysColorEntry { name: "threedhighlight", rgb: "rgb(239, 239, 239)" },
    SysColorEntry { name: "threedlightshadow", rgb: "rgb(239, 239, 239)" },
    SysColorEntry { name: "threedshadow", rgb: "rgb(239, 239, 239)" },
    SysColorEntry { name: "window", rgb: "rgb(255, 255, 255)" },
    SysColorEntry { name: "windowframe", rgb: "rgb(118, 118, 118)" },
    SysColorEntry { name: "windowtext", rgb: "rgb(0, 0, 0)" },
    SysColorEntry { name: "transparent", rgb: "rgba(0, 0, 0, 0)" },
    SysColorEntry { name: "currentcolor", rgb: "currentcolor" },
];

fn cssomContainsCI(hay: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (hay.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= hay.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(hay[i .. i + needle.len], needle)) return true;
    }
    return false;
}

@c fn qjs_parse_color_css4(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return jsNull();
    defer JS_FreeCString(ctx, ptr);
    const raw = unsafe { ptr.?[0..len] };
    const trimmed = std.mem.trim(u8, raw, " \t\r\n");
    if (trimmed.len == 0) return jsNull();

    // Check system colors + transparent + currentcolor
    for (entry of SYS_COLOR_TABLE) {
        if (std.ascii.eqlIgnoreCase(trimmed, entry.name)) {
            return jsNewString(ctx, entry.rgb);
        }
    }

    // Complex expressions (color-mix, contrast-color, relative color 'from', var/env, backslash escape) fall back to JS _c4
    if (std.mem.indexOfScalar(u8, trimmed, '\\') != null) return jsNull();
    const is_hsl_none = (std.ascii.startsWithIgnoreCase(trimmed, "hsl(") ||
        std.ascii.startsWithIgnoreCase(trimmed, "hsla(")) &&
        cssomContainsCI(trimmed, "none");
    const is_lch_angle = (std.ascii.startsWithIgnoreCase(trimmed, "lch(") ||
        std.ascii.startsWithIgnoreCase(trimmed, "oklch(")) &&
        (cssomContainsCI(trimmed, "rad") || cssomContainsCI(trimmed, "grad") || cssomContainsCI(trimmed, "turn"));
    if (std.mem.indexOf(u8, trimmed, "from") != null ||
        std.mem.indexOf(u8, trimmed, "FROM") != null ||
        std.ascii.startsWithIgnoreCase(trimmed, "hwb(") ||
        is_hsl_none ||
        is_lch_angle ||
        std.mem.indexOf(u8, trimmed, "color-mix") != null ||
        std.mem.indexOf(u8, trimmed, "contrast-color") != null ||
        std.mem.indexOf(u8, trimmed, "light-dark") != null ||
        std.mem.indexOf(u8, trimmed, "var(") != null ||
        std.mem.indexOf(u8, trimmed, "calc(") != null) {
        return jsNull();
    }

    let out_buf: [160]u8 = undefined;
    if (formatted := CssColor.parseColorToCssomString(trimmed, &out_buf)) {
        if (formatted.len > 0) return jsNewString(ctx, formatted);
    }
    return jsNull();
}

// ==================== serializeComputedTransform ====================

fn mat4Identity(): [16]f64 {
    let m: [16]f64 = [
        1.0, 0.0, 0.0, 0.0,
        0.0, 1.0, 0.0, 0.0,
        0.0, 0.0, 1.0, 0.0,
        0.0, 0.0, 0.0, 1.0,
    ];
    return m;
}

fn mat4Mul(a: [16]f64, b: [16]f64): [16]f64 {
    let out: [16]f64 = [0; 16];
    let col: usize = 0;
    while (col < 4) : (col += 1) {
        let row: usize = 0;
        while (row < 4) : (row += 1) {
            out[col * 4 + row] =
                a[0 * 4 + row] * b[col * 4 + 0] +
                a[1 * 4 + row] * b[col * 4 + 1] +
                a[2 * 4 + row] * b[col * 4 + 2] +
                a[3 * 4 + row] * b[col * 4 + 3];
        }
    }
    return out;
}

fn parseAngleRad(raw: []const u8): f64 {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len == 0) return 0.0;
    const pi = std.math.pi;
    if (s.len >= 4 && std.ascii.eqlIgnoreCase(s[s.len - 4 ..], "grad")) {
        const v = std.fmt.parseFloat(f64, s[0 .. s.len - 4]) catch 0.0;
        return v * pi / 200.0;
    }
    if (s.len >= 4 && std.ascii.eqlIgnoreCase(s[s.len - 4 ..], "turn")) {
        const v = std.fmt.parseFloat(f64, s[0 .. s.len - 4]) catch 0.0;
        return v * pi * 2.0;
    }
    if (s.len >= 3 && std.ascii.eqlIgnoreCase(s[s.len - 3 ..], "deg")) {
        const v = std.fmt.parseFloat(f64, s[0 .. s.len - 3]) catch 0.0;
        return v * pi / 180.0;
    }
    if (s.len >= 3 && std.ascii.eqlIgnoreCase(s[s.len - 3 ..], "rad")) {
        return std.fmt.parseFloat(f64, s[0 .. s.len - 3]) catch 0.0;
    }
    return std.fmt.parseFloat(f64, s) catch 0.0;
}

fn exactCosSin(raw: []const u8, out_cos: *f64, out_sin: *f64) {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len >= 3 && std.ascii.eqlIgnoreCase(s[s.len - 3 ..], "deg")) {
        const deg = std.fmt.parseFloat(f64, s[0 .. s.len - 3]) catch 0.0;
        const mod = @mod(@mod(deg, 360.0) + 360.0, 360.0);
        if (@abs(mod) < 1e-9 || @abs(mod - 360.0) < 1e-9) {
            out_cos.* = 1.0;
            out_sin.* = 0.0;
            return;
        }
        if (@abs(mod - 180.0) < 1e-9) {
            out_cos.* = -1.0;
            out_sin.* = 0.0;
            return;
        }
    }
    const rad = parseAngleRad(s);
    out_cos.* = @cos(rad);
    out_sin.* = @sin(rad);
}

fn isNonFiniteToken(s: []const u8): bool {
    return std.ascii.eqlIgnoreCase(s, "calc(NaN)") ||
        std.ascii.eqlIgnoreCase(s, "NaN") ||
        std.ascii.eqlIgnoreCase(s, "calc(infinity)") ||
        std.ascii.eqlIgnoreCase(s, "calc(-infinity)");
}

fn isNonFiniteCalcAt(s: []const u8, pos: usize): usize {
    const rest = s[pos + 5 ..];
    if (rest.len >= 4 && std.ascii.eqlIgnoreCase(rest[0..4], "NaN)")) return pos + 9;
    if (rest.len >= 9 && std.ascii.eqlIgnoreCase(rest[0..9], "infinity)")) return pos + 14;
    if (rest.len >= 10 && std.ascii.eqlIgnoreCase(rest[0..10], "-infinity)")) return pos + 15;
    return 0;
}

fn hasComplexTransformMath(s: []const u8): bool {
    if (std.mem.indexOf(u8, s, "min(") != null ||
        std.mem.indexOf(u8, s, "max(") != null ||
        std.mem.indexOf(u8, s, "clamp(") != null) {
        return true;
    }
    let pos: usize = 0;
    while (pos < s.len) {
        if (rel := std.mem.indexOf(u8, s[pos..], "calc(")) {
            const next_pos = isNonFiniteCalcAt(s, pos + rel);
            if (next_pos == 0) return true;
            pos = next_pos;
        } else {
            break;
        }
    }
    return false;
}

fn parseTransformLen(raw: []const u8, ref_px: f64): f64 {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len == 0 || isNonFiniteToken(s)) return 0.0;
    if (s[s.len - 1] == '%') {
        const v = std.fmt.parseFloat(f64, s[0 .. s.len - 1]) catch 0.0;
        return (v / 100.0) * ref_px;
    }
    if (s.len >= 2 && std.ascii.eqlIgnoreCase(s[s.len - 2 ..], "px")) {
        return std.fmt.parseFloat(f64, s[0 .. s.len - 2]) catch 0.0;
    }
    return std.fmt.parseFloat(f64, s) catch 0.0;
}

fn parseFloatTrim(raw: []const u8): f64 {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len == 0 || isNonFiniteToken(s)) return 0.0;
    return std.fmt.parseFloat(f64, s) catch 0.0;
}

fn formatMatrixNum(n_in: f64, buf: []u8): []const u8 {
    if (!std.math.isFinite(n_in) || @abs(n_in) < 1e-12) return "0";
    // Round to 6 significant digits for clean CSSOM output
    let n = n_in;
    const neg = n < 0.0;
    const abs_n = if (neg) -n else n;
    const exp_f = @floor(@log10(abs_n));
    const exp_i = @as(i32, @intFromFloat(exp_f));
    if (exp_i < -4 || exp_i >= 6) {
        const scale = std.math.pow(f64, 10.0, @as(f64, @floatFromInt(5 - exp_i)));
        const mant_rounded = @round(abs_n * scale) / 100000.0;
        const sign_str: []const u8 = if (neg) "-" else "";
        const exp_sign: []const u8 = if (exp_i >= 0) "+" else "-";
        const abs_exp = if (exp_i >= 0) exp_i else -exp_i;
        let tmp: [48]u8 = undefined;
        const raw = std.fmt.bufPrint(tmp[0..], "{d:.5}", .{ mant_rounded }) catch return "0";
        // Trim trailing zeros after decimal
        let end = raw.len;
        if (std.mem.indexOfScalar(u8, raw, '.') != null) {
            while (end > 0 && raw[end - 1] == '0') end -= 1;
            if (end > 0 && raw[end - 1] == '.') end -= 1;
        }
        if (abs_exp < 10) {
            return std.fmt.bufPrint(buf, "{s}{s}e{s}0{d}", .{ sign_str, raw[0..end], exp_sign, abs_exp }) catch "0";
        }
        return std.fmt.bufPrint(buf, "{s}{s}e{s}{d}", .{ sign_str, raw[0..end], exp_sign, abs_exp }) catch "0";
    }
    const sig_scale = std.math.pow(f64, 10.0, @as(f64, @floatFromInt(5 - exp_i)));
    const rounded = @round(n * sig_scale) / sig_scale;
    if (@abs(rounded) < 1e-12) return "0";
    const s = std.fmt.bufPrint(buf, "{d}", .{ rounded }) catch return "0";
    if (std.mem.eql(u8, s, "-0")) return "0";
    return s;
}

@c fn qjs_serialize_transform(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsNull();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return jsNull();
    defer JS_FreeCString(ctx, ptr);
    let ref_w: f64 = 0.0;
    let ref_h: f64 = 0.0;
    * = JS_ToFloat64(ctx, &ref_w, unsafe { argv[1] });
    * = JS_ToFloat64(ctx, &ref_h, unsafe { argv[2] });

    const raw = unsafe { ptr.?[0..len] };
    const trimmed = std.mem.trim(u8, raw, " \t\r\n");
    if (trimmed.len == 0 || std.mem.eql(u8, trimmed, "none")) {
        return jsNewString(ctx, trimmed);
    }
    // Complex calc/min/max/clamp inside transform args fall back to JS
    if (hasComplexTransformMath(trimmed)) {
        return jsNull();
    }

    let m = mat4Identity();
    let matched = false;
    let pos: usize = 0;

    while (pos < trimmed.len) {
        while (pos < trimmed.len && (trimmed[pos] == ' ' || trimmed[pos] == '\t' || trimmed[pos] == '\n' || trimmed[pos] == '\r')) {
            pos += 1;
        }
        if (pos >= trimmed.len) break;
        const name_start = pos;
        while (pos < trimmed.len && trimmed[pos] != '(' && trimmed[pos] != ' ') {
            pos += 1;
        }
        if (pos >= trimmed.len || trimmed[pos] != '(') {
            return jsNewString(ctx, trimmed);
        }
        const fn_name = trimmed[name_start..pos];
        pos += 1; // skip '('
        const args_start = pos;
        let depth: i32 = 1;
        while (pos < trimmed.len && depth > 0) {
            if (trimmed[pos] == '(') depth += 1
            else if (trimmed[pos] == ')') depth -= 1;
            pos += 1;
        }
        if (depth != 0) return jsNewString(ctx, trimmed);
        const args_str = trimmed[args_start .. pos - 1];

        // Split args by ',' (max 16 args)
        let args: [16][]const u8 = undefined;
        let nargs: usize = 0;
        let it = std.mem.splitScalar(u8, args_str, ',');
        while (part := it.next()) {
            if (nargs < 16) {
                args[nargs] = std.mem.trim(u8, part, " \t\r\n");
                nargs += 1;
            }
        }

        let b = mat4Identity();
        if (std.ascii.eqlIgnoreCase(fn_name, "scale")) {
            if (nargs < 1) return jsNewString(ctx, trimmed);
            const sx = parseFloatTrim(args[0]);
            const sy = if (nargs >= 2) parseFloatTrim(args[1]) else sx;
            b[0] = sx;
            b[5] = sy;
            matched = true;
        } else if (std.ascii.eqlIgnoreCase(fn_name, "scalex")) {
            if (nargs < 1) return jsNewString(ctx, trimmed);
            b[0] = parseFloatTrim(args[0]);
            matched = true;
        } else if (std.ascii.eqlIgnoreCase(fn_name, "scaley")) {
            if (nargs < 1) return jsNewString(ctx, trimmed);
            b[5] = parseFloatTrim(args[0]);
            matched = true;
        } else if (std.ascii.eqlIgnoreCase(fn_name, "scalez")) {
            if (nargs < 1) return jsNewString(ctx, trimmed);
            b[10] = parseFloatTrim(args[0]);
            matched = true;
        } else if (std.ascii.eqlIgnoreCase(fn_name, "scale3d")) {
            if (nargs < 3) return jsNewString(ctx, trimmed);
            b[0] = parseFloatTrim(args[0]);
            b[5] = parseFloatTrim(args[1]);
            b[10] = parseFloatTrim(args[2]);
            matched = true;
        } else if (std.ascii.eqlIgnoreCase(fn_name, "translate")) {
            if (nargs < 1) return jsNewString(ctx, trimmed);
            b[12] = parseTransformLen(args[0], ref_w);
            b[13] = if (nargs >= 2) parseTransformLen(args[1], ref_h) else 0.0;
            matched = true;
        } else if (std.ascii.eqlIgnoreCase(fn_name, "translatex")) {
            if (nargs < 1) return jsNewString(ctx, trimmed);
            b[12] = parseTransformLen(args[0], ref_w);
            matched = true;
        } else if (std.ascii.eqlIgnoreCase(fn_name, "translatey")) {
            if (nargs < 1) return jsNewString(ctx, trimmed);
            b[13] = parseTransformLen(args[0], ref_h);
            matched = true;
        } else if (std.ascii.eqlIgnoreCase(fn_name, "translatez")) {
            if (nargs < 1) return jsNewString(ctx, trimmed);
            b[14] = parseTransformLen(args[0], 0.0);
            matched = true;
        } else if (std.ascii.eqlIgnoreCase(fn_name, "translate3d")) {
            if (nargs < 3) return jsNewString(ctx, trimmed);
            b[12] = parseTransformLen(args[0], ref_w);
            b[13] = parseTransformLen(args[1], ref_h);
            b[14] = parseTransformLen(args[2], 0.0);
            matched = true;
        } else if (std.ascii.eqlIgnoreCase(fn_name, "rotate") || std.ascii.eqlIgnoreCase(fn_name, "rotatez")) {
            if (nargs < 1) return jsNewString(ctx, trimmed);
            let c: f64 = 1.0;
            let s: f64 = 0.0;
            exactCosSin(args[0], &c, &s);
            b[0] = c; b[1] = s;
            b[4] = -s; b[5] = c;
            matched = true;
        } else if (std.ascii.eqlIgnoreCase(fn_name, "rotatex")) {
            if (nargs < 1) return jsNewString(ctx, trimmed);
            let c: f64 = 1.0;
            let s: f64 = 0.0;
            exactCosSin(args[0], &c, &s);
            b[5] = c; b[6] = s;
            b[9] = -s; b[10] = c;
            matched = true;
        } else if (std.ascii.eqlIgnoreCase(fn_name, "rotatey")) {
            if (nargs < 1) return jsNewString(ctx, trimmed);
            let c: f64 = 1.0;
            let s: f64 = 0.0;
            exactCosSin(args[0], &c, &s);
            b[0] = c; b[2] = -s;
            b[8] = s; b[10] = c;
            matched = true;
        } else if (std.ascii.eqlIgnoreCase(fn_name, "rotate3d")) {
            if (nargs < 4) return jsNewString(ctx, trimmed);
            let x = parseFloatTrim(args[0]);
            let y = parseFloatTrim(args[1]);
            let z = parseFloatTrim(args[2]);
            const norm = @sqrt(x * x + y * y + z * z);
            if (norm > 0.0) {
                x /= norm; y /= norm; z /= norm;
                let c: f64 = 1.0;
                let s: f64 = 0.0;
                exactCosSin(args[3], &c, &s);
                const t = 1.0 - c;
                b[0] = t * x * x + c; b[1] = t * x * y + s * z; b[2] = t * x * z - s * y;
                b[4] = t * x * y - s * z; b[5] = t * y * y + c; b[6] = t * y * z + s * x;
                b[8] = t * x * z + s * y; b[9] = t * y * z - s * x; b[10] = t * z * z + c;
            }
            matched = true;
        } else if (std.ascii.eqlIgnoreCase(fn_name, "skew")) {
            if (nargs < 1) return jsNewString(ctx, trimmed);
            const ax = parseAngleRad(args[0]);
            const ay = if (nargs >= 2) parseAngleRad(args[1]) else 0.0;
            b[4] = @tan(ax);
            b[1] = @tan(ay);
            matched = true;
        } else if (std.ascii.eqlIgnoreCase(fn_name, "skewx")) {
            if (nargs < 1) return jsNewString(ctx, trimmed);
            b[4] = @tan(parseAngleRad(args[0]));
            matched = true;
        } else if (std.ascii.eqlIgnoreCase(fn_name, "skewy")) {
            if (nargs < 1) return jsNewString(ctx, trimmed);
            b[1] = @tan(parseAngleRad(args[0]));
            matched = true;
        } else if (std.ascii.eqlIgnoreCase(fn_name, "perspective")) {
            if (nargs < 1) return jsNewString(ctx, trimmed);
            const d = parseTransformLen(args[0], 0.0);
            if (d > 0.0) b[11] = -1.0 / d;
            matched = true;
        } else if (std.ascii.eqlIgnoreCase(fn_name, "matrix")) {
            if (nargs < 6) return jsNewString(ctx, trimmed);
            b[0] = parseFloatTrim(args[0]);
            b[1] = parseFloatTrim(args[1]);
            b[4] = parseFloatTrim(args[2]);
            b[5] = parseFloatTrim(args[3]);
            b[12] = parseFloatTrim(args[4]);
            b[13] = parseFloatTrim(args[5]);
            matched = true;
        } else if (std.ascii.eqlIgnoreCase(fn_name, "matrix3d")) {
            if (nargs < 16) return jsNewString(ctx, trimmed);
            let k: usize = 0;
            while (k < 16) : (k += 1) {
                b[k] = parseFloatTrim(args[k]);
            }
            matched = true;
        } else {
            return jsNewString(ctx, trimmed);
        }

        m = mat4Mul(m, b);
    }

    if (!matched) return jsNewString(ctx, trimmed);

    const eps: f64 = 1e-12;
    const is_2d =
        @abs(m[2]) < eps && @abs(m[3]) < eps &&
        @abs(m[6]) < eps && @abs(m[7]) < eps &&
        @abs(m[8]) < eps && @abs(m[9]) < eps &&
        @abs(m[10] - 1.0) < eps && @abs(m[11]) < eps &&
        @abs(m[14]) < eps && @abs(m[15] - 1.0) < eps;

    let out_buf: [512]u8 = undefined;
    let n0: [32]u8 = undefined;
    let n1: [32]u8 = undefined;
    let n2: [32]u8 = undefined;
    let n3: [32]u8 = undefined;
    let n4: [32]u8 = undefined;
    let n5: [32]u8 = undefined;

    if (is_2d) {
        const res = std.fmt.bufPrint(out_buf[0..], "matrix({s}, {s}, {s}, {s}, {s}, {s})", .{
            formatMatrixNum(m[0], n0[0..]),
            formatMatrixNum(m[1], n1[0..]),
            formatMatrixNum(m[4], n2[0..]),
            formatMatrixNum(m[5], n3[0..]),
            formatMatrixNum(m[12], n4[0..]),
            formatMatrixNum(m[13], n5[0..]),
        }) catch return jsNull();
        return jsNewString(ctx, res);
    }

    let tmp_n: [16][32]u8 = undefined;
    let strs: [16][]const u8 = undefined;
    let idx: usize = 0;
    while (idx < 16) : (idx += 1) {
        strs[idx] = formatMatrixNum(m[idx], tmp_n[idx][0..]);
    }
    const res3d = std.fmt.bufPrint(
        out_buf[0..],
        "matrix3d({s}, {s}, {s}, {s}, {s}, {s}, {s}, {s}, {s}, {s}, {s}, {s}, {s}, {s}, {s}, {s})",
        .{ strs[0], strs[1], strs[2], strs[3], strs[4], strs[5], strs[6], strs[7], strs[8], strs[9], strs[10], strs[11], strs[12], strs[13], strs[14], strs[15] },
    ) catch return jsNull();
    return jsNewString(ctx, res3d);
}

pub fn registerCssomHelpers(ctx: *JSContext, global_obj: JSValue) {
    defineMethod(ctx, global_obj, "__capsurf_css_eval_supports", qjs_css_eval_supports, 1);
    defineMethod(ctx, global_obj, "__capsurf_css_decl_supported", qjs_css_decl_supported, 2);
    defineMethod(ctx, global_obj, "__capsurf_named_color_rgb", qjs_named_color_rgb, 1);
    defineMethod(ctx, global_obj, "__capsurf_validate_easing", qjs_validate_easing, 1);
    defineMethod(ctx, global_obj, "__capsurf_eval_easing", qjs_eval_easing, 2);
    defineMethod(ctx, global_obj, "__capsurf_parse_color_css4", qjs_parse_color_css4, 1);
    defineMethod(ctx, global_obj, "__capsurf_serialize_transform", qjs_serialize_transform, 3);
}
