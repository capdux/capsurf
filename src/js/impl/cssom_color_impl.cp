// src/js/impl/cssom_color_impl.cp
// Pure CP CSS Color 4 parser, color space converter, and relative color engine.
// Sunk from src/js/shim/cssom.js (lookupNamedColorRgb, normalizeSingleColor,
// resolveRelativeColor, normalizeCssColor and _c4 helpers).

import { CssColor } from "cap:css";
import { OwnedBytes, ManagedVec } from "cap:col";
import {
    JSContext,
    JSValue,
    JS_TAG_STRING,
    JS_DupValue,
    JS_ToCStringLen2,
    JS_FreeCString,
    jsUndefined,
    jsNull,
    jsNewString,
    defineMethod,
} from "../qjs_engine.cp";

// =========================================================================
// 1. Basic Character & String Helpers
// =========================================================================

fn isCssWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0c' || c == '\x0b';
}

fn trimCss(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\n\r\x0c\x0b");
}

fn isAlpha(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

fn isDigit(c: u8): bool {
    return c >= '0' && c <= '9';
}

fn isHexDigit(c: u8): bool {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

fn isIdentChar(c: u8): bool {
    return isAlpha(c) || isDigit(c) || c == '_' || c == '-';
}

fn toLowerAscii(c: u8): u8 {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

fn toLowerAlloc(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out = OwnedBytes.init(alloc);
    out.reserve(s.len) catch return s;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out.appendByte(toLowerAscii(s[i])) catch return s;
    }
    const owned = out.toOwnedSlice() catch return s;
    return owned;
}

fn startsWithIgnoreCase(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return std.ascii.eqlIgnoreCase(s[0..prefix.len], prefix);
}

fn endsWithIgnoreCase(s: []const u8, suffix: []const u8): bool {
    if (s.len < suffix.len) return false;
    return std.ascii.eqlIgnoreCase(s[s.len - suffix.len ..], suffix);
}

fn containsIgnoreCase(hay: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (hay.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= hay.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(hay[i .. i + needle.len], needle)) return true;
    }
    return false;
}

fn containsWordIgnoreCase(hay: []const u8, word: []const u8): bool {
    if (word.len == 0 || hay.len < word.len) return false;
    let i: usize = 0;
    while (i + word.len <= hay.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(hay[i .. i + word.len], word)) {
            const left_ok = i == 0 || !isIdentChar(hay[i - 1]);
            const right_ok = i + word.len == hay.len || !isIdentChar(hay[i + word.len]);
            if (left_ok && right_ok) return true;
        }
    }
    return false;
}

// =========================================================================
// 2. Number Parsing & Formatting Helpers (JS-compatible)
// =========================================================================

fn jsParseFloat(raw: []const u8): f64 {
    const s = trimCss(raw);
    if (s.len == 0) return std.math.nan(f64);
    let i: usize = 0;
    if (s[i] == '+' || s[i] == '-') i += 1;
    let has_digits = false;
    while (i < s.len && isDigit(s[i])) : (i += 1) {
        has_digits = true;
    }
    if (i < s.len && s[i] == '.') {
        i += 1;
        while (i < s.len && isDigit(s[i])) : (i += 1) {
            has_digits = true;
        }
    }
    if (!has_digits) return std.math.nan(f64);
    if (i < s.len && (s[i] == 'e' || s[i] == 'E')) {
        let exp_idx = i + 1;
        if (exp_idx < s.len && (s[exp_idx] == '+' || s[exp_idx] == '-')) exp_idx += 1;
        if (exp_idx < s.len && isDigit(s[exp_idx])) {
            i = exp_idx;
            while (i < s.len && isDigit(s[i])) : (i += 1) {}
        }
    }
    return std.fmt.parseFloat(f64, s[0..i]) catch std.math.nan(f64);
}

fn isStrictJsNumber(raw: []const u8): bool {
    const s = trimCss(raw);
    if (s.len == 0) return false;
    let i: usize = 0;
    if (s[i] == '+' || s[i] == '-') i += 1;
    let has_digits = false;
    while (i < s.len && isDigit(s[i])) : (i += 1) {
        has_digits = true;
    }
    if (i < s.len && s[i] == '.') {
        i += 1;
        while (i < s.len && isDigit(s[i])) : (i += 1) {
            has_digits = true;
        }
    }
    if (!has_digits) return false;
    if (i < s.len && (s[i] == 'e' || s[i] == 'E')) {
        i += 1;
        if (i < s.len && (s[i] == '+' || s[i] == '-')) i += 1;
        if (i >= s.len || !isDigit(s[i])) return false;
        while (i < s.len && isDigit(s[i])) : (i += 1) {}
    }
    return i == s.len;
}

fn trimTrailingZeros(s: []const u8): []const u8 {
    if (std.mem.indexOfScalar(u8, s, '.') == null) return s;
    let end = s.len;
    while (end > 0 && s[end - 1] == '0') : (end -= 1) {}
    if (end > 0 && s[end - 1] == '.') end -= 1;
    return s[0..end];
}

fn finishFixed(s: []const u8): []const u8 {
    const trimmed = trimTrailingZeros(s);
    if (trimmed.len == 0 || std.mem.eql(u8, trimmed, "-0")) return "0";
    return trimmed;
}

fn fmtFixed(alloc: std.mem.Allocator, val: f64, decimals: u8): []const u8 {
    if (std.math.isNan(val) || !std.math.isFinite(val)) return "0";
    const scale = std.math.pow(f64, 10.0, @as(f64, @floatFromInt(decimals)));
    let rounded = @round(val * scale) / scale;
    if (@abs(rounded) == 0.0) return "0";
    if (decimals == 3) {
        return finishFixed(std.fmt.allocPrint(alloc, "{d:.3}", .{rounded}) catch return "0");
    } else if (decimals == 8) {
        return finishFixed(std.fmt.allocPrint(alloc, "{d:.8}", .{rounded}) catch return "0");
    } else if (decimals == 10) {
        return finishFixed(std.fmt.allocPrint(alloc, "{d:.10}", .{rounded}) catch return "0");
    }
    return finishFixed(std.fmt.allocPrint(alloc, "{d:.6}", .{rounded}) catch return "0");
}

fn fmtPrecision6(alloc: std.mem.Allocator, val: f64): []const u8 {
    if (std.math.isNan(val) || !std.math.isFinite(val)) return "0";
    if (@abs(val) < 1e-12) return "0";
    const a = @abs(val);
    let decimals: u8 = 6;
    if (a >= 100.0) {
        decimals = 3;
    } else if (a >= 10.0) {
        decimals = 4;
    } else if (a >= 1.0) {
        decimals = 5;
    } else if (a >= 0.1) {
        decimals = 6;
    } else if (a >= 0.01) {
        decimals = 7;
    } else if (a >= 0.001) {
        decimals = 8;
    } else {
        decimals = 10;
    }
    return fmtFixed(alloc, val, decimals);
}

fn fmtNumPlain(alloc: std.mem.Allocator, val: f64): []const u8 {
    if (std.math.isNan(val)) return "NaN";
    if (!std.math.isFinite(val)) {
        return if (val < 0.0) "-Infinity" else "Infinity";
    }
    if (@abs(val) == 0.0) return "0";
    return std.fmt.allocPrint(alloc, "{d}", .{val}) catch "0";
}

fn fmtNum(alloc: std.mem.Allocator, n: f64?): []const u8 {
    if (v := n) {
        if (!std.math.isFinite(v)) return "0";
        if (@abs(v) < 1e-7) return "0";
        return fmtFixed(alloc, v, 6);
    }
    return "none";
}

// =========================================================================
// 3. CSS Tokenization & Splitting Helpers
// =========================================================================

let empty_strs: [0][]const u8 = [];

fn splitCssTokens(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let list = ManagedVec<[]const u8>.init(alloc);
    let cur = OwnedBytes.init(alloc);
    let depth: i32 = 0;
    let quote: u8 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (quote != 0) {
            cur.appendByte(ch) catch {};
            if (ch == '\\' && i + 1 < s.len) {
                i += 1;
                cur.appendByte(s[i]) catch {};
                continue;
            }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            cur.appendByte(ch) catch {};
            continue;
        }
        if (ch == '\\' && i + 1 < s.len) {
            cur.appendByte(ch) catch {};
            i += 1;
            cur.appendByte(s[i]) catch {};
            continue;
        }
        if (ch == '(') {
            depth += 1;
        } else if (ch == ')' && depth > 0) {
            depth -= 1;
        }
        if (depth == 0 && isCssWs(ch)) {
            if (cur.items.len > 0) {
                list.push(cur.toOwnedSlice() catch "") catch {};
            }
        } else {
            cur.appendByte(ch) catch {};
        }
    }
    if (cur.items.len > 0) {
        list.push(cur.toOwnedSlice() catch "") catch {};
    }
    return list.toOwnedSlice() catch empty_strs[0..0];
}

fn splitTopSlash(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let list = ManagedVec<[]const u8>.init(alloc);
    let start: usize = 0;
    let depth: i32 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (ch == '(') {
            depth += 1;
        } else if (ch == ')' && depth > 0) {
            depth -= 1;
        }
        if (depth == 0 && ch == '/') {
            list.push(trimCss(s[start..i])) catch {};
            start = i + 1;
        }
    }
    list.push(trimCss(s[start..])) catch {};
    return list.toOwnedSlice() catch empty_strs[0..0];
}

fn hasTopLevelComma(s: []const u8): bool {
    let depth: i32 = 0;
    for (ch of s) {
        if (ch == '(') {
            depth += 1;
        } else if (ch == ')' && depth > 0) {
            depth -= 1;
        } else if (depth == 0 && ch == ',') {
            return true;
        }
    }
    return false;
}

fn splitColorCh(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    if (std.mem.indexOfScalar(u8, s, ',') != null) {
        let list = ManagedVec<[]const u8>.init(alloc);
        let start: usize = 0;
        let depth: i32 = 0;
        let i: usize = 0;
        while (i < s.len) : (i += 1) {
            const ch = s[i];
            if (ch == '(') {
                depth += 1;
            } else if (ch == ')' && depth > 0) {
                depth -= 1;
            }
            if (depth == 0 && ch == ',') {
                const part = trimCss(s[start..i]);
                if (part.len > 0) list.push(part) catch {};
                start = i + 1;
            }
        }
        const tail = trimCss(s[start..]);
        if (tail.len > 0) list.push(tail) catch {};
        return list.toOwnedSlice() catch empty_strs[0..0];
    }
    return splitCssTokens(alloc, s);
}

fn joinSpace(alloc: std.mem.Allocator, items: [][]const u8): []const u8 {
    let buf = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < items.len) : (i += 1) {
        if (i > 0) buf.appendByte(' ') catch {};
        buf.appendSlice(items[i]) catch {};
    }
    return buf.toOwnedSlice() catch "";
}

// =========================================================================
// 4. Math & Color Space Conversion Engine (_c4 equivalents)
// =========================================================================

fn srgbToLin(c: f64): f64 {
    const a = @abs(c);
    const s: f64 = if (c < 0.0) -1.0 else 1.0;
    if (a <= 0.04045) return c / 12.92;
    return s * std.math.pow(f64, (a + 0.055) / 1.055, 2.4);
}

fn linToSrgb(c: f64): f64 {
    const a = @abs(c);
    const s: f64 = if (c < 0.0) -1.0 else 1.0;
    if (a <= 0.0031308) return 12.92 * c;
    return s * (1.055 * std.math.pow(f64, a, 1.0 / 2.4) - 0.055);
}

fn a98ToLin(c: f64): f64 {
    const s: f64 = if (c < 0.0) -1.0 else if (c > 0.0) 1.0 else 0.0;
    return s * std.math.pow(f64, @abs(c), 563.0 / 256.0);
}

fn linToA98(c: f64): f64 {
    const s: f64 = if (c < 0.0) -1.0 else if (c > 0.0) 1.0 else 0.0;
    return s * std.math.pow(f64, @abs(c), 256.0 / 563.0);
}

fn prophotoToLin(c: f64): f64 {
    const a = @abs(c);
    const s: f64 = if (c < 0.0) -1.0 else if (c > 0.0) 1.0 else 0.0;
    if (a <= 16.0 / 512.0) return c / 16.0;
    return s * std.math.pow(f64, a, 1.8);
}

fn linToProphoto(c: f64): f64 {
    const a = @abs(c);
    const s: f64 = if (c < 0.0) -1.0 else if (c > 0.0) 1.0 else 0.0;
    if (a < 1.0 / 512.0) return 16.0 * c;
    return s * std.math.pow(f64, a, 1.0 / 1.8);
}

fn rec2020ToLin(c: f64): f64 {
    const a: f64 = 1.09929682680944;
    const b: f64 = 0.018053968510807;
    const ac = @abs(c);
    const s: f64 = if (c < 0.0) -1.0 else if (c > 0.0) 1.0 else 0.0;
    if (ac < b * 4.5) return c / 4.5;
    return s * std.math.pow(f64, (ac + a - 1.0) / a, 1.0 / 0.45);
}

fn linToRec2020(c: f64): f64 {
    const a: f64 = 1.09929682680944;
    const b: f64 = 0.018053968510807;
    const ac = @abs(c);
    const s: f64 = if (c < 0.0) -1.0 else if (c > 0.0) 1.0 else 0.0;
    if (ac < b) return 4.5 * c;
    return s * (a * std.math.pow(f64, ac, 0.45) - (a - 1.0));
}

fn linSrgbToXyzD65(r: f64, g: f64, b: f64): [3]f64 {
    return arr3(
        0.4123907992659595 * r + 0.357584339383878 * g + 0.1804807884018343 * b,
        0.21263900587151036 * r + 0.715168678767756 * g + 0.07219231536073371 * b,
        0.01933081871559185 * r + 0.11919477979462599 * g + 0.9505321522496607 * b,
    );
}

fn xyzD65ToLinSrgb(x: f64, y: f64, z: f64): [3]f64 {
    return arr3(
        3.2409699419045213 * x - 1.5373831775700935 * y - 0.4986107602930033 * z,
        -0.9692436362808798 * x + 1.8759675015077206 * y + 0.04155505740717561 * z,
        0.05563007969699361 * x - 0.20397695888897657 * y + 1.0569715142428786 * z,
    );
}

fn linP3ToXyzD65(r: f64, g: f64, b: f64): [3]f64 {
    return arr3(
        0.4865709486482162 * r + 0.26566769316909306 * g + 0.1982172852343625 * b,
        0.2289745640697488 * r + 0.6917385218365064 * g + 0.079286914093745 * b,
        0.04511338185890264 * g + 1.043944368900976 * b,
    );
}

fn xyzD65ToLinP3(x: f64, y: f64, z: f64): [3]f64 {
    return arr3(
        2.493496911941425 * x - 0.9313836179191239 * y - 0.40271078445071684 * z,
        -0.8294889695615747 * x + 1.7626640603183463 * y + 0.023624685841943577 * z,
        0.03584583024378447 * x - 0.07617238926804182 * y + 0.9568845240076872 * z,
    );
}

fn linA98ToXyzD65(r: f64, g: f64, b: f64): [3]f64 {
    return arr3(
        0.5766690429101305 * r + 0.1855582379065463 * g + 0.1882286462349947 * b,
        0.29734497525053605 * r + 0.6273635662554661 * g + 0.07529145849399788 * b,
        0.02703136138641234 * r + 0.07068885253582723 * g + 0.9913375368376388 * b,
    );
}

fn xyzD65ToLinA98(x: f64, y: f64, z: f64): [3]f64 {
    return arr3(
        2.0415879038107465 * x - 0.5650069742788596 * y - 0.34473135077832956 * z,
        -0.9692436362808795 * x + 1.8759675015077202 * y + 0.04155505740717557 * z,
        0.013444280632031142 * x - 0.11836239223101838 * y + 1.0151749943912054 * z,
    );
}

fn linRec2020ToXyzD65(r: f64, g: f64, b: f64): [3]f64 {
    return arr3(
        0.6369580483012914 * r + 0.14461690358620832 * g + 0.1688809751641721 * b,
        0.2627002120112671 * r + 0.6779980715188708 * g + 0.05930171646986196 * b,
        0.028072693049087428 * g + 1.060985057710791 * b,
    );
}

fn xyzD65ToLinRec2020(x: f64, y: f64, z: f64): [3]f64 {
    return arr3(
        1.7166511879712674 * x - 0.35567078377639233 * y - 0.25336628137365974 * z,
        -0.6666843518324892 * x + 1.6164812366349395 * y + 0.01576854581391113 * z,
        0.017639857445310783 * x - 0.042770613257808524 * y + 0.9421031212354738 * z,
    );
}

fn linProphotoToXyzD50(r: f64, g: f64, b: f64): [3]f64 {
    return arr3(
        0.7977604896723027 * r + 0.13518583717574031 * g + 0.0313493495815248 * b,
        0.2880711282292934 * r + 0.7118432178101014 * g + 0.00008565396060525902 * b,
        0.8251046025104601 * b,
    );
}

fn xyzD50ToLinProphoto(x: f64, y: f64, z: f64): [3]f64 {
    return arr3(
        1.3457989731028281 * x - 0.25558010007997534 * y - 0.05110628506753401 * z,
        -0.5446224939028347 * x + 1.5082327413132781 * y + 0.02053603239147973 * z,
        1.2119675456389454 * z,
    );
}

fn xyzD65ToXyzD50(x: f64, y: f64, z: f64): [3]f64 {
    return arr3(
        1.0479298208405488 * x + 0.022946793341019088 * y - 0.05019222954313557 * z,
        0.029627815688159344 * x + 0.990434484573249 * y - 0.01707382502938514 * z,
        -0.009243058152591178 * x + 0.015055144896577895 * y + 0.7518742899580008 * z,
    );
}

fn xyzD50ToXyzD65(x: f64, y: f64, z: f64): [3]f64 {
    return arr3(
        0.9554734527042182 * x - 0.023098536874261423 * y + 0.0632593086610217 * z,
        -0.028369706963208136 * x + 1.0099954580058226 * y + 0.021041398966943008 * z,
        0.012314001688319899 * x - 0.020507696433477912 * y + 1.3303659366080753 * z,
    );
}

const D50_X: f64 = 0.3457 / 0.3585;
const D50_Y: f64 = 1.0;
const D50_Z: f64 = (1.0 - 0.3457 - 0.3585) / 0.3585;

fn labF(t: f64): f64 {
    if (t > 216.0 / 24389.0) return std.math.cbrt(t);
    return (24389.0 / 27.0 * t + 16.0) / 116.0;
}

fn xyzD50ToLab(x: f64, y: f64, z: f64): [3]f64 {
    const fx = labF(x / D50_X);
    const fy = labF(y / D50_Y);
    const fz = labF(z / D50_Z);
    return arr3(116.0 * fy - 16.0, 500.0 * (fx - fy), 200.0 * (fy - fz));
}

fn labToXyzD50(L: f64, a: f64, b: f64): [3]f64 {
    const k: f64 = 24389.0 / 27.0;
    const e: f64 = 216.0 / 24389.0;
    const f1 = (L + 16.0) / 116.0;
    const f0 = a / 500.0 + f1;
    const f2 = f1 - b / 200.0;
    const xr = if (f0 * f0 * f0 > e) f0 * f0 * f0 else (116.0 * f0 - 16.0) / k;
    const yr = if (L > k * e) std.math.pow(f64, (L + 16.0) / 116.0, 3.0) else L / k;
    const zr = if (f2 * f2 * f2 > e) f2 * f2 * f2 else (116.0 * f2 - 16.0) / k;
    return arr3(xr * D50_X, yr * D50_Y, zr * D50_Z);
}

fn linSrgbToOklab(lr: f64, lg: f64, lb: f64): [3]f64 {
    const l_ = std.math.cbrt(0.4122214708 * lr + 0.5363325363 * lg + 0.0514459929 * lb);
    const m_ = std.math.cbrt(0.2119034982 * lr + 0.6806995451 * lg + 0.1073969566 * lb);
    const s_ = std.math.cbrt(0.0883024619 * lr + 0.2817188376 * lg + 0.6299787005 * lb);
    return arr3(
        0.2104542553 * l_ + 0.7936177850 * m_ - 0.0040720468 * s_,
        1.9779984951 * l_ - 2.4285922050 * m_ + 0.4505937099 * s_,
        0.0259040371 * l_ + 0.7827717662 * m_ - 0.8086757660 * s_,
    );
}

fn oklabToLinSrgb(L: f64, a: f64, b: f64): [3]f64 {
    const l_ = L + 0.3963377774 * a + 0.2158037573 * b;
    const m_ = L - 0.1055613458 * a - 0.0638541728 * b;
    const s_ = L - 0.0894841775 * a - 1.2914855480 * b;
    const l = l_ * l_ * l_;
    const m = m_ * m_ * m_;
    const s = s_ * s_ * s_;
    return arr3(
        4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s,
        -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s,
        -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s,
    );
}

fn srgbToHsl(r: f64, g: f64, b: f64): [3](f64?) {
    const maxv = @max(r, @max(g, b));
    const minv = @min(r, @min(g, b));
    const d = maxv - minv;
    const l = (minv + maxv) / 2.0;
    let h: f64? = null;
    let s: f64 = 0.0;
    if (d > 1e-7) {
        s = if (l == 0.0 || l == 1.0) 0.0 else (maxv - l) / @min(l, 1.0 - l);
        let hv: f64 = 0.0;
        if (maxv == r) {
            hv = (g - b) / d + (if (g < b) @as(f64, 6.0) else @as(f64, 0.0));
        } else if (maxv == g) {
            hv = (b - r) / d + 2.0;
        } else {
            hv = (r - g) / d + 4.0;
        }
        hv *= 60.0;
        if (s < 0.0) {
            hv = @mod(hv + 180.0, 360.0);
            s = -s;
        }
        h = hv;
    }
    return arr3Opt(h, s * 100.0, l * 100.0);
}

fn hslChannel(n: f64, hh: f64, l: f64, a: f64): f64 {
    const k = @mod(n + hh / 30.0, 12.0);
    return l - a * @max(-1.0, @min(k - 3.0, @min(9.0 - k, 1.0)));
}

fn hslToSrgb(h: f64?, sPct: f64, lPct: f64): [3]f64 {
    let hh: f64 = 0.0;
    if (hv := h) {
        hh = @mod(@mod(hv, 360.0) + 360.0, 360.0);
    }
    const s = sPct / 100.0;
    const l = lPct / 100.0;
    const a = s * @min(l, 1.0 - l);
    return arr3(hslChannel(0.0, hh, l, a), hslChannel(8.0, hh, l, a), hslChannel(4.0, hh, l, a));
}

fn srgbToHwb(r: f64, g: f64, b: f64): [3](f64?) {
    const maxv = @max(r, @max(g, b));
    const minv = @min(r, @min(g, b));
    const d = maxv - minv;
    let h: f64? = null;
    if (d > 1e-7) {
        let hv: f64 = 0.0;
        if (maxv == r) {
            hv = (g - b) / d + (if (g < b) @as(f64, 6.0) else @as(f64, 0.0));
        } else if (maxv == g) {
            hv = (b - r) / d + 2.0;
        } else {
            hv = (r - g) / d + 4.0;
        }
        h = hv * 60.0;
    }
    const w = minv * 100.0;
    const bk = (1.0 - maxv) * 100.0;
    if (w + bk >= 100.0 - 1e-5) h = null;
    return arr3Opt(h, w, bk);
}

fn hwbChannel(n: f64, hh: f64): f64 {
    const k = @mod(n + hh / 30.0, 12.0);
    return 0.5 - 0.5 * @max(-1.0, @min(k - 3.0, @min(9.0 - k, 1.0)));
}

fn hwbToSrgb(h: f64?, wPct: f64, bPct: f64): [3]f64 {
    const w = wPct / 100.0;
    const bk = bPct / 100.0;
    if (w + bk >= 1.0) {
        const g = w / (w + bk);
        return arr3(g, g, g);
    }
    let hh: f64 = 0.0;
    if (hv := h) {
        hh = @mod(@mod(hv, 360.0) + 360.0, 360.0);
    }
    const fac = 1.0 - w - bk;
    return arr3(hwbChannel(0.0, hh) * fac + w, hwbChannel(8.0, hh) * fac + w, hwbChannel(4.0, hh) * fac + w);
}


fn arr3(a: f64, b: f64, c: f64): [3]f64 {
    const r: [3]f64 = [a, b, c];
    return r;
}
fn arr3Opt(a: f64?, b: f64?, c: f64?): [3](f64?) {
    const r: [3](f64?) = [a, b, c];
    return r;
}
fn arr4Opt(a: f64?, b: f64?, c: f64?, d: f64?): [4](f64?) {
    const r: [4](f64?) = [a, b, c, d];
    return r;
}

fn getSpaceCats(sp: []const u8): ([3]u8)? {
    if (std.mem.eql(u8, sp, "srgb") ||
        std.mem.eql(u8, sp, "srgb-linear") ||
        std.mem.eql(u8, sp, "display-p3") ||
        std.mem.eql(u8, sp, "display-p3-linear") ||
        std.mem.eql(u8, sp, "a98-rgb") ||
        std.mem.eql(u8, sp, "prophoto-rgb") ||
        std.mem.eql(u8, sp, "rec2020") ||
        std.mem.eql(u8, sp, "xyz-d65") ||
        std.mem.eql(u8, sp, "xyz-d50"))
    {
        { const _r: [3]u8 = ['r', 'g', 'b']; return _r; }
    }
    if (std.mem.eql(u8, sp, "lab") || std.mem.eql(u8, sp, "oklab")) {
        { const _r: [3]u8 = ['L', 'a', 'b']; return _r; }
    }
    if (std.mem.eql(u8, sp, "lch") || std.mem.eql(u8, sp, "oklch")) {
        { const _r: [3]u8 = ['L', 'C', 'H']; return _r; }
    }
    if (std.mem.eql(u8, sp, "hsl")) {
        { const _r: [3]u8 = ['H', 'S', 'L']; return _r; }
    }
    if (std.mem.eql(u8, sp, "hwb")) {
        { const _r: [3]u8 = ['H', 'W', 'B']; return _r; }
    }
    return null;
}

// =========================================================================
// 5. Expression Evaluators (calc / canonCalcColor / evalSpecCalc)
// =========================================================================

struct ExprVal {
    v: f64;
    u: []const u8;
}

struct ExprParser {
    body: []const u8;
    pos: usize;
    resolve_len: bool;
}

fn skipParserWs(p: *ExprParser) {
    while (p.pos < p.body.len && isCssWs(p.body[p.pos])) : (p.pos += 1) {}
}

fn parseExprAdd(p: *ExprParser): ExprVal? {
    const left_opt = parseExprMul(p);
    if (left_opt == null) return null;
    let left = left_opt.?;
    while (true) {
        skipParserWs(p);
        if (p.pos >= p.body.len) break;
        const op = p.body[p.pos];
        if (op != '+' && op != '-') break;
        p.pos += 1;
        const right_opt = parseExprMul(p);
        if (right_opt == null) return null;
        const right = right_opt.?;
        const u = if (left.u.len > 0) left.u else right.u;
        left = ExprVal{
            v: if (op == '+') left.v + right.v else left.v - right.v,
            u: u,
        };
    }
    return left;
}

fn parseExprMul(p: *ExprParser): ExprVal? {
    const left_opt = parseExprFactor(p);
    if (left_opt == null) return null;
    let left = left_opt.?;
    while (true) {
        skipParserWs(p);
        if (p.pos >= p.body.len) break;
        const op = p.body[p.pos];
        if (op != '*' && op != '/') break;
        p.pos += 1;
        const right_opt = parseExprFactor(p);
        if (right_opt == null) return null;
        const right = right_opt.?;
        if (op == '*') {
            const u = if (left.u.len > 0) left.u else right.u;
            left = ExprVal{ v: left.v * right.v, u: u };
        } else {
            const u = if (left.u.len > 0 && std.ascii.eqlIgnoreCase(left.u, right.u)) "" else left.u;
            left = ExprVal{ v: left.v / right.v, u: u };
        }
    }
    return left;
}

fn parseExprFactor(p: *ExprParser): ExprVal? {
    skipParserWs(p);
    if (p.pos >= p.body.len) return null;
    if (p.body[p.pos] == '+' || p.body[p.pos] == '-') {
        const sgn: f64 = if (p.body[p.pos] == '-') -1.0 else 1.0;
        p.pos += 1;
        const inner_opt = parseExprFactor(p);
        if (inner_opt == null) return null;
        const inner = inner_opt.?;
        return ExprVal{ v: sgn * inner.v, u: inner.u };
    }
    if (p.body[p.pos] == '(') {
        p.pos += 1;
        const inner_opt = parseExprAdd(p);
        if (inner_opt == null) return null;
        const inner = inner_opt.?;
        skipParserWs(p);
        if (p.pos >= p.body.len || p.body[p.pos] != ')') return null;
        p.pos += 1;
        return inner;
    }
    const rest = p.body[p.pos..];
    // Math functions: calc, sin, cos, tan, asin, acos, atan, atan2, min, max, clamp, pow, sqrt, abs, sign
    let fn_len: usize = 0;
    while (fn_len < rest.len && (isAlpha(rest[fn_len]) || isDigit(rest[fn_len]) || rest[fn_len] == '-')) : (fn_len += 1) {}
    if (fn_len > 0 && fn_len < rest.len && rest[fn_len] == '(') {
        const fn_name = rest[0..fn_len];
        p.pos += fn_len + 1;
        let args: [16]ExprVal = [ExprVal{ v: 0.0, u: "" }; 16];
        let argc: usize = 0;
        skipParserWs(p);
        if (p.pos < p.body.len && p.body[p.pos] != ')') {
            while (true) {
                const arg_opt = parseExprAdd(p);
                if (arg_opt == null) return null;
                if (argc < 16) {
                    args[argc] = arg_opt.?;
                    argc += 1;
                }
                skipParserWs(p);
                if (p.pos < p.body.len && p.body[p.pos] == ',') {
                    p.pos += 1;
                    continue;
                }
                break;
            }
        }
        if (p.pos >= p.body.len || p.body[p.pos] != ')') return null;
        p.pos += 1;
        if (argc == 0) return null;
        if (std.ascii.eqlIgnoreCase(fn_name, "calc") && argc == 1) {
            return args[0];
        }
        if (std.ascii.eqlIgnoreCase(fn_name, "sin") && argc == 1) {
            const rad = if (std.ascii.eqlIgnoreCase(args[0].u, "deg")) args[0].v * std.math.pi / 180.0 else args[0].v;
            return ExprVal{ v: std.math.sin(rad), u: "" };
        }
        if (std.ascii.eqlIgnoreCase(fn_name, "cos") && argc == 1) {
            const rad = if (std.ascii.eqlIgnoreCase(args[0].u, "deg")) args[0].v * std.math.pi / 180.0 else args[0].v;
            return ExprVal{ v: std.math.cos(rad), u: "" };
        }
        if (std.ascii.eqlIgnoreCase(fn_name, "tan") && argc == 1) {
            const rad = if (std.ascii.eqlIgnoreCase(args[0].u, "deg")) args[0].v * std.math.pi / 180.0 else args[0].v;
            return ExprVal{ v: std.math.tan(rad), u: "" };
        }
        if (std.ascii.eqlIgnoreCase(fn_name, "asin") && argc == 1) {
            return ExprVal{ v: std.math.asin(args[0].v) * 180.0 / std.math.pi, u: "deg" };
        }
        if (std.ascii.eqlIgnoreCase(fn_name, "acos") && argc == 1) {
            return ExprVal{ v: std.math.acos(args[0].v) * 180.0 / std.math.pi, u: "deg" };
        }
        if (std.ascii.eqlIgnoreCase(fn_name, "atan") && argc == 1) {
            return ExprVal{ v: std.math.atan(args[0].v) * 180.0 / std.math.pi, u: "deg" };
        }
        if (std.ascii.eqlIgnoreCase(fn_name, "atan2") && argc == 2) {
            return ExprVal{ v: std.math.atan2(args[0].v, args[1].v) * 180.0 / std.math.pi, u: "deg" };
        }
        if (std.ascii.eqlIgnoreCase(fn_name, "sqrt") && argc == 1) {
            return ExprVal{ v: std.math.sqrt(args[0].v), u: "" };
        }
        if (std.ascii.eqlIgnoreCase(fn_name, "abs") && argc == 1) {
            return ExprVal{ v: @abs(args[0].v), u: args[0].u };
        }
        if (std.ascii.eqlIgnoreCase(fn_name, "sign") && argc == 1) {
            const sv = if (std.math.isNan(args[0].v)) args[0].v else if (args[0].v > 0.0) @as(f64, 1.0) else if (args[0].v < 0.0) @as(f64, -1.0) else args[0].v;
            return ExprVal{ v: sv, u: "" };
        }
        if (std.ascii.eqlIgnoreCase(fn_name, "pow") && argc == 2) {
            return ExprVal{ v: std.math.pow(f64, args[0].v, args[1].v), u: "" };
        }
        if (std.ascii.eqlIgnoreCase(fn_name, "min")) {
            let mv = args[0].v;
            let k: usize = 1;
            while (k < argc) : (k += 1) {
                if (std.math.isNan(args[k].v)) {
                    mv = args[k].v;
                    break;
                }
                if (args[k].v < mv) mv = args[k].v;
            }
            return ExprVal{ v: mv, u: args[0].u };
        }
        if (std.ascii.eqlIgnoreCase(fn_name, "max")) {
            let mv = args[0].v;
            let k: usize = 1;
            while (k < argc) : (k += 1) {
                if (std.math.isNan(args[k].v)) {
                    mv = args[k].v;
                    break;
                }
                if (args[k].v > mv) mv = args[k].v;
            }
            return ExprVal{ v: mv, u: args[0].u };
        }
        if (std.ascii.eqlIgnoreCase(fn_name, "clamp") && argc == 3) {
            const cv = @max(args[0].v, @min(args[1].v, args[2].v));
            return ExprVal{ v: cv, u: args[1].u };
        }
        return null;
    }
    // Constants: infinity, nan, pi, e
    const const_names: [4][]const u8 = ["infinity", "nan", "pi", "e"];
    for (cname of const_names) {
        if (startsWithIgnoreCase(rest, cname)) {
            if (rest.len == cname.len || !isIdentChar(rest[cname.len])) {
                p.pos += cname.len;
                let cv: f64 = 0.0;
                if (std.mem.eql(u8, cname, "infinity")) {
                    cv = std.math.inf(f64);
                } else if (std.mem.eql(u8, cname, "nan")) {
                    cv = std.math.nan(f64);
                } else if (std.mem.eql(u8, cname, "pi")) {
                    cv = std.math.pi;
                } else {
                    cv = std.math.e;
                }
                return ExprVal{ v: cv, u: "" };
            }
        }
    }
    // Number + optional unit
    let i: usize = 0;
    if (i < rest.len && (rest[i] == '+' || rest[i] == '-')) i += 1;
    let has_digits = false;
    while (i < rest.len && isDigit(rest[i])) : (i += 1) {
        has_digits = true;
    }
    if (i < rest.len && rest[i] == '.') {
        i += 1;
        while (i < rest.len && isDigit(rest[i])) : (i += 1) {
            has_digits = true;
        }
    }
    if (!has_digits) return null;
    if (i < rest.len && (rest[i] == 'e' || rest[i] == 'E')) {
        let exp_idx = i + 1;
        if (exp_idx < rest.len && (rest[exp_idx] == '+' || rest[exp_idx] == '-')) exp_idx += 1;
        if (exp_idx < rest.len && isDigit(rest[exp_idx])) {
            i = exp_idx;
            while (i < rest.len && isDigit(rest[i])) : (i += 1) {}
        }
    }
    const num_val = std.fmt.parseFloat(f64, rest[0..i]) catch return null;
    p.pos += i;
    const u_rest = p.body[p.pos..];
    let unit: []const u8 = "";
    const units: [5][]const u8 = ["%", "deg", "rad", "grad", "turn"];
    for (un of units) {
        if (startsWithIgnoreCase(u_rest, un)) {
            unit = u_rest[0..un.len];
            p.pos += un.len;
            break;
        }
    }
    if (unit.len == 0 && p.resolve_len) {
        const len_units: [3][]const u8 = ["rem", "em", "px"];
        for (lun of len_units) {
            if (startsWithIgnoreCase(u_rest, lun)) {
                unit = u_rest[0..lun.len];
                p.pos += lun.len;
                break;
            }
        }
    }
    let final_val = num_val;
    let final_unit = unit;
    if (std.ascii.eqlIgnoreCase(unit, "rad")) {
        final_val = num_val * 180.0 / std.math.pi;
        final_unit = "deg";
    } else if (std.ascii.eqlIgnoreCase(unit, "grad")) {
        final_val = num_val * 0.9;
        final_unit = "deg";
    } else if (std.ascii.eqlIgnoreCase(unit, "turn")) {
        final_val = num_val * 360.0;
        final_unit = "deg";
    } else if (p.resolve_len && (std.ascii.eqlIgnoreCase(unit, "em") || std.ascii.eqlIgnoreCase(unit, "rem"))) {
        final_val = num_val * 16.0;
        final_unit = "px";
    }
    return ExprVal{ v: final_val, u: final_unit };
}

fn evalArithPureExt(body: []const u8, allow_angle: bool): f64? {
    let p = ExprParser{ body: body, pos: 0, resolve_len: false };
    const res_opt = parseExprAdd(&p);
    skipParserWs(&p);
    if (p.pos != p.body.len) return null;
    if (res := res_opt) {
        if (!std.math.isNan(res.v)) {
            if (res.u.len == 0) return res.v;
            if (allow_angle && std.ascii.eqlIgnoreCase(res.u, "deg")) return res.v;
        }
    }
    return null;
}

fn evalArithPure(body: []const u8): f64? {
    return evalArithPureExt(body, false);
}

fn evalColorExprExt(alloc: std.mem.Allocator, tok: []const u8, resolve_len: bool): []const u8 {
    const t = toLowerAlloc(alloc, trimCss(tok));
    if (!startsWithIgnoreCase(t, "calc(") &&
        !startsWithIgnoreCase(t, "min(") &&
        !startsWithIgnoreCase(t, "max(") &&
        !startsWithIgnoreCase(t, "clamp("))
    {
        return t;
    }
    let body = t;
    if (startsWithIgnoreCase(t, "calc(")) {
        body = t[4..];
    }
    let p = ExprParser{ body: body, pos: 0, resolve_len: resolve_len };
    const res_opt = parseExprAdd(&p);
    skipParserWs(&p);
    if (p.pos != p.body.len) return t;
    if (res := res_opt) {
        if (std.math.isNan(res.v)) {
            return std.fmt.allocPrint(alloc, "0{s}", .{res.u}) catch t;
        }
        const nstr = fmtNumPlain(alloc, res.v);
        return std.fmt.allocPrint(alloc, "{s}{s}", .{ nstr, res.u }) catch t;
    }
    return t;
}

fn evalColorExpr(alloc: std.mem.Allocator, tok: []const u8): []const u8 {
    return evalColorExprExt(alloc, tok, false);
}

fn canonCalcColor(alloc: std.mem.Allocator, t: []const u8): []const u8 {
    // Replace (\s*(sign\([^()]+\))\s*\*\s*([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:px|em|rem|%|deg|rad|grad|turn)?)\s*) with ($2 * $1)
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < t.len) {
        if (t[i] == '(') {
            let j = i + 1;
            while (j < t.len && isCssWs(t[j])) : (j += 1) {}
            if (startsWithIgnoreCase(t[j..], "sign(")) {
                const sign_start = j;
                let k = j + 5;
                while (k < t.len && t[k] != '(' && t[k] != ')') : (k += 1) {}
                if (k < t.len && t[k] == ')' && k > j + 5) {
                    const sign_end = k + 1;
                    let m = sign_end;
                    while (m < t.len && isCssWs(t[m])) : (m += 1) {}
                    if (m < t.len && t[m] == '*') {
                        m += 1;
                        while (m < t.len && isCssWs(t[m])) : (m += 1) {}
                        const num_start = m;
                        if (m < t.len && (t[m] == '+' || t[m] == '-')) m += 1;
                        let has_d = false;
                        while (m < t.len && isDigit(t[m])) : (m += 1) {
                            has_d = true;
                        }
                        if (m < t.len && t[m] == '.') {
                            m += 1;
                            while (m < t.len && isDigit(t[m])) : (m += 1) {
                                has_d = true;
                            }
                        }
                        if (has_d) {
                            const units: [8][]const u8 = ["px", "em", "rem", "%", "deg", "rad", "grad", "turn"];
                            for (un of units) {
                                if (startsWithIgnoreCase(t[m..], un)) {
                                    m += un.len;
                                    break;
                                }
                            }
                            const num_end = m;
                            while (m < t.len && isCssWs(t[m])) : (m += 1) {}
                            if (m < t.len && t[m] == ')') {
                                out.appendByte('(') catch {};
                                out.appendSlice(t[num_start..num_end]) catch {};
                                out.appendSlice(" * ") catch {};
                                out.appendSlice(t[sign_start..sign_end]) catch {};
                                out.appendByte(')') catch {};
                                i = m + 1;
                                continue;
                            }
                        }
                    }
                }
            }
        }
        out.appendByte(t[i]) catch {};
        i += 1;
    }
    const owned = out.toOwnedSlice() catch return t;
    return owned;
}

fn isCalcResultPlainNumber(ev: []const u8): bool {
    let s = ev;
    const units: [5][]const u8 = ["turn", "grad", "deg", "rad", "%"];
    for (un of units) {
        if (endsWithIgnoreCase(s, un)) {
            s = s[0 .. s.len - un.len];
            break;
        }
    }
    return isStrictJsNumber(s);
}

fn evalSpecCalc(alloc: std.mem.Allocator, raw: []const u8): ([]const u8)? {
    const t = trimCss(raw);
    if (!startsWithIgnoreCase(t, "calc(") || !endsWithIgnoreCase(t, ")")) return null;
    const ev = evalColorExpr(alloc, t);
    if (std.mem.eql(u8, ev, t)) return canonCalcColor(alloc, t);
    const body = trimCss(t[5 .. t.len - 1]);
    if (std.ascii.eqlIgnoreCase(ev, "nan") || (std.mem.eql(u8, ev, "0") && (containsWordIgnoreCase(body, "nan") || containsIgnoreCase(body, "0/0") || containsIgnoreCase(body, "0 / 0")))) {
        return "calc(NaN)";
    }
    if (std.mem.eql(u8, ev, "Infinity")) return "calc(infinity)";
    if (std.mem.eql(u8, ev, "-Infinity")) return "calc(-infinity)";
    if (isCalcResultPlainNumber(ev)) {
        return std.fmt.allocPrint(alloc, "calc({s})", .{ev}) catch return null;
    }
    return canonCalcColor(alloc, t);
}

fn parseNumOrNone(alloc: std.mem.Allocator, tok: []const u8): f64? {
    if (tok.len == 0) return null;
    let t = toLowerAlloc(alloc, trimCss(tok));
    if (std.mem.eql(u8, t, "none")) return null;
    if (startsWithIgnoreCase(t, "calc(") && endsWithIgnoreCase(t, ")")) {
        const ev = evalColorExpr(alloc, t);
        if (!std.mem.eql(u8, ev, t) &&
            !startsWithIgnoreCase(ev, "calc(") &&
            !startsWithIgnoreCase(ev, "min(") &&
            !startsWithIgnoreCase(ev, "max(") &&
            !startsWithIgnoreCase(ev, "clamp("))
        {
            t = ev;
        }
        if (startsWithIgnoreCase(t, "calc(") && endsWithIgnoreCase(t, ")")) {
            const inner = trimCss(t[5 .. t.len - 1]);
            if (rv := evalArithPure(inner)) {
                return rv;
            }
            return std.math.nan(f64);
        }
    }
    if (startsWithIgnoreCase(t, "var(") ||
        startsWithIgnoreCase(t, "env(") ||
        startsWithIgnoreCase(t, "min(") ||
        startsWithIgnoreCase(t, "max(") ||
        startsWithIgnoreCase(t, "clamp("))
    {
        return std.math.nan(f64);
    }
    const v = jsParseFloat(t);
    if (std.math.isNan(v)) return v;
    if (endsWithIgnoreCase(t, "%")) return v / 100.0;
    return v;
}

// =========================================================================
// 6. Named Colors & System Colors (from cssom_impl.cp + cap:css)
// =========================================================================

struct SysColorEntry {
    name: []const u8;
    rgb: []const u8;
}

const SYS_COLOR_TABLE: [44]SysColorEntry = [
    SysColorEntry{ name: "activetext", rgb: "rgb(255, 0, 0)" },
    SysColorEntry{ name: "buttonborder", rgb: "rgb(118, 118, 118)" },
    SysColorEntry{ name: "buttonface", rgb: "rgb(239, 239, 239)" },
    SysColorEntry{ name: "buttontext", rgb: "rgb(0, 0, 0)" },
    SysColorEntry{ name: "canvas", rgb: "rgb(255, 255, 255)" },
    SysColorEntry{ name: "canvastext", rgb: "rgb(0, 0, 0)" },
    SysColorEntry{ name: "field", rgb: "rgb(255, 255, 255)" },
    SysColorEntry{ name: "fieldtext", rgb: "rgb(0, 0, 0)" },
    SysColorEntry{ name: "graytext", rgb: "rgb(109, 109, 109)" },
    SysColorEntry{ name: "highlight", rgb: "rgb(0, 120, 215)" },
    SysColorEntry{ name: "highlighttext", rgb: "rgb(255, 255, 255)" },
    SysColorEntry{ name: "linktext", rgb: "rgb(0, 0, 238)" },
    SysColorEntry{ name: "mark", rgb: "rgb(255, 255, 0)" },
    SysColorEntry{ name: "marktext", rgb: "rgb(0, 0, 0)" },
    SysColorEntry{ name: "selecteditem", rgb: "rgb(0, 120, 215)" },
    SysColorEntry{ name: "selecteditemtext", rgb: "rgb(255, 255, 255)" },
    SysColorEntry{ name: "visitedtext", rgb: "rgb(85, 26, 139)" },
    SysColorEntry{ name: "accentcolor", rgb: "rgb(0, 120, 215)" },
    SysColorEntry{ name: "accentcolortext", rgb: "rgb(255, 255, 255)" },
    SysColorEntry{ name: "activeborder", rgb: "rgb(118, 118, 118)" },
    SysColorEntry{ name: "activecaption", rgb: "rgb(0, 0, 0)" },
    SysColorEntry{ name: "appworkspace", rgb: "rgb(255, 255, 255)" },
    SysColorEntry{ name: "background", rgb: "rgb(255, 255, 255)" },
    SysColorEntry{ name: "buttonhighlight", rgb: "rgb(239, 239, 239)" },
    SysColorEntry{ name: "buttonshadow", rgb: "rgb(239, 239, 239)" },
    SysColorEntry{ name: "captiontext", rgb: "rgb(0, 0, 0)" },
    SysColorEntry{ name: "inactiveborder", rgb: "rgb(255, 255, 255)" },
    SysColorEntry{ name: "inactivecaption", rgb: "rgb(255, 255, 255)" },
    SysColorEntry{ name: "inactivecaptiontext", rgb: "rgb(109, 109, 109)" },
    SysColorEntry{ name: "infobackground", rgb: "rgb(255, 255, 255)" },
    SysColorEntry{ name: "infotext", rgb: "rgb(0, 0, 0)" },
    SysColorEntry{ name: "menu", rgb: "rgb(255, 255, 255)" },
    SysColorEntry{ name: "menutext", rgb: "rgb(0, 0, 0)" },
    SysColorEntry{ name: "scrollbar", rgb: "rgb(255, 255, 255)" },
    SysColorEntry{ name: "threeddarkshadow", rgb: "rgb(118, 118, 118)" },
    SysColorEntry{ name: "threedface", rgb: "rgb(239, 239, 239)" },
    SysColorEntry{ name: "threedhighlight", rgb: "rgb(239, 239, 239)" },
    SysColorEntry{ name: "threedlightshadow", rgb: "rgb(239, 239, 239)" },
    SysColorEntry{ name: "threedshadow", rgb: "rgb(239, 239, 239)" },
    SysColorEntry{ name: "window", rgb: "rgb(255, 255, 255)" },
    SysColorEntry{ name: "windowframe", rgb: "rgb(118, 118, 118)" },
    SysColorEntry{ name: "windowtext", rgb: "rgb(0, 0, 0)" },
    SysColorEntry{ name: "transparent", rgb: "rgba(0, 0, 0, 0)" },
    SysColorEntry{ name: "currentcolor", rgb: "currentcolor" },
];

fn lookupNamedColorRgb(alloc: std.mem.Allocator, s: []const u8): ([]const u8)? {
    if (s.len == 0) return null;
    for (ch of s) {
        if (!isAlpha(ch)) return null;
    }
    if (std.ascii.eqlIgnoreCase(s, "transparent")) {
        return "rgba(0, 0, 0, 0)";
    }
    if (c := CssColor.parse(s)) {
        if (c.a == 255) {
            return std.fmt.allocPrint(alloc, "rgb({d}, {d}, {d})", .{ c.r, c.g, c.b }) catch null;
        }
    }
    return null;
}

fn parseColorCss4Native(alloc: std.mem.Allocator, raw: []const u8): ([]const u8)? {
    const trimmed = trimCss(raw);
    if (trimmed.len == 0) return null;
    for (entry of SYS_COLOR_TABLE) {
        if (std.ascii.eqlIgnoreCase(trimmed, entry.name)) {
            return entry.rgb;
        }
    }
    if (std.mem.indexOfScalar(u8, trimmed, '\\') != null) return null;
    const is_rgb_none = (startsWithIgnoreCase(trimmed, "rgb(") ||
        startsWithIgnoreCase(trimmed, "rgba(")) &&
        containsIgnoreCase(trimmed, "none");
    const is_color_none = startsWithIgnoreCase(trimmed, "color(") &&
        containsIgnoreCase(trimmed, "none");
    const is_hsl_none = (startsWithIgnoreCase(trimmed, "hsl(") ||
        startsWithIgnoreCase(trimmed, "hsla(")) &&
        containsIgnoreCase(trimmed, "none");
    const is_lch_angle = (startsWithIgnoreCase(trimmed, "lch(") ||
        startsWithIgnoreCase(trimmed, "oklch(")) &&
        (containsIgnoreCase(trimmed, "rad") || containsIgnoreCase(trimmed, "grad") || containsIgnoreCase(trimmed, "turn"));
    if (containsIgnoreCase(trimmed, "from") ||
        containsIgnoreCase(trimmed, "hwb(") ||
        is_rgb_none ||
        is_color_none ||
        is_hsl_none ||
        is_lch_angle ||
        containsIgnoreCase(trimmed, "color-mix") ||
        containsIgnoreCase(trimmed, "contrast-color") ||
        containsIgnoreCase(trimmed, "light-dark") ||
        containsIgnoreCase(trimmed, "var(") ||
        containsIgnoreCase(trimmed, "calc("))
    {
        return null;
    }
    let out_buf: [160]u8 = [0; 160];
    if (formatted := CssColor.parseColorToCssomString(trimmed, &out_buf)) {
        if (formatted.len > 0) {
            let ob = OwnedBytes.fromSlice(alloc, formatted) catch return null;
            return ob.toOwnedSlice() catch null;
        }
    }
    return null;
}

// =========================================================================
// 7. ParsedColor, Conversion, Mix, and Contrast Color
// =========================================================================

struct ParsedColor {
    space: []const u8;
    ch: [4](f64?);
}

fn isKeywordColorSkip(s: []const u8): bool {
    const kws: [6][]const u8 = ["currentcolor", "inherit", "initial", "unset", "revert", "revert-layer"];
    for (kw of kws) {
        if (std.ascii.eqlIgnoreCase(s, kw)) return true;
    }
    return false;
}

fn extractFuncBody(s: []const u8, name: []const u8): ([]const u8)? {
    if (!startsWithIgnoreCase(s, name)) return null;
    if (s.len <= name.len + 1 || s[name.len] != '(' || s[s.len - 1] != ')') return null;
    return s[name.len + 1 .. s.len - 1];
}

fn parseColorFuncBody(s: []const u8): (struct { fn_name: []const u8, body: []const u8 }?) {
    const paren = std.mem.indexOfScalar(u8, s, '(') orelse return null;
    if (s[s.len - 1] != ')') return null;
    const fn_name = trimCss(s[0..paren]);
    return .{ fn_name: fn_name, body: s[paren + 1 .. s.len - 1] };
}

fn parseHueOrNone(alloc: std.mem.Allocator, tok: []const u8): f64? {
    if (tok.len == 0) return std.math.nan(f64);
    const ev = evalColorExpr(alloc, tok);
    if (std.ascii.eqlIgnoreCase(ev, "none")) return null;
    if (startsWithIgnoreCase(ev, "calc(") ||
        startsWithIgnoreCase(ev, "var(") ||
        startsWithIgnoreCase(ev, "env(") ||
        startsWithIgnoreCase(ev, "min(") ||
        startsWithIgnoreCase(ev, "max(") ||
        startsWithIgnoreCase(ev, "clamp("))
    {
        return std.math.nan(f64);
    }
    let h = jsParseFloat(ev);
    if (std.math.isNan(h)) return h;
    if (endsWithIgnoreCase(ev, "rad")) h = h * 180.0 / std.math.pi;
    else if (endsWithIgnoreCase(ev, "grad")) h = h * 0.9;
    else if (endsWithIgnoreCase(ev, "turn")) h = h * 360.0;
    if (!std.math.isFinite(h)) return 0.0;
    return @mod(@mod(h, 360.0) + 360.0, 360.0);
}

fn parsePctOrNumOrNone(alloc: std.mem.Allocator, tok: []const u8): f64? {
    if (tok.len == 0) return std.math.nan(f64);
    const ev = evalColorExpr(alloc, tok);
    if (std.ascii.eqlIgnoreCase(ev, "none")) return null;
    if (startsWithIgnoreCase(ev, "calc(") ||
        startsWithIgnoreCase(ev, "var(") ||
        startsWithIgnoreCase(ev, "env(") ||
        startsWithIgnoreCase(ev, "min(") ||
        startsWithIgnoreCase(ev, "max(") ||
        startsWithIgnoreCase(ev, "clamp("))
    {
        return std.math.nan(f64);
    }
    return jsParseFloat(ev);
}

fn parseAlphaOrNone(alloc: std.mem.Allocator, tok: []const u8): f64? {
    if (tok.len == 0) return 1.0;
    const ev = evalColorExpr(alloc, tok);
    if (std.ascii.eqlIgnoreCase(ev, "none")) return null;
    if (startsWithIgnoreCase(ev, "calc(") ||
        startsWithIgnoreCase(ev, "var(") ||
        startsWithIgnoreCase(ev, "env(") ||
        startsWithIgnoreCase(ev, "min(") ||
        startsWithIgnoreCase(ev, "max(") ||
        startsWithIgnoreCase(ev, "clamp("))
    {
        return std.math.nan(f64);
    }
    const v = parseAlphaComp(ev);
    if (std.math.isNan(v)) return v;
    return @max(0.0, @min(1.0, v));
}

fn to01RgbTok(alloc: std.mem.Allocator, tok: []const u8): f64? {
    const ev = evalColorExpr(alloc, tok);
    if (std.ascii.eqlIgnoreCase(ev, "none")) return null;
    if (startsWithIgnoreCase(ev, "calc(") ||
        startsWithIgnoreCase(ev, "var(") ||
        startsWithIgnoreCase(ev, "env(") ||
        startsWithIgnoreCase(ev, "min(") ||
        startsWithIgnoreCase(ev, "max(") ||
        startsWithIgnoreCase(ev, "clamp("))
    {
        return std.math.nan(f64);
    }
    const n = jsParseFloat(ev);
    if (std.math.isNan(n)) return n;
    const v = if (endsWithIgnoreCase(ev, "%")) n / 100.0 else n / 255.0;
    return @max(0.0, @min(1.0, v));
}

fn isNanOpt(v: f64?): bool {
    if (x := v) return std.math.isNan(x);
    return false;
}

fn chOrZero(v: f64?): f64 {
    if (x := v) return x;
    return 0.0;
}

fn toXyzD65(parsed: ParsedColor): [3]f64 {
    const sp = parsed.space;
    const c0 = chOrZero(parsed.ch[0]);
    const c1 = chOrZero(parsed.ch[1]);
    const c2 = chOrZero(parsed.ch[2]);
    if (std.mem.eql(u8, sp, "xyz-d65")) { const _r: [3]f64 = [c0, c1, c2]; return _r; }
    if (std.mem.eql(u8, sp, "xyz-d50")) return xyzD50ToXyzD65(c0, c1, c2);
    if (std.mem.eql(u8, sp, "srgb")) return linSrgbToXyzD65(srgbToLin(c0), srgbToLin(c1), srgbToLin(c2));
    if (std.mem.eql(u8, sp, "srgb-linear")) return linSrgbToXyzD65(c0, c1, c2);
    if (std.mem.eql(u8, sp, "display-p3")) return linP3ToXyzD65(srgbToLin(c0), srgbToLin(c1), srgbToLin(c2));
    if (std.mem.eql(u8, sp, "display-p3-linear")) return linP3ToXyzD65(c0, c1, c2);
    if (std.mem.eql(u8, sp, "a98-rgb")) return linA98ToXyzD65(a98ToLin(c0), a98ToLin(c1), a98ToLin(c2));
    if (std.mem.eql(u8, sp, "prophoto-rgb")) {
        const d50 = linProphotoToXyzD50(prophotoToLin(c0), prophotoToLin(c1), prophotoToLin(c2));
        return xyzD50ToXyzD65(d50[0], d50[1], d50[2]);
    }
    if (std.mem.eql(u8, sp, "rec2020")) return linRec2020ToXyzD65(rec2020ToLin(c0), rec2020ToLin(c1), rec2020ToLin(c2));
    if (std.mem.eql(u8, sp, "lab")) {
        const d50 = labToXyzD50(c0, c1, c2);
        return xyzD50ToXyzD65(d50[0], d50[1], d50[2]);
    }
    if (std.mem.eql(u8, sp, "lch")) {
        const rad = c2 * std.math.pi / 180.0;
        const d50 = labToXyzD50(c0, c1 * @cos(rad), c1 * @sin(rad));
        return xyzD50ToXyzD65(d50[0], d50[1], d50[2]);
    }
    if (std.mem.eql(u8, sp, "oklab")) {
        const lrgb = oklabToLinSrgb(c0, c1, c2);
        return linSrgbToXyzD65(lrgb[0], lrgb[1], lrgb[2]);
    }
    if (std.mem.eql(u8, sp, "oklch")) {
        const rad = c2 * std.math.pi / 180.0;
        const lrgb = oklabToLinSrgb(c0, c1 * @cos(rad), c1 * @sin(rad));
        return linSrgbToXyzD65(lrgb[0], lrgb[1], lrgb[2]);
    }
    if (std.mem.eql(u8, sp, "hsl")) {
        const rgb = hslToSrgb(parsed.ch[0], c1, c2);
        return linSrgbToXyzD65(srgbToLin(rgb[0]), srgbToLin(rgb[1]), srgbToLin(rgb[2]));
    }
    if (std.mem.eql(u8, sp, "hwb")) {
        const rgb = hwbToSrgb(parsed.ch[0], c1, c2);
        return linSrgbToXyzD65(srgbToLin(rgb[0]), srgbToLin(rgb[1]), srgbToLin(rgb[2]));
    }
    { const _r: [3]f64 = [0.0, 0.0, 0.0]; return _r; }
}

fn fromXyzD65(xyz: [3]f64, targetSpace: []const u8): [3](f64?) {
    const x = xyz[0];
    const y = xyz[1];
    const z = xyz[2];
    if (std.mem.eql(u8, targetSpace, "xyz-d65")) return arr3Opt(x, y, z);
    if (std.mem.eql(u8, targetSpace, "xyz-d50")) {
        const d50 = xyzD65ToXyzD50(x, y, z);
        return arr3Opt(d50[0], d50[1], d50[2]);
    }
    if (std.mem.eql(u8, targetSpace, "srgb") ||
        std.mem.eql(u8, targetSpace, "srgb-linear") ||
        std.mem.eql(u8, targetSpace, "hsl") ||
        std.mem.eql(u8, targetSpace, "hwb"))
    {
        const lr = xyzD65ToLinSrgb(x, y, z);
        if (std.mem.eql(u8, targetSpace, "srgb-linear")) return arr3Opt(lr[0], lr[1], lr[2]);
        const sr: [3]f64 = [linToSrgb(lr[0]), linToSrgb(lr[1]), linToSrgb(lr[2])];
        if (std.mem.eql(u8, targetSpace, "srgb")) return arr3Opt(sr[0], sr[1], sr[2]);
        if (std.mem.eql(u8, targetSpace, "hsl")) return srgbToHsl(sr[0], sr[1], sr[2]);
        return srgbToHwb(sr[0], sr[1], sr[2]);
    }
    if (std.mem.eql(u8, targetSpace, "display-p3") || std.mem.eql(u8, targetSpace, "display-p3-linear")) {
        const lr = xyzD65ToLinP3(x, y, z);
        if (std.mem.eql(u8, targetSpace, "display-p3-linear")) return arr3Opt(lr[0], lr[1], lr[2]);
        return arr3Opt(linToSrgb(lr[0]), linToSrgb(lr[1]), linToSrgb(lr[2]));
    }
    if (std.mem.eql(u8, targetSpace, "a98-rgb")) {
        const lr = xyzD65ToLinA98(x, y, z);
        return arr3Opt(linToA98(lr[0]), linToA98(lr[1]), linToA98(lr[2]));
    }
    if (std.mem.eql(u8, targetSpace, "prophoto-rgb")) {
        const d50 = xyzD65ToXyzD50(x, y, z);
        const lr = xyzD50ToLinProphoto(d50[0], d50[1], d50[2]);
        return arr3Opt(linToProphoto(lr[0]), linToProphoto(lr[1]), linToProphoto(lr[2]));
    }
    if (std.mem.eql(u8, targetSpace, "rec2020")) {
        const lr = xyzD65ToLinRec2020(x, y, z);
        return arr3Opt(linToRec2020(lr[0]), linToRec2020(lr[1]), linToRec2020(lr[2]));
    }
    if (std.mem.eql(u8, targetSpace, "lab") || std.mem.eql(u8, targetSpace, "lch")) {
        const d50 = xyzD65ToXyzD50(x, y, z);
        const lab = xyzD50ToLab(d50[0], d50[1], d50[2]);
        if (std.mem.eql(u8, targetSpace, "lab")) return arr3Opt(lab[0], lab[1], lab[2]);
        const C = std.math.hypot(lab[1], lab[2]);
        const H: f64? = if (C < 1.5e-5) null else @mod(@mod(std.math.atan2(lab[2], lab[1]) * 180.0 / std.math.pi + 360.0, 360.0), 360.0);
        return arr3Opt(lab[0], if (C < 1.5e-5) 0.0 else C, H);
    }
    if (std.mem.eql(u8, targetSpace, "oklab") || std.mem.eql(u8, targetSpace, "oklch")) {
        const lr = xyzD65ToLinSrgb(x, y, z);
        const ok = linSrgbToOklab(lr[0], lr[1], lr[2]);
        if (std.mem.eql(u8, targetSpace, "oklab")) return arr3Opt(ok[0], ok[1], ok[2]);
        const C = std.math.hypot(ok[1], ok[2]);
        const H: f64? = if (C < 1e-6) null else @mod(@mod(std.math.atan2(ok[2], ok[1]) * 180.0 / std.math.pi + 360.0, 360.0), 360.0);
        return arr3Opt(ok[0], C, H);
    }
    return arr3Opt(0.0, 0.0, 0.0);
}

fn convertColor(parsed: ParsedColor, targetSpace: []const u8): ([4](f64?))? {
    const sp = if (std.mem.eql(u8, targetSpace, "xyz")) "xyz-d65" else targetSpace;
    if (std.mem.eql(u8, parsed.space, sp)) return parsed.ch;
    let missing_r = false;
    let missing_g = false;
    let missing_b = false;
    let missing_L = false;
    let missing_a = false;
    let missing_ab_b = false;
    let missing_C = false;
    let missing_S = false;
    let missing_H = false;
    let missing_W = false;
    let missing_B = false;
    if (srcCats := getSpaceCats(parsed.space)) {
        let i: usize = 0;
        while (i < 3) : (i += 1) {
            if (parsed.ch[i] == null) {
                const cat = srcCats[i];
                if (cat == 'r') missing_r = true;
                else if (cat == 'g') missing_g = true;
                else if (cat == 'b' && (std.mem.eql(u8, parsed.space, "lab") || std.mem.eql(u8, parsed.space, "oklab"))) missing_ab_b = true;
                else if (cat == 'b') missing_b = true;
                else if (cat == 'L') missing_L = true;
                else if (cat == 'a') missing_a = true;
                else if (cat == 'C') missing_C = true;
                else if (cat == 'S') missing_S = true;
                else if (cat == 'H') missing_H = true;
                else if (cat == 'W') missing_W = true;
                else if (cat == 'B') missing_B = true;
            }
        }
    }
    const xyz = toXyzD65(parsed);
    let out = fromXyzD65(xyz, sp);
    const src_is_lab = std.mem.eql(u8, parsed.space, "lab") || std.mem.eql(u8, parsed.space, "oklab");
    const src_is_lch = std.mem.eql(u8, parsed.space, "lch") || std.mem.eql(u8, parsed.space, "oklch");
    const src_is_hsl = std.mem.eql(u8, parsed.space, "hsl");
    const src_is_hwb = std.mem.eql(u8, parsed.space, "hwb");
    if (dstCats := getSpaceCats(sp)) {
        let i: usize = 0;
        while (i < 3) : (i += 1) {
            const cat = dstCats[i];
            let is_missing =
                (cat == 'r' && missing_r) ||
                (cat == 'g' && missing_g) ||
                (cat == 'b' && missing_b) ||
                (cat == 'L' && missing_L) ||
                (cat == 'H' && missing_H) ||
                (cat == 'C' && missing_C) ||
                (cat == 'S' && missing_S) ||
                (cat == 'W' && missing_W) ||
                (cat == 'B' && missing_B);
            if ((cat == 'a' || cat == 'b') && (std.mem.eql(u8, sp, "lab") || std.mem.eql(u8, sp, "oklab"))) {
                if (src_is_lab) {
                    is_missing = if (cat == 'a') missing_a else missing_ab_b;
                } else if (src_is_lch) {
                    is_missing = missing_C && missing_H;
                }
            }
            if ((cat == 'C' || cat == 'H') && (std.mem.eql(u8, sp, "lch") || std.mem.eql(u8, sp, "oklch"))) {
                if (src_is_lch) {
                    is_missing = if (cat == 'C') missing_C else missing_H;
                } else if (src_is_lab) {
                    is_missing = missing_a && missing_ab_b;
                }
            }
            if ((cat == 'S' || cat == 'L') && std.mem.eql(u8, sp, "hsl")) {
                if (src_is_hwb) {
                    is_missing = missing_W && missing_B;
                } else if (src_is_hsl) {
                    is_missing = if (cat == 'S') missing_S else missing_L;
                } else if (cat == 'L') {
                    is_missing = missing_L;
                }
            }
            if ((cat == 'W' || cat == 'B') && std.mem.eql(u8, sp, "hwb")) {
                if (src_is_hsl) {
                    is_missing = missing_S && missing_L;
                } else if (src_is_hwb) {
                    is_missing = if (cat == 'W') missing_W else missing_B;
                }
            }
            if (is_missing) out[i] = null;
        }
    }
    return arr4Opt(out[0], out[1], out[2], parsed.ch[3]);
}

fn parseAnyColorWithCC(alloc: std.mem.Allocator, cStr: []const u8, currentColorStr: []const u8, depth: u32): ParsedColor? {
    if (depth > 16) return null;
    const raw = trimCss(cStr);
    if (raw.len == 0) return null;
    if (std.ascii.eqlIgnoreCase(raw, "currentcolor") && currentColorStr.len > 0) {
        return parseAnyColorWithCC(alloc, currentColorStr, currentColorStr, depth + 1);
    }
    if (isKeywordColorSkip(raw)) return null;
    if (startsWithIgnoreCase(raw, "contrast-color(") && raw[raw.len - 1] == ')') {
        if (cc := evalContrastColor(alloc, raw, depth + 1)) {
            return parseAnyColorWithCC(alloc, cc, currentColorStr, depth + 1);
        }
        return null;
    }
    if (containsWordIgnoreCase(raw, "from")) {
        const resolved = resolveRelativeColorImpl(alloc, raw, if (currentColorStr.len > 0) currentColorStr else "rgb(0, 0, 0)", depth + 1);
        if (!std.mem.eql(u8, resolved, raw) && !containsWordIgnoreCase(resolved, "from")) {
            return parseAnyColorWithCC(alloc, resolved, currentColorStr, depth + 1);
        }
    }
    if ((startsWithIgnoreCase(raw, "rgb(") || startsWithIgnoreCase(raw, "rgba(")) &&
        raw[raw.len - 1] == ')' &&
        containsWordIgnoreCase(raw, "none"))
    {
        if (fb := parseColorFuncBody(raw)) {
            if (!hasTopLevelComma(fb.body) && !containsWordIgnoreCase(fb.body, "from")) {
                const slash = splitTopSlash(alloc, fb.body);
                if (slash.len <= 2) {
                    const toks = splitCssTokens(alloc, slash[0]);
                    if (toks.len == 3) {
                        const r = to01RgbTok(alloc, toks[0]);
                        const g = to01RgbTok(alloc, toks[1]);
                        const b = to01RgbTok(alloc, toks[2]);
                        const a = if (slash.len == 2) parseAlphaOrNone(alloc, slash[1]) else @as(f64?, 1.0);
                        if (!isNanOpt(r) && !isNanOpt(g) && !isNanOpt(b) && !isNanOpt(a)) {
                            return ParsedColor{ space: "srgb", ch: [r, g, b, a] };
                        }
                    }
                }
            }
        }
    }
    if ((startsWithIgnoreCase(raw, "hsl(") || startsWithIgnoreCase(raw, "hsla(") || startsWithIgnoreCase(raw, "hwb(")) &&
        raw[raw.len - 1] == ')')
    {
        if (fb := parseColorFuncBody(raw)) {
            if (!containsWordIgnoreCase(fb.body, "from") &&
                !(hasTopLevelComma(fb.body) && containsWordIgnoreCase(fb.body, "none")))
            {
                const fn_low = toLowerAlloc(alloc, fb.fn_name);
                const slash = splitTopSlash(alloc, fb.body);
                const chParts = splitColorCh(alloc, slash[0]);
                if (chParts.len == 3 || (chParts.len == 4 && slash.len == 1)) {
                    const c0 = parseHueOrNone(alloc, chParts[0]);
                    let c1 = parsePctOrNumOrNone(alloc, chParts[1]);
                    const c2 = parsePctOrNumOrNone(alloc, chParts[2]);
                    const is_hwb = std.mem.eql(u8, fn_low, "hwb");
                    if (!is_hwb) {
                        if (sv := c1) {
                            if (sv < 0.0) c1 = 0.0;
                        }
                    }
                    const raw_a = if (slash.len == 2) slash[1] else if (chParts.len == 4) chParts[3] else "";
                    const ca = parseAlphaOrNone(alloc, raw_a);
                    if (!isNanOpt(c0) && !isNanOpt(c1) && !isNanOpt(c2) && !isNanOpt(ca)) {
                        const sp = if (is_hwb) "hwb" else "hsl";
                        return ParsedColor{ space: sp, ch: [c0, c1, c2, ca] };
                    }
                }
            }
        }
    }
    if (startsWithIgnoreCase(raw, "color(") &&
        raw[raw.len - 1] == ')' &&
        containsWordIgnoreCase(raw, "none"))
    {
        if (fb := parseColorFuncBody(raw)) {
            const slash = splitTopSlash(alloc, fb.body);
            if (slash.len <= 2) {
                const toks = splitCssTokens(alloc, slash[0]);
                if (toks.len == 4) {
                    const sp = toLowerAlloc(alloc, toks[0]);
                    const norm_sp = if (std.mem.eql(u8, sp, "xyz")) "xyz-d65" else sp;
                    if (getSpaceCats(norm_sp) != null) {
                        const c0 = parseNumOrNone(alloc, toks[1]);
                        const c1 = parseNumOrNone(alloc, toks[2]);
                        const c2 = parseNumOrNone(alloc, toks[3]);
                        const ca = if (slash.len == 2) parseNumOrNone(alloc, slash[1]) else @as(f64?, 1.0);
                        if (!isNanOpt(c0) && !isNanOpt(c1) && !isNanOpt(c2) && !isNanOpt(ca)) {
                            return ParsedColor{ space: norm_sp, ch: [c0, c1, c2, ca] };
                        }
                    }
                }
            }
        }
    }
    const nc = normalizeSingleColorWithCC(alloc, raw, currentColorStr, depth + 1);
    const low = toLowerAlloc(alloc, trimCss(nc));
    if (std.mem.eql(u8, low, "transparent")) {
        return ParsedColor{ space: "srgb", ch: [0.0, 0.0, 0.0, 0.0] };
    }
    if (fb := parseColorFuncBody(low)) {
        if (std.mem.eql(u8, fb.fn_name, "rgb") || std.mem.eql(u8, fb.fn_name, "rgba")) {
            const parts = splitColorCh(alloc, fb.body);
            if (parts.len == 3 || parts.len == 4) {
                const r = jsParseFloat(parts[0]);
                const g = jsParseFloat(parts[1]);
                const b = jsParseFloat(parts[2]);
                const a: f64 = if (parts.len == 4) jsParseFloat(parts[3]) else 1.0;
                if (!std.math.isNan(r) && !std.math.isNan(g) && !std.math.isNan(b) && !std.math.isNan(a)) {
                    return ParsedColor{ space: "srgb", ch: [r / 255.0, g / 255.0, b / 255.0, a] };
                }
            }
        }
        if (std.mem.eql(u8, fb.fn_name, "color")) {
            const slash = splitTopSlash(alloc, fb.body);
            if (slash.len <= 2) {
                const toks = splitCssTokens(alloc, slash[0]);
                if (toks.len == 4) {
                    const sp = if (std.mem.eql(u8, toks[0], "xyz")) "xyz-d65" else toks[0];
                    if (getSpaceCats(sp) == null) return null;
                    const c0 = parseNumOrNone(alloc, toks[1]);
                    const c1 = parseNumOrNone(alloc, toks[2]);
                    const c2 = parseNumOrNone(alloc, toks[3]);
                    const ca = if (slash.len == 2) parseNumOrNone(alloc, slash[1]) else @as(f64?, 1.0);
                    if (isNanOpt(c0) || isNanOpt(c1) || isNanOpt(c2) || isNanOpt(ca)) return null;
                    return ParsedColor{ space: sp, ch: [c0, c1, c2, ca] };
                }
            }
        }
        if (std.mem.eql(u8, fb.fn_name, "lab") ||
            std.mem.eql(u8, fb.fn_name, "lch") ||
            std.mem.eql(u8, fb.fn_name, "oklab") ||
            std.mem.eql(u8, fb.fn_name, "oklch"))
        {
            const slash = splitTopSlash(alloc, fb.body);
            if (slash.len <= 2) {
                const toks = splitCssTokens(alloc, slash[0]);
                if (toks.len == 3) {
                    const c0 = parseNumOrNone(alloc, toks[0]);
                    const c1 = parseNumOrNone(alloc, toks[1]);
                    const c2 = parseNumOrNone(alloc, toks[2]);
                    const ca = if (slash.len == 2) parseNumOrNone(alloc, slash[1]) else @as(f64?, 1.0);
                    if (isNanOpt(c0) || isNanOpt(c1) || isNanOpt(c2) || isNanOpt(ca)) return null;
                    return ParsedColor{ space: fb.fn_name, ch: [c0, c1, c2, ca] };
                }
            }
        }
        if (std.mem.eql(u8, fb.fn_name, "hsl") || std.mem.eql(u8, fb.fn_name, "hwb")) {
            const slash = splitTopSlash(alloc, fb.body);
            if (slash.len <= 2) {
                const toks = splitCssTokens(alloc, slash[0]);
                if (toks.len == 3) {
                    const c0 = parseNumOrNone(alloc, toks[0]);
                    const c1 = parseNumOrNone(alloc, toks[1]);
                    const c2 = parseNumOrNone(alloc, toks[2]);
                    const ca = if (slash.len == 2) parseNumOrNone(alloc, slash[1]) else @as(f64?, 1.0);
                    if (isNanOpt(c0) || isNanOpt(c1) || isNanOpt(c2) || isNanOpt(ca)) return null;
                    return ParsedColor{ space: fb.fn_name, ch: [c0, c1, c2, ca] };
                }
            }
        }
    }
    return null;
}

fn parseAnyColor(alloc: std.mem.Allocator, cStr: []const u8, depth: u32): ParsedColor? {
    return parseAnyColorWithCC(alloc, cStr, "", depth);
}

fn mixColorsWithCC(
    alloc: std.mem.Allocator,
    rawSpace: []const u8,
    hueMethod: []const u8,
    c1Str: []const u8,
    p1: f64,
    c2Str: []const u8,
    p2: f64,
    currentColorStr: []const u8,
    depth: u32,
): ([]const u8)? {
    const space = if (std.mem.eql(u8, rawSpace, "xyz")) "xyz-d65" else rawSpace;
    const cats = getSpaceCats(space) orelse return null;
    const parsed1 = parseAnyColorWithCC(alloc, c1Str, currentColorStr, depth + 1) orelse return null;
    const parsed2 = parseAnyColorWithCC(alloc, c2Str, currentColorStr, depth + 1) orelse return null;
    const c1 = convertColor(parsed1, space) orelse return null;
    const c2 = convertColor(parsed2, space) orelse return null;

    const sum = p1 + p2;
    const alphaMult = if (sum < 100.0) sum / 100.0 else 1.0;
    const t1 = if (sum > 0.0) p1 / sum else 0.5;
    const t2 = if (sum > 0.0) p2 / sum else 0.5;
    const a1 = c1[3];
    const a2 = c2[3];
    let a: f64? = null;
    if (a1 == null && a2 == null) {
        a = null;
    } else if (a1 == null) {
        a = a2;
    } else if (a2 == null) {
        a = a1;
    } else {
        a = a1.? * t1 + a2.? * t2;
    }
    const pa: f64 = a ?? 1.0;
    const pa1: f64 = a1 ?? pa;
    const pa2: f64 = a2 ?? pa;

    let res: [3](f64?) = [0.0, 0.0, 0.0];
    let i: usize = 0;
    while (i < 3) : (i += 1) {
        const v1 = c1[i];
        const v2 = c2[i];
        if (v1 == null && v2 == null) {
            res[i] = null;
            continue;
        }
        if (cats[i] == 'H') {
            let h1: f64 = 0.0;
            if (hv1 := v1) { h1 = hv1; } else { h1 = v2.?; }
            let h2: f64 = 0.0;
            if (hv2 := v2) { h2 = hv2; } else { h2 = v1.?; }
            const diff = h2 - h1;
            if (std.mem.startsWith(u8, hueMethod, "shorter")) {
                if (diff > 180.0) h1 += 360.0 else if (diff < -180.0) h2 += 360.0;
            } else if (std.mem.startsWith(u8, hueMethod, "longer")) {
                if (diff > 0.0 && diff < 180.0) h1 += 360.0 else if (diff > -180.0 && diff <= 0.0) h2 += 360.0;
            } else if (std.mem.startsWith(u8, hueMethod, "increasing")) {
                if (h2 < h1) h2 += 360.0;
            } else if (std.mem.startsWith(u8, hueMethod, "decreasing")) {
                if (h1 < h2) h1 += 360.0;
            }
            res[i] = @mod(@mod(h1 * t1 + h2 * t2, 360.0) + 360.0, 360.0);
            continue;
        }
        if (v1 == null) {
            res[i] = v2;
            continue;
        }
        if (v2 == null) {
            res[i] = v1;
            continue;
        }
        const n1 = v1.?;
        const n2 = v2.?;
        res[i] = if (pa > 0.0) (n1 * pa1 * t1 + n2 * pa2 * t2) / pa else 0.0;
    }

    let outSpace = space;
    let outCh: [3](f64?) = res;
    const keep_cyl_none = (std.mem.eql(u8, space, "hsl") || std.mem.eql(u8, space, "hwb")) &&
        (res[0] == null || res[1] == null || res[2] == null || a == null);
    if ((std.mem.eql(u8, space, "hsl") || std.mem.eql(u8, space, "hwb")) && !keep_cyl_none) {
        const tmp = convertColor(ParsedColor{ space: space, ch: [res[0], res[1], res[2], a] }, "srgb") orelse return null;
        outSpace = "srgb";
        outCh = arr3Opt(tmp[0], tmp[1], tmp[2]);
    }
    let fa: f64? = null;
    if (av := a) {
        fa = av * alphaMult;
    }
    let aStr: []const u8 = "";
    if (fav := fa) {
        if (fav < 1.0 - 1e-6) {
            aStr = std.fmt.allocPrint(alloc, " / {s}", .{fmtNum(alloc, fav)}) catch "";
        }
    } else {
        aStr = " / none";
    }
    const s0 = fmtNum(alloc, outCh[0]);
    if (keep_cyl_none) {
        const s1 = if (v1 := outCh[1]) (std.fmt.allocPrint(alloc, "{s}%", .{fmtNum(alloc, v1)}) catch "none") else "none";
        const s2 = if (v2 := outCh[2]) (std.fmt.allocPrint(alloc, "{s}%", .{fmtNum(alloc, v2)}) catch "none") else "none";
        return std.fmt.allocPrint(alloc, "{s}({s} {s} {s}{s})", .{ outSpace, s0, s1, s2, aStr }) catch null;
    }
    const s1 = fmtNum(alloc, outCh[1]);
    const s2 = fmtNum(alloc, outCh[2]);
    if (std.mem.eql(u8, outSpace, "lab") ||
        std.mem.eql(u8, outSpace, "lch") ||
        std.mem.eql(u8, outSpace, "oklab") ||
        std.mem.eql(u8, outSpace, "oklch"))
    {
        return std.fmt.allocPrint(alloc, "{s}({s} {s} {s}{s})", .{ outSpace, s0, s1, s2, aStr }) catch null;
    }
    return std.fmt.allocPrint(alloc, "color({s} {s} {s} {s}{s})", .{ outSpace, s0, s1, s2, aStr }) catch null;
}

fn evalContrastColor(alloc: std.mem.Allocator, val: []const u8, depth: u32): ([]const u8)? {
    if (depth > 16) return null;
    const trimmed = trimCss(val);
    const inner = extractFuncBody(trimmed, "contrast-color") orelse return null;
    const parsed = parseAnyColor(alloc, trimCss(inner), depth + 1) orelse return null;
    const srgb = convertColor(parsed, "srgb") orelse return null;
    const r = chOrZero(srgb[0]);
    const g = chOrZero(srgb[1]);
    const b = chOrZero(srgb[2]);
    const Y = 0.21263900587151036 * srgbToLin(r) +
        0.715168678767756 * srgbToLin(g) +
        0.07219231536073371 * srgbToLin(b);
    return if (Y <= 0.179128784747792) "rgb(255, 255, 255)" else "rgb(0, 0, 0)";
}

// =========================================================================
// 8. normalizeSingleColor
// =========================================================================

fn mixManyColorsWithCC(
    alloc: std.mem.Allocator,
    rawSpace: []const u8,
    item_strs: []const []const u8,
    currentColorStr: []const u8,
    depth: u32,
): ([]const u8)? {
    if (item_strs.len == 0) return null;
    const space = if (std.mem.eql(u8, rawSpace, "xyz")) "xyz-d65" else rawSpace;
    const cats = getSpaceCats(space) orelse return null;

    let convs = ManagedVec<[4](f64?)>.init(alloc);
    let pcts = ManagedVec<f64?>.init(alloc);
    let spec_sum: f64 = 0.0;
    let unspec_cnt: usize = 0;

    for (raw_item of item_strs) {
        const mi = parseMixItem(alloc, raw_item);
        const parsed = parseAnyColorWithCC(alloc, mi.col, currentColorStr, depth + 1) orelse return null;
        const conv = convertColor(parsed, space) orelse return null;
        convs.push(conv) catch return null;
        pcts.push(mi.pct) catch return null;
        if (pv := mi.pct) {
            if (pv < 0.0) return null;
            spec_sum += pv;
        } else {
            unspec_cnt += 1;
        }
    }

    let resolved_pcts = ManagedVec<f64>.init(alloc);
    let total_sum: f64 = 0.0;
    for (p_opt of pcts.items) {
        let pv: f64 = 0.0;
        if (p := p_opt) {
            pv = p;
        } else if (item_strs.len == 1) {
            pv = 100.0;
        } else {
            pv = (100.0 - spec_sum) / @as(f64, @floatFromInt(unspec_cnt));
        }
        if (pv < 0.0) return null;
        resolved_pcts.push(pv) catch return null;
        total_sum += pv;
    }

    const alphaMult = if (total_sum < 100.0) total_sum / 100.0 else 1.0;
    let weights = ManagedVec<f64>.init(alloc);
    if (total_sum > 0.0) {
        for (pv of resolved_pcts.items) {
            weights.push(pv / total_sum) catch return null;
        }
    } else {
        const n = item_strs.len;
        let idx_w: usize = 0;
        while (idx_w < n) : (idx_w += 1) {
            let exp: usize = if (idx_w == 0) n - 1 else n - idx_w;
            let w: f64 = 1.0;
            while (exp > 0) : (exp -= 1) {
                w *= 0.5;
            }
            weights.push(w) catch return null;
        }
    }

    let a_sum: f64 = 0.0;
    let a_wsum: f64 = 0.0;
    let idx: usize = 0;
    while (idx < convs.items.len) : (idx += 1) {
        if (av := convs.items[idx][3]) {
            a_sum += av * weights.items[idx];
            a_wsum += weights.items[idx];
        }
    }
    const a: f64? = if (a_wsum > 0.0) a_sum / a_wsum else null;
    const pa: f64 = a ?? 1.0;

    let res: [3](f64?) = [0.0, 0.0, 0.0];
    let k: usize = 0;
    while (k < 3) : (k += 1) {
        let num_p: f64 = 0.0;
        let den_p: f64 = 0.0;
        let num_u: f64 = 0.0;
        let den_u: f64 = 0.0;
        let any_present = false;
        let j: usize = 0;
        while (j < convs.items.len) : (j += 1) {
            if (v := convs.items[j][k]) {
                any_present = true;
                const w = weights.items[j];
                const paj: f64 = convs.items[j][3] ?? pa;
                num_p += v * paj * w;
                den_p += paj * w;
                num_u += v * w;
                den_u += w;
            }
        }
        if (!any_present) {
            res[k] = null;
        } else if (cats[k] == 'H') {
            res[k] = @mod(@mod(num_u / den_u, 360.0) + 360.0, 360.0);
        } else if (den_p > 0.0) {
            res[k] = num_p / den_p;
        } else {
            res[k] = num_u / den_u;
        }
    }

    let outSpace = space;
    let outCh: [3](f64?) = res;
    const keep_cyl_none = (std.mem.eql(u8, space, "hsl") || std.mem.eql(u8, space, "hwb")) &&
        (res[0] == null || res[1] == null || res[2] == null || a == null);
    if ((std.mem.eql(u8, space, "hsl") || std.mem.eql(u8, space, "hwb")) && !keep_cyl_none) {
        const tmp = convertColor(ParsedColor{ space: space, ch: [res[0], res[1], res[2], a] }, "srgb") orelse return null;
        outSpace = "srgb";
        outCh = arr3Opt(tmp[0], tmp[1], tmp[2]);
    }
    let fa: f64? = null;
    if (av := a) {
        fa = av * alphaMult;
    }
    let aStr: []const u8 = "";
    if (fav := fa) {
        if (fav < 1.0 - 1e-6) {
            aStr = std.fmt.allocPrint(alloc, " / {s}", .{fmtNum(alloc, fav)}) catch "";
        }
    } else {
        aStr = " / none";
    }
    const s0 = fmtNum(alloc, outCh[0]);
    if (keep_cyl_none) {
        const s1 = if (v1 := outCh[1]) (std.fmt.allocPrint(alloc, "{s}%", .{fmtNum(alloc, v1)}) catch "none") else "none";
        const s2 = if (v2 := outCh[2]) (std.fmt.allocPrint(alloc, "{s}%", .{fmtNum(alloc, v2)}) catch "none") else "none";
        return std.fmt.allocPrint(alloc, "{s}({s} {s} {s}{s})", .{ outSpace, s0, s1, s2, aStr }) catch null;
    }
    const s1 = fmtNum(alloc, outCh[1]);
    const s2 = fmtNum(alloc, outCh[2]);
    if (std.mem.eql(u8, outSpace, "lab") ||
        std.mem.eql(u8, outSpace, "lch") ||
        std.mem.eql(u8, outSpace, "oklab") ||
        std.mem.eql(u8, outSpace, "oklch"))
    {
        return std.fmt.allocPrint(alloc, "{s}({s} {s} {s}{s})", .{ outSpace, s0, s1, s2, aStr }) catch null;
    }
    return std.fmt.allocPrint(alloc, "color({s} {s} {s} {s}{s})", .{ outSpace, s0, s1, s2, aStr }) catch null;
}

fn clamp255(x: f64): i32 {
    if (std.math.isNan(x)) return 0;
    if (!std.math.isFinite(x)) return if (x > 0.0) 255 else 0;
    const r = @round(x);
    if (r <= 0.0) return 0;
    if (r >= 255.0) return 255;
    return @as(i32, @intFromFloat(r));
}

fn fmtRgbNoneChannel(alloc: std.mem.Allocator, ev: []const u8): ([]const u8)? {
    if (std.ascii.eqlIgnoreCase(ev, "none")) return "none";
    if (startsWithIgnoreCase(ev, "calc(")) return canonCalcColor(alloc, ev);
    if (std.ascii.eqlIgnoreCase(ev, "Infinity") || std.ascii.eqlIgnoreCase(ev, "+Infinity") ||
        std.ascii.eqlIgnoreCase(ev, "Infinity%") || std.ascii.eqlIgnoreCase(ev, "+Infinity%"))
    {
        return "1";
    }
    if (std.ascii.eqlIgnoreCase(ev, "-Infinity") || std.ascii.eqlIgnoreCase(ev, "-Infinity%")) {
        return "0";
    }
    const raw = jsParseFloat(ev);
    if (std.math.isNan(raw)) return null;
    const norm = if (endsWithIgnoreCase(ev, "%")) raw / 100.0 else raw / 255.0;
    let clamped = @max(0.0, @min(1.0, norm));
    if (@abs(clamped) < 1e-9) clamped = 0.0;
    return fmtFixed(alloc, clamped, 8);
}

fn formatRgbWithNoneAsSrgb(
    alloc: std.mem.Allocator,
    ev0: []const u8,
    ev1: []const u8,
    ev2: []const u8,
    evA: []const u8,
): ([]const u8)? {
    const rStr = fmtRgbNoneChannel(alloc, ev0) orelse return null;
    const gStr = fmtRgbNoneChannel(alloc, ev1) orelse return null;
    const bStr = fmtRgbNoneChannel(alloc, ev2) orelse return null;
    let aOut: []const u8 = "";
    if (evA.len > 0) {
        if (std.ascii.eqlIgnoreCase(evA, "none")) {
            aOut = " / none";
        } else if (startsWithIgnoreCase(evA, "calc(")) {
            aOut = std.fmt.allocPrint(alloc, " / {s}", .{canonCalcColor(alloc, evA)}) catch return null;
        } else {
            const raw_a = parseAlphaComp(evA);
            if (std.math.isNan(raw_a)) return null;
            let ca = @max(0.0, @min(1.0, raw_a));
            if (@abs(ca) < 1e-9) ca = 0.0;
            if (ca < 1.0 - 1e-7) {
                aOut = std.fmt.allocPrint(alloc, " / {s}", .{fmtFixed(alloc, ca, 8)}) catch return null;
            }
        }
    }
    return std.fmt.allocPrint(alloc, "color(srgb {s} {s} {s}{s})", .{ rStr, gStr, bStr, aOut }) catch null;
}

fn fmtRgbOut(alloc: std.mem.Allocator, r: f64, g: f64, b: f64, a_opt: f64?): []const u8 {
    const rr = clamp255(r);
    const gg = clamp255(g);
    const bb = clamp255(b);
    if (a := a_opt) {
        if (a < 1.0) {
            const aa = if (std.math.isNan(a) || a <= 0.0) 0.0 else if (a >= 1.0) 1.0 else a;
            const astr = fmtFixed(alloc, aa, 6);
            return std.fmt.allocPrint(alloc, "rgba({d}, {d}, {d}, {s})", .{ rr, gg, bb, astr }) catch "";
        }
    }
    return std.fmt.allocPrint(alloc, "rgb({d}, {d}, {d})", .{ rr, gg, bb }) catch "";
}

fn normHueDeg(alloc: std.mem.Allocator, t: []const u8): []const u8 {
    if (startsWithIgnoreCase(t, "calc(")) return canonCalcColor(alloc, t);
    if (std.ascii.eqlIgnoreCase(t, "none")) return "none";
    let h = jsParseFloat(t);
    if (endsWithIgnoreCase(t, "rad")) h = h * 180.0 / std.math.pi;
    else if (endsWithIgnoreCase(t, "grad")) h = h * 0.9;
    else if (endsWithIgnoreCase(t, "turn")) h = h * 360.0;
    if (!std.math.isFinite(h)) return "0";
    const deg = @mod(@mod(h, 360.0) + 360.0, 360.0);
    return fmtFixed(alloc, deg, 6);
}

fn normAlphaOut(alloc: std.mem.Allocator, atRaw: []const u8): []const u8 {
    const at = evalColorExpr(alloc, atRaw);
    if (startsWithIgnoreCase(at, "calc(")) {
        return std.fmt.allocPrint(alloc, " / {s}", .{canonCalcColor(alloc, at)}) catch "";
    }
    if (std.ascii.eqlIgnoreCase(at, "none")) return " / none";
    const parsed = jsParseFloat(at);
    const raw_v = if (endsWithIgnoreCase(at, "%")) parsed / 100.0 else parsed;
    if (!std.math.isFinite(raw_v)) return "";
    const av = @max(0.0, @min(1.0, raw_v));
    if (av >= 1.0) return "";
    return std.fmt.allocPrint(alloc, " / {s}", .{fmtFixed(alloc, av, 6)}) catch "";
}

fn hexDigitVal(c: u8): i32 {
    if (c >= '0' && c <= '9') return @as(i32, c - '0');
    if (c >= 'a' && c <= 'f') return @as(i32, c - 'a' + 10);
    if (c >= 'A' && c <= 'F') return @as(i32, c - 'A' + 10);
    return -1;
}

fn parseHexByte(a: u8, b: u8): i32 {
    const hi = hexDigitVal(a);
    const lo = hexDigitVal(b);
    if (hi < 0 || lo < 0) return -1;
    return hi * 16 + lo;
}

fn isRelativeColorStart(s: []const u8): bool {
    const fns: [11][]const u8 = ["rgb(", "rgba(", "hsl(", "hsla(", "hwb(", "lab(", "lch(", "oklab(", "oklch(", "color(", "alpha("];
    for (fn_p of fns) {
        if (startsWithIgnoreCase(s, fn_p)) {
            const rest = trimCss(s[fn_p.len..]);
            if (startsWithIgnoreCase(rest, "from") && rest.len > 4 && isCssWs(rest[4])) {
                return true;
            }
            return false;
        }
    }
    return false;
}

fn parsePctToken(t: []const u8): f64? {
    if (!endsWithIgnoreCase(t, "%")) return null;
    const inner = t[0 .. t.len - 1];
    if (!isStrictJsNumber(inner)) return null;
    return std.fmt.parseFloat(f64, inner) catch null;
}

fn fmtRgbCh(alloc: std.mem.Allocator, ev: []const u8): []const u8 {
    if (startsWithIgnoreCase(ev, "calc(")) return canonCalcColor(alloc, ev);
    if (std.ascii.eqlIgnoreCase(ev, "none")) return "none";
    const raw_v = jsParseFloat(ev);
    const v = if (endsWithIgnoreCase(ev, "%")) (raw_v / 100.0) * 255.0 else raw_v;
    if (!std.math.isFinite(v)) return "0";
    return fmtFixed(alloc, @max(0.0, @min(255.0, v)), 6);
}

fn fmtSl(alloc: std.mem.Allocator, ev: []const u8, clampZero: bool): []const u8 {
    if (startsWithIgnoreCase(ev, "calc(")) return canonCalcColor(alloc, ev);
    if (std.ascii.eqlIgnoreCase(ev, "none")) return "none";
    let v = jsParseFloat(ev);
    if (!std.math.isFinite(v)) return "0";
    if (clampZero && v < 0.0) v = 0.0;
    const num_str = fmtFixed(alloc, v, 8);
    return num_str;
}

fn fmtWb(alloc: std.mem.Allocator, ev: []const u8): []const u8 {
    if (startsWithIgnoreCase(ev, "calc(")) return canonCalcColor(alloc, ev);
    if (std.ascii.eqlIgnoreCase(ev, "none")) return "none";
    const v = jsParseFloat(ev);
    if (!std.math.isFinite(v)) return ev;
    const num_str = fmtFixed(alloc, v, 6);
    return num_str;
}

fn parseLabL(alloc: std.mem.Allocator, raw: []const u8, ok: bool): []const u8 {
    const t = evalColorExpr(alloc, raw);
    if (std.ascii.eqlIgnoreCase(t, "none")) return "none";
    if (startsWithIgnoreCase(t, "calc(")) return t;
    let v = jsParseFloat(t);
    if (std.math.isNan(v)) return t;
    if (ok) {
        if (endsWithIgnoreCase(t, "%")) v = v / 100.0;
        v = @max(0.0, @min(1.0, v));
    } else {
        v = @max(0.0, @min(100.0, v));
    }
    return fmtFixed(alloc, v, 6);
}

fn parseLabABOrC(alloc: std.mem.Allocator, raw: []const u8, ok: bool, isChroma: bool): []const u8 {
    if (sc := evalSpecCalc(alloc, raw)) return sc;
    const t = evalColorExpr(alloc, raw);
    if (std.ascii.eqlIgnoreCase(t, "none")) return "none";
    if (startsWithIgnoreCase(t, "calc(")) return canonCalcColor(alloc, t);
    let v = jsParseFloat(t);
    if (std.math.isNan(v)) return t;
    if (endsWithIgnoreCase(t, "%")) {
        v = if (ok) v * 0.004 else if (isChroma) v * 1.5 else v * 1.25;
    }
    if (isChroma) v = @max(0.0, v);
    return fmtFixed(alloc, v, 6);
}

fn parseLabH(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    if (sc := evalSpecCalc(alloc, raw)) return sc;
    const t = evalColorExpr(alloc, raw);
    if (std.ascii.eqlIgnoreCase(t, "none")) return "none";
    if (startsWithIgnoreCase(t, "calc(")) return canonCalcColor(alloc, t);
    let h = jsParseFloat(t);
    if (std.math.isNan(h)) return t;
    if (endsWithIgnoreCase(t, "rad")) h = h * 180.0 / std.math.pi;
    else if (endsWithIgnoreCase(t, "grad")) h = h * 0.9;
    else if (endsWithIgnoreCase(t, "turn")) h = h * 360.0;
    h = @mod(@mod(h, 360.0) + 360.0, 360.0);
    return fmtPrecision6(alloc, h);
}

fn parseRgbComp(ev: []const u8): f64 {
    const s = trimCss(ev);
    if (std.ascii.eqlIgnoreCase(s, "Infinity") || std.ascii.eqlIgnoreCase(s, "+Infinity") ||
        std.ascii.eqlIgnoreCase(s, "Infinity%") || std.ascii.eqlIgnoreCase(s, "+Infinity%"))
    {
        return std.math.inf(f64);
    }
    if (std.ascii.eqlIgnoreCase(s, "-Infinity") || std.ascii.eqlIgnoreCase(s, "-Infinity%")) {
        return -std.math.inf(f64);
    }
    const v = jsParseFloat(s);
    if (endsWithIgnoreCase(s, "%")) return (v / 100.0) * 255.0;
    return v;
}

fn parseAlphaComp(ev: []const u8): f64 {
    const s = trimCss(ev);
    if (std.ascii.eqlIgnoreCase(s, "Infinity") || std.ascii.eqlIgnoreCase(s, "+Infinity") ||
        std.ascii.eqlIgnoreCase(s, "Infinity%") || std.ascii.eqlIgnoreCase(s, "+Infinity%"))
    {
        return std.math.inf(f64);
    }
    if (std.ascii.eqlIgnoreCase(s, "-Infinity") || std.ascii.eqlIgnoreCase(s, "-Infinity%")) {
        return -std.math.inf(f64);
    }
    const v = jsParseFloat(s);
    if (endsWithIgnoreCase(s, "%")) return v / 100.0;
    return v;
}

fn fmtColorFnComp(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    const t = evalColorExpr(alloc, raw);
    if (std.ascii.eqlIgnoreCase(t, "none")) return "none";
    if (startsWithIgnoreCase(t, "calc(")) return canonCalcColor(alloc, t);
    if (std.mem.eql(u8, t, "Infinity") || std.mem.eql(u8, t, "Infinity%")) return "calc(infinity)";
    if (std.mem.eql(u8, t, "-Infinity") || std.mem.eql(u8, t, "-Infinity%")) return "calc(-infinity)";
    let v = jsParseFloat(t);
    if (std.math.isNan(v)) return t;
    if (endsWithIgnoreCase(t, "%")) v = v / 100.0;
    return fmtFixed(alloc, v, 8);
}

struct MixItem {
    col: []const u8;
    pct: f64?;
}

fn parseMixPctTok(alloc: std.mem.Allocator, tok: []const u8): f64? {
    if (p := parsePctToken(tok)) return p;
    if (startsWithIgnoreCase(tok, "calc(") ||
        startsWithIgnoreCase(tok, "min(") ||
        startsWithIgnoreCase(tok, "max(") ||
        startsWithIgnoreCase(tok, "clamp("))
    {
        return parsePctToken(evalColorExprExt(alloc, tok, true));
    }
    return null;
}

fn parseMixItem(alloc: std.mem.Allocator, item: []const u8): MixItem {
    const toks = splitCssTokens(alloc, item);
    if (toks.len == 1) return MixItem{ col: toks[0], pct: null };
    if (toks.len >= 2) {
        if (p_first := parseMixPctTok(alloc, toks[0])) {
            return MixItem{ col: joinSpace(alloc, toks[1..]), pct: p_first };
        }
        if (p_last := parseMixPctTok(alloc, toks[toks.len - 1])) {
            return MixItem{ col: joinSpace(alloc, toks[0 .. toks.len - 1]), pct: p_last };
        }
    }
    return MixItem{ col: item, pct: null };
}

fn isCssNumericLiteral(t: []const u8): bool {
    const s = trimCss(t);
    if (s.len == 0) return false;
    if (endsWithIgnoreCase(s, "%")) {
        return isStrictJsNumber(s[0 .. s.len - 1]);
    }
    return isStrictJsNumber(s);
}

fn hasTopLevelMulDiv(s: []const u8): bool {
    let d: i32 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '(') d += 1;
        else if (c == ')' && d > 0) d -= 1;
        else if (d == 0 && (c == '*' || c == '/')) return true;
    }
    return false;
}

fn canonRelCalcInner(alloc: std.mem.Allocator, expr: []const u8): []const u8 {
    const t = trimCss(expr);
    if (t.len == 0) return t;

    // Strip outer redundant parentheses if they wrap the entire expression.
    if (t[0] == '(' && t[t.len - 1] == ')') {
        let depth_p: i32 = 0;
        let wraps = true;
        let idx: usize = 0;
        while (idx < t.len) : (idx += 1) {
            if (t[idx] == '(') depth_p += 1;
            else if (t[idx] == ')') {
                depth_p -= 1;
                if (depth_p == 0 && idx + 1 < t.len) {
                    wraps = false;
                    break;
                }
            }
        }
        if (wraps) {
            return std.fmt.allocPrint(alloc, "({s})", .{canonRelCalcInner(alloc, t[1 .. t.len - 1])}) catch t;
        }
    }

    // Find top-level '+' or '-' first (lowest precedence).
    let d: i32 = 0;
    let i: usize = 0;
    let split_idx: usize? = null;
    let split_op: u8 = 0;
    while (i < t.len) : (i += 1) {
        const c = t[i];
        if (c == '(') d += 1;
        else if (c == ')' && d > 0) d -= 1;
        else if (d == 0 && (c == '+' || c == '-') && i > 0 && isCssWs(t[i - 1]) && i + 1 < t.len && isCssWs(t[i + 1])) {
            split_idx = i;
            split_op = c;
        }
    }
    if (split_idx == null) {
        d = 0;
        i = 0;
        while (i < t.len) : (i += 1) {
            const c = t[i];
            if (c == '(') d += 1;
            else if (c == ')' && d > 0) d -= 1;
            else if (d == 0 && (c == '*' || c == '/')) {
                split_idx = i;
                split_op = c;
            }
        }
    }

    if (si := split_idx) {
        const lhs_raw = trimCss(t[0..si]);
        const rhs_raw = trimCss(t[si + 1 ..]);
        let lhs = canonRelCalcInner(alloc, lhs_raw);
        let rhs = canonRelCalcInner(alloc, rhs_raw);
        if (split_op == '/' && isStrictJsNumber(rhs)) {
            const v = jsParseFloat(rhs);
            if (std.math.isFinite(v) && v != 0.0) {
                const inv_str = fmtNum(alloc, 1.0 / v);
                rhs = lhs;
                lhs = inv_str;
                split_op = '*';
            }
        }
        if (split_op == '-' && isCssNumericLiteral(rhs)) {
            if (isStrictJsNumber(rhs)) {
                const v = jsParseFloat(rhs);
                if (std.math.isFinite(v)) {
                    const nv = if (v == 0.0) @as(f64, 0.0) else -v;
                    rhs = fmtNum(alloc, nv);
                    split_op = '+';
                }
            } else if (endsWithIgnoreCase(rhs, "%") && isStrictJsNumber(rhs[0 .. rhs.len - 1])) {
                const v = jsParseFloat(rhs[0 .. rhs.len - 1]);
                if (std.math.isFinite(v)) {
                    const nv = if (v == 0.0) @as(f64, 0.0) else -v;
                    rhs = std.fmt.allocPrint(alloc, "{s}%", .{fmtNum(alloc, nv)}) catch rhs;
                    split_op = '+';
                }
            }
        }
        if (split_op == '*' || split_op == '+') {
            if (isCssNumericLiteral(rhs) && !isCssNumericLiteral(lhs)) {
                const tmp = lhs;
                lhs = rhs;
                rhs = tmp;
            }
        }
        if (split_op == '+' || split_op == '-') {
            if (hasTopLevelMulDiv(lhs)) {
                lhs = std.fmt.allocPrint(alloc, "({s})", .{lhs}) catch lhs;
            }
            if (hasTopLevelMulDiv(rhs)) {
                rhs = std.fmt.allocPrint(alloc, "({s})", .{rhs}) catch rhs;
            }
        }
        return std.fmt.allocPrint(alloc, "{s} {c} {s}", .{ lhs, split_op, rhs }) catch t;
    }

    if (isStrictJsNumber(t)) {
        const v = jsParseFloat(t);
        if (std.math.isFinite(v)) return fmtNum(alloc, v);
    }
    return toLowerAlloc(alloc, t);
}

fn canonRelCalc(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    const t = trimCss(raw);
    if (!startsWithIgnoreCase(t, "calc(") || t[t.len - 1] != ')') return toLowerAlloc(alloc, t);
    const inner = canonRelCalcInner(alloc, t[5 .. t.len - 1]);
    return std.fmt.allocPrint(alloc, "calc({s})", .{inner}) catch toLowerAlloc(alloc, t);
}

fn normalizeCurrentColorRelative(alloc: std.mem.Allocator, val: []const u8): []const u8 {
    const trimmed = trimCss(val);
    const fb = parseColorFuncBody(trimmed) orelse return toLowerAlloc(alloc, trimmed);
    const fn_low = toLowerAlloc(alloc, fb.fn_name);
    const slash = splitTopSlash(alloc, fb.body);
    if (slash.len == 0 || slash.len > 2) return toLowerAlloc(alloc, trimmed);

    const main_toks = splitCssTokens(alloc, slash[0]);
    let norm_toks = ManagedVec<[]const u8>.init(alloc);
    for (tok of main_toks) {
        if (startsWithIgnoreCase(tok, "calc(") && tok[tok.len - 1] == ')') {
            norm_toks.push(canonRelCalc(alloc, tok)) catch {};
        } else {
            norm_toks.push(toLowerAlloc(alloc, tok)) catch {};
        }
    }
    const main_str = joinSpace(alloc, norm_toks.items);

    if (slash.len == 2) {
        const a_raw = trimCss(slash[1]);
        const a_low = toLowerAlloc(alloc, a_raw);
        let a_norm = a_low;
        if (std.mem.eql(u8, a_low, "none") || std.mem.eql(u8, a_low, "alpha")) {
            a_norm = a_low;
        } else if (startsWithIgnoreCase(a_low, "calc(") && a_low[a_low.len - 1] == ')') {
            a_norm = canonRelCalc(alloc, a_low);
        } else if (pct := parsePctToken(a_low)) {
            const av = @max(0.0, @min(1.0, pct / 100.0));
            a_norm = fmtNum(alloc, av);
        } else if (isStrictJsNumber(a_low)) {
            const av = @max(0.0, @min(1.0, jsParseFloat(a_low)));
            a_norm = fmtNum(alloc, av);
        }
        return std.fmt.allocPrint(alloc, "{s}({s} / {s})", .{ fn_low, main_str, a_norm }) catch toLowerAlloc(alloc, trimmed);
    }

    return std.fmt.allocPrint(alloc, "{s}({s})", .{ fn_low, main_str }) catch toLowerAlloc(alloc, trimmed);
}

fn parseEvalColorAlpha(evA: []const u8): f64 {
    if (std.ascii.eqlIgnoreCase(evA, "infinity") ||
        std.ascii.eqlIgnoreCase(evA, "+infinity") ||
        std.ascii.eqlIgnoreCase(evA, "infinity%") ||
        std.ascii.eqlIgnoreCase(evA, "+infinity%"))
    {
        return std.math.inf(f64);
    }
    if (std.ascii.eqlIgnoreCase(evA, "-infinity") ||
        std.ascii.eqlIgnoreCase(evA, "-infinity%"))
    {
        return -std.math.inf(f64);
    }
    return if (endsWithIgnoreCase(evA, "%")) jsParseFloat(evA) / 100.0 else jsParseFloat(evA);
}

fn normalizeAlphaRelative(alloc: std.mem.Allocator, val: []const u8, depth: u32): []const u8 {
    const trimmed = trimCss(val);
    const fb = parseColorFuncBody(trimmed) orelse return toLowerAlloc(alloc, trimmed);
    const slash = splitTopSlash(alloc, fb.body);
    if (slash.len == 0 || slash.len > 2) return toLowerAlloc(alloc, trimmed);

    const main_trim = trimCss(slash[0]);
    if (!startsWithIgnoreCase(main_trim, "from") || main_trim.len <= 4 || !isCssWs(main_trim[4])) {
        return toLowerAlloc(alloc, trimmed);
    }
    const origin_raw = trimCss(main_trim[5..]);
    const origin_low = toLowerAlloc(alloc, origin_raw);
    let origin_norm = origin_low;
    if (std.mem.indexOfScalar(u8, origin_low, '(') == null && origin_low.len > 0 && origin_low[0] != '#') {
        origin_norm = origin_low;
    } else if (startsWithIgnoreCase(origin_low, "color-mix(")) {
        origin_norm = origin_low;
    } else if (isRelativeColorStart(origin_low) && !startsWithIgnoreCase(origin_low, "alpha(")) {
        origin_norm = normalizeCurrentColorRelative(alloc, origin_raw);
    } else {
        origin_norm = normalizeSingleColorImpl(alloc, origin_raw, depth + 1);
    }

    if (slash.len == 2) {
        const a_raw = trimCss(slash[1]);
        const a_low = toLowerAlloc(alloc, a_raw);
        let a_norm = a_low;
        if (containsIgnoreCase(a_raw, "var(")) {
            a_norm = a_raw;
        } else if (std.mem.eql(u8, a_low, "none") || std.mem.eql(u8, a_low, "alpha")) {
            a_norm = a_low;
        } else if (startsWithIgnoreCase(a_low, "calc(") && a_low[a_low.len - 1] == ')') {
            a_norm = canonRelCalc(alloc, a_low);
        } else if (parsePctToken(a_low) != null) {
            a_norm = a_low;
        } else if (isStrictJsNumber(a_low)) {
            a_norm = fmtNum(alloc, jsParseFloat(a_low));
        }
        return std.fmt.allocPrint(alloc, "alpha(from {s} / {s})", .{ origin_norm, a_norm }) catch toLowerAlloc(alloc, trimmed);
    }

    return std.fmt.allocPrint(alloc, "alpha(from {s})", .{ origin_norm }) catch toLowerAlloc(alloc, trimmed);
}

fn normalizeSingleColorWithCC(alloc: std.mem.Allocator, val: []const u8, currentColorStr: []const u8, depth: u32): []const u8 {
    if (depth > 16 || val.len == 0) return val;
    const s = toLowerAlloc(alloc, trimCss(val));
    if (s.len == 0) return val;
    if (std.mem.eql(u8, s, "currentcolor") && currentColorStr.len > 0) {
        return currentColorStr;
    }

    if (isRelativeColorStart(s)) {
        if (startsWithIgnoreCase(s, "alpha(")) {
            return normalizeAlphaRelative(alloc, val, depth + 1);
        }
        if (!containsWordIgnoreCase(s, "currentcolor") || currentColorStr.len > 0) {
            const rel = resolveRelativeColorImpl(alloc, val, if (currentColorStr.len > 0) currentColorStr else "rgb(0, 0, 0)", depth + 1);
            if (!std.mem.eql(u8, rel, val)) return rel;
        }
        return normalizeCurrentColorRelative(alloc, val);
    }
    if (namedRgb := lookupNamedColorRgb(alloc, s)) {
        return namedRgb;
    }
    if (nativeCol := parseColorCss4Native(alloc, s)) {
        return nativeCol;
    }

    if (s[0] == '#') {
        const hex = s[1..];
        if (hex.len == 3) {
            const r = parseHexByte(hex[0], hex[0]);
            const g = parseHexByte(hex[1], hex[1]);
            const b = parseHexByte(hex[2], hex[2]);
            if (r >= 0 && g >= 0 && b >= 0) {
                return std.fmt.allocPrint(alloc, "rgb({d}, {d}, {d})", .{ r, g, b }) catch val;
            }
        } else if (hex.len == 4) {
            const r = parseHexByte(hex[0], hex[0]);
            const g = parseHexByte(hex[1], hex[1]);
            const b = parseHexByte(hex[2], hex[2]);
            const a_int = parseHexByte(hex[3], hex[3]);
            if (r >= 0 && g >= 0 && b >= 0 && a_int >= 0) {
                const a = @as(f64, @floatFromInt(a_int)) / 255.0;
                if (a >= 1.0) return std.fmt.allocPrint(alloc, "rgb({d}, {d}, {d})", .{ r, g, b }) catch val;
                return std.fmt.allocPrint(alloc, "rgba({d}, {d}, {d}, {s})", .{ r, g, b, fmtFixed(alloc, a, 3) }) catch val;
            }
        } else if (hex.len == 6) {
            const r = parseHexByte(hex[0], hex[1]);
            const g = parseHexByte(hex[2], hex[3]);
            const b = parseHexByte(hex[4], hex[5]);
            if (r >= 0 && g >= 0 && b >= 0) {
                return std.fmt.allocPrint(alloc, "rgb({d}, {d}, {d})", .{ r, g, b }) catch val;
            }
        } else if (hex.len == 8) {
            const r = parseHexByte(hex[0], hex[1]);
            const g = parseHexByte(hex[2], hex[3]);
            const b = parseHexByte(hex[4], hex[5]);
            const a_int = parseHexByte(hex[6], hex[7]);
            if (r >= 0 && g >= 0 && b >= 0 && a_int >= 0) {
                const a = @as(f64, @floatFromInt(a_int)) / 255.0;
                if (a >= 1.0) return std.fmt.allocPrint(alloc, "rgb({d}, {d}, {d})", .{ r, g, b }) catch val;
                return std.fmt.allocPrint(alloc, "rgba({d}, {d}, {d}, {s})", .{ r, g, b, fmtFixed(alloc, a, 3) }) catch val;
            }
        }
    }

    if (fb := parseColorFuncBody(s)) {
        const body = trimCss(fb.body);
        // rgb() / rgba()
        if ((std.mem.eql(u8, fb.fn_name, "rgb") || std.mem.eql(u8, fb.fn_name, "rgba")) &&
            !containsWordIgnoreCase(body, "from") &&
            !(hasTopLevelComma(body) && containsWordIgnoreCase(body, "none")))
        {
            const slash = splitTopSlash(alloc, body);
            const chParts = splitColorCh(alloc, slash[0]);
            if (chParts.len == 3 || (chParts.len == 4 && slash.len == 1)) {
                const ev0 = evalColorExpr(alloc, chParts[0]);
                const ev1 = evalColorExpr(alloc, chParts[1]);
                const ev2 = evalColorExpr(alloc, chParts[2]);
                const evA = if (slash.len == 2) evalColorExpr(alloc, slash[1]) else if (chParts.len == 4) evalColorExpr(alloc, chParts[3]) else "";
                if (!hasTopLevelComma(body) && chParts.len == 3 &&
                    (std.ascii.eqlIgnoreCase(ev0, "none") ||
                    std.ascii.eqlIgnoreCase(ev1, "none") ||
                    std.ascii.eqlIgnoreCase(ev2, "none") ||
                    (evA.len > 0 && std.ascii.eqlIgnoreCase(evA, "none"))))
                {
                    if (out := formatRgbWithNoneAsSrgb(alloc, ev0, ev1, ev2, evA)) {
                        return out;
                    }
                }
                if (startsWithIgnoreCase(ev0, "calc(") ||
                    startsWithIgnoreCase(ev1, "calc(") ||
                    startsWithIgnoreCase(ev2, "calc(") ||
                    startsWithIgnoreCase(evA, "calc("))
                {
                    const aOut = if (evA.len > 0) normAlphaOut(alloc, if (slash.len == 2) slash[1] else chParts[3]) else "";
                    return std.fmt.allocPrint(alloc, "rgb({s} {s} {s}{s})", .{
                        fmtRgbCh(alloc, ev0), fmtRgbCh(alloc, ev1), fmtRgbCh(alloc, ev2), aOut,
                    }) catch val;
                }
                const r = parseRgbComp(ev0);
                const g = parseRgbComp(ev1);
                const b = parseRgbComp(ev2);
                let a: f64 = 1.0;
                if (evA.len > 0) {
                    a = parseAlphaComp(evA);
                }
                if (!std.math.isNan(r) && !std.math.isNan(g) && !std.math.isNan(b) && !std.math.isNan(a)) {
                    return fmtRgbOut(alloc, r, g, b, a);
                }
            }
        }

        // hsl() / hsla()
        if ((std.mem.eql(u8, fb.fn_name, "hsl") || std.mem.eql(u8, fb.fn_name, "hsla")) &&
            !containsWordIgnoreCase(body, "from") &&
            !(hasTopLevelComma(body) && containsWordIgnoreCase(body, "none")))
        {
            const slash = splitTopSlash(alloc, body);
            const chParts = splitColorCh(alloc, slash[0]);
            if (chParts.len == 3 || (chParts.len == 4 && slash.len == 1)) {
                const ev0 = evalColorExpr(alloc, chParts[0]);
                const ev1 = evalColorExpr(alloc, chParts[1]);
                const ev2 = evalColorExpr(alloc, chParts[2]);
                const evA = if (slash.len == 2) evalColorExpr(alloc, slash[1]) else if (chParts.len == 4) evalColorExpr(alloc, chParts[3]) else "";
                if (!hasTopLevelComma(body) && chParts.len == 3 &&
                    (std.ascii.eqlIgnoreCase(ev0, "none") ||
                    std.ascii.eqlIgnoreCase(ev1, "none") ||
                    std.ascii.eqlIgnoreCase(ev2, "none") ||
                    (evA.len > 0 && std.ascii.eqlIgnoreCase(evA, "none"))))
                {
                    const hStr = normHueDeg(alloc, ev0);
                    const sRaw = fmtSl(alloc, ev1, true);
                    const sStr = if (!std.mem.eql(u8, sRaw, "none") && !startsWithIgnoreCase(sRaw, "calc("))
                        (std.fmt.allocPrint(alloc, "{s}%", .{sRaw}) catch sRaw)
                    else
                        sRaw;
                    const lRaw = fmtSl(alloc, ev2, false);
                    const lStr = if (!std.mem.eql(u8, lRaw, "none") && !startsWithIgnoreCase(lRaw, "calc("))
                        (std.fmt.allocPrint(alloc, "{s}%", .{lRaw}) catch lRaw)
                    else
                        lRaw;
                    const aOut = if (evA.len > 0) normAlphaOut(alloc, if (slash.len == 2) slash[1] else chParts[3]) else "";
                    return std.fmt.allocPrint(alloc, "hsl({s} {s} {s}{s})", .{ hStr, sStr, lStr, aOut }) catch val;
                }
                if (startsWithIgnoreCase(ev0, "calc(") ||
                    startsWithIgnoreCase(ev1, "calc(") ||
                    startsWithIgnoreCase(ev2, "calc(") ||
                    startsWithIgnoreCase(evA, "calc("))
                {
                    const aOut = if (evA.len > 0) normAlphaOut(alloc, if (slash.len == 2) slash[1] else chParts[3]) else "";
                    return std.fmt.allocPrint(alloc, "hsl({s} {s} {s}{s})", .{
                        normHueDeg(alloc, ev0), fmtSl(alloc, ev1, true), fmtSl(alloc, ev2, false), aOut,
                    }) catch val;
                }
                let h = if (std.ascii.eqlIgnoreCase(ev0, "none")) 0.0 else jsParseFloat(ev0);
                if (!std.ascii.eqlIgnoreCase(ev0, "none")) {
                    if (endsWithIgnoreCase(ev0, "rad")) h = h * 180.0 / std.math.pi;
                    else if (endsWithIgnoreCase(ev0, "grad")) h = h * 0.9;
                    else if (endsWithIgnoreCase(ev0, "turn")) h = h * 360.0;
                }
                h = if (std.math.isFinite(h)) @mod(@mod(h, 360.0) + 360.0, 360.0) else 0.0;
                const satRaw = if (std.ascii.eqlIgnoreCase(ev1, "none")) 0.0 else jsParseFloat(ev1) / 100.0;
                const litRaw = if (std.ascii.eqlIgnoreCase(ev2, "none")) 0.0 else jsParseFloat(ev2) / 100.0;
                const sat = if (std.math.isNan(satRaw)) 0.0 else @max(0.0, @min(1.0, satRaw));
                const lit = if (std.math.isNan(litRaw)) 0.0 else @max(0.0, @min(1.0, litRaw));
                let a: f64 = 1.0;
                if (evA.len > 0) {
                    a = if (std.ascii.eqlIgnoreCase(evA, "none")) 0.0 else parseEvalColorAlpha(evA);
                }
                if (std.math.isFinite(h) && !std.math.isNan(sat) && !std.math.isNan(lit) && !std.math.isNan(a)) {
                    const c = (1.0 - @abs(2.0 * lit - 1.0)) * sat;
                    const x = c * (1.0 - @abs(@mod(h / 60.0, 2.0) - 1.0));
                    const m = lit - c / 2.0;
                    let r1: f64 = 0.0;
                    let g1: f64 = 0.0;
                    let b1: f64 = 0.0;
                    if (h < 60.0) { r1 = c; g1 = x; }
                    else if (h < 120.0) { r1 = x; g1 = c; }
                    else if (h < 180.0) { g1 = c; b1 = x; }
                    else if (h < 240.0) { g1 = x; b1 = c; }
                    else if (h < 300.0) { r1 = x; b1 = c; }
                    else { r1 = c; b1 = x; }
                    const rr = (@round((r1 + m) * 1.0e10) / 1.0e10) * 255.0;
                    const gg = (@round((g1 + m) * 1.0e10) / 1.0e10) * 255.0;
                    const bb = (@round((b1 + m) * 1.0e10) / 1.0e10) * 255.0;
                    return fmtRgbOut(alloc, rr, gg, bb, a);
                }
            }
        }

        // hwb()
        if (std.mem.eql(u8, fb.fn_name, "hwb") && !containsWordIgnoreCase(body, "from")) {
            const slash = splitTopSlash(alloc, body);
            const chParts = splitColorCh(alloc, slash[0]);
            if (chParts.len == 3 && slash.len <= 2) {
                const ev0 = evalColorExpr(alloc, chParts[0]);
                const ev1 = evalColorExpr(alloc, chParts[1]);
                const ev2 = evalColorExpr(alloc, chParts[2]);
                const evA = if (slash.len == 2) evalColorExpr(alloc, slash[1]) else "";
                if (!hasTopLevelComma(body) &&
                    (std.ascii.eqlIgnoreCase(ev0, "none") ||
                    std.ascii.eqlIgnoreCase(ev1, "none") ||
                    std.ascii.eqlIgnoreCase(ev2, "none") ||
                    (evA.len > 0 && std.ascii.eqlIgnoreCase(evA, "none"))))
                {
                    const hStr = normHueDeg(alloc, ev0);
                    const wRaw = fmtWb(alloc, ev1);
                    const wStr = if (!std.mem.eql(u8, wRaw, "none") && !startsWithIgnoreCase(wRaw, "calc("))
                        (std.fmt.allocPrint(alloc, "{s}%", .{wRaw}) catch wRaw)
                    else
                        wRaw;
                    const bRaw = fmtWb(alloc, ev2);
                    const bStr = if (!std.mem.eql(u8, bRaw, "none") && !startsWithIgnoreCase(bRaw, "calc("))
                        (std.fmt.allocPrint(alloc, "{s}%", .{bRaw}) catch bRaw)
                    else
                        bRaw;
                    const aOut = if (evA.len > 0) normAlphaOut(alloc, slash[1]) else "";
                    return std.fmt.allocPrint(alloc, "hwb({s} {s} {s}{s})", .{ hStr, wStr, bStr, aOut }) catch val;
                }
                if (startsWithIgnoreCase(ev0, "calc(") ||
                    startsWithIgnoreCase(ev1, "calc(") ||
                    startsWithIgnoreCase(ev2, "calc(") ||
                    startsWithIgnoreCase(evA, "calc("))
                {
                    const aOut = if (evA.len > 0) normAlphaOut(alloc, slash[1]) else "";
                    return std.fmt.allocPrint(alloc, "hwb({s} {s} {s}{s})", .{
                        normHueDeg(alloc, ev0), fmtWb(alloc, ev1), fmtWb(alloc, ev2), aOut,
                    }) catch val;
                }
                let h = if (std.ascii.eqlIgnoreCase(ev0, "none")) 0.0 else jsParseFloat(ev0);
                if (!std.ascii.eqlIgnoreCase(ev0, "none")) {
                    if (endsWithIgnoreCase(ev0, "rad")) h = h * 180.0 / std.math.pi;
                    else if (endsWithIgnoreCase(ev0, "grad")) h = h * 0.9;
                    else if (endsWithIgnoreCase(ev0, "turn")) h = h * 360.0;
                }
                h = if (std.math.isFinite(h)) @mod(@mod(h, 360.0) + 360.0, 360.0) else 0.0;
                const wRaw = if (std.ascii.eqlIgnoreCase(ev1, "none")) 0.0 else jsParseFloat(ev1) / 100.0;
                const bkRaw = if (std.ascii.eqlIgnoreCase(ev2, "none")) 0.0 else jsParseFloat(ev2) / 100.0;
                const w = if (std.math.isNan(wRaw)) 0.0 else @max(0.0, wRaw);
                const bk = if (std.math.isNan(bkRaw)) 0.0 else @max(0.0, bkRaw);
                let a: f64 = 1.0;
                if (evA.len > 0) {
                    a = if (std.ascii.eqlIgnoreCase(evA, "none")) 0.0 else parseEvalColorAlpha(evA);
                }
                if (std.math.isFinite(h) && !std.math.isNan(w) && !std.math.isNan(bk) && !std.math.isNan(a)) {
                    if (w + bk >= 1.0) {
                        const inf_w = !std.math.isFinite(w);
                        const inf_b = !std.math.isFinite(bk);
                        let g: f64 = 0.0;
                        if (inf_w && inf_b) g = 127.5;
                        else if (inf_w) g = 255.0;
                        else if (inf_b) g = 0.0;
                        else g = (@round((w / (w + bk)) * 1.0e10) / 1.0e10) * 255.0;
                        return fmtRgbOut(alloc, g, g, g, a);
                    }
                    const x = 1.0 - @abs(@mod(h / 60.0, 2.0) - 1.0);
                    let r1: f64 = 0.0;
                    let g1: f64 = 0.0;
                    let b1: f64 = 0.0;
                    if (h < 60.0) { r1 = 1.0; g1 = x; }
                    else if (h < 120.0) { r1 = x; g1 = 1.0; }
                    else if (h < 180.0) { g1 = 1.0; b1 = x; }
                    else if (h < 240.0) { g1 = x; b1 = 1.0; }
                    else if (h < 300.0) { r1 = x; b1 = 1.0; }
                    else { r1 = 1.0; b1 = x; }
                    const f = 1.0 - w - bk;
                    const rr = (@round((r1 * f + w) * 1.0e10) / 1.0e10) * 255.0;
                    const gg = (@round((g1 * f + w) * 1.0e10) / 1.0e10) * 255.0;
                    const bb = (@round((b1 * f + w) * 1.0e10) / 1.0e10) * 255.0;
                    return fmtRgbOut(alloc, rr, gg, bb, a);
                }
            }
        }

        // lab() / lch() / oklab() / oklch()
        if ((std.mem.eql(u8, fb.fn_name, "lab") ||
            std.mem.eql(u8, fb.fn_name, "lch") ||
            std.mem.eql(u8, fb.fn_name, "oklab") ||
            std.mem.eql(u8, fb.fn_name, "oklch")) &&
            !containsWordIgnoreCase(body, "from"))
        {
            const isOk = std.mem.eql(u8, fb.fn_name, "oklab") || std.mem.eql(u8, fb.fn_name, "oklch");
            const isLch = std.mem.eql(u8, fb.fn_name, "lch") || std.mem.eql(u8, fb.fn_name, "oklch");
            const slash = splitTopSlash(alloc, body);
            const chParts = splitColorCh(alloc, slash[0]);
            if (chParts.len == 3 && slash.len <= 2) {
                let c0: []const u8 = "";
                if (scL := evalSpecCalc(alloc, chParts[0])) {
                    c0 = scL;
                } else {
                    c0 = parseLabL(alloc, chParts[0], isOk);
                }
                const c1 = parseLabABOrC(alloc, chParts[1], isOk, isLch);
                const c2 = if (isLch) parseLabH(alloc, chParts[2]) else parseLabABOrC(alloc, chParts[2], isOk, false);
                let aStr: []const u8 = "";
                if (slash.len == 2) {
                    const at = evalColorExpr(alloc, slash[1]);
                    if (std.mem.eql(u8, at, "none")) {
                        aStr = " / none";
                    } else if (startsWithIgnoreCase(at, "calc(")) {
                        aStr = std.fmt.allocPrint(alloc, " / {s}", .{canonCalcColor(alloc, at)}) catch "";
                    } else {
                        const raw_av = parseAlphaComp(at);
                        const av = @max(0.0, @min(1.0, raw_av));
                        if (std.math.isFinite(av) && av < 1.0) {
                            aStr = std.fmt.allocPrint(alloc, " / {s}", .{fmtFixed(alloc, av, 6)}) catch "";
                        }
                    }
                }
                return std.fmt.allocPrint(alloc, "{s}({s} {s} {s}{s})", .{ fb.fn_name, c0, c1, c2, aStr }) catch val;
            }
        }

        // color()
        if (std.mem.eql(u8, fb.fn_name, "color") && !containsWordIgnoreCase(body, "from")) {
            const slash = splitTopSlash(alloc, body);
            const toks = splitColorCh(alloc, slash[0]);
            if (toks.len == 4 && slash.len <= 2) {
                let sp = toLowerAlloc(alloc, toks[0]);
                if (std.mem.eql(u8, sp, "xyz")) sp = "xyz-d65";
                let aStr: []const u8 = "";
                if (slash.len == 2) {
                    const at = evalColorExpr(alloc, slash[1]);
                    if (std.mem.eql(u8, at, "none")) {
                        aStr = " / none";
                    } else if (startsWithIgnoreCase(at, "calc(")) {
                        aStr = std.fmt.allocPrint(alloc, " / {s}", .{canonCalcColor(alloc, at)}) catch "";
                    } else {
                        const raw_av = parseAlphaComp(at);
                        const av = @max(0.0, @min(1.0, raw_av));
                        if (std.math.isFinite(av) && av < 1.0) {
                            aStr = std.fmt.allocPrint(alloc, " / {s}", .{fmtFixed(alloc, av, 6)}) catch "";
                        }
                    }
                }
                return std.fmt.allocPrint(alloc, "color({s} {s} {s} {s}{s})", .{
                    sp, fmtColorFnComp(alloc, toks[1]), fmtColorFnComp(alloc, toks[2]), fmtColorFnComp(alloc, toks[3]), aStr,
                }) catch val;
            }
        }

        // color-mix()
        if (std.mem.eql(u8, fb.fn_name, "color-mix")) {
            const inner = body;
            let parts = ManagedVec<[]const u8>.init(alloc);
            let start: usize = 0;
            let d: i32 = 0;
            let idx: usize = 0;
            while (idx < inner.len) : (idx += 1) {
                const ch = inner[idx];
                if (ch == '(') d += 1;
                else if (ch == ')' && d > 0) d -= 1;
                if (d == 0 && ch == ',') {
                    parts.push(trimCss(inner[start..idx])) catch {};
                    start = idx + 1;
                }
            }
            const last_p = trimCss(inner[start..]);
            if (last_p.len > 0) parts.push(last_p) catch {};

            let space: ([]const u8)? = null;
            let hueMethod: []const u8 = "shorter hue";
            let start_idx: usize = 0;

            if (parts.items.len >= 2 && startsWithIgnoreCase(parts.items[0], "in") && parts.items[0].len > 2 && isCssWs(parts.items[0][2])) {
                const spStr = toLowerAlloc(alloc, trimCss(parts.items[0][3..]));
                const spTokens = splitCssTokens(alloc, spStr);
                if (spTokens.len > 0) {
                    space = spTokens[0];
                    if (spTokens.len > 1) {
                        hueMethod = joinSpace(alloc, spTokens[1..]);
                    }
                    start_idx = 1;
                }
            } else if (parts.items.len >= 1 && !(startsWithIgnoreCase(parts.items[0], "in") && parts.items[0].len > 2 && isCssWs(parts.items[0][2]))) {
                space = "oklab";
                hueMethod = "shorter hue";
                start_idx = 0;
            }

            if (sp := space) {
                const n_items = parts.items.len - start_idx;
                if (n_items == 2) {
                    const m1 = parseMixItem(alloc, parts.items[start_idx]);
                    const m2 = parseMixItem(alloc, parts.items[start_idx + 1]);
                    let p1 = m1.pct;
                    let p2 = m2.pct;
                    if (p1 == null && p2 == null) {
                        p1 = 50.0;
                        p2 = 50.0;
                    } else if (p1 == null) {
                        p1 = 100.0 - p2.?;
                    } else if (p2 == null) {
                        p2 = 100.0 - p1.?;
                    }
                    const pv1 = p1.?;
                    const pv2 = p2.?;
                    if (pv1 >= 0.0 && pv2 >= 0.0) {
                        if (mixed := mixColorsWithCC(alloc, sp, hueMethod, m1.col, pv1, m2.col, pv2, currentColorStr, depth + 1)) {
                            return mixed;
                        }
                    }
                } else if (n_items == 1 || n_items >= 3) {
                    if (mixed := mixManyColorsWithCC(alloc, sp, parts.items[start_idx..], currentColorStr, depth + 1)) {
                        return mixed;
                    }
                }
            }
        }
    }

    if (startsWithIgnoreCase(s, "contrast-color(") && s[s.len - 1] == ')') {
        if (!containsWordIgnoreCase(s, "currentcolor") && !containsIgnoreCase(s, "var(")) {
            if (cc := evalContrastColor(alloc, s, depth + 1)) {
                return cc;
            }
        }
    }

    return val;
}

// =========================================================================
// 9. resolveRelativeColor
// =========================================================================

struct RelVar {
    name: []const u8;
    val: f64?;
}

fn lookupRelVar(vars: []const RelVar, name: []const u8): RelVar? {
    for (v of vars) {
        if (std.mem.eql(u8, v.name, name)) return v;
    }
    return null;
}

fn isMissingCat(parsed: ParsedColor, targetCat: u8): bool {
    if (cats := getSpaceCats(parsed.space)) {
        let i: usize = 0;
        while (i < 3) : (i += 1) {
            if (parsed.ch[i] == null && cats[i] == targetCat) return true;
        }
    }
    return false;
}

fn substituteRelCalc(alloc: std.mem.Allocator, inner: []const u8, vars: []const RelVar, pctScale: f64): []const u8 {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < inner.len) {
        const ch = inner[i];
        // Number possibly followed by % or angle unit
        if (isDigit(ch) || (ch == '.' && i + 1 < inner.len && isDigit(inner[i + 1]))) {
            let j = i;
            while (j < inner.len && (isDigit(inner[j]) || inner[j] == '.')) : (j += 1) {}
            const numStr = inner[i..j];
            if (j < inner.len && inner[j] == '%') {
                const n = std.fmt.parseFloat(f64, numStr) catch 0.0;
                const s = std.fmt.allocPrint(alloc, "({s})", .{fmtNumPlain(alloc, (n / 100.0) * pctScale)}) catch "0";
                out.appendSlice(s) catch {};
                i = j + 1;
                continue;
            }
            const rest = inner[j..];
            let matched_unit: usize = 0;
            let mult: f64 = 1.0;
            if (startsWithIgnoreCase(rest, "deg") && (rest.len == 3 || !isIdentChar(rest[3]))) {
                matched_unit = 3;
                mult = 1.0;
            } else if (startsWithIgnoreCase(rest, "rad") && (rest.len == 3 || !isIdentChar(rest[3]))) {
                matched_unit = 3;
                mult = 180.0 / std.math.pi;
            } else if (startsWithIgnoreCase(rest, "grad") && (rest.len == 4 || !isIdentChar(rest[4]))) {
                matched_unit = 4;
                mult = 0.9;
            } else if (startsWithIgnoreCase(rest, "turn") && (rest.len == 4 || !isIdentChar(rest[4]))) {
                matched_unit = 4;
                mult = 360.0;
            }
            if (matched_unit > 0) {
                out.appendSlice(inner[i .. j + matched_unit]) catch {};
                i = j + matched_unit;
                continue;
            }
            out.appendSlice(numStr) catch {};
            i = j;
            continue;
        }
        // Identifier: variable or pi / e
        if (isAlpha(ch)) {
            let j = i;
            while (j < inner.len && isAlpha(inner[j])) : (j += 1) {}
            const left_ok = i == 0 || !isIdentChar(inner[i - 1]);
            const right_ok = j == inner.len || !isIdentChar(inner[j]);
            const word = toLowerAlloc(alloc, inner[i..j]);
            if (left_ok && right_ok) {
                if (rv := lookupRelVar(vars, word)) {
                    const v_num = rv.val ?? 0.0;
                    const s = std.fmt.allocPrint(alloc, "({s})", .{fmtNumPlain(alloc, v_num)}) catch "0";
                    out.appendSlice(s) catch {};
                    i = j;
                    continue;
                }
                if (std.mem.eql(u8, word, "pi")) {
                    out.appendSlice(fmtNumPlain(alloc, std.math.pi)) catch {};
                    i = j;
                    continue;
                }
                if (std.mem.eql(u8, word, "e")) {
                    out.appendSlice(fmtNumPlain(alloc, std.math.e)) catch {};
                    i = j;
                    continue;
                }
            }
            out.appendSlice(inner[i..j]) catch {};
            i = j;
            continue;
        }
        out.appendByte(ch) catch {};
        i += 1;
    }
    const owned = out.toOwnedSlice() catch return inner;
    return owned;
}

fn evalRelExpr(alloc: std.mem.Allocator, expr: []const u8, vars: []const RelVar, pctScale: f64, isAngle: bool): f64? {
    const e = toLowerAlloc(alloc, trimCss(expr));
    if (std.mem.eql(u8, e, "none")) return null;
    if (rv := lookupRelVar(vars, e)) return rv.val ?? 0.0;
    if (endsWithIgnoreCase(e, "%")) {
        const n = jsParseFloat(e);
        return if (std.math.isNan(n)) 0.0 else (n / 100.0) * pctScale;
    }
    if (isAngle) {
        if (endsWithIgnoreCase(e, "deg") && isStrictJsNumber(e[0 .. e.len - 3])) {
            return jsParseFloat(e[0 .. e.len - 3]);
        }
        if (endsWithIgnoreCase(e, "rad") && isStrictJsNumber(e[0 .. e.len - 3])) {
            return jsParseFloat(e[0 .. e.len - 3]) * 180.0 / std.math.pi;
        }
        if (endsWithIgnoreCase(e, "grad") && isStrictJsNumber(e[0 .. e.len - 4])) {
            return jsParseFloat(e[0 .. e.len - 4]) * 0.9;
        }
        if (endsWithIgnoreCase(e, "turn") && isStrictJsNumber(e[0 .. e.len - 4])) {
            return jsParseFloat(e[0 .. e.len - 4]) * 360.0;
        }
    }
    if (isStrictJsNumber(e)) {
        return jsParseFloat(e);
    }
    if ((startsWithIgnoreCase(e, "calc(") ||
        startsWithIgnoreCase(e, "min(") ||
        startsWithIgnoreCase(e, "max(") ||
        startsWithIgnoreCase(e, "clamp(") ||
        startsWithIgnoreCase(e, "sin(") ||
        startsWithIgnoreCase(e, "cos(") ||
        startsWithIgnoreCase(e, "tan(") ||
        startsWithIgnoreCase(e, "asin(") ||
        startsWithIgnoreCase(e, "acos(") ||
        startsWithIgnoreCase(e, "atan(") ||
        startsWithIgnoreCase(e, "atan2(") ||
        startsWithIgnoreCase(e, "pow(") ||
        startsWithIgnoreCase(e, "sqrt(") ||
        startsWithIgnoreCase(e, "abs(") ||
        startsWithIgnoreCase(e, "sign(")) && e[e.len - 1] == ')')
    {
        const inner = if (startsWithIgnoreCase(e, "calc(")) trimCss(e[5 .. e.len - 1]) else e;
        const sub = substituteRelCalc(alloc, inner, vars, pctScale);
        if (rv := evalArithPureExt(sub, isAngle)) {
            return rv;
        }
    }
    return 0.0;
}

fn fmtRelAlphaSuffix(alloc: std.mem.Allocator, aRes: f64?): []const u8 {
    if (av := aRes) {
        if (@abs(av - 1.0) > 1e-6) {
            return std.fmt.allocPrint(alloc, " / {s}", .{fmtNum(alloc, av)}) catch "";
        }
        return "";
    }
    return " / none";
}

fn resolveRelAlpha(a: std.mem.Allocator, ap: ([]const u8)?, oa: f64?, vars: []const RelVar): f64? {
    if (ap_str := ap) {
        const aVal = evalRelExpr(a, ap_str, vars, 1.0, false);
        if (av := aVal) return @max(0.0, @min(1.0, av));
        return null;
    }
    return oa;
}

fn resolveRelativeColorImpl(alloc: std.mem.Allocator, val: []const u8, currentColorStr: []const u8, depth: u32): []const u8 {
    if (depth > 16 || val.len == 0) return val;
    const trimmed = trimCss(val);
    const fb = parseColorFuncBody(trimmed) orelse return val;
    const fn_low = toLowerAlloc(alloc, fb.fn_name);
    const is_valid_fn =
        std.mem.eql(u8, fn_low, "rgb") ||
        std.mem.eql(u8, fn_low, "rgba") ||
        std.mem.eql(u8, fn_low, "hsl") ||
        std.mem.eql(u8, fn_low, "hsla") ||
        std.mem.eql(u8, fn_low, "hwb") ||
        std.mem.eql(u8, fn_low, "lab") ||
        std.mem.eql(u8, fn_low, "lch") ||
        std.mem.eql(u8, fn_low, "oklab") ||
        std.mem.eql(u8, fn_low, "oklch") ||
        std.mem.eql(u8, fn_low, "color") ||
        std.mem.eql(u8, fn_low, "alpha");
    if (!is_valid_fn) return val;
    const body_trim = trimCss(fb.body);
    if (!startsWithIgnoreCase(body_trim, "from") || body_trim.len <= 4 || !isCssWs(body_trim[4])) return val;
    const body = trimCss(body_trim[5..]);

    let mainPart = body;
    let alphaPart: ([]const u8)? = null;
    let d: i32 = 0;
    let i: usize = 0;
    while (i < body.len) : (i += 1) {
        const ch = body[i];
        if (ch == '(') d += 1;
        else if (ch == ')' && d > 0) d -= 1;
        else if (ch == '/' && d == 0) {
            mainPart = trimCss(body[0..i]);
            alphaPart = trimCss(body[i + 1 ..]);
            break;
        }
    }

    const toks = splitCssTokens(alloc, mainPart);
    const isColorFn = std.mem.eql(u8, fn_low, "color");
    const isAlphaFn = std.mem.eql(u8, fn_low, "alpha");
    if ((isColorFn && toks.len != 5) || (isAlphaFn && toks.len != 1) || (!isColorFn && !isAlphaFn && toks.len != 4)) return val;

    let originStr = trimCss(toks[0]);
    if (std.ascii.eqlIgnoreCase(originStr, "currentcolor")) {
        originStr = if (currentColorStr.len > 0) currentColorStr else "rgb(0, 0, 0)";
    }
    originStr = normalizeCssColorWithCC(alloc, originStr, currentColorStr, depth + 1);

    const parsedOrigin = parseAnyColorWithCC(alloc, originStr, currentColorStr, depth + 1) orelse return val;
    const oa_opt = parsedOrigin.ch[3];
    if (isAlphaFn) {
        const alphaVars: [1]RelVar = [RelVar{ name: "alpha", val: oa_opt }];
        const resolvedAlpha: f64? = if (alphaPart != null) resolveRelAlpha(alloc, alphaPart, oa_opt, alphaVars[0..]) else parsedOrigin.ch[3];
        const aSuffix = fmtRelAlphaSuffix(alloc, resolvedAlpha);
        const c0 = fmtNum(alloc, parsedOrigin.ch[0]);
        const c1 = fmtNum(alloc, parsedOrigin.ch[1]);
        const c2 = fmtNum(alloc, parsedOrigin.ch[2]);
        if (std.mem.eql(u8, parsedOrigin.space, "lab") ||
            std.mem.eql(u8, parsedOrigin.space, "oklab") ||
            std.mem.eql(u8, parsedOrigin.space, "lch") ||
            std.mem.eql(u8, parsedOrigin.space, "oklch")) {
            return std.fmt.allocPrint(alloc, "{s}({s} {s} {s}{s})", .{
                parsedOrigin.space, c0, c1, c2, aSuffix,
            }) catch val;
        }
        return std.fmt.allocPrint(alloc, "color({s} {s} {s} {s}{s})", .{
            parsedOrigin.space, c0, c1, c2, aSuffix,
        }) catch val;
    }

    const srgbOrigin = convertColor(parsedOrigin, "srgb") orelse return val;
    const or_v = chOrZero(srgbOrigin[0]);
    const og_v = chOrZero(srgbOrigin[1]);
    const ob_v = chOrZero(srgbOrigin[2]);

    if (std.mem.eql(u8, fn_low, "rgb") || std.mem.eql(u8, fn_low, "rgba")) {
        let or_opt: f64? = null;
        if (v := srgbOrigin[0]) or_opt = v * 255.0;
        let og_opt: f64? = null;
        if (v := srgbOrigin[1]) og_opt = v * 255.0;
        let ob_opt: f64? = null;
        if (v := srgbOrigin[2]) ob_opt = v * 255.0;
        const vars: [4]RelVar = [
            RelVar{ name: "r", val: or_opt },
            RelVar{ name: "g", val: og_opt },
            RelVar{ name: "b", val: ob_opt },
            RelVar{ name: "alpha", val: oa_opt },
        ];
        const c1 = evalRelExpr(alloc, toks[1], vars[0..], 255.0, false);
        const c2 = evalRelExpr(alloc, toks[2], vars[0..], 255.0, false);
        const c3 = evalRelExpr(alloc, toks[3], vars[0..], 255.0, false);
        let cr: []const u8 = "none";
        if (v := c1) cr = fmtNum(alloc, v / 255.0);
        let cg: []const u8 = "none";
        if (v := c2) cg = fmtNum(alloc, v / 255.0);
        let cb: []const u8 = "none";
        if (v := c3) cb = fmtNum(alloc, v / 255.0);
        return std.fmt.allocPrint(alloc, "color(srgb {s} {s} {s}{s})", .{
            cr, cg, cb, fmtRelAlphaSuffix(alloc, resolveRelAlpha(alloc, alphaPart, oa_opt, vars[0..])),
        }) catch val;
    }

    if (std.mem.eql(u8, fn_low, "hsl") || std.mem.eql(u8, fn_low, "hsla")) {
        const maxv = @max(or_v, @max(og_v, ob_v));
        const minv = @min(or_v, @min(og_v, ob_v));
        const diff = maxv - minv;
        let oh: f64 = 0.0;
        let os: f64 = 0.0;
        const ol: f64 = (maxv + minv) / 2.0;
        if (diff > 1e-9) {
            os = if (ol > 0.5) diff / (2.0 - maxv - minv) else diff / (maxv + minv);
            if (maxv == or_v) oh = ((og_v - ob_v) / diff + (if (og_v < ob_v) @as(f64, 6.0) else @as(f64, 0.0))) * 60.0;
            else if (maxv == og_v) oh = ((ob_v - or_v) / diff + 2.0) * 60.0;
            else oh = ((or_v - og_v) / diff + 4.0) * 60.0;
            if (os < 0.0) {
                oh = @mod(oh + 180.0, 360.0);
                os = -os;
            }
        }
        const oh_opt: f64? = if (std.mem.eql(u8, parsedOrigin.space, "hsl"))
            parsedOrigin.ch[0]
        else if (isMissingCat(parsedOrigin, 'H') || diff <= 1e-9)
            null
        else
            oh;
        const os_opt: f64? = if (std.mem.eql(u8, parsedOrigin.space, "hsl"))
            parsedOrigin.ch[1]
        else if (isMissingCat(parsedOrigin, 'S'))
            null
        else
            os * 100.0;
        const ol_opt: f64? = if (std.mem.eql(u8, parsedOrigin.space, "hsl"))
            parsedOrigin.ch[2]
        else if (isMissingCat(parsedOrigin, 'L'))
            null
        else
            ol * 100.0;
        const vars: [4]RelVar = [
            RelVar{ name: "h", val: oh_opt },
            RelVar{ name: "s", val: os_opt },
            RelVar{ name: "l", val: ol_opt },
            RelVar{ name: "alpha", val: oa_opt },
        ];
        const hVal = evalRelExpr(alloc, toks[1], vars[0..], 100.0, true);
        const sVal = evalRelExpr(alloc, toks[2], vars[0..], 100.0, false);
        const lVal = evalRelExpr(alloc, toks[3], vars[0..], 100.0, false);
        const aRes = resolveRelAlpha(alloc, alphaPart, oa_opt, vars[0..]);
        if (hVal == null || sVal == null || lVal == null || aRes == null) {
            let sh: []const u8 = "none";
            if (hv := hVal) sh = fmtNum(alloc, if (std.math.isFinite(hv)) @mod(@mod(hv, 360.0) + 360.0, 360.0) else 0.0);
            let ss: []const u8 = "none";
            if (sv := sVal) ss = std.fmt.allocPrint(alloc, "{s}%", .{fmtNum(alloc, @max(0.0, sv))}) catch "none";
            let sl: []const u8 = "none";
            if (lv := lVal) sl = std.fmt.allocPrint(alloc, "{s}%", .{fmtNum(alloc, lv)}) catch "none";
            return std.fmt.allocPrint(alloc, "hsl({s} {s} {s}{s})", .{
                sh, ss, sl, fmtRelAlphaSuffix(alloc, aRes),
            }) catch val;
        }
        const h = @mod(@mod(hVal.?, 360.0) + 360.0, 360.0);
        const s = @max(0.0, sVal.?) / 100.0;
        const l = lVal.? / 100.0;
        const a = s * @min(l, 1.0 - l);
        return std.fmt.allocPrint(alloc, "color(srgb {s} {s} {s}{s})", .{
            fmtNum(alloc, hslChannel(0.0, h, l, a)),
            fmtNum(alloc, hslChannel(8.0, h, l, a)),
            fmtNum(alloc, hslChannel(4.0, h, l, a)),
            fmtRelAlphaSuffix(alloc, aRes),
        }) catch val;
    }

    if (std.mem.eql(u8, fn_low, "hwb")) {
        const maxv = @max(or_v, @max(og_v, ob_v));
        const minv = @min(or_v, @min(og_v, ob_v));
        const diff = maxv - minv;
        let oh: f64 = 0.0;
        if (diff > 1e-9) {
            if (maxv == or_v) oh = ((og_v - ob_v) / diff + (if (og_v < ob_v) @as(f64, 6.0) else @as(f64, 0.0))) * 60.0;
            else if (maxv == og_v) oh = ((ob_v - or_v) / diff + 2.0) * 60.0;
            else oh = ((or_v - og_v) / diff + 4.0) * 60.0;
        }
        const ow = minv * 100.0;
        const obk = (1.0 - maxv) * 100.0;
        const oh_opt: f64? = if (std.mem.eql(u8, parsedOrigin.space, "hwb"))
            parsedOrigin.ch[0]
        else if (isMissingCat(parsedOrigin, 'H') || diff <= 1e-9 || ow + obk >= 100.0 - 1e-5)
            null
        else
            oh;
        const ow_opt: f64? = if (std.mem.eql(u8, parsedOrigin.space, "hwb"))
            parsedOrigin.ch[1]
        else if (isMissingCat(parsedOrigin, 'W'))
            null
        else
            ow;
        const ob_opt: f64? = if (std.mem.eql(u8, parsedOrigin.space, "hwb"))
            parsedOrigin.ch[2]
        else if (isMissingCat(parsedOrigin, 'B'))
            null
        else
            obk;
        const vars: [4]RelVar = [
            RelVar{ name: "h", val: oh_opt },
            RelVar{ name: "w", val: ow_opt },
            RelVar{ name: "b", val: ob_opt },
            RelVar{ name: "alpha", val: oa_opt },
        ];
        const hVal = evalRelExpr(alloc, toks[1], vars[0..], 100.0, true);
        const wVal = evalRelExpr(alloc, toks[2], vars[0..], 100.0, false);
        const bVal = evalRelExpr(alloc, toks[3], vars[0..], 100.0, false);
        const aRes = resolveRelAlpha(alloc, alphaPart, oa_opt, vars[0..]);
        if (hVal == null || wVal == null || bVal == null || aRes == null) {
            let sh: []const u8 = "none";
            if (hv := hVal) sh = fmtNum(alloc, if (std.math.isFinite(hv)) @mod(@mod(hv, 360.0) + 360.0, 360.0) else 0.0);
            let sw: []const u8 = "none";
            if (wv := wVal) sw = std.fmt.allocPrint(alloc, "{s}%", .{fmtNum(alloc, wv)}) catch "none";
            let sb: []const u8 = "none";
            if (bv := bVal) sb = std.fmt.allocPrint(alloc, "{s}%", .{fmtNum(alloc, bv)}) catch "none";
            return std.fmt.allocPrint(alloc, "hwb({s} {s} {s}{s})", .{
                sh, sw, sb, fmtRelAlphaSuffix(alloc, aRes),
            }) catch val;
        }
        const h = @mod(@mod(hVal.?, 360.0) + 360.0, 360.0);
        const w = wVal.? / 100.0;
        const bk = bVal.? / 100.0;
        let rr: f64 = 0.0;
        let gg: f64 = 0.0;
        let bb: f64 = 0.0;
        if (w + bk >= 1.0) {
            const gray = w / (w + bk);
            rr = gray;
            gg = gray;
            bb = gray;
        } else {
            const factor = 1.0 - w - bk;
            rr = hwbChannel(0.0, h) * factor + w;
            gg = hwbChannel(8.0, h) * factor + w;
            bb = hwbChannel(4.0, h) * factor + w;
        }
        return std.fmt.allocPrint(alloc, "color(srgb {s} {s} {s}{s})", .{
            fmtNum(alloc, rr),
            fmtNum(alloc, gg),
            fmtNum(alloc, bb),
            fmtRelAlphaSuffix(alloc, aRes),
        }) catch val;
    }

    if (std.mem.eql(u8, fn_low, "lab") || std.mem.eql(u8, fn_low, "lch")) {
        const labCh = convertColor(parsedOrigin, "lab") orelse return val;
        const oL = chOrZero(labCh[0]);
        const oaLab = chOrZero(labCh[1]);
        const obLab = chOrZero(labCh[2]);
        if (std.mem.eql(u8, fn_low, "lab")) {
            const vars: [4]RelVar = [
                RelVar{ name: "l", val: labCh[0] },
                RelVar{ name: "a", val: labCh[1] },
                RelVar{ name: "b", val: labCh[2] },
                RelVar{ name: "alpha", val: oa_opt },
            ];
            const cL = evalRelExpr(alloc, toks[1], vars[0..], 100.0, false);
            const ca = evalRelExpr(alloc, toks[2], vars[0..], 125.0, false);
            const cb = evalRelExpr(alloc, toks[3], vars[0..], 125.0, false);
            let sL: []const u8 = "none";
            if (v := cL) sL = fmtNum(alloc, @max(0.0, @min(100.0, v)));
            const sa = fmtNum(alloc, ca);
            const sb = fmtNum(alloc, cb);
            return std.fmt.allocPrint(alloc, "lab({s} {s} {s}{s})", .{
                sL, sa, sb, fmtRelAlphaSuffix(alloc, resolveRelAlpha(alloc, alphaPart, oa_opt, vars[0..])),
            }) catch val;
        } else {
            let lchL_opt: f64? = labCh[0];
            let oC_opt: f64? = null;
            let oH_opt: f64? = null;
            if (std.mem.eql(u8, parsedOrigin.space, "lch")) {
                lchL_opt = parsedOrigin.ch[0];
                oC_opt = parsedOrigin.ch[1];
                oH_opt = parsedOrigin.ch[2];
                if (oH_opt == null) {
                    if (fb_orig := parseColorFuncBody(originStr)) {
                        const sl_orig = splitTopSlash(alloc, fb_orig.body);
                        const tk_orig = splitCssTokens(alloc, sl_orig[0]);
                        if (tk_orig.len == 3) oH_opt = parseNumOrNone(alloc, tk_orig[2]);
                    }
                }
            } else {
                const oC = std.math.hypot(oaLab, obLab);
                const oH = if (oC < 1.5e-5) 0.0 else @mod(@mod(std.math.atan2(obLab, oaLab) * 180.0 / std.math.pi + 360.0, 360.0), 360.0);
                if (!isMissingCat(parsedOrigin, 'C')) oC_opt = if (oC < 1.5e-5) 0.0 else oC;
                if (!isMissingCat(parsedOrigin, 'H') && oC >= 1.5e-5) oH_opt = oH;
            }
            const vars: [4]RelVar = [
                RelVar{ name: "l", val: lchL_opt },
                RelVar{ name: "c", val: oC_opt },
                RelVar{ name: "h", val: oH_opt },
                RelVar{ name: "alpha", val: oa_opt },
            ];
            const cL = evalRelExpr(alloc, toks[1], vars[0..], 100.0, false);
            const cC = evalRelExpr(alloc, toks[2], vars[0..], 150.0, false);
            const cH = evalRelExpr(alloc, toks[3], vars[0..], 100.0, true);
            let sL: []const u8 = "none";
            if (v := cL) sL = fmtNum(alloc, @max(0.0, @min(100.0, v)));
            let sC: []const u8 = "none";
            if (v := cC) sC = fmtNum(alloc, @max(0.0, v));
            let sH: []const u8 = "none";
            if (v := cH) sH = fmtNum(alloc, @mod(@mod(v, 360.0) + 360.0, 360.0));
            return std.fmt.allocPrint(alloc, "lch({s} {s} {s}{s})", .{
                sL, sC, sH, fmtRelAlphaSuffix(alloc, resolveRelAlpha(alloc, alphaPart, oa_opt, vars[0..])),
            }) catch val;
        }
    }

    if (std.mem.eql(u8, fn_low, "oklab") || std.mem.eql(u8, fn_low, "oklch")) {
        const okCh = convertColor(parsedOrigin, "oklab") orelse return val;
        const oL = chOrZero(okCh[0]);
        const oaOk = chOrZero(okCh[1]);
        const obOk = chOrZero(okCh[2]);
        if (std.mem.eql(u8, fn_low, "oklab")) {
            const vars: [4]RelVar = [
                RelVar{ name: "l", val: okCh[0] },
                RelVar{ name: "a", val: okCh[1] },
                RelVar{ name: "b", val: okCh[2] },
                RelVar{ name: "alpha", val: oa_opt },
            ];
            const cL = evalRelExpr(alloc, toks[1], vars[0..], 1.0, false);
            const ca = evalRelExpr(alloc, toks[2], vars[0..], 0.4, false);
            const cb = evalRelExpr(alloc, toks[3], vars[0..], 0.4, false);
            let sL: []const u8 = "none";
            if (v := cL) sL = fmtNum(alloc, @max(0.0, @min(1.0, v)));
            const sa = fmtNum(alloc, ca);
            const sb = fmtNum(alloc, cb);
            return std.fmt.allocPrint(alloc, "oklab({s} {s} {s}{s})", .{
                sL, sa, sb, fmtRelAlphaSuffix(alloc, resolveRelAlpha(alloc, alphaPart, oa_opt, vars[0..])),
            }) catch val;
        } else {
            let okL_opt: f64? = okCh[0];
            let oC_opt: f64? = null;
            let oH_opt: f64? = null;
            if (std.mem.eql(u8, parsedOrigin.space, "oklch")) {
                okL_opt = parsedOrigin.ch[0];
                oC_opt = parsedOrigin.ch[1];
                oH_opt = parsedOrigin.ch[2];
                if (oH_opt == null) {
                    if (fb_orig := parseColorFuncBody(originStr)) {
                        const sl_orig = splitTopSlash(alloc, fb_orig.body);
                        const tk_orig = splitCssTokens(alloc, sl_orig[0]);
                        if (tk_orig.len == 3) oH_opt = parseNumOrNone(alloc, tk_orig[2]);
                    }
                }
            } else {
                const oC = std.math.hypot(oaOk, obOk);
                const oH = if (oC < 1e-6) 0.0 else @mod(@mod(std.math.atan2(obOk, oaOk) * 180.0 / std.math.pi + 360.0, 360.0), 360.0);
                if (!isMissingCat(parsedOrigin, 'C')) oC_opt = if (oC < 1e-6) 0.0 else oC;
                if (!isMissingCat(parsedOrigin, 'H') && oC >= 1e-6) oH_opt = oH;
            }
            const vars: [4]RelVar = [
                RelVar{ name: "l", val: okL_opt },
                RelVar{ name: "c", val: oC_opt },
                RelVar{ name: "h", val: oH_opt },
                RelVar{ name: "alpha", val: oa_opt },
            ];
            const cL = evalRelExpr(alloc, toks[1], vars[0..], 1.0, false);
            const cC = evalRelExpr(alloc, toks[2], vars[0..], 0.4, false);
            const cH = evalRelExpr(alloc, toks[3], vars[0..], 100.0, true);
            let sL: []const u8 = "none";
            if (v := cL) sL = fmtNum(alloc, @max(0.0, @min(1.0, v)));
            let sC: []const u8 = "none";
            if (v := cC) sC = fmtNum(alloc, @max(0.0, v));
            let sH: []const u8 = "none";
            if (v := cH) sH = fmtNum(alloc, @mod(@mod(v, 360.0) + 360.0, 360.0));
            return std.fmt.allocPrint(alloc, "oklch({s} {s} {s}{s})", .{
                sL, sC, sH, fmtRelAlphaSuffix(alloc, resolveRelAlpha(alloc, alphaPart, oa_opt, vars[0..])),
            }) catch val;
        }
    }

    if (std.mem.eql(u8, fn_low, "color")) {
        const space = toLowerAlloc(alloc, trimCss(toks[1]));
        const targetSp = if (std.mem.eql(u8, space, "xyz")) "xyz-d65" else space;
        const conv = convertColor(parsedOrigin, targetSp) orelse return val;
        const isXyz = std.mem.eql(u8, targetSp, "xyz-d65") || std.mem.eql(u8, targetSp, "xyz-d50");
        const vars: [4]RelVar = [
            RelVar{ name: if (isXyz) "x" else "r", val: conv[0] },
            RelVar{ name: if (isXyz) "y" else "g", val: conv[1] },
            RelVar{ name: if (isXyz) "z" else "b", val: conv[2] },
            RelVar{ name: "alpha", val: oa_opt },
        ];
        const c1 = evalRelExpr(alloc, toks[2], vars[0..], 1.0, false);
        const c2 = evalRelExpr(alloc, toks[3], vars[0..], 1.0, false);
        const c3 = evalRelExpr(alloc, toks[4], vars[0..], 1.0, false);
        return std.fmt.allocPrint(alloc, "color({s} {s} {s} {s}{s})", .{
            targetSp,
            fmtNum(alloc, c1),
            fmtNum(alloc, c2),
            fmtNum(alloc, c3),
            fmtRelAlphaSuffix(alloc, resolveRelAlpha(alloc, alphaPart, oa_opt, vars[0..])),
        }) catch val;
    }

    return val;
}

// =========================================================================
// 10. normalizeCssColor
// =========================================================================

fn isFastCanonicalRgb(s: []const u8): bool {
    if (startsWithIgnoreCase(s, "rgb(") && s[s.len - 1] == ')') {
        const parts = splitColorCh(std.heap.page_allocator, s[4 .. s.len - 1]);
        // Fast check without alloc: just scan digits + ", "
        let i: usize = 4;
        let seg: usize = 0;
        while (seg < 3) : (seg += 1) {
            if (i >= s.len || !isDigit(s[i])) return false;
            while (i < s.len && isDigit(s[i])) : (i += 1) {}
            if (seg < 2) {
                if (i + 2 > s.len || s[i] != ',' || s[i + 1] != ' ') return false;
                i += 2;
            }
        }
        * = parts;
        return i == s.len - 1;
    }
    return false;
}

fn isFastCanonicalRgbNoAlloc(s: []const u8): bool {
    if (std.mem.startsWith(u8, s, "rgb(") && s.len > 5 && s[s.len - 1] == ')') {
        let i: usize = 4;
        let seg: usize = 0;
        while (seg < 3) : (seg += 1) {
            if (i >= s.len || !isDigit(s[i])) return false;
            while (i < s.len && isDigit(s[i])) : (i += 1) {}
            if (seg < 2) {
                if (i + 2 > s.len || s[i] != ',' || s[i + 1] != ' ') return false;
                i += 2;
            }
        }
        return i == s.len - 1;
    }
    if (std.mem.startsWith(u8, s, "rgba(") && s.len > 6 && s[s.len - 1] == ')') {
        let i: usize = 5;
        let seg: usize = 0;
        while (seg < 3) : (seg += 1) {
            if (i >= s.len || !isDigit(s[i])) return false;
            while (i < s.len && isDigit(s[i])) : (i += 1) {}
            if (i + 2 > s.len || s[i] != ',' || s[i + 1] != ' ') return false;
            i += 2;
        }
        if (i >= s.len) return false;
        if (s[i] == '1') {
            return i + 1 == s.len - 1;
        }
        if (s[i] == '0') {
            i += 1;
            if (i == s.len - 1) return true;
            if (s[i] != '.') return false;
            i += 1;
            if (i >= s.len || !isDigit(s[i])) return false;
            while (i < s.len && isDigit(s[i])) : (i += 1) {}
            return i == s.len - 1;
        }
        return false;
    }
    return false;
}

fn stripCssComments(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        if (i + 1 < s.len && s[i] == '/' && s[i + 1] == '*') {
            if (end_idx := std.mem.indexOfPos(u8, s, i + 2, "*/")) {
                out.appendByte(' ') catch {};
                i = end_idx + 2;
                continue;
            }
        }
        out.appendByte(s[i]) catch {};
        i += 1;
    }
    const trimmed_s = trimCss(out.asSlice());
    return unsafe { alloc.dupe(u8, trimmed_s) } catch trimCss(s);
}

fn unescapeCssStr(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        if (s[i] == '\\' && i + 1 < s.len) {
            i += 1;
            if (isHexDigit(s[i])) {
                let hex_end = i;
                while (hex_end < s.len && hex_end - i < 6 && isHexDigit(s[hex_end])) : (hex_end += 1) {}
                const cp = std.fmt.parseInt(u21, s[i..hex_end], 16) catch 0xFFFD;
                i = hex_end;
                if (i < s.len && isCssWs(s[i])) i += 1;
                const valid_cp: u21 = if (cp > 0 && cp <= 0x10FFFF) cp else 0xFFFD;
                let utf8_buf: [4]u8 = [0; 4];
                const n = std.unicode.utf8Encode(valid_cp, &utf8_buf) catch 0;
                if (n > 0) out.appendSlice(utf8_buf[0..n]) catch {};
            } else {
                out.appendByte(s[i]) catch {};
                i += 1;
            }
        } else {
            out.appendByte(s[i]) catch {};
            i += 1;
        }
    }
    const owned = out.toOwnedSlice() catch return s;
    return owned;
}

fn isRgbCompToken(tok: []const u8): bool {
    if (tok.len == 0) return false;
    let end = tok.len;
    if (tok[end - 1] == '%') end -= 1;
    if (end == 0) return false;
    let has_digit = false;
    let i: usize = 0;
    while (i < end) : (i += 1) {
        if (isDigit(tok[i])) {
            has_digit = true;
        } else if (tok[i] != '.') {
            return false;
        }
    }
    return has_digit;
}

fn parseEmbeddedRgbComp(p: []const u8): i32 {
    const v = jsParseFloat(p);
    if (endsWithIgnoreCase(p, "%")) return @as(i32, @intFromFloat(@round((v / 100.0) * 255.0)));
    return @as(i32, @intFromFloat(@round(v)));
}

fn normalizeEmbeddedRgbCalls(alloc: std.mem.Allocator, res: []const u8): []const u8 {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < res.len) {
        let is_rgba = false;
        let prefix_len: usize = 0;
        if (startsWithIgnoreCase(res[i..], "rgba(")) {
            is_rgba = true;
            prefix_len = 5;
        } else if (startsWithIgnoreCase(res[i..], "rgb(")) {
            is_rgba = false;
            prefix_len = 4;
        }
        * = is_rgba;
        if (prefix_len > 0) {
            if (close_idx := std.mem.indexOfScalarPos(u8, res, i + prefix_len, ')')) {
                const inner = trimCss(res[i + prefix_len .. close_idx]);
                // Split on whitespace, ',', or '/'
                let toks: [4][]const u8 = ["", "", "", ""];
                let ntoks: usize = 0;
                let ok = true;
                let k: usize = 0;
                while (k < inner.len) {
                    while (k < inner.len && (isCssWs(inner[k]) || inner[k] == ',' || inner[k] == '/')) : (k += 1) {}
                    if (k >= inner.len) break;
                    const tstart = k;
                    while (k < inner.len && !isCssWs(inner[k]) && inner[k] != ',' && inner[k] != '/') : (k += 1) {}
                    if (ntoks >= 4) {
                        ok = false;
                        break;
                    }
                    toks[ntoks] = inner[tstart..k];
                    ntoks += 1;
                }
                if (ok && (ntoks == 3 || ntoks == 4) &&
                    isRgbCompToken(toks[0]) &&
                    isRgbCompToken(toks[1]) &&
                    isRgbCompToken(toks[2]) &&
                    (ntoks == 3 || isRgbCompToken(toks[3])))
                {
                    const r = @min(255, @max(0, parseEmbeddedRgbComp(toks[0])));
                    const g = @min(255, @max(0, parseEmbeddedRgbComp(toks[1])));
                    const b = @min(255, @max(0, parseEmbeddedRgbComp(toks[2])));
                    let a: f64 = 1.0;
                    if (ntoks == 4) {
                        const av = jsParseFloat(toks[3]);
                        a = if (endsWithIgnoreCase(toks[3], "%")) av / 100.0 else av;
                        a = @min(1.0, @max(0.0, a));
                    }
                    if (a >= 1.0) {
                        const s = std.fmt.allocPrint(alloc, "rgb({d}, {d}, {d})", .{ r, g, b }) catch "";
                        out.appendSlice(s) catch {};
                    } else {
                        const s = std.fmt.allocPrint(alloc, "rgba({d}, {d}, {d}, {s})", .{ r, g, b, fmtFixed(alloc, a, 3) }) catch "";
                        out.appendSlice(s) catch {};
                    }
                    i = close_idx + 1;
                    continue;
                }
            }
        }
        out.appendByte(res[i]) catch {};
        i += 1;
    }
    const owned = out.toOwnedSlice() catch return res;
    return owned;
}

fn normalizeSingleColorImpl(alloc: std.mem.Allocator, val: []const u8, depth: u32): []const u8 {
    return normalizeSingleColorWithCC(alloc, val, "", depth);
}

fn normalizeCssColorWithCC(alloc: std.mem.Allocator, val: []const u8, currentColorStr: []const u8, depth: u32): []const u8 {
    if (depth > 16 || val.len == 0) return val;
    if (isFastCanonicalRgbNoAlloc(val)) return val;

    let trimmed = trimCss(val);
    if (std.mem.indexOf(u8, trimmed, "/*") != null) {
        trimmed = stripCssComments(alloc, trimmed);
    }
    if (std.mem.indexOfScalar(u8, trimmed, '\\') != null) {
        trimmed = unescapeCssStr(alloc, trimmed);
    }

    let res = normalizeSingleColorWithCC(alloc, trimmed, currentColorStr, depth + 1);
    if (containsIgnoreCase(res, "rgb(") || containsIgnoreCase(res, "rgba(")) {
        res = normalizeEmbeddedRgbCalls(alloc, res);
    }
    return res;
}

fn normalizeCssColorImpl(alloc: std.mem.Allocator, val: []const u8, depth: u32): []const u8 {
    return normalizeCssColorWithCC(alloc, val, "", depth);
}

// =========================================================================
// 11. QuickJS C-FFI Entrypoints & Registration
// =========================================================================

@c fn qjs_normalize_single_color(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const arg0 = unsafe { argv[0] };
    if (arg0.tag != JS_TAG_STRING) return JS_DupValue(ctx, arg0);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, arg0, 0);
    if (ptr == null) return JS_DupValue(ctx, arg0);
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    if (s.len == 0) return JS_DupValue(ctx, arg0);

    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const out = normalizeSingleColorImpl(arena.allocator(), s, 0);
    return jsNewString(ctx, out);
}

@c fn qjs_normalize_css_color(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const arg0 = unsafe { argv[0] };
    if (arg0.tag != JS_TAG_STRING) return JS_DupValue(ctx, arg0);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, arg0, 0);
    if (ptr == null) return JS_DupValue(ctx, arg0);
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    if (s.len == 0) return JS_DupValue(ctx, arg0);

    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const out = normalizeCssColorImpl(arena.allocator(), s, 0);
    return jsNewString(ctx, out);
}

@c fn qjs_lookup_named_color_rgb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return jsNull();
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    if (res := lookupNamedColorRgb(arena.allocator(), s)) {
        return jsNewString(ctx, res);
    }
    return jsNull();
}

@c fn qjs_resolve_relative_color(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const arg0 = unsafe { argv[0] };
    if (arg0.tag != JS_TAG_STRING) return JS_DupValue(ctx, arg0);
    let len0: usize = 0;
    const ptr0 = JS_ToCStringLen2(ctx, &len0, arg0, 0);
    if (ptr0 == null) return JS_DupValue(ctx, arg0);
    defer JS_FreeCString(ctx, ptr0);
    const val = unsafe { ptr0.?[0..len0] };

    let cur: []const u8 = "rgb(0, 0, 0)";
    let ptr1: [*]const u8!? = null;
    if (argc >= 2 && unsafe { argv[1].tag == JS_TAG_STRING }) {
        let len1: usize = 0;
        ptr1 = JS_ToCStringLen2(ctx, &len1, unsafe { argv[1] }, 0);
        if (ptr1 != null) cur = unsafe { ptr1.?[0..len1] };
    }
    defer if (ptr1 != null) JS_FreeCString(ctx, ptr1);

    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const out = resolveRelativeColorImpl(arena.allocator(), val, cur, 0);
    return jsNewString(ctx, out);
}

pub fn registerCssomColorHelpers(ctx: *JSContext, global: JSValue) {
    defineMethod(ctx, global, "__capsurf_normalizeSingleColor", qjs_normalize_single_color, 1);
    defineMethod(ctx, global, "__capsurf_normalizeCssColor", qjs_normalize_css_color, 1);
    defineMethod(ctx, global, "__capsurf_lookupNamedColorRgb", qjs_lookup_named_color_rgb, 1);
    defineMethod(ctx, global, "__capsurf_resolveRelativeColor", qjs_resolve_relative_color, 2);
}
