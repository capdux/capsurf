// src/css/cascade.cp
// CapSurf 64-Bit Bit-Packed Weight CSS Cascade & ComputedStyle Engine (Milestone 1 & 5)
//
// Packed 64-bit Weight Formula:
//   weight: u64 = (important << 63) | (is_inline << 62) | (specificity_30bit << 32) | source_order_32bit
// Resolves !important, inline style, W3C Selectors Level 4 specificity, and source order
// in a single register comparison: `if (new_weight >= existing_weight)`.

import { Document, NodeData, NodeType, NodeId, NULL_NODE, StringSlice } from "../dom/dom.cp";
import { SelectorList, Matcher } from "./matcher.cp";
import { HtmlTag } from "../html/tags.cp";
import { UaStylesheet } from "./ua_stylesheet.cp";
import { UnicodeRange, CssFontFaceRule, WebfontStyleMetrics, parsePseudoContentValue, CssCounterStack, hasDynamicPseudoContent, resolvePseudoContentExpr } from "./font_face.cp";
import { parseAttrExpr, evaluateCssAttr } from "./attr_evaluator.cp";
import { BreakValue, BreakInsideValue, PageMarginRule, isValidUtf8, decodeLegacyCssToUtf8 } from "./paged_media.cp";
import { Direction, UnicodeBidi, BidiClass, decodeUtf8Next, bidiClassOf, resolveFirstStrongDirection } from "./bidi.cp";

fn cascadeFirstStrongInText(text: []const u8): Direction {
    let i: usize = 0;
    while (i < text.len) {
        const cp = decodeUtf8Next(text, &i);
        const cls = bidiClassOf(cp);
        if (cls == BidiClass.L) return Direction.Ltr;
        if (cls == BidiClass.R || cls == BidiClass.AL) return Direction.Rtl;
    }
    return Direction.Ltr;
}
import {
    CssColor,
    CssEasingFunction,
    CssUnit,
    CssLength,
    CssCalc,
    CssProperty,
    CssRule,
    CssRuleKind,
    CssStylesheetParser,
    SupportsTree,
    MediaQueryList,
    MediaEnv,
    MediaType,
    isValidCssAlignSelfOrItemsValue,
    isValidCssContentDistributionValue,
    isValidCssOverflowWrapValue
} from "cap:css";

pub enum OverflowWrapMode {
    Normal,
    BreakWord,
    Anywhere;

    static fn parse(raw: []const u8): OverflowWrapMode? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "normal")) return OverflowWrapMode.Normal;
        if (std.ascii.eqlIgnoreCase(s, "break-word")) return OverflowWrapMode.BreakWord;
        if (std.ascii.eqlIgnoreCase(s, "anywhere")) return OverflowWrapMode.Anywhere;
        return null;
    }

    fn asStr(): []const u8 {
        if (_ == OverflowWrapMode.BreakWord) return "break-word";
        if (_ == OverflowWrapMode.Anywhere) return "anywhere";
        return "normal";
    }
}

fn isCssWideKeyword(s: []const u8): bool {
    return std.ascii.eqlIgnoreCase(s, "inherit") ||
        std.ascii.eqlIgnoreCase(s, "initial") ||
        std.ascii.eqlIgnoreCase(s, "unset") ||
        std.ascii.eqlIgnoreCase(s, "revert") ||
        std.ascii.eqlIgnoreCase(s, "revert-layer") ||
        std.ascii.eqlIgnoreCase(s, "revert-rule");
}

fn isCssRevertKeyword(s: []const u8): bool {
    return std.ascii.eqlIgnoreCase(s, "revert") ||
        std.ascii.eqlIgnoreCase(s, "revert-layer") ||
        std.ascii.eqlIgnoreCase(s, "revert-rule");
}

fn isSubgridTrackListStart(trimmed: []const u8): bool {
    if (trimmed.len < 7) return false;
    if (!std.ascii.startsWithIgnoreCase(trimmed, "subgrid")) return false;
    if (trimmed.len == 7) return true;
    const c = trimmed[7];
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\x0c' || c == '[';
}

fn isValidSubgridTrackList(trimmed: []const u8): bool {
    if (!isSubgridTrackListStart(trimmed)) return false;
    let i: usize = 7;
    while (i < trimmed.len) {
        const c = trimmed[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\x0c') {
            i += 1;
            continue;
        }
        if (c == '[') {
            i += 1;
            while (i < trimmed.len && trimmed[i] != ']') : (i += 1) {}
            if (i >= trimmed.len) return false;
            i += 1;
            continue;
        }
        if (i + 7 <= trimmed.len && std.ascii.startsWithIgnoreCase(trimmed[i..], "repeat(")) {
            i += 7;
            let depth: i32 = 1;
            while (i < trimmed.len && depth > 0) : (i += 1) {
                if (trimmed[i] == '(') {
                    depth += 1;
                } else if (trimmed[i] == ')') {
                    depth -= 1;
                }
            }
            if (depth != 0) return false;
            continue;
        }
        return false;
    }
    return true;
}

fn hasCssMathOrEnvFunc(s: []const u8): bool {
    if (s.len < 4) return false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '(') {
            let start = i;
            while (start > 0 && (std.ascii.isAlphanumeric(s[start - 1]) || s[start - 1] == '-')) : (start -= 1) {}
            const fn_name = s[start..i];
            if (std.ascii.eqlIgnoreCase(fn_name, "calc") ||
                std.ascii.eqlIgnoreCase(fn_name, "min") ||
                std.ascii.eqlIgnoreCase(fn_name, "max") ||
                std.ascii.eqlIgnoreCase(fn_name, "clamp") ||
                std.ascii.eqlIgnoreCase(fn_name, "sign") ||
                std.ascii.eqlIgnoreCase(fn_name, "round") ||
                std.ascii.eqlIgnoreCase(fn_name, "mod") ||
                std.ascii.eqlIgnoreCase(fn_name, "rem") ||
                std.ascii.eqlIgnoreCase(fn_name, "abs") ||
                std.ascii.eqlIgnoreCase(fn_name, "env") ||
                std.ascii.eqlIgnoreCase(fn_name, "attr") ||
                std.ascii.eqlIgnoreCase(fn_name, "var"))
            {
                return true;
            }
        }
    }
    return false;
}

fn normalizeSpaceLower(raw: []const u8, out_buf: []u8): []const u8 {
    let out_len: usize = 0;
    let it = std.mem.tokenizeAny(u8, raw, " \t\r\n");
    while (tok := it.next()) {
        if (out_len > 0) {
            if (out_len >= out_buf.len) return "";
            out_buf[out_len] = ' ';
            out_len += 1;
        }
        for (ch of tok) {
            if (out_len >= out_buf.len) return "";
            out_buf[out_len] = std.ascii.toLower(ch);
            out_len += 1;
        }
    }
    return out_buf[0..out_len];
}

fn isValidJustifyItemsOrSelfTokenSet(norm: []const u8, is_self: bool): bool {
    let toks: [4][]const u8 = ["", "", "", ""];
    let n: usize = 0;
    let it = std.mem.tokenizeScalar(u8, norm, ' ');
    while (tok := it.next()) {
        if (n >= 4) return false;
        toks[n] = tok;
        n += 1;
    }
    if (n == 0) return false;
    const t0 = toks[0];
    if (n == 1) {
        if (std.mem.eql(u8, t0, "normal") || std.mem.eql(u8, t0, "stretch") || std.mem.eql(u8, t0, "baseline")) return true;
        if (is_self && std.mem.eql(u8, t0, "auto")) return true;
        if (!is_self && std.mem.eql(u8, t0, "legacy")) return true;
        return std.mem.eql(u8, t0, "center") || std.mem.eql(u8, t0, "start") || std.mem.eql(u8, t0, "end") ||
            std.mem.eql(u8, t0, "flex-start") || std.mem.eql(u8, t0, "flex-end") ||
            std.mem.eql(u8, t0, "self-start") || std.mem.eql(u8, t0, "self-end") ||
            std.mem.eql(u8, t0, "left") || std.mem.eql(u8, t0, "right");
    }
    if (n == 2) {
        const t1 = toks[1];
        if ((std.mem.eql(u8, t0, "first") || std.mem.eql(u8, t0, "last")) && std.mem.eql(u8, t1, "baseline")) return true;
        if (!is_self) {
            const t0_lrc = std.mem.eql(u8, t0, "left") || std.mem.eql(u8, t0, "right") || std.mem.eql(u8, t0, "center");
            const t1_lrc = std.mem.eql(u8, t1, "left") || std.mem.eql(u8, t1, "right") || std.mem.eql(u8, t1, "center");
            if ((std.mem.eql(u8, t0, "legacy") && t1_lrc) || (t0_lrc && std.mem.eql(u8, t1, "legacy"))) return true;
        }
        if (std.mem.eql(u8, t0, "safe") || std.mem.eql(u8, t0, "unsafe")) {
            return std.mem.eql(u8, t1, "center") || std.mem.eql(u8, t1, "start") || std.mem.eql(u8, t1, "end") ||
                std.mem.eql(u8, t1, "flex-start") || std.mem.eql(u8, t1, "flex-end") ||
                std.mem.eql(u8, t1, "self-start") || std.mem.eql(u8, t1, "self-end") ||
                std.mem.eql(u8, t1, "left") || std.mem.eql(u8, t1, "right");
        }
    }
    return false;
}

fn canonicalizeAlignValue(raw: []const u8, is_justify_items: bool, out_buf: []u8): []const u8 {
    let tmp: [48]u8 = undefined;
    const norm = normalizeSpaceLower(raw, &tmp);
    if (norm.len == 0) return "";
    if (std.mem.eql(u8, norm, "first baseline")) {
        const b = "baseline";
        @memcpy(out_buf[0..b.len], b);
        return out_buf[0..b.len];
    }
    if (is_justify_items) {
        if (std.mem.eql(u8, norm, "left legacy")) {
            const s = "legacy left";
            @memcpy(out_buf[0..s.len], s);
            return out_buf[0..s.len];
        }
        if (std.mem.eql(u8, norm, "right legacy")) {
            const s = "legacy right";
            @memcpy(out_buf[0..s.len], s);
            return out_buf[0..s.len];
        }
        if (std.mem.eql(u8, norm, "center legacy")) {
            const s = "legacy center";
            @memcpy(out_buf[0..s.len], s);
            return out_buf[0..s.len];
        }
    }
    @memcpy(out_buf[0..norm.len], norm);
    return out_buf[0..norm.len];
}

fn copyAlignBuf(dst: []u8, dst_len: *u8, src: []const u8) {
    const n = @min(src.len, dst.len);
    if (n > 0) @memcpy(dst[0..n], src[0..n]);
    dst_len.* = @as(u8, @intCast(n));
}

fn cssFonts4Weight(inh: f32, is_bolder: bool): f32 {
    if (is_bolder) {
        if (inh < 350.0) return 400.0;
        if (inh < 550.0) return 700.0;
        if (inh < 900.0) return 900.0;
        return inh;
    } else {
        if (inh >= 750.0) return 700.0;
        if (inh >= 550.0) return 400.0;
        if (inh >= 100.0) return 100.0;
        return inh;
    }
}

fn isValidObliqueAngleToken(tok: []const u8): bool {
    let unit_len: usize = 0;
    let mult: f64 = 1.0;
    if (std.ascii.endsWithIgnoreCase(tok, "turn")) {
        unit_len = 4;
        mult = 360.0;
    } else if (std.ascii.endsWithIgnoreCase(tok, "grad")) {
        unit_len = 4;
        mult = 0.9;
    } else if (std.ascii.endsWithIgnoreCase(tok, "deg")) {
        unit_len = 3;
        mult = 1.0;
    } else if (std.ascii.endsWithIgnoreCase(tok, "rad")) {
        unit_len = 3;
        mult = 180.0 / std.math.pi;
    } else {
        return false;
    }
    if (tok.len <= unit_len) return false;
    const val = std.fmt.parseFloat(f64, tok[0 .. tok.len - unit_len]) catch return false;
    const deg = val * mult;
    return deg >= -90.0 && deg <= 90.0;
}

fn parseFontSizeKeywordPx(s: []const u8, parent_fs: f32): f32? {
    if (std.ascii.eqlIgnoreCase(s, "0")) return 0.0;
    if (std.ascii.eqlIgnoreCase(s, "xx-small")) return 9.0;
    if (std.ascii.eqlIgnoreCase(s, "x-small")) return 10.0;
    if (std.ascii.eqlIgnoreCase(s, "small")) return 13.0;
    if (std.ascii.eqlIgnoreCase(s, "medium")) return 16.0;
    if (std.ascii.eqlIgnoreCase(s, "large")) return 18.0;
    if (std.ascii.eqlIgnoreCase(s, "x-large")) return 24.0;
    if (std.ascii.eqlIgnoreCase(s, "xx-large")) return 32.0;
    if (std.ascii.eqlIgnoreCase(s, "xxx-large")) return 48.0;
    if (std.ascii.eqlIgnoreCase(s, "larger")) {
        const r = @round(@as(f64, parent_fs) * 1.2 * 100.0) / 100.0;
        return @floatCast(r);
    }
    if (std.ascii.eqlIgnoreCase(s, "smaller")) {
        const r = @round((@as(f64, parent_fs) / 1.2) * 100.0) / 100.0;
        return @floatCast(r);
    }
    return null;
}

fn parseTextTransform(raw: []const u8, out_case: *u8, out_fw: *bool, out_fsk: *bool): bool {
    let it = std.mem.tokenizeAny(u8, raw, " \t\r\n");
    let count: usize = 0;
    let c: u8 = 0;
    let fw = false;
    let fsk = false;
    while (tok := it.next()) {
        count += 1;
        if (count == 1 && (std.ascii.eqlIgnoreCase(tok, "none") || std.ascii.eqlIgnoreCase(tok, "math-auto"))) {
            if (it.next() != null) return false;
            out_case.* = if (std.ascii.eqlIgnoreCase(tok, "math-auto")) 4 else 0;
            out_fw.* = false;
            out_fsk.* = false;
            return true;
        }
        if (count > 3) return false;
        if (std.ascii.eqlIgnoreCase(tok, "capitalize")) {
            if (c != 0) return false;
            c = 1;
        } else if (std.ascii.eqlIgnoreCase(tok, "uppercase")) {
            if (c != 0) return false;
            c = 2;
        } else if (std.ascii.eqlIgnoreCase(tok, "lowercase")) {
            if (c != 0) return false;
            c = 3;
        } else if (std.ascii.eqlIgnoreCase(tok, "full-width")) {
            if (fw) return false;
            fw = true;
        } else if (std.ascii.eqlIgnoreCase(tok, "full-size-kana")) {
            if (fsk) return false;
            fsk = true;
        } else {
            return false;
        }
    }
    if (count == 0) return false;
    out_case.* = c;
    out_fw.* = fw;
    out_fsk.* = fsk;
    return true;
}

pub enum DisplayKeyword {
    None,
    Contents,
}

pub enum ListStylePosition {
    Outside,
    Inside,

    static fn parse(raw: []const u8): ListStylePosition? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "outside")) return ListStylePosition.Outside;
        if (std.ascii.eqlIgnoreCase(s, "inside")) return ListStylePosition.Inside;
        return null;
    }
}

pub enum BackgroundClip {
    BorderBox,
    PaddingBox,
    ContentBox,
    Text,

    static fn parse(raw: []const u8): BackgroundClip? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "border-box")) return BackgroundClip.BorderBox;
        if (std.ascii.eqlIgnoreCase(s, "padding-box")) return BackgroundClip.PaddingBox;
        if (std.ascii.eqlIgnoreCase(s, "content-box")) return BackgroundClip.ContentBox;
        if (std.ascii.eqlIgnoreCase(s, "text")) return BackgroundClip.Text;
        return null;
    }
}

pub enum ListStyleType {
    Disc,
    Circle,
    Square,
    Decimal,
    DecimalLeadingZero,
    UpperRoman,
    LowerRoman,
    LowerAlpha,
    UpperAlpha,
    LowerGreek,
    Armenian,
    Georgian,
    DisclosureOpen,
    DisclosureClosed,
    None,

    static fn parse(raw: []const u8): ListStyleType? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "none")) return ListStyleType.None;
        if (std.ascii.eqlIgnoreCase(s, "disc")) return ListStyleType.Disc;
        if (std.ascii.eqlIgnoreCase(s, "circle")) return ListStyleType.Circle;
        if (std.ascii.eqlIgnoreCase(s, "square")) return ListStyleType.Square;
        if (std.ascii.eqlIgnoreCase(s, "decimal")) return ListStyleType.Decimal;
        if (std.ascii.eqlIgnoreCase(s, "decimal-leading-zero")) return ListStyleType.DecimalLeadingZero;
        if (std.ascii.eqlIgnoreCase(s, "upper-roman")) return ListStyleType.UpperRoman;
        if (std.ascii.eqlIgnoreCase(s, "lower-roman")) return ListStyleType.LowerRoman;
        if (std.ascii.eqlIgnoreCase(s, "lower-alpha") || std.ascii.eqlIgnoreCase(s, "lower-latin")) return ListStyleType.LowerAlpha;
        if (std.ascii.eqlIgnoreCase(s, "upper-alpha") || std.ascii.eqlIgnoreCase(s, "upper-latin")) return ListStyleType.UpperAlpha;
        if (std.ascii.eqlIgnoreCase(s, "lower-greek")) return ListStyleType.LowerGreek;
        if (std.ascii.eqlIgnoreCase(s, "armenian")) return ListStyleType.Armenian;
        if (std.ascii.eqlIgnoreCase(s, "georgian")) return ListStyleType.Georgian;
        if (std.ascii.eqlIgnoreCase(s, "disclosure-open")) return ListStyleType.DisclosureOpen;
        if (std.ascii.eqlIgnoreCase(s, "disclosure-closed")) return ListStyleType.DisclosureClosed;
        return null;
    }
}

fn appendRomanStr(out_buf: []u8, pos_in: usize, n_in: i32, upper: bool): usize {
    let pos = pos_in;
    const vals: [13]i32 = [1000, 900, 500, 400, 100, 90, 50, 40, 10, 9, 5, 4, 1];
    const upper_syms: [13][]const u8 = ["M", "CM", "D", "CD", "C", "XC", "L", "XL", "X", "IX", "V", "IV", "I"];
    const lower_syms: [13][]const u8 = ["m", "cm", "d", "cd", "c", "xc", "l", "xl", "x", "ix", "v", "iv", "i"];
    let rem = n_in;
    let ri: usize = 0;
    while (ri < 13) : (ri += 1) {
        while (rem >= vals[ri]) {
            const sym = if (upper) upper_syms[ri] else lower_syms[ri];
            if (pos + sym.len < out_buf.len) {
                std.mem.copyForwards(u8, out_buf[pos .. pos + sym.len], sym);
                pos += sym.len;
            }
            rem -= vals[ri];
        }
    }
    return pos;
}

fn appendAlphabeticStr(out_buf: []u8, pos_in: usize, n_in: i32, upper: bool): usize {
    let pos = pos_in;
    let tmp: [16]u8 = undefined;
    let tlen: usize = 0;
    let n = n_in;
    while (n > 0 && tlen < 16) {
        n -= 1;
        const rem: u8 = @intCast(@mod(n, 26));
        const base_ch: u8 = if (upper) 'A' else 'a';
        tmp[tlen] = base_ch + rem;
        tlen += 1;
        n = @divTrunc(n, 26);
    }
    let ti: usize = tlen;
    while (ti > 0) {
        ti -= 1;
        if (pos < out_buf.len) {
            out_buf[pos] = tmp[ti];
            pos += 1;
        }
    }
    return pos;
}

fn appendGreekStr(out_buf: []u8, pos_in: usize, n_in: i32): usize {
    const greek_letters: [24][]const u8 = [
        "\xCE\xB1", "\xCE\xB2", "\xCE\xB3", "\xCE\xB4", "\xCE\xB5", "\xCE\xB6",
        "\xCE\xB7", "\xCE\xB8", "\xCE\xB9", "\xCE\xBA", "\xCE\xBB", "\xCE\xBC",
        "\xCE\xBD", "\xCE\xBE", "\xCE\xBF", "\xCF\x80", "\xCF\x81", "\xCF\x83",
        "\xCF\x84", "\xCF\x85", "\xCF\x86", "\xCF\x87", "\xCF\x88", "\xCF\x89",
    ];
    let pos = pos_in;
    let tmp: [16]usize = [0; 16];
    let tlen: usize = 0;
    let n = n_in;
    while (n > 0 && tlen < 16) {
        n -= 1;
        tmp[tlen] = @intCast(@mod(n, 24));
        tlen += 1;
        n = @divTrunc(n, 24);
    }
    let ti: usize = tlen;
    while (ti > 0) {
        ti -= 1;
        const sym = greek_letters[tmp[ti]];
        if (pos + sym.len <= out_buf.len) {
            std.mem.copyForwards(u8, out_buf[pos .. pos + sym.len], sym);
            pos += sym.len;
        }
    }
    return pos;
}

fn appendGeorgianStr(out_buf: []u8, pos_in: usize, n_in: i32): usize {
    if (n_in < 1 || n_in > 19999) {
        const s = std.fmt.bufPrint(out_buf[pos_in..], "{d}", .{n_in}) catch return pos_in;
        return pos_in + s.len;
    }
    const g_vals: [37]i32 = [
        10000, 9000, 8000, 7000, 6000, 5000, 4000, 3000, 2000, 1000,
        900, 800, 700, 600, 500, 400, 300, 200, 100,
        90, 80, 70, 60, 50, 40, 30, 20, 10,
        9, 8, 7, 6, 5, 4, 3, 2, 1,
    ];
    const g_cps: [37]u32 = [
        0x10F5, 0x10F0, 0x10EF, 0x10F4, 0x10EE, 0x10ED, 0x10EC, 0x10EB, 0x10EA, 0x10E9,
        0x10E8, 0x10E7, 0x10E6, 0x10E5, 0x10E4, 0x10F3, 0x10E2, 0x10E1, 0x10E0,
        0x10DF, 0x10DE, 0x10DD, 0x10F2, 0x10DC, 0x10DB, 0x10DA, 0x10D9, 0x10D8,
        0x10D7, 0x10F1, 0x10D6, 0x10D5, 0x10D4, 0x10D3, 0x10D2, 0x10D1, 0x10D0,
    ];
    let pos = pos_in;
    let rem = n_in;
    let gi: usize = 0;
    while (gi < 37 && rem > 0) : (gi += 1) {
        while (rem >= g_vals[gi]) {
            const cp = g_cps[gi];
            if (pos + 3 <= out_buf.len) {
                out_buf[pos] = @intCast(0xE0 | (cp >> 12));
                out_buf[pos + 1] = @intCast(0x80 | ((cp >> 6) & 0x3F));
                out_buf[pos + 2] = @intCast(0x80 | (cp & 0x3F));
                pos += 3;
            }
            rem -= g_vals[gi];
        }
    }
    return pos;
}

fn appendArmenianStr(out_buf: []u8, pos_in: usize, n_in: i32): usize {
    if (n_in < 1 || n_in > 9999) {
        const s = std.fmt.bufPrint(out_buf[pos_in..], "{d}", .{n_in}) catch return pos_in;
        return pos_in + s.len;
    }
    const a_vals: [36]i32 = [
        9000, 8000, 7000, 6000, 5000, 4000, 3000, 2000, 1000,
        900, 800, 700, 600, 500, 400, 300, 200, 100,
        90, 80, 70, 60, 50, 40, 30, 20, 10,
        9, 8, 7, 6, 5, 4, 3, 2, 1,
    ];
    const a_cps: [36]u32 = [
        0x0554, 0x0553, 0x0552, 0x0551, 0x0550, 0x054F, 0x054E, 0x054D, 0x054C,
        0x054B, 0x054A, 0x0549, 0x0548, 0x0547, 0x0546, 0x0545, 0x0544, 0x0543,
        0x0542, 0x0541, 0x0540, 0x053F, 0x053E, 0x053D, 0x053C, 0x053B, 0x053A,
        0x0539, 0x0538, 0x0537, 0x0536, 0x0535, 0x0534, 0x0533, 0x0532, 0x0531,
    ];
    let pos = pos_in;
    let rem = n_in;
    let ai: usize = 0;
    while (ai < 36 && rem > 0) : (ai += 1) {
        while (rem >= a_vals[ai]) {
            const cp = a_cps[ai];
            if (pos + 2 <= out_buf.len) {
                out_buf[pos] = @intCast(0xC0 | (cp >> 6));
                out_buf[pos + 1] = @intCast(0x80 | (cp & 0x3F));
                pos += 2;
            }
            rem -= a_vals[ai];
        }
    }
    return pos;
}

fn appendMarkerAffix(out_buf: []u8, pos_in: usize, affix: []const u8): usize {
    let pos = pos_in;
    const take = @min(affix.len, if (out_buf.len > pos) out_buf.len - pos else 0);
    if (take > 0) {
        std.mem.copyForwards(u8, out_buf[pos .. pos + take], affix[0..take]);
        pos += take;
    }
    return pos;
}

pub fn formatListMarker(doc: *const Document, styles: []const ComputedStyle, node_id: NodeId, out_buf: []u8): []const u8 {
    if (@as(usize, node_id) >= doc.nodes.items.len || @as(usize, node_id) >= styles.len) return "";
    const node = &doc.nodes.items[@as(usize, node_id)];
    const style = &styles[@as(usize, node_id)];
    if (node.parent == NULL_NODE || @as(usize, node.parent) >= doc.nodes.items.len) return "";
    let owner_id: NodeId = NULL_NODE;
    let cur_anc: NodeId = doc.resolveFlatTreeParent(node_id);
    if (cur_anc == NULL_NODE) cur_anc = node.parent;
    let anc_steps: usize = 0;
    while (cur_anc != NULL_NODE && @as(usize, cur_anc) < doc.nodes.items.len && anc_steps < 32) : (anc_steps += 1) {
        const an = &doc.nodes.items[@as(usize, cur_anc)];
        if (an.hasTag("ol") || an.hasTag("ul") || an.hasTag("menu")) {
            owner_id = cur_anc;
            break;
        }
        const next_anc = doc.resolveFlatTreeParent(cur_anc);
        cur_anc = if (next_anc != NULL_NODE) next_anc else an.parent;
    }
    const pnode = &doc.nodes.items[@as(usize, node.parent)];
    const is_ol_ul = owner_id != NULL_NODE;
    const is_implicit_li = node.hasTag("li") && style.weights[PROP_DISPLAY] == 0;
    if (!is_ol_ul && !style.display.isListItem() && !is_implicit_li) return "";
    if (style.has_marker_content_none) return "";
    if (style.has_marker_resolved_content) {
        return style.marker_resolved_content_buf[0..style.marker_resolved_content_len];
    }
    if (style.has_marker_content && style.marker_content_expr_len > 0) {
        let mc_num: i32 = 1;
        if (style.has_resolved_list_item_val) {
            mc_num = style.resolved_list_item_val;
        } else {
            let sib_mc = pnode.first_child;
            while (sib_mc != NULL_NODE && @as(usize, sib_mc) < doc.nodes.items.len) {
                const sn_mc = &doc.nodes.items[@as(usize, sib_mc)];
                const sn_mc_is_li = sn_mc.hasTag("li") || (@as(usize, sib_mc) < styles.len && styles[@as(usize, sib_mc)].display.isListItem() && !styles[@as(usize, sib_mc)].display.isNone());
                if (sn_mc_is_li) {
                    if (v_attr_mc := sn_mc.getAttribute("value")) {
                        mc_num = std.fmt.parseInt(i32, std.mem.trim(u8, v_attr_mc, " \t\r\n"), 10) catch mc_num;
                    }
                    if (sib_mc == node_id) break;
                    mc_num += 1;
                }
                sib_mc = sn_mc.next_sibling;
            }
        }
        return evalMarkerContentExpr(style.marker_content_expr_buf[0..style.marker_content_expr_len], mc_num, out_buf);
    }
    if (style.has_list_style_string) {
        return style.list_style_string_buf[0..style.list_style_string_len];
    }
    const p_lt = if (@as(usize, node.parent) < styles.len) styles[@as(usize, node.parent)].list_style_type else ListStyleType.Decimal;
    const has_explicit_lt = style.weights[PROP_LIST_STYLE_TYPE] != 0;
    const eff_lt = if (has_explicit_lt || style.list_style_type != ListStyleType.Decimal) style.list_style_type else p_lt;
    if (eff_lt == ListStyleType.None && !style.has_list_style_image) return "";
    const owner_is_ul = if (owner_id != NULL_NODE) (doc.nodes.items[@as(usize, owner_id)].hasTag("ul") || doc.nodes.items[@as(usize, owner_id)].hasTag("menu")) else false;
    if (style.has_list_style_image && eff_lt == ListStyleType.None && !has_explicit_lt && owner_is_ul) {
        return "\xE2\x80\xA2";
    }
    if ((owner_is_ul || owner_id == NULL_NODE) && !has_explicit_lt && p_lt == ListStyleType.Decimal) {
        if (style.has_custom_counter_prefix || style.has_custom_counter_suffix) {
            let ul_pos: usize = 0;
            if (style.has_custom_counter_prefix) {
                ul_pos = appendMarkerAffix(out_buf, ul_pos, style.counter_prefix_buf[0..style.counter_prefix_len]);
            }
            ul_pos = appendMarkerAffix(out_buf, ul_pos, "\xE2\x80\xA2");
            if (style.has_custom_counter_suffix) {
                ul_pos = appendMarkerAffix(out_buf, ul_pos, style.counter_suffix_buf[0..style.counter_suffix_len]);
            }
            return out_buf[0..ul_pos];
        }
        return "\xE2\x80\xA2";
    }
    if (eff_lt == ListStyleType.Disc) return "\xE2\x80\xA2";
    if (eff_lt == ListStyleType.Circle) return "\xE2\x97\xA6";
    if (eff_lt == ListStyleType.Square) return "\xE2\x96\xAA";
    if (eff_lt == ListStyleType.DisclosureOpen) return "\xE2\x96\xBE";
    if (eff_lt == ListStyleType.DisclosureClosed) return "\xE2\x96\xB8";

    let cur_num: i32 = 1;
    if (style.has_resolved_list_item_val) {
        cur_num = style.resolved_list_item_val;
    } else {
        const is_rev = pnode.hasAttribute("reversed");
        if (s_attr := pnode.getAttribute("start")) {
            cur_num = std.fmt.parseInt(i32, std.mem.trim(u8, s_attr, " \t\r\n"), 10) catch 1;
        } else if (is_rev) {
            let total_li: i32 = 0;
            let s0 = pnode.first_child;
            while (s0 != NULL_NODE && @as(usize, s0) < doc.nodes.items.len) {
                const sn0 = &doc.nodes.items[@as(usize, s0)];
                if (sn0.hasTag("li") || (@as(usize, s0) < styles.len && styles[@as(usize, s0)].display.isListItem() && !styles[@as(usize, s0)].display.isNone())) total_li += 1;
                s0 = sn0.next_sibling;
            }
            cur_num = total_li;
        }
        let sib = pnode.first_child;
        while (sib != NULL_NODE && @as(usize, sib) < doc.nodes.items.len) {
            const sn = &doc.nodes.items[@as(usize, sib)];
            if (sn.hasTag("li") || (@as(usize, sib) < styles.len && styles[@as(usize, sib)].display.isListItem() && !styles[@as(usize, sib)].display.isNone())) {
                if (v_attr := sn.getAttribute("value")) {
                    cur_num = std.fmt.parseInt(i32, std.mem.trim(u8, v_attr, " \t\r\n"), 10) catch cur_num;
                }
                if (sib == node_id) break;
                cur_num += if (is_rev) @as(i32, -1) else @as(i32, 1);
            }
            sib = sn.next_sibling;
        }
    }

    let rlen: usize = 0;
    if (style.has_custom_counter_prefix) {
        rlen = appendMarkerAffix(out_buf, rlen, style.counter_prefix_buf[0..style.counter_prefix_len]);
    }
    if ((eff_lt == ListStyleType.UpperRoman || eff_lt == ListStyleType.LowerRoman) && cur_num != 0 && cur_num > -4000 && cur_num < 4000) {
        if (cur_num < 0 && rlen < out_buf.len) {
            out_buf[rlen] = '-';
            rlen += 1;
        }
        const abs_n = if (cur_num < 0) -cur_num else cur_num;
        rlen = appendRomanStr(out_buf, rlen, abs_n, eff_lt == ListStyleType.UpperRoman);
    } else if ((eff_lt == ListStyleType.LowerAlpha || eff_lt == ListStyleType.UpperAlpha) && cur_num > 0) {
        rlen = appendAlphabeticStr(out_buf, rlen, cur_num, eff_lt == ListStyleType.UpperAlpha);
    } else if (eff_lt == ListStyleType.LowerGreek && cur_num > 0) {
        rlen = appendGreekStr(out_buf, rlen, cur_num);
    } else if (eff_lt == ListStyleType.Georgian && cur_num >= 1 && cur_num <= 19999) {
        rlen = appendGeorgianStr(out_buf, rlen, cur_num);
    } else if (eff_lt == ListStyleType.Armenian && cur_num >= 1 && cur_num <= 9999) {
        rlen = appendArmenianStr(out_buf, rlen, cur_num);
    } else if (eff_lt == ListStyleType.DecimalLeadingZero && cur_num > -10 && cur_num < 10) {
        if (cur_num < 0) {
            const s_dlz = std.fmt.bufPrint(out_buf[rlen..], "-0{d}", .{-cur_num}) catch "-01";
            rlen += s_dlz.len;
        } else {
            const s_dlz = std.fmt.bufPrint(out_buf[rlen..], "0{d}", .{cur_num}) catch "01";
            rlen += s_dlz.len;
        }
    } else {
        const s_dec = std.fmt.bufPrint(out_buf[rlen..], "{d}", .{cur_num}) catch "1";
        rlen += s_dec.len;
    }

    if (style.has_custom_counter_suffix) {
        rlen = appendMarkerAffix(out_buf, rlen, style.counter_suffix_buf[0..style.counter_suffix_len]);
    } else if (rlen < out_buf.len) {
        out_buf[rlen] = '.';
        rlen += 1;
    }
    return out_buf[0..rlen];
}

fn evalMarkerContentExpr(expr: []const u8, li_val: i32, out_buf: []u8): []const u8 {
    let pos: usize = 0;
    let out_len: usize = 0;
    while (pos < expr.len && out_len < out_buf.len) {
        while (pos < expr.len && (expr[pos] == ' ' || expr[pos] == '\t' || expr[pos] == '\r' || expr[pos] == '\n')) : (pos += 1) {}
        if (pos >= expr.len) break;
        const ch = expr[pos];
        if (ch == '"' || ch == '\'') {
            pos += 1;
            while (pos < expr.len && expr[pos] != ch && out_len < out_buf.len) {
                out_buf[out_len] = expr[pos];
                out_len += 1;
                pos += 1;
            }
            if (pos < expr.len && expr[pos] == ch) pos += 1;
            continue;
        }
        if (pos + 8 <= expr.len && std.ascii.eqlIgnoreCase(expr[pos .. pos + 8], "counter(")) {
            let end_p = pos + 8;
            while (end_p < expr.len && expr[end_p] != ')') : (end_p += 1) {}
            const inner = std.mem.trim(u8, expr[pos + 8 .. end_p], " \t\r\n");
            let cname = inner;
            if (comma_i := std.mem.indexOfScalar(u8, inner, ',')) {
                cname = std.mem.trim(u8, inner[0..comma_i], " \t\r\n");
            }
            if (std.ascii.eqlIgnoreCase(cname, "list-item") || cname.len > 0) {
                const s_num = std.fmt.bufPrint(out_buf[out_len..], "{d}", .{li_val}) catch "";
                out_len += s_num.len;
            }
            pos = if (end_p < expr.len) end_p + 1 else expr.len;
            continue;
        }
        pos += 1;
    }
    return out_buf[0..out_len];
}

fn decodeCssStringInto(src: []const u8, out_buf: []u8): usize {
    let i: usize = 0;
    let out_len: usize = 0;
    while (i < src.len && out_len < out_buf.len) {
        if (src[i] == '\\' && i + 1 < src.len) {
            i += 1;
            const c = src[i];
            if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')) {
                let cp: u21 = 0;
                let digits: usize = 0;
                while (i < src.len && digits < 6) {
                    const hc = src[i];
                    let hv: u21 = 0;
                    if (hc >= '0' && hc <= '9') {
                        hv = @as(u21, hc - '0');
                    } else if (hc >= 'a' && hc <= 'f') {
                        hv = @as(u21, hc - 'a' + 10);
                    } else if (hc >= 'A' && hc <= 'F') {
                        hv = @as(u21, hc - 'A' + 10);
                    } else {
                        break;
                    }
                    cp = cp * 16 + hv;
                    i += 1;
                    digits += 1;
                }
                if (i < src.len && (src[i] == ' ' || src[i] == '\t' || src[i] == '\r' || src[i] == '\n')) {
                    i += 1;
                }
                if (cp > 0 && cp <= 0x10FFFF && out_len + 4 <= out_buf.len) {
                    const ulen = std.unicode.utf8Encode(cp, out_buf[out_len..]) catch 0;
                    out_len += ulen;
                }
            } else {
                out_buf[out_len] = c;
                out_len += 1;
                i += 1;
            }
        } else {
            out_buf[out_len] = src[i];
            out_len += 1;
            i += 1;
        }
    }
    return out_len;
}

fn parseQuotesPair(raw: []const u8, open_buf: []u8, open_len: *usize, close_buf: []u8, close_len: *usize): bool {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len == 0 || std.ascii.eqlIgnoreCase(s, "none") || std.ascii.eqlIgnoreCase(s, "auto")) return false;
    let pos: usize = 0;
    let found: usize = 0;
    while (pos < s.len && found < 2) {
        while (pos < s.len && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n')) : (pos += 1) {}
        if (pos >= s.len) break;
        const q = s[pos];
        if (q != '"' && q != '\'') break;
        pos += 1;
        const start = pos;
        while (pos < s.len) {
            if (s[pos] == '\\' && pos + 1 < s.len) {
                pos += 2;
                continue;
            }
            if (s[pos] == q) break;
            pos += 1;
        }
        if (pos >= s.len) break;
        const inner = s[start..pos];
        pos += 1;
        if (found == 0) {
            open_len.* = decodeCssStringInto(inner, open_buf);
        } else {
            close_len.* = decodeCssStringInto(inner, close_buf);
        }
        found += 1;
    }
    return found >= 2;
}

fn resolveMarkerContentWithStack(
    expr: []const u8,
    node: *const NodeData,
    st: *const ComputedStyle,
    stack: *CssCounterStack,
    out_buf: []u8,
): usize? {
    const has_quote_kw = (std.mem.indexOf(u8, expr, "open-quote") != null) ||
        (std.mem.indexOf(u8, expr, "close-quote") != null) ||
        (std.mem.indexOf(u8, expr, "no-open-quote") != null) ||
        (std.mem.indexOf(u8, expr, "no-close-quote") != null);
    const has_escape = std.mem.indexOfScalar(u8, expr, '\\') != null;
    if (!has_quote_kw && !has_escape) {
        return resolvePseudoContentExpr(expr, node, stack, out_buf);
    }
    const open_q: []const u8 = if (st.marker_has_quotes)
        st.marker_quote_open_buf[0..st.marker_quote_open_len]
    else if (st.has_quotes)
        st.quote_open_buf[0..st.quote_open_len]
    else
        "\"";
    const close_q: []const u8 = if (st.marker_has_quotes)
        st.marker_quote_close_buf[0..st.marker_quote_close_len]
    else if (st.has_quotes)
        st.quote_close_buf[0..st.quote_close_len]
    else
        "\"";
    let pos: usize = 0;
    let out_len: usize = 0;
    while (pos < expr.len && out_len < out_buf.len) {
        while (pos < expr.len && (expr[pos] == ' ' || expr[pos] == '\t' || expr[pos] == '\r' || expr[pos] == '\n')) : (pos += 1) {}
        if (pos >= expr.len) break;
        const ch = expr[pos];
        if (ch == '"' || ch == '\'') {
            pos += 1;
            const start = pos;
            while (pos < expr.len) {
                if (expr[pos] == '\\' && pos + 1 < expr.len) {
                    pos += 2;
                    continue;
                }
                if (expr[pos] == ch) break;
                pos += 1;
            }
            const dec_len = decodeCssStringInto(expr[start..pos], out_buf[out_len..]);
            out_len += dec_len;
            if (pos < expr.len && expr[pos] == ch) pos += 1;
            continue;
        }
        if (pos + 10 <= expr.len && std.ascii.eqlIgnoreCase(expr[pos .. pos + 10], "open-quote")) {
            const take = @min(open_q.len, out_buf.len - out_len);
            if (take > 0) {
                std.mem.copyForwards(u8, out_buf[out_len .. out_len + take], open_q[0..take]);
                out_len += take;
            }
            stack.quote_depth += 1;
            pos += 10;
            continue;
        }
        if (pos + 11 <= expr.len && std.ascii.eqlIgnoreCase(expr[pos .. pos + 11], "close-quote")) {
            if (stack.quote_depth > 0) stack.quote_depth -= 1;
            const take = @min(close_q.len, out_buf.len - out_len);
            if (take > 0) {
                std.mem.copyForwards(u8, out_buf[out_len .. out_len + take], close_q[0..take]);
                out_len += take;
            }
            pos += 11;
            continue;
        }
        if (pos + 13 <= expr.len && std.ascii.eqlIgnoreCase(expr[pos .. pos + 13], "no-open-quote")) {
            stack.quote_depth += 1;
            pos += 13;
            continue;
        }
        if (pos + 14 <= expr.len && std.ascii.eqlIgnoreCase(expr[pos .. pos + 14], "no-close-quote")) {
            if (stack.quote_depth > 0) stack.quote_depth -= 1;
            pos += 14;
            continue;
        }
        if (pos + 9 <= expr.len && std.ascii.eqlIgnoreCase(expr[pos .. pos + 9], "counters(")) {
            let end_p = pos + 9;
            let depth: usize = 1;
            while (end_p < expr.len && depth > 0) : (end_p += 1) {
                if (expr[end_p] == '(') depth += 1
                else if (expr[end_p] == ')') depth -= 1;
            }
            if (wlen := resolvePseudoContentExpr(expr[pos..end_p], node, stack, out_buf[out_len..])) {
                out_len += wlen;
            }
            pos = end_p;
            continue;
        }
        if (pos + 8 <= expr.len && std.ascii.eqlIgnoreCase(expr[pos .. pos + 8], "counter(")) {
            let end_p = pos + 8;
            let depth: usize = 1;
            while (end_p < expr.len && depth > 0) : (end_p += 1) {
                if (expr[end_p] == '(') depth += 1
                else if (expr[end_p] == ')') depth -= 1;
            }
            if (wlen := resolvePseudoContentExpr(expr[pos..end_p], node, stack, out_buf[out_len..])) {
                out_len += wlen;
            }
            pos = end_p;
            continue;
        }
        pos += 1;
    }
    return out_len;
}

pub enum DisplayOutside {
    Block,
    Inline,
}

pub enum DisplayInside {
    Flow,
    FlowRoot,
    Flex,
    Grid,
    Table,
    TableRowGroup,
    TableHeaderGroup,
    TableFooterGroup,
    TableRow,
    TableCell,
    TableCaption,
    TableColumn,
    TableColumnGroup,
    WebkitBox,
}

pub enum WhiteSpace {
    Normal,
    NoWrap,
    Pre,
    PreWrap,
    PreLine,
    BreakSpaces,

    static fn parse(raw: []const u8): WhiteSpace? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "normal")) return WhiteSpace.Normal;
        if (std.ascii.eqlIgnoreCase(s, "nowrap")) return WhiteSpace.NoWrap;
        if (std.ascii.eqlIgnoreCase(s, "pre")) return WhiteSpace.Pre;
        if (std.ascii.eqlIgnoreCase(s, "pre-wrap")) return WhiteSpace.PreWrap;
        if (std.ascii.eqlIgnoreCase(s, "pre-line")) return WhiteSpace.PreLine;
        if (std.ascii.eqlIgnoreCase(s, "break-spaces")) return WhiteSpace.BreakSpaces;
        return null;
    }

    fn preservesSpaces(): bool {
        return _ == WhiteSpace.Pre || _ == WhiteSpace.PreWrap || _ == WhiteSpace.BreakSpaces;
    }

    fn preservesNewlines(): bool {
        return _ == WhiteSpace.Pre || _ == WhiteSpace.PreWrap || _ == WhiteSpace.PreLine || _ == WhiteSpace.BreakSpaces;
    }

    fn allowsWrap(): bool {
        return _ != WhiteSpace.NoWrap && _ != WhiteSpace.Pre;
    }
}

pub enum CssTextAlign {
    Start,
    End,
    Left,
    Right,
    Center,
    Justify;

    static fn parse(raw: []const u8): CssTextAlign? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "start")) return CssTextAlign.Start;
        if (std.ascii.eqlIgnoreCase(s, "end")) return CssTextAlign.End;
        if (std.ascii.eqlIgnoreCase(s, "left")) return CssTextAlign.Left;
        if (std.ascii.eqlIgnoreCase(s, "right")) return CssTextAlign.Right;
        if (std.ascii.eqlIgnoreCase(s, "center")) return CssTextAlign.Center;
        if (std.ascii.eqlIgnoreCase(s, "justify")) return CssTextAlign.Justify;
        return null;
    }
}

pub enum BoxOrient {
    Horizontal,
    Vertical,

    static fn parse(raw: []const u8): BoxOrient? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "horizontal") || std.ascii.eqlIgnoreCase(s, "inline-axis")) return BoxOrient.Horizontal;
        if (std.ascii.eqlIgnoreCase(s, "vertical") || std.ascii.eqlIgnoreCase(s, "block-axis")) return BoxOrient.Vertical;
        return null;
    }
}

pub enum IntrinsicSizeKeyword {
    None,
    MinContent,
    MaxContent,
    FitContent,
    Stretch,
    Content,
}

pub enum BorderCollapse {
    Separate,
    Collapse,

    static fn parse(raw: []const u8): BorderCollapse? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "separate")) return BorderCollapse.Separate;
        if (std.ascii.eqlIgnoreCase(s, "collapse")) return BorderCollapse.Collapse;
        return null;
    }
}

pub enum CaptionSide {
    Top,
    Bottom,

    static fn parse(raw: []const u8): CaptionSide? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "top")) return CaptionSide.Top;
        if (std.ascii.eqlIgnoreCase(s, "bottom")) return CaptionSide.Bottom;
        return null;
    }
}

pub enum TableLayout {
    Auto,
    Fixed,

    static fn parse(raw: []const u8): TableLayout? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "auto")) return TableLayout.Auto;
        if (std.ascii.eqlIgnoreCase(s, "fixed")) return TableLayout.Fixed;
        return null;
    }
}

pub enum FloatMode {
    None,
    Left,
    Right,

    static fn parse(raw: []const u8): FloatMode? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "none")) return FloatMode.None;
        if (std.ascii.eqlIgnoreCase(s, "left") || std.ascii.eqlIgnoreCase(s, "inline-start")) return FloatMode.Left;
        if (std.ascii.eqlIgnoreCase(s, "right") || std.ascii.eqlIgnoreCase(s, "inline-end")) return FloatMode.Right;
        return null;
    }
}

pub enum ClearMode {
    None,
    Left,
    Right,
    Both,

    static fn parse(raw: []const u8): ClearMode? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "none")) return ClearMode.None;
        if (std.ascii.eqlIgnoreCase(s, "left") || std.ascii.eqlIgnoreCase(s, "inline-start")) return ClearMode.Left;
        if (std.ascii.eqlIgnoreCase(s, "right") || std.ascii.eqlIgnoreCase(s, "inline-end")) return ClearMode.Right;
        if (std.ascii.eqlIgnoreCase(s, "both")) return ClearMode.Both;
        return null;
    }
}

pub enum FlexWrap {
    NoWrap,
    Wrap,
    WrapReverse,

    static fn parse(raw: []const u8): FlexWrap? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "nowrap")) return FlexWrap.NoWrap;
        if (std.ascii.eqlIgnoreCase(s, "wrap")) return FlexWrap.Wrap;
        if (std.ascii.eqlIgnoreCase(s, "wrap-reverse")) return FlexWrap.WrapReverse;
        return null;
    }
}

pub enum CornerShape {
    Round,
    Bevel,
    Scoop,
    Squircle,
    Notch,

    static fn parse(raw: []const u8): CornerShape? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "round")) return CornerShape.Round;
        if (std.ascii.eqlIgnoreCase(s, "bevel")) return CornerShape.Bevel;
        if (std.ascii.eqlIgnoreCase(s, "scoop")) return CornerShape.Scoop;
        if (std.ascii.eqlIgnoreCase(s, "squircle")) return CornerShape.Squircle;
        if (std.ascii.eqlIgnoreCase(s, "notch")) return CornerShape.Notch;
        return null;
    }
}

pub struct LegacyClipRect {
    has_clip: bool = false;
    top: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    right: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    bottom: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    left: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
}

pub enum ClipRefBox {
    BorderBox,
    PaddingBox,
    ContentBox,
    MarginBox,
}

pub struct ClipPathInset {
    has_clip: bool = false;
    ref_box: ClipRefBox = ClipRefBox.BorderBox;
    top: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    right: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    bottom: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    left: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
}

pub enum ClipPathKind {
    None,
    Box,
    Circle,
    Ellipse,
    Polygon,
    Xywh,
    Rect,
    Url,
}

pub enum ClipRadiusKind {
    ClosestSide,
    FarthestSide,
    ClosestCorner,
    FarthestCorner,
    Length,
}

pub struct ClipRadius {
    kind: ClipRadiusKind = ClipRadiusKind.ClosestSide;
    value: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
}

pub struct ClipPolygonPoint {
    x: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    y: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
}

pub struct ClipPath {
    kind: ClipPathKind = ClipPathKind.None;
    ref_box: ClipRefBox = ClipRefBox.BorderBox;
    cx: LengthPercentageOrAuto = LengthPercentageOrAuto { is_auto: false, length: CssLength { value: 50.0, unit: CssUnit.Percent } };
    cy: LengthPercentageOrAuto = LengthPercentageOrAuto { is_auto: false, length: CssLength { value: 50.0, unit: CssUnit.Percent } };
    rx: ClipRadius = ClipRadius{};
    ry: ClipRadius = ClipRadius{};
    fill_rule_evenodd: bool = false;
    round_radius: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    point_count: u8 = 0;
    points: [32]ClipPolygonPoint = [ClipPolygonPoint{}; 32];
    url_id: []const u8 = "";
}

pub struct CssBoxShadow {
    has_shadow: bool = false;
    inset: bool = false;
    offset_x: f32 = 0.0;
    offset_y: f32 = 0.0;
    blur: f32 = 0.0;
    spread: f32 = 0.0;
    color: CssColor = CssColor.rgba(0, 0, 0, 255);
    has_color: bool = false;
}

pub struct CssCounterOp {
    name: [32]u8 = [0; 32];
    name_len: usize = 0;
    val: i32 = 0;
    reversed: bool = false;
    has_val: bool = false;
}

fn parseCounterOps(raw: []const u8, default_val: i32, allow_reversed: bool, out: *[4]CssCounterOp): usize {
    const trimmed = std.mem.trim(u8, raw, " \t\r\n");
    if (trimmed.len == 0 || std.ascii.eqlIgnoreCase(trimmed, "none")) return 0;
    let count: usize = 0;
    let it = std.mem.tokenizeAny(u8, trimmed, " \t\r\n");
    let pending_tok: ([]const u8)? = null;
    while (count < 4) {
        let tok: []const u8 = "";
        if (pt := pending_tok) {
            tok = pt;
            pending_tok = null;
        } else if (nt := it.next()) {
            tok = nt;
        } else {
            break;
        }
        if (std.ascii.eqlIgnoreCase(tok, "none")) return 0;
        let op = CssCounterOp{ val: default_val };
        let cname = tok;
        if (allow_reversed && tok.len > 10 && std.ascii.eqlIgnoreCase(tok[0..9], "reversed(") && tok[tok.len - 1] == ')') {
            op.reversed = true;
            cname = std.mem.trim(u8, tok[9 .. tok.len - 1], " \t\r\n");
        }
        if (cname.len == 0) continue;
        const take = @min(cname.len, 32);
        std.mem.copyForwards(u8, op.name[0..take], cname[0..take]);
        op.name_len = take;
        if (next_tok := it.next()) {
            if (parsed_i := std.fmt.parseInt(i32, next_tok, 10) catch null) {
                op.val = parsed_i;
                op.has_val = true;
            } else {
                pending_tok = next_tok;
            }
        }
        out.*[count] = op;
        count += 1;
    }
    return count;
}

pub struct DisplayPair {
    outside: DisplayOutside = DisplayOutside.Block;
    inside: DisplayInside = DisplayInside.Flow;
    is_list_item: bool = false;
}

pub struct Display {
    is_keyword: bool = false;
    keyword: DisplayKeyword = DisplayKeyword.None;
    pair: DisplayPair = DisplayPair{};

    static fn block(): Display {
        return Display {
            is_keyword: false,
            pair: DisplayPair { outside: DisplayOutside.Block, inside: DisplayInside.Flow },
        };
    }

    static fn flowRoot(): Display {
        return Display {
            is_keyword: false,
            pair: DisplayPair { outside: DisplayOutside.Block, inside: DisplayInside.FlowRoot },
        };
    }

    static fn inlineFlow(): Display {
        return Display {
            is_keyword: false,
            pair: DisplayPair { outside: DisplayOutside.Inline, inside: DisplayInside.Flow },
        };
    }

    static fn inlineBlock(): Display {
        return Display {
            is_keyword: false,
            pair: DisplayPair { outside: DisplayOutside.Inline, inside: DisplayInside.FlowRoot },
        };
    }

    static fn flex(): Display {
        return Display {
            is_keyword: false,
            pair: DisplayPair { outside: DisplayOutside.Block, inside: DisplayInside.Flex },
        };
    }

    static fn inlineFlex(): Display {
        return Display {
            is_keyword: false,
            pair: DisplayPair { outside: DisplayOutside.Inline, inside: DisplayInside.Flex },
        };
    }

    static fn webkitBox(): Display {
        return Display {
            is_keyword: false,
            pair: DisplayPair { outside: DisplayOutside.Block, inside: DisplayInside.WebkitBox },
        };
    }

    static fn inlineWebkitBox(): Display {
        return Display {
            is_keyword: false,
            pair: DisplayPair { outside: DisplayOutside.Inline, inside: DisplayInside.WebkitBox },
        };
    }

    static fn grid(): Display {
        return Display {
            is_keyword: false,
            pair: DisplayPair { outside: DisplayOutside.Block, inside: DisplayInside.Grid },
        };
    }

    static fn none(): Display {
        return Display {
            is_keyword: true,
            keyword: DisplayKeyword.None,
        };
    }

    static fn contents(): Display {
        return Display {
            is_keyword: true,
            keyword: DisplayKeyword.Contents,
        };
    }

    static fn table(): Display {
        return Display {
            is_keyword: false,
            pair: DisplayPair { outside: DisplayOutside.Block, inside: DisplayInside.Table },
        };
    }

    static fn inlineTable(): Display {
        return Display {
            is_keyword: false,
            pair: DisplayPair { outside: DisplayOutside.Inline, inside: DisplayInside.Table },
        };
    }

    static fn tableRowGroup(): Display {
        return Display {
            is_keyword: false,
            pair: DisplayPair { outside: DisplayOutside.Block, inside: DisplayInside.TableRowGroup },
        };
    }

    static fn tableHeaderGroup(): Display {
        return Display {
            is_keyword: false,
            pair: DisplayPair { outside: DisplayOutside.Block, inside: DisplayInside.TableHeaderGroup },
        };
    }

    static fn tableFooterGroup(): Display {
        return Display {
            is_keyword: false,
            pair: DisplayPair { outside: DisplayOutside.Block, inside: DisplayInside.TableFooterGroup },
        };
    }

    static fn tableRow(): Display {
        return Display {
            is_keyword: false,
            pair: DisplayPair { outside: DisplayOutside.Block, inside: DisplayInside.TableRow },
        };
    }

    static fn tableCell(): Display {
        return Display {
            is_keyword: false,
            pair: DisplayPair { outside: DisplayOutside.Block, inside: DisplayInside.TableCell },
        };
    }

    static fn tableCaption(): Display {
        return Display {
            is_keyword: false,
            pair: DisplayPair { outside: DisplayOutside.Block, inside: DisplayInside.TableCaption },
        };
    }

    static fn tableColumn(): Display {
        return Display {
            is_keyword: false,
            pair: DisplayPair { outside: DisplayOutside.Block, inside: DisplayInside.TableColumn },
        };
    }

    static fn tableColumnGroup(): Display {
        return Display {
            is_keyword: false,
            pair: DisplayPair { outside: DisplayOutside.Block, inside: DisplayInside.TableColumnGroup },
        };
    }

    static fn inlineGrid(): Display {
        return Display {
            is_keyword: false,
            pair: DisplayPair { outside: DisplayOutside.Inline, inside: DisplayInside.Grid },
        };
    }

    static fn listItem(): Display {
        return Display {
            is_keyword: false,
            pair: DisplayPair { outside: DisplayOutside.Block, inside: DisplayInside.Flow, is_list_item: true },
        };
    }

    static fn parse(raw: []const u8): Display? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "none")) return Display.none();
        if (std.ascii.eqlIgnoreCase(s, "contents")) return Display.contents();
        if (std.ascii.eqlIgnoreCase(s, "block")) return Display.block();
        if (std.ascii.eqlIgnoreCase(s, "list-item")) return Display.listItem();
        if (std.ascii.eqlIgnoreCase(s, "flow-root")) return Display.flowRoot();
        if (std.ascii.eqlIgnoreCase(s, "inline")) return Display.inlineFlow();
        if (std.ascii.eqlIgnoreCase(s, "inline-block")) return Display.inlineBlock();
        if (std.ascii.eqlIgnoreCase(s, "flex") || std.ascii.eqlIgnoreCase(s, "-webkit-flex")) return Display.flex();
        if (std.ascii.eqlIgnoreCase(s, "inline-flex") || std.ascii.eqlIgnoreCase(s, "-webkit-inline-flex")) return Display.inlineFlex();
        if (std.ascii.eqlIgnoreCase(s, "-webkit-box") || std.ascii.eqlIgnoreCase(s, "-moz-box")) return Display.webkitBox();
        if (std.ascii.eqlIgnoreCase(s, "-webkit-inline-box") || std.ascii.eqlIgnoreCase(s, "-moz-inline-box")) return Display.inlineWebkitBox();
        if (std.ascii.eqlIgnoreCase(s, "grid")) return Display.grid();
        if (std.ascii.eqlIgnoreCase(s, "inline-grid")) return Display.inlineGrid();
        if (std.ascii.eqlIgnoreCase(s, "table")) return Display.table();
        if (std.ascii.eqlIgnoreCase(s, "inline-table")) return Display.inlineTable();
        if (std.ascii.eqlIgnoreCase(s, "table-row-group")) return Display.tableRowGroup();
        if (std.ascii.eqlIgnoreCase(s, "table-header-group")) return Display.tableHeaderGroup();
        if (std.ascii.eqlIgnoreCase(s, "table-footer-group")) return Display.tableFooterGroup();
        if (std.ascii.eqlIgnoreCase(s, "table-row")) return Display.tableRow();
        if (std.ascii.eqlIgnoreCase(s, "table-cell")) return Display.tableCell();
        if (std.ascii.eqlIgnoreCase(s, "table-caption")) return Display.tableCaption();
        if (std.ascii.eqlIgnoreCase(s, "table-column")) return Display.tableColumn();
        if (std.ascii.eqlIgnoreCase(s, "table-column-group")) return Display.tableColumnGroup();

        // CSS Display Level 3 multi-keyword syntax:
        // [ <display-outside> || <display-inside> ] | [ <display-outside>? && [ flow | flow-root ]? && list-item ]
        if (std.mem.indexOfAny(u8, s, " \t\r\n") != null) {
            let has_outside = false;
            let outside = DisplayOutside.Block;
            let has_inside = false;
            let inside = DisplayInside.Flow;
            let has_list_item = false;
            let tok_count: usize = 0;
            let it = std.mem.tokenizeAny(u8, s, " \t\r\n");
            while (tok := it.next()) {
                tok_count += 1;
                if (tok_count > 3) return null;
                if (std.ascii.eqlIgnoreCase(tok, "block")) {
                    if (has_outside) return null;
                    has_outside = true;
                    outside = DisplayOutside.Block;
                } else if (std.ascii.eqlIgnoreCase(tok, "inline")) {
                    if (has_outside) return null;
                    has_outside = true;
                    outside = DisplayOutside.Inline;
                } else if (std.ascii.eqlIgnoreCase(tok, "flow")) {
                    if (has_inside) return null;
                    has_inside = true;
                    inside = DisplayInside.Flow;
                } else if (std.ascii.eqlIgnoreCase(tok, "flow-root")) {
                    if (has_inside) return null;
                    has_inside = true;
                    inside = DisplayInside.FlowRoot;
                } else if (std.ascii.eqlIgnoreCase(tok, "flex")) {
                    if (has_inside) return null;
                    has_inside = true;
                    inside = DisplayInside.Flex;
                } else if (std.ascii.eqlIgnoreCase(tok, "grid")) {
                    if (has_inside) return null;
                    has_inside = true;
                    inside = DisplayInside.Grid;
                } else if (std.ascii.eqlIgnoreCase(tok, "table")) {
                    if (has_inside) return null;
                    has_inside = true;
                    inside = DisplayInside.Table;
                } else if (std.ascii.eqlIgnoreCase(tok, "list-item")) {
                    if (has_list_item) return null;
                    has_list_item = true;
                } else {
                    return null;
                }
            }
            if (tok_count < 2) return null;
            if (has_list_item && has_inside && inside != DisplayInside.Flow && inside != DisplayInside.FlowRoot) {
                return null;
            }
            return Display {
                is_keyword: false,
                pair: DisplayPair {
                    outside: outside,
                    inside: inside,
                    is_list_item: has_list_item,
                },
            };
        }
        return null;
    }

    fn isNone(): bool {
        return _.is_keyword && _.keyword == DisplayKeyword.None;
    }

    fn isContents(): bool {
        return _.is_keyword && _.keyword == DisplayKeyword.Contents;
    }

    fn isFlex(): bool {
        return !_.is_keyword && _.pair.inside == DisplayInside.Flex;
    }

    fn isWebkitBox(): bool {
        return !_.is_keyword && _.pair.inside == DisplayInside.WebkitBox;
    }

    fn isFlowRoot(): bool {
        return !_.is_keyword && _.pair.inside == DisplayInside.FlowRoot;
    }

    fn isGrid(): bool {
        return !_.is_keyword && _.pair.inside == DisplayInside.Grid;
    }

    fn isTable(): bool {
        return !_.is_keyword && _.pair.inside == DisplayInside.Table;
    }

    fn isTableRowGroup(): bool {
        return !_.is_keyword && (_.pair.inside == DisplayInside.TableRowGroup || _.pair.inside == DisplayInside.TableHeaderGroup || _.pair.inside == DisplayInside.TableFooterGroup);
    }

    fn isTableHeaderGroup(): bool {
        return !_.is_keyword && _.pair.inside == DisplayInside.TableHeaderGroup;
    }

    fn isTableFooterGroup(): bool {
        return !_.is_keyword && _.pair.inside == DisplayInside.TableFooterGroup;
    }

    fn isTableRow(): bool {
        return !_.is_keyword && _.pair.inside == DisplayInside.TableRow;
    }

    fn isTableCell(): bool {
        return !_.is_keyword && _.pair.inside == DisplayInside.TableCell;
    }

    fn isTableCaption(): bool {
        return !_.is_keyword && _.pair.inside == DisplayInside.TableCaption;
    }

    fn isTableColumn(): bool {
        return !_.is_keyword && (_.pair.inside == DisplayInside.TableColumn || _.pair.inside == DisplayInside.TableColumnGroup);
    }

    fn isTableInternal(): bool {
        return _.isTableRowGroup() || _.isTableRow() || _.isTableCell() || _.isTableCaption() || _.isTableColumn();
    }

    fn isListItem(): bool {
        return !_.is_keyword && _.pair.is_list_item;
    }

    fn isInline(): bool {
        return !_.is_keyword && _.pair.outside == DisplayOutside.Inline && _.pair.inside == DisplayInside.Flow;
    }

    fn isInlineBlock(): bool {
        return !_.is_keyword && _.pair.outside == DisplayOutside.Inline && _.pair.inside == DisplayInside.FlowRoot;
    }

    fn isInlineFlex(): bool {
        return !_.is_keyword && _.pair.outside == DisplayOutside.Inline && _.pair.inside == DisplayInside.Flex;
    }

    fn isInlineTable(): bool {
        return !_.is_keyword && _.pair.outside == DisplayOutside.Inline && _.pair.inside == DisplayInside.Table;
    }
}

pub enum Visibility {
    Visible,
    Hidden,
    Collapse,

    static fn parse(raw: []const u8): Visibility? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "visible")) return Visibility.Visible;
        if (std.ascii.eqlIgnoreCase(s, "hidden")) return Visibility.Hidden;
        if (std.ascii.eqlIgnoreCase(s, "collapse")) return Visibility.Collapse;
        return null;
    }
}

pub enum BoxSizing {
    ContentBox,
    BorderBox,

    static fn parse(raw: []const u8): BoxSizing? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "content-box")) return BoxSizing.ContentBox;
        if (std.ascii.eqlIgnoreCase(s, "border-box")) return BoxSizing.BorderBox;
        return null;
    }
}

pub enum CssPosition {
    Static,
    Relative,
    Absolute,
    Fixed,
    Sticky,

    static fn parse(raw: []const u8): CssPosition? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "static")) return CssPosition.Static;
        if (std.ascii.eqlIgnoreCase(s, "relative")) return CssPosition.Relative;
        if (std.ascii.eqlIgnoreCase(s, "absolute")) return CssPosition.Absolute;
        if (std.ascii.eqlIgnoreCase(s, "fixed")) return CssPosition.Fixed;
        if (std.ascii.eqlIgnoreCase(s, "sticky")) return CssPosition.Sticky;
        return null;
    }
}

pub enum VerticalAlignKind {
    Baseline,
    Top,
    Bottom,
    Middle,
    TextTop,
    TextBottom,
    Super,
    Sub,
    Length,
    Percent,
}

pub enum FlexDirection {
    Row,
    RowReverse,
    Column,
    ColumnReverse,

    static fn parse(raw: []const u8): FlexDirection? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "row")) return FlexDirection.Row;
        if (std.ascii.eqlIgnoreCase(s, "row-reverse")) return FlexDirection.RowReverse;
        if (std.ascii.eqlIgnoreCase(s, "column")) return FlexDirection.Column;
        if (std.ascii.eqlIgnoreCase(s, "column-reverse")) return FlexDirection.ColumnReverse;
        return null;
    }

    fn isRow(): bool {
        return _ == FlexDirection.Row || _ == FlexDirection.RowReverse;
    }

    fn isColumn(): bool {
        return _ == FlexDirection.Column || _ == FlexDirection.ColumnReverse;
    }
}

pub enum JustifyContent {
    FlexStart,
    FlexEnd,
    Start,
    End,
    Left,
    Right,
    Center,
    SpaceBetween,
    SpaceAround,
    SpaceEvenly,

    static fn parse(raw: []const u8): JustifyContent? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "flex-start") || std.ascii.eqlIgnoreCase(s, "normal") || std.ascii.eqlIgnoreCase(s, "stretch")) {
            return JustifyContent.FlexStart;
        }
        if (std.ascii.eqlIgnoreCase(s, "flex-end")) return JustifyContent.FlexEnd;
        if (std.ascii.eqlIgnoreCase(s, "start")) return JustifyContent.Start;
        if (std.ascii.eqlIgnoreCase(s, "end")) return JustifyContent.End;
        if (std.ascii.eqlIgnoreCase(s, "left")) return JustifyContent.Left;
        if (std.ascii.eqlIgnoreCase(s, "right")) return JustifyContent.Right;
        if (std.ascii.eqlIgnoreCase(s, "center")) return JustifyContent.Center;
        if (std.ascii.eqlIgnoreCase(s, "space-between")) return JustifyContent.SpaceBetween;
        if (std.ascii.eqlIgnoreCase(s, "space-around")) return JustifyContent.SpaceAround;
        if (std.ascii.eqlIgnoreCase(s, "space-evenly")) return JustifyContent.SpaceEvenly;
        return null;
    }
}

pub enum AlignItems {
    Stretch,
    FlexStart,
    FlexEnd,
    Center,
    Baseline,

    static fn parse(raw: []const u8): AlignItems? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "stretch") || std.ascii.eqlIgnoreCase(s, "normal")) return AlignItems.Stretch;
        if (std.ascii.eqlIgnoreCase(s, "flex-start") || std.ascii.eqlIgnoreCase(s, "start")) return AlignItems.FlexStart;
        if (std.ascii.eqlIgnoreCase(s, "baseline") || std.ascii.eqlIgnoreCase(s, "first baseline")) return AlignItems.Baseline;
        if (std.ascii.eqlIgnoreCase(s, "flex-end") || std.ascii.eqlIgnoreCase(s, "end") || std.ascii.eqlIgnoreCase(s, "last baseline")) return AlignItems.FlexEnd;
        if (std.ascii.eqlIgnoreCase(s, "center")) return AlignItems.Center;
        return null;
    }
}

pub enum AlignSelf {
    Auto,
    Stretch,
    FlexStart,
    FlexEnd,
    Start,
    End,
    SelfStart,
    SelfEnd,
    Center,

    static fn parse(raw: []const u8): AlignSelf? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "auto")) return AlignSelf.Auto;
        if (std.ascii.eqlIgnoreCase(s, "stretch") || std.ascii.eqlIgnoreCase(s, "normal")) return AlignSelf.Stretch;
        if (std.ascii.eqlIgnoreCase(s, "flex-start")) return AlignSelf.FlexStart;
        if (std.ascii.eqlIgnoreCase(s, "flex-end")) return AlignSelf.FlexEnd;
        if (std.ascii.eqlIgnoreCase(s, "start") || std.ascii.eqlIgnoreCase(s, "baseline") || std.ascii.eqlIgnoreCase(s, "first baseline")) return AlignSelf.Start;
        if (std.ascii.eqlIgnoreCase(s, "end") || std.ascii.eqlIgnoreCase(s, "last baseline")) return AlignSelf.End;
        if (std.ascii.eqlIgnoreCase(s, "self-start")) return AlignSelf.SelfStart;
        if (std.ascii.eqlIgnoreCase(s, "self-end")) return AlignSelf.SelfEnd;
        if (std.ascii.eqlIgnoreCase(s, "center")) return AlignSelf.Center;
        return null;
    }
}

@tls let g_cascade_viewport_w: f32 = 800.0;
@tls let g_cascade_viewport_h: f32 = 600.0;
@tls let g_cascade_root_lh_px: f32 = 19.2;
@tls let g_resolved_cp_pool: [65536]u8 = [0; 65536];
@tls let g_resolved_cp_pos: usize = 0;

fn internResolvedCustomProp(src: []const u8): []const u8 {
    if (src.len == 0) return " ";
    if (src.len > g_resolved_cp_pool.len) return src;
    if (g_resolved_cp_pos + src.len > g_resolved_cp_pool.len) {
        g_resolved_cp_pos = 0;
    }
    const start = g_resolved_cp_pos;
    @memcpy(g_resolved_cp_pool[start .. start + src.len], src);
    g_resolved_cp_pos += src.len;
    return g_resolved_cp_pool[start .. start + src.len];
}

fn sanitizeInlineStyle(raw: []const u8): []const u8 {
    if (raw.len == 0) return raw;
    if (std.mem.indexOf(u8, raw, "/*") == null &&
        std.mem.indexOfScalar(u8, raw, '{') == null)
    {
        return raw;
    }
    if (raw.len > 4096) return raw;
    let buf: [4096]u8 = undefined;
    let out_len: usize = 0;
    let in_q: u8 = 0;
    let brace_depth: usize = 0;
    let i: usize = 0;
    while (i < raw.len) {
        const c = raw[i];
        if (in_q != 0) {
            if (brace_depth == 0 && out_len < buf.len) {
                buf[out_len] = c;
                out_len += 1;
            }
            if (c == '\\' && i + 1 < raw.len) {
                if (brace_depth == 0 && out_len < buf.len) {
                    buf[out_len] = raw[i + 1];
                    out_len += 1;
                }
                i += 2;
                continue;
            }
            if (c == in_q) in_q = 0;
            i += 1;
            continue;
        }
        if (c == '/' && i + 1 < raw.len && raw[i + 1] == '*') {
            i += 2;
            while (i + 1 < raw.len && !(raw[i] == '*' && raw[i + 1] == '/')) : (i += 1) {}
            if (i + 1 < raw.len) {
                i += 2;
            } else {
                i = raw.len;
            }
            if (brace_depth == 0 && out_len < buf.len) {
                buf[out_len] = ' ';
                out_len += 1;
            }
            continue;
        }
        if (c == '"' || c == '\'') {
            in_q = c;
            if (brace_depth == 0 && out_len < buf.len) {
                buf[out_len] = c;
                out_len += 1;
            }
            i += 1;
            continue;
        }
        if (c == '{') {
            if (brace_depth == 0 && out_len < buf.len) {
                buf[out_len] = '{';
                out_len += 1;
            }
            brace_depth += 1;
            i += 1;
            continue;
        }
        if (c == '}') {
            if (brace_depth > 0) {
                brace_depth -= 1;
                if (brace_depth == 0 && out_len < buf.len) {
                    buf[out_len] = '}';
                    out_len += 1;
                }
            } else if (out_len < buf.len) {
                buf[out_len] = '}';
                out_len += 1;
            }
            i += 1;
            continue;
        }
        if (brace_depth == 0 && out_len < buf.len) {
            buf[out_len] = c;
            out_len += 1;
        }
        i += 1;
    }
    return internResolvedCustomProp(buf[0..out_len]);
}

fn cssStripCollectorNewlineOnOpenString(css_text: []const u8): []const u8 {
    if (css_text.len == 0 || css_text[css_text.len - 1] != '\n') return css_text;
    const without_nl = css_text[0 .. css_text.len - 1];
    let i: usize = 0;
    let in_q: u8 = 0;
    while (i < without_nl.len) : (i += 1) {
        const c = without_nl[i];
        if (in_q != 0) {
            if (c == '\\' && i + 1 < without_nl.len) {
                i += 1;
                continue;
            }
            if (c == '\n' || c == '\r') {
                in_q = 0;
                continue;
            }
            if (c == in_q) {
                in_q = 0;
            }
            continue;
        }
        if (c == '/' && i + 1 < without_nl.len && without_nl[i + 1] == '*') {
            i += 2;
            while (i + 1 < without_nl.len && !(without_nl[i] == '*' && without_nl[i + 1] == '/')) : (i += 1) {}
            if (i + 1 < without_nl.len) {
                i += 1;
            } else {
                break;
            }
            continue;
        }
        if (c == '"' || c == '\'') {
            in_q = c;
        }
    }
    return if (in_q != 0) without_nl else css_text;
}

fn cssEndsWithBadStringAtEof(css_text: []const u8): bool {
    let i: usize = 0;
    let in_q: u8 = 0;
    let bad_str_in_last_decl = false;
    while (i < css_text.len) : (i += 1) {
        const c = css_text[i];
        if (in_q != 0) {
            if (c == '\\' && i + 1 < css_text.len) {
                i += 1;
                continue;
            }
            if (c == '\n' || c == '\r') {
                in_q = 0;
                bad_str_in_last_decl = true;
                continue;
            }
            if (c == in_q) {
                in_q = 0;
            }
            continue;
        }
        if (c == '/' && i + 1 < css_text.len && css_text[i + 1] == '*') {
            i += 2;
            while (i + 1 < css_text.len && !(css_text[i] == '*' && css_text[i + 1] == '/')) : (i += 1) {}
            if (i + 1 < css_text.len) {
                i += 1;
            } else {
                break;
            }
            continue;
        }
        if (c == '"' || c == '\'') {
            in_q = c;
        } else if (c == ';' || c == '{' || c == '}') {
            bad_str_in_last_decl = false;
        }
    }
    return bad_str_in_last_decl;
}

pub enum ViewportUnitKind {
    None,
    Vw,
    Vh,
    Vi,
    Vb,
    Vmin,
    Vmax,
}

pub struct ViewportLengthResult {
    value: f64 = 0.0;
    kind: ViewportUnitKind = ViewportUnitKind.None;
}

fn parseViewportLength(raw: []const u8): ViewportLengthResult? {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len < 3) return null;
    let num_end: usize = 0;
    if (s[0] == '-' || s[0] == '+') {
        num_end = 1;
    }
    let saw_digit = false;
    while (num_end < s.len) {
        const c = s[num_end];
        if (c >= '0' && c <= '9') {
            saw_digit = true;
            num_end += 1;
        } else if (c == '.') {
            num_end += 1;
        } else {
            break;
        }
    }
    if (!saw_digit || num_end >= s.len) return null;
    const val = std.fmt.parseFloat(f64, s[0..num_end]) catch return null;
    const u = std.mem.trim(u8, s[num_end..], " \t\r\n");
    if (u.len < 2 || u.len > 5) return null;
    let kind = ViewportUnitKind.None;
    if (std.ascii.eqlIgnoreCase(u, "vw") || std.ascii.eqlIgnoreCase(u, "svw") || std.ascii.eqlIgnoreCase(u, "lvw") || std.ascii.eqlIgnoreCase(u, "dvw")) {
        kind = ViewportUnitKind.Vw;
    } else if (std.ascii.eqlIgnoreCase(u, "vh") || std.ascii.eqlIgnoreCase(u, "svh") || std.ascii.eqlIgnoreCase(u, "lvh") || std.ascii.eqlIgnoreCase(u, "dvh")) {
        kind = ViewportUnitKind.Vh;
    } else if (std.ascii.eqlIgnoreCase(u, "vi") || std.ascii.eqlIgnoreCase(u, "svi") || std.ascii.eqlIgnoreCase(u, "lvi") || std.ascii.eqlIgnoreCase(u, "dvi")) {
        kind = ViewportUnitKind.Vi;
    } else if (std.ascii.eqlIgnoreCase(u, "vb") || std.ascii.eqlIgnoreCase(u, "svb") || std.ascii.eqlIgnoreCase(u, "lvb") || std.ascii.eqlIgnoreCase(u, "dvb")) {
        kind = ViewportUnitKind.Vb;
    } else if (std.ascii.eqlIgnoreCase(u, "vmin") || std.ascii.eqlIgnoreCase(u, "svmin") || std.ascii.eqlIgnoreCase(u, "lvmin") || std.ascii.eqlIgnoreCase(u, "dvmin")) {
        kind = ViewportUnitKind.Vmin;
    } else if (std.ascii.eqlIgnoreCase(u, "vmax") || std.ascii.eqlIgnoreCase(u, "svmax") || std.ascii.eqlIgnoreCase(u, "lvmax") || std.ascii.eqlIgnoreCase(u, "dvmax")) {
        kind = ViewportUnitKind.Vmax;
    } else {
        return null;
    }
    return ViewportLengthResult { value: val, kind: kind };
}

fn resolveViewportUnitPx(val: f64, kind: ViewportUnitKind, viewport_w: f32, viewport_h: f32, is_vertical: bool): f64 {
    const vw: f64 = @as(f64, if (std.math.isFinite(viewport_w) && viewport_w > 0.0) viewport_w else 800.0);
    const vh: f64 = @as(f64, if (std.math.isFinite(viewport_h) && viewport_h > 0.0) viewport_h else 600.0);
    return switch (kind) {
        .Vw => (val / 100.0) * vw,
        .Vh => (val / 100.0) * vh,
        .Vi => (val / 100.0) * (if (is_vertical) vh else vw),
        .Vb => (val / 100.0) * (if (is_vertical) vw else vh),
        .Vmin => (val / 100.0) * (if (vw < vh) vw else vh),
        .Vmax => (val / 100.0) * (if (vw > vh) vw else vh),
        .None => val,
    };
}

pub struct LengthPercentageOrAuto {
    is_auto: bool = false;
    is_none: bool = false;
    is_calc: bool = false;
    intrinsic: IntrinsicSizeKeyword = IntrinsicSizeKeyword.None;
    calc_expr: []const u8 = "";
    length: CssLength = CssLength { value: 0.0, unit: CssUnit.Px };
    vp_unit: ViewportUnitKind = ViewportUnitKind.None;
    has_anim_mix: bool = false;
    anim_px: f32 = 0.0;
    anim_pct: f32 = 0.0;

    fn isIntrinsic(): bool {
        return _.intrinsic != IntrinsicSizeKeyword.None;
    }

    static fn minContentVal(): LengthPercentageOrAuto {
        return LengthPercentageOrAuto { intrinsic: IntrinsicSizeKeyword.MinContent };
    }

    static fn maxContentVal(): LengthPercentageOrAuto {
        return LengthPercentageOrAuto { intrinsic: IntrinsicSizeKeyword.MaxContent };
    }

    static fn fitContentVal(): LengthPercentageOrAuto {
        return LengthPercentageOrAuto { intrinsic: IntrinsicSizeKeyword.FitContent };
    }

    static fn stretchVal(): LengthPercentageOrAuto {
        return LengthPercentageOrAuto { intrinsic: IntrinsicSizeKeyword.Stretch };
    }

    static fn zeroPx(): LengthPercentageOrAuto {
        return LengthPercentageOrAuto {
            is_auto: false,
            length: CssLength.px(0.0),
        };
    }

    static fn autoVal(): LengthPercentageOrAuto {
        return LengthPercentageOrAuto {
            is_auto: true,
        };
    }

    static fn noneVal(): LengthPercentageOrAuto {
        return LengthPercentageOrAuto {
            is_none: true,
        };
    }

    static fn px(v: f32): LengthPercentageOrAuto {
        return LengthPercentageOrAuto {
            is_auto: false,
            length: CssLength.px(@as(f64, v)),
        };
    }

    static fn em(v: f32): LengthPercentageOrAuto {
        return LengthPercentageOrAuto {
            is_auto: false,
            length: CssLength { value: @as(f64, v), unit: CssUnit.Em },
        };
    }

    static fn extractAnchorFallback(raw: []const u8): StringSlice? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        let inner: []const u8 = "";
        if (std.ascii.startsWithIgnoreCase(s, "anchor-size(") && s.len > 12 && s[s.len - 1] == ')') {
            inner = s[12 .. s.len - 1];
        } else if (std.ascii.startsWithIgnoreCase(s, "anchor(") && s.len > 7 && s[s.len - 1] == ')') {
            inner = s[7 .. s.len - 1];
        } else {
            return null;
        }

        let depth: i32 = 0;
        let last_comma: usize = 0;
        let found_comma = false;
        let i: usize = 0;
        while (i < inner.len) : (i += 1) {
            const c = inner[i];
            if (c == '(') {
                depth += 1;
            } else if (c == ')') {
                depth -= 1;
            } else if (c == ',' && depth == 0) {
                last_comma = i;
                found_comma = true;
            }
        }

        if (found_comma && last_comma + 1 < inner.len) {
            const fallback = std.mem.trim(u8, inner[last_comma + 1 ..], " \t\r\n");
            if (fallback.len > 0) {
                return fallback;
            }
        }
        return null;
    }

    static fn substituteAnchorFallbacks(expr: []const u8, out_buf: []u8): []const u8 {
        let in_idx: usize = 0;
        let out_idx: usize = 0;
        while (in_idx < expr.len) {
            let anchor_kind: usize = 0;
            if (in_idx + 12 <= expr.len && std.ascii.eqlIgnoreCase(expr[in_idx .. in_idx + 12], "anchor-size(")) {
                anchor_kind = 2;
            } else if (in_idx + 7 <= expr.len && std.ascii.eqlIgnoreCase(expr[in_idx .. in_idx + 7], "anchor(")) {
                anchor_kind = 1;
            }

            if (anchor_kind > 0) {
                const open_paren = if (anchor_kind == 2) in_idx + 11 else in_idx + 6;
                let depth: i32 = 1;
                let close_paren = open_paren + 1;
                let last_comma: usize = 0;
                let found_comma = false;
                while (close_paren < expr.len && depth > 0) : (close_paren += 1) {
                    const ch = expr[close_paren];
                    if (ch == '(') {
                        depth += 1;
                    } else if (ch == ')') {
                        depth -= 1;
                        if (depth == 0) break;
                    } else if (ch == ',' && depth == 1) {
                        last_comma = close_paren;
                        found_comma = true;
                    }
                }

                if (depth == 0) {
                    let fallback: []const u8 = "0px";
                    if (found_comma && last_comma + 1 < close_paren) {
                        const trimmed_fb = std.mem.trim(u8, expr[last_comma + 1 .. close_paren], " \t\r\n");
                        if (trimmed_fb.len > 0) {
                            fallback = trimmed_fb;
                        }
                    }
                    let fi: usize = 0;
                    while (fi < fallback.len) : (fi += 1) {
                        if (out_idx < out_buf.len) {
                            out_buf[out_idx] = fallback[fi];
                            out_idx += 1;
                        }
                    }
                    in_idx = close_paren + 1;
                    continue;
                }
            }

            if (out_idx < out_buf.len) {
                out_buf[out_idx] = expr[in_idx];
                out_idx += 1;
            }
            in_idx += 1;
        }
        return out_buf[0..out_idx];
    }

    static fn parse(raw: []const u8): LengthPercentageOrAuto? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (s.len == 0) return null;
        if (std.ascii.eqlIgnoreCase(s, "auto")) {
            return LengthPercentageOrAuto.autoVal();
        }
        if (std.ascii.eqlIgnoreCase(s, "none")) {
            return LengthPercentageOrAuto.noneVal();
        }
        if (std.ascii.eqlIgnoreCase(s, "min-content") || std.ascii.eqlIgnoreCase(s, "-webkit-min-content") || std.ascii.eqlIgnoreCase(s, "-moz-min-content")) {
            return LengthPercentageOrAuto.minContentVal();
        }
        if (std.ascii.eqlIgnoreCase(s, "max-content") || std.ascii.eqlIgnoreCase(s, "-webkit-max-content") || std.ascii.eqlIgnoreCase(s, "-moz-max-content")) {
            return LengthPercentageOrAuto.maxContentVal();
        }
        if (std.ascii.eqlIgnoreCase(s, "fit-content") || std.ascii.eqlIgnoreCase(s, "-webkit-fit-content") || std.ascii.eqlIgnoreCase(s, "-moz-fit-content")) {
            return LengthPercentageOrAuto.fitContentVal();
        }
        if (std.ascii.eqlIgnoreCase(s, "stretch") || std.ascii.eqlIgnoreCase(s, "-webkit-fill-available") || std.ascii.eqlIgnoreCase(s, "-moz-available") || std.ascii.eqlIgnoreCase(s, "fill-available")) {
            return LengthPercentageOrAuto.stretchVal();
        }
        if (std.ascii.startsWithIgnoreCase(s, "calc-size(") && s.len >= 12 && s[s.len - 1] == ')') {
            return LengthPercentageOrAuto {
                is_calc: true,
                calc_expr: s,
            };
        }
        if (std.ascii.startsWithIgnoreCase(s, "calc(") ||
            std.ascii.startsWithIgnoreCase(s, "min(") ||
            std.ascii.startsWithIgnoreCase(s, "max(") ||
            std.ascii.startsWithIgnoreCase(s, "clamp(") ||
            std.ascii.startsWithIgnoreCase(s, "hypot(") ||
            std.ascii.startsWithIgnoreCase(s, "pow(") ||
            std.ascii.startsWithIgnoreCase(s, "sqrt(") ||
            std.ascii.startsWithIgnoreCase(s, "abs(") ||
            std.ascii.startsWithIgnoreCase(s, "sign(") ||
            std.ascii.startsWithIgnoreCase(s, "round(") ||
            std.ascii.startsWithIgnoreCase(s, "mod(") ||
            std.ascii.startsWithIgnoreCase(s, "rem("))
        {
            return LengthPercentageOrAuto {
                is_calc: true,
                calc_expr: s,
            };
        }
        if (std.ascii.startsWithIgnoreCase(s, "anchor(") || std.ascii.startsWithIgnoreCase(s, "anchor-size(")) {
            if (fb := LengthPercentageOrAuto.extractAnchorFallback(s)) {
                return LengthPercentageOrAuto.parse(fb);
            }
            return LengthPercentageOrAuto.zeroPx();
        }
        if (s.len > 1 && s[0] == '-') {
            if (p := LengthPercentageOrAuto.parse(s[1..])) {
                let neg_p = p;
                neg_p.length.value = 0.0 - neg_p.length.value;
                return neg_p;
            }
        }
        if (len_v := CssLength.parse(s)) {
            return LengthPercentageOrAuto {
                is_auto: false,
                length: len_v,
            };
        }
        if (len_v := LengthPercentageOrAuto.parseSciCssLength(s)) {
            return LengthPercentageOrAuto {
                is_auto: false,
                length: len_v,
            };
        }
        if (vp := parseViewportLength(s)) {
            return LengthPercentageOrAuto {
                is_auto: false,
                length: CssLength.px(vp.value),
                vp_unit: vp.kind,
            };
        }
        if (s.len > 4 && std.ascii.endsWithIgnoreCase(s, "rcap")) {
            const num_s = std.mem.trim(u8, s[0 .. s.len - 4], " \t\r\n");
            if (v := std.fmt.parseFloat(f32, num_s) catch null) {
                return LengthPercentageOrAuto {
                    is_auto: false,
                    length: CssLength { value: v * 0.8, unit: CssUnit.Rem },
                };
            }
        }
        if (s.len > 3 && std.ascii.endsWithIgnoreCase(s, "cap")) {
            const num_s = std.mem.trim(u8, s[0 .. s.len - 3], " \t\r\n");
            if (v := std.fmt.parseFloat(f32, num_s) catch null) {
                return LengthPercentageOrAuto {
                    is_auto: false,
                    length: CssLength { value: v * 0.8, unit: CssUnit.Em },
                };
            }
        }
        if (s.len > 3 && (std.ascii.endsWithIgnoreCase(s, "rex") || std.ascii.endsWithIgnoreCase(s, "rch"))) {
            const num_s = std.mem.trim(u8, s[0 .. s.len - 3], " \t\r\n");
            if (v := std.fmt.parseFloat(f32, num_s) catch null) {
                return LengthPercentageOrAuto {
                    is_auto: false,
                    length: CssLength { value: v * 0.5, unit: CssUnit.Rem },
                };
            }
        }
        if (s.len > 3 && std.ascii.endsWithIgnoreCase(s, "rlh")) {
            const num_s = std.mem.trim(u8, s[0 .. s.len - 3], " \t\r\n");
            if (v := std.fmt.parseFloat(f32, num_s) catch null) {
                return LengthPercentageOrAuto {
                    is_auto: false,
                    length: CssLength { value: v, unit: CssUnit.Rem },
                };
            }
        }
        if (s.len > 2 && std.ascii.endsWithIgnoreCase(s, "lh") && !std.ascii.isAlphabetic(s[s.len - 3])) {
            const num_s = std.mem.trim(u8, s[0 .. s.len - 2], " \t\r\n");
            if (v := std.fmt.parseFloat(f32, num_s) catch null) {
                return LengthPercentageOrAuto {
                    is_auto: false,
                    length: CssLength { value: v * 1.2, unit: CssUnit.Em },
                };
            }
        }
        if (s.len > 3 && std.ascii.endsWithIgnoreCase(s, "ric") && !std.ascii.isAlphabetic(s[s.len - 4])) {
            const num_s = std.mem.trim(u8, s[0 .. s.len - 3], " \t\r\n");
            if (v := std.fmt.parseFloat(f32, num_s) catch null) {
                return LengthPercentageOrAuto {
                    is_auto: false,
                    length: CssLength { value: v, unit: CssUnit.Rem },
                };
            }
        }
        if (s.len > 2 && std.ascii.endsWithIgnoreCase(s, "ic") && !std.ascii.isAlphabetic(s[s.len - 3])) {
            const num_s = std.mem.trim(u8, s[0 .. s.len - 2], " \t\r\n");
            if (v := std.fmt.parseFloat(f32, num_s) catch null) {
                return LengthPercentageOrAuto {
                    is_auto: false,
                    length: CssLength { value: v, unit: CssUnit.Em },
                };
            }
        }
        return null;
    }

    static fn parseSciCssLength(s: []const u8): CssLength? {
        if (s.len < 3) return null;
        let i: usize = 0;
        if (s[i] == '+' || s[i] == '-') i += 1;
        let has_digit = false;
        let has_dot = false;
        while (i < s.len) : (i += 1) {
            if (s[i] >= '0' && s[i] <= '9') {
                has_digit = true;
            } else if (s[i] == '.' && !has_dot) {
                has_dot = true;
            } else {
                break;
            }
        }
        if (!has_digit || i >= s.len) return null;
        if (s[i] != 'e' && s[i] != 'E') return null;
        let exp_i = i + 1;
        if (exp_i < s.len && (s[exp_i] == '+' || s[exp_i] == '-')) exp_i += 1;
        let has_exp_digit = false;
        while (exp_i < s.len && s[exp_i] >= '0' && s[exp_i] <= '9') : (exp_i += 1) {
            has_exp_digit = true;
        }
        if (!has_exp_digit) return null;
        const num_s = s[0..exp_i];
        const unit_s = std.mem.trim(u8, s[exp_i..], " \t\r\n");
        if (unit_s.len == 0 || unit_s.len > 30) return null;
        const val = std.fmt.parseFloat(f32, num_s) catch return null;
        let buf: [32]u8 = std.mem.zeroes([32]u8);
        buf[0] = '1';
        @memcpy(buf[1 .. 1 + unit_s.len], unit_s);
        if (base := CssLength.parse(buf[0 .. 1 + unit_s.len])) {
            return CssLength { value: val, unit: base.unit };
        }
        return null;
    }

    static fn evalCalcPx(
        expr: []const u8,
        parent_px: f32,
        element_font_px: f32,
        root_font_px: f32,
        viewport_w: f32,
        viewport_h: f32,
    ): f64? {
        return LengthPercentageOrAuto.evalCalcPxWithWritingMode(expr, parent_px, element_font_px, root_font_px, viewport_w, viewport_h, false);
    }

    static fn evalCalcPxWithWritingMode(
        expr: []const u8,
        parent_px: f32,
        element_font_px: f32,
        root_font_px: f32,
        viewport_w: f32,
        viewport_h: f32,
        is_vertical: bool,
    ): f64? {
        const s = std.mem.trim(u8, expr, " \t\r\n");
        if (s.len == 0) return null;
        let parser = CalcEvalParser {
            src: s,
            pos: 0,
            parent_px: parent_px,
            element_font_px: element_font_px,
            root_font_px: root_font_px,
            viewport_w: viewport_w,
            viewport_h: viewport_h,
            is_vertical: is_vertical,
            depth: 0,
        };
        const res = parser.parseExpr();
        if (res == null) return null;
        parser.skipWs();
        if (parser.pos != parser.src.len) return null;
        return res;
    }

    fn resolvePx(
        parent_px: f32,
        element_font_px: f32,
        root_font_px: f32,
        viewport_w: f32,
        viewport_h: f32,
    ): f32 {
        return _.resolvePxWithWritingMode(parent_px, element_font_px, root_font_px, viewport_w, viewport_h, false);
    }

    fn resolvePxWithWritingMode(
        parent_px: f32,
        element_font_px: f32,
        root_font_px: f32,
        viewport_w: f32,
        viewport_h: f32,
        is_vertical: bool,
    ): f32 {
        if (_.is_auto || _.is_none || _.isIntrinsic()) {
            return 0.0;
        }
        if (_.has_anim_mix) {
            return _.anim_px + (_.anim_pct / 100.0) * parent_px;
        }
        if (_.is_calc) {
            let expr = _.calc_expr;
            if (expr.len >= 12 && std.ascii.startsWithIgnoreCase(expr, "calc-size(")) {
                return 0.0;
            }
            let buf: [512]u8 = std.mem.zeroes([512]u8);
            if (std.mem.indexOf(u8, expr, "anchor") != null) {
                expr = LengthPercentageOrAuto.substituteAnchorFallbacks(expr, &buf);
            }
            if (v := LengthPercentageOrAuto.evalCalcPxWithWritingMode(expr, parent_px, element_font_px, root_font_px, viewport_w, viewport_h, is_vertical)) {
                return @floatCast(v);
            }
            if (v2 := CssCalc.evalPx(expr, @as(f64, root_font_px), @as(f64, viewport_w), @as(f64, viewport_h))) {
                return @floatCast(v2);
            }
            return 0.0;
        }
        if (_.vp_unit != ViewportUnitKind.None) {
            return @floatCast(resolveViewportUnitPx(_.length.value, _.vp_unit, viewport_w, viewport_h, is_vertical));
        }
        if (_.length.unit == CssUnit.Percent) {
            const ratio: f32 = @floatCast(_.length.value / 100.0);
            return ratio * parent_px;
        }
        if (_.length.unit == CssUnit.Em) {
            const em_mult: f32 = @floatCast(_.length.value);
            return em_mult * element_font_px;
        }
        if (_.length.unit == CssUnit.Ch || _.length.unit == CssUnit.Ex) {
            const ch_mult: f32 = @floatCast(_.length.value);
            return ch_mult * element_font_px * 0.5;
        }
        const px_f64 = _.length.toPx(@as(f64, root_font_px), @as(f64, viewport_w), @as(f64, viewport_h));
        return @floatCast(px_f64);
    }
}

struct CalcEvalParser {
    src: []const u8,
    pos: usize = 0,
    parent_px: f32 = 0.0,
    element_font_px: f32 = 16.0,
    root_font_px: f32 = 16.0,
    viewport_w: f32 = 800.0,
    viewport_h: f32 = 600.0,
    is_vertical: bool = false,
    depth: u32 = 0,

    fn skipWs(*_) {
        while (_.pos < _.src.len) : (_.pos += 1) {
            const c = _.src[_.pos];
            if (c != ' ' && c != '\t' && c != '\r' && c != '\n') break;
        }
    }

    fn parseExpr(*_): f64? {
        if (_.depth > 16) return null;
        _.depth += 1;
        defer _.depth -= 1;
        const lhs_opt = _.parseMulDiv();
        if (lhs_opt == null) return null;
        let acc = lhs_opt.?;
        while (true) {
            _.skipWs();
            if (_.pos >= _.src.len) break;
            const c = _.src[_.pos];
            if (c != '+' && c != '-') break;
            _.pos += 1;
            const rhs_opt = _.parseMulDiv();
            if (rhs_opt == null) return null;
            if (c == '+') {
                acc += rhs_opt.?;
            } else {
                acc -= rhs_opt.?;
            }
        }
        return acc;
    }

    fn parseMulDiv(*_): f64? {
        const lhs_opt = _.parseUnary();
        if (lhs_opt == null) return null;
        let acc = lhs_opt.?;
        while (true) {
            _.skipWs();
            if (_.pos >= _.src.len) break;
            const c = _.src[_.pos];
            if (c != '*' && c != '/') break;
            _.pos += 1;
            const rhs_opt = _.parseUnary();
            if (rhs_opt == null) return null;
            const rhs = rhs_opt.?;
            if (c == '*') {
                acc *= rhs;
            } else {
                if (rhs == 0.0) {
                    if (acc == 0.0 || std.math.isNan(acc)) {
                        acc = std.math.nan(f64);
                    } else {
                        const acc_neg = std.math.signbit(acc);
                        const rhs_neg = std.math.signbit(rhs);
                        acc = if (acc_neg != rhs_neg) (0.0 - std.math.inf(f64)) else std.math.inf(f64);
                    }
                } else {
                    acc /= rhs;
                }
            }
        }
        return acc;
    }

    fn parseUnary(*_): f64? {
        _.skipWs();
        if (_.pos >= _.src.len) return null;
        const c = _.src[_.pos];
        if (c == '+') {
            _.pos += 1;
            return _.parseUnary();
        }
        if (c == '-') {
            _.pos += 1;
            const v_opt = _.parseUnary();
            if (v_opt == null) return null;
            const v = v_opt.?;
            return 0.0 - v;
        }
        return _.parsePrimary();
    }

    fn parsePrimary(*_): f64? {
        _.skipWs();
        if (_.pos >= _.src.len) return null;
        const c = _.src[_.pos];
        if (c == '(') {
            _.pos += 1;
            const v_opt = _.parseExpr();
            if (v_opt == null) return null;
            _.skipWs();
            if (_.pos >= _.src.len || _.src[_.pos] != ')') return null;
            _.pos += 1;
            return v_opt;
        }
        if (std.ascii.isAlphabetic(c)) {
            const start = _.pos;
            while (_.pos < _.src.len) : (_.pos += 1) {
                const ch = _.src[_.pos];
                if (!std.ascii.isAlphanumeric(ch) && ch != '-' && ch != '_') break;
            }
            const ident = _.src[start.._.pos];
            if (_.pos < _.src.len && _.src[_.pos] == '(') {
                _.pos += 1;
                return _.parseMathFunc(ident);
            }
            if (std.ascii.eqlIgnoreCase(ident, "pi")) return 3.14159265358979323846;
            if (std.ascii.eqlIgnoreCase(ident, "e")) return 2.71828182845904523536;
            if (std.ascii.eqlIgnoreCase(ident, "infinity")) return std.math.inf(f64);
            if (std.ascii.eqlIgnoreCase(ident, "nan")) return std.math.nan(f64);
            return null;
        }
        return _.parseNumberAndUnit();
    }

    fn parseMathFunc(*_, name: []const u8): f64? {
        if (std.ascii.eqlIgnoreCase(name, "calc")) {
            const v_opt = _.parseExpr();
            if (v_opt == null) return null;
            _.skipWs();
            if (_.pos >= _.src.len || _.src[_.pos] != ')') return null;
            _.pos += 1;
            return v_opt;
        }
        if (std.ascii.eqlIgnoreCase(name, "round")) {
            _.skipWs();
            let strategy: u8 = 0; // 0=nearest, 1=up, 2=down, 3=to-zero
            const saved_pos = _.pos;
            if (_.pos < _.src.len && std.ascii.isAlphabetic(_.src[_.pos])) {
                let k_end = _.pos;
                while (k_end < _.src.len) : (k_end += 1) {
                    const ch = _.src[k_end];
                    if (!std.ascii.isAlphanumeric(ch) && ch != '-') break;
                }
                const kw = _.src[_.pos..k_end];
                let is_strat = false;
                if (std.ascii.eqlIgnoreCase(kw, "nearest")) { strategy = 0; is_strat = true; }
                else if (std.ascii.eqlIgnoreCase(kw, "up")) { strategy = 1; is_strat = true; }
                else if (std.ascii.eqlIgnoreCase(kw, "down")) { strategy = 2; is_strat = true; }
                else if (std.ascii.eqlIgnoreCase(kw, "to-zero")) { strategy = 3; is_strat = true; }
                if (is_strat) {
                    _.pos = k_end;
                    _.skipWs();
                    if (_.pos < _.src.len && _.src[_.pos] == ',') {
                        _.pos += 1;
                    } else {
                        _.pos = saved_pos;
                    }
                }
            }
            const a_opt = _.parseExpr();
            if (a_opt == null) return null;
            const a = a_opt.?;
            let b: f64 = 1.0;
            _.skipWs();
            if (_.pos < _.src.len && _.src[_.pos] == ',') {
                _.pos += 1;
                const b_opt = _.parseExpr();
                if (b_opt == null) return null;
                b = b_opt.?;
            }
            _.skipWs();
            if (_.pos >= _.src.len || _.src[_.pos] != ')') return null;
            _.pos += 1;
            if (b == 0.0) return null;
            const q = a / b;
            if (strategy == 1) return @ceil(q) * b;
            if (strategy == 2) return @floor(q) * b;
            if (strategy == 3) return @trunc(q) * b;
            return @round(q) * b;
        }
        let args: [16]f64 = std.mem.zeroes([16]f64);
        let argc: usize = 0;
        while (true) {
            if (argc >= 16) return null;
            const arg_opt = _.parseExpr();
            if (arg_opt == null) return null;
            args[argc] = arg_opt.?;
            argc += 1;
            _.skipWs();
            if (_.pos >= _.src.len) return null;
            if (_.src[_.pos] == ',') {
                _.pos += 1;
                continue;
            }
            if (_.src[_.pos] == ')') {
                _.pos += 1;
                break;
            }
            return null;
        }
        if (argc == 0) return null;
        if (std.ascii.eqlIgnoreCase(name, "min")) {
            let best = args[0];
            if (std.math.isNan(best)) return std.math.nan(f64);
            let idx: usize = 1;
            while (idx < argc) : (idx += 1) {
                if (std.math.isNan(args[idx])) return std.math.nan(f64);
                if (args[idx] < best) best = args[idx];
            }
            return best;
        }
        if (std.ascii.eqlIgnoreCase(name, "max")) {
            let best = args[0];
            if (std.math.isNan(best)) return std.math.nan(f64);
            let idx: usize = 1;
            while (idx < argc) : (idx += 1) {
                if (std.math.isNan(args[idx])) return std.math.nan(f64);
                if (args[idx] > best) best = args[idx];
            }
            return best;
        }
        if (std.ascii.eqlIgnoreCase(name, "clamp")) {
            if (argc != 3) return null;
            if (std.math.isNan(args[0]) || std.math.isNan(args[1]) || std.math.isNan(args[2])) {
                return std.math.nan(f64);
            }
            let cv = args[1];
            if (cv > args[2]) cv = args[2];
            if (cv < args[0]) cv = args[0];
            return cv;
        }
        if (std.ascii.eqlIgnoreCase(name, "hypot")) {
            let sum_sq: f64 = 0.0;
            let idx: usize = 0;
            while (idx < argc) : (idx += 1) {
                if (std.math.isNan(args[idx])) return std.math.nan(f64);
                sum_sq += args[idx] * args[idx];
            }
            return std.math.sqrt(sum_sq);
        }
        if (std.ascii.eqlIgnoreCase(name, "sqrt")) {
            if (argc != 1) return null;
            if (args[0] < 0.0 || std.math.isNan(args[0])) return std.math.nan(f64);
            return std.math.sqrt(args[0]);
        }
        if (std.ascii.eqlIgnoreCase(name, "pow")) {
            if (argc != 2) return null;
            return std.math.pow(f64, args[0], args[1]);
        }
        if (std.ascii.eqlIgnoreCase(name, "abs")) {
            if (argc != 1) return null;
            const v0 = args[0];
            if (std.math.isNan(v0)) return std.math.nan(f64);
            return if (v0 < 0.0) (0.0 - v0) else v0;
        }
        if (std.ascii.eqlIgnoreCase(name, "sign")) {
            if (argc != 1) return null;
            if (std.math.isNan(args[0])) return std.math.nan(f64);
            if (args[0] > 0.0) return 1.0;
            if (args[0] < 0.0) return -1.0;
            return args[0];
        }
        if (std.ascii.eqlIgnoreCase(name, "mod")) {
            if (argc != 2) return null;
            if (args[1] == 0.0 || std.math.isNan(args[0]) || std.math.isNan(args[1])) return std.math.nan(f64);
            return args[0] - @floor(args[0] / args[1]) * args[1];
        }
        if (std.ascii.eqlIgnoreCase(name, "rem")) {
            if (argc != 2) return null;
            if (args[1] == 0.0 || std.math.isNan(args[0]) || std.math.isNan(args[1])) return std.math.nan(f64);
            return args[0] - @trunc(args[0] / args[1]) * args[1];
        }
        if (std.ascii.eqlIgnoreCase(name, "exp")) {
            if (argc != 1) return null;
            return @exp(args[0]);
        }
        if (std.ascii.eqlIgnoreCase(name, "log")) {
            if (argc == 1) {
                if (std.math.isNan(args[0]) || args[0] < 0.0) return std.math.nan(f64);
                if (args[0] == 0.0) return 0.0 - std.math.inf(f64);
                return @log(args[0]);
            }
            if (argc == 2) {
                if (std.math.isNan(args[0]) || std.math.isNan(args[1]) || args[0] < 0.0 || args[1] < 0.0 || args[1] == 1.0) return std.math.nan(f64);
                if (args[0] == 0.0) return 0.0 - std.math.inf(f64);
                if (args[1] == 0.0) return 0.0;
                return @log(args[0]) / @log(args[1]);
            }
            return null;
        }
        if (std.ascii.eqlIgnoreCase(name, "sin")) {
            if (argc != 1) return null;
            return @sin(args[0]);
        }
        if (std.ascii.eqlIgnoreCase(name, "cos")) {
            if (argc != 1) return null;
            return @cos(args[0]);
        }
        if (std.ascii.eqlIgnoreCase(name, "tan")) {
            if (argc != 1) return null;
            return @tan(args[0]);
        }
        if (std.ascii.eqlIgnoreCase(name, "asin")) {
            if (argc != 1) return null;
            return std.math.asin(args[0]);
        }
        if (std.ascii.eqlIgnoreCase(name, "acos")) {
            if (argc != 1) return null;
            return std.math.acos(args[0]);
        }
        if (std.ascii.eqlIgnoreCase(name, "atan")) {
            if (argc != 1) return null;
            return std.math.atan(args[0]);
        }
        if (std.ascii.eqlIgnoreCase(name, "atan2")) {
            if (argc != 2) return null;
            return std.math.atan2(args[0], args[1]);
        }
        return null;
    }

    fn parseNumberAndUnit(*_): f64? {
        const start = _.pos;
        let has_digit = false;
        while (_.pos < _.src.len && _.src[_.pos] >= '0' && _.src[_.pos] <= '9') : (_.pos += 1) {
            has_digit = true;
        }
        if (_.pos < _.src.len && _.src[_.pos] == '.') {
            if (_.pos + 1 < _.src.len && _.src[_.pos + 1] >= '0' && _.src[_.pos + 1] <= '9') {
                _.pos += 1;
                while (_.pos < _.src.len && _.src[_.pos] >= '0' && _.src[_.pos] <= '9') : (_.pos += 1) {
                    has_digit = true;
                }
            }
        }
        if (!has_digit) return null;
        if (_.pos < _.src.len && (_.src[_.pos] == 'e' || _.src[_.pos] == 'E')) {
            let exp_p = _.pos + 1;
            if (exp_p < _.src.len && (_.src[exp_p] == '+' || _.src[exp_p] == '-')) exp_p += 1;
            if (exp_p < _.src.len && _.src[exp_p] >= '0' && _.src[exp_p] <= '9') {
                _.pos = exp_p;
                while (_.pos < _.src.len && _.src[_.pos] >= '0' && _.src[_.pos] <= '9') : (_.pos += 1) {}
            }
        }
        const num_str = _.src[start.._.pos];
        const num = std.fmt.parseFloat(f64, num_str) catch return null;

        const unit_start = _.pos;
        if (_.pos < _.src.len && _.src[_.pos] == '%') {
            _.pos += 1;
            return (num / 100.0) * @as(f64, _.parent_px);
        }
        while (_.pos < _.src.len && std.ascii.isAlphabetic(_.src[_.pos])) : (_.pos += 1) {}
        const unit = _.src[unit_start.._.pos];
        if (unit.len == 0) return num;
        if (std.ascii.eqlIgnoreCase(unit, "px")) return num;
        if (std.ascii.eqlIgnoreCase(unit, "em")) return num * @as(f64, _.element_font_px);
        if (std.ascii.eqlIgnoreCase(unit, "rem")) return num * @as(f64, _.root_font_px);
        if (std.ascii.eqlIgnoreCase(unit, "ch") || std.ascii.eqlIgnoreCase(unit, "ex")) return num * @as(f64, _.element_font_px) * 0.5;
        if (std.ascii.eqlIgnoreCase(unit, "rch") || std.ascii.eqlIgnoreCase(unit, "rex")) return num * @as(f64, _.root_font_px) * 0.5;
        if (std.ascii.eqlIgnoreCase(unit, "cap")) return num * @as(f64, _.element_font_px) * 0.8;
        if (std.ascii.eqlIgnoreCase(unit, "rcap")) return num * @as(f64, _.root_font_px) * 0.8;
        if (std.ascii.eqlIgnoreCase(unit, "ic")) return num * @as(f64, _.element_font_px);
        if (std.ascii.eqlIgnoreCase(unit, "ric")) return num * @as(f64, _.root_font_px);
        if (std.ascii.eqlIgnoreCase(unit, "lh")) return num * @as(f64, _.element_font_px) * 1.2;
        if (std.ascii.eqlIgnoreCase(unit, "rlh")) return num * @as(f64, g_cascade_root_lh_px);
        if (std.ascii.eqlIgnoreCase(unit, "in")) return num * 96.0;
        if (std.ascii.eqlIgnoreCase(unit, "cm")) return num * (96.0 / 2.54);
        if (std.ascii.eqlIgnoreCase(unit, "mm")) return num * (96.0 / 25.4);
        if (std.ascii.eqlIgnoreCase(unit, "q")) return num * (96.0 / 101.6);
        if (std.ascii.eqlIgnoreCase(unit, "pt")) return num * (96.0 / 72.0);
        if (std.ascii.eqlIgnoreCase(unit, "pc")) return num * 16.0;
        if (std.ascii.eqlIgnoreCase(unit, "deg")) return num * (3.14159265358979323846 / 180.0);
        if (std.ascii.eqlIgnoreCase(unit, "rad")) return num;
        if (std.ascii.eqlIgnoreCase(unit, "grad")) return num * (3.14159265358979323846 / 200.0);
        if (std.ascii.eqlIgnoreCase(unit, "turn")) return num * (2.0 * 3.14159265358979323846);
        if (std.ascii.eqlIgnoreCase(unit, "s")) return num * 1000.0;
        if (std.ascii.eqlIgnoreCase(unit, "ms")) return num;
        const full_tok = _.src[start.._.pos];
        if (vp_val := parseViewportLength(full_tok)) {
            return resolveViewportUnitPx(vp_val.value, vp_val.kind, _.viewport_w, _.viewport_h, _.is_vertical);
        }
        if (len_val := CssLength.parse(full_tok)) {
            return len_val.toPx(@as(f64, _.root_font_px), @as(f64, _.viewport_w), @as(f64, _.viewport_h));
        }
        return null;
    }
}

pub enum OverflowMode {
    Visible,
    Clip,
    Hidden,
    Scroll,
    Auto,

    static fn parse(raw: []const u8): OverflowMode? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "visible")) return OverflowMode.Visible;
        if (std.ascii.eqlIgnoreCase(s, "clip")) return OverflowMode.Clip;
        if (std.ascii.eqlIgnoreCase(s, "hidden")) return OverflowMode.Hidden;
        if (std.ascii.eqlIgnoreCase(s, "scroll")) return OverflowMode.Scroll;
        if (std.ascii.eqlIgnoreCase(s, "auto")) return OverflowMode.Auto;
        return null;
    }
}

// Property slot indices for per-property 64-bit cascade weights
pub const PROP_DISPLAY: usize = 0;
pub const PROP_VISIBILITY: usize = 1;
pub const PROP_BOX_SIZING: usize = 2;
pub const PROP_POSITION: usize = 3;
pub const PROP_WIDTH: usize = 4;
pub const PROP_HEIGHT: usize = 5;
pub const PROP_MIN_WIDTH: usize = 6;
pub const PROP_MIN_HEIGHT: usize = 7;
pub const PROP_MAX_WIDTH: usize = 8;
pub const PROP_MAX_HEIGHT: usize = 9;
pub const PROP_MARGIN_TOP: usize = 10;
pub const PROP_MARGIN_RIGHT: usize = 11;
pub const PROP_MARGIN_BOTTOM: usize = 12;
pub const PROP_MARGIN_LEFT: usize = 13;
pub const PROP_PADDING_TOP: usize = 14;
pub const PROP_PADDING_RIGHT: usize = 15;
pub const PROP_PADDING_BOTTOM: usize = 16;
pub const PROP_PADDING_LEFT: usize = 17;
pub const PROP_BORDER_TOP: usize = 18;
pub const PROP_BORDER_RIGHT: usize = 19;
pub const PROP_BORDER_BOTTOM: usize = 20;
pub const PROP_BORDER_LEFT: usize = 21;
pub const PROP_TOP: usize = 22;
pub const PROP_RIGHT: usize = 23;
pub const PROP_BOTTOM: usize = 24;
pub const PROP_LEFT: usize = 25;
pub const PROP_FLEX_DIRECTION: usize = 26;
pub const PROP_JUSTIFY_CONTENT: usize = 27;
pub const PROP_ALIGN_ITEMS: usize = 28;
pub const PROP_FLEX_GROW: usize = 29;
pub const PROP_FLEX_SHRINK: usize = 30;
pub const PROP_FLEX_BASIS: usize = 31;
pub const PROP_ROW_GAP: usize = 32;
pub const PROP_COLUMN_GAP: usize = 33;
pub const PROP_FONT_SIZE: usize = 34;
pub const PROP_COLOR: usize = 35;
pub const PROP_BG_COLOR: usize = 36;
pub const PROP_OPACITY: usize = 37;
pub const PROP_Z_INDEX: usize = 38;
pub const PROP_GRID_COLS: usize = 39;
pub const PROP_BORDER_COLOR: usize = 40;
pub const PROP_BORDER_RADIUS: usize = 41;
pub const PROP_LINE_HEIGHT: usize = 42;
pub const PROP_GRID_COL_SPAN: usize = 43;
pub const PROP_BG_IMAGE: usize = 44;
pub const PROP_FONT_FAMILY: usize = 45;
pub const PROP_FONT_WEIGHT: usize = 46;
pub const PROP_OVERFLOW: usize = 47;
pub const PROP_OVERFLOW_X: usize = 47;
pub const PROP_TRANSFORM: usize = 48;
pub const PROP_BORDER_COLLAPSE: usize = 49;
pub const PROP_BORDER_SPACING: usize = 50;
pub const PROP_CAPTION_SIDE: usize = 51;
pub const PROP_TABLE_LAYOUT: usize = 52;
pub const PROP_FLOAT: usize = 53;
pub const PROP_CLEAR: usize = 54;
pub const PROP_ACCENT_COLOR: usize = 55;
pub const PROP_FLEX_WRAP: usize = 56;
pub const PROP_CLIP: usize = 57;
pub const PROP_CLIP_PATH: usize = 58;
pub const PROP_OUTLINE_WIDTH: usize = 59;
pub const PROP_OUTLINE_COLOR: usize = 60;
pub const PROP_OUTLINE_STYLE: usize = 61;
pub const PROP_OUTLINE_OFFSET: usize = 62;
pub const PROP_BORDER_TOP_COLOR: usize = 63;
pub const PROP_BORDER_RIGHT_COLOR: usize = 64;
pub const PROP_BORDER_BOTTOM_COLOR: usize = 65;
pub const PROP_BORDER_LEFT_COLOR: usize = 66;
pub const PROP_BORDER_TL_RADIUS: usize = 67;
pub const PROP_BORDER_TR_RADIUS: usize = 68;
pub const PROP_BORDER_BR_RADIUS: usize = 69;
pub const PROP_BORDER_BL_RADIUS: usize = 70;
pub const PROP_CORNER_SHAPE: usize = 71;
pub const PROP_BOX_SHADOW: usize = 72;
pub const PROP_OVERFLOW_Y: usize = 73;
pub const PROP_GRID_ROWS: usize = 74;
pub const PROP_GRID_COL_START: usize = 75;
pub const PROP_GRID_COL_END: usize = 76;
pub const PROP_GRID_ROW_START: usize = 77;
pub const PROP_GRID_ROW_END: usize = 78;
pub const PROP_VERTICAL_ALIGN: usize = 79;
pub const PROP_WHITE_SPACE: usize = 80;
pub const PROP_BOX_ORIENT: usize = 81;
pub const PROP_LINE_CLAMP: usize = 82;
pub const PROP_CONTAINER_TYPE: usize = 83;
pub const PROP_CONTAINER_NAME: usize = 84;
pub const PROP_TEXT_FILL_COLOR: usize = 85;
pub const PROP_TEXT_DECORATION: usize = 86;
pub const PROP_BG_CLIP: usize = 87;
pub const PROP_BG_SIZE: usize = 88;
pub const PROP_CARET_COLOR: usize = 89;
pub const PROP_POINTER_EVENTS: usize = 90;
pub const PROP_ISOLATION: usize = 91;
pub const PROP_TEXT_DECORATION_COLOR: usize = 92;
pub const PROP_TEXT_DECORATION_THICKNESS: usize = 93;
pub const PROP_TEXT_UNDERLINE_OFFSET: usize = 94;
pub const PROP_COLOR_SCHEME: usize = 95;
pub const PROP_BREAK_BEFORE: usize = 96;
pub const PROP_BREAK_AFTER: usize = 97;
pub const PROP_BREAK_INSIDE: usize = 98;
pub const PROP_DIRECTION: usize = 99;
pub const PROP_UNICODE_BIDI: usize = 100;
pub const PROP_OBJECT_FIT: usize = 101;
pub const PROP_OBJECT_POS: usize = 102;
pub const PROP_BG_POS: usize = 103;
pub const PROP_OBJECT_VIEW_BOX: usize = 104;
pub const PROP_BG_REPEAT: usize = 105;
pub const PROP_CONTAIN: usize = 106;
pub const PROP_ALIGN_SELF: usize = 107;
pub enum WritingMode {
    HorizontalTb,
    VerticalRl,
    VerticalLr,
    SidewaysRl,
    SidewaysLr;

    fn isVertical(): bool {
        return _ != WritingMode.HorizontalTb;
    }
}

pub const PROP_ASPECT_RATIO: usize = 108;
pub const PROP_WRITING_MODE: usize = 109;
pub const PROP_COLUMN_COUNT: usize = 110;
pub const PROP_COUNTER_RESET: usize = 111;
pub const PROP_COUNTER_INCREMENT: usize = 112;
pub const PROP_COUNTER_SET: usize = 113;
pub const PROP_ALIGN_CONTENT: usize = 114;
pub const PROP_JUSTIFY_ITEMS: usize = 115;
pub const PROP_JUSTIFY_SELF: usize = 116;
pub const PROP_OVERFLOW_WRAP: usize = 117;
pub const PROP_TEXT_TRANSFORM: usize = 118;
pub const PROP_OVERFLOW_BLOCK: usize = 119;
pub const PROP_OVERFLOW_INLINE: usize = 120;
fn isPureCustomIdent(s: []const u8): bool {
    if (s.len == 0 || std.ascii.eqlIgnoreCase(s, "auto") || std.ascii.eqlIgnoreCase(s, "span")) return false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == ' ' || c == '\t' || c == '/' || c == '(' || c == ')') return false;
    }
    if ((std.fmt.parseInt(i32, s, 10) catch null) != null) return false;
    return true;
}

pub const PROP_GRID_ROW_SPAN: usize = 121;
pub const PROP_GRID_TEMPLATE_AREAS: usize = 122;
pub const PROP_GRID_AUTO_COLS: usize = 123;
pub const PROP_GRID_AUTO_ROWS: usize = 124;
pub const PROP_GRID_AREA: usize = 125;
pub const PROP_GRID_AUTO_FLOW: usize = 126;
pub const PROP_LIST_STYLE_TYPE: usize = 127;
pub const PROP_LIST_STYLE_POSITION: usize = 128;
pub const PROP_ORDER: usize = 129;
pub const PROP_ANIMATION_NAME: usize = 130;
pub const PROP_ANIMATION_DURATION: usize = 131;
pub const PROP_ANIMATION_DELAY: usize = 132;
pub const PROP_SCROLLBAR_WIDTH: usize = 133;
pub const PROP_SCROLLBAR_GUTTER: usize = 134;
pub const PROP_SCROLLBAR_COLOR: usize = 135;
pub const PROP_TAB_SIZE: usize = 136;
pub const PROP_SVG_CX: usize = 137;
pub const PROP_SVG_CY: usize = 138;
pub const PROP_SVG_R: usize = 139;
pub const PROP_SVG_RX: usize = 140;
pub const PROP_SVG_RY: usize = 141;
pub const PROP_SVG_X: usize = 142;
pub const PROP_SVG_Y: usize = 143;
pub const PROP_SVG_STROKE_WIDTH: usize = 144;
pub const PROP_CONTENT: usize = 145;
pub const PROP_ANIMATION_TIMING_FUNCTION: usize = 146;
pub const PROP_ANIMATION_FILL_MODE: usize = 147;
pub const PROP_LIST_STYLE_IMAGE: usize = 148;
pub const PROP_QUOTES: usize = 149;
pub const PROP_ZOOM: usize = 150;
pub const PROP_FILTER: usize = 151;
pub const PROP_TEXT_ALIGN: usize = 152;
pub const PROP_MASK_IMAGE: usize = 153;
pub const PROP_MASK_MODE: usize = 154;
pub const PROP_MASK_POSITION: usize = 155;
pub const PROP_MASK_SIZE: usize = 156;
pub const PROP_MASK_REPEAT: usize = 157;
pub const PROP_MASK_COMPOSITE: usize = 158;
pub const PROP_MASK_CLIP: usize = 159;
pub const PROP_BACKDROP_FILTER: usize = 160;
pub const PROP_LINE_BREAK: usize = 161;
pub const PROP_BORDER_TOP_STYLE: usize = 162;
pub const PROP_BORDER_RIGHT_STYLE: usize = 163;
pub const PROP_BORDER_BOTTOM_STYLE: usize = 164;
pub const PROP_BORDER_LEFT_STYLE: usize = 165;
pub const PROP_EMPTY_CELLS: usize = 166;
pub const PROP_BG_ATTACHMENT: usize = 167;
pub const PROP_RUBY_POSITION: usize = 168;
pub const PROP_WORD_SPACING: usize = 169;
pub const PROP_TEXT_ORIENTATION: usize = 170;
pub const TOTAL_PROP_SLOTS: usize = 171;

struct ParsedBorderWidth {
    value: f32 = 3.0;
    unit: u8 = 0; // 0=px, 1=em, 2=ex, 3=ch
}

struct ParsedBorderShorthand {
    width: ParsedBorderWidth = ParsedBorderWidth { value: 3.0, unit: 0 };
    style: u8 = 0;
    has_color: bool = false;
    color: CssColor = CssColor.rgb(0, 0, 0);
    has_light_dark: bool = false;
    light_color: CssColor = CssColor.rgb(0, 0, 0);
    dark_color: CssColor = CssColor.rgb(0, 0, 0);
}

fn resolveRawBorderWidth(raw: f32, unit: u8, font_size_px: f32): f32 {
    if (!std.math.isFinite(raw) || raw <= 0.0) return 0.0;
    if (unit == 1) return raw * font_size_px;
    if (unit == 2) return raw * font_size_px * 0.5;
    if (unit == 3) return raw * font_size_px * 0.5;
    return raw;
}

fn parseBorderStyleKeyword(tok: []const u8): u8? {
    if (std.ascii.eqlIgnoreCase(tok, "none")) return 0;
    if (std.ascii.eqlIgnoreCase(tok, "hidden")) return 2;
    if (std.ascii.eqlIgnoreCase(tok, "solid") ||
        std.ascii.eqlIgnoreCase(tok, "dashed") ||
        std.ascii.eqlIgnoreCase(tok, "dotted") ||
        std.ascii.eqlIgnoreCase(tok, "double") ||
        std.ascii.eqlIgnoreCase(tok, "groove") ||
        std.ascii.eqlIgnoreCase(tok, "ridge") ||
        std.ascii.eqlIgnoreCase(tok, "inset") ||
        std.ascii.eqlIgnoreCase(tok, "outset"))
    {
        return 1;
    }
    return null;
}

fn parseSingleBorderWidth(tok: []const u8, root_font_px: f32): ParsedBorderWidth? {
    if (std.ascii.eqlIgnoreCase(tok, "thin")) return ParsedBorderWidth { value: 1.0, unit: 0 };
    if (std.ascii.eqlIgnoreCase(tok, "medium")) return ParsedBorderWidth { value: 3.0, unit: 0 };
    if (std.ascii.eqlIgnoreCase(tok, "thick")) return ParsedBorderWidth { value: 5.0, unit: 0 };
    if (len_v := CssLength.parse(tok)) {
        if (!std.math.isFinite(len_v.value) || len_v.value < 0.0) return null;
        if (len_v.unit == CssUnit.Percent) return null;
        if (len_v.unit == CssUnit.Unitless && len_v.value != 0.0) return null;
        if (len_v.unit == CssUnit.Em) return ParsedBorderWidth { value: @floatCast(len_v.value), unit: 1 };
        if (len_v.unit == CssUnit.Ex) return ParsedBorderWidth { value: @floatCast(len_v.value), unit: 2 };
        if (len_v.unit == CssUnit.Ch) return ParsedBorderWidth { value: @floatCast(len_v.value), unit: 3 };
        const px: f32 = @floatCast(len_v.toPx(@as(f64, root_font_px), @as(f64, g_cascade_viewport_w), @as(f64, g_cascade_viewport_h)));
        if (!std.math.isFinite(px) || px < 0.0) return null;
        return ParsedBorderWidth { value: px, unit: 0 };
    }
    if (vp := parseViewportLength(tok)) {
        const px: f32 = @floatCast(resolveViewportUnitPx(vp.value, vp.kind, g_cascade_viewport_w, g_cascade_viewport_h, false));
        if (!std.math.isFinite(px) || px < 0.0) return null;
        return ParsedBorderWidth { value: px, unit: 0 };
    }
    return null;
}

fn parseBorderShorthand(val_str: []const u8, root_font_px: f32): ParsedBorderShorthand? {
    let out = ParsedBorderShorthand {};
    let saw_width = false;
    let saw_style = false;
    let saw_color = false;
    let tok_cnt: usize = 0;

    if (ld := parseLightDarkPairFromShorthand(val_str)) {
        out.has_light_dark = true;
        out.light_color = ld.light;
        out.dark_color = ld.dark;
        saw_color = true;
    }

    let pos: usize = 0;
    while (tok := nextCssValueToken(val_str, &pos)) {
        tok_cnt += 1;
        if (std.ascii.startsWithIgnoreCase(tok, "light-dark(")) {
            continue;
        }
        if (st := parseBorderStyleKeyword(tok)) {
            if (saw_style) return null;
            out.style = st;
            saw_style = true;
            continue;
        }
        if (bw := parseSingleBorderWidth(tok, root_font_px)) {
            if (saw_width) return null;
            out.width = bw;
            saw_width = true;
            continue;
        }
        if (c := CssColor.parse(tok)) {
            if (saw_color) return null;
            out.has_color = true;
            out.color = c;
            saw_color = true;
            continue;
        }
        // Invalid token (e.g. negative border width like -1px or unknown ident) invalidates shorthand
        return null;
    }
    if (tok_cnt == 0) return null;
    return out;
}

struct TimeCalcParser {
    src: []const u8;
    p: usize;
    fn skip(*_) {
        while (_.p < _.src.len && (_.src[_.p] == ' ' || _.src[_.p] == '\t' || _.src[_.p] == '\r' || _.src[_.p] == '\n')) : (_.p += 1) {}
    }
    fn parseE(*_): f32? {
        let l = _.parseT() ?? return null;
        while (true) {
            _.skip();
            if (_.p >= _.src.len || (_.src[_.p] != '+' && _.src[_.p] != '-')) break;
            const op = _.src[_.p];
            _.p += 1;
            const r = _.parseT() ?? return null;
            l = if (op == '+') l + r else l - r;
        }
        return l;
    }
    fn parseT(*_): f32? {
        let l = _.parseF() ?? return null;
        while (true) {
            _.skip();
            if (_.p >= _.src.len || (_.src[_.p] != '*' && _.src[_.p] != '/')) break;
            const op = _.src[_.p];
            _.p += 1;
            const r = _.parseF() ?? return null;
            if (op == '/') {
                if (r == 0.0) return null;
                l = l / r;
            } else {
                l = l * r;
            }
        }
        return l;
    }
    fn parseF(*_): f32? {
        _.skip();
        if (_.p >= _.src.len) return null;
        if (_.src[_.p] == '+') { _.p += 1; return _.parseF(); }
        if (_.src[_.p] == '-') {
            _.p += 1;
            const v = _.parseF() ?? return null;
            return -v;
        }
        if (_.src[_.p] == '(') {
            _.p += 1;
            const v = _.parseE() ?? return null;
            _.skip();
            if (_.p >= _.src.len || _.src[_.p] != ')') return null;
            _.p += 1;
            return v;
        }
        const start = _.p;
        let has_digit = false;
        while (_.p < _.src.len && _.src[_.p] >= '0' && _.src[_.p] <= '9') : (_.p += 1) { has_digit = true; }
        if (_.p < _.src.len && _.src[_.p] == '.') {
            _.p += 1;
            while (_.p < _.src.len && _.src[_.p] >= '0' && _.src[_.p] <= '9') : (_.p += 1) { has_digit = true; }
        }
        if (!has_digit) return null;
        let val = std.fmt.parseFloat(f32, _.src[start.._.p]) catch return null;
        if (_.p + 2 <= _.src.len && std.ascii.eqlIgnoreCase(_.src[_.p .. _.p + 2], "ms")) {
            _.p += 2;
            val = val / 1000.0;
        } else if (_.p < _.src.len && (_.src[_.p] == 's' || _.src[_.p] == 'S')) {
            _.p += 1;
        }
        return val;
    }
}

fn parseCssTimeSeconds(raw: []const u8): f32? {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len == 0) return null;
    if (std.mem.eql(u8, s, "0")) return 0.0;
    if (s.len >= 6 && std.ascii.startsWithIgnoreCase(s, "calc(") && s[s.len - 1] == ')') {
        const inner = std.mem.trim(u8, s[5 .. s.len - 1], " \t\r\n");
        let parser = TimeCalcParser{ src: inner, p: 0 };
        const v = parser.parseE() ?? return null;
        parser.skip();
        if (parser.p != inner.len || !std.math.isFinite(v)) return null;
        return v;
    }
    if (s.len >= 2 && std.ascii.endsWithIgnoreCase(s, "ms")) {
        const num_str = std.mem.trim(u8, s[0 .. s.len - 2], " \t\r\n");
        if (v := std.fmt.parseFloat(f32, num_str) catch null) {
            return v / 1000.0;
        }
        return null;
    }
    if (s.len >= 1 && (s[s.len - 1] == 's' || s[s.len - 1] == 'S')) {
        const num_str = std.mem.trim(u8, s[0 .. s.len - 1], " \t\r\n");
        if (v := std.fmt.parseFloat(f32, num_str) catch null) {
            return v;
        }
        return null;
    }
    return null;
}

fn isAnimationKeywordOrNumber(tok: []const u8): bool {
    if (tok.len == 0) return true;
    if (std.ascii.eqlIgnoreCase(tok, "ease") ||
        std.ascii.eqlIgnoreCase(tok, "linear") ||
        std.ascii.eqlIgnoreCase(tok, "ease-in") ||
        std.ascii.eqlIgnoreCase(tok, "ease-out") ||
        std.ascii.eqlIgnoreCase(tok, "ease-in-out") ||
        std.ascii.eqlIgnoreCase(tok, "step-start") ||
        std.ascii.eqlIgnoreCase(tok, "step-end") ||
        std.ascii.eqlIgnoreCase(tok, "normal") ||
        std.ascii.eqlIgnoreCase(tok, "reverse") ||
        std.ascii.eqlIgnoreCase(tok, "alternate") ||
        std.ascii.eqlIgnoreCase(tok, "alternate-reverse") ||
        std.ascii.eqlIgnoreCase(tok, "forwards") ||
        std.ascii.eqlIgnoreCase(tok, "backwards") ||
        std.ascii.eqlIgnoreCase(tok, "both") ||
        std.ascii.eqlIgnoreCase(tok, "running") ||
        std.ascii.eqlIgnoreCase(tok, "paused") ||
        std.ascii.eqlIgnoreCase(tok, "infinite") ||
        std.ascii.eqlIgnoreCase(tok, "none") ||
        std.ascii.startsWithIgnoreCase(tok, "cubic-bezier(") ||
        std.ascii.startsWithIgnoreCase(tok, "steps("))
    {
        return true;
    }
    if ((std.fmt.parseFloat(f32, tok) catch null) != null) return true;
    return false;
}

fn isAnimationTimingFuncToken(tok: []const u8): bool {
    if (tok.len == 0) return false;
    return std.ascii.eqlIgnoreCase(tok, "ease") ||
        std.ascii.eqlIgnoreCase(tok, "linear") ||
        std.ascii.eqlIgnoreCase(tok, "ease-in") ||
        std.ascii.eqlIgnoreCase(tok, "ease-out") ||
        std.ascii.eqlIgnoreCase(tok, "ease-in-out") ||
        std.ascii.eqlIgnoreCase(tok, "step-start") ||
        std.ascii.eqlIgnoreCase(tok, "step-end") ||
        std.ascii.startsWithIgnoreCase(tok, "cubic-bezier(") ||
        std.ascii.startsWithIgnoreCase(tok, "steps(");
}

fn decomposeLpaPxAndPct(
    lpa: LengthPercentageOrAuto,
    elem_font_px: f32,
    root_font_px: f32,
    vw: f32,
    vh: f32,
    is_vertical: bool,
    out_px: *f32,
    out_pct: *f32,
) {
    if (lpa.has_anim_mix) {
        out_px.* = lpa.anim_px;
        out_pct.* = lpa.anim_pct;
        return;
    }
    if (!lpa.is_calc && lpa.vp_unit == ViewportUnitKind.None && lpa.length.unit == CssUnit.Percent) {
        out_px.* = 0.0;
        out_pct.* = @floatCast(lpa.length.value);
        return;
    }
    if (lpa.is_calc) {
        const p0 = lpa.resolvePxWithWritingMode(0.0, elem_font_px, root_font_px, vw, vh, is_vertical);
        const p100 = lpa.resolvePxWithWritingMode(100.0, elem_font_px, root_font_px, vw, vh, is_vertical);
        out_px.* = p0;
        out_pct.* = p100 - p0;
        return;
    }
    out_px.* = lpa.resolvePxWithWritingMode(0.0, elem_font_px, root_font_px, vw, vh, is_vertical);
    out_pct.* = 0.0;
}

fn interpolateLpa(
    a: LengthPercentageOrAuto,
    b: LengthPercentageOrAuto,
    t: f32,
    elem_font_px: f32,
    root_font_px: f32,
    vw: f32,
    vh: f32,
    is_vertical: bool,
): LengthPercentageOrAuto {
    if (a.is_auto || a.is_none || a.isIntrinsic() || b.is_auto || b.is_none || b.isIntrinsic()) {
        return if (t < 0.5) a else b;
    }
    let a_px: f32 = 0.0;
    let a_pct: f32 = 0.0;
    let b_px: f32 = 0.0;
    let b_pct: f32 = 0.0;
    decomposeLpaPxAndPct(a, elem_font_px, root_font_px, vw, vh, is_vertical, &a_px, &a_pct);
    decomposeLpaPxAndPct(b, elem_font_px, root_font_px, vw, vh, is_vertical, &b_px, &b_pct);
    const out_px = a_px * (1.0 - t) + b_px * t;
    const out_pct = a_pct * (1.0 - t) + b_pct * t;
    if (out_pct == 0.0) {
        return LengthPercentageOrAuto.px(out_px);
    }
    if (out_px == 0.0) {
        return LengthPercentageOrAuto {
            is_auto: false,
            length: CssLength { value: @as(f64, out_pct), unit: CssUnit.Percent },
        };
    }
    return LengthPercentageOrAuto {
        is_auto: false,
        has_anim_mix: true,
        anim_px: out_px,
        anim_pct: out_pct,
    };
}

pub enum ObjectViewBoxKind {
    None,
    Inset,
    Rect,
    Xywh,
}

pub struct ObjectViewLen {
    val: f32 = 0.0;
    is_pct: bool = false;
    is_auto: bool = false;

    static fn parse(raw: []const u8): ObjectViewLen? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (s.len == 0) return null;
        if (std.ascii.eqlIgnoreCase(s, "auto")) {
            return ObjectViewLen { is_auto: true };
        }
        if (s[s.len - 1] == '%') {
            const p = std.fmt.parseFloat(f32, s[0 .. s.len - 1]) catch return null;
            return ObjectViewLen { val: p, is_pct: true };
        }
        const px = parseGradPxToken(s) ?? return null;
        return ObjectViewLen { val: px };
    }

    fn resolve(ref_len: f32, auto_val: f32): f32 {
        if (_.is_auto) return auto_val;
        if (_.is_pct) return (_.val / 100.0) * ref_len;
        return _.val;
    }
}

pub struct ObjectViewBoxRect {
    x: f32 = 0.0;
    y: f32 = 0.0;
    width: f32 = 0.0;
    height: f32 = 0.0;
}

pub struct ObjectViewBox {
    kind: ObjectViewBoxKind = ObjectViewBoxKind.None;
    v0: ObjectViewLen = ObjectViewLen{};
    v1: ObjectViewLen = ObjectViewLen{};
    v2: ObjectViewLen = ObjectViewLen{};
    v3: ObjectViewLen = ObjectViewLen{};

    static fn parse(raw: []const u8): ObjectViewBox? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (s.len == 0) return null;
        if (std.ascii.eqlIgnoreCase(s, "none")) {
            return ObjectViewBox { kind: ObjectViewBoxKind.None };
        }
        const open = std.mem.indexOfScalar(u8, s, '(') ?? return null;
        if (s[s.len - 1] != ')') return null;
        const fn_name = std.mem.trim(u8, s[0..open], " \t\r\n");
        const inner = std.mem.trim(u8, s[open + 1 .. s.len - 1], " \t\r\n");
        let args: [5]ObjectViewLen = [ObjectViewLen{}, ObjectViewLen{}, ObjectViewLen{}, ObjectViewLen{}, ObjectViewLen{}];
        let argc: usize = 0;
        let it = std.mem.tokenizeAny(u8, inner, " ,\t\r\n");
        while (tok := it.next()) {
            if (argc >= 5) return null;
            args[argc] = ObjectViewLen.parse(tok) ?? return null;
            argc += 1;
        }
        if (std.ascii.eqlIgnoreCase(fn_name, "inset")) {
            if (argc < 1 || argc > 4) return null;
            let k: usize = 0;
            while (k < argc) : (k += 1) {
                if (args[k].is_auto) return null;
            }
            const t = args[0];
            const r = if (argc >= 2) args[1] else t;
            const b = if (argc >= 3) args[2] else t;
            const l = if (argc >= 4) args[3] else r;
            return ObjectViewBox { kind: ObjectViewBoxKind.Inset, v0: t, v1: r, v2: b, v3: l };
        }
        if (std.ascii.eqlIgnoreCase(fn_name, "rect")) {
            if (argc != 4) return null;
            return ObjectViewBox { kind: ObjectViewBoxKind.Rect, v0: args[0], v1: args[1], v2: args[2], v3: args[3] };
        }
        if (std.ascii.eqlIgnoreCase(fn_name, "xywh")) {
            if (argc != 4) return null;
            let k: usize = 0;
            while (k < 4) : (k += 1) {
                if (args[k].is_auto) return null;
            }
            if (args[2].val < 0.0 || args[3].val < 0.0) return null;
            return ObjectViewBox { kind: ObjectViewBoxKind.Xywh, v0: args[0], v1: args[1], v2: args[2], v3: args[3] };
        }
        return null;
    }

    pub fn computeRect(nat_w: f32, nat_h: f32): ObjectViewBoxRect {
        switch (_.kind) {
            .None => return ObjectViewBoxRect { x: 0.0, y: 0.0, width: nat_w, height: nat_h },
            .Inset => {
                const t = _.v0.resolve(nat_h, 0.0);
                const r = _.v1.resolve(nat_w, 0.0);
                const b = _.v2.resolve(nat_h, 0.0);
                const l = _.v3.resolve(nat_w, 0.0);
                return ObjectViewBoxRect {
                    x: l,
                    y: t,
                    width: @max(0.0, nat_w - l - r),
                    height: @max(0.0, nat_h - t - b),
                };
            },
            .Rect => {
                const t = _.v0.resolve(nat_h, 0.0);
                const r = _.v1.resolve(nat_w, nat_w);
                const b = _.v2.resolve(nat_h, nat_h);
                const l = _.v3.resolve(nat_w, 0.0);
                return ObjectViewBoxRect {
                    x: l,
                    y: t,
                    width: @max(0.0, r - l),
                    height: @max(0.0, b - t),
                };
            },
            .Xywh => {
                const x = _.v0.resolve(nat_w, 0.0);
                const y = _.v1.resolve(nat_h, 0.0);
                const w = @max(0.0, _.v2.resolve(nat_w, 0.0));
                const h = @max(0.0, _.v3.resolve(nat_h, 0.0));
                return ObjectViewBoxRect { x: x, y: y, width: w, height: h };
            },
        }
    }
}

pub enum BgRepeatMode {
    Repeat,
    NoRepeat,
    Space,
    Round,

    static fn parseSingle(raw: []const u8): BgRepeatMode? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "repeat")) return BgRepeatMode.Repeat;
        if (std.ascii.eqlIgnoreCase(s, "no-repeat")) return BgRepeatMode.NoRepeat;
        if (std.ascii.eqlIgnoreCase(s, "space")) return BgRepeatMode.Space;
        if (std.ascii.eqlIgnoreCase(s, "round")) return BgRepeatMode.Round;
        return null;
    }
}

pub enum ObjectFit {
    Fill,
    Contain,
    Cover,
    None,
    ScaleDown,

    static fn parse(raw: []const u8): ObjectFit? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "fill")) return ObjectFit.Fill;
        if (std.ascii.eqlIgnoreCase(s, "contain")) return ObjectFit.Contain;
        if (std.ascii.eqlIgnoreCase(s, "cover")) return ObjectFit.Cover;
        if (std.ascii.eqlIgnoreCase(s, "none")) return ObjectFit.None;
        if (std.ascii.eqlIgnoreCase(s, "scale-down")) return ObjectFit.ScaleDown;
        return null;
    }
}

pub enum BgSizeKeyword {
    Auto,
    Contain,
    Cover,
}

pub struct ObjectPos {
    x_pct: f32 = 0.5;
    x_px: f32 = 0.0;
    y_pct: f32 = 0.5;
    y_px: f32 = 0.0;

    static fn parseOffsetPxOrPct(tok: []const u8, font_size_px: f32): (struct { is_pct: bool, val: f32 })? {
        const s = std.mem.trim(u8, tok, " \t\r\n");
        if (s.len == 0) return null;
        if (s[s.len - 1] == '%') {
            const v = std.fmt.parseFloat(f32, s[0 .. s.len - 1]) catch return null;
            return .{ is_pct: true, val: v / 100.0 };
        }
        if (s.len >= 3) {
            const unit3 = s[s.len - 3 ..];
            if (std.ascii.eqlIgnoreCase(unit3, "rem")) {
                const v = std.fmt.parseFloat(f32, s[0 .. s.len - 3]) catch return null;
                return .{ is_pct: false, val: v * 16.0 };
            }
        }
        if (s.len >= 2) {
            const unit2 = s[s.len - 2 ..];
            if (std.ascii.eqlIgnoreCase(unit2, "px")) {
                const v = std.fmt.parseFloat(f32, s[0 .. s.len - 2]) catch return null;
                return .{ is_pct: false, val: v };
            }
            if (std.ascii.eqlIgnoreCase(unit2, "pt")) {
                const v = std.fmt.parseFloat(f32, s[0 .. s.len - 2]) catch return null;
                return .{ is_pct: false, val: v * (96.0 / 72.0) };
            }
            if (std.ascii.eqlIgnoreCase(unit2, "pc")) {
                const v = std.fmt.parseFloat(f32, s[0 .. s.len - 2]) catch return null;
                return .{ is_pct: false, val: v * 16.0 };
            }
            if (std.ascii.eqlIgnoreCase(unit2, "in")) {
                const v = std.fmt.parseFloat(f32, s[0 .. s.len - 2]) catch return null;
                return .{ is_pct: false, val: v * 96.0 };
            }
            if (std.ascii.eqlIgnoreCase(unit2, "cm")) {
                const v = std.fmt.parseFloat(f32, s[0 .. s.len - 2]) catch return null;
                return .{ is_pct: false, val: v * (96.0 / 2.54) };
            }
            if (std.ascii.eqlIgnoreCase(unit2, "mm")) {
                const v = std.fmt.parseFloat(f32, s[0 .. s.len - 2]) catch return null;
                return .{ is_pct: false, val: v * (96.0 / 25.4) };
            }
            if (std.ascii.eqlIgnoreCase(unit2, "em")) {
                const v = std.fmt.parseFloat(f32, s[0 .. s.len - 2]) catch return null;
                return .{ is_pct: false, val: v * font_size_px };
            }
            if (std.ascii.eqlIgnoreCase(unit2, "ex") || std.ascii.eqlIgnoreCase(unit2, "ch")) {
                const v = std.fmt.parseFloat(f32, s[0 .. s.len - 2]) catch return null;
                return .{ is_pct: false, val: v * font_size_px * 0.5 };
            }
        }
        if (s.len >= 2 && (s[s.len - 1] == 'q' || s[s.len - 1] == 'Q')) {
            const v = std.fmt.parseFloat(f32, s[0 .. s.len - 1]) catch return null;
            return .{ is_pct: false, val: v * (96.0 / 101.6) };
        }
        if (v := std.fmt.parseFloat(f32, s) catch null) {
            if (v == 0.0) {
                return .{ is_pct: false, val: 0.0 };
            }
        }
        return null;
    }

    static fn parse(raw: []const u8, default_pct: f32): ObjectPos {
        return ObjectPos.parseWithFont(raw, default_pct, 16.0);
    }

    static fn parseWithFont(raw: []const u8, default_pct: f32, font_size_px: f32): ObjectPos {
        let res = ObjectPos { x_pct: default_pct, x_px: 0.0, y_pct: default_pct, y_px: 0.0 };
        let toks: [4][]const u8 = ["", "", "", ""];
        let count: usize = 0;
        let it = std.mem.tokenizeAny(u8, raw, " \t\r\n");
        while (t := it.next()) {
            if (count < 4) {
                toks[count] = t;
                count += 1;
            }
        }
        if (count == 0) return res;
        // 1-token case
        if (count == 1) {
            const t = toks[0];
            if (std.ascii.eqlIgnoreCase(t, "center")) { res.x_pct = 0.5; res.y_pct = 0.5; }
            else if (std.ascii.eqlIgnoreCase(t, "left")) { res.x_pct = 0.0; res.y_pct = 0.5; }
            else if (std.ascii.eqlIgnoreCase(t, "right")) { res.x_pct = 1.0; res.y_pct = 0.5; }
            else if (std.ascii.eqlIgnoreCase(t, "top")) { res.x_pct = 0.5; res.y_pct = 0.0; }
            else if (std.ascii.eqlIgnoreCase(t, "bottom")) { res.x_pct = 0.5; res.y_pct = 1.0; }
            else if (p := ObjectPos.parseOffsetPxOrPct(t, font_size_px)) {
                if (p.is_pct) { res.x_pct = p.val; res.x_px = 0.0; } else { res.x_pct = 0.0; res.x_px = p.val; }
                res.y_pct = 0.5; res.y_px = 0.0;
            }
            return res;
        }
        // Parse 2..4 tokens with optional edge keywords (left/right/top/bottom/center).
        // Per CSS Values / Backgrounds, `<edge-keyword> <length-percentage>` offset pairs only
        // apply in 3-value and 4-value syntax (`count >= 3`); in 2-value syntax (`left 100%`),
        // the second token is the vertical axis value.
        let has_x = false;
        let has_y = false;
        let center_on_x = false;
        let center_on_y = false;
        let i: usize = 0;
        while (i < count) : (i += 1) {
            const t = toks[i];
            if (std.ascii.eqlIgnoreCase(t, "left") || std.ascii.eqlIgnoreCase(t, "right")) {
                const is_right = std.ascii.eqlIgnoreCase(t, "right");
                let xp: f32 = if (is_right) 1.0 else 0.0;
                let xpx: f32 = 0.0;
                if (count >= 3 && i + 1 < count) {
                    if (off := ObjectPos.parseOffsetPxOrPct(toks[i + 1], font_size_px)) {
                        if (off.is_pct) {
                            xp = if (is_right) (1.0 - off.val) else off.val;
                        } else {
                            xpx = if (is_right) (-off.val) else off.val;
                        }
                        i += 1;
                    }
                }
                if (has_x && center_on_x && !has_y) {
                    res.y_pct = 0.5; res.y_px = 0.0; has_y = true; center_on_x = false;
                }
                res.x_pct = xp; res.x_px = xpx; has_x = true; center_on_x = false;
            } else if (std.ascii.eqlIgnoreCase(t, "top") || std.ascii.eqlIgnoreCase(t, "bottom")) {
                const is_bot = std.ascii.eqlIgnoreCase(t, "bottom");
                let yp: f32 = if (is_bot) 1.0 else 0.0;
                let ypx: f32 = 0.0;
                if (count >= 3 && i + 1 < count) {
                    if (off := ObjectPos.parseOffsetPxOrPct(toks[i + 1], font_size_px)) {
                        if (off.is_pct) {
                            yp = if (is_bot) (1.0 - off.val) else off.val;
                        } else {
                            ypx = if (is_bot) (-off.val) else off.val;
                        }
                        i += 1;
                    }
                }
                if (has_y && center_on_y && !has_x) {
                    res.x_pct = 0.5; res.x_px = 0.0; has_x = true; center_on_y = false;
                }
                res.y_pct = yp; res.y_px = ypx; has_y = true; center_on_y = false;
            } else if (std.ascii.eqlIgnoreCase(t, "center")) {
                if (!has_x && (i == 0 || has_y)) {
                    res.x_pct = 0.5; res.x_px = 0.0; has_x = true; center_on_x = true;
                } else {
                    res.y_pct = 0.5; res.y_px = 0.0; has_y = true; center_on_y = true;
                }
            } else if (off := ObjectPos.parseOffsetPxOrPct(t, font_size_px)) {
                if (!has_x) {
                    if (off.is_pct) { res.x_pct = off.val; res.x_px = 0.0; } else { res.x_pct = 0.0; res.x_px = off.val; }
                    has_x = true;
                } else if (!has_y) {
                    if (off.is_pct) { res.y_pct = off.val; res.y_px = 0.0; } else { res.y_pct = 0.0; res.y_px = off.val; }
                    has_y = true;
                }
            }
        }
        if (has_x && !has_y) { res.y_pct = 0.5; res.y_px = 0.0; }
        else if (has_y && !has_x) { res.x_pct = 0.5; res.x_px = 0.0; }
        return res;
    }
}

pub enum ColorScheme {
    Normal,
    Light,
    Dark,
    LightDark,

    static fn parse(raw: []const u8): ColorScheme? {
        const trimmed = std.mem.trim(u8, raw, " \t\r\n");
        if (trimmed.len == 0) return null;
        if (std.ascii.eqlIgnoreCase(trimmed, "normal")) return ColorScheme.Normal;
        let has_light = false;
        let has_dark = false;
        let it = std.mem.tokenizeAny(u8, trimmed, " \t\r\n");
        while (tok := it.next()) {
            if (std.ascii.eqlIgnoreCase(tok, "light")) {
                has_light = true;
            } else if (std.ascii.eqlIgnoreCase(tok, "dark")) {
                has_dark = true;
            }
        }
        if (has_light && has_dark) return ColorScheme.LightDark;
        if (has_dark) return ColorScheme.Dark;
        if (has_light) return ColorScheme.Light;
        return null;
    }

    fn isDarkUsed(): bool {
        return _ == ColorScheme.Dark;
    }
}

struct LightDarkPair {
    light: CssColor = CssColor.rgba(0, 0, 0, 0),
    dark: CssColor = CssColor.rgba(0, 0, 0, 0),
}

fn parseLightDarkPair(raw: []const u8): LightDarkPair? {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len < 13) return null;
    if (!std.ascii.startsWithIgnoreCase(s, "light-dark(") || s[s.len - 1] != '\)') return null;
    const inner = std.mem.trim(u8, s[11 .. s.len - 1], " \t\r\n");
    let depth: i32 = 0;
    let split_idx: usize? = null;
    let i: usize = 0;
    while (i < inner.len) : (i += 1) {
        if (inner[i] == '(') {
            depth += 1;
        } else if (inner[i] == '\)') {
            depth -= 1;
        } else if (inner[i] == ',' && depth == 0) {
            split_idx = i;
            break;
        }
    }
    if (si := split_idx) {
        const light_s = std.mem.trim(u8, inner[0..si], " \t\r\n");
        const dark_s = std.mem.trim(u8, inner[si + 1 ..], " \t\r\n");
        if (lc := CssColor.parse(light_s)) {
            if (dc := CssColor.parse(dark_s)) {
                return LightDarkPair{ light: lc, dark: dc };
            }
        }
    }
    return null;
}

fn parseSystemColorPair(raw: []const u8): LightDarkPair? {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (std.ascii.eqlIgnoreCase(s, "canvas")) {
        return LightDarkPair{ light: CssColor.rgb(255, 255, 255), dark: CssColor.rgb(18, 18, 18) };
    }
    if (std.ascii.eqlIgnoreCase(s, "canvastext")) {
        return LightDarkPair{ light: CssColor.rgb(0, 0, 0), dark: CssColor.rgb(255, 255, 255) };
    }
    if (std.ascii.eqlIgnoreCase(s, "field")) {
        return LightDarkPair{ light: CssColor.rgb(255, 255, 255), dark: CssColor.rgb(59, 59, 59) };
    }
    if (std.ascii.eqlIgnoreCase(s, "fieldtext")) {
        return LightDarkPair{ light: CssColor.rgb(0, 0, 0), dark: CssColor.rgb(255, 255, 255) };
    }
    if (std.ascii.eqlIgnoreCase(s, "buttonface")) {
        return LightDarkPair{ light: CssColor.rgb(240, 240, 240), dark: CssColor.rgb(107, 107, 107) };
    }
    if (std.ascii.eqlIgnoreCase(s, "buttontext")) {
        return LightDarkPair{ light: CssColor.rgb(0, 0, 0), dark: CssColor.rgb(255, 255, 255) };
    }
    if (std.ascii.eqlIgnoreCase(s, "linktext")) {
        return LightDarkPair{ light: CssColor.rgb(0, 0, 238), dark: CssColor.rgb(158, 158, 255) };
    }
    if (std.ascii.eqlIgnoreCase(s, "visitedtext")) {
        return LightDarkPair{ light: CssColor.rgb(85, 26, 139), dark: CssColor.rgb(208, 173, 240) };
    }
    if (std.ascii.eqlIgnoreCase(s, "activetext")) {
        return LightDarkPair{ light: CssColor.rgb(255, 0, 0), dark: CssColor.rgb(255, 102, 102) };
    }
    if (std.ascii.eqlIgnoreCase(s, "graytext")) {
        return LightDarkPair{ light: CssColor.rgb(128, 128, 128), dark: CssColor.rgb(160, 160, 160) };
    }
    return null;
}

fn parseSystemOrLightDarkPair(raw: []const u8): LightDarkPair? {
    if (ld := parseLightDarkPair(raw)) return ld;
    return parseSystemColorPair(raw);
}

fn parseLightDarkPairFromShorthand(raw: []const u8): LightDarkPair? {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (direct := parseSystemOrLightDarkPair(s)) return direct;
    let i: usize = 0;
    while (i + 11 <= s.len) : (i += 1) {
        if (std.ascii.startsWithIgnoreCase(s[i..], "light-dark(")) {
            let depth: i32 = 0;
            let j: usize = i + 10;
            while (j < s.len) : (j += 1) {
                if (s[j] == '(') {
                    depth += 1;
                } else if (s[j] == ')') {
                    depth -= 1;
                    if (depth == 0) {
                        if (ld := parseLightDarkPair(s[i .. j + 1])) return ld;
                        break;
                    }
                }
            }
        }
    }
    let pos: usize = 0;
    while (tok := nextCssValueToken(s, &pos)) {
        if (sc := parseSystemColorPair(tok)) return sc;
    }
    return null;
}

enum CqEval {
    False,
    True,
    Unknown,
}

fn isValidPositionAreaKw(kw: []const u8): bool {
    const kws: [37][]const u8 = [
        "left", "center", "right", "span-left", "span-right",
        "x-start", "x-end", "span-x-start", "span-x-end",
        "x-self-start", "x-self-end", "span-x-self-start", "span-x-self-end",
        "top", "bottom", "span-top", "span-bottom",
        "y-start", "y-end", "span-y-start", "span-y-end",
        "y-self-start", "y-self-end", "span-y-self-start", "span-y-self-end",
        "block-start", "block-end", "span-block-start", "span-block-end",
        "inline-start", "inline-end", "span-inline-start", "span-inline-end",
        "self-block-start", "self-block-end", "self-inline-start", "self-inline-end",
    ];
    for (k of kws) {
        if (std.ascii.eqlIgnoreCase(kw, k)) return true;
    }
    return std.ascii.eqlIgnoreCase(kw, "start") ||
        std.ascii.eqlIgnoreCase(kw, "end") ||
        std.ascii.eqlIgnoreCase(kw, "span-start") ||
        std.ascii.eqlIgnoreCase(kw, "span-end") ||
        std.ascii.eqlIgnoreCase(kw, "self-start") ||
        std.ascii.eqlIgnoreCase(kw, "self-end") ||
        std.ascii.eqlIgnoreCase(kw, "span-self-start") ||
        std.ascii.eqlIgnoreCase(kw, "span-self-end") ||
        std.ascii.eqlIgnoreCase(kw, "span-all") ||
        std.ascii.eqlIgnoreCase(kw, "span-self-block-start") ||
        std.ascii.eqlIgnoreCase(kw, "span-self-block-end") ||
        std.ascii.eqlIgnoreCase(kw, "span-self-inline-start") ||
        std.ascii.eqlIgnoreCase(kw, "span-self-inline-end") ||
        std.ascii.eqlIgnoreCase(kw, "any");
}

fn isValidAnchoredFallbackValue(raw: []const u8): bool {
    let it = std.mem.tokenizeAny(u8, raw, " \t\r\n");
    const t1_opt = it.next();
    if (t1_opt == null) return false;
    const t1 = t1_opt.?;
    const t2_opt = it.next();
    if (t2_opt == null) {
        return std.ascii.eqlIgnoreCase(t1, "none") ||
            std.ascii.eqlIgnoreCase(t1, "flip-block") ||
            std.ascii.eqlIgnoreCase(t1, "flip-inline") ||
            std.ascii.eqlIgnoreCase(t1, "flip-start") ||
            isValidPositionAreaKw(t1);
    }
    const t2 = t2_opt.?;
    if (it.next() != null) return false;
    if (std.ascii.eqlIgnoreCase(t1, "none") || std.ascii.eqlIgnoreCase(t2, "none")) return false;
    return isValidPositionAreaKw(t1) && isValidPositionAreaKw(t2);
}

pub enum ContainerType {
    Normal,
    Size,
    InlineSize,

    static fn parse(raw: []const u8): ContainerType? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "normal")) return ContainerType.Normal;
        if (std.ascii.eqlIgnoreCase(s, "size")) return ContainerType.Size;
        if (std.ascii.eqlIgnoreCase(s, "inline-size")) return ContainerType.InlineSize;
        return null;
    }

    fn asStr(): []const u8 {
        return switch (_) {
            .Normal => "normal",
            .Size => "size",
            .InlineSize => "inline-size",
        };
    }
}

pub struct BoxQuad {
    top: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    right: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    bottom: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    left: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
}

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
}

fn parseGradColor(tok: []const u8): CssColor? {
    const s = std.mem.trim(u8, tok, " \t\r\n");
    if (s.len == 0) return null;
    if (std.ascii.eqlIgnoreCase(s, "transparent")) {
        return CssColor.rgba(0, 0, 0, 0);
    }
    return CssColor.parse(s);
}

fn parseGradPxToken(tok: []const u8): f32? {
    const s = std.mem.trim(u8, tok, " \t\r\n");
    if (s.len == 0) return null;
    if (std.mem.eql(u8, s, "0")) return 0.0;
    if (std.ascii.endsWithIgnoreCase(s, "px") && s.len > 2) {
        return std.fmt.parseFloat(f32, s[0 .. s.len - 2]) catch null;
    }
    return std.fmt.parseFloat(f32, s) catch null;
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
            lx = lx - @floor(lx / tw) * tw;
        }
        if (_.tile_h > 0.0) {
            ly = ly - @floor(ly / th) * th;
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
                resolved_pos[si] = if (st.is_px) st.pos_val else ((st.pos_val / 100.0) * axis_len);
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
            let has_pos2 = false;
            let pos_val2: f32 = 0.0;
            let is_px2 = false;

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
                }
            }
            if (c := color_opt) {
                bg.stops[stop_idx] = BgGradientStop{
                    color: c,
                    pos_val: pos_val,
                    is_px: is_px,
                    has_pos: has_pos,
                };
                stop_idx += 1;
                if (has_pos2 && stop_idx < 16) {
                    bg.stops[stop_idx] = BgGradientStop{
                        color: c,
                        pos_val: pos_val2,
                        is_px: is_px2,
                        has_pos: true,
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
                if (p0 := pit.next()) {
                    if (v := parseGradPxToken(p0)) bg.pos_x = v;
                }
                if (p1 := pit.next()) {
                    if (v := parseGradPxToken(p1)) bg.pos_y = v;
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
pub enum MaskImageKind {
    None,
    Gradient,
    Url,
}

pub enum MaskMode {
    MatchSource,
    Alpha,
    Luminance,
}

pub enum CssMaskComposite {
    Add,
    Subtract,
    Intersect,
    Exclude,
}

pub enum MaskClip {
    BorderBox,
    PaddingBox,
    ContentBox,
}

fn parseCssMaskCompositeSingle(tok: []const u8): CssMaskComposite? {
    const t = std.mem.trim(u8, tok, " \t\r\n");
    if (std.ascii.eqlIgnoreCase(t, "add")) return CssMaskComposite.Add;
    if (std.ascii.eqlIgnoreCase(t, "subtract")) return CssMaskComposite.Subtract;
    if (std.ascii.eqlIgnoreCase(t, "intersect")) return CssMaskComposite.Intersect;
    if (std.ascii.eqlIgnoreCase(t, "exclude")) return CssMaskComposite.Exclude;
    return null;
}

fn parseMaskClipSingle(tok: []const u8): MaskClip? {
    const t = std.mem.trim(u8, tok, " \t\r\n");
    if (std.ascii.eqlIgnoreCase(t, "border-box")) return MaskClip.BorderBox;
    if (std.ascii.eqlIgnoreCase(t, "padding-box")) return MaskClip.PaddingBox;
    if (std.ascii.eqlIgnoreCase(t, "content-box")) return MaskClip.ContentBox;
    return null;
}

fn splitTopLevelCssCommas(val: []const u8, out: *[4][]const u8): usize {
    let count: usize = 0;
    let depth: i32 = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i < val.len) : (i += 1) {
        const ch = val[i];
        if (ch == '(') {
            depth += 1;
        } else if (ch == ')') {
            if (depth > 0) depth -= 1;
        } else if (ch == ',' && depth == 0) {
            if (count < 4) {
                out[count] = std.mem.trim(u8, val[start..i], " \t\r\n");
                count += 1;
            }
            start = i + 1;
        }
    }
    if (count < 4 && start <= val.len) {
        const last = std.mem.trim(u8, val[start..], " \t\r\n");
        if (last.len > 0 || count > 0) {
            out[count] = last;
            count += 1;
        }
    }
    return count;
}

pub struct MaskPosAxis {
    from_end: bool = false;
    is_percent: bool = true;
    value: f32 = 0.0;
}

struct MaskPosOffset {
    is_percent: bool = false;
    value: f32 = 0.0;
}

struct MaskPosPair {
    x: MaskPosAxis = MaskPosAxis{};
    y: MaskPosAxis = MaskPosAxis{};
}

fn parseMaskMode(val: []const u8): MaskMode? {
    let tv = std.mem.trim(u8, val, " \t\r\n");
    if (comma := std.mem.indexOfScalar(u8, tv, ',')) {
        tv = std.mem.trim(u8, tv[0..comma], " \t\r\n");
    }
    if (std.ascii.eqlIgnoreCase(tv, "luminance")) return MaskMode.Luminance;
    if (std.ascii.eqlIgnoreCase(tv, "alpha")) return MaskMode.Alpha;
    if (std.ascii.eqlIgnoreCase(tv, "match-source")) return MaskMode.MatchSource;
    return null;
}

fn parseMaskPosOffset(tok: []const u8): MaskPosOffset? {
    const t = std.mem.trim(u8, tok, " \t\r\n");
    if (t.len == 0) return null;
    if (t[t.len - 1] == '%') {
        const num = std.fmt.parseFloat(f32, t[0 .. t.len - 1]) catch return null;
        return MaskPosOffset{ is_percent: true, value: num };
    }
    if (std.ascii.endsWithIgnoreCase(t, "px")) {
        const num = std.fmt.parseFloat(f32, t[0 .. t.len - 2]) catch return null;
        return MaskPosOffset{ is_percent: false, value: num };
    }
    const num = std.fmt.parseFloat(f32, t) catch return null;
    if (num == 0.0) return MaskPosOffset{ is_percent: false, value: 0.0 };
    return null;
}

fn parseMaskPosition(val: []const u8): MaskPosPair {
    let tv = std.mem.trim(u8, val, " \t\r\n");
    if (comma := std.mem.indexOfScalar(u8, tv, ',')) {
        tv = std.mem.trim(u8, tv[0..comma], " \t\r\n");
    }
    let toks: [4][]const u8 = [""; 4];
    let n: usize = 0;
    let it = std.mem.tokenizeAny(u8, tv, " \t\r\n");
    while (tok := it.next()) {
        if (n >= 4) break;
        toks[n] = tok;
        n += 1;
    }
    let ax_x = MaskPosAxis{};
    let ax_y = MaskPosAxis{};
    let has_x = false;
    let has_y = false;
    if (n == 0) return MaskPosPair{ x: ax_x, y: ax_y };
    let i: usize = 0;
    while (i < n) : (i += 1) {
        const t = toks[i];
        if (std.ascii.eqlIgnoreCase(t, "left")) {
            ax_x = MaskPosAxis{ from_end: false, is_percent: true, value: 0.0 };
            has_x = true;
            if (i + 1 < n) {
                if (off := parseMaskPosOffset(toks[i + 1])) {
                    ax_x = MaskPosAxis{ from_end: false, is_percent: off.is_percent, value: off.value };
                    i += 1;
                }
            }
        } else if (std.ascii.eqlIgnoreCase(t, "right")) {
            ax_x = MaskPosAxis{ from_end: true, is_percent: true, value: 0.0 };
            has_x = true;
            if (i + 1 < n) {
                if (off := parseMaskPosOffset(toks[i + 1])) {
                    ax_x = MaskPosAxis{ from_end: true, is_percent: off.is_percent, value: off.value };
                    i += 1;
                }
            }
        } else if (std.ascii.eqlIgnoreCase(t, "top")) {
            ax_y = MaskPosAxis{ from_end: false, is_percent: true, value: 0.0 };
            has_y = true;
            if (i + 1 < n) {
                if (off := parseMaskPosOffset(toks[i + 1])) {
                    ax_y = MaskPosAxis{ from_end: false, is_percent: off.is_percent, value: off.value };
                    i += 1;
                }
            }
        } else if (std.ascii.eqlIgnoreCase(t, "bottom")) {
            ax_y = MaskPosAxis{ from_end: true, is_percent: true, value: 0.0 };
            has_y = true;
            if (i + 1 < n) {
                if (off := parseMaskPosOffset(toks[i + 1])) {
                    ax_y = MaskPosAxis{ from_end: true, is_percent: off.is_percent, value: off.value };
                    i += 1;
                }
            }
        } else if (std.ascii.eqlIgnoreCase(t, "center")) {
            if (i == 0 && n == 1) {
                ax_x = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
                ax_y = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
                has_x = true;
                has_y = true;
            } else if (i == 0) {
                ax_x = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
                has_x = true;
            } else {
                ax_y = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
                has_y = true;
            }
        } else if (off := parseMaskPosOffset(t)) {
            if (i == 0) {
                ax_x = MaskPosAxis{ from_end: false, is_percent: off.is_percent, value: off.value };
                has_x = true;
            } else {
                ax_y = MaskPosAxis{ from_end: false, is_percent: off.is_percent, value: off.value };
                has_y = true;
            }
        }
    }
    if (has_x && !has_y) {
        ax_y = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
    } else if (!has_x && has_y) {
        ax_x = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
    }
    return MaskPosPair{ x: ax_x, y: ax_y };
}

fn parseFilterInvert(val_str: []const u8): f32 {
    let i: usize = 0;
    while (i + 7 <= val_str.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(val_str[i .. i + 7], "invert(")) {
            let j = i + 7;
            while (j < val_str.len && val_str[j] != ')') : (j += 1) {}
            if (j >= val_str.len) return 0.0;
            const inner = std.mem.trim(u8, val_str[i + 7 .. j], " \t\r\n");
            if (inner.len == 0) return 1.0;
            if (inner[inner.len - 1] == '%') {
                const num = std.fmt.parseFloat(f32, std.mem.trim(u8, inner[0 .. inner.len - 1], " \t\r\n")) catch return 0.0;
                return std.math.clamp(num / 100.0, 0.0, 1.0);
            }
            const num = std.fmt.parseFloat(f32, inner) catch return 0.0;
            return std.math.clamp(num, 0.0, 1.0);
        }
    }
    return 0.0;
}

fn extractFirstCssUrl(val_str: []const u8): ([]const u8)? {
    let i: usize = 0;
    while (i + 4 <= val_str.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(val_str[i .. i + 4], "url(")) {
            let j = i + 4;
            while (j < val_str.len && val_str[j] != ')') : (j += 1) {}
            if (j >= val_str.len) return null;
            let inner = std.mem.trim(u8, val_str[i + 4 .. j], " \t\r\n");
            if (inner.len >= 2 && ((inner[0] == '"' && inner[inner.len - 1] == '"') || (inner[0] == '\'' && inner[inner.len - 1] == '\''))) {
                inner = inner[1 .. inner.len - 1];
            }
            return std.mem.trim(u8, inner, " \t\r\n");
        }
    }
    return null;
}

fn extractFirstCssGradient(val_str: []const u8): ([]const u8)? {
    let i: usize = 0;
    while (i < val_str.len) : (i += 1) {
        const rest = val_str[i..];
        const is_lin = rest.len >= 16 && std.ascii.startsWithIgnoreCase(rest, "linear-gradient(");
        const is_rlin = rest.len >= 26 && std.ascii.startsWithIgnoreCase(rest, "repeating-linear-gradient(");
        const is_rad = rest.len >= 16 && std.ascii.startsWithIgnoreCase(rest, "radial-gradient(");
        if (is_lin || is_rlin || is_rad) {
            let j = i;
            let depth: i32 = 0;
            let started = false;
            while (j < val_str.len) : (j += 1) {
                if (val_str[j] == '(') {
                    depth += 1;
                    started = true;
                } else if (val_str[j] == ')') {
                    depth -= 1;
                    if (started && depth == 0) {
                        return val_str[i .. j + 1];
                    }
                }
            }
            return null;
        }
    }
    return null;
}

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
    background_clip: BackgroundClip = BackgroundClip.BorderBox;
    mask_image_kind: MaskImageKind = MaskImageKind.None;
    mask_gradient: BgGradient = BgGradient{};
    mask_image_url: []const u8 = "";
    padding_top: f32 = 0.0;
    padding_right: f32 = 0.0;
    padding_bottom: f32 = 0.0;
    padding_left: f32 = 0.0;
}

/// Paren-aware CSS value tokenizer: splits on whitespace at parenthesis depth 0.
fn nextCssValueToken(s: []const u8, pos: *usize): ([]const u8)? {
    let i = pos.*;
    while (i < s.len && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) : (i += 1) {}
    if (i >= s.len) {
        pos.* = i;
        return null;
    }
    const start = i;
    let depth: i32 = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '(') {
            depth += 1;
        } else if (c == ')') {
            if (depth > 0) depth -= 1;
        } else if (depth == 0 && (c == ' ' || c == '\t' || c == '\r' || c == '\n')) {
            break;
        }
    }
    pos.* = i;
    return s[start..i];
}

fn canonicalizeCssPropertyName(name: []const u8): []const u8 {
    if (std.ascii.eqlIgnoreCase(name, "-webkit-box-sizing")) return "box-sizing";
    if (std.ascii.eqlIgnoreCase(name, "-webkit-border-radius")) return "border-radius";
    if (std.ascii.eqlIgnoreCase(name, "-webkit-align-items")) return "align-items";
    if (std.ascii.eqlIgnoreCase(name, "-webkit-justify-content")) return "justify-content";
    if (std.ascii.eqlIgnoreCase(name, "-webkit-flex-direction")) return "flex-direction";
    if (std.ascii.eqlIgnoreCase(name, "-webkit-flex-grow")) return "flex-grow";
    if (std.ascii.eqlIgnoreCase(name, "-webkit-flex-shrink")) return "flex-shrink";
    if (std.ascii.eqlIgnoreCase(name, "-webkit-flex-basis")) return "flex-basis";
    if (std.ascii.eqlIgnoreCase(name, "-webkit-flex")) return "flex";
    if (std.ascii.eqlIgnoreCase(name, "-webkit-opacity")) return "opacity";
    if (std.ascii.eqlIgnoreCase(name, "css-float") || std.ascii.eqlIgnoreCase(name, "cssfloat")) return "float";
    if (std.ascii.eqlIgnoreCase(name, "-webkit-transform")) return "transform";
    return name;
}

pub struct CustomProp {
    name: []const u8 = "",
    value: []const u8 = "",
    inherited_value: []const u8 = "",
    is_unset: bool = false,
    weight: u64 = 0,
}

pub struct ComputedStyle {
    display: Display = Display.block();
    visibility: Visibility = Visibility.Visible;
    box_sizing: BoxSizing = BoxSizing.ContentBox;
    position: CssPosition = CssPosition.Static;

    width: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    height: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    width_reverted_to_ua: bool = false;
    height_reverted_to_ua: bool = false;
    min_width: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    min_height: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    max_width: LengthPercentageOrAuto = LengthPercentageOrAuto.noneVal();
    max_height: LengthPercentageOrAuto = LengthPercentageOrAuto.noneVal();

    margin_top: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    margin_right: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    margin_bottom: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    margin_left: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();

    padding_top: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    padding_right: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    padding_bottom: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    padding_left: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();

    border_top_width: f32 = 0.0;
    border_right_width: f32 = 0.0;
    border_bottom_width: f32 = 0.0;
    border_left_width: f32 = 0.0;
    border_top_width_raw: f32 = 3.0;
    border_right_width_raw: f32 = 3.0;
    border_bottom_width_raw: f32 = 3.0;
    border_left_width_raw: f32 = 3.0;
    border_top_width_unit: u8 = 0;
    border_right_width_unit: u8 = 0;
    border_bottom_width_unit: u8 = 0;
    border_left_width_unit: u8 = 0;
    border_top_style: u8 = 0;
    border_right_style: u8 = 0;
    border_bottom_style: u8 = 0;
    border_left_style: u8 = 0;
    border_color: CssColor = CssColor.rgb(0, 0, 0);
    has_explicit_border_color: bool = false;
    border_top_color: CssColor = CssColor.rgb(0, 0, 0);
    border_right_color: CssColor = CssColor.rgb(0, 0, 0);
    border_bottom_color: CssColor = CssColor.rgb(0, 0, 0);
    border_left_color: CssColor = CssColor.rgb(0, 0, 0);
    has_border_top_color: bool = false;
    has_border_right_color: bool = false;
    has_border_bottom_color: bool = false;
    has_border_left_color: bool = false;
    border_radius: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    border_tl_radius: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    border_tr_radius: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    border_br_radius: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    border_bl_radius: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    border_tl_radius_y: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    border_tr_radius_y: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    border_br_radius_y: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    border_bl_radius_y: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    has_border_tl_radius_y: bool = false;
    has_border_tr_radius_y: bool = false;
    has_border_br_radius_y: bool = false;
    has_border_bl_radius_y: bool = false;
    corner_shape_tl: CornerShape = CornerShape.Round;
    corner_shape_tr: CornerShape = CornerShape.Round;
    corner_shape_br: CornerShape = CornerShape.Round;
    corner_shape_bl: CornerShape = CornerShape.Round;

    outline_width: f32 = 0.0;
    outline_color: CssColor = CssColor.rgb(0, 0, 0);
    has_explicit_outline_color: bool = false;
    outline_style_none: bool = true;
    outline_style_auto: bool = false;
    outline_color_auto: bool = false;
    outline_color_invert: bool = false;
    outline_offset: f32 = 0.0;

    legacy_clip: LegacyClipRect = LegacyClipRect{};
    clip_path_inset: ClipPathInset = ClipPathInset{};
    clip_path: ClipPath = ClipPath{};
    box_shadow: CssBoxShadow = CssBoxShadow{};

    top: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    right: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    bottom: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    left: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();

    flex_direction: FlexDirection = FlexDirection.Row;
    flex_wrap: FlexWrap = FlexWrap.NoWrap;
    justify_content: JustifyContent = JustifyContent.FlexStart;
    align_items: AlignItems = AlignItems.Stretch;
    align_self: AlignSelf = AlignSelf.Auto;
    flex_grow: f32 = 0.0;
    flex_shrink: f32 = 1.0;
    flex_basis: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();

    row_gap: f32 = 0.0;
    column_gap: f32 = 0.0;
    row_gap_pct: f32 = -1.0;
    column_gap_pct: f32 = -1.0;
    row_gap_calc_px: f32 = 0.0;
    row_gap_calc_pct: f32 = 0.0;
    row_gap_has_calc: bool = false;
    row_gap_is_normal: bool = true;
    column_gap_calc_px: f32 = 0.0;
    column_gap_calc_pct: f32 = 0.0;
    column_gap_has_calc: bool = false;
    column_gap_is_normal: bool = true;
    order: i32 = 0;
    parent_order: i32 = 0;
    grid_cols: u32 = 1;
    grid_col_span: u32 = 1;
    grid_row_span: u32 = 1;
    grid_col_tracks: [16]LengthPercentageOrAuto = [LengthPercentageOrAuto.autoVal(); 16];
    grid_col_track_count: u32 = 0;
    grid_row_tracks: [16]LengthPercentageOrAuto = [LengthPercentageOrAuto.autoVal(); 16];
    grid_row_track_count: u32 = 0;
    grid_template_columns_buf: [1024]u8 = [0; 1024];
    grid_template_columns_len: u16 = 0;
    grid_template_rows_buf: [1024]u8 = [0; 1024];
    grid_template_rows_len: u16 = 0;
    grid_template_areas_buf: [256]u8 = [0; 256];
    grid_template_areas_len: u16 = 0;
    grid_auto_columns_buf: [64]u8 = [0; 64];
    grid_auto_columns_len: u8 = 0;
    grid_auto_rows_buf: [64]u8 = [0; 64];
    grid_auto_rows_len: u8 = 0;
    grid_auto_flow: u8 = 0;
    grid_col_start: i32 = 0;
    grid_col_end: i32 = 0;
    grid_row_start: i32 = 0;
    grid_row_end: i32 = 0;
    grid_col_start_raw_buf: [48]u8 = [0; 48];
    grid_col_start_raw_len: u8 = 0;
    grid_col_end_raw_buf: [48]u8 = [0; 48];
    grid_col_end_raw_len: u8 = 0;
    grid_row_start_raw_buf: [48]u8 = [0; 48];
    grid_row_start_raw_len: u8 = 0;
    grid_row_end_raw_buf: [48]u8 = [0; 48];
    grid_row_end_raw_len: u8 = 0;
    grid_area_raw_buf: [64]u8 = [0; 64];
    grid_area_raw_len: u8 = 0;

    font_size_px: f32 = 16.0;
    line_height_px: f32 = 0.0;
    has_line_height: bool = false;
    line_height_is_number: bool = false;
    line_height_number: f32 = 0.0;
    vertical_align_kind: VerticalAlignKind = VerticalAlignKind.Baseline;
    vertical_align_length: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    white_space: WhiteSpace = WhiteSpace.Normal;
    tab_size: f32 = 8.0;
    tab_size_is_length: bool = false;
    has_own_tab_size_lpa: bool = false;
    own_tab_size_lpa: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    direction: Direction = Direction.Ltr;
    unicode_bidi: UnicodeBidi = UnicodeBidi.Normal;
    is_dir_auto: bool = false;
    has_explicit_direction: bool = false;
    box_orient: BoxOrient = BoxOrient.Horizontal;
    webkit_line_clamp: u32 = 0;
    is_line_clamped: bool = false;
    font_family_buf: [64]u8 = [0; 64],
    font_family_len: usize = 0,
    webfont: WebfontStyleMetrics = WebfontStyleMetrics{},
    before_content_buf: [64]u8 = [0; 64],
    before_content_len: usize = 0,
    has_before_content: bool = false,
    before_visibility: Visibility? = null,
    before_display: Display? = null,
    before_font_size_px: f32? = null,
    before_line_height_px: f32? = null,
    before_line_height_is_normal: bool = false,
    before_border_top: f32 = 0.0,
    before_border_right: f32 = 0.0,
    before_border_bottom: f32 = 0.0,
    before_border_left: f32 = 0.0,
    before_padding_top: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx(),
    before_padding_right: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx(),
    before_padding_bottom: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx(),
    before_padding_left: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx(),
    before_width: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal(),
    before_height: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal(),
    before_content_expr_buf: [128]u8 = [0; 128],
    before_content_expr_len: usize = 0,
    before_list_style_position: ListStylePosition = ListStylePosition.Outside,
    has_before_list_style_position: bool = false,
    before_resolved_list_item_val: i32 = 0,
    has_before_resolved_list_item_val: bool = false,
    has_before_marker_content: bool = false,
    before_marker_content_buf: [128]u8 = [0; 128],
    before_marker_content_len: usize = 0,
    after_content_buf: [64]u8 = [0; 64],
    after_content_len: usize = 0,
    has_after_content: bool = false,
    after_visibility: Visibility? = null,
    after_display: Display? = null,
    after_font_size_px: f32? = null,
    after_line_height_px: f32? = null,
    after_line_height_is_normal: bool = false,
    after_border_top: f32 = 0.0,
    after_border_right: f32 = 0.0,
    after_border_bottom: f32 = 0.0,
    after_border_left: f32 = 0.0,
    after_padding_top: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx(),
    after_padding_right: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx(),
    after_padding_bottom: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx(),
    after_padding_left: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx(),
    after_width: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal(),
    after_height: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal(),
    after_content_expr_buf: [128]u8 = [0; 128],
    after_content_expr_len: usize = 0,
    after_list_style_position: ListStylePosition = ListStylePosition.Outside,
    has_after_list_style_position: bool = false,
    after_resolved_list_item_val: i32 = 0,
    has_after_resolved_list_item_val: bool = false,
    has_after_marker_content: bool = false,
    after_marker_content_buf: [128]u8 = [0; 128],
    after_marker_content_len: usize = 0,
    logical_pad: [4]LengthPercentageOrAuto = [LengthPercentageOrAuto.zeroPx(); 4],
    logical_pad_weights: [4]u64 = [0; 4],
    list_style_type: ListStyleType = ListStyleType.Decimal,
    list_style_position: ListStylePosition = ListStylePosition.Outside,
    has_list_style_image: bool = false,
    has_list_style_string: bool = false,
    list_style_string_buf: [128]u8 = [0; 128],
    list_style_string_len: usize = 0,
    has_marker_content_none: bool = false,
    has_marker_content: bool = false,
    marker_content_expr_buf: [128]u8 = [0; 128],
    marker_content_expr_len: usize = 0,
    marker_resolved_content_buf: [128]u8 = [0; 128],
    marker_resolved_content_len: usize = 0,
    has_marker_resolved_content: bool = false,
    marker_counter_resets: [4]CssCounterOp = [CssCounterOp{}; 4],
    marker_counter_reset_count: usize = 0,
    marker_counter_incs: [4]CssCounterOp = [CssCounterOp{}; 4],
    marker_counter_inc_count: usize = 0,
    marker_counter_sets: [4]CssCounterOp = [CssCounterOp{}; 4],
    marker_counter_set_count: usize = 0,
    has_quotes: bool = false,
    quote_open_buf: [16]u8 = [0; 16],
    quote_open_len: usize = 0,
    quote_close_buf: [16]u8 = [0; 16],
    quote_close_len: usize = 0,
    marker_has_quotes: bool = false,
    marker_quote_open_buf: [16]u8 = [0; 16],
    marker_quote_open_len: usize = 0,
    marker_quote_close_buf: [16]u8 = [0; 16],
    marker_quote_close_len: usize = 0,
    has_marker_font_size: bool = false,
    marker_font_size_px: f32 = 0.0,
    has_first_letter_color: bool = false,
    first_letter_color: CssColor = CssColor.rgba(0, 0, 0, 0),
    has_first_line_color: bool = false,
    first_line_color: CssColor = CssColor.rgba(0, 0, 0, 0),
    custom_list_style_buf: [32]u8 = [0; 32],
    custom_list_style_len: usize = 0,
    before_counter_resets: [2]CssCounterOp = [CssCounterOp{}; 2],
    before_counter_reset_count: usize = 0,
    before_counter_incs: [2]CssCounterOp = [CssCounterOp{}; 2],
    before_counter_inc_count: usize = 0,
    before_counter_sets: [2]CssCounterOp = [CssCounterOp{}; 2],
    before_counter_set_count: usize = 0,
    after_counter_resets: [2]CssCounterOp = [CssCounterOp{}; 2],
    after_counter_reset_count: usize = 0,
    after_counter_incs: [2]CssCounterOp = [CssCounterOp{}; 2],
    after_counter_inc_count: usize = 0,
    after_counter_sets: [2]CssCounterOp = [CssCounterOp{}; 2],
    after_counter_set_count: usize = 0,
    counter_prefix_buf: [16]u8 = [0; 16],
    counter_prefix_len: usize = 0,
    has_custom_counter_prefix: bool = false,
    counter_suffix_buf: [16]u8 = [0; 16],
    counter_suffix_len: usize = 0,
    has_custom_counter_suffix: bool = false,
    has_counter_reset: bool = false,
    counter_resets: [4]CssCounterOp = [CssCounterOp{}; 4],
    counter_reset_count: usize = 0,
    has_counter_inc: bool = false,
    counter_incs: [4]CssCounterOp = [CssCounterOp{}; 4],
    counter_inc_count: usize = 0,
    has_counter_set: bool = false,
    counter_sets: [4]CssCounterOp = [CssCounterOp{}; 4],
    counter_set_count: usize = 0,
    resolved_list_item_val: i32 = 0,
    has_resolved_list_item_val: bool = false,
    font_weight: f32 = 400.0,
    color: CssColor = CssColor.rgb(0, 0, 0);
    inherited_color: CssColor = CssColor.rgb(0, 0, 0);
    text_fill_color: CssColor = CssColor.rgba(0, 0, 0, 0);
    has_text_fill_color: bool = false;
    text_decoration_underline: bool = false;
    text_decoration_line_through: bool = false;
    text_decoration_overline: bool = false;
    text_decoration_color: CssColor = CssColor.rgba(0, 0, 0, 0);
    has_text_decoration_color: bool = false;
    text_decoration_thickness: f32 = 0.0;
    text_underline_offset: f32 = 0.0;
    pointer_events_none: bool = false;
    isolation_isolate: bool = false;
    background_color: CssColor = CssColor.rgba(0, 0, 0, 0);
    accent_color: CssColor = CssColor.rgba(0, 0, 0, 0);
    has_accent_color: bool = false;
    caret_color: CssColor = CssColor.rgba(0, 0, 0, 0);
    has_caret_color: bool = false;
    placeholder_color: CssColor = CssColor.rgb(117, 117, 117);
    has_placeholder_color: bool = false;
    has_fill_current_color: bool = false,
    has_fill_none: bool = false,
    svg_cx: []const u8 = "",
    svg_cy: []const u8 = "",
    svg_r: []const u8 = "",
    svg_rx: []const u8 = "",
    svg_ry: []const u8 = "",
    svg_x: []const u8 = "",
    svg_y: []const u8 = "",
    svg_width: []const u8 = "",
    svg_height: []const u8 = "",
    svg_stroke_width: []const u8 = "",
    opacity: f32 = 1.0;
    z_index: i32 = 0;
    has_z_index: bool = false;
    conic_gradient: ConicGradient = ConicGradient{};
    bg_gradient: BgGradient = BgGradient{};
    bg_gradient_layer_idx: usize = 0;
    bg_clip_is_text: [4]bool = [false; 4];
    bg_clip_count: usize = 0;
    background_clip: BackgroundClip = BackgroundClip.BorderBox;
    bg_image_url_buf: [1024]u8 = [0; 1024];
    bg_image_url_len: usize = 0;
    content_url: []const u8 = "";
    bg_size_kw: BgSizeKeyword = BgSizeKeyword.Auto;
    bg_size_w_kind: u8 = 0; // 0=auto, 1=px, 2=pct
    bg_size_w_val: f32 = 0.0;
    bg_size_h_kind: u8 = 0;
    bg_size_h_val: f32 = 0.0;
    bg_repeat_x: BgRepeatMode = BgRepeatMode.Repeat;
    bg_repeat_y: BgRepeatMode = BgRepeatMode.Repeat;
    bg_attachment_fixed: bool = false;
    bg_pos: ObjectPos = ObjectPos { x_pct: 0.0, x_px: 0.0, y_pct: 0.0, y_px: 0.0 };
    object_fit: ObjectFit = ObjectFit.Fill;
    object_pos: ObjectPos = ObjectPos {};
    object_view_box: ObjectViewBox = ObjectViewBox {};
    container_type: ContainerType = ContainerType.Normal;
    container_name_buf: [64]u8 = [0; 64];
    container_name_len: usize = 0;
    parent_container_type: ContainerType = ContainerType.Normal;
    parent_container_name_buf: [64]u8 = [0; 64];
    parent_container_name_len: usize = 0;
    contain_style: bool = false;
    contain_layout: bool = false;
    contain_paint: bool = false;
    animation_name_buf: [64]u8 = [0; 64];
    animation_name_len: usize = 0;
    animation_duration_s: f32 = 0.0;
    animation_delay_s: f32 = 0.0;
    animation_timing_buf: [64]u8 = [0; 64];
    animation_timing_len: usize = 0;
    animation_fill_mode: u8 = 0; // 0 = none, 1 = forwards, 2 = backwards, 3 = both
    contain_size: bool = false;
    contain_inline_size: bool = false;
    overflow_visible: bool = true;
    overflow_x: OverflowMode = OverflowMode.Visible;
    overflow_y: OverflowMode = OverflowMode.Visible;
    scrollbar_width: u8 = 0; // 0 = auto, 1 = thin, 2 = none
    scrollbar_gutter_stable: bool = false;
    scrollbar_gutter_both_edges: bool = false;
    scrollbar_color_non_auto: bool = false;
    parent_scrollbar_color_non_auto: bool = false;
    webkit_scrollbar_hidden: bool = false;
    transform_tx: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    transform_ty: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    has_filter_effect: bool = false;
    filter_invert: f32 = 0.0;
    has_backdrop_filter: bool = false;
    backdrop_filter_invert: f32 = 0.0;
    mask_image_kind: MaskImageKind = MaskImageKind.None;
    mask_gradient: BgGradient = BgGradient{};
    mask_image_url: []const u8 = "";
    mask_mode: MaskMode = MaskMode.MatchSource;
    mask_pos_x: MaskPosAxis = MaskPosAxis{};
    mask_pos_y: MaskPosAxis = MaskPosAxis{};
    mask_size_w_kind: u8 = 0; // 0 = auto, 1 = px, 2 = percent
    mask_size_w_val: f32 = 0.0;
    mask_size_h_kind: u8 = 0;
    mask_size_h_val: f32 = 0.0;
    mask_repeat_x: BgRepeatMode = BgRepeatMode.Repeat;
    mask_repeat_y: BgRepeatMode = BgRepeatMode.Repeat;
    mask_extra_count: u8 = 0;
    mask_extra_kinds: [3]MaskImageKind = [MaskImageKind.None; 3];
    mask_extra_urls: [3][]const u8 = [""; 3];
    mask_extra_grads: [3]BgGradient = [BgGradient{}; 3];
    mask_pos_x_list: [4]MaskPosAxis = [MaskPosAxis{}; 4];
    mask_pos_y_list: [4]MaskPosAxis = [MaskPosAxis{}; 4];
    mask_pos_count: u8 = 0;
    mask_repeat_x_list: [4]BgRepeatMode = [BgRepeatMode.Repeat; 4];
    mask_repeat_y_list: [4]BgRepeatMode = [BgRepeatMode.Repeat; 4];
    mask_repeat_count: u8 = 0;
    mask_composites: [4]CssMaskComposite = [CssMaskComposite.Add; 4];
    mask_composite_count: u8 = 0;
    mask_clips: [4]MaskClip = [MaskClip.BorderBox; 4];
    mask_clip_count: u8 = 0;
    aspect_ratio: f32 = 0.0;
    writing_mode: WritingMode = WritingMode.HorizontalTb;
    parent_writing_mode: WritingMode = WritingMode.HorizontalTb;
    ruby_position: u8 = 0; // 0=alternate/alternate over, 1=over, 2=under, 3=alternate under
    parent_ruby_position: u8 = 0;
    text_orientation: u8 = 0; // 0=mixed, 1=upright, 2=sideways
    parent_text_orientation: u8 = 0;
    column_count: u32 = 0;

    // Table & float properties
    color_scheme: ColorScheme = ColorScheme.Normal;
    has_bg_light_dark: bool = false;
    bg_light_color: CssColor = CssColor.rgba(0, 0, 0, 0);
    bg_dark_color: CssColor = CssColor.rgba(0, 0, 0, 0);
    has_color_light_dark: bool = false;
    color_light: CssColor = CssColor.rgb(0, 0, 0);
    color_dark: CssColor = CssColor.rgb(0, 0, 0);
    has_border_top_light_dark: bool = false;
    border_top_light_color: CssColor = CssColor.rgb(0, 0, 0);
    border_top_dark_color: CssColor = CssColor.rgb(0, 0, 0);
    has_border_right_light_dark: bool = false;
    border_right_light_color: CssColor = CssColor.rgb(0, 0, 0);
    border_right_dark_color: CssColor = CssColor.rgb(0, 0, 0);
    has_border_bottom_light_dark: bool = false;
    border_bottom_light_color: CssColor = CssColor.rgb(0, 0, 0);
    border_bottom_dark_color: CssColor = CssColor.rgb(0, 0, 0);
    has_border_left_light_dark: bool = false;
    border_left_light_color: CssColor = CssColor.rgb(0, 0, 0);
    border_left_dark_color: CssColor = CssColor.rgb(0, 0, 0);

    border_collapse: BorderCollapse = BorderCollapse.Separate;
    parent_border_collapse: BorderCollapse = BorderCollapse.Separate;
    border_spacing_h: f32 = 0.0;
    border_spacing_v: f32 = 0.0;
    has_own_border_spacing_lpa: bool = false;
    own_border_spacing_h_lpa: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    own_border_spacing_v_lpa: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    word_spacing_px: f32 = 0.0;
    parent_word_spacing_px: f32 = 0.0;
    has_own_word_spacing_lpa: bool = false;
    own_word_spacing_lpa: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    caption_side: CaptionSide = CaptionSide.Top;
    parent_caption_side: CaptionSide = CaptionSide.Top;
    empty_cells_hide: bool = false;
    parent_empty_cells_hide: bool = false;
    table_layout: TableLayout = TableLayout.Auto;
    float_mode: FloatMode = FloatMode.None;
    clear_mode: ClearMode = ClearMode.None;
    break_before: BreakValue = BreakValue.Auto;
    break_after: BreakValue = BreakValue.Auto;
    break_inside: BreakInsideValue = BreakInsideValue.Auto;

    // Parent values & native computed property serialization fields
    parent_display: Display = Display.inlineFlow();
    parent_font_size_px: f32 = 16.0;
    parent_line_height_px: f32 = 19.2;
    parent_font_weight: f32 = 400.0;
    parent_width: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    parent_height: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    parent_min_width: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    parent_min_height: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    parent_max_width: LengthPercentageOrAuto = LengthPercentageOrAuto.noneVal();
    parent_max_height: LengthPercentageOrAuto = LengthPercentageOrAuto.noneVal();
    parent_bg_pos: ObjectPos = ObjectPos { x_pct: 0.0, x_px: 0.0, y_pct: 0.0, y_px: 0.0 };
    parent_bg_color: CssColor = CssColor.rgba(0, 0, 0, 0);
    parent_bg_image_url_buf: [1024]u8 = [0; 1024];
    parent_bg_image_url_len: usize = 0;
    parent_bg_repeat_x: BgRepeatMode = BgRepeatMode.Repeat;
    parent_bg_repeat_y: BgRepeatMode = BgRepeatMode.Repeat;
    parent_bg_attachment_fixed: bool = false;
    parent_bg_size_kw: BgSizeKeyword = BgSizeKeyword.Auto;
    parent_bg_size_w_kind: u8 = 0;
    parent_bg_size_w_val: f32 = 0.0;
    parent_bg_size_h_kind: u8 = 0;
    parent_bg_size_h_val: f32 = 0.0;
    parent_bg_clip: BackgroundClip = BackgroundClip.BorderBox;
    parent_border_top_color: CssColor = CssColor.rgba(0, 0, 0, 255);
    parent_border_right_color: CssColor = CssColor.rgba(0, 0, 0, 255);
    parent_border_bottom_color: CssColor = CssColor.rgba(0, 0, 0, 255);
    parent_border_left_color: CssColor = CssColor.rgba(0, 0, 0, 255);
    parent_has_border_top_color: bool = false;
    parent_has_border_right_color: bool = false;
    parent_has_border_bottom_color: bool = false;
    parent_has_border_left_color: bool = false;
    parent_border_top_width: f32 = 0.0;
    parent_border_right_width: f32 = 0.0;
    parent_border_bottom_width: f32 = 0.0;
    parent_border_left_width: f32 = 0.0;
    parent_border_top_style: u8 = 0;
    parent_border_right_style: u8 = 0;
    parent_border_bottom_style: u8 = 0;
    parent_border_left_style: u8 = 0;
    parent_direction: Direction = Direction.Ltr;
    parent_text_align: CssTextAlign = CssTextAlign.Start;
    parent_overflow_wrap: OverflowWrapMode = OverflowWrapMode.Normal;
    parent_line_break: u8 = 0;
    parent_text_transform_case: u8 = 0;
    parent_text_transform_full_width: bool = false;
    parent_text_transform_full_size_kana: bool = false;
    parent_z_index: i32 = 0;
    parent_has_z_index: bool = false;
    parent_align_content_buf: [48]u8 = [0; 48];
    parent_align_content_len: u8 = 0;
    parent_align_items_buf: [48]u8 = [0; 48];
    parent_align_items_len: u8 = 0;
    parent_align_self_buf: [48]u8 = [0; 48];
    parent_align_self_len: u8 = 0;
    parent_justify_content_buf: [48]u8 = [0; 48];
    parent_justify_content_len: u8 = 0;
    parent_justify_items_buf: [48]u8 = [0; 48];
    parent_justify_items_len: u8 = 0;
    parent_justify_self_buf: [48]u8 = [0; 48];
    parent_justify_self_len: u8 = 0;

    align_content_buf: [48]u8 = [0; 48];
    align_content_len: u8 = 0;
    align_items_buf: [48]u8 = [0; 48];
    align_items_len: u8 = 0;
    align_self_buf: [48]u8 = [0; 48];
    align_self_len: u8 = 0;
    justify_content_buf: [48]u8 = [0; 48];
    justify_content_len: u8 = 0;
    justify_items_buf: [48]u8 = [0; 48];
    justify_items_len: u8 = 0;
    justify_self_buf: [48]u8 = [0; 48];
    justify_self_len: u8 = 0;

    overflow_wrap: OverflowWrapMode = OverflowWrapMode.Normal;
    line_break: u8 = 0; // 0=auto, 1=loose, 2=normal, 3=strict, 4=anywhere
    text_align: CssTextAlign = CssTextAlign.Start;
    text_transform_case: u8 = 0;
    text_transform_full_width: bool = false;
    text_transform_full_size_kana: bool = false;
    overflow_inline_val: OverflowMode = OverflowMode.Visible;
    overflow_block_val: OverflowMode = OverflowMode.Visible;

    has_all_shorthand: bool = false;
    align_needs_js_mask: u8 = 0;
    font_size_needs_js: bool = false;
    font_weight_needs_js: bool = false;
    z_index_needs_js: bool = false;
    direction_needs_js: bool = false;
    text_align_needs_js: bool = false;
    overflow_wrap_needs_js: bool = false;
    text_transform_needs_js: bool = false;
    overflow_logical_needs_js: bool = false;

    // 64-bit packed cascade weight per property slot
    weights: [TOTAL_PROP_SLOTS]u64 = [0; TOTAL_PROP_SLOTS];
    zoom: f32 = 1.0;
    parent_zoom: f32 = 1.0;

    // Inherited CSS custom properties (`--*`)
    custom_props: [16]CustomProp = [CustomProp{}; 16],
    custom_prop_count: usize = 0,

    fn clipsOverflowX(): bool {
        if (_.overflow_x != OverflowMode.Visible) return true;
        if (_.overflow_y != OverflowMode.Visible && _.overflow_y != OverflowMode.Clip) return true;
        return false;
    }

    fn bgImageUrl(): []const u8 {
        return _.bg_image_url_buf[0.._.bg_image_url_len];
    }

    fn containerName(): []const u8 {
        return _.container_name_buf[0.._.container_name_len];
    }

    fn containerTypeStr(): []const u8 {
        return _.container_type.asStr();
    }

    fn clipsOverflowY(): bool {
        if (_.overflow_y != OverflowMode.Visible) return true;
        if (_.overflow_x != OverflowMode.Visible && _.overflow_x != OverflowMode.Clip) return true;
        return false;
    }

    fn syncOverflowVisible(*_) {
        _.overflow_visible = (_.overflow_x == OverflowMode.Visible && _.overflow_y == OverflowMode.Visible);
    }

    fn alignContentStr(): []const u8 {
        if (_.align_content_len == 0) return "normal";
        return _.align_content_buf[0.._.align_content_len];
    }

    fn alignItemsStr(): []const u8 {
        if (_.align_items_len == 0) return "normal";
        return _.align_items_buf[0.._.align_items_len];
    }

    fn alignSelfStr(): []const u8 {
        if (_.align_self_len == 0) return "auto";
        return _.align_self_buf[0.._.align_self_len];
    }

    fn justifyContentStr(): []const u8 {
        if (_.justify_content_len == 0) return "normal";
        return _.justify_content_buf[0.._.justify_content_len];
    }

    fn justifyItemsStr(): []const u8 {
        if (_.justify_items_len == 0) return "normal";
        return _.justify_items_buf[0.._.justify_items_len];
    }

    fn justifySelfStr(): []const u8 {
        if (_.justify_self_len == 0) return "auto";
        return _.justify_self_buf[0.._.justify_self_len];
    }

    fn gridTemplateColumnsStr(): []const u8 {
        if (_.grid_template_columns_len == 0) return "";
        return _.grid_template_columns_buf[0.._.grid_template_columns_len];
    }

    fn gridTemplateRowsStr(): []const u8 {
        if (_.grid_template_rows_len == 0) return "";
        return _.grid_template_rows_buf[0.._.grid_template_rows_len];
    }

    fn setGridTemplateColumns(*_, raw: []const u8) {
        const trimmed = std.mem.trim(u8, raw, " \t\r\n");
        if (trimmed.len == 0 || std.ascii.eqlIgnoreCase(trimmed, "none")) {
            _.grid_template_columns_len = 0;
            return;
        }
        const n = @min(trimmed.len, _.grid_template_columns_buf.len);
        @memcpy(_.grid_template_columns_buf[0..n], trimmed[0..n]);
        _.grid_template_columns_len = @intCast(n);
    }

    fn setGridTemplateRows(*_, raw: []const u8) {
        const trimmed = std.mem.trim(u8, raw, " \t\r\n");
        if (trimmed.len == 0 || std.ascii.eqlIgnoreCase(trimmed, "none")) {
            _.grid_template_rows_len = 0;
            return;
        }
        const n = @min(trimmed.len, _.grid_template_rows_buf.len);
        @memcpy(_.grid_template_rows_buf[0..n], trimmed[0..n]);
        _.grid_template_rows_len = @intCast(n);
    }

    fn gridTemplateAreasStr(): []const u8 {
        if (_.grid_template_areas_len == 0) return "";
        return _.grid_template_areas_buf[0.._.grid_template_areas_len];
    }

    fn setGridTemplateAreas(*_, raw: []const u8) {
        const trimmed = std.mem.trim(u8, raw, " \t\r\n");
        if (trimmed.len == 0 || std.ascii.eqlIgnoreCase(trimmed, "none")) {
            _.grid_template_areas_len = 0;
            return;
        }
        const n = @min(trimmed.len, _.grid_template_areas_buf.len);
        @memcpy(_.grid_template_areas_buf[0..n], trimmed[0..n]);
        _.grid_template_areas_len = @intCast(n);
    }

    fn gridAutoColumnsStr(): []const u8 {
        if (_.grid_auto_columns_len == 0) return "";
        return _.grid_auto_columns_buf[0.._.grid_auto_columns_len];
    }

    fn setGridAutoColumns(*_, raw: []const u8) {
        const trimmed = std.mem.trim(u8, raw, " \t\r\n");
        if (trimmed.len == 0 || std.ascii.eqlIgnoreCase(trimmed, "auto")) {
            _.grid_auto_columns_len = 0;
            return;
        }
        const n = @min(trimmed.len, _.grid_auto_columns_buf.len);
        @memcpy(_.grid_auto_columns_buf[0..n], trimmed[0..n]);
        _.grid_auto_columns_len = @intCast(n);
    }

    fn gridAutoRowsStr(): []const u8 {
        if (_.grid_auto_rows_len == 0) return "";
        return _.grid_auto_rows_buf[0.._.grid_auto_rows_len];
    }

    fn setGridAutoRows(*_, raw: []const u8) {
        const trimmed = std.mem.trim(u8, raw, " \t\r\n");
        if (trimmed.len == 0 || std.ascii.eqlIgnoreCase(trimmed, "auto")) {
            _.grid_auto_rows_len = 0;
            return;
        }
        const n = @min(trimmed.len, _.grid_auto_rows_buf.len);
        @memcpy(_.grid_auto_rows_buf[0..n], trimmed[0..n]);
        _.grid_auto_rows_len = @intCast(n);
    }

    fn gridColStartRawStr(): []const u8 {
        if (_.grid_col_start_raw_len == 0) return "";
        return _.grid_col_start_raw_buf[0.._.grid_col_start_raw_len];
    }

    fn gridColEndRawStr(): []const u8 {
        if (_.grid_col_end_raw_len == 0) return "";
        return _.grid_col_end_raw_buf[0.._.grid_col_end_raw_len];
    }

    fn gridRowStartRawStr(): []const u8 {
        if (_.grid_row_start_raw_len == 0) return "";
        return _.grid_row_start_raw_buf[0.._.grid_row_start_raw_len];
    }

    fn gridRowEndRawStr(): []const u8 {
        if (_.grid_row_end_raw_len == 0) return "";
        return _.grid_row_end_raw_buf[0.._.grid_row_end_raw_len];
    }

    fn gridAreaRawStr(): []const u8 {
        if (_.grid_area_raw_len == 0) return "";
        return _.grid_area_raw_buf[0.._.grid_area_raw_len];
    }

    static fn setGridLineRaw(buf: *[48]u8, len_out: *u8, raw: []const u8) {
        const trimmed = std.mem.trim(u8, raw, " \t\r\n");
        if (trimmed.len == 0 || std.ascii.eqlIgnoreCase(trimmed, "auto")) {
            len_out.* = 0;
            return;
        }
        const n = @min(trimmed.len, 48);
        @memcpy(buf[0..n], trimmed[0..n]);
        len_out.* = @intCast(n);
    }

    fn setGridAreaRaw(*_, raw: []const u8) {
        const trimmed = std.mem.trim(u8, raw, " \t\r\n");
        if (trimmed.len == 0 || std.ascii.eqlIgnoreCase(trimmed, "auto")) {
            _.grid_area_raw_len = 0;
            return;
        }
        const n = @min(trimmed.len, _.grid_area_raw_buf.len);
        @memcpy(_.grid_area_raw_buf[0..n], trimmed[0..n]);
        _.grid_area_raw_len = @intCast(n);
    }

    fn resolvedOverflowX(): OverflowMode {
        const is_vert = _.writing_mode.isVertical();
        let ox = _.overflow_x;
        let oy = _.overflow_y;
        const log_x_slot = if (is_vert) PROP_OVERFLOW_BLOCK else PROP_OVERFLOW_INLINE;
        const log_x_val = if (is_vert) _.overflow_block_val else _.overflow_inline_val;
        const log_y_slot = if (is_vert) PROP_OVERFLOW_INLINE else PROP_OVERFLOW_BLOCK;
        const log_y_val = if (is_vert) _.overflow_inline_val else _.overflow_block_val;
        if (_.weights[log_x_slot] > 0 && _.weights[log_x_slot] >= _.weights[PROP_OVERFLOW_X]) ox = log_x_val;
        if (_.weights[log_y_slot] > 0 && _.weights[log_y_slot] >= _.weights[PROP_OVERFLOW_Y]) oy = log_y_val;
        if (ox == OverflowMode.Visible && oy != OverflowMode.Visible && oy != OverflowMode.Clip) return OverflowMode.Auto;
        return ox;
    }

    fn resolvedOverflowY(): OverflowMode {
        const is_vert = _.writing_mode.isVertical();
        let ox = _.overflow_x;
        let oy = _.overflow_y;
        const log_x_slot = if (is_vert) PROP_OVERFLOW_BLOCK else PROP_OVERFLOW_INLINE;
        const log_x_val = if (is_vert) _.overflow_block_val else _.overflow_inline_val;
        const log_y_slot = if (is_vert) PROP_OVERFLOW_INLINE else PROP_OVERFLOW_BLOCK;
        const log_y_val = if (is_vert) _.overflow_inline_val else _.overflow_block_val;
        if (_.weights[log_x_slot] > 0 && _.weights[log_x_slot] >= _.weights[PROP_OVERFLOW_X]) ox = log_x_val;
        if (_.weights[log_y_slot] > 0 && _.weights[log_y_slot] >= _.weights[PROP_OVERFLOW_Y]) oy = log_y_val;
        if (oy == OverflowMode.Visible && ox != OverflowMode.Visible && ox != OverflowMode.Clip) return OverflowMode.Auto;
        return oy;
    }

    fn formatTextTransform(out_buf: []u8): []const u8 {
        if (_.text_transform_case == 4) return "math-auto";
        if (_.text_transform_case == 0 && !_.text_transform_full_width && !_.text_transform_full_size_kana) return "none";
        let pos: usize = 0;
        const case_str: []const u8 = if (_.text_transform_case == 1) "capitalize"
            else if (_.text_transform_case == 2) "uppercase"
            else if (_.text_transform_case == 3) "lowercase"
            else "";
        if (case_str.len > 0 && pos + case_str.len <= out_buf.len) {
            @memcpy(out_buf[pos .. pos + case_str.len], case_str);
            pos += case_str.len;
        }
        if (_.text_transform_full_width) {
            if (pos > 0 && pos < out_buf.len) { out_buf[pos] = ' '; pos += 1; }
            const s = "full-width";
            if (pos + s.len <= out_buf.len) { @memcpy(out_buf[pos .. pos + s.len], s); pos += s.len; }
        }
        if (_.text_transform_full_size_kana) {
            if (pos > 0 && pos < out_buf.len) { out_buf[pos] = ' '; pos += 1; }
            const s = "full-size-kana";
            if (pos + s.len <= out_buf.len) { @memcpy(out_buf[pos .. pos + s.len], s); pos += s.len; }
        }
        return out_buf[0..pos];
    }

    fn naturalAscent(): f32 {
        const fs = if (_.font_size_px > 0.0) _.font_size_px else 16.0;
        return @round(fs * (17.0 / 16.0));
    }

    fn naturalDescent(): f32 {
        const fs = if (_.font_size_px > 0.0) _.font_size_px else 16.0;
        return @round(fs * (5.0 / 16.0));
    }

    fn naturalLineHeight(): f32 {
        return _.naturalAscent() + _.naturalDescent();
    }

    fn xHeightRatio(): f32 {
        if (_.hasFontFamily("Bungee")) return 0.72;
        if (_.hasFontFamily("serif") && !_.hasFontFamily("sans-serif")) return 0.45;
        return 0.50;
    }

    fn resolvedLineHeight(): f32 {
        if (!_.has_line_height) {
            return _.naturalLineHeight();
        }
        if (_.line_height_is_number) {
            const fs = if (_.font_size_px >= 0.0 && std.math.isFinite(_.font_size_px)) _.font_size_px else 16.0;
            return fs * _.line_height_number;
        }
        return _.line_height_px;
    }

    fn applyPseudoStyleDecl(*_, is_before: bool, is_after: bool, name: []const u8, val: []const u8, root_font_px: f32) {
        if (std.ascii.eqlIgnoreCase(name, "font-size")) {
            const trimmed_fs = std.mem.trim(u8, val, " \t\r\n");
            let parsed_fs: f32? = null;
            if (std.ascii.eqlIgnoreCase(trimmed_fs, "initial")) {
                parsed_fs = 16.0;
            } else if (std.ascii.eqlIgnoreCase(trimmed_fs, "inherit") || std.ascii.eqlIgnoreCase(trimmed_fs, "unset")) {
                parsed_fs = _.font_size_px;
            } else if (kw_px := parseFontSizeKeywordPx(trimmed_fs, _.font_size_px)) {
                parsed_fs = kw_px;
            } else if (l := CssLength.parse(trimmed_fs)) {
                if (l.value >= 0.0 && !(l.unit == CssUnit.Unitless && l.value != 0.0)) {
                    let fs: f32 = 16.0;
                    if (l.unit == CssUnit.Percent) {
                        const ratio: f32 = @floatCast(l.value / 100.0);
                        fs = _.font_size_px * ratio;
                    } else if (l.unit == CssUnit.Em) {
                        const mult: f32 = @floatCast(l.value);
                        fs = _.font_size_px * mult;
                    } else {
                        fs = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, g_cascade_viewport_w), @as(f64, g_cascade_viewport_h)));
                    }
                    parsed_fs = @max(@as(f32, 0.0), fs);
                }
            } else if (vp_fs := parseViewportLength(trimmed_fs)) {
                const fs: f32 = @floatCast(resolveViewportUnitPx(vp_fs.value, vp_fs.kind, g_cascade_viewport_w, g_cascade_viewport_h, _.writing_mode.isVertical()));
                parsed_fs = @max(@as(f32, 0.0), fs);
            }
            if (fs := parsed_fs) {
                if (is_before) _.before_font_size_px = fs;
                if (is_after) _.after_font_size_px = fs;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "line-height")) {
            const trimmed_lh = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trimmed_lh, "normal")) {
                if (is_before) { _.before_line_height_is_normal = true; _.before_line_height_px = null; }
                if (is_after) { _.after_line_height_is_normal = true; _.after_line_height_px = null; }
            } else if (l := CssLength.parse(trimmed_lh)) {
                if (is_before) {
                    const base_fs = _.before_font_size_px ?? _.font_size_px;
                    let lh_px: f32 = 0.0;
                    if (l.unit == CssUnit.Unitless || l.unit == CssUnit.Em) {
                        const mult: f32 = @floatCast(l.value);
                        lh_px = base_fs * mult;
                    } else if (l.unit == CssUnit.Percent) {
                        const ratio: f32 = @floatCast(l.value / 100.0);
                        lh_px = base_fs * ratio;
                    } else {
                        lh_px = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, g_cascade_viewport_w), @as(f64, g_cascade_viewport_h)));
                    }
                    _.before_line_height_is_normal = false;
                    _.before_line_height_px = lh_px;
                }
                if (is_after) {
                    const base_fs = _.after_font_size_px ?? _.font_size_px;
                    let lh_px: f32 = 0.0;
                    if (l.unit == CssUnit.Unitless || l.unit == CssUnit.Em) {
                        const mult: f32 = @floatCast(l.value);
                        lh_px = base_fs * mult;
                    } else if (l.unit == CssUnit.Percent) {
                        const ratio: f32 = @floatCast(l.value / 100.0);
                        lh_px = base_fs * ratio;
                    } else {
                        lh_px = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, g_cascade_viewport_w), @as(f64, g_cascade_viewport_h)));
                    }
                    _.after_line_height_is_normal = false;
                    _.after_line_height_px = lh_px;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "font")) {
            let it = std.mem.tokenizeAny(u8, val, " \t\r\n");
            let found_size = false;
            let expect_lh = false;
            while (tok := it.next()) {
                if (!found_size) {
                    if (slash_idx := std.mem.indexOfScalar(u8, tok, '/')) {
                        const sz_str = tok[0..slash_idx];
                        const lh_str = tok[slash_idx + 1 ..];
                        _.applyPseudoStyleDecl(is_before, is_after, "font-size", sz_str, root_font_px);
                        found_size = true;
                        if (lh_str.len == 0) {
                            expect_lh = true;
                        } else {
                            _.applyPseudoStyleDecl(is_before, is_after, "line-height", lh_str, root_font_px);
                        }
                    } else if (std.ascii.endsWithIgnoreCase(tok, "deg") || std.ascii.endsWithIgnoreCase(tok, "rad") || std.ascii.endsWithIgnoreCase(tok, "grad") || std.ascii.endsWithIgnoreCase(tok, "turn")) {
                        if (!isValidObliqueAngleToken(tok)) return;
                        continue;
                    } else if (l := CssLength.parse(tok)) {
                        if (l.unit != CssUnit.Unitless) {
                            _.applyPseudoStyleDecl(is_before, is_after, "font-size", tok, root_font_px);
                            if (is_before) { _.before_line_height_is_normal = true; _.before_line_height_px = null; }
                            if (is_after) { _.after_line_height_is_normal = true; _.after_line_height_px = null; }
                            found_size = true;
                        }
                    } else if (parseFontSizeKeywordPx(tok, _.font_size_px) != null) {
                        _.applyPseudoStyleDecl(is_before, is_after, "font-size", tok, root_font_px);
                        if (is_before) { _.before_line_height_is_normal = true; _.before_line_height_px = null; }
                        if (is_after) { _.after_line_height_is_normal = true; _.after_line_height_px = null; }
                        found_size = true;
                    }
                } else if (expect_lh) {
                    _.applyPseudoStyleDecl(is_before, is_after, "line-height", tok, root_font_px);
                    expect_lh = false;
                } else {
                    break;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "list-style-position")) {
            if (lp := ListStylePosition.parse(val)) {
                if (is_before) {
                    _.before_list_style_position = lp;
                    _.has_before_list_style_position = true;
                }
                if (is_after) {
                    _.after_list_style_position = lp;
                    _.has_after_list_style_position = true;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "list-style-position")) {
            if (lp := ListStylePosition.parse(val)) {
                if (is_before) {
                    _.before_list_style_position = lp;
                    _.has_before_list_style_position = true;
                }
                if (is_after) {
                    _.after_list_style_position = lp;
                    _.has_after_list_style_position = true;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border")) {
            const bw = Cascade.parseBorderWidthToken(val, root_font_px);
            if (is_before) { _.before_border_top = bw; _.before_border_right = bw; _.before_border_bottom = bw; _.before_border_left = bw; }
            if (is_after) { _.after_border_top = bw; _.after_border_right = bw; _.after_border_bottom = bw; _.after_border_left = bw; }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-width")) {
            let bws: [4]f32 = [0.0; 4];
            let cnt: usize = 0;
            let pos: usize = 0;
            while (cnt < 4) {
                const tok_opt = nextCssValueToken(val, &pos);
                if (tok_opt == null) break;
                bws[cnt] = Cascade.parseBorderWidthToken(tok_opt.?, root_font_px);
                cnt += 1;
            }
            if (cnt > 0) {
                const t_w = bws[0];
                const r_w = if (cnt >= 2) bws[1] else bws[0];
                const b_w = if (cnt >= 3) bws[2] else bws[0];
                const l_w = if (cnt >= 4) bws[3] else r_w;
                if (is_before) { _.before_border_top = t_w; _.before_border_right = r_w; _.before_border_bottom = b_w; _.before_border_left = l_w; }
                if (is_after) { _.after_border_top = t_w; _.after_border_right = r_w; _.after_border_bottom = b_w; _.after_border_left = l_w; }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-top") || std.ascii.eqlIgnoreCase(name, "border-top-width")) {
            const bw = Cascade.parseBorderWidthToken(val, root_font_px);
            if (is_before) _.before_border_top = bw;
            if (is_after) _.after_border_top = bw;
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-right") || std.ascii.eqlIgnoreCase(name, "border-right-width")) {
            const bw = Cascade.parseBorderWidthToken(val, root_font_px);
            if (is_before) _.before_border_right = bw;
            if (is_after) _.after_border_right = bw;
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-bottom") || std.ascii.eqlIgnoreCase(name, "border-bottom-width")) {
            const bw = Cascade.parseBorderWidthToken(val, root_font_px);
            if (is_before) _.before_border_bottom = bw;
            if (is_after) _.after_border_bottom = bw;
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-left") || std.ascii.eqlIgnoreCase(name, "border-left-width")) {
            const bw = Cascade.parseBorderWidthToken(val, root_font_px);
            if (is_before) _.before_border_left = bw;
            if (is_after) _.after_border_left = bw;
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "padding")) {
            if (quad := Cascade.parseBoxQuad(val)) {
                if (is_before) { _.before_padding_top = quad.top; _.before_padding_right = quad.right; _.before_padding_bottom = quad.bottom; _.before_padding_left = quad.left; }
                if (is_after) { _.after_padding_top = quad.top; _.after_padding_right = quad.right; _.after_padding_bottom = quad.bottom; _.after_padding_left = quad.left; }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "padding-top")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (is_before) _.before_padding_top = lpa;
                if (is_after) _.after_padding_top = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "padding-right")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (is_before) _.before_padding_right = lpa;
                if (is_after) _.after_padding_right = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "padding-bottom")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (is_before) _.before_padding_bottom = lpa;
                if (is_after) _.after_padding_bottom = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "padding-left")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (is_before) _.before_padding_left = lpa;
                if (is_after) _.after_padding_left = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "width")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (is_before) _.before_width = LengthPercentageOrAuto.autoVal();
                if (is_after) _.after_width = LengthPercentageOrAuto.autoVal();
            } else if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (is_before) _.before_width = lpa;
                if (is_after) _.after_width = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "height")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (is_before) _.before_height = LengthPercentageOrAuto.autoVal();
                if (is_after) _.after_height = LengthPercentageOrAuto.autoVal();
            } else if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (is_before) _.before_height = lpa;
                if (is_after) _.after_height = lpa;
            }
            return;
        }
    }

    /// Initializes UA default display, margins, paddings, and typography per W3C HTML5 spec.
    fn finalizeTabSize(*_, root_font_px: f32) {
        if (_.has_own_tab_size_lpa) {
            const ts_px = _.own_tab_size_lpa.resolvePx(0.0, _.font_size_px, root_font_px, 0.0, 0.0);
            if (std.math.isFinite(ts_px) && ts_px >= 0.0) {
                _.tab_size = ts_px;
                _.tab_size_is_length = true;
            }
        }
    }

    fn initForNode(*_, node: *const NodeData, parent_style: (*const ComputedStyle)?) {
        // [hidden] attribute takes absolute precedence
        if (node.hasAttribute("hidden")) {
            _.display = Display.none();
            return;
        }

        const tag = HtmlTag.fromStr(node.tag_name);

        switch (tag) {
            .Head, .Style, .Script, .Meta, .Link, .Title, .Template,
            .Param, .Track, .Source, .Noscript, .Datalist => {
                _.display = Display.none();
            },
            .Dialog => {
                if (node.hasAttribute("open")) {
                    _.display = Display.block();
                } else {
                    _.display = Display.none();
                }
            },
            .A, .Abbr, .B, .Bdi, .Bdo, .Cite, .Code, .Data, .Dfn, .Em,
            .I, .Kbd, .Mark, .Q, .S, .Samp, .Small, .Span, .Strong,
            .Sub, .Sup, .Time, .U, .Var, .Wbr, .Label => {
                _.display = Display.inlineFlow();
            },
            .Input => {
                if (t_attr := node.getAttribute("type")) {
                    const t_trim = std.mem.trim(u8, t_attr, " \t\r\n");
                    if (std.ascii.eqlIgnoreCase(t_trim, "hidden")) {
                        _.display = Display.none();
                    } else {
                        _.display = Display.inlineBlock();
                    }
                } else {
                    _.display = Display.inlineBlock();
                }
            },
            .Button, .Select, .Textarea, .Img, .Video, .Audio,
            .Canvas, .Iframe, .Embed, .Object, .Progress, .Meter => {
                _.display = Display.inlineBlock();
            },
            .Table => {
                _.display = Display.table();
                _.box_sizing = BoxSizing.BorderBox;
                _.border_spacing_h = 2.0;
                _.border_spacing_v = 2.0;
            },
            .Thead => {
                _.display = Display.tableHeaderGroup();
            },
            .Tbody => {
                _.display = Display.tableRowGroup();
            },
            .Tfoot => {
                _.display = Display.tableFooterGroup();
            },
            .Tr => {
                _.display = Display.tableRow();
            },
            .Td, .Th => {
                _.display = Display.tableCell();
            },
            .Caption => {
                _.display = Display.tableCaption();
            },
            .Col => {
                _.display = Display.tableColumn();
            },
            .Colgroup => {
                _.display = Display.tableColumnGroup();
            },
            * => {
                _.display = Display.block();
            },
        }

        if (node.hasTag("ruby") || node.hasTag("rb") || node.hasTag("rt") || node.hasTag("rtc")) {
            _.display = Display.inlineFlow();
        } else if (node.hasTag("rp")) {
            _.display = Display.none();
        }

        if (node.hasAttribute("popover")) {
            if (!node.popover_open) {
                _.display = Display.none();
            } else {
                _.position = CssPosition.Fixed;
                _.top = LengthPercentageOrAuto.zeroPx();
                _.right = LengthPercentageOrAuto.zeroPx();
                _.bottom = LengthPercentageOrAuto.zeroPx();
                _.left = LengthPercentageOrAuto.zeroPx();
                _.z_index = 2147483647;
                _.has_z_index = true;
            }
        }

        switch (tag) {
            .Body => {
                _.margin_top = LengthPercentageOrAuto.px(8.0);
                _.margin_right = LengthPercentageOrAuto.px(8.0);
                _.margin_bottom = LengthPercentageOrAuto.px(8.0);
                _.margin_left = LengthPercentageOrAuto.px(8.0);
            },
            .H1 => {
                _.font_size_px = 32.0;
                _.margin_top = LengthPercentageOrAuto.px(21.44);
                _.margin_bottom = LengthPercentageOrAuto.px(21.44);
            },
            .H2 => {
                _.font_size_px = 24.0;
                _.margin_top = LengthPercentageOrAuto.px(19.92);
                _.margin_bottom = LengthPercentageOrAuto.px(19.92);
            },
            .H3 => {
                _.font_size_px = 18.72;
                _.margin_top = LengthPercentageOrAuto.px(18.72);
                _.margin_bottom = LengthPercentageOrAuto.px(18.72);
            },
            .H4 => {
                _.font_size_px = 16.0;
                _.margin_top = LengthPercentageOrAuto.px(21.28);
                _.margin_bottom = LengthPercentageOrAuto.px(21.28);
            },
            .H5 => {
                _.font_size_px = 13.28;
                _.margin_top = LengthPercentageOrAuto.px(22.17);
                _.margin_bottom = LengthPercentageOrAuto.px(22.17);
            },
            .H6 => {
                _.font_size_px = 10.72;
                _.margin_top = LengthPercentageOrAuto.px(24.97);
                _.margin_bottom = LengthPercentageOrAuto.px(24.97);
            },
            .P => {
                _.margin_top = LengthPercentageOrAuto.em(1.0);
                _.margin_bottom = LengthPercentageOrAuto.em(1.0);
            },
            .Ul, .Ol => {
                _.margin_top = LengthPercentageOrAuto.px(16.0);
                _.margin_bottom = LengthPercentageOrAuto.px(16.0);
                _.padding_left = LengthPercentageOrAuto.px(40.0);
            },
            .Blockquote, .Figure => {
                _.margin_top = LengthPercentageOrAuto.px(16.0);
                _.margin_bottom = LengthPercentageOrAuto.px(16.0);
                _.margin_left = LengthPercentageOrAuto.px(40.0);
                _.margin_right = LengthPercentageOrAuto.px(40.0);
            },
            .Hr => {
                _.margin_top = LengthPercentageOrAuto.px(8.0);
                _.margin_bottom = LengthPercentageOrAuto.px(8.0);
                _.border_top_width = 1.0;
                _.border_top_width_raw = 1.0;
                _.border_top_style = 1;
                _.border_color = CssColor.rgb(204, 204, 204);
                _.has_explicit_border_color = true;
            },
            .Button => {
                _.box_sizing = BoxSizing.BorderBox;
                _.padding_top = LengthPercentageOrAuto.px(1.0);
                _.padding_right = LengthPercentageOrAuto.px(6.0);
                _.padding_bottom = LengthPercentageOrAuto.px(1.0);
                _.padding_left = LengthPercentageOrAuto.px(6.0);
                _.background_color = CssColor.rgb(239, 239, 239);
                _.border_top_width = 1.0;
                _.border_right_width = 1.0;
                _.border_bottom_width = 1.0;
                _.border_left_width = 1.0;
                _.border_top_width_raw = 1.0;
                _.border_right_width_raw = 1.0;
                _.border_bottom_width_raw = 1.0;
                _.border_left_width_raw = 1.0;
                _.border_top_style = 1;
                _.border_right_style = 1;
                _.border_bottom_style = 1;
                _.border_left_style = 1;
                _.border_color = CssColor.rgb(118, 118, 118);
                _.has_explicit_border_color = true;
            },
            .Input, .Textarea, .Select => {
                let is_radio_or_checkbox = false;
                if (tag == .Input) {
                    if (t_attr := node.getAttribute("type")) {
                        const t_trim = std.mem.trim(u8, t_attr, " \t\r\n");
                        if (std.ascii.eqlIgnoreCase(t_trim, "radio") || std.ascii.eqlIgnoreCase(t_trim, "checkbox")) {
                            is_radio_or_checkbox = true;
                        }
                    }
                }
                if (!is_radio_or_checkbox) {
                    _.padding_top = LengthPercentageOrAuto.px(2.0);
                    _.padding_right = LengthPercentageOrAuto.px(4.0);
                    _.padding_bottom = LengthPercentageOrAuto.px(2.0);
                    _.padding_left = LengthPercentageOrAuto.px(4.0);
                    _.background_color = CssColor.rgb(255, 255, 255);
                    _.border_top_width = 1.0;
                    _.border_right_width = 1.0;
                    _.border_bottom_width = 1.0;
                    _.border_left_width = 1.0;
                    _.border_top_width_raw = 1.0;
                    _.border_right_width_raw = 1.0;
                    _.border_bottom_width_raw = 1.0;
                    _.border_left_width_raw = 1.0;
                    _.border_top_style = 1;
                    _.border_right_style = 1;
                    _.border_bottom_style = 1;
                    _.border_left_style = 1;
                    _.border_color = CssColor.rgb(118, 118, 118);
                    _.has_explicit_border_color = true;
                }
            },
            .Iframe => {
                _.border_top_width = 2.0;
                _.border_right_width = 2.0;
                _.border_bottom_width = 2.0;
                _.border_left_width = 2.0;
                _.border_top_width_raw = 2.0;
                _.border_right_width_raw = 2.0;
                _.border_bottom_width_raw = 2.0;
                _.border_left_width_raw = 2.0;
                _.border_top_style = 1;
                _.border_right_style = 1;
                _.border_bottom_style = 1;
                _.border_left_style = 1;
            },
            * => {},
        }

        if (node.hasTag("br")) {
            _.display = Display.inlineFlow();
        }
        if (tag == .Svg || node.hasTag("svg")) {
            _.display = Display.inlineFlow();
            _.overflow_x = OverflowMode.Hidden;
            _.overflow_y = OverflowMode.Hidden;
            _.overflow_visible = false;
        }

        if (node.hasTag("pre")) {
            _.white_space = WhiteSpace.Pre;
        }

        if (p := parent_style) {
            _.visibility = p.visibility;
            _.direction = p.direction;
            _.parent_direction = p.direction;
            _.text_align = p.text_align;
            _.parent_text_align = p.text_align;
            _.overflow_wrap = p.overflow_wrap;
            _.parent_overflow_wrap = p.overflow_wrap;
            _.line_break = p.line_break;
            _.parent_line_break = p.line_break;
            _.text_transform_case = p.text_transform_case;
            _.text_transform_full_width = p.text_transform_full_width;
            _.text_transform_full_size_kana = p.text_transform_full_size_kana;
            _.parent_text_transform_case = p.text_transform_case;
            _.parent_text_transform_full_width = p.text_transform_full_width;
            _.parent_text_transform_full_size_kana = p.text_transform_full_size_kana;
            _.parent_z_index = p.z_index;
            _.parent_has_z_index = p.has_z_index;
            _.parent_order = p.order;
            _.scrollbar_color_non_auto = p.scrollbar_color_non_auto;
            _.parent_scrollbar_color_non_auto = p.scrollbar_color_non_auto;
            copyAlignBuf(&_.parent_align_content_buf, &_.parent_align_content_len, p.alignContentStr());
            copyAlignBuf(&_.parent_align_items_buf, &_.parent_align_items_len, p.alignItemsStr());
            copyAlignBuf(&_.parent_align_self_buf, &_.parent_align_self_len, p.alignSelfStr());
            copyAlignBuf(&_.parent_justify_content_buf, &_.parent_justify_content_len, p.justifyContentStr());
            copyAlignBuf(&_.parent_justify_items_buf, &_.parent_justify_items_len, p.justifyItemsStr());
            copyAlignBuf(&_.parent_justify_self_buf, &_.parent_justify_self_len, p.justifySelfStr());
            const p_ji = p.justifyItemsStr();
            if (std.mem.startsWith(u8, p_ji, "legacy ")) {
                copyAlignBuf(&_.justify_items_buf, &_.justify_items_len, p_ji);
            }
            _.parent_display = p.display;
            _.parent_font_size_px = p.font_size_px;
            _.parent_line_height_px = p.resolvedLineHeight();
            _.parent_font_weight = p.font_weight;
            _.parent_zoom = p.parent_zoom * p.zoom;
            _.parent_width = p.width;
            _.parent_height = p.height;
            _.parent_min_width = p.min_width;
            _.parent_min_height = p.min_height;
            _.parent_max_width = p.max_width;
            _.parent_max_height = p.max_height;
            _.parent_bg_pos = p.bg_pos;
            _.parent_bg_color = p.background_color;
            if (p.bg_image_url_len > 0) {
                const pclen = @min(p.bg_image_url_len, _.parent_bg_image_url_buf.len);
                @memcpy(_.parent_bg_image_url_buf[0..pclen], p.bg_image_url_buf[0..pclen]);
                _.parent_bg_image_url_len = pclen;
            } else {
                _.parent_bg_image_url_len = 0;
            }
            _.parent_bg_repeat_x = p.bg_repeat_x;
            _.parent_bg_repeat_y = p.bg_repeat_y;
            _.parent_bg_attachment_fixed = p.bg_attachment_fixed;
            _.parent_bg_size_kw = p.bg_size_kw;
            _.parent_bg_size_w_kind = p.bg_size_w_kind;
            _.parent_bg_size_w_val = p.bg_size_w_val;
            _.parent_bg_size_h_kind = p.bg_size_h_kind;
            _.parent_bg_size_h_val = p.bg_size_h_val;
            _.parent_bg_clip = p.background_clip;
            _.parent_border_top_color = if (p.has_border_top_color) p.border_top_color else p.color;
            _.parent_border_right_color = if (p.has_border_right_color) p.border_right_color else p.color;
            _.parent_border_bottom_color = if (p.has_border_bottom_color) p.border_bottom_color else p.color;
            _.parent_border_left_color = if (p.has_border_left_color) p.border_left_color else p.color;
            _.parent_has_border_top_color = p.has_border_top_color;
            _.parent_has_border_right_color = p.has_border_right_color;
            _.parent_has_border_bottom_color = p.has_border_bottom_color;
            _.parent_has_border_left_color = p.has_border_left_color;
            _.parent_border_top_width = p.border_top_width;
            _.parent_border_right_width = p.border_right_width;
            _.parent_border_bottom_width = p.border_bottom_width;
            _.parent_border_left_width = p.border_left_width;
            _.parent_border_top_style = p.border_top_style;
            _.parent_border_right_style = p.border_right_style;
            _.parent_border_bottom_style = p.border_bottom_style;
            _.parent_border_left_style = p.border_left_style;
            _.writing_mode = p.writing_mode;
            _.parent_writing_mode = p.writing_mode;
            _.ruby_position = p.ruby_position;
            _.parent_ruby_position = p.ruby_position;
            _.text_orientation = p.text_orientation;
            _.parent_text_orientation = p.text_orientation;
            _.list_style_type = p.list_style_type;
            _.list_style_position = p.list_style_position;
            _.has_list_style_image = p.has_list_style_image;
            _.has_quotes = p.has_quotes;
            _.quote_open_len = p.quote_open_len;
            if (p.quote_open_len > 0) {
                std.mem.copyForwards(u8, _.quote_open_buf[0..p.quote_open_len], p.quote_open_buf[0..p.quote_open_len]);
            }
            _.quote_close_len = p.quote_close_len;
            if (p.quote_close_len > 0) {
                std.mem.copyForwards(u8, _.quote_close_buf[0..p.quote_close_len], p.quote_close_buf[0..p.quote_close_len]);
            }
            _.has_list_style_string = p.has_list_style_string;
            _.list_style_string_len = p.list_style_string_len;
            if (p.list_style_string_len > 0) {
                std.mem.copyForwards(u8, _.list_style_string_buf[0..p.list_style_string_len], p.list_style_string_buf[0..p.list_style_string_len]);
            }
            _.custom_list_style_len = p.custom_list_style_len;
            if (p.custom_list_style_len > 0) {
                std.mem.copyForwards(u8, _.custom_list_style_buf[0..p.custom_list_style_len], p.custom_list_style_buf[0..p.custom_list_style_len]);
            }
            _.has_custom_counter_prefix = p.has_custom_counter_prefix;
            _.counter_prefix_len = p.counter_prefix_len;
            if (p.counter_prefix_len > 0) {
                std.mem.copyForwards(u8, _.counter_prefix_buf[0..p.counter_prefix_len], p.counter_prefix_buf[0..p.counter_prefix_len]);
            }
            _.has_custom_counter_suffix = p.has_custom_counter_suffix;
            _.counter_suffix_len = p.counter_suffix_len;
            if (p.counter_suffix_len > 0) {
                std.mem.copyForwards(u8, _.counter_suffix_buf[0..p.counter_suffix_len], p.counter_suffix_buf[0..p.counter_suffix_len]);
            }
            if (!node.hasTag("pre")) {
                _.white_space = p.white_space;
            }
            _.tab_size = p.tab_size;
            _.tab_size_is_length = p.tab_size_is_length;
            if (tag != .H1 && tag != .H2 && tag != .H3 && tag != .H4 && tag != .H5 && tag != .H6) {
                _.font_size_px = p.font_size_px;
            }
            if (node.hasTag("rt") || node.hasTag("rtc")) {
                _.font_size_px = p.font_size_px * 0.5;
            }
            if (node.hasTag("font")) {
                if (size_attr := node.getAttribute("size")) {
                    const fs_trim = std.mem.trim(u8, size_attr, " \t\r\n");
                    if (std.mem.eql(u8, fs_trim, "1")) { _.font_size_px = 9.0; }
                    else if (std.mem.eql(u8, fs_trim, "2")) { _.font_size_px = 13.0; }
                    else if (std.mem.eql(u8, fs_trim, "3")) { _.font_size_px = 16.0; }
                    else if (std.mem.eql(u8, fs_trim, "4")) { _.font_size_px = 18.0; }
                    else if (std.mem.eql(u8, fs_trim, "5")) { _.font_size_px = 24.0; }
                    else if (std.mem.eql(u8, fs_trim, "6")) { _.font_size_px = 32.0; }
                    else if (std.mem.eql(u8, fs_trim, "7")) { _.font_size_px = 48.0; }
                }
            }
            _.has_line_height = p.has_line_height;
            _.line_height_is_number = p.line_height_is_number;
            _.line_height_number = p.line_height_number;
            if (p.line_height_is_number) {
                _.line_height_px = _.font_size_px * p.line_height_number;
            } else {
                _.line_height_px = p.line_height_px;
            }
            _.color = p.color;
            _.inherited_color = p.color;
            _.color_scheme = p.color_scheme;
            _.text_fill_color = p.text_fill_color;
            _.has_text_fill_color = p.has_text_fill_color;
            _.accent_color = p.accent_color;
            _.has_accent_color = p.has_accent_color;
            _.caret_color = p.caret_color;
            _.has_caret_color = p.has_caret_color;
            _.pointer_events_none = p.pointer_events_none;
            _.svg_stroke_width = p.svg_stroke_width;
            if (p.has_fill_current_color) {
                _.has_fill_current_color = true;
                _.background_color = p.color;
            } else if (p.background_color.a > 0 && (tag == .Svg || node.hasTag("use") || node.hasTag("path") || node.hasTag("rect") || node.hasTag("circle") || node.hasTag("g") || node.hasTag("polygon"))) {
                _.background_color = p.background_color;
            }
            if (p.font_family_len > 0) {
                const copy_len = @min(p.font_family_len, _.font_family_buf.len);
                @memcpy(_.font_family_buf[0..copy_len], p.font_family_buf[0..copy_len]);
                _.font_family_len = copy_len;
            }
            _.webfont = p.webfont;
            if (tag != .B && tag != .Strong) {
                _.font_weight = p.font_weight;
            }
            _.border_collapse = p.border_collapse;
            _.parent_border_collapse = p.border_collapse;
            _.parent_container_type = p.container_type;
            const pcn_len = @min(p.container_name_len, _.parent_container_name_buf.len);
            if (pcn_len > 0) {
                @memcpy(_.parent_container_name_buf[0..pcn_len], p.container_name_buf[0..pcn_len]);
            }
            _.parent_container_name_len = pcn_len;
            if (tag != .Table) {
                _.border_spacing_h = p.border_spacing_h;
                _.border_spacing_v = p.border_spacing_v;
            }
            _.word_spacing_px = p.word_spacing_px;
            _.parent_word_spacing_px = p.word_spacing_px;
            _.caption_side = p.caption_side;
            _.parent_caption_side = p.caption_side;
            _.empty_cells_hide = p.empty_cells_hide;
            _.parent_empty_cells_hide = p.empty_cells_hide;
            let dst_cpi: usize = 0;
            let cpi: usize = 0;
            while (cpi < p.custom_prop_count && cpi < 16) : (cpi += 1) {
                const p_cp = p.custom_props[cpi];
                if (!p_cp.is_unset && p_cp.value.len > 0) {
                    _.custom_props[dst_cpi] = CustomProp{
                        name: p_cp.name,
                        value: p_cp.value,
                        inherited_value: p_cp.value,
                        is_unset: false,
                        weight: 0,
                    };
                    dst_cpi += 1;
                }
            }
            _.custom_prop_count = dst_cpi;
        }
        if (tag == .B || tag == .Strong) {
            _.font_weight = 700.0;
        }
        if (tag == .A) {
            if (href := node.getAttribute("href")) {
                const trimmed = std.mem.trim(u8, href, " \t\r\n");
                if (trimmed.len == 0 || trimmed[0] == '#') {
                    _.color = CssColor.rgb(85, 26, 139);
                } else {
                    _.color = CssColor.rgb(0, 0, 238);
                }
                _.text_decoration_underline = true;
            }
        }
    }

    fn getFontFamily(): []const u8 {
        return _.font_family_buf[0.._.font_family_len];
    }

    fn getBeforeContent(): []const u8 {
        if (!_.has_before_content) return "";
        return _.before_content_buf[0.._.before_content_len];
    }

    fn getAfterContent(): []const u8 {
        if (!_.has_after_content) return "";
        return _.after_content_buf[0.._.after_content_len];
    }

    fn hasFontFamily(name: []const u8): bool {
        if (_.font_family_len == 0) return false;
        const ff = _.font_family_buf[0.._.font_family_len];
        let it = std.mem.splitScalar(u8, ff, ',');
        while (tok := it.next()) {
            const trimmed = std.mem.trim(u8, tok, " \t\r\n'\"");
            if (std.ascii.eqlIgnoreCase(trimmed, name)) return true;
        }
        return false;
    }

    fn tryClaimSlot(*_, slot: usize, weight: u64): bool {
        if (weight >= _.weights[slot]) {
            _.weights[slot] = weight;
            return true;
        }
        return false;
    }

    /// Maps logical side (0=block-start, 1=block-end, 2=inline-start, 3=inline-end)
    /// to physical side (0=top, 1=right, 2=bottom, 3=left) per writing-mode and direction.
    fn resolveLogicalSide(logical: u8): u8 {
        const is_rtl = _.direction == Direction.Rtl;
        if (_.writing_mode == WritingMode.HorizontalTb) {
            if (logical == 0) return 0;
            if (logical == 1) return 2;
            if (logical == 2) return if (is_rtl) @as(u8, 1) else @as(u8, 3);
            return if (is_rtl) @as(u8, 3) else @as(u8, 1);
        }
        if (_.writing_mode == WritingMode.VerticalRl || _.writing_mode == WritingMode.SidewaysRl) {
            if (logical == 0) return 1;
            if (logical == 1) return 3;
            if (logical == 2) return if (is_rtl) @as(u8, 2) else @as(u8, 0);
            return if (is_rtl) @as(u8, 0) else @as(u8, 2);
        }
        if (_.writing_mode == WritingMode.SidewaysLr) {
            if (logical == 0) return 3;
            if (logical == 1) return 1;
            if (logical == 2) return if (is_rtl) @as(u8, 0) else @as(u8, 2);
            return if (is_rtl) @as(u8, 2) else @as(u8, 0);
        }
        // VerticalLr
        if (logical == 0) return 3;
        if (logical == 1) return 1;
        if (logical == 2) return if (is_rtl) @as(u8, 2) else @as(u8, 0);
        return if (is_rtl) @as(u8, 0) else @as(u8, 2);
    }

    fn applyPhysicalInset(*_, side: u8, lpa: LengthPercentageOrAuto, weight: u64) {
        if (side == 0) {
            if (_.tryClaimSlot(PROP_TOP, weight)) _.top = lpa;
        } else if (side == 1) {
            if (_.tryClaimSlot(PROP_RIGHT, weight)) _.right = lpa;
        } else if (side == 2) {
            if (_.tryClaimSlot(PROP_BOTTOM, weight)) _.bottom = lpa;
        } else {
            if (_.tryClaimSlot(PROP_LEFT, weight)) _.left = lpa;
        }
    }

    fn recordLogicalPadding(*_, side: u8, lpa: LengthPercentageOrAuto, weight: u64) {
        const idx = @as(usize, side);
        if (idx < 4 && weight >= _.logical_pad_weights[idx]) {
            _.logical_pad[idx] = lpa;
            _.logical_pad_weights[idx] = weight;
        }
    }

    fn finalizeBorders(*_) {
        const fs = if (_.font_size_px > 0.0) _.font_size_px else 16.0;
        _.border_top_width = if (_.border_top_style != 1) 0.0 else resolveRawBorderWidth(_.border_top_width_raw, _.border_top_width_unit, fs);
        _.border_right_width = if (_.border_right_style != 1) 0.0 else resolveRawBorderWidth(_.border_right_width_raw, _.border_right_width_unit, fs);
        _.border_bottom_width = if (_.border_bottom_style != 1) 0.0 else resolveRawBorderWidth(_.border_bottom_width_raw, _.border_bottom_width_unit, fs);
        _.border_left_width = if (_.border_left_style != 1) 0.0 else resolveRawBorderWidth(_.border_left_width_raw, _.border_left_width_unit, fs);
        let lside: u8 = 0;
        while (lside < 4) : (lside += 1) {
            const w = _.logical_pad_weights[@as(usize, lside)];
            if (w > 0) {
                _.applyPhysicalPadding(_.resolveLogicalSide(lside), _.logical_pad[@as(usize, lside)], w);
            }
        }
    }

    fn applyPhysicalBorderWidthParsed(*_, side: u8, bw: ParsedBorderWidth, weight: u64) {
        if (side == 0) {
            if (_.tryClaimSlot(PROP_BORDER_TOP, weight)) { _.border_top_width_raw = bw.value; _.border_top_width_unit = bw.unit; }
        } else if (side == 1) {
            if (_.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { _.border_right_width_raw = bw.value; _.border_right_width_unit = bw.unit; }
        } else if (side == 2) {
            if (_.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { _.border_bottom_width_raw = bw.value; _.border_bottom_width_unit = bw.unit; }
        } else {
            if (_.tryClaimSlot(PROP_BORDER_LEFT, weight)) { _.border_left_width_raw = bw.value; _.border_left_width_unit = bw.unit; }
        }
    }

    fn applyPhysicalBorderStyle(*_, side: u8, st: u8, weight: u64) {
        if (side == 0) {
            if (_.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) _.border_top_style = st;
        } else if (side == 1) {
            if (_.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) _.border_right_style = st;
        } else if (side == 2) {
            if (_.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) _.border_bottom_style = st;
        } else {
            if (_.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) _.border_left_style = st;
        }
    }

    fn applyPhysicalBorderWidth(*_, side: u8, bw: f32, weight: u64) {
        _.applyPhysicalBorderWidthParsed(side, ParsedBorderWidth { value: bw, unit: 0 }, weight);
    }

    fn applyPhysicalBorderColor(*_, side: u8, c: CssColor, weight: u64) {
        if (side == 0) {
            if (_.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { _.border_top_color = c; _.has_border_top_color = true; }
        } else if (side == 1) {
            if (_.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { _.border_right_color = c; _.has_border_right_color = true; }
        } else if (side == 2) {
            if (_.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { _.border_bottom_color = c; _.has_border_bottom_color = true; }
        } else {
            if (_.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { _.border_left_color = c; _.has_border_left_color = true; }
        }
    }

    fn applyPhysicalPadding(*_, side: u8, lpa: LengthPercentageOrAuto, weight: u64) {
        if (side == 0) {
            if (_.tryClaimSlot(PROP_PADDING_TOP, weight)) _.padding_top = lpa;
        } else if (side == 1) {
            if (_.tryClaimSlot(PROP_PADDING_RIGHT, weight)) _.padding_right = lpa;
        } else if (side == 2) {
            if (_.tryClaimSlot(PROP_PADDING_BOTTOM, weight)) _.padding_bottom = lpa;
        } else {
            if (_.tryClaimSlot(PROP_PADDING_LEFT, weight)) _.padding_left = lpa;
        }
    }

    /// Extracts resolved visual paint parameters for software rasterization (`painter.cp`).
    fn extractPaintStyle(
        box_width: f32,
        root_font_px: f32,
        viewport_w: f32,
        viewport_h: f32,
    ): ResolvedPaintStyle {
        let bg = if (_.has_fill_current_color) _.color else _.background_color;
        let txt = _.color;
        let txt_fill = if (_.has_text_fill_color) _.text_fill_color else _.color;
        // Per CSS spec, if border-color is not explicitly set, it defaults to `currentColor` (`_.color`)
        let bdr = if (_.has_explicit_border_color) _.border_color else _.color;
        let bdr_t = if (_.has_border_top_color) _.border_top_color else bdr;
        let bdr_r = if (_.has_border_right_color) _.border_right_color else bdr;
        let bdr_b = if (_.has_border_bottom_color) _.border_bottom_color else bdr;
        let bdr_l = if (_.has_border_left_color) _.border_left_color else bdr;
        let out_col = if (_.outline_style_none || _.outline_width <= 0.0)
            CssColor.rgba(0, 0, 0, 0)
        else if (_.outline_color_auto)
            (if (_.outline_style_auto) CssColor.rgba(0, 0, 0, 0) else _.color)
        else if (_.outline_color_invert)
            CssColor.rgba(0, 0, 0, 0)
        else if (_.has_explicit_outline_color)
            _.outline_color
        else
            _.color;
        let shadow = _.box_shadow;
        if (shadow.has_shadow && !shadow.has_color) {
            shadow.color = _.color;
        }

        const op = std.math.clamp(_.opacity, 0.0, 1.0);
        let cg = _.conic_gradient;
        let bg_grad = _.bg_gradient;
        if (bg_grad.kind != BgGradientKind.None && _.bg_clip_count > 0) {
            bg_grad.clip_text = _.bg_clip_is_text[_.bg_gradient_layer_idx % _.bg_clip_count];
        } else {
            bg_grad.clip_text = false;
        }
        if (op < 1.0) {
            bg.a = @intFromFloat(@as(f32, @floatFromInt(bg.a)) * op);
            txt.a = @intFromFloat(@as(f32, @floatFromInt(txt.a)) * op);
            txt_fill.a = @intFromFloat(@as(f32, @floatFromInt(txt_fill.a)) * op);
            bdr.a = @intFromFloat(@as(f32, @floatFromInt(bdr.a)) * op);
            bdr_t.a = @intFromFloat(@as(f32, @floatFromInt(bdr_t.a)) * op);
            bdr_r.a = @intFromFloat(@as(f32, @floatFromInt(bdr_r.a)) * op);
            bdr_b.a = @intFromFloat(@as(f32, @floatFromInt(bdr_b.a)) * op);
            bdr_l.a = @intFromFloat(@as(f32, @floatFromInt(bdr_l.a)) * op);
            out_col.a = @intFromFloat(@as(f32, @floatFromInt(out_col.a)) * op);
            if (shadow.has_shadow) {
                shadow.color.a = @intFromFloat(@as(f32, @floatFromInt(shadow.color.a)) * op);
            }
            if (cg.has_gradient) {
                let si: usize = 0;
                while (si < cg.stop_count) : (si += 1) {
                    cg.stops[si].color.a = @intFromFloat(@as(f32, @floatFromInt(cg.stops[si].color.a)) * op);
                }
            }
            if (bg_grad.kind != BgGradientKind.None) {
                let gi: usize = 0;
                while (gi < bg_grad.stop_count) : (gi += 1) {
                    bg_grad.stops[gi].color.a = @intFromFloat(@as(f32, @floatFromInt(bg_grad.stops[gi].color.a)) * op);
                }
            }
        }

        const radius_px = _.border_radius.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h);
        const tl_r = _.border_tl_radius.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h);
        const tr_r = _.border_tr_radius.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h);
        const br_r = _.border_br_radius.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h);
        const bl_r = _.border_bl_radius.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h);
        const tl_ry = if (_.has_border_tl_radius_y) _.border_tl_radius_y.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h) else tl_r;
        const tr_ry = if (_.has_border_tr_radius_y) _.border_tr_radius_y.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h) else tr_r;
        const br_ry = if (_.has_border_br_radius_y) _.border_br_radius_y.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h) else br_r;
        const bl_ry = if (_.has_border_bl_radius_y) _.border_bl_radius_y.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h) else bl_r;
        const has_elliptical_r = (tl_ry != tl_r || tr_ry != tr_r || br_ry != br_r || bl_ry != bl_r);
        const bw_px = @max(@max(_.border_top_width, _.border_right_width), @max(_.border_bottom_width, _.border_left_width));
        const pad_t = _.padding_top.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h);
        const pad_r = _.padding_right.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h);
        const pad_b = _.padding_bottom.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h);
        const pad_l = _.padding_left.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h);

        return ResolvedPaintStyle {
            bg_color: bg,
            border_color: bdr,
            border_top_color: bdr_t,
            border_right_color: bdr_r,
            border_bottom_color: bdr_b,
            border_left_color: bdr_l,
            border_top_width: _.border_top_width,
            border_right_width: _.border_right_width,
            border_bottom_width: _.border_bottom_width,
            border_left_width: _.border_left_width,
            text_color: txt,
            text_fill_color: txt_fill,
            has_text_fill_color: _.has_text_fill_color,
            text_decoration_underline: _.text_decoration_underline,
            text_decoration_line_through: _.text_decoration_line_through,
            text_decoration_overline: _.text_decoration_overline,
            accent_color: _.accent_color,
            has_accent_color: _.has_accent_color,
            caret_color: _.caret_color,
            has_caret_color: _.has_caret_color,
            border_width: bw_px,
            border_radius: radius_px,
            border_tl_radius: tl_r,
            border_tr_radius: tr_r,
            border_br_radius: br_r,
            border_bl_radius: bl_r,
            border_tl_radius_y: tl_ry,
            border_tr_radius_y: tr_ry,
            border_br_radius_y: br_ry,
            border_bl_radius_y: bl_ry,
            has_elliptical_border_radius: has_elliptical_r,
            corner_shape_tl: _.corner_shape_tl,
            corner_shape_tr: _.corner_shape_tr,
            corner_shape_br: _.corner_shape_br,
            corner_shape_bl: _.corner_shape_bl,
            outline_width: if (_.outline_style_none) 0.0 else _.outline_width,
            outline_color: out_col,
            outline_offset: _.outline_offset,
            box_shadow: shadow,
            font_size_px: _.font_size_px,
            conic_gradient: cg,
            bg_gradient: bg_grad,
            background_clip: _.background_clip,
            mask_image_kind: _.mask_image_kind,
            mask_gradient: _.mask_gradient,
            mask_image_url: _.mask_image_url,
            padding_top: pad_t,
            padding_right: pad_r,
            padding_bottom: pad_b,
            padding_left: pad_l,
        };
    }

    fn serializeAccentColor(buf: []u8): []const u8 {
        if (!_.has_accent_color) return "auto";
        if (_.accent_color.a == 255) {
            return std.fmt.bufPrint(buf, "rgb({d}, {d}, {d})", .{ _.accent_color.r, _.accent_color.g, _.accent_color.b }) catch "auto";
        }
        const a_f: f32 = @as(f32, @floatFromInt(_.accent_color.a)) / 255.0;
        return std.fmt.bufPrint(buf, "rgba({d}, {d}, {d}, {d:.2})", .{ _.accent_color.r, _.accent_color.g, _.accent_color.b, a_f }) catch "auto";
    }

    static fn unescapeCssIdentBuf(raw: []const u8, out: []u8): []const u8 {
        if (std.mem.indexOfScalar(u8, raw, '\\') == null) {
            const take = @min(raw.len, out.len);
            @memcpy(out[0..take], raw[0..take]);
            return out[0..take];
        }
        let i: usize = 0;
        let len: usize = 0;
        while (i < raw.len && len < out.len) {
            if (raw[i] == '\\' && i + 1 < raw.len) {
                i += 1;
                const c = raw[i];
                const is_hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
                if (is_hex) {
                    let cp: u32 = 0;
                    let digits: usize = 0;
                    while (i < raw.len && digits < 6) : (digits += 1) {
                        const h = raw[i];
                        let d: u32 = 0;
                        if (h >= '0' && h <= '9') d = @as(u32, h - '0');
                        else if (h >= 'a' && h <= 'f') d = @as(u32, h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') d = @as(u32, h - 'A' + 10);
                        else break;
                        cp = (cp << 4) | d;
                        i += 1;
                    }
                    if (i < raw.len && (raw[i] == ' ' || raw[i] == '\t' || raw[i] == '\r' || raw[i] == '\n')) {
                        i += 1;
                    }
                    if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
                    let utf8_buf: [4]u8 = undefined;
                    const ulen = std.unicode.utf8Encode(@as(u21, @intCast(cp)), &utf8_buf) catch 0;
                    const take = @min(ulen, out.len - len);
                    @memcpy(out[len .. len + take], utf8_buf[0..take]);
                    len += take;
                } else {
                    out[len] = c;
                    len += 1;
                    i += 1;
                }
            } else {
                out[len] = raw[i];
                len += 1;
                i += 1;
            }
        }
        return out[0..len];
    }

    static fn eqlCssCustomPropName(a: []const u8, b: []const u8): bool {
        if (std.mem.indexOfScalar(u8, a, '\\') == null && std.mem.indexOfScalar(u8, b, '\\') == null) {
            return std.mem.eql(u8, a, b);
        }
        let ba: [128]u8 = undefined;
        let bb: [128]u8 = undefined;
        return std.mem.eql(u8, ComputedStyle.unescapeCssIdentBuf(a, &ba), ComputedStyle.unescapeCssIdentBuf(b, &bb));
    }

    static fn isCustomPropName(raw_name: []const u8): bool {
        if (std.mem.indexOfScalar(u8, raw_name, '\\') == null) {
            return raw_name.len > 2 && std.mem.startsWith(u8, raw_name, "--");
        }
        let buf: [128]u8 = undefined;
        const unesc = ComputedStyle.unescapeCssIdentBuf(raw_name, &buf);
        return unesc.len > 2 && std.mem.startsWith(u8, unesc, "--");
    }

    fn setCustomProp(*_, name: []const u8, value: []const u8, weight: u64) {
        let i: usize = 0;
        while (i < _.custom_prop_count) : (i += 1) {
            if (ComputedStyle.eqlCssCustomPropName(_.custom_props[i].name, name)) {
                if (weight >= _.custom_props[i].weight) {
                    _.custom_props[i].value = value;
                    _.custom_props[i].is_unset = false;
                    _.custom_props[i].weight = weight;
                }
                return;
            }
        }
        if (_.custom_prop_count < 16) {
            _.custom_props[_.custom_prop_count] = CustomProp{
                name: name,
                value: value,
                inherited_value: "",
                is_unset: false,
                weight: weight,
            };
            _.custom_prop_count += 1;
        }
    }

    fn setCustomPropWide(*_, name: []const u8, use_inherit: bool, weight: u64) {
        let i: usize = 0;
        while (i < _.custom_prop_count) : (i += 1) {
            if (ComputedStyle.eqlCssCustomPropName(_.custom_props[i].name, name)) {
                if (weight >= _.custom_props[i].weight) {
                    if (use_inherit && _.custom_props[i].inherited_value.len > 0) {
                        _.custom_props[i].value = _.custom_props[i].inherited_value;
                        _.custom_props[i].is_unset = false;
                    } else {
                        _.custom_props[i].value = "";
                        _.custom_props[i].is_unset = true;
                    }
                    _.custom_props[i].weight = weight;
                }
                return;
            }
        }
        if (!use_inherit && _.custom_prop_count < 16) {
            _.custom_props[_.custom_prop_count] = CustomProp{
                name: name,
                value: "",
                inherited_value: "",
                is_unset: true,
                weight: weight,
            };
            _.custom_prop_count += 1;
        }
    }

    fn getCustomProp(name: []const u8): ([]const u8)? {
        let i: usize = 0;
        while (i < _.custom_prop_count) : (i += 1) {
            if (ComputedStyle.eqlCssCustomPropName(_.custom_props[i].name, name)) {
                if (_.custom_props[i].is_unset) return null;
                return _.custom_props[i].value;
            }
        }
        return null;
    }

    static fn hasVarCallIgnoreCase(raw: []const u8): bool {
        if (raw.len < 4) return false;
        let i: usize = 0;
        while (i + 4 <= raw.len) : (i += 1) {
            if (std.ascii.eqlIgnoreCase(raw[i .. i + 4], "var(")) return true;
        }
        return false;
    }

    static fn stripCssCommentsBuf(raw: []const u8, out: []u8): []const u8 {
        if (std.mem.indexOf(u8, raw, "/*") == null) {
            const take = @min(raw.len, out.len);
            @memcpy(out[0..take], raw[0..take]);
            return out[0..take];
        }
        let i: usize = 0;
        let len: usize = 0;
        let in_sq = false;
        let in_dq = false;
        while (i < raw.len && len < out.len) {
            const c = raw[i];
            if (in_sq) {
                out[len] = c;
                len += 1;
                if (c == '\\' && i + 1 < raw.len && len < out.len) {
                    i += 1;
                    out[len] = raw[i];
                    len += 1;
                } else if (c == '\'') {
                    in_sq = false;
                }
                i += 1;
                continue;
            }
            if (in_dq) {
                out[len] = c;
                len += 1;
                if (c == '\\' && i + 1 < raw.len && len < out.len) {
                    i += 1;
                    out[len] = raw[i];
                    len += 1;
                } else if (c == '"') {
                    in_dq = false;
                }
                i += 1;
                continue;
            }
            if (c == '\'') { in_sq = true; out[len] = c; len += 1; i += 1; continue; }
            if (c == '"') { in_dq = true; out[len] = c; len += 1; i += 1; continue; }
            if (c == '/' && i + 1 < raw.len && raw[i + 1] == '*') {
                i += 2;
                while (i + 1 < raw.len) : (i += 1) {
                    if (raw[i] == '*' && raw[i + 1] == '/') {
                        i += 2;
                        break;
                    }
                }
                if (i + 1 >= raw.len) i = raw.len;
                continue;
            }
            out[len] = c;
            len += 1;
            i += 1;
        }
        return out[0..len];
    }

    fn customPropHasCycle(target_name: []const u8, depth: u32): bool {
        if (depth >= 8) return true;
        const val = _.getCustomProp(target_name) ?? return false;
        if (!ComputedStyle.hasVarCallIgnoreCase(val)) return false;
        let i: usize = 0;
        while (i + 4 <= val.len) : (i += 1) {
            if (std.ascii.eqlIgnoreCase(val[i .. i + 4], "var(")) {
                let k: usize = i + 4;
                while (k < val.len && val[k] != ',' && val[k] != ')') : (k += 1) {}
                const dep_name = std.mem.trim(u8, val[i + 4 .. k], " \t\r\n");
                if (ComputedStyle.eqlCssCustomPropName(dep_name, target_name)) return true;
                if (_.customPropHasCycle(dep_name, depth + 1)) return true;
            }
        }
        return false;
    }

    fn resolveVarExprBuf(
        raw: []const u8,
        out_buf: []u8,
        syntax_invalid: *bool,
        computed_invalid: *bool,
    ): []const u8 {
        syntax_invalid.* = false;
        computed_invalid.* = false;
        if (!ComputedStyle.hasVarCallIgnoreCase(raw)) {
            return std.mem.trim(u8, raw, " \t\r\n");
        }
        let work_a: [1024]u8 = undefined;
        let work_b: [1024]u8 = undefined;
        const stripped = ComputedStyle.stripCssCommentsBuf(raw, &work_a);
        let cur_len: usize = stripped.len;
        let use_a = true;
        let pass: u32 = 0;
        while (pass < 8) : (pass += 1) {
            const cur = if (use_a) work_a[0..cur_len] else work_b[0..cur_len];
            let dst = if (use_a) work_b[0..] else work_a[0..];
            let out_len: usize = 0;
            let i: usize = 0;
            let replaced = false;
            while (i < cur.len) {
                if (i + 4 <= cur.len && std.ascii.eqlIgnoreCase(cur[i .. i + 4], "var(")) {
                    let depth: i32 = 1;
                    let j: usize = i + 4;
                    let in_sq = false;
                    let in_dq = false;
                    let had_bad_str = false;
                    while (j < cur.len && depth > 0) : (j += 1) {
                        const c = cur[j];
                        if (in_sq) {
                            if (c == '\\' && j + 1 < cur.len) { j += 1; continue; }
                            if (c == '\n' || c == '\r') { had_bad_str = true; in_sq = false; continue; }
                            if (c == '\'') in_sq = false;
                            continue;
                        }
                        if (in_dq) {
                            if (c == '\\' && j + 1 < cur.len) { j += 1; continue; }
                            if (c == '\n' || c == '\r') { had_bad_str = true; in_dq = false; continue; }
                            if (c == '"') in_dq = false;
                            continue;
                        }
                        if (c == '\'') { in_sq = true; continue; }
                        if (c == '"') { in_dq = true; continue; }
                        if (c == '(') depth += 1;
                        else if (c == ')') depth -= 1;
                    }
                    if (had_bad_str) {
                        syntax_invalid.* = true;
                        return "";
                    }
                    let closed_buf: [1024]u8 = undefined;
                    let inner: []const u8 = "";
                    if (depth == 0) {
                        inner = cur[i + 4 .. j - 1];
                    } else {
                        // CSS Syntax Level 3: EOF implicitly closes open strings and var( functions
                        const raw_inner = cur[i + 4 .. cur.len];
                        const take_in = @min(raw_inner.len, closed_buf.len - 10);
                        @memcpy(closed_buf[0..take_in], raw_inner[0..take_in]);
                        let clen: usize = take_in;
                        if (in_sq && clen < closed_buf.len) {
                            closed_buf[clen] = '\'';
                            clen += 1;
                        } else if (in_dq && clen < closed_buf.len) {
                            closed_buf[clen] = '"';
                            clen += 1;
                        }
                        let extra: i32 = 1;
                        while (extra < depth && clen < closed_buf.len) : (extra += 1) {
                            closed_buf[clen] = ')';
                            clen += 1;
                        }
                        inner = closed_buf[0..clen];
                    }
                    if (!ComputedStyle.isValidVarCall(inner)) {
                        syntax_invalid.* = true;
                        return "";
                    }
                    // Find top-level comma
                    let cdepth: i32 = 0;
                    let c_sq = false;
                    let c_dq = false;
                    let comma_idx: usize? = null;
                    let k: usize = 0;
                    while (k < inner.len) : (k += 1) {
                        const ch = inner[k];
                        if (c_sq) {
                            if (ch == '\\' && k + 1 < inner.len) { k += 1; continue; }
                            if (ch == '\'') c_sq = false;
                            continue;
                        }
                        if (c_dq) {
                            if (ch == '\\' && k + 1 < inner.len) { k += 1; continue; }
                            if (ch == '"') c_dq = false;
                            continue;
                        }
                        if (ch == '\'') { c_sq = true; continue; }
                        if (ch == '"') { c_dq = true; continue; }
                        if (ch == '(' || ch == '[' || ch == '{') cdepth += 1;
                        else if (ch == ')' || ch == ']' || ch == '}') { if (cdepth > 0) cdepth -= 1; }
                        else if (ch == ',' && cdepth == 0) { comma_idx = k; break; }
                    }
                    const var_name = std.mem.trim(u8, if (comma_idx != null) inner[0..comma_idx.?] else inner, " \t\r\n");
                    let sub_val: []const u8 = "";
                    let have_val = false;
                    if (resolved := _.getCustomProp(var_name)) {
                        if (!_.customPropHasCycle(var_name, 0)) {
                            sub_val = resolved;
                            have_val = true;
                        }
                    }
                    if (!have_val) {
                        if (comma_idx != null) {
                            sub_val = inner[comma_idx.? + 1 ..];
                        } else {
                            computed_invalid.* = true;
                            return "";
                        }
                    }
                    const take = @min(sub_val.len, dst.len - out_len);
                    @memcpy(dst[out_len .. out_len + take], sub_val[0..take]);
                    out_len += take;
                    if (j < cur.len && out_len < dst.len) {
                        const next_is_var = (j + 4 <= cur.len && std.ascii.eqlIgnoreCase(cur[j .. j + 4], "var("));
                        const prev_ident = (take > 0 && cssIsIdentChar(dst[out_len - 1]));
                        const next_ident = cssIsIdentChar(cur[j]);
                        if (next_is_var || (prev_ident && next_ident)) {
                            dst[out_len] = ' ';
                            out_len += 1;
                        }
                    }
                    i = j;
                    replaced = true;
                } else {
                    if (out_len < dst.len) {
                        dst[out_len] = cur[i];
                        out_len += 1;
                    }
                    i += 1;
                }
            }
            cur_len = out_len;
            use_a = !use_a;
            if (!replaced) break;
        }
        const final_slice = if (use_a) work_a[0..cur_len] else work_b[0..cur_len];
        if (ComputedStyle.hasVarCallIgnoreCase(final_slice)) {
            computed_invalid.* = true;
            return "";
        }
        const trimmed = std.mem.trim(u8, final_slice, " \t\r\n");
        const take_out = @min(trimmed.len, out_buf.len);
        @memcpy(out_buf[0..take_out], trimmed[0..take_out]);
        return out_buf[0..take_out];
    }

    fn resolveVarValue(raw: []const u8): []const u8 {
        let cur = std.mem.trim(u8, raw, " \t\r\n");
        let depth: u32 = 0;
        while (depth < 8) : (depth += 1) {
            if (cur.len < 6) break;
            if (!std.ascii.startsWithIgnoreCase(cur, "var(")) break;
            if (cur[cur.len - 1] != ')') break;
            const inner = std.mem.trim(u8, cur[4 .. cur.len - 1], " \t\r\n");
            let var_name = inner;
            let fallback: []const u8 = "";
            if (comma := std.mem.indexOfScalar(u8, inner, ',')) {
                var_name = std.mem.trim(u8, inner[0..comma], " \t\r\n");
                fallback = std.mem.trim(u8, inner[comma + 1 ..], " \t\r\n");
            }
            if (resolved := _.getCustomProp(var_name)) {
                cur = std.mem.trim(u8, resolved, " \t\r\n");
            } else if (fallback.len > 0) {
                cur = fallback;
            } else {
                return "";
            }
        }
        return cur;
    }

    /// Applies a single `CssProperty` with prepacked 64-bit `weight` onto this ComputedStyle.
    static fn isValidVarCall(inner: []const u8): bool {
        // Split top-level comma inside var(...)
        let depth: i32 = 0;
        let in_sq = false;
        let in_dq = false;
        let comma_idx: usize? = null;
        let i: usize = 0;
        while (i < inner.len) : (i += 1) {
            const c = inner[i];
            if (in_sq) {
                if (c == '\\' && i + 1 < inner.len) { i += 1; continue; }
                if (c == '\'') in_sq = false;
                continue;
            }
            if (in_dq) {
                if (c == '\\' && i + 1 < inner.len) { i += 1; continue; }
                if (c == '"') in_dq = false;
                continue;
            }
            if (c == '\'') { in_sq = true; continue; }
            if (c == '"') { in_dq = true; continue; }
            if (c == '(' || c == '[' || c == '{') { depth += 1; continue; }
            if (c == ')' || c == ']' || c == '}') {
                if (depth == 0) return false;
                depth -= 1;
                continue;
            }
            if (c == ',' && depth == 0) {
                comma_idx = i;
                break;
            }
        }
        if (in_sq || in_dq || depth != 0) return false;
        const name_raw = if (comma_idx != null) inner[0..comma_idx.?] else inner;
        const name_trim = std.mem.trim(u8, name_raw, " \t\r\n");
        if (name_trim.len == 0) return false;
        if (name_trim[0] == '{') {
            if (name_trim[name_trim.len - 1] != '}') return false;
            const b_inner = std.mem.trim(u8, name_trim[1 .. name_trim.len - 1], " \t\r\n");
            if (b_inner.len == 0) return false;
        } else {
            if (std.mem.indexOfAny(u8, name_trim, "{}") != null) return false;
        }
        if (comma_idx != null) {
            const fb = inner[comma_idx.? + 1 ..];
            if (!ComputedStyle.isValidDeclValueInner(fb, true)) return false;
        }
        return true;
    }

    static fn isValidDeclValueInner(raw: []const u8, allow_empty: bool): bool {
        const trimmed = std.mem.trim(u8, raw, " \t\r\n");
        if (!allow_empty && raw.len == 0) return false;
        if (!allow_empty && trimmed.len == 0 && raw.len == 0) return false;
        let stack: [64]u8 = undefined;
        let sp: usize = 0;
        let in_sq = false;
        let in_dq = false;
        let i: usize = 0;
        while (i < raw.len) : (i += 1) {
            const c = raw[i];
            if (in_sq) {
                if (c == '\\' && i + 1 < raw.len) { i += 1; continue; }
                if (c == '\n' || c == '\r') return false;
                if (c == '\'') in_sq = false;
                continue;
            }
            if (in_dq) {
                if (c == '\\' && i + 1 < raw.len) { i += 1; continue; }
                if (c == '\n' || c == '\r') return false;
                if (c == '"') in_dq = false;
                continue;
            }
            if (c == '\'') { in_sq = true; continue; }
            if (c == '"') { in_dq = true; continue; }
            if (sp == 0 && (c == '!' || c == ';')) {
                const is_cdo = (c == '!' && i >= 1 && raw[i - 1] == '<' && i + 2 < raw.len && raw[i + 1] == '-' && raw[i + 2] == '-');
                if (!is_cdo) return false;
            }
            if (c == '(' || c == '[' || c == '{') {
                // Check var(...)
                if (c == '(' && i >= 3) {
                    const prev3 = raw[i - 3 .. i];
                    const is_ident_boundary = (i == 3) || (!std.ascii.isAlphanumeric(raw[i - 4]) && raw[i - 4] != '_' && raw[i - 4] != '-');
                    if (is_ident_boundary && std.ascii.eqlIgnoreCase(prev3, "var")) {
                        // Find matching ')'
                        let vdepth: i32 = 1;
                        let vsq = false;
                        let vdq = false;
                        let j = i + 1;
                        while (j < raw.len && vdepth > 0) : (j += 1) {
                            const vc = raw[j];
                            if (vsq) {
                                if (vc == '\\' && j + 1 < raw.len) { j += 1; continue; }
                                if (vc == '\'') vsq = false;
                                continue;
                            }
                            if (vdq) {
                                if (vc == '\\' && j + 1 < raw.len) { j += 1; continue; }
                                if (vc == '"') vdq = false;
                                continue;
                            }
                            if (vc == '\'') { vsq = true; continue; }
                            if (vc == '"') { vdq = true; continue; }
                            if (vc == '(') vdepth += 1;
                            else if (vc == ')') vdepth -= 1;
                        }
                        if (vdepth != 0) return false;
                        if (!ComputedStyle.isValidVarCall(raw[i + 1 .. j - 1])) return false;
                        i = j - 1;
                        continue;
                    }
                }
                if (sp >= 64) return false;
                stack[sp] = c;
                sp += 1;
                continue;
            }
            if (c == ')' || c == ']' || c == '}') {
                if (sp == 0) return false;
                const open = stack[sp - 1];
                if ((c == ')' && open != '(') || (c == ']' && open != '[') || (c == '}' && open != '{')) return false;
                sp -= 1;
                continue;
            }
        }
        return !in_sq && !in_dq && sp == 0;
    }

    static fn isValidCustomPropValue(raw: []const u8): bool {
        if (raw.len == 0) return false;
        return ComputedStyle.isValidDeclValueInner(raw, false);
    }

    fn resolveAllCustomProps(*_) {
        if (_.custom_prop_count == 0) return;
        let has_any_var = false;
        let ci: usize = 0;
        while (ci < _.custom_prop_count) : (ci += 1) {
            if (!_.custom_props[ci].is_unset && ComputedStyle.hasVarCallIgnoreCase(_.custom_props[ci].value)) {
                has_any_var = true;
                break;
            }
        }
        if (!has_any_var) return;
        let new_vals: [16][]const u8 = [""; 16];
        let new_unset: [16]bool = [false; 16];
        let i: usize = 0;
        while (i < _.custom_prop_count) : (i += 1) {
            const cp = _.custom_props[i];
            if (cp.is_unset) {
                new_unset[i] = true;
                continue;
            }
            if (!ComputedStyle.hasVarCallIgnoreCase(cp.value)) {
                new_vals[i] = cp.value;
                continue;
            }
            if (_.customPropHasCycle(cp.name, 0)) {
                new_unset[i] = true;
                continue;
            }
            let tmp_buf: [1024]u8 = undefined;
            let syn_inv = false;
            let cmp_inv = false;
            const resolved = _.resolveVarExprBuf(cp.value, &tmp_buf, &syn_inv, &cmp_inv);
            if (syn_inv || cmp_inv) {
                new_unset[i] = true;
            } else if (isCssWideKeyword(resolved)) {
                const use_inherit = !std.ascii.eqlIgnoreCase(resolved, "initial");
                if (use_inherit && cp.inherited_value.len > 0) {
                    new_vals[i] = cp.inherited_value;
                } else {
                    new_unset[i] = true;
                }
            } else {
                new_vals[i] = internResolvedCustomProp(resolved);
            }
        }
        let j: usize = 0;
        while (j < _.custom_prop_count) : (j += 1) {
            if (new_unset[j]) {
                _.custom_props[j].value = "";
                _.custom_props[j].is_unset = true;
            } else {
                _.custom_props[j].value = new_vals[j];
            }
        }
    }

    fn applyProperty(*_, prop: *const CssProperty, weight: u64, root_font_px: f32) {
        const raw_name = std.mem.trim(u8, prop.name, " \t\r\n");
        if (ComputedStyle.isCustomPropName(raw_name)) {
            if (!ComputedStyle.isValidCustomPropValue(prop.value)) return;
            const trimmed_cp = std.mem.trim(u8, prop.value, " \t\r\n");
            if (isCssWideKeyword(trimmed_cp)) {
                const use_inherit = !std.ascii.eqlIgnoreCase(trimmed_cp, "initial");
                _.setCustomPropWide(raw_name, use_inherit, weight);
                return;
            }
            if (ComputedStyle.hasVarCallIgnoreCase(trimmed_cp)) {
                let cp_buf: [1024]u8 = undefined;
                let cp_syn_inv = false;
                let cp_cmp_inv = false;
                const resolved_cp = _.resolveVarExprBuf(trimmed_cp, &cp_buf, &cp_syn_inv, &cp_cmp_inv);
                if (cp_syn_inv) return;
                if (!cp_cmp_inv && isCssWideKeyword(resolved_cp)) {
                    const use_inherit = !std.ascii.eqlIgnoreCase(resolved_cp, "initial");
                    _.setCustomPropWide(raw_name, use_inherit, weight);
                    return;
                }
            }
            const stored_cp = if (trimmed_cp.len == 0 && prop.value.len > 0) " " else trimmed_cp;
            _.setCustomProp(raw_name, stored_cp, weight);
            return;
        }
        const name = canonicalizeCssPropertyName(raw_name);
        let var_buf: [1024]u8 = undefined;
        let var_syntax_invalid = false;
        let var_computed_invalid = false;
        const val_raw = _.resolveVarExprBuf(prop.value, &var_buf, &var_syntax_invalid, &var_computed_invalid);
        if (var_syntax_invalid) return;
        if (var_computed_invalid) {
            if (std.ascii.eqlIgnoreCase(name, "background-color") || std.ascii.eqlIgnoreCase(name, "background")) {
                if (_.tryClaimSlot(PROP_BG_COLOR, weight)) {
                    _.has_bg_light_dark = false;
                    _.background_color = CssColor.rgba(0, 0, 0, 0);
                }
                if (std.ascii.eqlIgnoreCase(name, "background") && _.tryClaimSlot(PROP_BG_IMAGE, weight)) {
                    _.bg_image_url_len = 0;
                    _.conic_gradient = ConicGradient{};
                    _.bg_gradient = BgGradient{};
                    _.bg_gradient_layer_idx = 0;
                }
            } else if (std.ascii.eqlIgnoreCase(name, "color")) {
                if (_.tryClaimSlot(PROP_COLOR, weight)) {
                    _.has_color_light_dark = false;
                    _.color = _.inherited_color;
                }
            }
            return;
        }
        const val = if (val_raw.len > 0 && ComputedStyle.hasVarCallIgnoreCase(prop.value)) internResolvedCustomProp(val_raw) else val_raw;

        if (std.ascii.eqlIgnoreCase(name, "all")) {
            _.has_all_shorthand = true;
            return;
        }

        if (std.ascii.eqlIgnoreCase(name, "display")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_DISPLAY, weight)) {
                    _.display = _.parent_display;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_DISPLAY, weight)) {
                    _.display = Display.inlineFlow();
                }
                return;
            }
            if (d := Display.parse(tv)) {
                if (_.tryClaimSlot(PROP_DISPLAY, weight)) {
                    _.display = d;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "visibility")) {
            if (v := Visibility.parse(val)) {
                if (_.tryClaimSlot(PROP_VISIBILITY, weight)) {
                    _.visibility = v;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "list-style-type")) {
            const trimmed_lt = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trimmed_lt, "inherit")) return;
            if (std.ascii.eqlIgnoreCase(trimmed_lt, "initial") || std.ascii.eqlIgnoreCase(trimmed_lt, "unset") || std.ascii.eqlIgnoreCase(trimmed_lt, "revert")) {
                if (_.tryClaimSlot(PROP_LIST_STYLE_TYPE, weight)) {
                    _.list_style_type = ListStyleType.Disc;
                    _.has_list_style_string = false;
                    _.list_style_string_len = 0;
                    _.custom_list_style_len = 0;
                }
                return;
            }
            if (trimmed_lt.len >= 2 && ((trimmed_lt[0] == '"' && trimmed_lt[trimmed_lt.len - 1] == '"') || (trimmed_lt[0] == '\'' && trimmed_lt[trimmed_lt.len - 1] == '\''))) {
                if (_.tryClaimSlot(PROP_LIST_STYLE_TYPE, weight)) {
                    const inner = trimmed_lt[1 .. trimmed_lt.len - 1];
                    _.list_style_string_len = decodeCssStringInto(inner, _.list_style_string_buf[0..]);
                    _.has_list_style_string = true;
                    _.custom_list_style_len = 0;
                    _.list_style_type = ListStyleType.Decimal;
                }
            } else if (lt := ListStyleType.parse(trimmed_lt)) {
                if (_.tryClaimSlot(PROP_LIST_STYLE_TYPE, weight)) {
                    _.list_style_type = lt;
                    _.has_list_style_string = false;
                    _.list_style_string_len = 0;
                    _.custom_list_style_len = 0;
                }
            } else if (trimmed_lt.len > 0 && trimmed_lt.len <= 32 && std.mem.indexOfAny(u8, trimmed_lt, " \t\r\n\"'") == null) {
                if (_.tryClaimSlot(PROP_LIST_STYLE_TYPE, weight)) {
                    std.mem.copyForwards(u8, _.custom_list_style_buf[0..trimmed_lt.len], trimmed_lt);
                    _.custom_list_style_len = trimmed_lt.len;
                    _.has_list_style_string = false;
                    _.list_style_string_len = 0;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "list-style-position")) {
            if (lp := ListStylePosition.parse(val)) {
                if (_.tryClaimSlot(PROP_LIST_STYLE_POSITION, weight)) {
                    _.list_style_position = lp;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "list-style-image")) {
            const trimmed_li = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trimmed_li, "inherit")) return;
            if (_.tryClaimSlot(PROP_LIST_STYLE_IMAGE, weight)) {
                if (trimmed_li.len == 0 || std.ascii.eqlIgnoreCase(trimmed_li, "none") || std.ascii.eqlIgnoreCase(trimmed_li, "initial") || std.ascii.eqlIgnoreCase(trimmed_li, "unset")) {
                    _.has_list_style_image = false;
                } else {
                    _.has_list_style_image = true;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "quotes")) {
            const trimmed_q = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trimmed_q, "inherit")) return;
            if (_.tryClaimSlot(PROP_QUOTES, weight)) {
                if (parseQuotesPair(trimmed_q, &_.quote_open_buf, &_.quote_open_len, &_.quote_close_buf, &_.quote_close_len)) {
                    _.has_quotes = true;
                } else {
                    _.has_quotes = false;
                    _.quote_open_len = 0;
                    _.quote_close_len = 0;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "zoom")) {
            const trimmed_z = std.mem.trim(u8, val, " \t\r\n");
            if (_.tryClaimSlot(PROP_ZOOM, weight)) {
                if (std.ascii.eqlIgnoreCase(trimmed_z, "normal") || std.ascii.eqlIgnoreCase(trimmed_z, "reset")) {
                    _.zoom = 1.0;
                } else if (trimmed_z.len > 1 && trimmed_z[trimmed_z.len - 1] == '%') {
                    const num_s = std.mem.trim(u8, trimmed_z[0 .. trimmed_z.len - 1], " \t\r\n");
                    if (pz := std.fmt.parseFloat(f32, num_s) catch null) {
                        if (std.math.isFinite(pz) && pz > 0.0) {
                            _.zoom = pz / 100.0;
                        }
                    }
                } else {
                    if (nz := std.fmt.parseFloat(f32, trimmed_z) catch null) {
                        if (std.math.isFinite(nz) && nz > 0.0) {
                            _.zoom = nz;
                        }
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "list-style")) {
            let li_pos: usize = 0;
            while (li_pos < val.len) {
                while (li_pos < val.len && (val[li_pos] == ' ' || val[li_pos] == '\t' || val[li_pos] == '\r' || val[li_pos] == '\n')) : (li_pos += 1) {}
                if (li_pos >= val.len) break;
                const qch = val[li_pos];
                if (qch == '"' || qch == '\'') {
                    let qend = li_pos + 1;
                    while (qend < val.len) {
                        if (val[qend] == '\\' && qend + 1 < val.len) {
                            qend += 2;
                            continue;
                        }
                        if (val[qend] == qch) break;
                        qend += 1;
                    }
                    const inner = val[li_pos + 1 .. qend];
                    if (_.tryClaimSlot(PROP_LIST_STYLE_TYPE, weight)) {
                        _.list_style_string_len = decodeCssStringInto(inner, _.list_style_string_buf[0..]);
                        _.has_list_style_string = true;
                        _.custom_list_style_len = 0;
                        _.list_style_type = ListStyleType.Decimal;
                    }
                    li_pos = if (qend < val.len) qend + 1 else val.len;
                    continue;
                }
                const tok_start = li_pos;
                while (li_pos < val.len && val[li_pos] != ' ' && val[li_pos] != '\t' && val[li_pos] != '\r' && val[li_pos] != '\n') : (li_pos += 1) {}
                const ltok = val[tok_start..li_pos];
                if (lp := ListStylePosition.parse(ltok)) {
                    if (_.tryClaimSlot(PROP_LIST_STYLE_POSITION, weight)) {
                        _.list_style_position = lp;
                    }
                } else if (lt := ListStyleType.parse(ltok)) {
                    if (_.tryClaimSlot(PROP_LIST_STYLE_TYPE, weight)) {
                        _.list_style_type = lt;
                        _.has_list_style_string = false;
                        _.list_style_string_len = 0;
                        _.custom_list_style_len = 0;
                    }
                    if (lt == ListStyleType.None) {
                        if (_.tryClaimSlot(PROP_LIST_STYLE_IMAGE, weight)) {
                            _.has_list_style_image = false;
                        }
                    }
                } else if (std.ascii.eqlIgnoreCase(ltok, "inherit")) {
                    return;
                } else if (std.ascii.eqlIgnoreCase(ltok, "initial") || std.ascii.eqlIgnoreCase(ltok, "unset") || std.ascii.eqlIgnoreCase(ltok, "revert")) {
                    if (_.tryClaimSlot(PROP_LIST_STYLE_TYPE, weight)) {
                        _.list_style_type = ListStyleType.Disc;
                        _.has_list_style_string = false;
                        _.list_style_string_len = 0;
                        _.custom_list_style_len = 0;
                    }
                } else if (std.ascii.startsWithIgnoreCase(ltok, "url(")) {
                    if (_.tryClaimSlot(PROP_LIST_STYLE_IMAGE, weight)) {
                        _.has_list_style_image = true;
                    }
                } else if (ltok.len > 0 && ltok.len <= 32 && !std.ascii.startsWithIgnoreCase(ltok, "url(") && std.mem.indexOfAny(u8, ltok, "\"'") == null) {
                    if (_.tryClaimSlot(PROP_LIST_STYLE_TYPE, weight)) {
                        std.mem.copyForwards(u8, _.custom_list_style_buf[0..ltok.len], ltok);
                        _.custom_list_style_len = ltok.len;
                        _.has_list_style_string = false;
                        _.list_style_string_len = 0;
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "counter-reset")) {
            if (_.tryClaimSlot(PROP_COUNTER_RESET, weight)) {
                _.counter_reset_count = parseCounterOps(val, 0, true, &_.counter_resets);
                _.has_counter_reset = true;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "counter-increment")) {
            if (_.tryClaimSlot(PROP_COUNTER_INCREMENT, weight)) {
                _.counter_inc_count = parseCounterOps(val, 1, false, &_.counter_incs);
                _.has_counter_inc = true;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "counter-set")) {
            if (_.tryClaimSlot(PROP_COUNTER_SET, weight)) {
                _.counter_set_count = parseCounterOps(val, 0, false, &_.counter_sets);
                _.has_counter_set = true;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "box-sizing")) {
            if (bs := BoxSizing.parse(val)) {
                if (_.tryClaimSlot(PROP_BOX_SIZING, weight)) {
                    _.box_sizing = bs;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "position")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset") || std.ascii.eqlIgnoreCase(tv, "revert")) {
                if (_.tryClaimSlot(PROP_POSITION, weight)) {
                    _.position = CssPosition.Static;
                }
                return;
            }
            if (pos := CssPosition.parse(tv)) {
                if (_.tryClaimSlot(PROP_POSITION, weight)) {
                    _.position = pos;
                }
            }
            return;
        }
        let size_name = name;
        if (_.writing_mode.isVertical()) {
            if (std.ascii.eqlIgnoreCase(name, "inline-size")) {
                size_name = "height";
            } else if (std.ascii.eqlIgnoreCase(name, "block-size")) {
                size_name = "width";
            } else if (std.ascii.eqlIgnoreCase(name, "min-inline-size")) {
                size_name = "min-height";
            } else if (std.ascii.eqlIgnoreCase(name, "min-block-size")) {
                size_name = "min-width";
            } else if (std.ascii.eqlIgnoreCase(name, "max-inline-size")) {
                size_name = "max-height";
            } else if (std.ascii.eqlIgnoreCase(name, "max-block-size")) {
                size_name = "max-width";
            }
        }
        if (std.ascii.eqlIgnoreCase(size_name, "width") || std.ascii.eqlIgnoreCase(size_name, "inline-size")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_WIDTH, weight)) {
                    _.width = _.parent_width;
                    _.width_reverted_to_ua = false;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_WIDTH, weight)) {
                    _.width = LengthPercentageOrAuto.autoVal();
                    _.width_reverted_to_ua = false;
                    if (std.ascii.eqlIgnoreCase(name, "width")) _.svg_width = "";
                }
                return;
            }
            if (tv.len > 3 && std.ascii.endsWithIgnoreCase(tv, "rlh") && !std.ascii.isAlphabetic(tv[tv.len - 4])) {
                const num_s = std.mem.trim(u8, tv[0 .. tv.len - 3], " \t\r\n");
                if (rlh_v := std.fmt.parseFloat(f32, num_s) catch null) {
                    if (_.tryClaimSlot(PROP_WIDTH, weight)) {
                        _.width = LengthPercentageOrAuto.px(rlh_v * g_cascade_root_lh_px);
                        _.width_reverted_to_ua = false;
                        if (std.ascii.eqlIgnoreCase(name, "width")) _.svg_width = tv;
                    }
                    return;
                }
            }
            if (tv.len > 2 && std.ascii.endsWithIgnoreCase(tv, "lh") && !std.ascii.isAlphabetic(tv[tv.len - 3])) {
                const num_s = std.mem.trim(u8, tv[0 .. tv.len - 2], " \t\r\n");
                if (lh_v := std.fmt.parseFloat(f32, num_s) catch null) {
                    if (_.tryClaimSlot(PROP_WIDTH, weight)) {
                        _.width = LengthPercentageOrAuto.px(lh_v * _.resolvedLineHeight());
                        _.width_reverted_to_ua = false;
                        if (std.ascii.eqlIgnoreCase(name, "width")) _.svg_width = tv;
                    }
                    return;
                }
            }
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (_.tryClaimSlot(PROP_WIDTH, weight)) {
                    _.width = lpa;
                    _.width_reverted_to_ua = false;
                    if (std.ascii.eqlIgnoreCase(name, "width")) _.svg_width = tv;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(size_name, "height") || std.ascii.eqlIgnoreCase(size_name, "block-size")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_HEIGHT, weight)) {
                    _.height = _.parent_height;
                    _.height_reverted_to_ua = false;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_HEIGHT, weight)) {
                    _.height = LengthPercentageOrAuto.autoVal();
                    _.height_reverted_to_ua = false;
                    if (std.ascii.eqlIgnoreCase(name, "height")) _.svg_height = "";
                }
                return;
            }
            if (tv.len > 3 && std.ascii.endsWithIgnoreCase(tv, "rlh") && !std.ascii.isAlphabetic(tv[tv.len - 4])) {
                const num_s = std.mem.trim(u8, tv[0 .. tv.len - 3], " \t\r\n");
                if (rlh_v := std.fmt.parseFloat(f32, num_s) catch null) {
                    if (_.tryClaimSlot(PROP_HEIGHT, weight)) {
                        _.height = LengthPercentageOrAuto.px(rlh_v * g_cascade_root_lh_px);
                        _.height_reverted_to_ua = false;
                        if (std.ascii.eqlIgnoreCase(name, "height")) _.svg_height = tv;
                    }
                    return;
                }
            }
            if (tv.len > 2 && std.ascii.endsWithIgnoreCase(tv, "lh") && !std.ascii.isAlphabetic(tv[tv.len - 3])) {
                const num_s = std.mem.trim(u8, tv[0 .. tv.len - 2], " \t\r\n");
                if (lh_v := std.fmt.parseFloat(f32, num_s) catch null) {
                    if (_.tryClaimSlot(PROP_HEIGHT, weight)) {
                        _.height = LengthPercentageOrAuto.px(lh_v * _.resolvedLineHeight());
                        _.height_reverted_to_ua = false;
                        if (std.ascii.eqlIgnoreCase(name, "height")) _.svg_height = tv;
                    }
                    return;
                }
            }
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (_.tryClaimSlot(PROP_HEIGHT, weight)) {
                    _.height = lpa;
                    _.height_reverted_to_ua = false;
                    if (std.ascii.eqlIgnoreCase(name, "height")) _.svg_height = tv;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(size_name, "min-width") || std.ascii.eqlIgnoreCase(size_name, "min-inline-size")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_MIN_WIDTH, weight)) {
                    _.min_width = _.parent_min_width;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_MIN_WIDTH, weight)) {
                    _.min_width = LengthPercentageOrAuto.autoVal();
                }
                return;
            }
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (_.tryClaimSlot(PROP_MIN_WIDTH, weight)) {
                    _.min_width = lpa;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(size_name, "min-height") || std.ascii.eqlIgnoreCase(size_name, "min-block-size")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_MIN_HEIGHT, weight)) {
                    _.min_height = _.parent_min_height;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_MIN_HEIGHT, weight)) {
                    _.min_height = LengthPercentageOrAuto.autoVal();
                }
                return;
            }
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (_.tryClaimSlot(PROP_MIN_HEIGHT, weight)) {
                    _.min_height = lpa;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(size_name, "max-width") || std.ascii.eqlIgnoreCase(size_name, "max-inline-size")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_MAX_WIDTH, weight)) {
                    _.max_width = _.parent_max_width;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_MAX_WIDTH, weight)) {
                    _.max_width = LengthPercentageOrAuto.noneVal();
                }
                return;
            }
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (_.tryClaimSlot(PROP_MAX_WIDTH, weight)) {
                    _.max_width = lpa;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(size_name, "max-height") || std.ascii.eqlIgnoreCase(size_name, "max-block-size")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_MAX_HEIGHT, weight)) {
                    _.max_height = _.parent_max_height;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_MAX_HEIGHT, weight)) {
                    _.max_height = LengthPercentageOrAuto.noneVal();
                }
                return;
            }
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (_.tryClaimSlot(PROP_MAX_HEIGHT, weight)) {
                    _.max_height = lpa;
                }
            }
            return;
        }

        // Margin shorthand & longhands
        if (std.ascii.eqlIgnoreCase(name, "margin")) {
            if (quad := Cascade.parseBoxQuad(val)) {
                if (_.tryClaimSlot(PROP_MARGIN_TOP, weight)) _.margin_top = quad.top;
                if (_.tryClaimSlot(PROP_MARGIN_RIGHT, weight)) _.margin_right = quad.right;
                if (_.tryClaimSlot(PROP_MARGIN_BOTTOM, weight)) _.margin_bottom = quad.bottom;
                if (_.tryClaimSlot(PROP_MARGIN_LEFT, weight)) _.margin_left = quad.left;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "margin-top") || std.ascii.eqlIgnoreCase(name, "margin-block-start")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (_.tryClaimSlot(PROP_MARGIN_TOP, weight)) _.margin_top = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "margin-right")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (_.tryClaimSlot(PROP_MARGIN_RIGHT, weight)) _.margin_right = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "margin-bottom") || std.ascii.eqlIgnoreCase(name, "margin-block-end")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (_.tryClaimSlot(PROP_MARGIN_BOTTOM, weight)) _.margin_bottom = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "margin-left") || std.ascii.eqlIgnoreCase(name, "margin-inline-start")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (_.tryClaimSlot(PROP_MARGIN_LEFT, weight)) _.margin_left = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "margin-inline-end")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (_.tryClaimSlot(PROP_MARGIN_RIGHT, weight)) _.margin_right = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "margin-inline")) {
            if (quad := Cascade.parseBoxQuad(val)) {
                // For 1 token: top=t1, right=t1. For 2 tokens: top=t1, right=t2.
                if (_.tryClaimSlot(PROP_MARGIN_LEFT, weight)) _.margin_left = quad.top;
                if (_.tryClaimSlot(PROP_MARGIN_RIGHT, weight)) _.margin_right = quad.right;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "margin-block")) {
            if (quad := Cascade.parseBoxQuad(val)) {
                if (_.tryClaimSlot(PROP_MARGIN_TOP, weight)) _.margin_top = quad.top;
                if (_.tryClaimSlot(PROP_MARGIN_BOTTOM, weight)) _.margin_bottom = quad.right;
            }
            return;
        }

        // Padding shorthand & longhands
        if (std.ascii.eqlIgnoreCase(name, "padding")) {
            if (quad := Cascade.parseBoxQuad(val)) {
                if (_.tryClaimSlot(PROP_PADDING_TOP, weight)) _.padding_top = quad.top;
                if (_.tryClaimSlot(PROP_PADDING_RIGHT, weight)) _.padding_right = quad.right;
                if (_.tryClaimSlot(PROP_PADDING_BOTTOM, weight)) _.padding_bottom = quad.bottom;
                if (_.tryClaimSlot(PROP_PADDING_LEFT, weight)) _.padding_left = quad.left;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "padding-top")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (_.tryClaimSlot(PROP_PADDING_TOP, weight)) _.padding_top = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "padding-right")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (_.tryClaimSlot(PROP_PADDING_RIGHT, weight)) _.padding_right = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "padding-bottom")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (_.tryClaimSlot(PROP_PADDING_BOTTOM, weight)) _.padding_bottom = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "padding-left")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (_.tryClaimSlot(PROP_PADDING_LEFT, weight)) _.padding_left = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "padding-block-start")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                _.recordLogicalPadding(0, lpa, weight);
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "padding-block-end")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                _.recordLogicalPadding(1, lpa, weight);
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "padding-inline-start")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                _.recordLogicalPadding(2, lpa, weight);
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "padding-inline-end")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                _.recordLogicalPadding(3, lpa, weight);
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "padding-inline")) {
            if (quad := Cascade.parseBoxQuad(val)) {
                _.recordLogicalPadding(2, quad.top, weight);
                _.recordLogicalPadding(3, quad.right, weight);
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "padding-block")) {
            if (quad := Cascade.parseBoxQuad(val)) {
                _.recordLogicalPadding(0, quad.top, weight);
                _.recordLogicalPadding(1, quad.right, weight);
            }
            return;
        }

        // Border width & color shorthand & longhands
        if (std.ascii.eqlIgnoreCase(name, "border")) {
            const tv_b = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv_b, "inherit")) {
                if (_.tryClaimSlot(PROP_BORDER_TOP, weight)) { _.border_top_width_raw = _.parent_border_top_width; _.border_top_width_unit = 0; }
                if (_.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { _.border_right_width_raw = _.parent_border_right_width; _.border_right_width_unit = 0; }
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { _.border_bottom_width_raw = _.parent_border_bottom_width; _.border_bottom_width_unit = 0; }
                if (_.tryClaimSlot(PROP_BORDER_LEFT, weight)) { _.border_left_width_raw = _.parent_border_left_width; _.border_left_width_unit = 0; }
                if (_.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) _.border_top_style = _.parent_border_top_style;
                if (_.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) _.border_right_style = _.parent_border_right_style;
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) _.border_bottom_style = _.parent_border_bottom_style;
                if (_.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) _.border_left_style = _.parent_border_left_style;
                if (_.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { _.border_top_color = _.parent_border_top_color; _.has_border_top_color = _.parent_has_border_top_color; _.has_border_top_light_dark = false; }
                if (_.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { _.border_right_color = _.parent_border_right_color; _.has_border_right_color = _.parent_has_border_right_color; _.has_border_right_light_dark = false; }
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { _.border_bottom_color = _.parent_border_bottom_color; _.has_border_bottom_color = _.parent_has_border_bottom_color; _.has_border_bottom_light_dark = false; }
                if (_.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { _.border_left_color = _.parent_border_left_color; _.has_border_left_color = _.parent_has_border_left_color; _.has_border_left_light_dark = false; }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv_b, "initial") || std.ascii.eqlIgnoreCase(tv_b, "unset") || std.ascii.eqlIgnoreCase(tv_b, "revert") || std.ascii.eqlIgnoreCase(tv_b, "revert-layer")) {
                if (_.tryClaimSlot(PROP_BORDER_TOP, weight)) { _.border_top_width_raw = 3.0; _.border_top_width_unit = 0; }
                if (_.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { _.border_right_width_raw = 3.0; _.border_right_width_unit = 0; }
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { _.border_bottom_width_raw = 3.0; _.border_bottom_width_unit = 0; }
                if (_.tryClaimSlot(PROP_BORDER_LEFT, weight)) { _.border_left_width_raw = 3.0; _.border_left_width_unit = 0; }
                if (_.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) _.border_top_style = 0;
                if (_.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) _.border_right_style = 0;
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) _.border_bottom_style = 0;
                if (_.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) _.border_left_style = 0;
                if (_.tryClaimSlot(PROP_BORDER_COLOR, weight)) _.has_explicit_border_color = false;
                if (_.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { _.has_border_top_color = false; _.has_border_top_light_dark = false; }
                if (_.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { _.has_border_right_color = false; _.has_border_right_light_dark = false; }
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { _.has_border_bottom_color = false; _.has_border_bottom_light_dark = false; }
                if (_.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { _.has_border_left_color = false; _.has_border_left_light_dark = false; }
                return;
            }
            if (sh := parseBorderShorthand(val, root_font_px)) {
                if (_.tryClaimSlot(PROP_BORDER_TOP, weight)) { _.border_top_width_raw = sh.width.value; _.border_top_width_unit = sh.width.unit; }
                if (_.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { _.border_right_width_raw = sh.width.value; _.border_right_width_unit = sh.width.unit; }
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { _.border_bottom_width_raw = sh.width.value; _.border_bottom_width_unit = sh.width.unit; }
                if (_.tryClaimSlot(PROP_BORDER_LEFT, weight)) { _.border_left_width_raw = sh.width.value; _.border_left_width_unit = sh.width.unit; }
                if (_.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) _.border_top_style = sh.style;
                if (_.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) _.border_right_style = sh.style;
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) _.border_bottom_style = sh.style;
                if (_.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) _.border_left_style = sh.style;
                if (sh.has_light_dark) {
                    const resolved = if (_.color_scheme.isDarkUsed()) sh.dark_color else sh.light_color;
                    if (_.tryClaimSlot(PROP_BORDER_COLOR, weight)) { _.border_color = resolved; _.has_explicit_border_color = true; }
                    if (_.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { _.border_top_color = resolved; _.has_border_top_color = true; _.has_border_top_light_dark = true; _.border_top_light_color = sh.light_color; _.border_top_dark_color = sh.dark_color; }
                    if (_.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { _.border_right_color = resolved; _.has_border_right_color = true; _.has_border_right_light_dark = true; _.border_right_light_color = sh.light_color; _.border_right_dark_color = sh.dark_color; }
                    if (_.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { _.border_bottom_color = resolved; _.has_border_bottom_color = true; _.has_border_bottom_light_dark = true; _.border_bottom_light_color = sh.light_color; _.border_bottom_dark_color = sh.dark_color; }
                    if (_.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { _.border_left_color = resolved; _.has_border_left_color = true; _.has_border_left_light_dark = true; _.border_left_light_color = sh.light_color; _.border_left_dark_color = sh.dark_color; }
                } else if (sh.has_color) {
                    if (_.tryClaimSlot(PROP_BORDER_COLOR, weight)) { _.border_color = sh.color; _.has_explicit_border_color = true; }
                    if (_.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { _.border_top_color = sh.color; _.has_border_top_color = true; _.has_border_top_light_dark = false; }
                    if (_.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { _.border_right_color = sh.color; _.has_border_right_color = true; _.has_border_right_light_dark = false; }
                    if (_.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { _.border_bottom_color = sh.color; _.has_border_bottom_color = true; _.has_border_bottom_light_dark = false; }
                    if (_.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { _.border_left_color = sh.color; _.has_border_left_color = true; _.has_border_left_light_dark = false; }
                } else {
                    if (_.tryClaimSlot(PROP_BORDER_COLOR, weight)) _.has_explicit_border_color = false;
                    if (_.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { _.has_border_top_color = false; _.has_border_top_light_dark = false; }
                    if (_.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { _.has_border_right_color = false; _.has_border_right_light_dark = false; }
                    if (_.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { _.has_border_bottom_color = false; _.has_border_bottom_light_dark = false; }
                    if (_.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { _.has_border_left_color = false; _.has_border_left_light_dark = false; }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-width")) {
            const tv_bw = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv_bw, "inherit")) {
                if (_.tryClaimSlot(PROP_BORDER_TOP, weight)) { _.border_top_width_raw = _.parent_border_top_width; _.border_top_width_unit = 0; }
                if (_.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { _.border_right_width_raw = _.parent_border_right_width; _.border_right_width_unit = 0; }
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { _.border_bottom_width_raw = _.parent_border_bottom_width; _.border_bottom_width_unit = 0; }
                if (_.tryClaimSlot(PROP_BORDER_LEFT, weight)) { _.border_left_width_raw = _.parent_border_left_width; _.border_left_width_unit = 0; }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv_bw, "initial") || std.ascii.eqlIgnoreCase(tv_bw, "unset") || std.ascii.eqlIgnoreCase(tv_bw, "revert") || std.ascii.eqlIgnoreCase(tv_bw, "revert-layer")) {
                if (_.tryClaimSlot(PROP_BORDER_TOP, weight)) { _.border_top_width_raw = 3.0; _.border_top_width_unit = 0; }
                if (_.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { _.border_right_width_raw = 3.0; _.border_right_width_unit = 0; }
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { _.border_bottom_width_raw = 3.0; _.border_bottom_width_unit = 0; }
                if (_.tryClaimSlot(PROP_BORDER_LEFT, weight)) { _.border_left_width_raw = 3.0; _.border_left_width_unit = 0; }
                return;
            }
            let bws: [4]ParsedBorderWidth = [ParsedBorderWidth {}; 4];
            let cnt: usize = 0;
            let pos: usize = 0;
            let valid = true;
            while (tok := nextCssValueToken(val, &pos)) {
                if (cnt >= 4) { valid = false; break; }
                if (bw := parseSingleBorderWidth(tok, root_font_px)) {
                    bws[cnt] = bw;
                    cnt += 1;
                } else {
                    valid = false;
                    break;
                }
            }
            if (valid && cnt > 0) {
                const t_w = bws[0];
                const r_w = if (cnt >= 2) bws[1] else bws[0];
                const b_w = if (cnt >= 3) bws[2] else bws[0];
                const l_w = if (cnt >= 4) bws[3] else r_w;
                if (_.tryClaimSlot(PROP_BORDER_TOP, weight)) { _.border_top_width_raw = t_w.value; _.border_top_width_unit = t_w.unit; }
                if (_.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { _.border_right_width_raw = r_w.value; _.border_right_width_unit = r_w.unit; }
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { _.border_bottom_width_raw = b_w.value; _.border_bottom_width_unit = b_w.unit; }
                if (_.tryClaimSlot(PROP_BORDER_LEFT, weight)) { _.border_left_width_raw = l_w.value; _.border_left_width_unit = l_w.unit; }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-top")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_BORDER_TOP, weight)) { _.border_top_width_raw = _.parent_border_top_width; _.border_top_width_unit = 0; }
                if (_.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) _.border_top_style = _.parent_border_top_style;
                if (_.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { _.border_top_color = _.parent_border_top_color; _.has_border_top_color = _.parent_has_border_top_color; _.has_border_top_light_dark = false; }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset") || std.ascii.eqlIgnoreCase(tv, "revert") || std.ascii.eqlIgnoreCase(tv, "revert-layer")) {
                if (_.tryClaimSlot(PROP_BORDER_TOP, weight)) { _.border_top_width_raw = 3.0; _.border_top_width_unit = 0; }
                if (_.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) _.border_top_style = 0;
                if (_.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { _.has_border_top_color = false; _.has_border_top_light_dark = false; }
                return;
            }
            if (sh := parseBorderShorthand(val, root_font_px)) {
                if (_.tryClaimSlot(PROP_BORDER_TOP, weight)) { _.border_top_width_raw = sh.width.value; _.border_top_width_unit = sh.width.unit; }
                if (_.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) _.border_top_style = sh.style;
                if (sh.has_light_dark) {
                    if (_.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { _.border_top_color = if (_.color_scheme.isDarkUsed()) sh.dark_color else sh.light_color; _.has_border_top_color = true; _.has_border_top_light_dark = true; _.border_top_light_color = sh.light_color; _.border_top_dark_color = sh.dark_color; }
                } else if (sh.has_color) {
                    if (_.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { _.border_top_color = sh.color; _.has_border_top_color = true; _.has_border_top_light_dark = false; }
                } else {
                    if (_.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { _.has_border_top_color = false; _.has_border_top_light_dark = false; }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-top-width")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_BORDER_TOP, weight)) { _.border_top_width_raw = _.parent_border_top_width; _.border_top_width_unit = 0; }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset") || std.ascii.eqlIgnoreCase(tv, "revert") || std.ascii.eqlIgnoreCase(tv, "revert-layer")) {
                if (_.tryClaimSlot(PROP_BORDER_TOP, weight)) { _.border_top_width_raw = 3.0; _.border_top_width_unit = 0; }
                return;
            }
            let pos: usize = 0;
            if (tok0 := nextCssValueToken(tv, &pos)) {
                if (nextCssValueToken(tv, &pos) == null) {
                    if (bw := parseSingleBorderWidth(tok0, root_font_px)) {
                        if (_.tryClaimSlot(PROP_BORDER_TOP, weight)) { _.border_top_width_raw = bw.value; _.border_top_width_unit = bw.unit; }
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-right")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { _.border_right_width_raw = _.parent_border_right_width; _.border_right_width_unit = 0; }
                if (_.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) _.border_right_style = _.parent_border_right_style;
                if (_.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { _.border_right_color = _.parent_border_right_color; _.has_border_right_color = _.parent_has_border_right_color; _.has_border_right_light_dark = false; }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset") || std.ascii.eqlIgnoreCase(tv, "revert") || std.ascii.eqlIgnoreCase(tv, "revert-layer")) {
                if (_.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { _.border_right_width_raw = 3.0; _.border_right_width_unit = 0; }
                if (_.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) _.border_right_style = 0;
                if (_.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { _.has_border_right_color = false; _.has_border_right_light_dark = false; }
                return;
            }
            if (sh := parseBorderShorthand(val, root_font_px)) {
                if (_.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { _.border_right_width_raw = sh.width.value; _.border_right_width_unit = sh.width.unit; }
                if (_.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) _.border_right_style = sh.style;
                if (sh.has_light_dark) {
                    if (_.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { _.border_right_color = if (_.color_scheme.isDarkUsed()) sh.dark_color else sh.light_color; _.has_border_right_color = true; _.has_border_right_light_dark = true; _.border_right_light_color = sh.light_color; _.border_right_dark_color = sh.dark_color; }
                } else if (sh.has_color) {
                    if (_.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { _.border_right_color = sh.color; _.has_border_right_color = true; _.has_border_right_light_dark = false; }
                } else {
                    if (_.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { _.has_border_right_color = false; _.has_border_right_light_dark = false; }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-right-width")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { _.border_right_width_raw = _.parent_border_right_width; _.border_right_width_unit = 0; }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset") || std.ascii.eqlIgnoreCase(tv, "revert") || std.ascii.eqlIgnoreCase(tv, "revert-layer")) {
                if (_.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { _.border_right_width_raw = 3.0; _.border_right_width_unit = 0; }
                return;
            }
            let pos: usize = 0;
            if (tok0 := nextCssValueToken(tv, &pos)) {
                if (nextCssValueToken(tv, &pos) == null) {
                    if (bw := parseSingleBorderWidth(tok0, root_font_px)) {
                        if (_.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { _.border_right_width_raw = bw.value; _.border_right_width_unit = bw.unit; }
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-bottom")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { _.border_bottom_width_raw = _.parent_border_bottom_width; _.border_bottom_width_unit = 0; }
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) _.border_bottom_style = _.parent_border_bottom_style;
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { _.border_bottom_color = _.parent_border_bottom_color; _.has_border_bottom_color = _.parent_has_border_bottom_color; _.has_border_bottom_light_dark = false; }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset") || std.ascii.eqlIgnoreCase(tv, "revert") || std.ascii.eqlIgnoreCase(tv, "revert-layer")) {
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { _.border_bottom_width_raw = 3.0; _.border_bottom_width_unit = 0; }
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) _.border_bottom_style = 0;
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { _.has_border_bottom_color = false; _.has_border_bottom_light_dark = false; }
                return;
            }
            if (sh := parseBorderShorthand(val, root_font_px)) {
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { _.border_bottom_width_raw = sh.width.value; _.border_bottom_width_unit = sh.width.unit; }
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) _.border_bottom_style = sh.style;
                if (sh.has_light_dark) {
                    if (_.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { _.border_bottom_color = if (_.color_scheme.isDarkUsed()) sh.dark_color else sh.light_color; _.has_border_bottom_color = true; _.has_border_bottom_light_dark = true; _.border_bottom_light_color = sh.light_color; _.border_bottom_dark_color = sh.dark_color; }
                } else if (sh.has_color) {
                    if (_.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { _.border_bottom_color = sh.color; _.has_border_bottom_color = true; _.has_border_bottom_light_dark = false; }
                } else {
                    if (_.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { _.has_border_bottom_color = false; _.has_border_bottom_light_dark = false; }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-bottom-width")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { _.border_bottom_width_raw = _.parent_border_bottom_width; _.border_bottom_width_unit = 0; }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset") || std.ascii.eqlIgnoreCase(tv, "revert") || std.ascii.eqlIgnoreCase(tv, "revert-layer")) {
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { _.border_bottom_width_raw = 3.0; _.border_bottom_width_unit = 0; }
                return;
            }
            let pos: usize = 0;
            if (tok0 := nextCssValueToken(tv, &pos)) {
                if (nextCssValueToken(tv, &pos) == null) {
                    if (bw := parseSingleBorderWidth(tok0, root_font_px)) {
                        if (_.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { _.border_bottom_width_raw = bw.value; _.border_bottom_width_unit = bw.unit; }
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-left")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_BORDER_LEFT, weight)) { _.border_left_width_raw = _.parent_border_left_width; _.border_left_width_unit = 0; }
                if (_.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) _.border_left_style = _.parent_border_left_style;
                if (_.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { _.border_left_color = _.parent_border_left_color; _.has_border_left_color = _.parent_has_border_left_color; _.has_border_left_light_dark = false; }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset") || std.ascii.eqlIgnoreCase(tv, "revert") || std.ascii.eqlIgnoreCase(tv, "revert-layer")) {
                if (_.tryClaimSlot(PROP_BORDER_LEFT, weight)) { _.border_left_width_raw = 3.0; _.border_left_width_unit = 0; }
                if (_.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) _.border_left_style = 0;
                if (_.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { _.has_border_left_color = false; _.has_border_left_light_dark = false; }
                return;
            }
            if (sh := parseBorderShorthand(val, root_font_px)) {
                if (_.tryClaimSlot(PROP_BORDER_LEFT, weight)) { _.border_left_width_raw = sh.width.value; _.border_left_width_unit = sh.width.unit; }
                if (_.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) _.border_left_style = sh.style;
                if (sh.has_light_dark) {
                    if (_.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { _.border_left_color = if (_.color_scheme.isDarkUsed()) sh.dark_color else sh.light_color; _.has_border_left_color = true; _.has_border_left_light_dark = true; _.border_left_light_color = sh.light_color; _.border_left_dark_color = sh.dark_color; }
                } else if (sh.has_color) {
                    if (_.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { _.border_left_color = sh.color; _.has_border_left_color = true; _.has_border_left_light_dark = false; }
                } else {
                    if (_.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { _.has_border_left_color = false; _.has_border_left_light_dark = false; }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-left-width")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_BORDER_LEFT, weight)) { _.border_left_width_raw = _.parent_border_left_width; _.border_left_width_unit = 0; }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset") || std.ascii.eqlIgnoreCase(tv, "revert") || std.ascii.eqlIgnoreCase(tv, "revert-layer")) {
                if (_.tryClaimSlot(PROP_BORDER_LEFT, weight)) { _.border_left_width_raw = 3.0; _.border_left_width_unit = 0; }
                return;
            }
            let pos: usize = 0;
            if (tok0 := nextCssValueToken(tv, &pos)) {
                if (nextCssValueToken(tv, &pos) == null) {
                    if (bw := parseSingleBorderWidth(tok0, root_font_px)) {
                        if (_.tryClaimSlot(PROP_BORDER_LEFT, weight)) { _.border_left_width_raw = bw.value; _.border_left_width_unit = bw.unit; }
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-color")) {
            const tv_bc = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv_bc, "inherit")) {
                if (_.tryClaimSlot(PROP_BORDER_COLOR, weight)) { _.border_color = _.parent_border_top_color; _.has_explicit_border_color = _.parent_has_border_top_color; }
                if (_.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { _.border_top_color = _.parent_border_top_color; _.has_border_top_color = _.parent_has_border_top_color; _.has_border_top_light_dark = false; }
                if (_.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { _.border_right_color = _.parent_border_right_color; _.has_border_right_color = _.parent_has_border_right_color; _.has_border_right_light_dark = false; }
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { _.border_bottom_color = _.parent_border_bottom_color; _.has_border_bottom_color = _.parent_has_border_bottom_color; _.has_border_bottom_light_dark = false; }
                if (_.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { _.border_left_color = _.parent_border_left_color; _.has_border_left_color = _.parent_has_border_left_color; _.has_border_left_light_dark = false; }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv_bc, "initial") || std.ascii.eqlIgnoreCase(tv_bc, "unset") || std.ascii.eqlIgnoreCase(tv_bc, "revert") || std.ascii.eqlIgnoreCase(tv_bc, "revert-layer")) {
                if (_.tryClaimSlot(PROP_BORDER_COLOR, weight)) _.has_explicit_border_color = false;
                if (_.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { _.has_border_top_color = false; _.has_border_top_light_dark = false; }
                if (_.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { _.has_border_right_color = false; _.has_border_right_light_dark = false; }
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { _.has_border_bottom_color = false; _.has_border_bottom_light_dark = false; }
                if (_.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { _.has_border_left_color = false; _.has_border_left_light_dark = false; }
                return;
            }
            let cols: [4]CssColor = [CssColor.rgb(0, 0, 0); 4];
            let cnt: usize = 0;
            let pos: usize = 0;
            while (cnt < 4) {
                const tok_opt = nextCssValueToken(val, &pos);
                if (tok_opt == null) break;
                if (c := CssColor.parse(tok_opt.?)) {
                    cols[cnt] = c;
                    cnt += 1;
                }
            }
            if (cnt > 0) {
                const tc = cols[0];
                const rc = if (cnt >= 2) cols[1] else cols[0];
                const bc = if (cnt >= 3) cols[2] else cols[0];
                const lc = if (cnt >= 4) cols[3] else rc;
                if (_.tryClaimSlot(PROP_BORDER_COLOR, weight)) {
                    _.border_color = tc;
                    _.has_explicit_border_color = true;
                }
                if (_.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { _.border_top_color = tc; _.has_border_top_color = true; }
                if (_.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { _.border_right_color = rc; _.has_border_right_color = true; }
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { _.border_bottom_color = bc; _.has_border_bottom_color = true; }
                if (_.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { _.border_left_color = lc; _.has_border_left_color = true; }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-top-color")) {
            const tv_btc = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv_btc, "inherit")) {
                if (_.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) {
                    _.border_top_color = _.parent_border_top_color;
                    _.has_border_top_color = _.parent_has_border_top_color;
                    _.has_border_top_light_dark = false;
                }
                return;
            }
            if (ld := parseLightDarkPairFromShorthand(val)) {
                if (_.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) {
                    _.border_top_color = if (_.color_scheme.isDarkUsed()) ld.dark else ld.light;
                    _.has_border_top_color = true;
                    _.has_border_top_light_dark = true;
                    _.border_top_light_color = ld.light;
                    _.border_top_dark_color = ld.dark;
                }
            } else if (c := Cascade.parseColorTokenFromShorthand(val)) {
                if (_.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) {
                    _.border_top_color = c;
                    _.has_border_top_color = true;
                    _.has_border_top_light_dark = false;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-right-color")) {
            const tv_brc = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv_brc, "inherit")) {
                if (_.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) {
                    _.border_right_color = _.parent_border_right_color;
                    _.has_border_right_color = _.parent_has_border_right_color;
                    _.has_border_right_light_dark = false;
                }
                return;
            }
            if (ld := parseLightDarkPairFromShorthand(val)) {
                if (_.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) {
                    _.border_right_color = if (_.color_scheme.isDarkUsed()) ld.dark else ld.light;
                    _.has_border_right_color = true;
                    _.has_border_right_light_dark = true;
                    _.border_right_light_color = ld.light;
                    _.border_right_dark_color = ld.dark;
                }
            } else if (c := Cascade.parseColorTokenFromShorthand(val)) {
                if (_.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) {
                    _.border_right_color = c;
                    _.has_border_right_color = true;
                    _.has_border_right_light_dark = false;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-bottom-color")) {
            const tv_bbc = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv_bbc, "inherit")) {
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) {
                    _.border_bottom_color = _.parent_border_bottom_color;
                    _.has_border_bottom_color = _.parent_has_border_bottom_color;
                    _.has_border_bottom_light_dark = false;
                }
                return;
            }
            if (ld := parseLightDarkPairFromShorthand(val)) {
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) {
                    _.border_bottom_color = if (_.color_scheme.isDarkUsed()) ld.dark else ld.light;
                    _.has_border_bottom_color = true;
                    _.has_border_bottom_light_dark = true;
                    _.border_bottom_light_color = ld.light;
                    _.border_bottom_dark_color = ld.dark;
                }
            } else if (c := Cascade.parseColorTokenFromShorthand(val)) {
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) {
                    _.border_bottom_color = c;
                    _.has_border_bottom_color = true;
                    _.has_border_bottom_light_dark = false;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-left-color")) {
            const tv_blc = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv_blc, "inherit")) {
                if (_.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) {
                    _.border_left_color = _.parent_border_left_color;
                    _.has_border_left_color = _.parent_has_border_left_color;
                    _.has_border_left_light_dark = false;
                }
                return;
            }
            if (ld := parseLightDarkPairFromShorthand(val)) {
                if (_.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) {
                    _.border_left_color = if (_.color_scheme.isDarkUsed()) ld.dark else ld.light;
                    _.has_border_left_color = true;
                    _.has_border_left_light_dark = true;
                    _.border_left_light_color = ld.light;
                    _.border_left_dark_color = ld.dark;
                }
            } else if (c := Cascade.parseColorTokenFromShorthand(val)) {
                if (_.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) {
                    _.border_left_color = c;
                    _.has_border_left_color = true;
                    _.has_border_left_light_dark = false;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-style")) {
            const trimmed_bs = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trimmed_bs, "inherit")) {
                if (_.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) _.border_top_style = _.parent_border_top_style;
                if (_.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) _.border_right_style = _.parent_border_right_style;
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) _.border_bottom_style = _.parent_border_bottom_style;
                if (_.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) _.border_left_style = _.parent_border_left_style;
                return;
            }
            if (std.ascii.eqlIgnoreCase(trimmed_bs, "initial") ||
                std.ascii.eqlIgnoreCase(trimmed_bs, "unset") ||
                std.ascii.eqlIgnoreCase(trimmed_bs, "revert") ||
                std.ascii.eqlIgnoreCase(trimmed_bs, "revert-layer"))
            {
                if (_.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) _.border_top_style = 0;
                if (_.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) _.border_right_style = 0;
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) _.border_bottom_style = 0;
                if (_.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) _.border_left_style = 0;
                return;
            }
            let sts: [4]u8 = [0; 4];
            let cnt: usize = 0;
            let pos: usize = 0;
            let valid = true;
            while (tok := nextCssValueToken(val, &pos)) {
                if (cnt >= 4) { valid = false; break; }
                if (st := parseBorderStyleKeyword(tok)) {
                    sts[cnt] = st;
                    cnt += 1;
                } else {
                    valid = false;
                    break;
                }
            }
            if (valid && cnt > 0) {
                const t_st = sts[0];
                const r_st = if (cnt >= 2) sts[1] else sts[0];
                const b_st = if (cnt >= 3) sts[2] else sts[0];
                const l_st = if (cnt >= 4) sts[3] else r_st;
                if (_.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) _.border_top_style = t_st;
                if (_.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) _.border_right_style = r_st;
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) _.border_bottom_style = b_st;
                if (_.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) _.border_left_style = l_st;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-top-style")) {
            const trimmed = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trimmed, "inherit")) {
                if (_.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) _.border_top_style = _.parent_border_top_style;
            } else if (std.ascii.eqlIgnoreCase(trimmed, "initial") || std.ascii.eqlIgnoreCase(trimmed, "unset") || std.ascii.eqlIgnoreCase(trimmed, "revert") || std.ascii.eqlIgnoreCase(trimmed, "revert-layer")) {
                if (_.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) _.border_top_style = 0;
            } else if (st := parseBorderStyleKeyword(trimmed)) {
                if (_.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) _.border_top_style = st;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-right-style")) {
            const trimmed = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trimmed, "inherit")) {
                if (_.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) _.border_right_style = _.parent_border_right_style;
            } else if (std.ascii.eqlIgnoreCase(trimmed, "initial") || std.ascii.eqlIgnoreCase(trimmed, "unset") || std.ascii.eqlIgnoreCase(trimmed, "revert") || std.ascii.eqlIgnoreCase(trimmed, "revert-layer")) {
                if (_.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) _.border_right_style = 0;
            } else if (st := parseBorderStyleKeyword(trimmed)) {
                if (_.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) _.border_right_style = st;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-bottom-style")) {
            const trimmed = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trimmed, "inherit")) {
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) _.border_bottom_style = _.parent_border_bottom_style;
            } else if (std.ascii.eqlIgnoreCase(trimmed, "initial") || std.ascii.eqlIgnoreCase(trimmed, "unset") || std.ascii.eqlIgnoreCase(trimmed, "revert") || std.ascii.eqlIgnoreCase(trimmed, "revert-layer")) {
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) _.border_bottom_style = 0;
            } else if (st := parseBorderStyleKeyword(trimmed)) {
                if (_.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) _.border_bottom_style = st;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-left-style")) {
            const trimmed = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trimmed, "inherit")) {
                if (_.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) _.border_left_style = _.parent_border_left_style;
            } else if (std.ascii.eqlIgnoreCase(trimmed, "initial") || std.ascii.eqlIgnoreCase(trimmed, "unset") || std.ascii.eqlIgnoreCase(trimmed, "revert") || std.ascii.eqlIgnoreCase(trimmed, "revert-layer")) {
                if (_.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) _.border_left_style = 0;
            } else if (st := parseBorderStyleKeyword(trimmed)) {
                if (_.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) _.border_left_style = st;
            }
            return;
        }
        // Logical border properties (mapped via writing_mode + direction)
        if (std.ascii.eqlIgnoreCase(name, "border-block-start") || std.ascii.eqlIgnoreCase(name, "border-block-end") ||
            std.ascii.eqlIgnoreCase(name, "border-inline-start") || std.ascii.eqlIgnoreCase(name, "border-inline-end"))
        {
            const lside: u8 = if (std.ascii.startsWithIgnoreCase(name, "border-block-start"))
                @as(u8, 0)
            else if (std.ascii.startsWithIgnoreCase(name, "border-block-end"))
                @as(u8, 1)
            else if (std.ascii.startsWithIgnoreCase(name, "border-inline-start"))
                @as(u8, 2)
            else
                @as(u8, 3);
            const pside = _.resolveLogicalSide(lside);
            if (sh := parseBorderShorthand(val, root_font_px)) {
                _.applyPhysicalBorderWidthParsed(pside, sh.width, weight);
                _.applyPhysicalBorderStyle(pside, sh.style, weight);
                if (sh.has_color) {
                    _.applyPhysicalBorderColor(pside, sh.color, weight);
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-block-start-width") || std.ascii.eqlIgnoreCase(name, "border-block-end-width") ||
            std.ascii.eqlIgnoreCase(name, "border-inline-start-width") || std.ascii.eqlIgnoreCase(name, "border-inline-end-width"))
        {
            const lside: u8 = if (std.ascii.startsWithIgnoreCase(name, "border-block-start"))
                @as(u8, 0)
            else if (std.ascii.startsWithIgnoreCase(name, "border-block-end"))
                @as(u8, 1)
            else if (std.ascii.startsWithIgnoreCase(name, "border-inline-start"))
                @as(u8, 2)
            else
                @as(u8, 3);
            const pside = _.resolveLogicalSide(lside);
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (bw := parseSingleBorderWidth(tv, root_font_px)) {
                _.applyPhysicalBorderWidthParsed(pside, bw, weight);
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-block-start-color") || std.ascii.eqlIgnoreCase(name, "border-block-end-color") ||
            std.ascii.eqlIgnoreCase(name, "border-inline-start-color") || std.ascii.eqlIgnoreCase(name, "border-inline-end-color"))
        {
            const lside: u8 = if (std.ascii.startsWithIgnoreCase(name, "border-block-start"))
                @as(u8, 0)
            else if (std.ascii.startsWithIgnoreCase(name, "border-block-end"))
                @as(u8, 1)
            else if (std.ascii.startsWithIgnoreCase(name, "border-inline-start"))
                @as(u8, 2)
            else
                @as(u8, 3);
            const pside = _.resolveLogicalSide(lside);
            if (c := Cascade.parseColorTokenFromShorthand(val)) {
                _.applyPhysicalBorderColor(pside, c, weight);
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-block-start-style") || std.ascii.eqlIgnoreCase(name, "border-block-end-style") ||
            std.ascii.eqlIgnoreCase(name, "border-inline-start-style") || std.ascii.eqlIgnoreCase(name, "border-inline-end-style"))
        {
            const lside: u8 = if (std.ascii.startsWithIgnoreCase(name, "border-block-start"))
                @as(u8, 0)
            else if (std.ascii.startsWithIgnoreCase(name, "border-block-end"))
                @as(u8, 1)
            else if (std.ascii.startsWithIgnoreCase(name, "border-inline-start"))
                @as(u8, 2)
            else
                @as(u8, 3);
            const pside = _.resolveLogicalSide(lside);
            const trimmed = std.mem.trim(u8, val, " \t\r\n");
            if (st := parseBorderStyleKeyword(trimmed)) {
                _.applyPhysicalBorderStyle(pside, st, weight);
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-block") || std.ascii.eqlIgnoreCase(name, "border-inline")) {
            const is_block = std.ascii.eqlIgnoreCase(name, "border-block");
            const p_start = _.resolveLogicalSide(if (is_block) @as(u8, 0) else @as(u8, 2));
            const p_end = _.resolveLogicalSide(if (is_block) @as(u8, 1) else @as(u8, 3));
            if (sh := parseBorderShorthand(val, root_font_px)) {
                _.applyPhysicalBorderWidthParsed(p_start, sh.width, weight);
                _.applyPhysicalBorderWidthParsed(p_end, sh.width, weight);
                _.applyPhysicalBorderStyle(p_start, sh.style, weight);
                _.applyPhysicalBorderStyle(p_end, sh.style, weight);
                if (sh.has_color) {
                    _.applyPhysicalBorderColor(p_start, sh.color, weight);
                    _.applyPhysicalBorderColor(p_end, sh.color, weight);
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-block-width") || std.ascii.eqlIgnoreCase(name, "border-inline-width")) {
            const is_block = std.ascii.eqlIgnoreCase(name, "border-block-width");
            const p_start = _.resolveLogicalSide(if (is_block) @as(u8, 0) else @as(u8, 2));
            const p_end = _.resolveLogicalSide(if (is_block) @as(u8, 1) else @as(u8, 3));
            let pos: usize = 0;
            if (tok0 := nextCssValueToken(val, &pos)) {
                if (w0 := parseSingleBorderWidth(tok0, root_font_px)) {
                    let w1 = w0;
                    let ok = true;
                    if (tok1 := nextCssValueToken(val, &pos)) {
                        if (pw1 := parseSingleBorderWidth(tok1, root_font_px)) {
                            w1 = pw1;
                        } else {
                            ok = false;
                        }
                    }
                    if (ok && nextCssValueToken(val, &pos) == null) {
                        _.applyPhysicalBorderWidthParsed(p_start, w0, weight);
                        _.applyPhysicalBorderWidthParsed(p_end, w1, weight);
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-block-color") || std.ascii.eqlIgnoreCase(name, "border-inline-color")) {
            const is_block = std.ascii.eqlIgnoreCase(name, "border-block-color");
            const p_start = _.resolveLogicalSide(if (is_block) @as(u8, 0) else @as(u8, 2));
            const p_end = _.resolveLogicalSide(if (is_block) @as(u8, 1) else @as(u8, 3));
            let pos: usize = 0;
            if (tok0 := nextCssValueToken(val, &pos)) {
                if (c0 := CssColor.parse(tok0)) {
                    let c1 = c0;
                    if (tok1 := nextCssValueToken(val, &pos)) {
                        if (parsed_c1 := CssColor.parse(tok1)) c1 = parsed_c1;
                    }
                    _.applyPhysicalBorderColor(p_start, c0, weight);
                    _.applyPhysicalBorderColor(p_end, c1, weight);
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-block-style") || std.ascii.eqlIgnoreCase(name, "border-inline-style")) {
            const is_block = std.ascii.eqlIgnoreCase(name, "border-block-style");
            const p_start = _.resolveLogicalSide(if (is_block) @as(u8, 0) else @as(u8, 2));
            const p_end = _.resolveLogicalSide(if (is_block) @as(u8, 1) else @as(u8, 3));
            let pos: usize = 0;
            if (tok0 := nextCssValueToken(val, &pos)) {
                if (st0 := parseBorderStyleKeyword(tok0)) {
                    let st1 = st0;
                    let ok = true;
                    if (tok1 := nextCssValueToken(val, &pos)) {
                        if (pst1 := parseBorderStyleKeyword(tok1)) {
                            st1 = pst1;
                        } else {
                            ok = false;
                        }
                    }
                    if (ok && nextCssValueToken(val, &pos) == null) {
                        _.applyPhysicalBorderStyle(p_start, st0, weight);
                        _.applyPhysicalBorderStyle(p_end, st1, weight);
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-radius")) {
            // Take the horizontal radii part (before optional '/')
            const slash_idx = std.mem.indexOfScalar(u8, val, '/');
            const part = if (slash_idx != null) val[0..slash_idx.?] else val;
            let rads: [4]LengthPercentageOrAuto = [LengthPercentageOrAuto.zeroPx(); 4];
            let cnt: usize = 0;
            let it = std.mem.tokenizeAny(u8, part, " \t\r\n");
            while (cnt < 4) {
                const tok_opt = it.next();
                if (tok_opt == null) break;
                if (lpa := LengthPercentageOrAuto.parse(tok_opt.?)) {
                    rads[cnt] = lpa;
                    cnt += 1;
                }
            }
            if (cnt > 0) {
                const tl = rads[0];
                const tr = if (cnt >= 2) rads[1] else rads[0];
                const br = if (cnt >= 3) rads[2] else rads[0];
                const bl = if (cnt >= 4) rads[3] else tr;
                if (_.tryClaimSlot(PROP_BORDER_RADIUS, weight)) _.border_radius = tl;
                if (_.tryClaimSlot(PROP_BORDER_TL_RADIUS, weight)) {
                    _.border_tl_radius = tl;
                    _.has_border_tl_radius_y = false;
                }
                if (_.tryClaimSlot(PROP_BORDER_TR_RADIUS, weight)) {
                    _.border_tr_radius = tr;
                    _.has_border_tr_radius_y = false;
                }
                if (_.tryClaimSlot(PROP_BORDER_BR_RADIUS, weight)) {
                    _.border_br_radius = br;
                    _.has_border_br_radius_y = false;
                }
                if (_.tryClaimSlot(PROP_BORDER_BL_RADIUS, weight)) {
                    _.border_bl_radius = bl;
                    _.has_border_bl_radius_y = false;
                }
                if (s_idx := slash_idx) {
                    const part_y = val[s_idx + 1 ..];
                    let rads_y: [4]LengthPercentageOrAuto = [LengthPercentageOrAuto.zeroPx(); 4];
                    let cnt_y: usize = 0;
                    let it_y = std.mem.tokenizeAny(u8, part_y, " \t\r\n");
                    while (cnt_y < 4) {
                        const tok_y = it_y.next();
                        if (tok_y == null) break;
                        if (lpa_y := LengthPercentageOrAuto.parse(tok_y.?)) {
                            rads_y[cnt_y] = lpa_y;
                            cnt_y += 1;
                        }
                    }
                    if (cnt_y > 0) {
                        const tly = rads_y[0];
                        const try_v = if (cnt_y >= 2) rads_y[1] else rads_y[0];
                        const bry = if (cnt_y >= 3) rads_y[2] else rads_y[0];
                        const bly = if (cnt_y >= 4) rads_y[3] else try_v;
                        _.border_tl_radius_y = tly;
                        _.has_border_tl_radius_y = true;
                        _.border_tr_radius_y = try_v;
                        _.has_border_tr_radius_y = true;
                        _.border_br_radius_y = bry;
                        _.has_border_br_radius_y = true;
                        _.border_bl_radius_y = bly;
                        _.has_border_bl_radius_y = true;
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-top-left-radius")) {
            let rx_v = LengthPercentageOrAuto.zeroPx();
            let ry_v = LengthPercentageOrAuto.zeroPx();
            let has_y = false;
            if (parseCornerRadiusPair(val, &rx_v, &ry_v, &has_y)) {
                if (_.tryClaimSlot(PROP_BORDER_TL_RADIUS, weight)) {
                    _.border_tl_radius = rx_v;
                    _.border_tl_radius_y = ry_v;
                    _.has_border_tl_radius_y = has_y;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-top-right-radius")) {
            let rx_v = LengthPercentageOrAuto.zeroPx();
            let ry_v = LengthPercentageOrAuto.zeroPx();
            let has_y = false;
            if (parseCornerRadiusPair(val, &rx_v, &ry_v, &has_y)) {
                if (_.tryClaimSlot(PROP_BORDER_TR_RADIUS, weight)) {
                    _.border_tr_radius = rx_v;
                    _.border_tr_radius_y = ry_v;
                    _.has_border_tr_radius_y = has_y;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-bottom-right-radius")) {
            let rx_v = LengthPercentageOrAuto.zeroPx();
            let ry_v = LengthPercentageOrAuto.zeroPx();
            let has_y = false;
            if (parseCornerRadiusPair(val, &rx_v, &ry_v, &has_y)) {
                if (_.tryClaimSlot(PROP_BORDER_BR_RADIUS, weight)) {
                    _.border_br_radius = rx_v;
                    _.border_br_radius_y = ry_v;
                    _.has_border_br_radius_y = has_y;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-bottom-left-radius")) {
            let rx_v = LengthPercentageOrAuto.zeroPx();
            let ry_v = LengthPercentageOrAuto.zeroPx();
            let has_y = false;
            if (parseCornerRadiusPair(val, &rx_v, &ry_v, &has_y)) {
                if (_.tryClaimSlot(PROP_BORDER_BL_RADIUS, weight)) {
                    _.border_bl_radius = rx_v;
                    _.border_bl_radius_y = ry_v;
                    _.has_border_bl_radius_y = has_y;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "corner-shape")) {
            let shapes: [4]CornerShape = [CornerShape.Round; 4];
            let cnt: usize = 0;
            let it = std.mem.tokenizeAny(u8, val, " \t\r\n");
            while (cnt < 4) {
                const tok_opt = it.next();
                if (tok_opt == null) break;
                if (cs := CornerShape.parse(tok_opt.?)) {
                    shapes[cnt] = cs;
                    cnt += 1;
                }
            }
            if (cnt > 0 && _.tryClaimSlot(PROP_CORNER_SHAPE, weight)) {
                _.corner_shape_tl = shapes[0];
                _.corner_shape_tr = if (cnt >= 2) shapes[1] else shapes[0];
                _.corner_shape_br = if (cnt >= 3) shapes[2] else shapes[0];
                _.corner_shape_bl = if (cnt >= 4) shapes[3] else _.corner_shape_tr;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "box-shadow")) {
            if (_.tryClaimSlot(PROP_BOX_SHADOW, weight)) {
                const trimmed = std.mem.trim(u8, val, " \t\r\n");
                if (std.ascii.eqlIgnoreCase(trimmed, "none") || trimmed.len == 0) {
                    _.box_shadow = CssBoxShadow{};
                } else {
                    let sh = CssBoxShadow{ has_shadow: true };
                    let nums: [4]f32 = [0.0; 4];
                    let n_cnt: usize = 0;
                    let pos: usize = 0;
                    while (true) {
                        const tok_opt = nextCssValueToken(trimmed, &pos);
                        if (tok_opt == null) break;
                        const tok = tok_opt.?;
                        if (std.ascii.eqlIgnoreCase(tok, "inset")) {
                            sh.inset = true;
                        } else if (std.ascii.eqlIgnoreCase(tok, "currentcolor")) {
                            sh.has_color = false;
                        } else if (c := CssColor.parse(tok)) {
                            sh.color = c;
                            sh.has_color = true;
                        } else if (l := CssLength.parse(tok)) {
                            if (n_cnt < 4) {
                                nums[n_cnt] = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, g_cascade_viewport_w), @as(f64, g_cascade_viewport_h)));
                                n_cnt += 1;
                            }
                        } else if (vp := parseViewportLength(tok)) {
                            if (n_cnt < 4) {
                                nums[n_cnt] = @floatCast(resolveViewportUnitPx(vp.value, vp.kind, g_cascade_viewport_w, g_cascade_viewport_h, _.writing_mode.isVertical()));
                                n_cnt += 1;
                            }
                        }
                    }
                    if (n_cnt >= 2) {
                        sh.offset_x = nums[0];
                        sh.offset_y = nums[1];
                        if (n_cnt >= 3) sh.blur = nums[2];
                        if (n_cnt >= 4) sh.spread = nums[3];
                        _.box_shadow = sh;
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "outline")) {
            const trimmed = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trimmed, "none")) {
                if (_.tryClaimSlot(PROP_OUTLINE_STYLE, weight)) {
                    _.outline_style_none = true;
                    _.outline_style_auto = false;
                }
                if (_.tryClaimSlot(PROP_OUTLINE_WIDTH, weight)) _.outline_width = 0.0;
                return;
            }
            let pos: usize = 0;
            let saw_style = false;
            let saw_width = false;
            while (true) {
                const tok_opt = nextCssValueToken(trimmed, &pos);
                if (tok_opt == null) break;
                const tok = tok_opt.?;
                if (std.ascii.eqlIgnoreCase(tok, "none") || std.ascii.eqlIgnoreCase(tok, "hidden")) {
                    if (_.tryClaimSlot(PROP_OUTLINE_STYLE, weight)) {
                        _.outline_style_none = true;
                        _.outline_style_auto = false;
                    }
                    saw_style = true;
                } else if (std.ascii.eqlIgnoreCase(tok, "solid") || std.ascii.eqlIgnoreCase(tok, "dashed") || std.ascii.eqlIgnoreCase(tok, "dotted") || std.ascii.eqlIgnoreCase(tok, "double") || std.ascii.eqlIgnoreCase(tok, "auto") || std.ascii.eqlIgnoreCase(tok, "groove") || std.ascii.eqlIgnoreCase(tok, "ridge") || std.ascii.eqlIgnoreCase(tok, "inset") || std.ascii.eqlIgnoreCase(tok, "outset")) {
                    if (_.tryClaimSlot(PROP_OUTLINE_STYLE, weight)) {
                        _.outline_style_none = false;
                        _.outline_style_auto = std.ascii.eqlIgnoreCase(tok, "auto");
                    }
                    saw_style = true;
                } else if (std.ascii.eqlIgnoreCase(tok, "invert")) {
                    if (_.tryClaimSlot(PROP_OUTLINE_COLOR, weight)) {
                        _.outline_color_invert = true;
                        _.outline_color_auto = false;
                        _.has_explicit_outline_color = true;
                    }
                } else if (c := CssColor.parse(tok)) {
                    if (_.tryClaimSlot(PROP_OUTLINE_COLOR, weight)) {
                        _.outline_color = c;
                        _.outline_color_invert = false;
                        _.outline_color_auto = false;
                        _.has_explicit_outline_color = true;
                    }
                } else {
                    const ow = Cascade.parseBorderWidthToken(tok, root_font_px);
                    if (ow > 0.0 || std.mem.eql(u8, tok, "0") || std.ascii.eqlIgnoreCase(tok, "0px")) {
                        if (_.tryClaimSlot(PROP_OUTLINE_WIDTH, weight)) _.outline_width = ow;
                        saw_width = true;
                    }
                }
            }
            if (saw_style && !_.outline_style_none && !saw_width) {
                if (_.tryClaimSlot(PROP_OUTLINE_WIDTH, weight)) _.outline_width = 3.0;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "outline-width")) {
            const ow = Cascade.parseBorderWidthToken(val, root_font_px);
            if (_.tryClaimSlot(PROP_OUTLINE_WIDTH, weight)) _.outline_width = ow;
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "outline-style")) {
            const s = std.mem.trim(u8, val, " \t\r\n");
            if (_.tryClaimSlot(PROP_OUTLINE_STYLE, weight)) {
                _.outline_style_none = std.ascii.eqlIgnoreCase(s, "none") || std.ascii.eqlIgnoreCase(s, "hidden");
                _.outline_style_auto = std.ascii.eqlIgnoreCase(s, "auto");
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "outline-color")) {
            const s = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(s, "auto")) {
                if (_.tryClaimSlot(PROP_OUTLINE_COLOR, weight)) {
                    _.outline_color_auto = true;
                    _.outline_color_invert = false;
                    _.has_explicit_outline_color = true;
                }
            } else if (std.ascii.eqlIgnoreCase(s, "invert")) {
                if (_.tryClaimSlot(PROP_OUTLINE_COLOR, weight)) {
                    _.outline_color_invert = true;
                    _.outline_color_auto = false;
                    _.has_explicit_outline_color = true;
                }
            } else if (c := Cascade.parseColorTokenFromShorthand(val)) {
                if (_.tryClaimSlot(PROP_OUTLINE_COLOR, weight)) {
                    _.outline_color = c;
                    _.outline_color_auto = false;
                    _.outline_color_invert = false;
                    _.has_explicit_outline_color = true;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "outline-offset")) {
            if (l := CssLength.parse(val)) {
                if (_.tryClaimSlot(PROP_OUTLINE_OFFSET, weight)) {
                    _.outline_offset = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, g_cascade_viewport_w), @as(f64, g_cascade_viewport_h)));
                }
            } else if (vp := parseViewportLength(val)) {
                if (_.tryClaimSlot(PROP_OUTLINE_OFFSET, weight)) {
                    _.outline_offset = @floatCast(resolveViewportUnitPx(vp.value, vp.kind, g_cascade_viewport_w, g_cascade_viewport_h, _.writing_mode.isVertical()));
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "clip")) {
            const s = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(s, "auto") || std.ascii.eqlIgnoreCase(s, "none")) {
                if (_.tryClaimSlot(PROP_CLIP, weight)) {
                    _.legacy_clip = LegacyClipRect{};
                }
            } else if (std.ascii.startsWithIgnoreCase(s, "rect(")) {
                if (close_idx := std.mem.lastIndexOfScalar(u8, s, ')')) {
                    if (close_idx > 5) {
                        const inner = s[5..close_idx];
                        let args: [4]LengthPercentageOrAuto = [LengthPercentageOrAuto.autoVal(); 4];
                        let cnt: usize = 0;
                        let valid = true;
                        if (std.mem.indexOfScalar(u8, inner, ',') != null) {
                            let cit = std.mem.splitScalar(u8, inner, ',');
                            while (raw_seg := cit.next()) {
                                if (cnt >= 4) { valid = false; break; }
                                const seg = std.mem.trim(u8, raw_seg, " \t\r\n");
                                if (seg.len == 0 || std.mem.indexOfAny(u8, seg, " \t\r\n") != null) {
                                    valid = false;
                                    break;
                                }
                                if (lpa := LengthPercentageOrAuto.parse(seg)) {
                                    args[cnt] = lpa;
                                    cnt += 1;
                                } else {
                                    valid = false;
                                    break;
                                }
                            }
                        } else {
                            let it = std.mem.tokenizeAny(u8, inner, " \t\r\n");
                            while (tok_opt := it.next()) {
                                if (cnt >= 4) { valid = false; break; }
                                if (lpa := LengthPercentageOrAuto.parse(tok_opt)) {
                                    args[cnt] = lpa;
                                    cnt += 1;
                                } else {
                                    valid = false;
                                    break;
                                }
                            }
                        }
                        if (valid && cnt == 4) {
                            if (_.tryClaimSlot(PROP_CLIP, weight)) {
                                _.legacy_clip = LegacyClipRect {
                                    has_clip: true,
                                    top: args[0],
                                    right: args[1],
                                    bottom: args[2],
                                    left: args[3],
                                };
                            }
                        }
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "clip-path")) {
            if (_.tryClaimSlot(PROP_CLIP_PATH, weight)) {
                _.clip_path_inset = ClipPathInset{};
                _.clip_path = ClipPath{};
                let s = std.mem.trim(u8, val, " \t\r\n");
                if (std.ascii.eqlIgnoreCase(s, "none")) {
                    // Already cleared above
                } else {
                    let ref_box = ClipRefBox.BorderBox;
                    let has_ref_box = false;
                    // Optional leading <geometry-box>
                    let lead_pos: usize = 0;
                    if (first_tok := nextCssValueToken(s, &lead_pos)) {
                        if (rb := parseClipRefBox(first_tok)) {
                            ref_box = rb;
                            has_ref_box = true;
                            s = std.mem.trim(u8, s[lead_pos..], " \t\r\n");
                        }
                    }
                    if (s.len == 0 && has_ref_box) {
                        _.clip_path = ClipPath {
                            kind: ClipPathKind.Box,
                            ref_box: ref_box,
                        };
                    } else if (std.ascii.startsWithIgnoreCase(s, "inset(")) {
                        if (close_idx := findClipClosingParen(s, 5)) {
                            const tail = std.mem.trim(u8, s[close_idx + 1 ..], " \t\r\n");
                            let valid_tail = true;
                            if (tail.len > 0) {
                                if (has_ref_box) {
                                    valid_tail = false;
                                } else if (rb := parseClipRefBox(tail)) {
                                    ref_box = rb;
                                } else {
                                    valid_tail = false;
                                }
                            }
                            if (valid_tail && close_idx > 6) {
                                const inner = s[6..close_idx];
                                let args: [4]LengthPercentageOrAuto = [LengthPercentageOrAuto.zeroPx(); 4];
                                let cnt: usize = 0;
                                let pos: usize = 0;
                                while (cnt < 4) {
                                    const tok_opt = nextCssValueToken(inner, &pos);
                                    if (tok_opt == null) break;
                                    if (std.ascii.eqlIgnoreCase(tok_opt.?, "round")) break;
                                    if (lpa := LengthPercentageOrAuto.parse(tok_opt.?)) {
                                        args[cnt] = lpa;
                                        cnt += 1;
                                    }
                                }
                                if (cnt > 0) {
                                    const t = args[0];
                                    const r = if (cnt >= 2) args[1] else args[0];
                                    const b = if (cnt >= 3) args[2] else args[0];
                                    const l = if (cnt >= 4) args[3] else r;
                                    _.clip_path_inset = ClipPathInset {
                                        has_clip: true,
                                        ref_box: ref_box,
                                        top: t,
                                        right: r,
                                        bottom: b,
                                        left: l,
                                    };
                                }
                            }
                        }
                    } else if (std.ascii.startsWithIgnoreCase(s, "circle(")) {
                        if (close_idx := findClipClosingParen(s, 6)) {
                            const tail = std.mem.trim(u8, s[close_idx + 1 ..], " \t\r\n");
                            let valid_tail = true;
                            if (tail.len > 0) {
                                if (has_ref_box) {
                                    valid_tail = false;
                                } else if (rb := parseClipRefBox(tail)) {
                                    ref_box = rb;
                                } else {
                                    valid_tail = false;
                                }
                            }
                            if (valid_tail) {
                                const inner = s[7..close_idx];
                                if (cp := parseClipCircle(inner)) {
                                    let cp_mut = cp;
                                    cp_mut.ref_box = ref_box;
                                    _.clip_path = cp_mut;
                                }
                            }
                        }
                    } else if (std.ascii.startsWithIgnoreCase(s, "ellipse(")) {
                        if (close_idx := findClipClosingParen(s, 7)) {
                            const tail = std.mem.trim(u8, s[close_idx + 1 ..], " \t\r\n");
                            let valid_tail = true;
                            if (tail.len > 0) {
                                if (has_ref_box) {
                                    valid_tail = false;
                                } else if (rb := parseClipRefBox(tail)) {
                                    ref_box = rb;
                                } else {
                                    valid_tail = false;
                                }
                            }
                            if (valid_tail) {
                                const inner = s[8..close_idx];
                                if (cp := parseClipEllipse(inner)) {
                                    let cp_mut = cp;
                                    cp_mut.ref_box = ref_box;
                                    _.clip_path = cp_mut;
                                }
                            }
                        }
                    } else if (std.ascii.startsWithIgnoreCase(s, "polygon(")) {
                        if (close_idx := findClipClosingParen(s, 7)) {
                            const tail = std.mem.trim(u8, s[close_idx + 1 ..], " \t\r\n");
                            let valid_tail = true;
                            if (tail.len > 0) {
                                if (has_ref_box) {
                                    valid_tail = false;
                                } else if (rb := parseClipRefBox(tail)) {
                                    ref_box = rb;
                                } else {
                                    valid_tail = false;
                                }
                            }
                            if (valid_tail) {
                                const inner = s[8..close_idx];
                                if (cp := parseClipPolygon(inner)) {
                                    let cp_mut = cp;
                                    cp_mut.ref_box = ref_box;
                                    _.clip_path = cp_mut;
                                }
                            }
                        }
                    } else if (std.ascii.startsWithIgnoreCase(s, "xywh(")) {
                        if (close_idx := findClipClosingParen(s, 4)) {
                            const tail = std.mem.trim(u8, s[close_idx + 1 ..], " \t\r\n");
                            let valid_tail = true;
                            if (tail.len > 0) {
                                if (has_ref_box) {
                                    valid_tail = false;
                                } else if (rb := parseClipRefBox(tail)) {
                                    ref_box = rb;
                                } else {
                                    valid_tail = false;
                                }
                            }
                            if (valid_tail) {
                                const inner = s[5..close_idx];
                                if (cp := parseClipXywh(inner)) {
                                    let cp_mut = cp;
                                    cp_mut.ref_box = ref_box;
                                    _.clip_path = cp_mut;
                                }
                            }
                        }
                    } else if (std.ascii.startsWithIgnoreCase(s, "rect(")) {
                        if (close_idx := findClipClosingParen(s, 4)) {
                            const tail = std.mem.trim(u8, s[close_idx + 1 ..], " \t\r\n");
                            let valid_tail = true;
                            if (tail.len > 0) {
                                if (has_ref_box) {
                                    valid_tail = false;
                                } else if (rb := parseClipRefBox(tail)) {
                                    ref_box = rb;
                                } else {
                                    valid_tail = false;
                                }
                            }
                            if (valid_tail) {
                                const inner = s[5..close_idx];
                                if (cp := parseClipRect(inner)) {
                                    let cp_mut = cp;
                                    cp_mut.ref_box = ref_box;
                                    _.clip_path = cp_mut;
                                }
                            }
                        }
                    } else if (std.ascii.startsWithIgnoreCase(s, "shape(")) {
                        if (close_idx := findClipClosingParen(s, 5)) {
                            const tail = std.mem.trim(u8, s[close_idx + 1 ..], " \t\r\n");
                            let valid_tail = true;
                            if (tail.len > 0) {
                                if (has_ref_box) {
                                    valid_tail = false;
                                } else if (rb := parseClipRefBox(tail)) {
                                    ref_box = rb;
                                } else {
                                    valid_tail = false;
                                }
                            }
                            if (valid_tail) {
                                const inner = s[6..close_idx];
                                if (cp := parseClipShape(inner)) {
                                    let cp_mut = cp;
                                    cp_mut.ref_box = ref_box;
                                    _.clip_path = cp_mut;
                                }
                            }
                        }
                    } else if (std.ascii.startsWithIgnoreCase(s, "path(")) {
                        if (close_idx := findClipClosingParen(s, 4)) {
                            const tail = std.mem.trim(u8, s[close_idx + 1 ..], " \t\r\n");
                            let valid_tail = true;
                            if (tail.len > 0) {
                                if (has_ref_box) {
                                    valid_tail = false;
                                } else if (rb := parseClipRefBox(tail)) {
                                    ref_box = rb;
                                } else {
                                    valid_tail = false;
                                }
                            }
                            if (valid_tail) {
                                const inner = s[5..close_idx];
                                if (cp := parseClipPathFn(inner)) {
                                    let cp_mut = cp;
                                    cp_mut.ref_box = ref_box;
                                    _.clip_path = cp_mut;
                                }
                            }
                        }
                    } else if (std.ascii.startsWithIgnoreCase(s, "url(")) {
                        if (close_idx := findClipClosingParen(s, 3)) {
                            let inner = std.mem.trim(u8, s[4..close_idx], " \t\r\n");
                            if (inner.len >= 2 && ((inner[0] == '"' && inner[inner.len - 1] == '"') || (inner[0] == '\'' && inner[inner.len - 1] == '\''))) {
                                inner = std.mem.trim(u8, inner[1 .. inner.len - 1], " \t\r\n");
                            }
                            if (inner.len > 1 && inner[0] == '#') {
                                _.clip_path = ClipPath {
                                    kind: ClipPathKind.Url,
                                    ref_box: ref_box,
                                    url_id: inner[1..],
                                };
                            }
                        }
                    }
                }
            }
            return;
        }

        // Inset / Top / Right / Bottom / Left
        if (std.ascii.eqlIgnoreCase(name, "inset")) {
            if (quad := Cascade.parseBoxQuad(val)) {
                if (_.tryClaimSlot(PROP_TOP, weight)) _.top = quad.top;
                if (_.tryClaimSlot(PROP_RIGHT, weight)) _.right = quad.right;
                if (_.tryClaimSlot(PROP_BOTTOM, weight)) _.bottom = quad.bottom;
                if (_.tryClaimSlot(PROP_LEFT, weight)) _.left = quad.left;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "top")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (_.tryClaimSlot(PROP_TOP, weight)) _.top = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "right")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (_.tryClaimSlot(PROP_RIGHT, weight)) _.right = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "bottom")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (_.tryClaimSlot(PROP_BOTTOM, weight)) _.bottom = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "left")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (_.tryClaimSlot(PROP_LEFT, weight)) _.left = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "inset-block")) {
            let it = std.mem.tokenizeAny(u8, val, " \t\r\n");
            if (tok1 := it.next()) {
                if (v1 := LengthPercentageOrAuto.parse(tok1)) {
                    let v2 = v1;
                    if (tok2 := it.next()) {
                        v2 = LengthPercentageOrAuto.parse(tok2) ?? v1;
                    }
                    _.applyPhysicalInset(_.resolveLogicalSide(0), v1, weight);
                    _.applyPhysicalInset(_.resolveLogicalSide(1), v2, weight);
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "inset-block-start")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                _.applyPhysicalInset(_.resolveLogicalSide(0), lpa, weight);
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "inset-block-end")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                _.applyPhysicalInset(_.resolveLogicalSide(1), lpa, weight);
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "inset-inline")) {
            let it = std.mem.tokenizeAny(u8, val, " \t\r\n");
            if (tok1 := it.next()) {
                if (v1 := LengthPercentageOrAuto.parse(tok1)) {
                    let v2 = v1;
                    if (tok2 := it.next()) {
                        v2 = LengthPercentageOrAuto.parse(tok2) ?? v1;
                    }
                    _.applyPhysicalInset(_.resolveLogicalSide(2), v1, weight);
                    _.applyPhysicalInset(_.resolveLogicalSide(3), v2, weight);
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "inset-inline-start")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                _.applyPhysicalInset(_.resolveLogicalSide(2), lpa, weight);
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "inset-inline-end")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                _.applyPhysicalInset(_.resolveLogicalSide(3), lpa, weight);
            }
            return;
        }

        // Flexbox properties
        if (std.ascii.eqlIgnoreCase(name, "flex-direction")) {
            if (fd := FlexDirection.parse(val)) {
                if (_.tryClaimSlot(PROP_FLEX_DIRECTION, weight)) _.flex_direction = fd;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "flex-wrap") || std.ascii.eqlIgnoreCase(name, "-webkit-flex-wrap")) {
            if (fw := FlexWrap.parse(val)) {
                if (_.tryClaimSlot(PROP_FLEX_WRAP, weight)) _.flex_wrap = fw;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "flex-flow")) {
            let it = std.mem.tokenizeAny(u8, val, " \t\r\n");
            while (tok := it.next()) {
                if (fd := FlexDirection.parse(tok)) {
                    if (_.tryClaimSlot(PROP_FLEX_DIRECTION, weight)) _.flex_direction = fd;
                } else if (fw := FlexWrap.parse(tok)) {
                    if (_.tryClaimSlot(PROP_FLEX_WRAP, weight)) _.flex_wrap = fw;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "justify-content")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
                if (_.tryClaimSlot(PROP_JUSTIFY_CONTENT, weight)) _.align_needs_js_mask |= (1 << 3);
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_JUSTIFY_CONTENT, weight)) {
                    _.align_needs_js_mask &= ~@as(u8, 1 << 3);
                    _.justify_content = JustifyContent.FlexStart;
                    _.justify_content_len = 0;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_JUSTIFY_CONTENT, weight)) {
                    _.align_needs_js_mask &= ~@as(u8, 1 << 3);
                    const p_str = _.parent_justify_content_buf[0.._.parent_justify_content_len];
                    copyAlignBuf(&_.justify_content_buf, &_.justify_content_len, p_str);
                    if (jc := JustifyContent.parse(if (p_str.len > 0) p_str else "normal")) _.justify_content = jc;
                }
                return;
            }
            let norm_buf: [48]u8 = undefined;
            const norm = normalizeSpaceLower(tv, &norm_buf);
            if (norm.len > 0 && isValidCssContentDistributionValue(norm, true)) {
                if (_.tryClaimSlot(PROP_JUSTIFY_CONTENT, weight)) {
                    _.align_needs_js_mask &= ~@as(u8, 1 << 3);
                    let c_buf: [48]u8 = undefined;
                    const c_str = canonicalizeAlignValue(norm, false, &c_buf);
                    copyAlignBuf(&_.justify_content_buf, &_.justify_content_len, c_str);
                    if (jc := JustifyContent.parse(norm)) _.justify_content = jc;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "align-content")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
                if (_.tryClaimSlot(PROP_ALIGN_CONTENT, weight)) _.align_needs_js_mask |= (1 << 0);
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_ALIGN_CONTENT, weight)) {
                    _.align_needs_js_mask &= ~@as(u8, 1 << 0);
                    _.align_content_len = 0;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_ALIGN_CONTENT, weight)) {
                    _.align_needs_js_mask &= ~@as(u8, 1 << 0);
                    const p_str = _.parent_align_content_buf[0.._.parent_align_content_len];
                    copyAlignBuf(&_.align_content_buf, &_.align_content_len, p_str);
                }
                return;
            }
            let norm_buf: [48]u8 = undefined;
            const norm = normalizeSpaceLower(tv, &norm_buf);
            if (norm.len > 0 && isValidCssContentDistributionValue(norm, false)) {
                if (_.tryClaimSlot(PROP_ALIGN_CONTENT, weight)) {
                    _.align_needs_js_mask &= ~@as(u8, 1 << 0);
                    let c_buf: [48]u8 = undefined;
                    const c_str = canonicalizeAlignValue(norm, false, &c_buf);
                    copyAlignBuf(&_.align_content_buf, &_.align_content_len, c_str);
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "align-items")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
                if (_.tryClaimSlot(PROP_ALIGN_ITEMS, weight)) _.align_needs_js_mask |= (1 << 1);
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_ALIGN_ITEMS, weight)) {
                    _.align_needs_js_mask &= ~@as(u8, 1 << 1);
                    _.align_items = AlignItems.Stretch;
                    _.align_items_len = 0;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_ALIGN_ITEMS, weight)) {
                    _.align_needs_js_mask &= ~@as(u8, 1 << 1);
                    const p_str = _.parent_align_items_buf[0.._.parent_align_items_len];
                    copyAlignBuf(&_.align_items_buf, &_.align_items_len, p_str);
                    if (ai := AlignItems.parse(if (p_str.len > 0) p_str else "normal")) _.align_items = ai;
                }
                return;
            }
            let norm_buf: [48]u8 = undefined;
            const norm = normalizeSpaceLower(tv, &norm_buf);
            if (norm.len > 0 && isValidCssAlignSelfOrItemsValue(norm, false)) {
                if (_.tryClaimSlot(PROP_ALIGN_ITEMS, weight)) {
                    _.align_needs_js_mask &= ~@as(u8, 1 << 1);
                    let c_buf: [48]u8 = undefined;
                    const c_str = canonicalizeAlignValue(norm, false, &c_buf);
                    copyAlignBuf(&_.align_items_buf, &_.align_items_len, c_str);
                    if (ai := AlignItems.parse(norm)) _.align_items = ai;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "align-self")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
                if (_.tryClaimSlot(PROP_ALIGN_SELF, weight)) _.align_needs_js_mask |= (1 << 2);
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_ALIGN_SELF, weight)) {
                    _.align_needs_js_mask &= ~@as(u8, 1 << 2);
                    _.align_self = AlignSelf.Auto;
                    _.align_self_len = 0;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_ALIGN_SELF, weight)) {
                    _.align_needs_js_mask &= ~@as(u8, 1 << 2);
                    const p_str = _.parent_align_self_buf[0.._.parent_align_self_len];
                    copyAlignBuf(&_.align_self_buf, &_.align_self_len, p_str);
                    if (aself := AlignSelf.parse(if (p_str.len > 0) p_str else "auto")) _.align_self = aself;
                }
                return;
            }
            let norm_buf: [48]u8 = undefined;
            const norm = normalizeSpaceLower(tv, &norm_buf);
            if (norm.len > 0 && (isValidCssAlignSelfOrItemsValue(norm, true) || std.mem.eql(u8, norm, "anchor-center"))) {
                if (_.tryClaimSlot(PROP_ALIGN_SELF, weight)) {
                    _.align_needs_js_mask &= ~@as(u8, 1 << 2);
                    let c_buf: [48]u8 = undefined;
                    const c_str = canonicalizeAlignValue(norm, false, &c_buf);
                    copyAlignBuf(&_.align_self_buf, &_.align_self_len, c_str);
                    if (aself := AlignSelf.parse(norm)) _.align_self = aself;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "justify-items")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
                if (_.tryClaimSlot(PROP_JUSTIFY_ITEMS, weight)) _.align_needs_js_mask |= (1 << 4);
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_JUSTIFY_ITEMS, weight)) {
                    _.align_needs_js_mask &= ~@as(u8, 1 << 4);
                    const p_str = _.parent_justify_items_buf[0.._.parent_justify_items_len];
                    if (std.mem.startsWith(u8, p_str, "legacy ")) {
                        copyAlignBuf(&_.justify_items_buf, &_.justify_items_len, p_str);
                    } else {
                        _.justify_items_len = 0;
                    }
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_JUSTIFY_ITEMS, weight)) {
                    _.align_needs_js_mask &= ~@as(u8, 1 << 4);
                    const p_str = _.parent_justify_items_buf[0.._.parent_justify_items_len];
                    copyAlignBuf(&_.justify_items_buf, &_.justify_items_len, p_str);
                }
                return;
            }
            let norm_buf: [48]u8 = undefined;
            const norm = normalizeSpaceLower(tv, &norm_buf);
            if (norm.len > 0 && isValidJustifyItemsOrSelfTokenSet(norm, false)) {
                if (_.tryClaimSlot(PROP_JUSTIFY_ITEMS, weight)) {
                    _.align_needs_js_mask &= ~@as(u8, 1 << 4);
                    if (std.mem.eql(u8, norm, "legacy")) {
                        const p_str = _.parent_justify_items_buf[0.._.parent_justify_items_len];
                        if (std.mem.startsWith(u8, p_str, "legacy ")) {
                            copyAlignBuf(&_.justify_items_buf, &_.justify_items_len, p_str);
                        } else {
                            _.justify_items_len = 0;
                        }
                    } else {
                        let c_buf: [48]u8 = undefined;
                        const c_str = canonicalizeAlignValue(norm, true, &c_buf);
                        copyAlignBuf(&_.justify_items_buf, &_.justify_items_len, c_str);
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "justify-self")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
                if (_.tryClaimSlot(PROP_JUSTIFY_SELF, weight)) _.align_needs_js_mask |= (1 << 5);
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_JUSTIFY_SELF, weight)) {
                    _.align_needs_js_mask &= ~@as(u8, 1 << 5);
                    _.justify_self_len = 0;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_JUSTIFY_SELF, weight)) {
                    _.align_needs_js_mask &= ~@as(u8, 1 << 5);
                    const p_str = _.parent_justify_self_buf[0.._.parent_justify_self_len];
                    copyAlignBuf(&_.justify_self_buf, &_.justify_self_len, p_str);
                }
                return;
            }
            let norm_buf: [48]u8 = undefined;
            const norm = normalizeSpaceLower(tv, &norm_buf);
            if (norm.len > 0 && isValidJustifyItemsOrSelfTokenSet(norm, true)) {
                if (_.tryClaimSlot(PROP_JUSTIFY_SELF, weight)) {
                    _.align_needs_js_mask &= ~@as(u8, 1 << 5);
                    let c_buf: [48]u8 = undefined;
                    const c_str = canonicalizeAlignValue(norm, false, &c_buf);
                    copyAlignBuf(&_.justify_self_buf, &_.justify_self_len, c_str);
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "place-content") || std.ascii.eqlIgnoreCase(name, "place-items") || std.ascii.eqlIgnoreCase(name, "place-self")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
                if (std.ascii.eqlIgnoreCase(name, "place-content")) _.align_needs_js_mask |= (1 << 0) | (1 << 3);
                else if (std.ascii.eqlIgnoreCase(name, "place-items")) _.align_needs_js_mask |= (1 << 1) | (1 << 4);
                else _.align_needs_js_mask |= (1 << 2) | (1 << 5);
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (std.ascii.eqlIgnoreCase(name, "place-content")) {
                    if (_.tryClaimSlot(PROP_ALIGN_CONTENT, weight)) {
                        _.align_needs_js_mask &= ~@as(u8, 1 << 0);
                        _.align_content_len = 0;
                    }
                    if (_.tryClaimSlot(PROP_JUSTIFY_CONTENT, weight)) {
                        _.align_needs_js_mask &= ~@as(u8, 1 << 3);
                        _.justify_content = JustifyContent.FlexStart;
                        _.justify_content_len = 0;
                    }
                } else if (std.ascii.eqlIgnoreCase(name, "place-items")) {
                    if (_.tryClaimSlot(PROP_ALIGN_ITEMS, weight)) {
                        _.align_needs_js_mask &= ~@as(u8, 1 << 1);
                        _.align_items = AlignItems.Stretch;
                        _.align_items_len = 0;
                    }
                    if (_.tryClaimSlot(PROP_JUSTIFY_ITEMS, weight)) {
                        _.align_needs_js_mask &= ~@as(u8, 1 << 4);
                        const p_str = _.parent_justify_items_buf[0.._.parent_justify_items_len];
                        if (std.mem.startsWith(u8, p_str, "legacy ")) {
                            copyAlignBuf(&_.justify_items_buf, &_.justify_items_len, p_str);
                        } else {
                            _.justify_items_len = 0;
                        }
                    }
                } else {
                    if (_.tryClaimSlot(PROP_ALIGN_SELF, weight)) {
                        _.align_needs_js_mask &= ~@as(u8, 1 << 2);
                        _.align_self = AlignSelf.Auto;
                        _.align_self_len = 0;
                    }
                    if (_.tryClaimSlot(PROP_JUSTIFY_SELF, weight)) {
                        _.align_needs_js_mask &= ~@as(u8, 1 << 5);
                        _.justify_self_len = 0;
                    }
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (std.ascii.eqlIgnoreCase(name, "place-content")) {
                    if (_.tryClaimSlot(PROP_ALIGN_CONTENT, weight)) {
                        _.align_needs_js_mask &= ~@as(u8, 1 << 0);
                        const pa = _.parent_align_content_buf[0.._.parent_align_content_len];
                        copyAlignBuf(&_.align_content_buf, &_.align_content_len, pa);
                    }
                    if (_.tryClaimSlot(PROP_JUSTIFY_CONTENT, weight)) {
                        _.align_needs_js_mask &= ~@as(u8, 1 << 3);
                        const pj = _.parent_justify_content_buf[0.._.parent_justify_content_len];
                        copyAlignBuf(&_.justify_content_buf, &_.justify_content_len, pj);
                        if (jc := JustifyContent.parse(if (pj.len > 0) pj else "normal")) _.justify_content = jc;
                    }
                } else if (std.ascii.eqlIgnoreCase(name, "place-items")) {
                    if (_.tryClaimSlot(PROP_ALIGN_ITEMS, weight)) {
                        _.align_needs_js_mask &= ~@as(u8, 1 << 1);
                        const pa = _.parent_align_items_buf[0.._.parent_align_items_len];
                        copyAlignBuf(&_.align_items_buf, &_.align_items_len, pa);
                        if (ai := AlignItems.parse(if (pa.len > 0) pa else "normal")) _.align_items = ai;
                    }
                    if (_.tryClaimSlot(PROP_JUSTIFY_ITEMS, weight)) {
                        _.align_needs_js_mask &= ~@as(u8, 1 << 4);
                        const pj = _.parent_justify_items_buf[0.._.parent_justify_items_len];
                        copyAlignBuf(&_.justify_items_buf, &_.justify_items_len, pj);
                    }
                } else {
                    if (_.tryClaimSlot(PROP_ALIGN_SELF, weight)) {
                        _.align_needs_js_mask &= ~@as(u8, 1 << 2);
                        const pa = _.parent_align_self_buf[0.._.parent_align_self_len];
                        copyAlignBuf(&_.align_self_buf, &_.align_self_len, pa);
                        if (aself := AlignSelf.parse(if (pa.len > 0) pa else "auto")) _.align_self = aself;
                    }
                    if (_.tryClaimSlot(PROP_JUSTIFY_SELF, weight)) {
                        _.align_needs_js_mask &= ~@as(u8, 1 << 5);
                        const pj = _.parent_justify_self_buf[0.._.parent_justify_self_len];
                        copyAlignBuf(&_.justify_self_buf, &_.justify_self_len, pj);
                    }
                }
                return;
            }
            let norm_buf: [64]u8 = undefined;
            const norm = normalizeSpaceLower(tv, &norm_buf);
            if (norm.len == 0) return;
            let toks: [4][]const u8 = ["", "", "", ""];
            let n: usize = 0;
            let it = std.mem.tokenizeScalar(u8, norm, ' ');
            while (tok := it.next()) {
                if (n >= 4) return;
                toks[n] = tok;
                n += 1;
            }
            if (n == 0) return;
            // Split into 1 or 2 alignment values using CSS Box Alignment rules
            let split_idx: usize = 1;
            if (n >= 2 && (std.mem.eql(u8, toks[0], "first") || std.mem.eql(u8, toks[0], "last") ||
                std.mem.eql(u8, toks[0], "safe") || std.mem.eql(u8, toks[0], "unsafe")))
            {
                split_idx = 2;
            }
            if (split_idx > n) return;
            let a_buf: [48]u8 = undefined;
            let a_len: usize = 0;
            let i: usize = 0;
            while (i < split_idx) : (i += 1) {
                if (i > 0) { a_buf[a_len] = ' '; a_len += 1; }
                @memcpy(a_buf[a_len .. a_len + toks[i].len], toks[i]);
                a_len += toks[i].len;
            }
            const a_str = a_buf[0..a_len];
            let j_buf: [48]u8 = undefined;
            let j_len: usize = 0;
            if (split_idx < n) {
                i = split_idx;
                while (i < n) : (i += 1) {
                    if (j_len > 0) { j_buf[j_len] = ' '; j_len += 1; }
                    @memcpy(j_buf[j_len .. j_len + toks[i].len], toks[i]);
                    j_len += toks[i].len;
                }
            } else {
                @memcpy(j_buf[0..a_len], a_str);
                j_len = a_len;
            }
            const j_str: []const u8 = j_buf[0..j_len];
            if (std.ascii.eqlIgnoreCase(name, "place-content")) {
                let jc_str: []const u8 = j_str;
                if (split_idx == n && (std.mem.eql(u8, j_str, "baseline") || std.mem.eql(u8, j_str, "first baseline") || std.mem.eql(u8, j_str, "last baseline"))) {
                    jc_str = "start";
                }
                if (isValidCssContentDistributionValue(a_str, false) && isValidCssContentDistributionValue(jc_str, true)) {
                    if (_.tryClaimSlot(PROP_ALIGN_CONTENT, weight)) {
                        _.align_needs_js_mask &= ~@as(u8, 1 << 0);
                        let cb: [48]u8 = undefined;
                        copyAlignBuf(&_.align_content_buf, &_.align_content_len, canonicalizeAlignValue(a_str, false, &cb));
                    }
                    if (_.tryClaimSlot(PROP_JUSTIFY_CONTENT, weight)) {
                        _.align_needs_js_mask &= ~@as(u8, 1 << 3);
                        let cb: [48]u8 = undefined;
                        copyAlignBuf(&_.justify_content_buf, &_.justify_content_len, canonicalizeAlignValue(jc_str, false, &cb));
                        if (jc := JustifyContent.parse(jc_str)) _.justify_content = jc;
                    }
                }
            } else if (std.ascii.eqlIgnoreCase(name, "place-items")) {
                if (isValidCssAlignSelfOrItemsValue(a_str, false) && isValidJustifyItemsOrSelfTokenSet(j_str, false)) {
                    if (_.tryClaimSlot(PROP_ALIGN_ITEMS, weight)) {
                        _.align_needs_js_mask &= ~@as(u8, 1 << 1);
                        let cb: [48]u8 = undefined;
                        copyAlignBuf(&_.align_items_buf, &_.align_items_len, canonicalizeAlignValue(a_str, false, &cb));
                        if (ai := AlignItems.parse(a_str)) _.align_items = ai;
                    }
                    if (_.tryClaimSlot(PROP_JUSTIFY_ITEMS, weight)) {
                        _.align_needs_js_mask &= ~@as(u8, 1 << 4);
                        if (std.mem.eql(u8, j_str, "legacy")) {
                            const p_str = _.parent_justify_items_buf[0.._.parent_justify_items_len];
                            if (std.mem.startsWith(u8, p_str, "legacy ")) copyAlignBuf(&_.justify_items_buf, &_.justify_items_len, p_str)
                            else _.justify_items_len = 0;
                        } else {
                            let cb: [48]u8 = undefined;
                            copyAlignBuf(&_.justify_items_buf, &_.justify_items_len, canonicalizeAlignValue(j_str, true, &cb));
                        }
                    }
                }
            } else {
                if (isValidCssAlignSelfOrItemsValue(a_str, true) && isValidJustifyItemsOrSelfTokenSet(j_str, true)) {
                    if (_.tryClaimSlot(PROP_ALIGN_SELF, weight)) {
                        _.align_needs_js_mask &= ~@as(u8, 1 << 2);
                        let cb: [48]u8 = undefined;
                        copyAlignBuf(&_.align_self_buf, &_.align_self_len, canonicalizeAlignValue(a_str, false, &cb));
                        if (aself := AlignSelf.parse(a_str)) _.align_self = aself;
                    }
                    if (_.tryClaimSlot(PROP_JUSTIFY_SELF, weight)) {
                        _.align_needs_js_mask &= ~@as(u8, 1 << 5);
                        let cb: [48]u8 = undefined;
                        copyAlignBuf(&_.justify_self_buf, &_.justify_self_len, canonicalizeAlignValue(j_str, false, &cb));
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "column-count")) {
            const tr_cc = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tr_cc, "auto")) {
                if (_.tryClaimSlot(PROP_COLUMN_COUNT, weight)) _.column_count = 0;
            } else {
                const cc = std.fmt.parseInt(u32, tr_cc, 10) catch 0;
                if (cc > 0) {
                    if (_.tryClaimSlot(PROP_COLUMN_COUNT, weight)) _.column_count = cc;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "columns")) {
            let it_cols = std.mem.tokenizeAny(u8, val, " \t\r\n");
            while (tok_c := it_cols.next()) {
                if (!std.ascii.eqlIgnoreCase(tok_c, "auto")) {
                    const cc = std.fmt.parseInt(u32, tok_c, 10) catch 0;
                    if (cc > 0) {
                        if (_.tryClaimSlot(PROP_COLUMN_COUNT, weight)) _.column_count = cc;
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "writing-mode")) {
            const tr_wm = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tr_wm, "initial")) {
                if (_.tryClaimSlot(PROP_WRITING_MODE, weight)) _.writing_mode = WritingMode.HorizontalTb;
                return;
            }
            if (std.ascii.eqlIgnoreCase(tr_wm, "inherit") || std.ascii.eqlIgnoreCase(tr_wm, "unset")) {
                if (_.tryClaimSlot(PROP_WRITING_MODE, weight)) _.writing_mode = _.parent_writing_mode;
                return;
            }
            let wm_val: WritingMode? = null;
            if (std.ascii.eqlIgnoreCase(tr_wm, "horizontal-tb") || std.ascii.eqlIgnoreCase(tr_wm, "lr") || std.ascii.eqlIgnoreCase(tr_wm, "lr-tb") || std.ascii.eqlIgnoreCase(tr_wm, "rl") || std.ascii.eqlIgnoreCase(tr_wm, "rl-tb")) {
                wm_val = WritingMode.HorizontalTb;
            } else if (std.ascii.eqlIgnoreCase(tr_wm, "vertical-rl") || std.ascii.eqlIgnoreCase(tr_wm, "tb") || std.ascii.eqlIgnoreCase(tr_wm, "tb-rl")) {
                wm_val = WritingMode.VerticalRl;
            } else if (std.ascii.eqlIgnoreCase(tr_wm, "vertical-lr")) {
                wm_val = WritingMode.VerticalLr;
            } else if (std.ascii.eqlIgnoreCase(tr_wm, "sideways-rl")) {
                wm_val = WritingMode.SidewaysRl;
            } else if (std.ascii.eqlIgnoreCase(tr_wm, "sideways-lr")) {
                wm_val = WritingMode.SidewaysLr;
            }
            if (wm := wm_val) {
                if (_.tryClaimSlot(PROP_WRITING_MODE, weight)) _.writing_mode = wm;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "text-orientation")) {
            const tr_to = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tr_to, "initial")) {
                if (_.tryClaimSlot(PROP_TEXT_ORIENTATION, weight)) _.text_orientation = 0;
                return;
            }
            if (std.ascii.eqlIgnoreCase(tr_to, "inherit") || std.ascii.eqlIgnoreCase(tr_to, "unset")) {
                if (_.tryClaimSlot(PROP_TEXT_ORIENTATION, weight)) _.text_orientation = _.parent_text_orientation;
                return;
            }
            if (std.ascii.eqlIgnoreCase(tr_to, "mixed")) {
                if (_.tryClaimSlot(PROP_TEXT_ORIENTATION, weight)) _.text_orientation = 0;
            } else if (std.ascii.eqlIgnoreCase(tr_to, "upright")) {
                if (_.tryClaimSlot(PROP_TEXT_ORIENTATION, weight)) _.text_orientation = 1;
            } else if (std.ascii.eqlIgnoreCase(tr_to, "sideways") || std.ascii.eqlIgnoreCase(tr_to, "sideways-right")) {
                if (_.tryClaimSlot(PROP_TEXT_ORIENTATION, weight)) _.text_orientation = 2;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "ruby-position")) {
            const tr_rp = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tr_rp, "initial")) {
                if (_.tryClaimSlot(PROP_RUBY_POSITION, weight)) _.ruby_position = 0;
                return;
            }
            if (std.ascii.eqlIgnoreCase(tr_rp, "inherit") || std.ascii.eqlIgnoreCase(tr_rp, "unset")) {
                if (_.tryClaimSlot(PROP_RUBY_POSITION, weight)) _.ruby_position = _.parent_ruby_position;
                return;
            }
            let has_alt = false;
            let has_over = false;
            let has_under = false;
            let rp_valid = true;
            let rp_tok_cnt: usize = 0;
            let rp_it = std.mem.tokenizeAny(u8, tr_rp, " \t\r\n");
            while (tok := rp_it.next()) {
                rp_tok_cnt += 1;
                if (std.ascii.eqlIgnoreCase(tok, "alternate") && !has_alt) {
                    has_alt = true;
                } else if (std.ascii.eqlIgnoreCase(tok, "over") && !has_over && !has_under) {
                    has_over = true;
                } else if (std.ascii.eqlIgnoreCase(tok, "under") && !has_over && !has_under) {
                    has_under = true;
                } else {
                    rp_valid = false;
                    break;
                }
            }
            if (rp_valid && rp_tok_cnt > 0) {
                const rp_code: u8 = if (has_alt && has_under)
                    @as(u8, 3)
                else if (has_alt)
                    @as(u8, 0)
                else if (has_under)
                    @as(u8, 2)
                else
                    @as(u8, 1);
                if (_.tryClaimSlot(PROP_RUBY_POSITION, weight)) _.ruby_position = rp_code;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "aspect-ratio")) {
            const tr_ar = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tr_ar, "auto")) {
                if (_.tryClaimSlot(PROP_ASPECT_RATIO, weight)) _.aspect_ratio = 0.0;
            } else {
                let it_ar = std.mem.tokenizeAny(u8, tr_ar, " \t/");
                if (w_str := it_ar.next()) {
                    if (!std.ascii.eqlIgnoreCase(w_str, "auto")) {
                        const wv = std.fmt.parseFloat(f32, w_str) catch 0.0;
                        const hv = if (h_str := it_ar.next()) (std.fmt.parseFloat(f32, h_str) catch 0.0) else 1.0;
                        if (wv > 0.0 && hv > 0.0) {
                            if (_.tryClaimSlot(PROP_ASPECT_RATIO, weight)) _.aspect_ratio = wv / hv;
                        }
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "order")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_ORDER, weight)) _.order = 0;
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_ORDER, weight)) _.order = _.parent_order;
                return;
            }
            if (ord := std.fmt.parseInt(i32, tv, 10) catch null) {
                if (_.tryClaimSlot(PROP_ORDER, weight)) _.order = ord;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "scrollbar-width")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "auto") || std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_SCROLLBAR_WIDTH, weight)) _.scrollbar_width = 0;
            } else if (std.ascii.eqlIgnoreCase(tv, "thin")) {
                if (_.tryClaimSlot(PROP_SCROLLBAR_WIDTH, weight)) _.scrollbar_width = 1;
            } else if (std.ascii.eqlIgnoreCase(tv, "none")) {
                if (_.tryClaimSlot(PROP_SCROLLBAR_WIDTH, weight)) _.scrollbar_width = 2;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "scrollbar-gutter")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "auto") || std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_SCROLLBAR_GUTTER, weight)) {
                    _.scrollbar_gutter_stable = false;
                    _.scrollbar_gutter_both_edges = false;
                }
            } else if (std.ascii.eqlIgnoreCase(tv, "stable") || (tv.len >= 6 && (std.ascii.eqlIgnoreCase(tv[0..6], "stable") || std.ascii.eqlIgnoreCase(tv[tv.len - 6 .. tv.len], "stable")))) {
                const has_both = (tv.len >= 10 && (std.ascii.eqlIgnoreCase(tv[0..10], "both-edges") || std.ascii.eqlIgnoreCase(tv[tv.len - 10 .. tv.len], "both-edges")));
                if (_.tryClaimSlot(PROP_SCROLLBAR_GUTTER, weight)) {
                    _.scrollbar_gutter_stable = true;
                    _.scrollbar_gutter_both_edges = has_both;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "scrollbar-color")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "auto") || std.ascii.eqlIgnoreCase(tv, "initial")) {
                if (_.tryClaimSlot(PROP_SCROLLBAR_COLOR, weight)) _.scrollbar_color_non_auto = false;
            } else if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_SCROLLBAR_COLOR, weight)) _.scrollbar_color_non_auto = _.parent_scrollbar_color_non_auto;
            } else if (tv.len > 0) {
                if (_.tryClaimSlot(PROP_SCROLLBAR_COLOR, weight)) _.scrollbar_color_non_auto = true;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "flex-grow")) {
            const fg = std.fmt.parseFloat(f32, std.mem.trim(u8, val, " \t")) catch 0.0;
            if (_.tryClaimSlot(PROP_FLEX_GROW, weight)) _.flex_grow = fg;
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "flex-shrink")) {
            const fs = std.fmt.parseFloat(f32, std.mem.trim(u8, val, " \t")) catch 1.0;
            if (_.tryClaimSlot(PROP_FLEX_SHRINK, weight)) _.flex_shrink = fs;
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "flex-basis")) {
            const trimmed_fb = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trimmed_fb, "content")) {
                if (_.tryClaimSlot(PROP_FLEX_BASIS, weight)) {
                    _.flex_basis = LengthPercentageOrAuto{ is_auto: false, is_none: false, intrinsic: IntrinsicSizeKeyword.Content };
                }
            } else if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (_.tryClaimSlot(PROP_FLEX_BASIS, weight)) _.flex_basis = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "flex")) {
            let it = std.mem.tokenizeAny(u8, val, " \t\r\n");
            if (first_tok := it.next()) {
                if (std.ascii.eqlIgnoreCase(first_tok, "none")) {
                    if (_.tryClaimSlot(PROP_FLEX_GROW, weight)) _.flex_grow = 0.0;
                    if (_.tryClaimSlot(PROP_FLEX_SHRINK, weight)) _.flex_shrink = 0.0;
                    if (_.tryClaimSlot(PROP_FLEX_BASIS, weight)) _.flex_basis = LengthPercentageOrAuto.autoVal();
                    return;
                }
                const fg = std.fmt.parseFloat(f32, first_tok) catch -1.0;
                if (fg >= 0.0) {
                    let parsed_shrink: f32 = 1.0;
                    let parsed_basis = LengthPercentageOrAuto.zeroPx();
                    let valid = true;
                    if (second_tok := it.next()) {
                        const fs = std.fmt.parseFloat(f32, second_tok) catch -1.0;
                        if (fs >= 0.0) {
                            parsed_shrink = fs;
                            if (third_tok := it.next()) {
                                if (it.next() != null) {
                                    valid = false;
                                } else if (std.ascii.eqlIgnoreCase(third_tok, "content")) {
                                    parsed_basis = LengthPercentageOrAuto{ is_auto: false, is_none: false, intrinsic: IntrinsicSizeKeyword.Content };
                                } else if (lpa := LengthPercentageOrAuto.parse(third_tok)) {
                                    parsed_basis = lpa;
                                } else {
                                    valid = false;
                                }
                            }
                        } else if (it.next() != null) {
                            valid = false;
                        } else if (std.ascii.eqlIgnoreCase(second_tok, "content")) {
                            parsed_basis = LengthPercentageOrAuto{ is_auto: false, is_none: false, intrinsic: IntrinsicSizeKeyword.Content };
                        } else if (lpa := LengthPercentageOrAuto.parse(second_tok)) {
                            parsed_basis = lpa;
                        } else {
                            valid = false;
                        }
                    }
                    if (valid) {
                        if (_.tryClaimSlot(PROP_FLEX_GROW, weight)) _.flex_grow = fg;
                        if (_.tryClaimSlot(PROP_FLEX_SHRINK, weight)) _.flex_shrink = parsed_shrink;
                        if (_.tryClaimSlot(PROP_FLEX_BASIS, weight)) _.flex_basis = parsed_basis;
                    }
                }
            }
            return;
        }

        // Gap / Row-Gap / Column-Gap (including legacy grid-gap / grid-row-gap / grid-column-gap)
        if (std.ascii.eqlIgnoreCase(name, "gap") || std.ascii.eqlIgnoreCase(name, "grid-gap")) {
            const trimmed_gap = std.mem.trim(u8, val, " \t\r\n");
            // Paren-aware split into 1 or 2 top-level tokens so `calc(15% + 7px) calc(10px + 5%)` works.
            let t1_end: usize = trimmed_gap.len;
            let depth: i32 = 0;
            let gi: usize = 0;
            while (gi < trimmed_gap.len) : (gi += 1) {
                const ch = trimmed_gap[gi];
                if (ch == '(') {
                    depth += 1;
                } else if (ch == ')') {
                    if (depth > 0) depth -= 1;
                } else if (depth == 0 && (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n')) {
                    t1_end = gi;
                    break;
                }
            }
            const t1 = std.mem.trim(u8, trimmed_gap[0..t1_end], " \t\r\n");
            const t2 = if (t1_end < trimmed_gap.len)
                std.mem.trim(u8, trimmed_gap[t1_end..trimmed_gap.len], " \t\r\n")
            else
                "";
            if (t1.len > 0) {
                const eff_t2 = if (t2.len > 0) t2 else t1;
                const c1 = cascadeParseGapCalc(t1, _.font_size_px, root_font_px);
                const c2 = cascadeParseGapCalc(eff_t2, _.font_size_px, root_font_px);
                if (std.ascii.eqlIgnoreCase(t1, "normal")) {
                    if (_.tryClaimSlot(PROP_ROW_GAP, weight)) {
                        _.row_gap_is_normal = true;
                        _.row_gap_has_calc = false;
                        _.row_gap_pct = -1.0;
                        _.row_gap = 0.0;
                    }
                } else if (c1.has_calc) {
                    if (_.tryClaimSlot(PROP_ROW_GAP, weight)) {
                        _.row_gap_is_normal = false;
                        _.row_gap_pct = -1.0;
                        _.row_gap = 0.0;
                        _.row_gap_calc_px = c1.px;
                        _.row_gap_calc_pct = c1.pct;
                        _.row_gap_has_calc = true;
                    }
                } else if (l1 := CssLength.parse(t1)) {
                    const g1: f32 = @floatCast(l1.toPx(@as(f64, root_font_px), @as(f64, g_cascade_viewport_w), @as(f64, g_cascade_viewport_h)));
                    if (_.tryClaimSlot(PROP_ROW_GAP, weight)) {
                        _.row_gap_is_normal = false;
                        _.row_gap_has_calc = false;
                        if (l1.unit == CssUnit.Percent) {
                            _.row_gap_pct = @floatCast(l1.value);
                            _.row_gap = 0.0;
                        } else {
                            _.row_gap_pct = -1.0;
                            _.row_gap = g1;
                        }
                    }
                } else if (vp1 := parseViewportLength(t1)) {
                    if (_.tryClaimSlot(PROP_ROW_GAP, weight)) {
                        _.row_gap_is_normal = false;
                        _.row_gap_has_calc = false;
                        _.row_gap_pct = -1.0;
                        _.row_gap = @floatCast(resolveViewportUnitPx(vp1.value, vp1.kind, g_cascade_viewport_w, g_cascade_viewport_h, _.writing_mode.isVertical()));
                    }
                }
                if (std.ascii.eqlIgnoreCase(eff_t2, "normal")) {
                    if (_.tryClaimSlot(PROP_COLUMN_GAP, weight)) {
                        _.column_gap_is_normal = true;
                        _.column_gap_has_calc = false;
                        _.column_gap_pct = -1.0;
                        _.column_gap = 0.0;
                    }
                } else if (c2.has_calc) {
                    if (_.tryClaimSlot(PROP_COLUMN_GAP, weight)) {
                        _.column_gap_is_normal = false;
                        _.column_gap_pct = -1.0;
                        _.column_gap = 0.0;
                        _.column_gap_calc_px = c2.px;
                        _.column_gap_calc_pct = c2.pct;
                        _.column_gap_has_calc = true;
                    }
                } else if (l2 := CssLength.parse(eff_t2)) {
                    const g2: f32 = @floatCast(l2.toPx(@as(f64, root_font_px), @as(f64, g_cascade_viewport_w), @as(f64, g_cascade_viewport_h)));
                    if (_.tryClaimSlot(PROP_COLUMN_GAP, weight)) {
                        _.column_gap_is_normal = false;
                        _.column_gap_has_calc = false;
                        if (l2.unit == CssUnit.Percent) {
                            _.column_gap_pct = @floatCast(l2.value);
                            _.column_gap = 0.0;
                        } else {
                            _.column_gap_pct = -1.0;
                            _.column_gap = g2;
                        }
                    }
                } else if (vp2 := parseViewportLength(eff_t2)) {
                    if (_.tryClaimSlot(PROP_COLUMN_GAP, weight)) {
                        _.column_gap_is_normal = false;
                        _.column_gap_has_calc = false;
                        _.column_gap_pct = -1.0;
                        _.column_gap = @floatCast(resolveViewportUnitPx(vp2.value, vp2.kind, g_cascade_viewport_w, g_cascade_viewport_h, _.writing_mode.isVertical()));
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "row-gap") || std.ascii.eqlIgnoreCase(name, "grid-row-gap")) {
            const trimmed_rg = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trimmed_rg, "normal")) {
                if (_.tryClaimSlot(PROP_ROW_GAP, weight)) {
                    _.row_gap_is_normal = true;
                    _.row_gap_has_calc = false;
                    _.row_gap_pct = -1.0;
                    _.row_gap = 0.0;
                }
                return;
            }
            const rc = cascadeParseGapCalc(val, _.font_size_px, root_font_px);
            if (rc.has_calc) {
                if (_.tryClaimSlot(PROP_ROW_GAP, weight)) {
                    _.row_gap_is_normal = false;
                    _.row_gap_pct = -1.0;
                    _.row_gap = 0.0;
                    _.row_gap_calc_px = rc.px;
                    _.row_gap_calc_pct = rc.pct;
                    _.row_gap_has_calc = true;
                }
            } else if (l := CssLength.parse(val)) {
                if (_.tryClaimSlot(PROP_ROW_GAP, weight)) {
                    _.row_gap_is_normal = false;
                    _.row_gap_has_calc = false;
                    if (l.unit == CssUnit.Percent) {
                        _.row_gap_pct = @floatCast(l.value);
                        _.row_gap = 0.0;
                    } else {
                        _.row_gap_pct = -1.0;
                        const g: f32 = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, g_cascade_viewport_w), @as(f64, g_cascade_viewport_h)));
                        _.row_gap = g;
                    }
                }
            } else if (vp := parseViewportLength(val)) {
                if (_.tryClaimSlot(PROP_ROW_GAP, weight)) {
                    _.row_gap_is_normal = false;
                    _.row_gap_has_calc = false;
                    _.row_gap_pct = -1.0;
                    _.row_gap = @floatCast(resolveViewportUnitPx(vp.value, vp.kind, g_cascade_viewport_w, g_cascade_viewport_h, _.writing_mode.isVertical()));
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "column-gap") || std.ascii.eqlIgnoreCase(name, "grid-column-gap")) {
            const trimmed_cg = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trimmed_cg, "normal")) {
                if (_.tryClaimSlot(PROP_COLUMN_GAP, weight)) {
                    _.column_gap_is_normal = true;
                    _.column_gap_has_calc = false;
                    _.column_gap_pct = -1.0;
                    _.column_gap = 0.0;
                }
                return;
            }
            const cc = cascadeParseGapCalc(val, _.font_size_px, root_font_px);
            if (cc.has_calc) {
                if (_.tryClaimSlot(PROP_COLUMN_GAP, weight)) {
                    _.column_gap_is_normal = false;
                    _.column_gap_pct = -1.0;
                    _.column_gap = 0.0;
                    _.column_gap_calc_px = cc.px;
                    _.column_gap_calc_pct = cc.pct;
                    _.column_gap_has_calc = true;
                }
            } else if (l := CssLength.parse(val)) {
                if (_.tryClaimSlot(PROP_COLUMN_GAP, weight)) {
                    _.column_gap_is_normal = false;
                    _.column_gap_has_calc = false;
                    if (l.unit == CssUnit.Percent) {
                        _.column_gap_pct = @floatCast(l.value);
                        _.column_gap = 0.0;
                    } else {
                        _.column_gap_pct = -1.0;
                        const g: f32 = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, g_cascade_viewport_w), @as(f64, g_cascade_viewport_h)));
                        _.column_gap = g;
                    }
                }
            } else if (vp := parseViewportLength(val)) {
                if (_.tryClaimSlot(PROP_COLUMN_GAP, weight)) {
                    _.column_gap_is_normal = false;
                    _.column_gap_has_calc = false;
                    _.column_gap_pct = -1.0;
                    _.column_gap = @floatCast(resolveViewportUnitPx(vp.value, vp.kind, g_cascade_viewport_w, g_cascade_viewport_h, _.writing_mode.isVertical()));
                }
            }
            return;
        }

        // Grid template shorthand (`grid: 40px 40px / 40px 40px` or `grid-template: ...`)
        if (std.ascii.eqlIgnoreCase(name, "grid") || std.ascii.eqlIgnoreCase(name, "grid-template")) {
            const trimmed = std.mem.trim(u8, val, " \t\r\n");
            if (slash_idx := std.mem.indexOfScalar(u8, trimmed, '/')) {
                const rows_part = std.mem.trim(u8, trimmed[0..slash_idx], " \t\r\n");
                const cols_part = std.mem.trim(u8, trimmed[slash_idx + 1 ..], " \t\r\n");
                if (rows_part.len > 0 && _.tryClaimSlot(PROP_GRID_ROWS, weight)) {
                    _.setGridTemplateRows(rows_part);
                    let r_cnt: u32 = 0;
                    let rit = std.mem.tokenizeAny(u8, rows_part, " \t\r\n");
                    while (rtok := rit.next()) {
                        if (r_cnt < 16) {
                            if (std.mem.endsWith(u8, rtok, "fr")) {
                                _.grid_row_tracks[@as(usize, r_cnt)] = LengthPercentageOrAuto.autoVal();
                            } else if (lpa := LengthPercentageOrAuto.parse(rtok)) {
                                _.grid_row_tracks[@as(usize, r_cnt)] = lpa;
                            } else {
                                _.grid_row_tracks[@as(usize, r_cnt)] = LengthPercentageOrAuto.autoVal();
                            }
                        }
                        r_cnt += 1;
                    }
                    _.grid_row_track_count = @min(r_cnt, 16);
                }
                if (cols_part.len > 0 && _.tryClaimSlot(PROP_GRID_COLS, weight)) {
                    _.setGridTemplateColumns(cols_part);
                    let c_cnt: u32 = 0;
                    let cit = std.mem.tokenizeAny(u8, cols_part, " \t\r\n");
                    while (ctok := cit.next()) {
                        if (c_cnt < 16) {
                            if (std.mem.endsWith(u8, ctok, "fr")) {
                                _.grid_col_tracks[@as(usize, c_cnt)] = LengthPercentageOrAuto.autoVal();
                            } else if (lpa := LengthPercentageOrAuto.parse(ctok)) {
                                _.grid_col_tracks[@as(usize, c_cnt)] = lpa;
                            } else {
                                _.grid_col_tracks[@as(usize, c_cnt)] = LengthPercentageOrAuto.autoVal();
                            }
                        }
                        c_cnt += 1;
                    }
                    if (c_cnt > 0) {
                        _.grid_cols = c_cnt;
                        _.grid_col_track_count = @min(c_cnt, 16);
                    }
                }
            }
            return;
        }

        // Grid template areas (`grid-template-areas: "a b" "c d"`)
        if (std.ascii.eqlIgnoreCase(name, "grid-template-areas")) {
            if (_.tryClaimSlot(PROP_GRID_TEMPLATE_AREAS, weight)) {
                _.setGridTemplateAreas(val);
            }
            return;
        }

        // Grid auto columns (`grid-auto-columns: 10px` / `minmax(...)`)
        if (std.ascii.eqlIgnoreCase(name, "grid-auto-columns")) {
            if (_.tryClaimSlot(PROP_GRID_AUTO_COLS, weight)) {
                _.setGridAutoColumns(val);
            }
            return;
        }

        // Grid auto rows (`grid-auto-rows: 10px` / `minmax(...)`)
        if (std.ascii.eqlIgnoreCase(name, "grid-auto-rows")) {
            if (_.tryClaimSlot(PROP_GRID_AUTO_ROWS, weight)) {
                _.setGridAutoRows(val);
            }
            return;
        }

        // Grid auto flow (`row`, `column`, `row dense`, `column dense`, `dense`)
        if (std.ascii.eqlIgnoreCase(name, "grid-auto-flow")) {
            if (_.tryClaimSlot(PROP_GRID_AUTO_FLOW, weight)) {
                let has_col: bool = false;
                let has_dense: bool = false;
                let it = std.mem.tokenizeAny(u8, val, " \t\r\n");
                while (tok := it.next()) {
                    if (std.ascii.eqlIgnoreCase(tok, "column")) has_col = true;
                    if (std.ascii.eqlIgnoreCase(tok, "dense")) has_dense = true;
                }
                if (has_col) {
                    _.grid_auto_flow = if (has_dense) 3 else 1;
                } else {
                    _.grid_auto_flow = if (has_dense) 2 else 0;
                }
            }
            return;
        }

        // Grid template rows (e.g. `40px 40px` or `repeat(2, 40px)`)
        if (std.ascii.eqlIgnoreCase(name, "grid-template-rows")) {
            const trimmed = std.mem.trim(u8, val, " \t\r\n");
            if (isSubgridTrackListStart(trimmed) && !isValidSubgridTrackList(trimmed)) {
                return;
            }
            if (_.tryClaimSlot(PROP_GRID_ROWS, weight)) {
                _.setGridTemplateRows(trimmed);
                if (std.ascii.eqlIgnoreCase(trimmed, "none") || trimmed.len == 0) {
                    _.grid_row_track_count = 0;
                    return;
                }
                if (std.ascii.startsWithIgnoreCase(trimmed, "repeat(")) {
                    if (comma_idx := std.mem.indexOfScalar(u8, trimmed, ',')) {
                        const cnt_str = std.mem.trim(u8, trimmed[7..comma_idx], " \t");
                        const rows = std.fmt.parseInt(u32, cnt_str, 10) catch 0;
                        let track_val = LengthPercentageOrAuto.autoVal();
                        if (trimmed.len > comma_idx + 1 && trimmed[trimmed.len - 1] == ')') {
                            const inner = std.mem.trim(u8, trimmed[comma_idx + 1 .. trimmed.len - 1], " \t");
                            if (!std.mem.endsWith(u8, inner, "fr")) {
                                if (lpa := LengthPercentageOrAuto.parse(inner)) {
                                    track_val = lpa;
                                }
                            }
                        }
                        const clamped = @min(rows, 16);
                        let ri: u32 = 0;
                        while (ri < clamped) : (ri += 1) {
                            _.grid_row_tracks[@as(usize, ri)] = track_val;
                        }
                        _.grid_row_track_count = clamped;
                    }
                } else {
                    let r_cnt: u32 = 0;
                    let rit = std.mem.tokenizeAny(u8, trimmed, " \t\r\n");
                    while (rtok := rit.next()) {
                        if (r_cnt < 16) {
                            if (std.mem.endsWith(u8, rtok, "fr")) {
                                _.grid_row_tracks[@as(usize, r_cnt)] = LengthPercentageOrAuto.autoVal();
                            } else if (lpa := LengthPercentageOrAuto.parse(rtok)) {
                                _.grid_row_tracks[@as(usize, r_cnt)] = lpa;
                            } else {
                                _.grid_row_tracks[@as(usize, r_cnt)] = LengthPercentageOrAuto.autoVal();
                            }
                        }
                        r_cnt += 1;
                    }
                    _.grid_row_track_count = @min(r_cnt, 16);
                }
            }
            return;
        }

        // Grid template columns (e.g. `repeat(3, 1fr)` or `100px 200px`)
        if (std.ascii.eqlIgnoreCase(name, "grid-template-columns")) {
            const trimmed = std.mem.trim(u8, val, " \t\r\n");
            if (isSubgridTrackListStart(trimmed) && !isValidSubgridTrackList(trimmed)) {
                return;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "none") || trimmed.len == 0) {
                if (_.tryClaimSlot(PROP_GRID_COLS, weight)) {
                    _.setGridTemplateColumns("none");
                    _.grid_cols = 1;
                    _.grid_col_track_count = 0;
                }
                return;
            }
            if (std.ascii.startsWithIgnoreCase(trimmed, "repeat(")) {
                if (comma_idx := std.mem.indexOfScalar(u8, trimmed, ',')) {
                    const cnt_str = std.mem.trim(u8, trimmed[7..comma_idx], " \t");
                    const cols = std.fmt.parseInt(u32, cnt_str, 10) catch 1;
                    if (_.tryClaimSlot(PROP_GRID_COLS, weight)) {
                        _.setGridTemplateColumns(trimmed);
                        _.grid_cols = if (cols > 0) cols else 1;
                        let track_val = LengthPercentageOrAuto.autoVal();
                        if (trimmed.len > comma_idx + 1 && trimmed[trimmed.len - 1] == ')') {
                            const inner = std.mem.trim(u8, trimmed[comma_idx + 1 .. trimmed.len - 1], " \t");
                            if (!std.mem.endsWith(u8, inner, "fr")) {
                                if (lpa := LengthPercentageOrAuto.parse(inner)) {
                                    track_val = lpa;
                                }
                            }
                        }
                        const clamped = @min(_.grid_cols, 16);
                        let ci: u32 = 0;
                        while (ci < clamped) : (ci += 1) {
                            _.grid_col_tracks[@as(usize, ci)] = track_val;
                        }
                        _.grid_col_track_count = clamped;
                    }
                }
            } else {
                let cols: u32 = 0;
                let parsed_tracks: [16]LengthPercentageOrAuto = [LengthPercentageOrAuto.autoVal(); 16];
                let it = std.mem.tokenizeAny(u8, trimmed, " \t\r\n");
                while (ctok := it.next()) {
                    if (cols < 16) {
                        if (std.mem.endsWith(u8, ctok, "fr")) {
                            parsed_tracks[@as(usize, cols)] = LengthPercentageOrAuto.autoVal();
                        } else if (lpa := LengthPercentageOrAuto.parse(ctok)) {
                            parsed_tracks[@as(usize, cols)] = lpa;
                        } else {
                            parsed_tracks[@as(usize, cols)] = LengthPercentageOrAuto.autoVal();
                        }
                    }
                    cols += 1;
                }
                if (cols > 0 && _.tryClaimSlot(PROP_GRID_COLS, weight)) {
                    _.setGridTemplateColumns(trimmed);
                    _.grid_cols = cols;
                    const clamped = @min(cols, 16);
                    let ci: u32 = 0;
                    while (ci < clamped) : (ci += 1) {
                        _.grid_col_tracks[@as(usize, ci)] = parsed_tracks[@as(usize, ci)];
                    }
                    _.grid_col_track_count = clamped;
                }
            }
            return;
        }

        // Grid area shorthand (`grid-area: <area-name>` or `row-start / col-start / row-end / col-end`)
        if (std.ascii.eqlIgnoreCase(name, "grid-area")) {
            let parts: [4][]const u8 = [""; 4];
            let pcount: usize = 0;
            let pit = std.mem.splitScalar(u8, val, '/');
            while (seg := pit.next()) {
                if (pcount < 4) {
                    parts[pcount] = std.mem.trim(u8, seg, " \t\r\n");
                    pcount += 1;
                }
            }
            if (pcount == 1) {
                if (_.tryClaimSlot(PROP_GRID_AREA, weight)) {
                    _.setGridAreaRaw(parts[0]);
                }
            } else {
                if (_.tryClaimSlot(PROP_GRID_AREA, weight)) {
                    _.setGridAreaRaw("");
                }
            }
            if (pcount >= 1) {
                const rs = parts[0];
                const cs: []const u8 = if (pcount >= 2) parts[1] else (if (isPureCustomIdent(rs)) rs else "auto");
                const re: []const u8 = if (pcount >= 3) parts[2] else (if (isPureCustomIdent(rs)) rs else "auto");
                const ce: []const u8 = if (pcount >= 4) parts[3] else (if (isPureCustomIdent(cs)) cs else "auto");
                if (_.tryClaimSlot(PROP_GRID_ROW_START, weight)) {
                    ComputedStyle.setGridLineRaw(&_.grid_row_start_raw_buf, &_.grid_row_start_raw_len, rs);
                    _.grid_row_start = std.fmt.parseInt(i32, rs, 10) catch 0;
                }
                if (_.tryClaimSlot(PROP_GRID_COL_START, weight)) {
                    ComputedStyle.setGridLineRaw(&_.grid_col_start_raw_buf, &_.grid_col_start_raw_len, cs);
                    _.grid_col_start = std.fmt.parseInt(i32, cs, 10) catch 0;
                }
                if (_.tryClaimSlot(PROP_GRID_ROW_END, weight)) {
                    ComputedStyle.setGridLineRaw(&_.grid_row_end_raw_buf, &_.grid_row_end_raw_len, re);
                    _.grid_row_end = std.fmt.parseInt(i32, re, 10) catch 0;
                }
                if (_.tryClaimSlot(PROP_GRID_COL_END, weight)) {
                    ComputedStyle.setGridLineRaw(&_.grid_col_end_raw_buf, &_.grid_col_end_raw_len, ce);
                    _.grid_col_end = std.fmt.parseInt(i32, ce, 10) catch 0;
                }
            }
            return;
        }

        // Grid row placement (`grid-row`, `grid-row-start`, `grid-row-end`)
        if (std.ascii.eqlIgnoreCase(name, "grid-row") || std.ascii.eqlIgnoreCase(name, "grid-row-start") || std.ascii.eqlIgnoreCase(name, "grid-row-end")) {
            const trimmed = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(name, "grid-row")) {
                if (slash_idx := std.mem.indexOfScalar(u8, trimmed, '/')) {
                    const s1 = std.mem.trim(u8, trimmed[0..slash_idx], " \t");
                    const s2 = std.mem.trim(u8, trimmed[slash_idx + 1 ..], " \t");
                    if (_.tryClaimSlot(PROP_GRID_ROW_START, weight)) {
                        ComputedStyle.setGridLineRaw(&_.grid_row_start_raw_buf, &_.grid_row_start_raw_len, s1);
                        _.grid_row_start = std.fmt.parseInt(i32, s1, 10) catch 0;
                    }
                    if (_.tryClaimSlot(PROP_GRID_ROW_END, weight)) {
                        ComputedStyle.setGridLineRaw(&_.grid_row_end_raw_buf, &_.grid_row_end_raw_len, s2);
                        _.grid_row_end = std.fmt.parseInt(i32, s2, 10) catch 0;
                    }
                } else {
                    if (_.tryClaimSlot(PROP_GRID_ROW_START, weight)) {
                        ComputedStyle.setGridLineRaw(&_.grid_row_start_raw_buf, &_.grid_row_start_raw_len, trimmed);
                        _.grid_row_start = std.fmt.parseInt(i32, trimmed, 10) catch 0;
                        if (span_idx := std.mem.indexOf(u8, trimmed, "span")) {
                            let pos = span_idx + 4;
                            while (pos < trimmed.len && (trimmed[pos] == ' ' || trimmed[pos] == '\t')) : (pos += 1) {}
                            const num_start = pos;
                            while (pos < trimmed.len && std.ascii.isDigit(trimmed[pos])) : (pos += 1) {}
                            if (pos > num_start) {
                                const span_cnt = std.fmt.parseInt(u32, trimmed[num_start..pos], 10) catch 1;
                                if (_.tryClaimSlot(PROP_GRID_ROW_SPAN, weight)) {
                                    _.grid_row_span = if (span_cnt > 0) span_cnt else 1;
                                }
                            }
                        }
                    }
                    if (_.tryClaimSlot(PROP_GRID_ROW_END, weight)) {
                        const is_ident = isPureCustomIdent(trimmed);
                        ComputedStyle.setGridLineRaw(&_.grid_row_end_raw_buf, &_.grid_row_end_raw_len, if (is_ident) trimmed else "");
                        _.grid_row_end = 0;
                    }
                }
            } else if (std.ascii.eqlIgnoreCase(name, "grid-row-end")) {
                if (_.tryClaimSlot(PROP_GRID_ROW_END, weight)) {
                    ComputedStyle.setGridLineRaw(&_.grid_row_end_raw_buf, &_.grid_row_end_raw_len, trimmed);
                    _.grid_row_end = std.fmt.parseInt(i32, trimmed, 10) catch 0;
                }
            } else {
                if (_.tryClaimSlot(PROP_GRID_ROW_START, weight)) {
                    ComputedStyle.setGridLineRaw(&_.grid_row_start_raw_buf, &_.grid_row_start_raw_len, trimmed);
                    _.grid_row_start = std.fmt.parseInt(i32, trimmed, 10) catch 0;
                    if (span_idx := std.mem.indexOf(u8, trimmed, "span")) {
                        let pos = span_idx + 4;
                        while (pos < trimmed.len && (trimmed[pos] == ' ' || trimmed[pos] == '\t')) : (pos += 1) {}
                        const num_start = pos;
                        while (pos < trimmed.len && std.ascii.isDigit(trimmed[pos])) : (pos += 1) {}
                        if (pos > num_start) {
                            const span_cnt = std.fmt.parseInt(u32, trimmed[num_start..pos], 10) catch 1;
                            if (_.tryClaimSlot(PROP_GRID_ROW_SPAN, weight)) {
                                _.grid_row_span = if (span_cnt > 0) span_cnt else 1;
                            }
                        }
                    }
                }
            }
            return;
        }

        // Grid column placement (e.g. `grid-column: span 6` or `grid-column: 1 / -1` or `grid-column: C`)
        if (std.ascii.eqlIgnoreCase(name, "grid-column") || std.ascii.eqlIgnoreCase(name, "grid-column-start") || std.ascii.eqlIgnoreCase(name, "grid-column-end")) {
            const trimmed = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(name, "grid-column")) {
                if (slash_idx := std.mem.indexOfScalar(u8, trimmed, '/')) {
                    const s1 = std.mem.trim(u8, trimmed[0..slash_idx], " \t");
                    const s2 = std.mem.trim(u8, trimmed[slash_idx + 1 ..], " \t");
                    const n1 = std.fmt.parseInt(i32, s1, 10) catch 0;
                    const n2 = std.fmt.parseInt(i32, s2, 10) catch 0;
                    if (_.tryClaimSlot(PROP_GRID_COL_START, weight)) {
                        ComputedStyle.setGridLineRaw(&_.grid_col_start_raw_buf, &_.grid_col_start_raw_len, s1);
                        _.grid_col_start = n1;
                    }
                    if (_.tryClaimSlot(PROP_GRID_COL_END, weight)) {
                        ComputedStyle.setGridLineRaw(&_.grid_col_end_raw_buf, &_.grid_col_end_raw_len, s2);
                        _.grid_col_end = n2;
                    }
                    if (n2 > n1 && n1 > 0) {
                        if (_.tryClaimSlot(PROP_GRID_COL_SPAN, weight)) {
                            _.grid_col_span = @intCast(n2 - n1);
                        }
                    }
                } else {
                    if (_.tryClaimSlot(PROP_GRID_COL_START, weight)) {
                        ComputedStyle.setGridLineRaw(&_.grid_col_start_raw_buf, &_.grid_col_start_raw_len, trimmed);
                        _.grid_col_start = std.fmt.parseInt(i32, trimmed, 10) catch 0;
                        if (span_idx := std.mem.indexOf(u8, trimmed, "span")) {
                            let pos = span_idx + 4;
                            while (pos < trimmed.len && (trimmed[pos] == ' ' || trimmed[pos] == '\t')) : (pos += 1) {}
                            const num_start = pos;
                            while (pos < trimmed.len && std.ascii.isDigit(trimmed[pos])) : (pos += 1) {}
                            if (pos > num_start) {
                                const span_cnt = std.fmt.parseInt(u32, trimmed[num_start..pos], 10) catch 1;
                                if (_.tryClaimSlot(PROP_GRID_COL_SPAN, weight)) {
                                    _.grid_col_span = if (span_cnt > 0) span_cnt else 1;
                                }
                            }
                        }
                    }
                    if (_.tryClaimSlot(PROP_GRID_COL_END, weight)) {
                        const is_ident = isPureCustomIdent(trimmed);
                        ComputedStyle.setGridLineRaw(&_.grid_col_end_raw_buf, &_.grid_col_end_raw_len, if (is_ident) trimmed else "");
                        _.grid_col_end = 0;
                    }
                }
            } else if (std.ascii.eqlIgnoreCase(name, "grid-column-end")) {
                if (_.tryClaimSlot(PROP_GRID_COL_END, weight)) {
                    ComputedStyle.setGridLineRaw(&_.grid_col_end_raw_buf, &_.grid_col_end_raw_len, trimmed);
                    _.grid_col_end = std.fmt.parseInt(i32, trimmed, 10) catch 0;
                }
            } else {
                if (_.tryClaimSlot(PROP_GRID_COL_START, weight)) {
                    ComputedStyle.setGridLineRaw(&_.grid_col_start_raw_buf, &_.grid_col_start_raw_len, trimmed);
                    _.grid_col_start = std.fmt.parseInt(i32, trimmed, 10) catch 0;
                    if (span_idx := std.mem.indexOf(u8, trimmed, "span")) {
                        let pos = span_idx + 4;
                        while (pos < trimmed.len && (trimmed[pos] == ' ' || trimmed[pos] == '\t')) : (pos += 1) {}
                        const num_start = pos;
                        while (pos < trimmed.len && std.ascii.isDigit(trimmed[pos])) : (pos += 1) {}
                        if (pos > num_start) {
                            const span_cnt = std.fmt.parseInt(u32, trimmed[num_start..pos], 10) catch 1;
                            if (_.tryClaimSlot(PROP_GRID_COL_SPAN, weight)) {
                                _.grid_col_span = if (span_cnt > 0) span_cnt else 1;
                            }
                        }
                    }
                }
            }
            return;
        }

        // Typography & Visuals
        if (std.ascii.eqlIgnoreCase(name, "font-family")) {
            if (_.tryClaimSlot(PROP_FONT_FAMILY, weight)) {
                const copy_len = @min(val.len, _.font_family_buf.len);
                @memcpy(_.font_family_buf[0..copy_len], val[0..copy_len]);
                _.font_family_len = copy_len;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "font-weight")) {
            const trimmed = std.mem.trim(u8, val, " \t\r\n");
            if (isCssRevertKeyword(trimmed) || hasCssMathOrEnvFunc(trimmed)) {
                if (_.tryClaimSlot(PROP_FONT_WEIGHT, weight)) _.font_weight_needs_js = true;
                return;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "initial")) {
                if (_.tryClaimSlot(PROP_FONT_WEIGHT, weight)) {
                    _.font_weight_needs_js = false;
                    _.font_weight = 400.0;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "inherit") || std.ascii.eqlIgnoreCase(trimmed, "unset")) {
                if (_.tryClaimSlot(PROP_FONT_WEIGHT, weight)) {
                    _.font_weight_needs_js = false;
                    _.font_weight = _.parent_font_weight;
                }
                return;
            }
            let fw: f32 = 400.0;
            let valid_fw = true;
            if (std.ascii.eqlIgnoreCase(trimmed, "bold")) {
                fw = 700.0;
            } else if (std.ascii.eqlIgnoreCase(trimmed, "normal")) {
                fw = 400.0;
            } else if (std.ascii.eqlIgnoreCase(trimmed, "lighter")) {
                fw = cssFonts4Weight(_.parent_font_weight, false);
            } else if (std.ascii.eqlIgnoreCase(trimmed, "bolder")) {
                fw = cssFonts4Weight(_.parent_font_weight, true);
            } else {
                if (p_val := std.fmt.parseFloat(f32, trimmed) catch null) {
                    if (p_val >= 1.0 && p_val <= 1000.0) {
                        fw = p_val;
                    } else {
                        valid_fw = false;
                    }
                } else {
                    valid_fw = false;
                }
            }
            if (valid_fw && _.tryClaimSlot(PROP_FONT_WEIGHT, weight)) {
                _.font_weight_needs_js = false;
                _.font_weight = fw;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "font")) {
            if (hasCssMathOrEnvFunc(val)) {
                if (_.tryClaimSlot(PROP_FONT_SIZE, weight)) _.font_size_needs_js = true;
                if (_.tryClaimSlot(PROP_FONT_WEIGHT, weight)) _.font_weight_needs_js = true;
                return;
            }
            let it = std.mem.tokenizeAny(u8, val, " \t\r\n");
            let found_size = false;
            let expect_lh = false;
            let fam_pos: usize = 0;
            while (tok := it.next()) {
                if (!found_size) {
                    if (slash_idx := std.mem.indexOfScalar(u8, tok, '/')) {
                        const sz_str = tok[0..slash_idx];
                        const lh_str = tok[slash_idx + 1 ..];
                        if (l := CssLength.parse(sz_str)) {
                            let fs: f32 = 16.0;
                            if (l.unit == CssUnit.Percent) {
                                const ratio: f32 = @floatCast(l.value / 100.0);
                                fs = _.font_size_px * ratio;
                            } else if (l.unit == CssUnit.Em) {
                                const mult: f32 = @floatCast(l.value);
                                fs = _.font_size_px * mult;
                            } else {
                                fs = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, g_cascade_viewport_w), @as(f64, g_cascade_viewport_h)));
                            }
                            if (_.tryClaimSlot(PROP_FONT_SIZE, weight)) _.font_size_px = fs;
                            found_size = true;
                        }
                        if (lh_str.len == 0) {
                            expect_lh = true;
                        } else if (std.ascii.eqlIgnoreCase(std.mem.trim(u8, lh_str, " \t\r\n"), "normal")) {
                            if (_.tryClaimSlot(PROP_LINE_HEIGHT, weight)) {
                                _.has_line_height = false;
                                _.line_height_is_number = false;
                                _.line_height_number = 0.0;
                                _.line_height_px = 0.0;
                            }
                        } else if (lh_l := CssLength.parse(lh_str)) {
                            let lh_px: f32 = 0.0;
                            let is_num = false;
                            let num_v: f32 = 0.0;
                            if (lh_l.unit == CssUnit.Unitless) {
                                is_num = true;
                                num_v = @floatCast(lh_l.value);
                                lh_px = _.font_size_px * num_v;
                            } else if (lh_l.unit == CssUnit.Em) {
                                const mult: f32 = @floatCast(lh_l.value);
                                lh_px = _.font_size_px * mult;
                            } else if (lh_l.unit == CssUnit.Percent) {
                                const ratio: f32 = @floatCast(lh_l.value / 100.0);
                                lh_px = _.font_size_px * ratio;
                            } else {
                                lh_px = @floatCast(lh_l.toPx(@as(f64, root_font_px), @as(f64, g_cascade_viewport_w), @as(f64, g_cascade_viewport_h)));
                            }
                            if (_.tryClaimSlot(PROP_LINE_HEIGHT, weight)) {
                                _.has_line_height = true;
                                _.line_height_is_number = is_num;
                                _.line_height_number = num_v;
                                _.line_height_px = lh_px;
                            }
                        }
                    } else if (std.ascii.endsWithIgnoreCase(tok, "deg") || std.ascii.endsWithIgnoreCase(tok, "rad") || std.ascii.endsWithIgnoreCase(tok, "grad") || std.ascii.endsWithIgnoreCase(tok, "turn")) {
                        if (!isValidObliqueAngleToken(tok)) return;
                        continue;
                    } else if (l := CssLength.parse(tok)) {
                        if (l.unit == CssUnit.Unitless) {
                            if (l.value >= 1.0 && l.value <= 1000.0) {
                                if (_.tryClaimSlot(PROP_FONT_WEIGHT, weight)) {
                                    _.font_weight = @floatCast(l.value);
                                    _.font_weight_needs_js = false;
                                }
                            } else {
                                return;
                            }
                        } else {
                            let fs: f32 = 16.0;
                            if (l.unit == CssUnit.Percent) {
                                const ratio: f32 = @floatCast(l.value / 100.0);
                                fs = _.font_size_px * ratio;
                            } else if (l.unit == CssUnit.Em) {
                                const mult: f32 = @floatCast(l.value);
                                fs = _.font_size_px * mult;
                            } else {
                                fs = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, g_cascade_viewport_w), @as(f64, g_cascade_viewport_h)));
                            }
                            if (_.tryClaimSlot(PROP_FONT_SIZE, weight)) _.font_size_px = fs;
                            if (_.tryClaimSlot(PROP_LINE_HEIGHT, weight)) {
                                _.has_line_height = false;
                                _.line_height_is_number = false;
                                _.line_height_number = 0.0;
                                _.line_height_px = 0.0;
                            }
                            found_size = true;
                        }
                    } else if (std.ascii.eqlIgnoreCase(tok, "bold")) {
                        if (_.tryClaimSlot(PROP_FONT_WEIGHT, weight)) {
                            _.font_weight = 700.0;
                            _.font_weight_needs_js = false;
                        }
                    } else if (std.ascii.eqlIgnoreCase(tok, "bolder") || std.ascii.eqlIgnoreCase(tok, "lighter")) {
                        if (_.tryClaimSlot(PROP_FONT_WEIGHT, weight)) _.font_weight_needs_js = true;
                    }
                } else if (fam_pos == 0 && (expect_lh || std.mem.eql(u8, tok, "/") || std.mem.startsWith(u8, tok, "/"))) {
                    if (std.mem.eql(u8, tok, "/")) {
                        expect_lh = true;
                        continue;
                    }
                    expect_lh = false;
                    const lh_str = if (std.mem.startsWith(u8, tok, "/")) tok[1..] else tok;
                    if (std.ascii.eqlIgnoreCase(std.mem.trim(u8, lh_str, " \t\r\n"), "normal")) {
                        if (_.tryClaimSlot(PROP_LINE_HEIGHT, weight)) {
                            _.has_line_height = false;
                            _.line_height_is_number = false;
                            _.line_height_number = 0.0;
                            _.line_height_px = 0.0;
                        }
                    } else if (lh_l := CssLength.parse(lh_str)) {
                        let lh_px: f32 = 0.0;
                        let is_num = false;
                        let num_v: f32 = 0.0;
                        if (lh_l.unit == CssUnit.Unitless) {
                            is_num = true;
                            num_v = @floatCast(lh_l.value);
                            lh_px = _.font_size_px * num_v;
                        } else if (lh_l.unit == CssUnit.Em) {
                            const mult: f32 = @floatCast(lh_l.value);
                            lh_px = _.font_size_px * mult;
                        } else if (lh_l.unit == CssUnit.Percent) {
                            const ratio: f32 = @floatCast(lh_l.value / 100.0);
                            lh_px = _.font_size_px * ratio;
                        } else {
                            lh_px = @floatCast(lh_l.toPx(@as(f64, root_font_px), 1280.0, 800.0));
                        }
                        if (_.tryClaimSlot(PROP_LINE_HEIGHT, weight)) {
                            _.has_line_height = true;
                            _.line_height_is_number = is_num;
                            _.line_height_number = num_v;
                            _.line_height_px = lh_px;
                        }
                    }
                } else {
                    if (fam_pos == 0) {
                        if (idx := std.mem.indexOf(u8, val, tok)) {
                            const fam = std.mem.trim(u8, val[idx..], " \t\r\n");
                            if (_.tryClaimSlot(PROP_FONT_FAMILY, weight)) {
                                const copy_len = @min(fam.len, _.font_family_buf.len);
                                @memcpy(_.font_family_buf[0..copy_len], fam[0..copy_len]);
                                _.font_family_len = copy_len;
                            }
                            fam_pos = 1;
                        }
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "font-size")) {
            const trimmed_fs = std.mem.trim(u8, val, " \t\r\n");
            if (isCssRevertKeyword(trimmed_fs) || hasCssMathOrEnvFunc(trimmed_fs)) {
                if (_.tryClaimSlot(PROP_FONT_SIZE, weight)) _.font_size_needs_js = true;
                return;
            }
            if (std.ascii.eqlIgnoreCase(trimmed_fs, "initial")) {
                if (_.tryClaimSlot(PROP_FONT_SIZE, weight)) {
                    _.font_size_needs_js = false;
                    _.font_size_px = 16.0;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(trimmed_fs, "inherit") || std.ascii.eqlIgnoreCase(trimmed_fs, "unset")) {
                if (_.tryClaimSlot(PROP_FONT_SIZE, weight)) {
                    _.font_size_needs_js = false;
                    _.font_size_px = _.parent_font_size_px;
                }
                return;
            }
            if (kw_px := parseFontSizeKeywordPx(trimmed_fs, _.parent_font_size_px)) {
                if (_.tryClaimSlot(PROP_FONT_SIZE, weight)) {
                    _.font_size_needs_js = false;
                    _.font_size_px = kw_px;
                }
                return;
            }
            if (l := CssLength.parse(trimmed_fs)) {
                if (l.value < 0.0) return;
                if (l.unit == CssUnit.Unitless && l.value != 0.0) return;
                let fs: f32 = 16.0;
                if (l.unit == CssUnit.Percent) {
                    const ratio: f32 = @floatCast(l.value / 100.0);
                    fs = _.parent_font_size_px * ratio;
                } else if (l.unit == CssUnit.Em) {
                    const mult: f32 = @floatCast(l.value);
                    fs = _.parent_font_size_px * mult;
                } else {
                    fs = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, g_cascade_viewport_w), @as(f64, g_cascade_viewport_h)));
                }
                if (_.tryClaimSlot(PROP_FONT_SIZE, weight)) {
                    _.font_size_needs_js = false;
                    _.font_size_px = @max(@as(f32, 0.0), fs);
                }
            } else if (vp_fs := parseViewportLength(trimmed_fs)) {
                const fs: f32 = @floatCast(resolveViewportUnitPx(vp_fs.value, vp_fs.kind, g_cascade_viewport_w, g_cascade_viewport_h, _.writing_mode.isVertical()));
                if (_.tryClaimSlot(PROP_FONT_SIZE, weight)) {
                    _.font_size_needs_js = false;
                    _.font_size_px = @max(@as(f32, 0.0), fs);
                }
            } else if (trimmed_fs.len > 3 && std.ascii.endsWithIgnoreCase(trimmed_fs, "rlh") && !std.ascii.isAlphabetic(trimmed_fs[trimmed_fs.len - 4])) {
                const num_s = std.mem.trim(u8, trimmed_fs[0 .. trimmed_fs.len - 3], " \t\r\n");
                if (rlh_v := std.fmt.parseFloat(f32, num_s) catch null) {
                    if (rlh_v >= 0.0 && _.tryClaimSlot(PROP_FONT_SIZE, weight)) {
                        _.font_size_needs_js = false;
                        _.font_size_px = rlh_v * g_cascade_root_lh_px;
                    }
                }
            } else if (trimmed_fs.len > 2 && std.ascii.endsWithIgnoreCase(trimmed_fs, "lh") && !std.ascii.isAlphabetic(trimmed_fs[trimmed_fs.len - 3])) {
                const num_s = std.mem.trim(u8, trimmed_fs[0 .. trimmed_fs.len - 2], " \t\r\n");
                if (lh_v := std.fmt.parseFloat(f32, num_s) catch null) {
                    if (lh_v >= 0.0 && _.tryClaimSlot(PROP_FONT_SIZE, weight)) {
                        _.font_size_needs_js = false;
                        _.font_size_px = lh_v * _.parent_line_height_px;
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "line-height")) {
            const trimmed_lh = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trimmed_lh, "normal")) {
                if (_.tryClaimSlot(PROP_LINE_HEIGHT, weight)) {
                    _.has_line_height = false;
                    _.line_height_is_number = false;
                    _.line_height_number = 0.0;
                    _.line_height_px = 0.0;
                }
            } else if (trimmed_lh.len > 3 && std.ascii.endsWithIgnoreCase(trimmed_lh, "rlh") && !std.ascii.isAlphabetic(trimmed_lh[trimmed_lh.len - 4])) {
                const num_s = std.mem.trim(u8, trimmed_lh[0 .. trimmed_lh.len - 3], " \t\r\n");
                if (rlh_v := std.fmt.parseFloat(f32, num_s) catch null) {
                    if (rlh_v >= 0.0 && _.tryClaimSlot(PROP_LINE_HEIGHT, weight)) {
                        _.has_line_height = true;
                        _.line_height_is_number = false;
                        _.line_height_number = 0.0;
                        _.line_height_px = rlh_v * g_cascade_root_lh_px;
                    }
                }
            } else if (trimmed_lh.len > 2 && std.ascii.endsWithIgnoreCase(trimmed_lh, "lh") && !std.ascii.isAlphabetic(trimmed_lh[trimmed_lh.len - 3])) {
                const num_s = std.mem.trim(u8, trimmed_lh[0 .. trimmed_lh.len - 2], " \t\r\n");
                if (lh_v := std.fmt.parseFloat(f32, num_s) catch null) {
                    if (lh_v >= 0.0 && _.tryClaimSlot(PROP_LINE_HEIGHT, weight)) {
                        _.has_line_height = true;
                        _.line_height_is_number = false;
                        _.line_height_number = 0.0;
                        _.line_height_px = lh_v * _.parent_line_height_px;
                    }
                }
            } else if (l := CssLength.parse(trimmed_lh)) {
                let lh_px: f32 = 0.0;
                let is_num = false;
                let num_v: f32 = 0.0;
                if (l.unit == CssUnit.Unitless) {
                    is_num = true;
                    num_v = @floatCast(l.value);
                    lh_px = _.font_size_px * num_v;
                } else if (l.unit == CssUnit.Em) {
                    const mult: f32 = @floatCast(l.value);
                    lh_px = _.font_size_px * mult;
                } else if (l.unit == CssUnit.Percent) {
                    const ratio: f32 = @floatCast(l.value / 100.0);
                    lh_px = _.font_size_px * ratio;
                } else {
                    lh_px = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, g_cascade_viewport_w), @as(f64, g_cascade_viewport_h)));
                }
                if (_.tryClaimSlot(PROP_LINE_HEIGHT, weight)) {
                    _.has_line_height = true;
                    _.line_height_is_number = is_num;
                    _.line_height_number = num_v;
                    _.line_height_px = lh_px;
                }
            } else if (lpa := LengthPercentageOrAuto.parse(trimmed_lh)) {
                if (_.tryClaimSlot(PROP_LINE_HEIGHT, weight)) {
                    _.has_line_height = true;
                    _.line_height_is_number = false;
                    _.line_height_number = 0.0;
                    _.line_height_px = lpa.resolvePxWithWritingMode(_.font_size_px, _.font_size_px, root_font_px, g_cascade_viewport_w, g_cascade_viewport_h, _.writing_mode.isVertical());
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "vertical-align")) {
            const trimmed_va = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trimmed_va, "baseline")) {
                if (_.tryClaimSlot(PROP_VERTICAL_ALIGN, weight)) {
                    _.vertical_align_kind = VerticalAlignKind.Baseline;
                    _.vertical_align_length = LengthPercentageOrAuto.zeroPx();
                }
            } else if (std.ascii.eqlIgnoreCase(trimmed_va, "top")) {
                if (_.tryClaimSlot(PROP_VERTICAL_ALIGN, weight)) {
                    _.vertical_align_kind = VerticalAlignKind.Top;
                }
            } else if (std.ascii.eqlIgnoreCase(trimmed_va, "bottom")) {
                if (_.tryClaimSlot(PROP_VERTICAL_ALIGN, weight)) {
                    _.vertical_align_kind = VerticalAlignKind.Bottom;
                }
            } else if (std.ascii.eqlIgnoreCase(trimmed_va, "middle")) {
                if (_.tryClaimSlot(PROP_VERTICAL_ALIGN, weight)) {
                    _.vertical_align_kind = VerticalAlignKind.Middle;
                }
            } else if (std.ascii.eqlIgnoreCase(trimmed_va, "text-top")) {
                if (_.tryClaimSlot(PROP_VERTICAL_ALIGN, weight)) {
                    _.vertical_align_kind = VerticalAlignKind.TextTop;
                }
            } else if (std.ascii.eqlIgnoreCase(trimmed_va, "text-bottom")) {
                if (_.tryClaimSlot(PROP_VERTICAL_ALIGN, weight)) {
                    _.vertical_align_kind = VerticalAlignKind.TextBottom;
                }
            } else if (std.ascii.eqlIgnoreCase(trimmed_va, "super")) {
                if (_.tryClaimSlot(PROP_VERTICAL_ALIGN, weight)) {
                    _.vertical_align_kind = VerticalAlignKind.Super;
                }
            } else if (std.ascii.eqlIgnoreCase(trimmed_va, "sub")) {
                if (_.tryClaimSlot(PROP_VERTICAL_ALIGN, weight)) {
                    _.vertical_align_kind = VerticalAlignKind.Sub;
                }
            } else if (lpa := LengthPercentageOrAuto.parse(trimmed_va)) {
                if (_.tryClaimSlot(PROP_VERTICAL_ALIGN, weight)) {
                    if (lpa.length.unit == CssUnit.Percent) {
                        _.vertical_align_kind = VerticalAlignKind.Percent;
                    } else {
                        _.vertical_align_kind = VerticalAlignKind.Length;
                    }
                    _.vertical_align_length = lpa;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "white-space")) {
            if (ws := WhiteSpace.parse(val)) {
                if (_.tryClaimSlot(PROP_WHITE_SPACE, weight)) {
                    _.white_space = ws;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "tab-size")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "initial")) {
                if (_.tryClaimSlot(PROP_TAB_SIZE, weight)) {
                    _.tab_size = 8.0;
                    _.tab_size_is_length = false;
                    _.has_own_tab_size_lpa = false;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_TAB_SIZE, weight)) {
                    // Inherited by default; inheritFrom already copied parent's resolved value.
                    _.has_own_tab_size_lpa = false;
                }
                return;
            }
            if (num := std.fmt.parseFloat(f32, tv) catch null) {
                if (std.math.isFinite(num) && num >= 0.0) {
                    if (_.tryClaimSlot(PROP_TAB_SIZE, weight)) {
                        _.tab_size = num;
                        _.tab_size_is_length = false;
                        _.has_own_tab_size_lpa = false;
                    }
                }
                return;
            }
            if (lpa := LengthPercentageOrAuto.parse(tv)) {
                if (!lpa.is_auto && !lpa.is_none && lpa.length.unit != CssUnit.Percent) {
                    const px = lpa.resolvePx(0.0, _.font_size_px, root_font_px, 0.0, 0.0);
                    if (std.math.isFinite(px) && px >= 0.0) {
                        if (_.tryClaimSlot(PROP_TAB_SIZE, weight)) {
                            _.tab_size = px;
                            _.tab_size_is_length = true;
                            _.has_own_tab_size_lpa = true;
                            _.own_tab_size_lpa = lpa;
                        }
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "direction")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
                if (_.tryClaimSlot(PROP_DIRECTION, weight)) _.direction_needs_js = true;
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial")) {
                if (_.tryClaimSlot(PROP_DIRECTION, weight)) {
                    _.direction_needs_js = false;
                    _.direction = Direction.Ltr;
                    _.is_dir_auto = false;
                    _.has_explicit_direction = true;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_DIRECTION, weight)) {
                    _.direction_needs_js = false;
                    _.direction = _.parent_direction;
                    _.is_dir_auto = false;
                }
                return;
            }
            if (dir_v := Direction.parse(tv)) {
                if (_.tryClaimSlot(PROP_DIRECTION, weight)) {
                    _.direction_needs_js = false;
                    _.direction = dir_v;
                    _.is_dir_auto = false;
                    _.has_explicit_direction = true;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "text-align")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
                if (_.tryClaimSlot(PROP_TEXT_ALIGN, weight)) _.text_align_needs_js = true;
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial")) {
                if (_.tryClaimSlot(PROP_TEXT_ALIGN, weight)) {
                    _.text_align_needs_js = false;
                    _.text_align = CssTextAlign.Start;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_TEXT_ALIGN, weight)) {
                    _.text_align_needs_js = false;
                    _.text_align = _.parent_text_align;
                }
                return;
            }
            if (ta_v := CssTextAlign.parse(tv)) {
                if (_.tryClaimSlot(PROP_TEXT_ALIGN, weight)) {
                    _.text_align_needs_js = false;
                    _.text_align = ta_v;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "overflow-wrap") || std.ascii.eqlIgnoreCase(name, "word-wrap")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
                if (_.tryClaimSlot(PROP_OVERFLOW_WRAP, weight)) _.overflow_wrap_needs_js = true;
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial")) {
                if (_.tryClaimSlot(PROP_OVERFLOW_WRAP, weight)) {
                    _.overflow_wrap_needs_js = false;
                    _.overflow_wrap = OverflowWrapMode.Normal;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_OVERFLOW_WRAP, weight)) {
                    _.overflow_wrap_needs_js = false;
                    _.overflow_wrap = _.parent_overflow_wrap;
                }
                return;
            }
            if (ow := OverflowWrapMode.parse(tv)) {
                if (_.tryClaimSlot(PROP_OVERFLOW_WRAP, weight)) {
                    _.overflow_wrap_needs_js = false;
                    _.overflow_wrap = ow;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "line-break")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "auto")) {
                if (_.tryClaimSlot(PROP_LINE_BREAK, weight)) {
                    _.line_break = 0;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_LINE_BREAK, weight)) {
                    _.line_break = _.parent_line_break;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "loose")) {
                if (_.tryClaimSlot(PROP_LINE_BREAK, weight)) _.line_break = 1;
            } else if (std.ascii.eqlIgnoreCase(tv, "normal")) {
                if (_.tryClaimSlot(PROP_LINE_BREAK, weight)) _.line_break = 2;
            } else if (std.ascii.eqlIgnoreCase(tv, "strict")) {
                if (_.tryClaimSlot(PROP_LINE_BREAK, weight)) _.line_break = 3;
            } else if (std.ascii.eqlIgnoreCase(tv, "anywhere")) {
                if (_.tryClaimSlot(PROP_LINE_BREAK, weight)) _.line_break = 4;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "text-transform")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
                if (_.tryClaimSlot(PROP_TEXT_TRANSFORM, weight)) _.text_transform_needs_js = true;
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "initial")) {
                if (_.tryClaimSlot(PROP_TEXT_TRANSFORM, weight)) {
                    _.text_transform_needs_js = false;
                    _.text_transform_case = 0;
                    _.text_transform_full_width = false;
                    _.text_transform_full_size_kana = false;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_TEXT_TRANSFORM, weight)) {
                    _.text_transform_needs_js = false;
                    _.text_transform_case = _.parent_text_transform_case;
                    _.text_transform_full_width = _.parent_text_transform_full_width;
                    _.text_transform_full_size_kana = _.parent_text_transform_full_size_kana;
                }
                return;
            }
            let tt_c: u8 = 0;
            let tt_fw = false;
            let tt_fsk = false;
            if (parseTextTransform(tv, &tt_c, &tt_fw, &tt_fsk)) {
                if (_.tryClaimSlot(PROP_TEXT_TRANSFORM, weight)) {
                    _.text_transform_needs_js = false;
                    _.text_transform_case = tt_c;
                    _.text_transform_full_width = tt_fw;
                    _.text_transform_full_size_kana = tt_fsk;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "unicode-bidi")) {
            if (ub := UnicodeBidi.parse(val)) {
                if (_.tryClaimSlot(PROP_UNICODE_BIDI, weight)) {
                    _.unicode_bidi = ub;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "-webkit-box-orient") || std.ascii.eqlIgnoreCase(name, "box-orient")) {
            if (bo := BoxOrient.parse(val)) {
                if (_.tryClaimSlot(PROP_BOX_ORIENT, weight)) {
                    _.box_orient = bo;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "-webkit-line-clamp") || std.ascii.eqlIgnoreCase(name, "line-clamp")) {
            const trimmed_lc = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trimmed_lc, "none")) {
                if (_.tryClaimSlot(PROP_LINE_CLAMP, weight)) {
                    _.webkit_line_clamp = 0;
                }
            } else if (n := std.fmt.parseInt(u32, trimmed_lc, 10) catch null) {
                if (n > 0 && _.tryClaimSlot(PROP_LINE_CLAMP, weight)) {
                    _.webkit_line_clamp = n;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "color-scheme")) {
            if (cs := ColorScheme.parse(val)) {
                if (_.tryClaimSlot(PROP_COLOR_SCHEME, weight)) _.color_scheme = cs;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "break-before") || std.ascii.eqlIgnoreCase(name, "page-break-before")) {
            if (bv := BreakValue.parse(val)) {
                if (_.tryClaimSlot(PROP_BREAK_BEFORE, weight)) _.break_before = bv;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "break-after") || std.ascii.eqlIgnoreCase(name, "page-break-after")) {
            if (bv := BreakValue.parse(val)) {
                if (_.tryClaimSlot(PROP_BREAK_AFTER, weight)) _.break_after = bv;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "break-inside") || std.ascii.eqlIgnoreCase(name, "page-break-inside")) {
            if (bi := BreakInsideValue.parse(val)) {
                if (_.tryClaimSlot(PROP_BREAK_INSIDE, weight)) _.break_inside = bi;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "color")) {
            const trimmed_cv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trimmed_cv, "initial")) {
                if (_.tryClaimSlot(PROP_COLOR, weight)) {
                    _.has_color_light_dark = true;
                    _.color_light = CssColor.rgb(0, 0, 0);
                    _.color_dark = CssColor.rgb(255, 255, 255);
                    _.color = if (_.color_scheme.isDarkUsed()) _.color_dark else _.color_light;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(trimmed_cv, "inherit") ||
                std.ascii.eqlIgnoreCase(trimmed_cv, "unset") ||
                std.ascii.eqlIgnoreCase(trimmed_cv, "revert") ||
                std.ascii.eqlIgnoreCase(trimmed_cv, "revert-layer"))
            {
                if (_.tryClaimSlot(PROP_COLOR, weight)) {
                    _.has_color_light_dark = false;
                    _.color = _.inherited_color;
                }
                return;
            }
            if (ld := parseSystemOrLightDarkPair(val)) {
                if (_.tryClaimSlot(PROP_COLOR, weight)) {
                    _.has_color_light_dark = true;
                    _.color_light = ld.light;
                    _.color_dark = ld.dark;
                    _.color = if (_.color_scheme.isDarkUsed()) ld.dark else ld.light;
                }
            } else if (c := CssColor.parse(val)) {
                if (_.tryClaimSlot(PROP_COLOR, weight)) {
                    _.has_color_light_dark = false;
                    _.color = c;
                }
            } else if (ComputedStyle.hasVarCallIgnoreCase(prop.value)) {
                if (_.tryClaimSlot(PROP_COLOR, weight)) {
                    _.has_color_light_dark = false;
                    _.color = _.inherited_color;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "-webkit-text-fill-color") || std.ascii.eqlIgnoreCase(name, "text-fill-color")) {
            const tfv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tfv, "currentcolor")) {
                if (_.tryClaimSlot(PROP_TEXT_FILL_COLOR, weight)) {
                    _.has_text_fill_color = false;
                }
            } else if (c := parseGradColor(tfv)) {
                if (_.tryClaimSlot(PROP_TEXT_FILL_COLOR, weight)) {
                    _.text_fill_color = c;
                    _.has_text_fill_color = true;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "text-decoration") || std.ascii.eqlIgnoreCase(name, "text-decoration-line")) {
            const is_shorthand = std.ascii.eqlIgnoreCase(name, "text-decoration");
            let ul = false;
            let lt = false;
            let ol = false;
            let parsed_color: CssColor? = null;
            let parsed_thickness: f32 = 0.0;
            let dit = std.mem.tokenizeAny(u8, val, " \t\r\n");
            while (dtok := dit.next()) {
                if (std.ascii.eqlIgnoreCase(dtok, "underline")) {
                    ul = true;
                } else if (std.ascii.eqlIgnoreCase(dtok, "line-through")) {
                    lt = true;
                } else if (std.ascii.eqlIgnoreCase(dtok, "overline")) {
                    ol = true;
                } else if (std.ascii.eqlIgnoreCase(dtok, "none")) {
                    ul = false;
                    lt = false;
                    ol = false;
                } else if (is_shorthand) {
                    if (std.ascii.eqlIgnoreCase(dtok, "solid") || std.ascii.eqlIgnoreCase(dtok, "double") ||
                        std.ascii.eqlIgnoreCase(dtok, "dotted") || std.ascii.eqlIgnoreCase(dtok, "dashed") ||
                        std.ascii.eqlIgnoreCase(dtok, "wavy") || std.ascii.eqlIgnoreCase(dtok, "auto")) {
                        // decoration style keyword
                    } else if (px_v := parseGradPxToken(dtok)) {
                        if (px_v > 0.0) parsed_thickness = px_v;
                    } else if (c := CssColor.parse(dtok)) {
                        parsed_color = c;
                    }
                }
            }
            if (_.tryClaimSlot(PROP_TEXT_DECORATION, weight)) {
                _.text_decoration_underline = ul;
                _.text_decoration_line_through = lt;
                _.text_decoration_overline = ol;
            }
            if (is_shorthand) {
                if (pc := parsed_color) {
                    if (_.tryClaimSlot(PROP_TEXT_DECORATION_COLOR, weight)) {
                        _.text_decoration_color = pc;
                        _.has_text_decoration_color = true;
                    }
                }
                if (parsed_thickness > 0.0) {
                    if (_.tryClaimSlot(PROP_TEXT_DECORATION_THICKNESS, weight)) {
                        _.text_decoration_thickness = parsed_thickness;
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "text-decoration-color")) {
            if (c := CssColor.parse(std.mem.trim(u8, val, " \t\r\n"))) {
                if (_.tryClaimSlot(PROP_TEXT_DECORATION_COLOR, weight)) {
                    _.text_decoration_color = c;
                    _.has_text_decoration_color = true;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "text-decoration-thickness")) {
            if (px_v := parseGradPxToken(std.mem.trim(u8, val, " \t\r\n"))) {
                if (px_v > 0.0 && _.tryClaimSlot(PROP_TEXT_DECORATION_THICKNESS, weight)) {
                    _.text_decoration_thickness = px_v;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "text-underline-offset")) {
            if (px_v := parseGradPxToken(std.mem.trim(u8, val, " \t\r\n"))) {
                if (_.tryClaimSlot(PROP_TEXT_UNDERLINE_OFFSET, weight)) {
                    _.text_underline_offset = px_v;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "pointer-events")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (_.tryClaimSlot(PROP_POINTER_EVENTS, weight)) {
                _.pointer_events_none = std.ascii.eqlIgnoreCase(tv, "none");
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "isolation")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (_.tryClaimSlot(PROP_ISOLATION, weight)) {
                _.isolation_isolate = std.ascii.eqlIgnoreCase(tv, "isolate");
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "background-clip") || std.ascii.eqlIgnoreCase(name, "-webkit-background-clip")) {
            if (_.tryClaimSlot(PROP_BG_CLIP, weight)) {
                _.bg_clip_count = 0;
                let last_clip = BackgroundClip.BorderBox;
                let any_parsed = false;
                let cit = std.mem.splitScalar(u8, val, ',');
                while (seg := cit.next()) {
                    const t = std.mem.trim(u8, seg, " \t\r\n");
                    if (bc := BackgroundClip.parse(t)) {
                        last_clip = bc;
                        any_parsed = true;
                    }
                    if (_.bg_clip_count < 4) {
                        _.bg_clip_is_text[_.bg_clip_count] = std.ascii.eqlIgnoreCase(t, "text");
                        _.bg_clip_count += 1;
                    }
                }
                if (any_parsed) {
                    _.background_clip = last_clip;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "object-fit")) {
            if (ofit := ObjectFit.parse(val)) {
                if (_.tryClaimSlot(PROP_OBJECT_FIT, weight)) {
                    _.object_fit = ofit;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "object-position")) {
            if (_.tryClaimSlot(PROP_OBJECT_POS, weight)) {
                _.object_pos = ObjectPos.parse(val, 0.5);
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "object-view-box")) {
            if (ovb := ObjectViewBox.parse(val)) {
                if (_.tryClaimSlot(PROP_OBJECT_VIEW_BOX, weight)) {
                    _.object_view_box = ovb;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "background-position")) {
            const tv_bp = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv_bp, "inherit")) {
                if (_.tryClaimSlot(PROP_BG_POS, weight)) {
                    _.bg_pos = _.parent_bg_pos;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv_bp, "initial") ||
                std.ascii.eqlIgnoreCase(tv_bp, "unset") ||
                std.ascii.eqlIgnoreCase(tv_bp, "revert") ||
                std.ascii.eqlIgnoreCase(tv_bp, "revert-layer"))
            {
                if (_.tryClaimSlot(PROP_BG_POS, weight)) {
                    _.bg_pos = ObjectPos { x_pct: 0.0, x_px: 0.0, y_pct: 0.0, y_px: 0.0 };
                }
                return;
            }
            if (_.tryClaimSlot(PROP_BG_POS, weight)) {
                _.bg_pos = ObjectPos.parseWithFont(val, 0.0, _.font_size_px);
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "background-attachment")) {
            const ta = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(ta, "inherit")) {
                if (_.tryClaimSlot(PROP_BG_ATTACHMENT, weight)) {
                    _.bg_attachment_fixed = _.parent_bg_attachment_fixed;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(ta, "initial") ||
                std.ascii.eqlIgnoreCase(ta, "unset") ||
                std.ascii.eqlIgnoreCase(ta, "revert") ||
                std.ascii.eqlIgnoreCase(ta, "revert-layer"))
            {
                if (_.tryClaimSlot(PROP_BG_ATTACHMENT, weight)) {
                    _.bg_attachment_fixed = false;
                }
                return;
            }
            if (_.tryClaimSlot(PROP_BG_ATTACHMENT, weight)) {
                let ait = std.mem.tokenizeAny(u8, ta, " \t\r\n,");
                if (a0 := ait.next()) {
                    if (std.ascii.eqlIgnoreCase(a0, "fixed")) {
                        _.bg_attachment_fixed = true;
                    } else if (std.ascii.eqlIgnoreCase(a0, "scroll") || std.ascii.eqlIgnoreCase(a0, "local")) {
                        _.bg_attachment_fixed = false;
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "background-repeat")) {
            if (_.tryClaimSlot(PROP_BG_REPEAT, weight)) {
                const tr = std.mem.trim(u8, val, " \t\r\n");
                if (std.ascii.eqlIgnoreCase(tr, "inherit")) {
                    _.bg_repeat_x = _.parent_bg_repeat_x;
                    _.bg_repeat_y = _.parent_bg_repeat_y;
                } else if (std.ascii.eqlIgnoreCase(tr, "initial") ||
                    std.ascii.eqlIgnoreCase(tr, "unset") ||
                    std.ascii.eqlIgnoreCase(tr, "revert") ||
                    std.ascii.eqlIgnoreCase(tr, "revert-layer"))
                {
                    _.bg_repeat_x = BgRepeatMode.Repeat;
                    _.bg_repeat_y = BgRepeatMode.Repeat;
                } else if (std.ascii.eqlIgnoreCase(tr, "repeat-x")) {
                    _.bg_repeat_x = BgRepeatMode.Repeat;
                    _.bg_repeat_y = BgRepeatMode.NoRepeat;
                } else if (std.ascii.eqlIgnoreCase(tr, "repeat-y")) {
                    _.bg_repeat_x = BgRepeatMode.NoRepeat;
                    _.bg_repeat_y = BgRepeatMode.Repeat;
                } else {
                    let rit = std.mem.tokenizeAny(u8, tr, " \t\r\n");
                    if (r0 := rit.next()) {
                        if (m0 := BgRepeatMode.parseSingle(r0)) {
                            _.bg_repeat_x = m0;
                            if (r1 := rit.next()) {
                                _.bg_repeat_y = BgRepeatMode.parseSingle(r1) ?? m0;
                            } else {
                                _.bg_repeat_y = m0;
                            }
                        }
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "background-size")) {
            if (_.tryClaimSlot(PROP_BG_SIZE, weight)) {
                const trim_bs = std.mem.trim(u8, val, " \t\r\n");
                if (std.ascii.eqlIgnoreCase(trim_bs, "contain")) {
                    _.bg_size_kw = BgSizeKeyword.Contain;
                    _.bg_size_w_kind = 0;
                    _.bg_size_h_kind = 0;
                } else if (std.ascii.eqlIgnoreCase(trim_bs, "cover")) {
                    _.bg_size_kw = BgSizeKeyword.Cover;
                    _.bg_size_w_kind = 0;
                    _.bg_size_h_kind = 0;
                } else {
                    _.bg_size_kw = BgSizeKeyword.Auto;
                    _.bg_size_w_kind = 0;
                    _.bg_size_w_val = 0.0;
                    _.bg_size_h_kind = 0;
                    _.bg_size_h_val = 0.0;
                    let sit = std.mem.tokenizeAny(u8, val, " \t\r\n");
                    if (s0 := sit.next()) {
                        if (std.ascii.eqlIgnoreCase(s0, "auto")) {
                            _.bg_size_w_kind = 0;
                        } else if (s0.len > 0 && s0[s0.len - 1] == '%') {
                            if (p0 := std.fmt.parseFloat(f32, s0[0 .. s0.len - 1]) catch null) {
                                if (p0 >= 0.0) {
                                    _.bg_size_w_kind = 2;
                                    _.bg_size_w_val = p0;
                                }
                            }
                        } else if (v0 := parseGradPxToken(s0)) {
                            if (v0 >= 0.0) {
                                _.bg_size_w_kind = 1;
                                _.bg_size_w_val = v0;
                                if (v0 > 0.0) {
                                    _.bg_gradient.tile_w = v0;
                                    _.bg_gradient.tile_h = v0;
                                }
                            }
                        }
                    }
                    if (s1 := sit.next()) {
                        if (std.ascii.eqlIgnoreCase(s1, "auto")) {
                            _.bg_size_h_kind = 0;
                        } else if (s1.len > 0 && s1[s1.len - 1] == '%') {
                            if (p1 := std.fmt.parseFloat(f32, s1[0 .. s1.len - 1]) catch null) {
                                if (p1 >= 0.0) {
                                    _.bg_size_h_kind = 2;
                                    _.bg_size_h_val = p1;
                                }
                            }
                        } else if (v1 := parseGradPxToken(s1)) {
                            if (v1 >= 0.0) {
                                _.bg_size_h_kind = 1;
                                _.bg_size_h_val = v1;
                                if (v1 > 0.0) {
                                    _.bg_gradient.tile_h = v1;
                                }
                            }
                        }
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "background-image")) {
            const trimmed_bg = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trimmed_bg, "none")) {
                if (_.tryClaimSlot(PROP_BG_IMAGE, weight)) {
                    _.bg_image_url_len = 0;
                    _.conic_gradient = ConicGradient{};
                    _.bg_gradient = BgGradient{};
                    _.bg_gradient_layer_idx = 0;
                }
            } else {
                // Split top-level comma-separated background-image layers
                let layer_idx: usize = 0;
                let seg_start: usize = 0;
                let pdepth: usize = 0;
                let idx: usize = 0;
                let found_grad = false;
                let found_conic = false;
                let found_url = false;
                let parsed_bg = BgGradient{};
                let parsed_bg_layer: usize = 0;
                let parsed_cg = ConicGradient{};
                let parsed_url: []const u8 = "";

                while (idx <= trimmed_bg.len) : (idx += 1) {
                    const is_end = (idx == trimmed_bg.len);
                    const c: u8 = if (is_end) 0 else trimmed_bg[idx];
                    if (!is_end && c == '(') {
                        pdepth += 1;
                    } else if (!is_end && c == ')') {
                        if (pdepth > 0) pdepth -= 1;
                    } else if (is_end || (c == ',' && pdepth == 0)) {
                        const layer = std.mem.trim(u8, trimmed_bg[seg_start..idx], " \t\r\n");
                        if (layer.len > 0 && !std.ascii.eqlIgnoreCase(layer, "none")) {
                            if (!found_conic) {
                                if (cg := ConicGradient.parse(layer)) {
                                    parsed_cg = cg;
                                    found_conic = true;
                                }
                            }
                            if (!found_grad) {
                                if (bg := BgGradient.parse(layer)) {
                                    parsed_bg = bg;
                                    parsed_bg_layer = layer_idx;
                                    found_grad = true;
                                }
                            }
                            if (!found_url) {
                                if (u_pos := std.mem.indexOf(u8, layer, "url(")) {
                                    if (end_p := std.mem.indexOfScalarPos(u8, layer, u_pos + 4, ')')) {
                                        const raw_u = std.mem.trim(u8, layer[u_pos + 4 .. end_p], " \t\r\n\"'");
                                        if (raw_u.len > 0) {
                                            parsed_url = raw_u;
                                            found_url = true;
                                        }
                                    }
                                }
                            }
                        }
                        layer_idx += 1;
                        seg_start = idx + 1;
                    }
                }
                if (found_conic || found_grad || found_url) {
                    if (_.tryClaimSlot(PROP_BG_IMAGE, weight)) {
                        if (found_conic) {
                            _.conic_gradient = parsed_cg;
                            _.bg_gradient = BgGradient{};
                            _.bg_image_url_len = 0;
                        } else if (found_grad) {
                            // Preserve previously set background-size if gradient itself didn't specify one
                            if (parsed_bg.tile_w <= 0.0 && _.bg_gradient.tile_w > 0.0) {
                                parsed_bg.tile_w = _.bg_gradient.tile_w;
                                parsed_bg.tile_h = _.bg_gradient.tile_h;
                            }
                            _.bg_gradient = parsed_bg;
                            _.bg_gradient_layer_idx = parsed_bg_layer;
                            _.conic_gradient = ConicGradient{};
                            _.bg_image_url_len = 0;
                        } else if (found_url) {
                            const clen = @min(parsed_url.len, _.bg_image_url_buf.len);
                            @memcpy(_.bg_image_url_buf[0..clen], parsed_url[0..clen]);
                            _.bg_image_url_len = clen;
                            _.conic_gradient = ConicGradient{};
                            _.bg_gradient = BgGradient{};
                        }
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "contain")) {
            if (_.tryClaimSlot(PROP_CONTAIN, weight)) {
                let cs = false;
                let cl = false;
                let cp = false;
                let csz = false;
                let cisz = false;
                let cit = std.mem.tokenizeAny(u8, val, " \t\r\n");
                while (ctok := cit.next()) {
                    if (std.ascii.eqlIgnoreCase(ctok, "style")) {
                        cs = true;
                    } else if (std.ascii.eqlIgnoreCase(ctok, "layout")) {
                        cl = true;
                    } else if (std.ascii.eqlIgnoreCase(ctok, "paint")) {
                        cp = true;
                    } else if (std.ascii.eqlIgnoreCase(ctok, "size")) {
                        csz = true;
                    } else if (std.ascii.eqlIgnoreCase(ctok, "inline-size")) {
                        cisz = true;
                    } else if (std.ascii.eqlIgnoreCase(ctok, "content")) {
                        cl = true;
                        cp = true;
                        cs = true;
                    } else if (std.ascii.eqlIgnoreCase(ctok, "strict")) {
                        csz = true;
                        cl = true;
                        cp = true;
                        cs = true;
                    }
                }
                _.contain_style = cs;
                _.contain_layout = cl;
                _.contain_paint = cp;
                _.contain_size = csz;
                _.contain_inline_size = cisz;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "content-visibility")) {
            const tr_cv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tr_cv, "hidden")) {
                if (_.tryClaimSlot(PROP_CONTAIN, weight)) {
                    _.contain_size = true;
                    _.contain_layout = true;
                    _.contain_paint = true;
                    _.contain_style = true;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "container-type")) {
            const cvt = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(cvt, "inherit")) {
                if (_.tryClaimSlot(PROP_CONTAINER_TYPE, weight)) {
                    _.container_type = _.parent_container_type;
                }
            } else if (std.ascii.eqlIgnoreCase(cvt, "initial") ||
                std.ascii.eqlIgnoreCase(cvt, "unset") ||
                std.ascii.eqlIgnoreCase(cvt, "revert"))
            {
                if (_.tryClaimSlot(PROP_CONTAINER_TYPE, weight)) {
                    _.container_type = ContainerType.Normal;
                }
            } else if (ct := ContainerType.parse(cvt)) {
                if (_.tryClaimSlot(PROP_CONTAINER_TYPE, weight)) {
                    _.container_type = ct;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "container-name")) {
            const cn = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(cn, "inherit")) {
                if (_.tryClaimSlot(PROP_CONTAINER_NAME, weight)) {
                    const clen = @min(_.parent_container_name_len, _.container_name_buf.len);
                    if (clen > 0) {
                        @memcpy(_.container_name_buf[0..clen], _.parent_container_name_buf[0..clen]);
                    }
                    _.container_name_len = clen;
                }
            } else if (cn.len == 0 ||
                std.ascii.eqlIgnoreCase(cn, "none") ||
                std.ascii.eqlIgnoreCase(cn, "initial") ||
                std.ascii.eqlIgnoreCase(cn, "unset") ||
                std.ascii.eqlIgnoreCase(cn, "revert"))
            {
                if (_.tryClaimSlot(PROP_CONTAINER_NAME, weight)) {
                    _.container_name_len = 0;
                }
            } else {
                if (_.tryClaimSlot(PROP_CONTAINER_NAME, weight)) {
                    const clen = @min(cn.len, _.container_name_buf.len);
                    @memcpy(_.container_name_buf[0..clen], cn[0..clen]);
                    _.container_name_len = clen;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "container")) {
            const cv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(cv, "inherit")) {
                if (_.tryClaimSlot(PROP_CONTAINER_NAME, weight)) {
                    const clen = @min(_.parent_container_name_len, _.container_name_buf.len);
                    if (clen > 0) {
                        @memcpy(_.container_name_buf[0..clen], _.parent_container_name_buf[0..clen]);
                    }
                    _.container_name_len = clen;
                }
                if (_.tryClaimSlot(PROP_CONTAINER_TYPE, weight)) {
                    _.container_type = _.parent_container_type;
                }
                return;
            }
            if (slash := std.mem.indexOfScalar(u8, cv, '/')) {
                const name_part = std.mem.trim(u8, cv[0..slash], " \t\r\n");
                const type_part = std.mem.trim(u8, cv[slash + 1 ..], " \t\r\n");
                if (_.tryClaimSlot(PROP_CONTAINER_NAME, weight)) {
                    if (name_part.len == 0 ||
                        std.ascii.eqlIgnoreCase(name_part, "none") ||
                        std.ascii.eqlIgnoreCase(name_part, "initial") ||
                        std.ascii.eqlIgnoreCase(name_part, "unset") ||
                        std.ascii.eqlIgnoreCase(name_part, "revert"))
                    {
                        _.container_name_len = 0;
                    } else {
                        const clen = @min(name_part.len, _.container_name_buf.len);
                        @memcpy(_.container_name_buf[0..clen], name_part[0..clen]);
                        _.container_name_len = clen;
                    }
                }
                if (std.ascii.eqlIgnoreCase(type_part, "initial") ||
                    std.ascii.eqlIgnoreCase(type_part, "unset") ||
                    std.ascii.eqlIgnoreCase(type_part, "revert"))
                {
                    if (_.tryClaimSlot(PROP_CONTAINER_TYPE, weight)) {
                        _.container_type = ContainerType.Normal;
                    }
                } else if (ct := ContainerType.parse(type_part)) {
                    if (_.tryClaimSlot(PROP_CONTAINER_TYPE, weight)) {
                        _.container_type = ct;
                    }
                }
            } else {
                if (_.tryClaimSlot(PROP_CONTAINER_NAME, weight)) {
                    if (cv.len == 0 ||
                        std.ascii.eqlIgnoreCase(cv, "none") ||
                        std.ascii.eqlIgnoreCase(cv, "initial") ||
                        std.ascii.eqlIgnoreCase(cv, "unset") ||
                        std.ascii.eqlIgnoreCase(cv, "revert"))
                    {
                        _.container_name_len = 0;
                    } else {
                        const clen = @min(cv.len, _.container_name_buf.len);
                        @memcpy(_.container_name_buf[0..clen], cv[0..clen]);
                        _.container_name_len = clen;
                    }
                }
                if (_.tryClaimSlot(PROP_CONTAINER_TYPE, weight)) {
                    _.container_type = ContainerType.Normal;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "fill")) {
            const fv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(fv, "none")) {
                if (_.tryClaimSlot(PROP_BG_COLOR, weight)) {
                    _.background_color = CssColor.rgba(0, 0, 0, 0);
                    _.has_fill_current_color = false;
                    _.has_fill_none = true;
                }
            } else if (std.ascii.eqlIgnoreCase(fv, "currentcolor")) {
                if (_.tryClaimSlot(PROP_BG_COLOR, weight)) {
                    _.background_color = _.color;
                    _.has_fill_current_color = true;
                    _.has_fill_none = false;
                }
            } else if (c_opt := CssColor.parse(fv)) {
                if (_.tryClaimSlot(PROP_BG_COLOR, weight)) {
                    _.background_color = c_opt;
                    _.has_fill_current_color = false;
                    _.has_fill_none = false;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "cx")) {
            if (_.tryClaimSlot(PROP_SVG_CX, weight)) {
                _.svg_cx = std.mem.trim(u8, val, " \t\r\n");
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "cy")) {
            if (_.tryClaimSlot(PROP_SVG_CY, weight)) {
                _.svg_cy = std.mem.trim(u8, val, " \t\r\n");
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "r")) {
            if (_.tryClaimSlot(PROP_SVG_R, weight)) {
                _.svg_r = std.mem.trim(u8, val, " \t\r\n");
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "rx")) {
            if (_.tryClaimSlot(PROP_SVG_RX, weight)) {
                _.svg_rx = std.mem.trim(u8, val, " \t\r\n");
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "ry")) {
            if (_.tryClaimSlot(PROP_SVG_RY, weight)) {
                _.svg_ry = std.mem.trim(u8, val, " \t\r\n");
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "x")) {
            if (_.tryClaimSlot(PROP_SVG_X, weight)) {
                _.svg_x = std.mem.trim(u8, val, " \t\r\n");
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "y")) {
            if (_.tryClaimSlot(PROP_SVG_Y, weight)) {
                _.svg_y = std.mem.trim(u8, val, " \t\r\n");
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "stroke-width")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (_.tryClaimSlot(PROP_SVG_STROKE_WIDTH, weight)) {
                if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                    _.svg_stroke_width = "";
                } else if (!std.ascii.eqlIgnoreCase(tv, "inherit")) {
                    _.svg_stroke_width = tv;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "content")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "normal") || std.ascii.eqlIgnoreCase(tv, "none") || std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_CONTENT, weight)) {
                    _.content_url = "";
                }
                return;
            }
            if (tv.len >= 5 && std.ascii.startsWithIgnoreCase(tv, "url(")) {
                if (end_p := std.mem.lastIndexOfScalar(u8, tv, ')')) {
                    if (end_p >= 4) {
                        const raw_u = std.mem.trim(u8, tv[4..end_p], " \t\r\n\"'");
                        if (_.tryClaimSlot(PROP_CONTENT, weight)) {
                            _.content_url = raw_u;
                        }
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "background-color") || std.ascii.eqlIgnoreCase(name, "background")) {
            const trimmed_bg = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(name, "background")) {
                if (isCssWideKeyword(trimmed_bg)) {
                    if (std.ascii.eqlIgnoreCase(trimmed_bg, "inherit")) {
                        if (_.tryClaimSlot(PROP_BG_COLOR, weight)) {
                            _.has_bg_light_dark = false;
                            _.background_color = _.parent_bg_color;
                        }
                        if (_.tryClaimSlot(PROP_BG_IMAGE, weight)) {
                            if (_.parent_bg_image_url_len > 0) {
                                const iclen = @min(_.parent_bg_image_url_len, _.bg_image_url_buf.len);
                                @memcpy(_.bg_image_url_buf[0..iclen], _.parent_bg_image_url_buf[0..iclen]);
                                _.bg_image_url_len = iclen;
                            } else {
                                _.bg_image_url_len = 0;
                            }
                            _.conic_gradient = ConicGradient{};
                            _.bg_gradient = BgGradient{};
                            _.bg_gradient_layer_idx = 0;
                        }
                        if (_.tryClaimSlot(PROP_BG_REPEAT, weight)) {
                            _.bg_repeat_x = _.parent_bg_repeat_x;
                            _.bg_repeat_y = _.parent_bg_repeat_y;
                        }
                        if (_.tryClaimSlot(PROP_BG_POS, weight)) {
                            _.bg_pos = _.parent_bg_pos;
                        }
                        if (_.tryClaimSlot(PROP_BG_ATTACHMENT, weight)) {
                            _.bg_attachment_fixed = _.parent_bg_attachment_fixed;
                        }
                        if (_.tryClaimSlot(PROP_BG_SIZE, weight)) {
                            _.bg_size_kw = _.parent_bg_size_kw;
                            _.bg_size_w_kind = _.parent_bg_size_w_kind;
                            _.bg_size_w_val = _.parent_bg_size_w_val;
                            _.bg_size_h_kind = _.parent_bg_size_h_kind;
                            _.bg_size_h_val = _.parent_bg_size_h_val;
                        }
                        if (_.tryClaimSlot(PROP_BG_CLIP, weight)) {
                            _.background_clip = _.parent_bg_clip;
                        }
                    } else {
                        if (_.tryClaimSlot(PROP_BG_COLOR, weight)) {
                            _.has_bg_light_dark = false;
                            _.background_color = CssColor.rgba(0, 0, 0, 0);
                        }
                        if (_.tryClaimSlot(PROP_BG_IMAGE, weight)) {
                            _.bg_image_url_len = 0;
                            _.conic_gradient = ConicGradient{};
                            _.bg_gradient = BgGradient{};
                            _.bg_gradient_layer_idx = 0;
                        }
                        if (_.tryClaimSlot(PROP_BG_REPEAT, weight)) {
                            _.bg_repeat_x = BgRepeatMode.Repeat;
                            _.bg_repeat_y = BgRepeatMode.Repeat;
                        }
                        if (_.tryClaimSlot(PROP_BG_POS, weight)) {
                            _.bg_pos = ObjectPos { x_pct: 0.0, x_px: 0.0, y_pct: 0.0, y_px: 0.0 };
                        }
                        if (_.tryClaimSlot(PROP_BG_ATTACHMENT, weight)) {
                            _.bg_attachment_fixed = false;
                        }
                        if (_.tryClaimSlot(PROP_BG_SIZE, weight)) {
                            _.bg_size_kw = BgSizeKeyword.Auto;
                            _.bg_size_w_kind = 0;
                            _.bg_size_w_val = 0.0;
                            _.bg_size_h_kind = 0;
                            _.bg_size_h_val = 0.0;
                        }
                        if (_.tryClaimSlot(PROP_BG_CLIP, weight)) {
                            _.background_clip = BackgroundClip.BorderBox;
                        }
                    }
                    return;
                }
                // Detect top-level `/ <bg-size>` in `background` shorthand (e.g. `center / 0 0`)
                let has_zero_bg_size = false;
                let slash_pos: usize? = null;
                let p_depth: usize = 0;
                let in_sq = false;
                let in_dq = false;
                let si: usize = 0;
                while (si < trimmed_bg.len) : (si += 1) {
                    const ch = trimmed_bg[si];
                    if (in_sq) {
                        if (ch == '\\' && si + 1 < trimmed_bg.len) { si += 1; continue; }
                        if (ch == '\'') in_sq = false;
                        continue;
                    }
                    if (in_dq) {
                        if (ch == '\\' && si + 1 < trimmed_bg.len) { si += 1; continue; }
                        if (ch == '"') in_dq = false;
                        continue;
                    }
                    if (ch == '\'') { in_sq = true; continue; }
                    if (ch == '"') { in_dq = true; continue; }
                    if (ch == '(') { p_depth += 1; continue; }
                    if (ch == ')') { if (p_depth > 0) p_depth -= 1; continue; }
                    if (ch == '/' && p_depth == 0) {
                        slash_pos = si;
                        break;
                    }
                }
                if (sp := slash_pos) {
                    const after_slash = std.mem.trim(u8, trimmed_bg[sp + 1 ..], " \t\r\n");
                    let sit = std.mem.tokenizeAny(u8, after_slash, " \t\r\n,");
                    if (s0 := sit.next()) {
                        if (s0.len > 0 && s0[s0.len - 1] == '%') {
                            if (p0 := std.fmt.parseFloat(f32, s0[0 .. s0.len - 1]) catch null) {
                                if (p0 == 0.0) has_zero_bg_size = true;
                            }
                        } else if (v0 := parseGradPxToken(s0)) {
                            if (v0 == 0.0) has_zero_bg_size = true;
                        }
                    }
                    if (s1 := sit.next()) {
                        if (s1.len > 0 && s1[s1.len - 1] == '%') {
                            if (p1 := std.fmt.parseFloat(f32, s1[0 .. s1.len - 1]) catch null) {
                                if (p1 == 0.0) has_zero_bg_size = true;
                            }
                        } else if (v1 := parseGradPxToken(s1)) {
                            if (v1 == 0.0) has_zero_bg_size = true;
                        }
                    }
                }

                // Scan top-level shorthand tokens for url(...), repeat, attachment, clip, and position.
                let found_url: []const u8 = "";
                let has_repeat = false;
                let parsed_rep_x = BgRepeatMode.Repeat;
                let parsed_rep_y = BgRepeatMode.Repeat;
                let rep_tok_count: u8 = 0;
                let has_attach = false;
                let parsed_attach_fixed = false;
                let has_clip = false;
                let parsed_clip = BackgroundClip.BorderBox;
                let has_pos = false;
                let pos_buf: [128]u8 = [0; 128];
                let pos_len: usize = 0;

                const scan_slice = if (sp := slash_pos) trimmed_bg[0..sp] else trimmed_bg;
                let tok_pos: usize = 0;
                while (tok := nextCssValueToken(scan_slice, &tok_pos)) {
                    if (tok.len == 0) continue;
                    if (found_url.len == 0 && tok.len >= 5 && std.ascii.startsWithIgnoreCase(tok, "url(") && tok[tok.len - 1] == ')') {
                        const inner_u = std.mem.trim(u8, tok[4 .. tok.len - 1], " \t\r\n\"'");
                        if (inner_u.len > 0) {
                            found_url = inner_u;
                        }
                        continue;
                    }
                    if (std.ascii.eqlIgnoreCase(tok, "repeat-x")) {
                        parsed_rep_x = BgRepeatMode.Repeat;
                        parsed_rep_y = BgRepeatMode.NoRepeat;
                        has_repeat = true;
                        rep_tok_count = 2;
                        continue;
                    }
                    if (std.ascii.eqlIgnoreCase(tok, "repeat-y")) {
                        parsed_rep_x = BgRepeatMode.NoRepeat;
                        parsed_rep_y = BgRepeatMode.Repeat;
                        has_repeat = true;
                        rep_tok_count = 2;
                        continue;
                    }
                    if (rm := BgRepeatMode.parseSingle(tok)) {
                        if (rep_tok_count == 0) {
                            parsed_rep_x = rm;
                            parsed_rep_y = rm;
                            rep_tok_count = 1;
                        } else if (rep_tok_count == 1) {
                            parsed_rep_y = rm;
                            rep_tok_count = 2;
                        }
                        has_repeat = true;
                        continue;
                    }
                    if (std.ascii.eqlIgnoreCase(tok, "fixed")) {
                        parsed_attach_fixed = true;
                        has_attach = true;
                        continue;
                    }
                    if (std.ascii.eqlIgnoreCase(tok, "scroll") || std.ascii.eqlIgnoreCase(tok, "local")) {
                        parsed_attach_fixed = false;
                        has_attach = true;
                        continue;
                    }
                    if (std.ascii.eqlIgnoreCase(tok, "border-box")) {
                        parsed_clip = BackgroundClip.BorderBox;
                        has_clip = true;
                        continue;
                    }
                    if (std.ascii.eqlIgnoreCase(tok, "padding-box")) {
                        parsed_clip = BackgroundClip.PaddingBox;
                        has_clip = true;
                        continue;
                    }
                    if (std.ascii.eqlIgnoreCase(tok, "content-box")) {
                        parsed_clip = BackgroundClip.ContentBox;
                        has_clip = true;
                        continue;
                    }
                    const is_pos_kw = std.ascii.eqlIgnoreCase(tok, "left")
                        || std.ascii.eqlIgnoreCase(tok, "right")
                        || std.ascii.eqlIgnoreCase(tok, "top")
                        || std.ascii.eqlIgnoreCase(tok, "bottom")
                        || std.ascii.eqlIgnoreCase(tok, "center");
                    const is_pos_num = (tok[0] >= '0' && tok[0] <= '9')
                        || tok[0] == '+' || tok[0] == '-' || tok[0] == '.';
                    if (is_pos_kw || is_pos_num) {
                        if (pos_len > 0 && pos_len + 1 < pos_buf.len) {
                            pos_buf[pos_len] = ' ';
                            pos_len += 1;
                        }
                        const copy_n = @min(tok.len, pos_buf.len - pos_len);
                        if (copy_n > 0) {
                            @memcpy(pos_buf[pos_len .. pos_len + copy_n], tok[0..copy_n]);
                            pos_len += copy_n;
                            has_pos = true;
                        }
                    }
                }

                let has_img = false;
                if (has_zero_bg_size) {
                    if (_.tryClaimSlot(PROP_BG_IMAGE, weight)) {
                        _.bg_image_url_len = 0;
                        _.conic_gradient = ConicGradient{};
                        _.bg_gradient = BgGradient{};
                        _.bg_gradient_layer_idx = 0;
                    }
                    has_img = true;
                } else if (cg := ConicGradient.parse(trimmed_bg)) {
                    if (_.tryClaimSlot(PROP_BG_IMAGE, weight)) {
                        _.conic_gradient = cg;
                        _.bg_gradient = BgGradient{};
                        _.bg_image_url_len = 0;
                    }
                    has_img = true;
                } else if (bg := BgGradient.parse(trimmed_bg)) {
                    if (_.tryClaimSlot(PROP_BG_IMAGE, weight)) {
                        _.bg_gradient = bg;
                        _.bg_gradient_layer_idx = 0;
                        _.conic_gradient = ConicGradient{};
                        _.bg_image_url_len = 0;
                    }
                    has_img = true;
                } else if (found_url.len > 0) {
                    if (_.tryClaimSlot(PROP_BG_IMAGE, weight)) {
                        const clen = @min(found_url.len, _.bg_image_url_buf.len);
                        @memcpy(_.bg_image_url_buf[0..clen], found_url[0..clen]);
                        _.bg_image_url_len = clen;
                        _.conic_gradient = ConicGradient{};
                        _.bg_gradient = BgGradient{};
                        _.bg_gradient_layer_idx = 0;
                    }
                    has_img = true;
                }

                let has_color = false;
                if (ld := parseLightDarkPairFromShorthand(trimmed_bg)) {
                    if (_.tryClaimSlot(PROP_BG_COLOR, weight)) {
                        _.has_bg_light_dark = true;
                        _.bg_light_color = ld.light;
                        _.bg_dark_color = ld.dark;
                        _.background_color = if (_.color_scheme.isDarkUsed()) ld.dark else ld.light;
                    }
                    has_color = true;
                } else if (c := Cascade.parseColorTokenFromShorthand(trimmed_bg)) {
                    if (_.tryClaimSlot(PROP_BG_COLOR, weight)) {
                        _.has_bg_light_dark = false;
                        _.background_color = c;
                    }
                    has_color = true;
                }

                const has_any_bg = has_color || has_img || has_repeat || has_attach || has_pos || has_clip
                    || slash_pos != null
                    || std.ascii.eqlIgnoreCase(trimmed_bg, "none")
                    || ComputedStyle.hasVarCallIgnoreCase(prop.value);
                if (has_any_bg) {
                    if (!has_color) {
                        if (_.tryClaimSlot(PROP_BG_COLOR, weight)) {
                            _.has_bg_light_dark = false;
                            _.background_color = CssColor.rgba(0, 0, 0, 0);
                        }
                    }
                    if (!has_img) {
                        if (_.tryClaimSlot(PROP_BG_IMAGE, weight)) {
                            _.bg_image_url_len = 0;
                            _.conic_gradient = ConicGradient{};
                            _.bg_gradient = BgGradient{};
                            _.bg_gradient_layer_idx = 0;
                        }
                    }
                    if (_.tryClaimSlot(PROP_BG_REPEAT, weight)) {
                        _.bg_repeat_x = if (has_repeat) parsed_rep_x else BgRepeatMode.Repeat;
                        _.bg_repeat_y = if (has_repeat) parsed_rep_y else BgRepeatMode.Repeat;
                    }
                    if (_.tryClaimSlot(PROP_BG_POS, weight)) {
                        _.bg_pos = if (has_pos)
                            ObjectPos.parseWithFont(pos_buf[0..pos_len], 0.0, _.font_size_px)
                        else
                            ObjectPos { x_pct: 0.0, x_px: 0.0, y_pct: 0.0, y_px: 0.0 };
                    }
                    if (_.tryClaimSlot(PROP_BG_ATTACHMENT, weight)) {
                        _.bg_attachment_fixed = if (has_attach) parsed_attach_fixed else false;
                    }
                    if (_.tryClaimSlot(PROP_BG_CLIP, weight)) {
                        _.background_clip = if (has_clip) parsed_clip else BackgroundClip.BorderBox;
                    }
                    if (_.tryClaimSlot(PROP_BG_SIZE, weight)) {
                        _.bg_size_kw = BgSizeKeyword.Auto;
                        _.bg_size_w_kind = 0;
                        _.bg_size_w_val = 0.0;
                        _.bg_size_h_kind = 0;
                        _.bg_size_h_val = 0.0;
                        if (sp := slash_pos) {
                            const after_s = std.mem.trim(u8, trimmed_bg[sp + 1 ..], " \t\r\n");
                            let bsit = std.mem.tokenizeAny(u8, after_s, " \t\r\n,");
                            if (b0 := bsit.next()) {
                                if (std.ascii.eqlIgnoreCase(b0, "contain")) {
                                    _.bg_size_kw = BgSizeKeyword.Contain;
                                } else if (std.ascii.eqlIgnoreCase(b0, "cover")) {
                                    _.bg_size_kw = BgSizeKeyword.Cover;
                                } else if (!std.ascii.eqlIgnoreCase(b0, "auto")) {
                                    if (b0.len > 0 && b0[b0.len - 1] == '%') {
                                        if (p0 := std.fmt.parseFloat(f32, b0[0 .. b0.len - 1]) catch null) {
                                            if (p0 >= 0.0) { _.bg_size_w_kind = 2; _.bg_size_w_val = p0; }
                                        }
                                    } else if (v0 := parseGradPxToken(b0)) {
                                        if (v0 >= 0.0) { _.bg_size_w_kind = 1; _.bg_size_w_val = v0; }
                                    }
                                    if (b1 := bsit.next()) {
                                        if (!std.ascii.eqlIgnoreCase(b1, "auto")) {
                                            if (b1.len > 0 && b1[b1.len - 1] == '%') {
                                                if (p1 := std.fmt.parseFloat(f32, b1[0 .. b1.len - 1]) catch null) {
                                                    if (p1 >= 0.0) { _.bg_size_h_kind = 2; _.bg_size_h_val = p1; }
                                                }
                                            } else if (v1 := parseGradPxToken(b1)) {
                                                if (v1 >= 0.0) { _.bg_size_h_kind = 1; _.bg_size_h_val = v1; }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(trimmed_bg, "inherit")) {
                if (_.tryClaimSlot(PROP_BG_COLOR, weight)) {
                    _.has_bg_light_dark = false;
                    _.background_color = _.parent_bg_color;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(trimmed_bg, "initial") ||
                std.ascii.eqlIgnoreCase(trimmed_bg, "unset") ||
                std.ascii.eqlIgnoreCase(trimmed_bg, "revert") ||
                std.ascii.eqlIgnoreCase(trimmed_bg, "revert-layer"))
            {
                if (_.tryClaimSlot(PROP_BG_COLOR, weight)) {
                    _.has_bg_light_dark = false;
                    _.background_color = CssColor.rgba(0, 0, 0, 0);
                }
                return;
            }
            if (ld := parseSystemOrLightDarkPair(val)) {
                if (_.tryClaimSlot(PROP_BG_COLOR, weight)) {
                    _.has_bg_light_dark = true;
                    _.bg_light_color = ld.light;
                    _.bg_dark_color = ld.dark;
                    _.background_color = if (_.color_scheme.isDarkUsed()) ld.dark else ld.light;
                }
            } else if (std.ascii.eqlIgnoreCase(trimmed_bg, "currentcolor")) {
                if (_.tryClaimSlot(PROP_BG_COLOR, weight)) {
                    _.has_bg_light_dark = false;
                    _.background_color = _.color;
                }
            } else if (c := Cascade.parseColorTokenFromShorthand(val)) {
                if (_.tryClaimSlot(PROP_BG_COLOR, weight)) {
                    _.has_bg_light_dark = false;
                    _.background_color = c;
                }
            } else if (ComputedStyle.hasVarCallIgnoreCase(prop.value)) {
                if (_.tryClaimSlot(PROP_BG_COLOR, weight)) {
                    _.has_bg_light_dark = false;
                    _.background_color = CssColor.rgba(0, 0, 0, 0);
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "accent-color")) {
            const av = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(av, "auto")) {
                if (_.tryClaimSlot(PROP_ACCENT_COLOR, weight)) {
                    _.has_accent_color = false;
                    _.accent_color = CssColor.rgba(0, 0, 0, 0);
                }
            } else if (std.ascii.eqlIgnoreCase(av, "currentcolor")) {
                if (_.tryClaimSlot(PROP_ACCENT_COLOR, weight)) {
                    _.has_accent_color = true;
                    _.accent_color = _.color;
                }
            } else if (c := CssColor.parse(av)) {
                if (_.tryClaimSlot(PROP_ACCENT_COLOR, weight)) {
                    _.has_accent_color = true;
                    _.accent_color = c;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "caret-color")) {
            const cv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(cv, "auto")) {
                if (_.tryClaimSlot(PROP_CARET_COLOR, weight)) {
                    _.has_caret_color = false;
                    _.caret_color = CssColor.rgba(0, 0, 0, 0);
                }
            } else if (std.ascii.eqlIgnoreCase(cv, "currentcolor")) {
                if (_.tryClaimSlot(PROP_CARET_COLOR, weight)) {
                    _.has_caret_color = true;
                    _.caret_color = _.color;
                }
            } else if (c := CssColor.parse(cv)) {
                if (_.tryClaimSlot(PROP_CARET_COLOR, weight)) {
                    _.has_caret_color = true;
                    _.caret_color = c;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "opacity")) {
            const op = std.fmt.parseFloat(f32, std.mem.trim(u8, val, " \t")) catch 1.0;
            if (_.tryClaimSlot(PROP_OPACITY, weight)) _.opacity = op;
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "z-index")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
                if (_.tryClaimSlot(PROP_Z_INDEX, weight)) _.z_index_needs_js = true;
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "auto") || std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_Z_INDEX, weight)) {
                    _.z_index_needs_js = false;
                    _.z_index = 0;
                    _.has_z_index = false;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                if (_.tryClaimSlot(PROP_Z_INDEX, weight)) {
                    _.z_index_needs_js = false;
                    _.z_index = _.parent_z_index;
                    _.has_z_index = _.parent_has_z_index;
                }
                return;
            }
            if (z := std.fmt.parseInt(i32, tv, 10) catch null) {
                if (_.tryClaimSlot(PROP_Z_INDEX, weight)) {
                    _.z_index_needs_js = false;
                    _.z_index = z;
                    _.has_z_index = true;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "overflow-block")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (isCssWideKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
                if (_.tryClaimSlot(PROP_OVERFLOW_BLOCK, weight)) _.overflow_logical_needs_js = true;
                return;
            }
            if (m := OverflowMode.parse(tv)) {
                if (_.tryClaimSlot(PROP_OVERFLOW_BLOCK, weight)) {
                    _.overflow_logical_needs_js = false;
                    _.overflow_block_val = m;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "overflow-inline")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (isCssWideKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
                if (_.tryClaimSlot(PROP_OVERFLOW_INLINE, weight)) _.overflow_logical_needs_js = true;
                return;
            }
            if (m := OverflowMode.parse(tv)) {
                if (_.tryClaimSlot(PROP_OVERFLOW_INLINE, weight)) {
                    _.overflow_logical_needs_js = false;
                    _.overflow_inline_val = m;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "overflow")) {
            let it = std.mem.tokenizeAny(u8, val, " \t\r\n");
            if (t1 := it.next()) {
                if (m1 := OverflowMode.parse(t1)) {
                    let m2 = m1;
                    if (t2 := it.next()) {
                        if (parsed2 := OverflowMode.parse(t2)) {
                            m2 = parsed2;
                        }
                    }
                    if (_.tryClaimSlot(PROP_OVERFLOW_X, weight)) _.overflow_x = m1;
                    if (_.tryClaimSlot(PROP_OVERFLOW_Y, weight)) _.overflow_y = m2;
                    _.syncOverflowVisible();
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "overflow-x")) {
            if (m := OverflowMode.parse(val)) {
                if (_.tryClaimSlot(PROP_OVERFLOW_X, weight)) {
                    _.overflow_x = m;
                    _.syncOverflowVisible();
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "overflow-y")) {
            if (m := OverflowMode.parse(val)) {
                if (_.tryClaimSlot(PROP_OVERFLOW_Y, weight)) {
                    _.overflow_y = m;
                    _.syncOverflowVisible();
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "transform") || std.ascii.eqlIgnoreCase(name, "-webkit-transform")) {
            if (_.tryClaimSlot(PROP_TRANSFORM, weight)) {
                _.parseTransform(val);
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "filter")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (tv.len > 0 && _.tryClaimSlot(PROP_FILTER, weight)) {
                if (std.ascii.eqlIgnoreCase(tv, "none")
                    || std.ascii.eqlIgnoreCase(tv, "initial")
                    || std.ascii.eqlIgnoreCase(tv, "unset"))
                {
                    _.has_filter_effect = false;
                    _.filter_invert = 0.0;
                } else {
                    _.has_filter_effect = true;
                    _.filter_invert = parseFilterInvert(tv);
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "backdrop-filter")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (tv.len > 0 && _.tryClaimSlot(PROP_BACKDROP_FILTER, weight)) {
                if (std.ascii.eqlIgnoreCase(tv, "none")
                    || std.ascii.eqlIgnoreCase(tv, "initial")
                    || std.ascii.eqlIgnoreCase(tv, "unset"))
                {
                    _.has_backdrop_filter = false;
                    _.backdrop_filter_invert = 0.0;
                } else {
                    _.has_backdrop_filter = true;
                    _.backdrop_filter_invert = parseFilterInvert(tv);
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "mask-image")
            || std.ascii.eqlIgnoreCase(name, "-webkit-mask-image")
            || std.ascii.eqlIgnoreCase(name, "mask")
            || std.ascii.eqlIgnoreCase(name, "-webkit-mask"))
        {
            const is_shorthand = std.ascii.eqlIgnoreCase(name, "mask") || std.ascii.eqlIgnoreCase(name, "-webkit-mask");
            const tv = std.mem.trim(u8, val, " \t\r\n");
            let layers: [4][]const u8 = [""; 4];
            const layer_n = if (tv.len > 0) splitTopLevelCssCommas(tv, &layers) else 0;
            if (tv.len > 0 && _.tryClaimSlot(PROP_MASK_IMAGE, weight)) {
                _.mask_extra_count = 0;
                _.mask_extra_kinds = [MaskImageKind.None; 3];
                _.mask_extra_urls = [""; 3];
                _.mask_extra_grads = [BgGradient{}; 3];
                if (std.ascii.eqlIgnoreCase(tv, "none")
                    || std.ascii.eqlIgnoreCase(tv, "initial")
                    || std.ascii.eqlIgnoreCase(tv, "unset"))
                {
                    _.mask_image_kind = MaskImageKind.None;
                    _.mask_gradient = BgGradient{};
                    _.mask_image_url = "";
                } else {
                    let li: usize = 0;
                    let valid_n: usize = 0;
                    while (li < layer_n) : (li += 1) {
                        const lstr = layers[li];
                        let l_kind = MaskImageKind.None;
                        let l_url: []const u8 = "";
                        let l_grad = BgGradient{};
                        if (u := extractFirstCssUrl(lstr)) {
                            l_kind = MaskImageKind.Url;
                            l_url = u;
                        } else if (gs := extractFirstCssGradient(lstr)) {
                            if (mg := BgGradient.parse(gs)) {
                                l_kind = MaskImageKind.Gradient;
                                l_grad = mg;
                            }
                        }
                        if (l_kind != MaskImageKind.None) {
                            if (valid_n == 0) {
                                _.mask_image_kind = l_kind;
                                _.mask_image_url = l_url;
                                _.mask_gradient = l_grad;
                            } else if (valid_n <= 3) {
                                const ei = valid_n - 1;
                                _.mask_extra_kinds[ei] = l_kind;
                                _.mask_extra_urls[ei] = l_url;
                                _.mask_extra_grads[ei] = l_grad;
                                _.mask_extra_count = @as(u8, @intCast(valid_n));
                            }
                            valid_n += 1;
                        }
                    }
                    if (valid_n == 0) {
                        _.mask_image_kind = MaskImageKind.None;
                        _.mask_gradient = BgGradient{};
                        _.mask_image_url = "";
                    }
                }
            }
            if (is_shorthand && layer_n > 0) {
                let any_sh_comp = false;
                let any_sh_clip = false;
                let sh_comps: [4]CssMaskComposite = [CssMaskComposite.Add; 4];
                let sh_clips: [4]MaskClip = [MaskClip.BorderBox; 4];
                let sh_rep_x: [4]BgRepeatMode = [BgRepeatMode.Repeat; 4];
                let sh_rep_y: [4]BgRepeatMode = [BgRepeatMode.Repeat; 4];
                let any_sh_rep = false;
                let sh_pos_x: [4]MaskPosAxis = [MaskPosAxis{}; 4];
                let sh_pos_y: [4]MaskPosAxis = [MaskPosAxis{}; 4];
                let any_sh_pos = false;

                let li: usize = 0;
                while (li < layer_n) : (li += 1) {
                    const layer = layers[li];
                    let pos_toks: [4][]const u8 = [""; 4];
                    let pos_n: usize = 0;
                    let sh_rx: BgRepeatMode? = null;
                    let sh_ry: BgRepeatMode? = null;
                    let paren_depth: usize = 0;
                    let pos: usize = 0;
                    while (pos < layer.len) {
                        while (pos < layer.len && (layer[pos] == ' ' || layer[pos] == '\t' || layer[pos] == '\r' || layer[pos] == '\n')) : (pos += 1) {}
                        if (pos >= layer.len) break;
                        const start = pos;
                        while (pos < layer.len) : (pos += 1) {
                            const ch = layer[pos];
                            if (ch == '(') {
                                paren_depth += 1;
                            } else if (ch == ')') {
                                if (paren_depth > 0) paren_depth -= 1;
                            } else if (paren_depth == 0 && (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n')) {
                                break;
                            }
                        }
                        const tok = layer[start..pos];
                        if (std.mem.indexOfScalar(u8, tok, '(') != null) continue;
                        if (mc := parseCssMaskCompositeSingle(tok)) {
                            sh_comps[li] = mc;
                            any_sh_comp = true;
                        } else if (mclip := parseMaskClipSingle(tok)) {
                            sh_clips[li] = mclip;
                            any_sh_clip = true;
                        } else if (std.ascii.eqlIgnoreCase(tok, "repeat-x")) {
                            sh_rx = BgRepeatMode.Repeat;
                            sh_ry = BgRepeatMode.NoRepeat;
                        } else if (std.ascii.eqlIgnoreCase(tok, "repeat-y")) {
                            sh_rx = BgRepeatMode.NoRepeat;
                            sh_ry = BgRepeatMode.Repeat;
                        } else if (rm := BgRepeatMode.parseSingle(tok)) {
                            if (sh_rx == null) {
                                sh_rx = rm;
                                sh_ry = rm;
                            } else {
                                sh_ry = rm;
                            }
                        } else if (std.ascii.eqlIgnoreCase(tok, "left")
                            || std.ascii.eqlIgnoreCase(tok, "right")
                            || std.ascii.eqlIgnoreCase(tok, "top")
                            || std.ascii.eqlIgnoreCase(tok, "bottom")
                            || std.ascii.eqlIgnoreCase(tok, "center")
                            || parseMaskPosOffset(tok) != null)
                        {
                            if (pos_n < 4) {
                                pos_toks[pos_n] = tok;
                                pos_n += 1;
                            }
                        }
                    }
                    if (rx := sh_rx) {
                        sh_rep_x[li] = rx;
                        sh_rep_y[li] = sh_ry ?? rx;
                        any_sh_rep = true;
                    }
                    if (pos_n > 0) {
                        let ax_x = MaskPosAxis{};
                        let ax_y = MaskPosAxis{};
                        let has_x = false;
                        let has_y = false;
                        let pi: usize = 0;
                        while (pi < pos_n) : (pi += 1) {
                            const pt = pos_toks[pi];
                            if (std.ascii.eqlIgnoreCase(pt, "left")) {
                                ax_x = MaskPosAxis{ from_end: false, is_percent: true, value: 0.0 };
                                has_x = true;
                                if (pi + 1 < pos_n) {
                                    if (off := parseMaskPosOffset(pos_toks[pi + 1])) {
                                        ax_x = MaskPosAxis{ from_end: false, is_percent: off.is_percent, value: off.value };
                                        pi += 1;
                                    }
                                }
                            } else if (std.ascii.eqlIgnoreCase(pt, "right")) {
                                ax_x = MaskPosAxis{ from_end: true, is_percent: true, value: 0.0 };
                                has_x = true;
                                if (pi + 1 < pos_n) {
                                    if (off := parseMaskPosOffset(pos_toks[pi + 1])) {
                                        ax_x = MaskPosAxis{ from_end: true, is_percent: off.is_percent, value: off.value };
                                        pi += 1;
                                    }
                                }
                            } else if (std.ascii.eqlIgnoreCase(pt, "top")) {
                                ax_y = MaskPosAxis{ from_end: false, is_percent: true, value: 0.0 };
                                has_y = true;
                                if (pi + 1 < pos_n) {
                                    if (off := parseMaskPosOffset(pos_toks[pi + 1])) {
                                        ax_y = MaskPosAxis{ from_end: false, is_percent: off.is_percent, value: off.value };
                                        pi += 1;
                                    }
                                }
                            } else if (std.ascii.eqlIgnoreCase(pt, "bottom")) {
                                ax_y = MaskPosAxis{ from_end: true, is_percent: true, value: 0.0 };
                                has_y = true;
                                if (pi + 1 < pos_n) {
                                    if (off := parseMaskPosOffset(pos_toks[pi + 1])) {
                                        ax_y = MaskPosAxis{ from_end: true, is_percent: off.is_percent, value: off.value };
                                        pi += 1;
                                    }
                                }
                            } else if (std.ascii.eqlIgnoreCase(pt, "center")) {
                                if (pi == 0 && pos_n == 1) {
                                    ax_x = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
                                    ax_y = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
                                    has_x = true;
                                    has_y = true;
                                } else if (pi == 0) {
                                    ax_x = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
                                    has_x = true;
                                } else {
                                    ax_y = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
                                    has_y = true;
                                }
                            } else if (off := parseMaskPosOffset(pt)) {
                                if (pi == 0) {
                                    ax_x = MaskPosAxis{ from_end: false, is_percent: off.is_percent, value: off.value };
                                    has_x = true;
                                } else {
                                    ax_y = MaskPosAxis{ from_end: false, is_percent: off.is_percent, value: off.value };
                                    has_y = true;
                                }
                            }
                        }
                        if (has_x && !has_y) {
                            ax_y = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
                        } else if (!has_x && has_y) {
                            ax_x = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
                        }
                        sh_pos_x[li] = ax_x;
                        sh_pos_y[li] = ax_y;
                        any_sh_pos = true;
                    }
                }
                if (any_sh_comp) {
                    if (_.tryClaimSlot(PROP_MASK_COMPOSITE, weight)) {
                        _.mask_composites = sh_comps;
                        _.mask_composite_count = @as(u8, @intCast(layer_n));
                    }
                }
                if (any_sh_clip) {
                    if (_.tryClaimSlot(PROP_MASK_CLIP, weight)) {
                        _.mask_clips = sh_clips;
                        _.mask_clip_count = @as(u8, @intCast(layer_n));
                    }
                }
                if (any_sh_rep) {
                    if (_.tryClaimSlot(PROP_MASK_REPEAT, weight)) {
                        _.mask_repeat_x = sh_rep_x[0];
                        _.mask_repeat_y = sh_rep_y[0];
                        _.mask_repeat_x_list = sh_rep_x;
                        _.mask_repeat_y_list = sh_rep_y;
                        _.mask_repeat_count = @as(u8, @intCast(layer_n));
                    }
                }
                if (any_sh_pos) {
                    if (_.tryClaimSlot(PROP_MASK_POSITION, weight)) {
                        _.mask_pos_x = sh_pos_x[0];
                        _.mask_pos_y = sh_pos_y[0];
                        _.mask_pos_x_list = sh_pos_x;
                        _.mask_pos_y_list = sh_pos_y;
                        _.mask_pos_count = @as(u8, @intCast(layer_n));
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "mask-composite")
            || std.ascii.eqlIgnoreCase(name, "-webkit-mask-composite"))
        {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (tv.len > 0 && _.tryClaimSlot(PROP_MASK_COMPOSITE, weight)) {
                let parts: [4][]const u8 = [""; 4];
                const pn = splitTopLevelCssCommas(tv, &parts);
                let out_c: [4]CssMaskComposite = [CssMaskComposite.Add; 4];
                let out_n: usize = 0;
                let pi: usize = 0;
                while (pi < pn) : (pi += 1) {
                    if (mc := parseCssMaskCompositeSingle(parts[pi])) {
                        out_c[out_n] = mc;
                        out_n += 1;
                    }
                }
                if (out_n > 0) {
                    _.mask_composites = out_c;
                    _.mask_composite_count = @as(u8, @intCast(out_n));
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "mask-clip")
            || std.ascii.eqlIgnoreCase(name, "-webkit-mask-clip"))
        {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (tv.len > 0 && _.tryClaimSlot(PROP_MASK_CLIP, weight)) {
                let parts: [4][]const u8 = [""; 4];
                const pn = splitTopLevelCssCommas(tv, &parts);
                let out_cl: [4]MaskClip = [MaskClip.BorderBox; 4];
                let out_n: usize = 0;
                let pi: usize = 0;
                while (pi < pn) : (pi += 1) {
                    if (mclip := parseMaskClipSingle(parts[pi])) {
                        out_cl[out_n] = mclip;
                        out_n += 1;
                    }
                }
                if (out_n > 0) {
                    _.mask_clips = out_cl;
                    _.mask_clip_count = @as(u8, @intCast(out_n));
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "mask-mode")
            || std.ascii.eqlIgnoreCase(name, "-webkit-mask-mode"))
        {
            if (mm := parseMaskMode(val)) {
                if (_.tryClaimSlot(PROP_MASK_MODE, weight)) {
                    _.mask_mode = mm;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "mask-position")
            || std.ascii.eqlIgnoreCase(name, "-webkit-mask-position"))
        {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (tv.len > 0 && _.tryClaimSlot(PROP_MASK_POSITION, weight)) {
                let parts: [4][]const u8 = [""; 4];
                const pn = splitTopLevelCssCommas(tv, &parts);
                let px_list: [4]MaskPosAxis = [MaskPosAxis{}; 4];
                let py_list: [4]MaskPosAxis = [MaskPosAxis{}; 4];
                let pi: usize = 0;
                while (pi < pn) : (pi += 1) {
                    const pair = parseMaskPosition(parts[pi]);
                    px_list[pi] = pair.x;
                    py_list[pi] = pair.y;
                }
                if (pn > 0) {
                    _.mask_pos_x = px_list[0];
                    _.mask_pos_y = py_list[0];
                    _.mask_pos_x_list = px_list;
                    _.mask_pos_y_list = py_list;
                    _.mask_pos_count = @as(u8, @intCast(pn));
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "mask-size")
            || std.ascii.eqlIgnoreCase(name, "-webkit-mask-size"))
        {
            let tv = std.mem.trim(u8, val, " \t\r\n");
            if (comma := std.mem.indexOfScalar(u8, tv, ',')) {
                tv = std.mem.trim(u8, tv[0..comma], " \t\r\n");
            }
            if (tv.len > 0 && _.tryClaimSlot(PROP_MASK_SIZE, weight)) {
                _.mask_size_w_kind = 0;
                _.mask_size_w_val = 0.0;
                _.mask_size_h_kind = 0;
                _.mask_size_h_val = 0.0;
                let it = std.mem.tokenizeAny(u8, tv, " \t\r\n");
                if (t1 := it.next()) {
                    if (std.ascii.eqlIgnoreCase(t1, "contain")) {
                        _.mask_size_w_kind = 3;
                        _.mask_size_h_kind = 0;
                    } else if (std.ascii.eqlIgnoreCase(t1, "cover")) {
                        _.mask_size_w_kind = 4;
                        _.mask_size_h_kind = 0;
                    } else {
                        if (!std.ascii.eqlIgnoreCase(t1, "auto")) {
                            if (off1 := parseMaskPosOffset(t1)) {
                                _.mask_size_w_kind = if (off1.is_percent) 2 else 1;
                                _.mask_size_w_val = off1.value;
                            }
                        }
                        if (t2 := it.next()) {
                            if (!std.ascii.eqlIgnoreCase(t2, "auto")) {
                                if (off2 := parseMaskPosOffset(t2)) {
                                    _.mask_size_h_kind = if (off2.is_percent) 2 else 1;
                                    _.mask_size_h_val = off2.value;
                                }
                            }
                        }
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "mask-repeat")
            || std.ascii.eqlIgnoreCase(name, "-webkit-mask-repeat"))
        {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (tv.len > 0 && _.tryClaimSlot(PROP_MASK_REPEAT, weight)) {
                let parts: [4][]const u8 = [""; 4];
                const pn = splitTopLevelCssCommas(tv, &parts);
                let rx_list: [4]BgRepeatMode = [BgRepeatMode.Repeat; 4];
                let ry_list: [4]BgRepeatMode = [BgRepeatMode.Repeat; 4];
                let out_n: usize = 0;
                let pi: usize = 0;
                while (pi < pn) : (pi += 1) {
                    const ptv = parts[pi];
                    if (std.ascii.eqlIgnoreCase(ptv, "repeat-x")) {
                        rx_list[out_n] = BgRepeatMode.Repeat;
                        ry_list[out_n] = BgRepeatMode.NoRepeat;
                        out_n += 1;
                    } else if (std.ascii.eqlIgnoreCase(ptv, "repeat-y")) {
                        rx_list[out_n] = BgRepeatMode.NoRepeat;
                        ry_list[out_n] = BgRepeatMode.Repeat;
                        out_n += 1;
                    } else {
                        let it = std.mem.tokenizeAny(u8, ptv, " \t\r\n");
                        if (r0 := it.next()) {
                            if (m0 := BgRepeatMode.parseSingle(r0)) {
                                rx_list[out_n] = m0;
                                if (r1 := it.next()) {
                                    ry_list[out_n] = BgRepeatMode.parseSingle(r1) ?? m0;
                                } else {
                                    ry_list[out_n] = m0;
                                }
                                out_n += 1;
                            }
                        }
                    }
                }
                if (out_n > 0) {
                    _.mask_repeat_x = rx_list[0];
                    _.mask_repeat_y = ry_list[0];
                    _.mask_repeat_x_list = rx_list;
                    _.mask_repeat_y_list = ry_list;
                    _.mask_repeat_count = @as(u8, @intCast(out_n));
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-collapse")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "initial")) {
                if (_.tryClaimSlot(PROP_BORDER_COLLAPSE, weight)) _.border_collapse = BorderCollapse.Separate;
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_BORDER_COLLAPSE, weight)) _.border_collapse = _.parent_border_collapse;
                return;
            }
            if (bc := BorderCollapse.parse(tv)) {
                if (_.tryClaimSlot(PROP_BORDER_COLLAPSE, weight)) _.border_collapse = bc;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "word-spacing")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "normal") || std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "revert") || std.ascii.eqlIgnoreCase(tv, "revert-layer")) {
                if (_.tryClaimSlot(PROP_WORD_SPACING, weight)) {
                    _.word_spacing_px = 0.0;
                    _.has_own_word_spacing_lpa = false;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_WORD_SPACING, weight)) {
                    _.word_spacing_px = _.parent_word_spacing_px;
                    _.has_own_word_spacing_lpa = false;
                }
                return;
            }
            if (l1 := CssLength.parse(tv)) {
                if (l1.unit == CssUnit.Percent) return;
                const eff_fs: f64 = if (_.font_size_px > 0.0) @as(f64, _.font_size_px) else @as(f64, root_font_px);
                let ws_px_f64: f64 = 0.0;
                if (l1.unit == CssUnit.Em) {
                    ws_px_f64 = l1.value * eff_fs;
                } else if (l1.unit == CssUnit.Ex || l1.unit == CssUnit.Ch) {
                    ws_px_f64 = l1.value * eff_fs * 0.5;
                } else {
                    ws_px_f64 = l1.toPx(@as(f64, root_font_px), @as(f64, g_cascade_viewport_w), @as(f64, g_cascade_viewport_h));
                }
                const ws_px: f32 = @floatCast(ws_px_f64);
                if (std.math.isFinite(ws_px) && _.tryClaimSlot(PROP_WORD_SPACING, weight)) {
                    _.word_spacing_px = ws_px;
                    const is_font_rel = (l1.unit == CssUnit.Em || l1.unit == CssUnit.Ex || l1.unit == CssUnit.Ch);
                    if (is_font_rel) {
                        _.has_own_word_spacing_lpa = true;
                        _.own_word_spacing_lpa = LengthPercentageOrAuto{ is_auto: false, length: l1 };
                    } else {
                        _.has_own_word_spacing_lpa = false;
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-spacing")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "initial")) {
                if (_.tryClaimSlot(PROP_BORDER_SPACING, weight)) {
                    _.border_spacing_h = 0.0;
                    _.border_spacing_v = 0.0;
                    _.has_own_border_spacing_lpa = false;
                }
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                return;
            }
            let it = std.mem.tokenizeAny(u8, tv, " \t\r\n");
            if (t1 := it.next()) {
                if (l1 := CssLength.parse(t1)) {
                    if (l1.unit == CssUnit.Percent || l1.value < 0.0) return;
                    const eff_fs: f64 = if (_.font_size_px > 0.0) @as(f64, _.font_size_px) else @as(f64, root_font_px);
                    let h_px_f64: f64 = 0.0;
                    if (l1.unit == CssUnit.Em) {
                        h_px_f64 = l1.value * eff_fs;
                    } else if (l1.unit == CssUnit.Ex || l1.unit == CssUnit.Ch) {
                        h_px_f64 = l1.value * eff_fs * 0.5;
                    } else {
                        h_px_f64 = l1.toPx(@as(f64, root_font_px), @as(f64, g_cascade_viewport_w), @as(f64, g_cascade_viewport_h));
                    }
                    const h_px: f32 = @floatCast(h_px_f64);
                    let v_px: f32 = h_px;
                    let l2_saved: CssLength = l1;
                    if (t2 := it.next()) {
                        if (it.next() != null) return;
                        if (l2 := CssLength.parse(t2)) {
                            if (l2.unit == CssUnit.Percent || l2.value < 0.0) return;
                            l2_saved = l2;
                            let v_px_f64: f64 = 0.0;
                            if (l2.unit == CssUnit.Em) {
                                v_px_f64 = l2.value * eff_fs;
                            } else if (l2.unit == CssUnit.Ex || l2.unit == CssUnit.Ch) {
                                v_px_f64 = l2.value * eff_fs * 0.5;
                            } else {
                                v_px_f64 = l2.toPx(@as(f64, root_font_px), @as(f64, g_cascade_viewport_w), @as(f64, g_cascade_viewport_h));
                            }
                            v_px = @floatCast(v_px_f64);
                        } else {
                            return;
                        }
                    }
                    if (h_px >= 0.0 && v_px >= 0.0 && _.tryClaimSlot(PROP_BORDER_SPACING, weight)) {
                        _.border_spacing_h = h_px;
                        _.border_spacing_v = v_px;
                        const is_font_rel = (l1.unit == CssUnit.Em || l1.unit == CssUnit.Ex || l1.unit == CssUnit.Ch
                            || l2_saved.unit == CssUnit.Em || l2_saved.unit == CssUnit.Ex || l2_saved.unit == CssUnit.Ch);
                        if (is_font_rel) {
                            _.has_own_border_spacing_lpa = true;
                            _.own_border_spacing_h_lpa = LengthPercentageOrAuto{ is_auto: false, length: l1 };
                            _.own_border_spacing_v_lpa = LengthPercentageOrAuto{ is_auto: false, length: l2_saved };
                        } else {
                            _.has_own_border_spacing_lpa = false;
                        }
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "caption-side")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "initial")) {
                if (_.tryClaimSlot(PROP_CAPTION_SIDE, weight)) _.caption_side = CaptionSide.Top;
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_CAPTION_SIDE, weight)) _.caption_side = _.parent_caption_side;
                return;
            }
            if (cs := CaptionSide.parse(tv)) {
                if (_.tryClaimSlot(PROP_CAPTION_SIDE, weight)) _.caption_side = cs;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "empty-cells")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "show")) {
                if (_.tryClaimSlot(PROP_EMPTY_CELLS, weight)) _.empty_cells_hide = false;
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "hide")) {
                if (_.tryClaimSlot(PROP_EMPTY_CELLS, weight)) _.empty_cells_hide = true;
                return;
            }
            if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (_.tryClaimSlot(PROP_EMPTY_CELLS, weight)) _.empty_cells_hide = _.parent_empty_cells_hide;
                return;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "table-layout")) {
            if (tl := TableLayout.parse(val)) {
                if (_.tryClaimSlot(PROP_TABLE_LAYOUT, weight)) _.table_layout = tl;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "float")) {
            if (fm := FloatMode.parse(val)) {
                if (_.tryClaimSlot(PROP_FLOAT, weight)) _.float_mode = fm;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "clear")) {
            if (cm := ClearMode.parse(val)) {
                if (_.tryClaimSlot(PROP_CLEAR, weight)) _.clear_mode = cm;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "animation-name")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (_.tryClaimSlot(PROP_ANIMATION_NAME, weight)) {
                if (std.ascii.eqlIgnoreCase(tv, "none") || std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                    _.animation_name_len = 0;
                } else {
                    const unq = std.mem.trim(u8, tv, "\"'");
                    const take = @min(unq.len, 64);
                    if (take > 0) std.mem.copyForwards(u8, _.animation_name_buf[0..take], unq[0..take]);
                    _.animation_name_len = take;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "animation-duration")) {
            if (dur := parseCssTimeSeconds(val)) {
                if (dur >= 0.0 && _.tryClaimSlot(PROP_ANIMATION_DURATION, weight)) {
                    _.animation_duration_s = dur;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "animation-delay")) {
            if (del := parseCssTimeSeconds(val)) {
                if (_.tryClaimSlot(PROP_ANIMATION_DELAY, weight)) {
                    _.animation_delay_s = del;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "animation-timing-function")) {
            let first_tf = std.mem.trim(u8, val, " \t\r\n");
            let depth: i32 = 0;
            let ci: usize = 0;
            while (ci < first_tf.len) : (ci += 1) {
                const c = first_tf[ci];
                if (c == '(') depth += 1
                else if (c == ')' && depth > 0) depth -= 1
                else if (c == ',' && depth == 0) {
                    first_tf = std.mem.trim(u8, first_tf[0..ci], " \t\r\n");
                    break;
                }
            }
            if (first_tf.len > 0 && _.tryClaimSlot(PROP_ANIMATION_TIMING_FUNCTION, weight)) {
                const take = @min(first_tf.len, 64);
                std.mem.copyForwards(u8, _.animation_timing_buf[0..take], first_tf[0..take]);
                _.animation_timing_len = take;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "animation-fill-mode")) {
            let first_fm = std.mem.trim(u8, val, " \t\r\n");
            if (comma := std.mem.indexOfScalar(u8, first_fm, ',')) {
                first_fm = std.mem.trim(u8, first_fm[0..comma], " \t\r\n");
            }
            if (_.tryClaimSlot(PROP_ANIMATION_FILL_MODE, weight)) {
                if (std.ascii.eqlIgnoreCase(first_fm, "forwards")) {
                    _.animation_fill_mode = 1;
                } else if (std.ascii.eqlIgnoreCase(first_fm, "backwards")) {
                    _.animation_fill_mode = 2;
                } else if (std.ascii.eqlIgnoreCase(first_fm, "both")) {
                    _.animation_fill_mode = 3;
                } else {
                    _.animation_fill_mode = 0;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "animation")) {
            let first_anim = std.mem.trim(u8, val, " \t\r\n");
            let depth: i32 = 0;
            let ci: usize = 0;
            while (ci < first_anim.len) : (ci += 1) {
                const c = first_anim[ci];
                if (c == '(') depth += 1
                else if (c == ')' && depth > 0) depth -= 1
                else if (c == ',' && depth == 0) {
                    first_anim = std.mem.trim(u8, first_anim[0..ci], " \t\r\n");
                    break;
                }
            }
            let parsed_name: []const u8 = "";
            let parsed_dur: f32 = 0.0;
            let parsed_delay: f32 = 0.0;
            let parsed_timing: []const u8 = "";
            let parsed_fill_mode: u8 = 0;
            let time_cnt: usize = 0;
            let pos: usize = 0;
            while (tok := nextCssValueToken(first_anim, &pos)) {
                if (t_s := parseCssTimeSeconds(tok)) {
                    if (time_cnt == 0) {
                        parsed_dur = if (t_s >= 0.0) t_s else 0.0;
                        time_cnt += 1;
                    } else if (time_cnt == 1) {
                        parsed_delay = t_s;
                        time_cnt += 1;
                    }
                } else if (isAnimationTimingFuncToken(tok)) {
                    parsed_timing = tok;
                } else if (std.ascii.eqlIgnoreCase(tok, "forwards")) {
                    parsed_fill_mode = 1;
                } else if (std.ascii.eqlIgnoreCase(tok, "backwards")) {
                    parsed_fill_mode = 2;
                } else if (std.ascii.eqlIgnoreCase(tok, "both")) {
                    parsed_fill_mode = 3;
                } else if (!isAnimationKeywordOrNumber(tok)) {
                    parsed_name = std.mem.trim(u8, tok, "\"'");
                }
            }
            if (_.tryClaimSlot(PROP_ANIMATION_NAME, weight)) {
                const take = @min(parsed_name.len, 64);
                if (take > 0) std.mem.copyForwards(u8, _.animation_name_buf[0..take], parsed_name[0..take]);
                _.animation_name_len = take;
            }
            if (_.tryClaimSlot(PROP_ANIMATION_DURATION, weight)) {
                _.animation_duration_s = parsed_dur;
            }
            if (_.tryClaimSlot(PROP_ANIMATION_DELAY, weight)) {
                _.animation_delay_s = parsed_delay;
            }
            if (_.tryClaimSlot(PROP_ANIMATION_TIMING_FUNCTION, weight)) {
                const take_tf = @min(parsed_timing.len, 64);
                if (take_tf > 0) std.mem.copyForwards(u8, _.animation_timing_buf[0..take_tf], parsed_timing[0..take_tf]);
                _.animation_timing_len = take_tf;
            }
            if (_.tryClaimSlot(PROP_ANIMATION_FILL_MODE, weight)) {
                _.animation_fill_mode = parsed_fill_mode;
            }
            return;
        }
    }

    fn parseTransform(*_, val: []const u8) {
        const s = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "none") || s.len == 0) {
            _.transform_tx = LengthPercentageOrAuto.zeroPx();
            _.transform_ty = LengthPercentageOrAuto.zeroPx();
            return;
        }
        if (open_idx := std.mem.indexOfScalar(u8, s, '(')) {
            if (close_idx := std.mem.lastIndexOfScalar(u8, s, ')')) {
                if (close_idx > open_idx) {
                    const fn_name = std.mem.trim(u8, s[0..open_idx], " \t\r\n");
                    const args = s[open_idx + 1 .. close_idx];
                    let it = std.mem.splitScalar(u8, args, ',');
                    if (std.ascii.eqlIgnoreCase(fn_name, "translate3d") || std.ascii.eqlIgnoreCase(fn_name, "translate")) {
                        if (x_str := it.next()) {
                            if (p1 := LengthPercentageOrAuto.parse(x_str)) _.transform_tx = p1;
                        }
                        if (y_str := it.next()) {
                            if (p2 := LengthPercentageOrAuto.parse(y_str)) _.transform_ty = p2;
                        }
                    } else if (std.ascii.eqlIgnoreCase(fn_name, "translateX")) {
                        if (x_str := it.next()) {
                            if (p1 := LengthPercentageOrAuto.parse(x_str)) _.transform_tx = p1;
                        }
                    } else if (std.ascii.eqlIgnoreCase(fn_name, "translateY")) {
                        if (y_str := it.next()) {
                            if (p2 := LengthPercentageOrAuto.parse(y_str)) _.transform_ty = p2;
                        }
                    }
                }
            }
        }
    }
}

fn findClipClosingParen(s: []const u8, open_idx: usize): usize? {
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

fn parseCornerRadiusPair(
    val: []const u8,
    out_x: *LengthPercentageOrAuto,
    out_y: *LengthPercentageOrAuto,
    out_has_y: *bool,
): bool {
    let it = std.mem.tokenizeAny(u8, val, " \t\r\n/");
    const t0 = it.next() ?? return false;
    const x_v = LengthPercentageOrAuto.parse(t0) ?? return false;
    out_x.* = x_v;
    if (t1 := it.next()) {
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

fn parseClipRefBox(tok: []const u8): ClipRefBox? {
    if (std.ascii.eqlIgnoreCase(tok, "border-box")) return ClipRefBox.BorderBox;
    if (std.ascii.eqlIgnoreCase(tok, "padding-box")) return ClipRefBox.PaddingBox;
    if (std.ascii.eqlIgnoreCase(tok, "content-box")) return ClipRefBox.ContentBox;
    if (std.ascii.eqlIgnoreCase(tok, "margin-box")) return ClipRefBox.MarginBox;
    if (std.ascii.eqlIgnoreCase(tok, "fill-box")) return ClipRefBox.ContentBox;
    if (std.ascii.eqlIgnoreCase(tok, "stroke-box")) return ClipRefBox.BorderBox;
    if (std.ascii.eqlIgnoreCase(tok, "view-box")) return ClipRefBox.BorderBox;
    return null;
}

fn parseClipRadius(tok: []const u8): ClipRadius? {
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

fn parseClipPosToken(tok: []const u8): LengthPercentageOrAuto? {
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

fn isVerticalPosKeyword(tok: []const u8): bool {
    return std.ascii.eqlIgnoreCase(tok, "top") || std.ascii.eqlIgnoreCase(tok, "bottom");
}

fn isHorizontalPosKeyword(tok: []const u8): bool {
    return std.ascii.eqlIgnoreCase(tok, "left") || std.ascii.eqlIgnoreCase(tok, "right");
}

fn parseClipPosition(tok0: []const u8, tok1: []const u8, count: usize, out_cx: *LengthPercentageOrAuto, out_cy: *LengthPercentageOrAuto): bool {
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

fn parseClipCircle(inner: []const u8): ClipPath? {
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

fn parseClipEllipse(inner: []const u8): ClipPath? {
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

fn parseClipPolygon(inner: []const u8): ClipPath? {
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

fn parseClipXywh(inner: []const u8): ClipPath? {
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

fn parseClipRect(inner: []const u8): ClipPath? {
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

fn addClipCoord(base: LengthPercentageOrAuto, delta: LengthPercentageOrAuto): LengthPercentageOrAuto? {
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

fn parseClipShape(inner: []const u8): ClipPath? {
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

fn skipSvgPathSep(d: []const u8, pos: *usize) {
    while (pos.* < d.len) {
        const c = d[pos.*];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == ',') {
            pos.* += 1;
        } else {
            break;
        }
    }
}

fn readSvgPathNumber(d: []const u8, pos: *usize): f32? {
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

fn parseClipPathFn(inner: []const u8): ClipPath? {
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

pub const UNLAYERED_ORDER: u16 = 1023;
pub const MAX_CASCADE_LAYERS: usize = 64;

pub struct CascadeLayerEntry {
    name_buf: [128]u8 = [0; 128];
    name_len: usize = 0;
    is_anonymous: bool = false;
    parent_idx: i16 = -1;
    order: u16 = 0;
}

pub struct MatchedDeclEntry {
    prop: CssProperty = CssProperty{};
    weight: u64 = 0;
    layer_order: u16 = UNLAYERED_ORDER;
    rule_id: u32 = 0;
    scope_shadow_root: NodeId = NULL_NODE;
    is_inline: bool = false;
    important: bool = false;
    cancelled: bool = false;
    is_visited_only: bool = false;
}

pub struct StyleRuleEntry {
    selectors: SelectorList = SelectorList{};
    // Separated normal declarations and !important declarations per LightningCSS DeclarationBlock
    declarations: [24]CssProperty = [CssProperty{}; 24];
    decl_count: usize = 0;
    important_declarations: [16]CssProperty = [CssProperty{}; 16];
    important_count: usize = 0;
    layer_order: u16 = UNLAYERED_ORDER;
    scope_shadow_root: NodeId = NULL_NODE;
}

pub struct ContainerRuleEntry {
    name: []const u8 = "";
    condition: []const u8 = "";
    nested_body: []const u8 = "";
}

pub struct CssPropertyRule {
    name: []const u8 = "",
    syntax: []const u8 = "",
    inherits: bool = true,
    has_initial: bool = false,
    initial_value: []const u8 = "",

    static fn parse(prelude_raw: []const u8, body: []const u8): CssPropertyRule? {
        const prel = std.mem.trim(u8, prelude_raw, " \t\r\n");
        if (prel.len < 12 || !std.ascii.startsWithIgnoreCase(prel, "@property")) return null;
        const after_kw = prel[9..];
        if (after_kw[0] != ' ' && after_kw[0] != '\t' && after_kw[0] != '\r' && after_kw[0] != '\n') return null;
        const name = std.mem.trim(u8, after_kw, " \t\r\n");
        if (!std.mem.startsWith(u8, name, "--") || name.len <= 2) return null;

        let rule = CssPropertyRule{ name: name };
        let has_syntax = false;
        let has_inherits = false;
        let i: usize = 0;
        while (i < body.len) {
            let semi = i;
            let in_sq = false;
            let in_dq = false;
            while (semi < body.len) : (semi += 1) {
                const ch = body[semi];
                if (ch == '\\' && semi + 1 < body.len) {
                    semi += 1;
                    continue;
                }
                if (ch == '\'' && !in_dq) {
                    in_sq = !in_sq;
                } else if (ch == '"' && !in_sq) {
                    in_dq = !in_dq;
                } else if (ch == ';' && !in_sq && !in_dq) {
                    break;
                }
            }
            const decl = std.mem.trim(u8, body[i..semi], " \t\r\n");
            i = if (semi < body.len) semi + 1 else body.len;
            if (decl.len == 0) continue;
            if (colon := std.mem.indexOfScalar(u8, decl, ':')) {
                const dname = std.mem.trim(u8, decl[0..colon], " \t\r\n");
                const dval = std.mem.trim(u8, decl[colon + 1 ..], " \t\r\n");
                if (std.ascii.eqlIgnoreCase(dname, "syntax")) {
                    const syn = CssCounterStyleRule.unquote(dval);
                    if (syn.len > 0) {
                        rule.syntax = syn;
                        has_syntax = true;
                    }
                } else if (std.ascii.eqlIgnoreCase(dname, "inherits")) {
                    if (std.ascii.eqlIgnoreCase(dval, "true")) {
                        rule.inherits = true;
                        has_inherits = true;
                    } else if (std.ascii.eqlIgnoreCase(dval, "false")) {
                        rule.inherits = false;
                        has_inherits = true;
                    }
                } else if (std.ascii.eqlIgnoreCase(dname, "initial-value")) {
                    rule.initial_value = dval;
                    rule.has_initial = true;
                }
            }
        }
        if (!has_syntax || !has_inherits) return null;
        const is_univ = std.mem.eql(u8, std.mem.trim(u8, rule.syntax, " \t\r\n"), "*");
        if (!is_univ && !rule.has_initial) return null;
        if (rule.has_initial && !rule.isValidValue(rule.initial_value)) return null;
        return rule;
    }

    fn isValidValue(val_raw: []const u8): bool {
        const syn = std.mem.trim(u8, _.syntax, " \t\r\n");
        const val = std.mem.trim(u8, val_raw, " \t\r\n");
        if (std.mem.eql(u8, syn, "*")) return true;
        if (val.len == 0) return false;
        if (std.ascii.eqlIgnoreCase(syn, "<color>")) {
            if (std.ascii.eqlIgnoreCase(val, "currentcolor")) return true;
            if (parseSystemOrLightDarkPair(val) != null) return true;
            return CssColor.parse(val) != null;
        }
        return true;
    }
}

pub struct CssCounterStyleRule {
    name: []const u8 = "",
    system: []const u8 = "",
    extends_name: []const u8 = "",
    prefix: []const u8 = "",
    has_prefix: bool = false,
    suffix: []const u8 = "",
    has_suffix: bool = false,
    symbols: []const u8 = "",

    static fn unquote(raw: []const u8): []const u8 {
        const t = std.mem.trim(u8, raw, " \t\r\n");
        if (t.len >= 2 && ((t[0] == '"' && t[t.len - 1] == '"') || (t[0] == '\'' && t[t.len - 1] == '\''))) {
            return t[1 .. t.len - 1];
        }
        return t;
    }

    static fn parse(prelude_raw: []const u8, body: []const u8): CssCounterStyleRule? {
        const prel = std.mem.trim(u8, prelude_raw, " \t\r\n");
        if (prel.len < 15 || !std.ascii.startsWithIgnoreCase(prel, "@counter-style")) return null;
        const after_kw = prel[14..];
        if (after_kw[0] != ' ' && after_kw[0] != '\t' && after_kw[0] != '\r' && after_kw[0] != '\n') return null;
        const name = std.mem.trim(u8, after_kw, " \t\r\n");
        if (name.len == 0) return null;

        let rule = CssCounterStyleRule{ name: name };
        let i: usize = 0;
        while (i < body.len) {
            let semi = i;
            let in_sq = false;
            let in_dq = false;
            while (semi < body.len) : (semi += 1) {
                const ch = body[semi];
                if (ch == '\\' && semi + 1 < body.len) {
                    semi += 1;
                    continue;
                }
                if (ch == '\'' && !in_dq) {
                    in_sq = !in_sq;
                } else if (ch == '"' && !in_sq) {
                    in_dq = !in_dq;
                } else if (ch == ';' && !in_sq && !in_dq) {
                    break;
                }
            }
            const decl = std.mem.trim(u8, body[i..semi], " \t\r\n");
            i = if (semi < body.len) semi + 1 else body.len;
            if (decl.len == 0) continue;
            if (colon := std.mem.indexOfScalar(u8, decl, ':')) {
                const dname = std.mem.trim(u8, decl[0..colon], " \t\r\n");
                const dval = std.mem.trim(u8, decl[colon + 1 ..], " \t\r\n");
                if (std.ascii.eqlIgnoreCase(dname, "system")) {
                    rule.system = dval;
                    if (dval.len > 7 && std.ascii.startsWithIgnoreCase(dval, "extends") &&
                        (dval[7] == ' ' || dval[7] == '\t' || dval[7] == '\r' || dval[7] == '\n'))
                    {
                        rule.extends_name = std.mem.trim(u8, dval[7..], " \t\r\n");
                    }
                } else if (std.ascii.eqlIgnoreCase(dname, "prefix")) {
                    rule.prefix = CssCounterStyleRule.unquote(dval);
                    rule.has_prefix = true;
                } else if (std.ascii.eqlIgnoreCase(dname, "suffix")) {
                    rule.suffix = CssCounterStyleRule.unquote(dval);
                    rule.has_suffix = true;
                } else if (std.ascii.eqlIgnoreCase(dname, "symbols")) {
                    rule.symbols = dval;
                }
            }
        }
        return rule;
    }
}

pub enum SupportsEvalState: u8 {
    True = 0,
    False = 1,
    Invalid = 2,
}

fn cssIsWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

fn cssSkipWs(s: []const u8, pos: *usize) {
    while (pos.* < s.len && cssIsWs(s[pos.*])) : (pos.* += 1) {}
}

fn cssIsIdentChar(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '-' || c == '_' || c >= 0x80;
}

fn cssIsValidPropIdent(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    while (i < s.len) {
        if (s[i] == '\\') {
            if (i + 1 >= s.len) return false;
            const next = s[i + 1];
            if (next == '\n' || next == '\r' || next == 0x0C) return false;
            i += 1;
            const is_hex = (next >= '0' && next <= '9') || (next >= 'a' && next <= 'f') || (next >= 'A' && next <= 'F');
            if (is_hex) {
                let digits: usize = 0;
                while (i < s.len && digits < 6) : (digits += 1) {
                    const h = s[i];
                    if (!((h >= '0' && h <= '9') || (h >= 'a' && h <= 'f') || (h >= 'A' && h <= 'F'))) break;
                    i += 1;
                }
                if (i < s.len && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) {
                    i += 1;
                }
            } else {
                i += 1;
            }
            continue;
        }
        if (!cssIsIdentChar(s[i])) return false;
        i += 1;
    }
    return true;
}

fn cssFindMatchingParen(s: []const u8, open_idx: usize): usize? {
    if (open_idx >= s.len || s[open_idx] != '(') return null;
    let depth: usize = 0;
    let in_quote: u8 = 0;
    let i = open_idx;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (in_quote != 0) {
            if (c == '\\' && i + 1 < s.len) {
                i += 1;
                continue;
            }
            if (c == in_quote) in_quote = 0;
            continue;
        }
        if (c == '"' || c == '\'') {
            in_quote = c;
        } else if (c == '(') {
            depth += 1;
        } else if (c == ')') {
            if (depth == 0) return null;
            depth -= 1;
            if (depth == 0) return i;
        }
    }
    return null;
}

fn cssFindTopLevelColon(s: []const u8): usize? {
    let p_depth: usize = 0;
    let b_depth: usize = 0;
    let in_quote: u8 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (in_quote != 0) {
            if (c == '\\' && i + 1 < s.len) {
                i += 1;
                continue;
            }
            if (c == in_quote) in_quote = 0;
            continue;
        }
        if (c == '"' || c == '\'') {
            in_quote = c;
        } else if (c == '(') {
            p_depth += 1;
        } else if (c == ')' && p_depth > 0) {
            p_depth -= 1;
        } else if (c == '[') {
            b_depth += 1;
        } else if (c == ']' && b_depth > 0) {
            b_depth -= 1;
        } else if (c == ':' && p_depth == 0 && b_depth == 0) {
            return i;
        }
    }
    return null;
}

fn cssConsumeSupportsKw(s: []const u8, pos: *usize, kw: []const u8): bool {
    const start = pos.*;
    if (start + kw.len > s.len) return false;
    if (!std.ascii.eqlIgnoreCase(s[start .. start + kw.len], kw)) return false;
    if (start + kw.len >= s.len) return false;
    // CSS Conditional Rules: `not`, `and`, `or` must be followed by whitespace (never `(` or ident chars).
    if (!cssIsWs(s[start + kw.len])) return false;
    pos.* = start + kw.len;
    return true;
}

fn cssStartsWithSupportsKw(s: []const u8, kw: []const u8): bool {
    if (s.len <= kw.len) return false;
    if (!std.ascii.eqlIgnoreCase(s[0..kw.len], kw)) return false;
    return cssIsWs(s[kw.len]);
}

fn cssIsKnownCssProperty(name: []const u8): bool {
    const known: []const []const u8 = [
        "accent-color", "align-content", "align-items", "align-self", "all",
        "animation", "animation-delay", "animation-direction", "animation-duration",
        "animation-fill-mode", "animation-iteration-count", "animation-name",
        "animation-play-state", "animation-timing-function", "appearance",
        "aspect-ratio", "backdrop-filter", "backface-visibility", "background",
        "background-attachment", "background-blend-mode", "background-clip",
        "background-color", "background-image", "background-origin",
        "background-position", "background-repeat", "background-size",
        "block-size", "border", "border-block", "border-block-color",
        "border-block-end", "border-block-start", "border-block-style",
        "border-block-width", "border-bottom", "border-bottom-color",
        "border-bottom-left-radius", "border-bottom-right-radius",
        "border-bottom-style", "border-bottom-width", "border-collapse",
        "border-color", "border-image", "border-inline", "border-inline-color",
        "border-inline-end", "border-inline-start", "border-inline-style",
        "border-inline-width", "border-left", "border-left-color",
        "border-left-style", "border-left-width", "border-radius",
        "border-right", "border-right-color", "border-right-style",
        "border-right-width", "border-spacing", "border-style", "border-top",
        "border-top-color", "border-top-left-radius", "border-top-right-radius",
        "border-top-style", "border-top-width", "border-width", "bottom",
        "box-decoration-break", "box-orient", "box-shadow", "box-sizing",
        "break-after", "break-before", "break-inside", "caption-side",
        "caret-color", "clear", "clip", "clip-path", "color", "color-scheme",
        "column-count", "column-gap", "column-rule", "column-width", "columns",
        "contain", "container", "container-name", "container-type", "content",
        "content-visibility", "corner-shape", "counter-increment",
        "counter-reset", "counter-set", "css-float", "cssfloat", "cursor",
        "direction", "display", "empty-cells", "fill", "filter", "flex",
        "flex-basis", "flex-direction", "flex-flow", "flex-grow",
        "flex-shrink", "flex-wrap", "float", "font", "font-family",
        "font-feature-settings", "font-size", "font-stretch", "font-style",
        "font-variant", "font-weight", "gap", "grid", "grid-area",
        "grid-auto-columns", "grid-auto-flow", "grid-auto-rows", "grid-column",
        "grid-column-end", "grid-column-gap", "grid-column-start", "grid-gap",
        "grid-row", "grid-row-end", "grid-row-gap", "grid-row-start",
        "grid-template", "grid-template-areas", "grid-template-columns",
        "grid-template-rows", "height", "hyphens", "image-rendering",
        "inline-size", "inset", "inset-block", "inset-block-end",
        "inset-block-start", "inset-inline", "inset-inline-end",
        "inset-inline-start", "isolation", "justify-content", "justify-items",
        "justify-self", "left", "letter-spacing", "line-clamp", "line-height",
        "list-style", "list-style-image", "list-style-position",
        "list-style-type", "margin", "margin-block", "margin-block-end",
        "margin-block-start", "margin-bottom", "margin-inline",
        "margin-inline-end", "margin-inline-start", "margin-left",
        "margin-right", "margin-top", "mask", "max-block-size", "max-height",
        "max-inline-size", "max-width", "min-block-size", "min-height",
        "min-inline-size", "min-width", "mix-blend-mode", "object-fit",
        "object-position", "object-view-box", "opacity", "order", "orphans",
        "outline", "outline-color", "outline-offset", "outline-style",
        "outline-width", "overflow", "overflow-block", "overflow-inline",
        "overflow-wrap", "overflow-x", "overflow-y", "padding", "padding-block",
        "padding-block-end", "padding-block-start", "padding-bottom",
        "padding-inline", "padding-inline-end", "padding-inline-start",
        "padding-left", "padding-right", "padding-top", "page-break-after",
        "page-break-before", "page-break-inside", "perspective", "place-content",
        "place-items", "place-self", "pointer-events", "position", "quotes",
        "resize", "right", "rotate", "row-gap", "scale", "scroll-behavior",
        "stroke", "stroke-width", "tab-size", "table-layout", "text-align",
        "text-decoration", "text-decoration-color", "text-decoration-line",
        "text-decoration-style", "text-decoration-thickness", "text-fill-color",
        "text-indent", "text-orientation", "text-overflow", "text-shadow", "text-transform",
        "text-underline-offset", "top", "transform", "transform-origin",
        "transform-style", "transition", "transition-delay",
        "transition-duration", "transition-property",
        "transition-timing-function", "translate", "unicode-bidi",
        "user-select", "vertical-align", "visibility", "white-space", "widows",
        "width", "will-change", "word-break", "word-spacing", "word-wrap",
        "writing-mode", "z-index", "zoom",
        "-webkit-align-items", "-webkit-appearance", "-webkit-background-clip",
        "-webkit-border-radius", "-webkit-box-orient", "-webkit-box-sizing",
        "-webkit-flex", "-webkit-flex-basis", "-webkit-flex-direction",
        "-webkit-flex-grow", "-webkit-flex-shrink", "-webkit-flex-wrap",
        "-webkit-justify-content", "-webkit-line-clamp", "-webkit-opacity",
        "-webkit-text-fill-color", "-webkit-transform", "-webkit-user-select",
    ];
    for (p of known) {
        if (std.ascii.eqlIgnoreCase(name, p)) return true;
    }
    return false;
}

fn cssIsKnownCssFunction(name: []const u8): bool {
    const funcs: []const []const u8 = [
        "abs", "acos", "anchor", "anchor-size", "asin", "atan", "atan2", "attr",
        "blur", "brightness", "calc", "circle", "clamp", "color", "color-mix",
        "conic-gradient", "contrast", "cos", "counter", "counters", "cross-fade",
        "cubic-bezier", "drop-shadow", "ellipse", "env", "exp", "fit-content",
        "format", "grayscale", "hsl", "hsla", "hue-rotate", "hwb", "hypot",
        "image-set", "inset", "invert", "lab", "lch", "light-dark", "linear",
        "linear-gradient", "local", "log", "matrix", "matrix3d", "max", "min",
        "minmax", "mod", "oklab", "oklch", "opacity", "paint", "path",
        "perspective", "polygon", "pow", "radial-gradient", "ray", "rect", "rem",
        "repeat", "repeating-conic-gradient", "repeating-linear-gradient",
        "repeating-radial-gradient", "rgb", "rgba", "rotate", "rotate3d",
        "rotatex", "rotatey", "rotatez", "round", "saturate", "scale", "scale3d",
        "scalex", "scaley", "scalez", "sepia", "shape", "sign", "sin", "skew",
        "skewx", "skewy", "sqrt", "steps", "symbols", "tan", "translate",
        "translate3d", "translatex", "translatey", "translatez", "url", "var",
        "xywh",
    ];
    for (f of funcs) {
        if (std.ascii.eqlIgnoreCase(name, f)) return true;
    }
    return false;
}

fn cssContainsNsPrefix(prefix: []const u8, ns_prefixes: []const []const u8): bool {
    for (ns of ns_prefixes) {
        if (std.mem.eql(u8, ns, prefix)) return true;
    }
    return false;
}

fn cssHasAttrWithUndeclaredNs(val: []const u8, ns_prefixes: []const []const u8): bool {
    let i: usize = 0;
    let in_quote: u8 = 0;
    while (i < val.len) : (i += 1) {
        const c = val[i];
        if (in_quote != 0) {
            if (c == '\\' && i + 1 < val.len) { i += 1; continue; }
            if (c == in_quote) in_quote = 0;
            continue;
        }
        if (c == '"' || c == '\'') { in_quote = c; continue; }
        if (i + 5 <= val.len && std.ascii.startsWithIgnoreCase(val[i..], "attr(")) {
            if (i == 0 || !cssIsIdentChar(val[i - 1])) {
                if (close_p := cssFindMatchingParen(val, i + 4)) {
                    const inner = std.mem.trim(u8, val[i + 5 .. close_p], " \t\r\n");
                    if (bar := std.mem.indexOfScalar(u8, inner, '|')) {
                        const pfx = std.mem.trim(u8, inner[0..bar], " \t\r\n");
                        if (pfx.len > 0 && !std.mem.eql(u8, pfx, "*")) {
                            if (!cssContainsNsPrefix(pfx, ns_prefixes)) return true;
                        }
                    }
                    i = close_p;
                    continue;
                }
            }
        }
    }
    return false;
}

fn cssHasInvalidValueTokens(val: []const u8): bool {
    let p_depth: usize = 0;
    let b_depth: usize = 0;
    let in_quote: u8 = 0;
    let i: usize = 0;
    while (i < val.len) : (i += 1) {
        const c = val[i];
        if (in_quote != 0) {
            if (c == '\\' && i + 1 < val.len) { i += 1; continue; }
            if (c == in_quote) in_quote = 0;
            continue;
        }
        if (c == '"' || c == '\'') {
            in_quote = c;
            continue;
        }
        if (c == '(') {
            // Check function name immediately preceding `(`
            if (i > 0 && cssIsIdentChar(val[i - 1])) {
                let fn_start = i;
                while (fn_start > 0 && cssIsIdentChar(val[fn_start - 1])) : (fn_start -= 1) {}
                const fn_name = val[fn_start..i];
                if (!cssIsKnownCssFunction(fn_name)) return true;
            }
            p_depth += 1;
        } else if (c == ')') {
            if (p_depth == 0) return true;
            p_depth -= 1;
        } else if (c == '[') {
            b_depth += 1;
        } else if (c == ']') {
            if (b_depth == 0) return true;
            b_depth -= 1;
        } else if (p_depth == 0 && b_depth == 0) {
            if (c == ':' || c == '!' || c == ';' || c == '{' || c == '}') return true;
        }
    }
    return in_quote != 0 || p_depth != 0 || b_depth != 0;
}

pub fn cssEvalSupportsDecl(p_name: []const u8, p_val_raw: []const u8, ns_prefixes: []const []const u8): bool {
    let p_val = std.mem.trim(u8, p_val_raw, " \t\r\n");
    if (p_val.len >= 10 && std.ascii.endsWithIgnoreCase(p_val, "important")) {
        if (bang := std.mem.lastIndexOfScalar(u8, p_val, '!')) {
            const after_bang = std.mem.trim(u8, p_val[bang + 1 ..], " \t\r\n");
            if (std.ascii.eqlIgnoreCase(after_bang, "important")) {
                p_val = std.mem.trim(u8, p_val[0..bang], " \t\r\n");
            }
        }
    }
    let name_unesc_buf: [128]u8 = undefined;
    const eff_name = if (std.mem.indexOfScalar(u8, p_name, '\\') != null)
        ComputedStyle.unescapeCssIdentBuf(p_name, &name_unesc_buf)
    else
        p_name;
    if (std.mem.eql(u8, eff_name, "--")) return false;
    if (std.mem.startsWith(u8, eff_name, "--") && eff_name.len > 2) {
        return ComputedStyle.isValidDeclValueInner(p_val, true);
    }
    if (std.ascii.startsWithIgnoreCase(eff_name, "var-") ||
        std.ascii.eqlIgnoreCase(eff_name, "user-modify") ||
        std.ascii.eqlIgnoreCase(eff_name, "-webkit-user-modify") ||
        std.ascii.eqlIgnoreCase(eff_name, "-moz-user-modify"))
    {
        return false;
    }
    if (p_val.len == 0) return false;
    if (!cssIsKnownCssProperty(eff_name)) return false;
    if (ComputedStyle.hasVarCallIgnoreCase(p_val)) {
        if (cssHasAttrWithUndeclaredNs(p_val, ns_prefixes)) return false;
        return ComputedStyle.isValidDeclValueInner(p_val, false);
    }
    if (cssHasInvalidValueTokens(p_val)) return false;
    if (cssHasAttrWithUndeclaredNs(p_val, ns_prefixes)) return false;
    return ComputedStyle.isValidCustomPropValue(p_val);
}

fn cssHasUndeclaredSelectorNs(sel: []const u8, ns_prefixes: []const []const u8): bool {
    let in_quote: u8 = 0;
    let b_depth: usize = 0;
    let i: usize = 0;
    while (i < sel.len) : (i += 1) {
        const c = sel[i];
        if (in_quote != 0) {
            if (c == '\\' && i + 1 < sel.len) { i += 1; continue; }
            if (c == in_quote) in_quote = 0;
            continue;
        }
        if (c == '"' || c == '\'') { in_quote = c; continue; }
        if (c == '[') { b_depth += 1; continue; }
        if (c == ']' && b_depth > 0) { b_depth -= 1; continue; }
        if (b_depth > 0) continue;
        if (c == '|') {
            if (i + 1 < sel.len && (sel[i + 1] == '=' || sel[i + 1] == '|')) {
                i += 1;
                continue;
            }
            if (i > 0 && cssIsIdentChar(sel[i - 1])) {
                let p_start = i;
                while (p_start > 0 && cssIsIdentChar(sel[p_start - 1])) : (p_start -= 1) {}
                const pfx = sel[p_start..i];
                if (!std.mem.eql(u8, pfx, "*")) {
                    if (!cssContainsNsPrefix(pfx, ns_prefixes)) return true;
                }
            }
        }
    }
    return false;
}

fn cssIsKnownPseudoElement(name: []const u8): bool {
    const list: []const []const u8 = [
        "before", "after", "first-line", "first-letter", "marker",
        "selection", "placeholder", "backdrop", "file-selector-button",
        "part", "slotted", "details-content", "-webkit-scrollbar",
    ];
    for (p of list) {
        if (std.ascii.eqlIgnoreCase(name, p)) return true;
    }
    return false;
}

fn cssIsKnownPseudoClass(name: []const u8): bool {
    const list: []const []const u8 = [
        "hover", "active", "focus", "focus-within", "focus-visible",
        "visited", "link", "any-link", "target", "root", "empty",
        "first-child", "last-child", "only-child", "first-of-type",
        "last-of-type", "only-of-type", "nth-child", "nth-last-child",
        "nth-of-type", "nth-last-of-type", "not", "is", "where", "has",
        "lang", "dir", "enabled", "disabled", "checked", "indeterminate",
        "default", "valid", "invalid", "in-range", "out-of-range",
        "required", "optional", "read-only", "read-write",
        "placeholder-shown", "autofill", "defined", "scope", "host",
        "host-context", "fullscreen", "modal", "open", "popover-open",
        "user-valid", "user-invalid", "before", "after", "first-line",
        "first-letter",
    ];
    for (p of list) {
        if (std.ascii.eqlIgnoreCase(name, p)) return true;
    }
    return false;
}

fn cssValidateSupportsSelector(sel_in: []const u8, ns_prefixes: []const []const u8): bool {
    const sel = std.mem.trim(u8, sel_in, " \t\r\n");
    if (sel.len == 0) return false;
    if (cssHasUndeclaredSelectorNs(sel, ns_prefixes)) return false;

    let p_depth: usize = 0;
    let b_depth: usize = 0;
    let in_quote: u8 = 0;
    let i: usize = 0;
    while (i < sel.len) : (i += 1) {
        const c = sel[i];
        if (in_quote != 0) {
            if (c == '\\' && i + 1 < sel.len) { i += 1; continue; }
            if (c == in_quote) in_quote = 0;
            continue;
        }
        if (c == '"' || c == '\'') { in_quote = c; continue; }
        if (c == '(') { p_depth += 1; continue; }
        if (c == ')') {
            if (p_depth == 0) return false;
            p_depth -= 1;
            continue;
        }
        if (c == '[') { b_depth += 1; continue; }
        if (c == ']') {
            if (b_depth == 0) return false;
            b_depth -= 1;
            continue;
        }
        if (c == ',' && p_depth == 0 && b_depth == 0) return false;
        if (c == ':' && b_depth == 0) {
            let is_elem = false;
            let name_start = i + 1;
            if (name_start < sel.len && sel[name_start] == ':') {
                is_elem = true;
                name_start += 1;
            }
            let name_end = name_start;
            while (name_end < sel.len && cssIsIdentChar(sel[name_end])) : (name_end += 1) {}
            if (name_end == name_start) return false;
            const pname = sel[name_start..name_end];
            if (is_elem) {
                if (!cssIsKnownPseudoElement(pname)) return false;
            } else {
                if (!cssIsKnownPseudoClass(pname)) return false;
            }
            i = name_end - 1;
        }
    }
    if (in_quote != 0 || p_depth != 0 || b_depth != 0) return false;
    return SelectorList.parse(sel).count == 1;
}

fn cssEvalSupportsInParens(s: []const u8, pos: *usize, ns_prefixes: []const []const u8): SupportsEvalState {
    cssSkipWs(s, pos);
    if (pos.* >= s.len) return SupportsEvalState.Invalid;

    // `selector(...)`
    if (pos.* + 9 <= s.len && std.ascii.startsWithIgnoreCase(s[pos.*..], "selector(")) {
        const open_p = pos.* + 8;
        const close_p = cssFindMatchingParen(s, open_p) ?? return SupportsEvalState.Invalid;
        const inner = std.mem.trim(u8, s[open_p + 1 .. close_p], " \t\r\n");
        pos.* = close_p + 1;
        if (inner.len == 0) return SupportsEvalState.Invalid;
        return if (cssValidateSupportsSelector(inner, ns_prefixes)) SupportsEvalState.True else SupportsEvalState.False;
    }

    // `named-feature(...)` (CSS Conditional 5 / single-axis-scroll-container)
    if (pos.* + 14 <= s.len && std.ascii.startsWithIgnoreCase(s[pos.*..], "named-feature(")) {
        const open_p = pos.* + 13;
        const close_p = cssFindMatchingParen(s, open_p) ?? return SupportsEvalState.Invalid;
        const inner = std.mem.trim(u8, s[open_p + 1 .. close_p], " \t\r\n");
        pos.* = close_p + 1;
        if (inner.len == 0) return SupportsEvalState.Invalid;
        if (std.ascii.eqlIgnoreCase(inner, "single-axis-scroll-container")) {
            return SupportsEvalState.True;
        }
        return SupportsEvalState.False;
    }

    // `(` ... `)`
    if (s[pos.*] == '(') {
        const open_p = pos.*;
        const close_p = cssFindMatchingParen(s, open_p) ?? return SupportsEvalState.Invalid;
        const inner = std.mem.trim(u8, s[open_p + 1 .. close_p], " \t\r\n");
        pos.* = close_p + 1;
        if (inner.len == 0) return SupportsEvalState.Invalid;

        // Nested supports-condition: `(not ...)`, `((...) ...)`, `(selector(...) ...)`
        if (cssStartsWithSupportsKw(inner, "not") || inner[0] == '(' ||
            (inner.len >= 9 && std.ascii.startsWithIgnoreCase(inner, "selector(")) ||
            (inner.len >= 14 && std.ascii.startsWithIgnoreCase(inner, "named-feature(")))
        {
            let sub_pos: usize = 0;
            const sub_res = cssEvalSupportsCond(inner, &sub_pos, ns_prefixes);
            cssSkipWs(inner, &sub_pos);
            if (sub_res != SupportsEvalState.Invalid && sub_pos == inner.len) {
                return sub_res;
            }
            return SupportsEvalState.Invalid;
        }

        // Declaration: `(prop: value)`
        if (colon := cssFindTopLevelColon(inner)) {
            const prop = std.mem.trim(u8, inner[0..colon], " \t\r\n");
            const raw_val = inner[colon + 1 ..];
            if (cssIsValidPropIdent(prop)) {
                return if (cssEvalSupportsDecl(prop, raw_val, ns_prefixes)) SupportsEvalState.True else SupportsEvalState.False;
            }
        }

        // General-enclosed `(...)`: valid syntax, evaluates to false unless it contains illegal top-level tokens
        return SupportsEvalState.False;
    }

    // General-enclosed function `ident(...)` (including `not(...)` / `or(...)` / `and(...)`)
    const ident_start = pos.*;
    while (pos.* < s.len && cssIsIdentChar(s[pos.*])) : (pos.* += 1) {}
    if (pos.* > ident_start && pos.* < s.len && s[pos.*] == '(') {
        const close_p = cssFindMatchingParen(s, pos.*) ?? return SupportsEvalState.Invalid;
        pos.* = close_p + 1;
        return SupportsEvalState.False;
    }

    return SupportsEvalState.Invalid;
}

fn cssEvalSupportsCond(s: []const u8, pos: *usize, ns_prefixes: []const []const u8): SupportsEvalState {
    cssSkipWs(s, pos);
    if (cssConsumeSupportsKw(s, pos, "not")) {
        cssSkipWs(s, pos);
        const child = cssEvalSupportsInParens(s, pos, ns_prefixes);
        return switch (child) {
            .True => SupportsEvalState.False,
            .False => SupportsEvalState.True,
            .Invalid => SupportsEvalState.Invalid,
        };
    }

    const first = cssEvalSupportsInParens(s, pos, ns_prefixes);
    if (first == SupportsEvalState.Invalid) return SupportsEvalState.Invalid;

    let op: u8 = 0; // 0=none, 1=and, 2=or
    let acc: bool = (first == SupportsEvalState.True);

    while (true) {
        const saved = pos.*;
        cssSkipWs(s, pos);
        let cur_op: u8 = 0;
        if (cssConsumeSupportsKw(s, pos, "and")) {
            cur_op = 1;
        } else if (cssConsumeSupportsKw(s, pos, "or")) {
            cur_op = 2;
        } else {
            pos.* = saved;
            break;
        }
        if (op != 0 && op != cur_op) return SupportsEvalState.Invalid;
        op = cur_op;
        cssSkipWs(s, pos);
        const rhs = cssEvalSupportsInParens(s, pos, ns_prefixes);
        if (rhs == SupportsEvalState.Invalid) return SupportsEvalState.Invalid;
        const rhs_b = (rhs == SupportsEvalState.True);
        if (op == 1) {
            acc = acc && rhs_b;
        } else {
            acc = acc || rhs_b;
        }
    }

    return if (acc) SupportsEvalState.True else SupportsEvalState.False;
}

pub fn cssEvalSupports(cond_raw: []const u8, ns_prefixes: []const []const u8): bool {
    let s = std.mem.trim(u8, cond_raw, " \t\r\n");
    if (s.len >= 9 && std.ascii.startsWithIgnoreCase(s, "@supports")) {
        if (s.len == 9 || cssIsWs(s[9]) || s[9] == '(') {
            s = std.mem.trim(u8, s[9..], " \t\r\n");
        }
    }
    if (s.len == 0) return false;
    let pos: usize = 0;
    const res = cssEvalSupportsCond(s, &pos, ns_prefixes);
    cssSkipWs(s, &pos);
    if (res == SupportsEvalState.Invalid || pos != s.len) return false;
    return res == SupportsEvalState.True;
}

@tls let g_nested_sel_pool: [65536]u8 = [0; 65536];
@tls let g_nested_sel_pos: usize = 0;

fn cssAppendBytes(dst: []u8, pos: *usize, src: []const u8): bool {
    if (pos.* + src.len > dst.len) return false;
    if (src.len > 0) {
        @memcpy(dst[pos.* .. pos.* + src.len], src);
        pos.* += src.len;
    }
    return true;
}

fn cssExpandNestedSelector(parent_sel: []const u8, child_sel: []const u8): []const u8 {
    const parent_trim = std.mem.trim(u8, parent_sel, " \t\r\n");
    const child_trim = std.mem.trim(u8, child_sel, " \t\r\n");
    if (parent_trim.len == 0 || child_trim.len == 0) return child_trim;

    let tmp: [2048]u8 = [0; 2048];
    let out_pos: usize = 0;
    let first_part = true;

    let i: usize = 0;
    let part_start: usize = 0;
    let p_depth: usize = 0;
    let b_depth: usize = 0;
    let in_q: u8 = 0;

    while (i <= child_trim.len) {
        let is_split = false;
        if (i == child_trim.len) {
            is_split = true;
        } else {
            const c = child_trim[i];
            if (in_q != 0) {
                if (c == '\\' && i + 1 < child_trim.len) {
                    i += 2;
                    continue;
                }
                if (c == in_q) in_q = 0;
            } else {
                if (c == '"' || c == '\'') { in_q = c; }
                else if (c == '(') { p_depth += 1; }
                else if (c == ')' && p_depth > 0) { p_depth -= 1; }
                else if (c == '[') { b_depth += 1; }
                else if (c == ']' && b_depth > 0) { b_depth -= 1; }
                else if (c == ',' && p_depth == 0 && b_depth == 0) { is_split = true; }
            }
        }
        if (is_split) {
            const part = std.mem.trim(u8, child_trim[part_start..i], " \t\r\n");
            if (part.len > 0) {
                if (!first_part) {
                    if (!cssAppendBytes(tmp[0..], &out_pos, ", ")) return child_trim;
                }
                first_part = false;

                // Detect whether `part` contains an unquoted '&'
                let has_amp = false;
                let k: usize = 0;
                let qk: u8 = 0;
                while (k < part.len) : (k += 1) {
                    const ch = part[k];
                    if (qk != 0) {
                        if (ch == '\\' && k + 1 < part.len) { k += 1; continue; }
                        if (ch == qk) qk = 0;
                    } else {
                        if (ch == '"' || ch == '\'') { qk = ch; }
                        else if (ch == '&') { has_amp = true; break; }
                    }
                }

                if (has_amp) {
                    let j: usize = 0;
                    let qj: u8 = 0;
                    while (j < part.len) : (j += 1) {
                        const ch = part[j];
                        if (qj != 0) {
                            if (!cssAppendBytes(tmp[0..], &out_pos, part[j .. j + 1])) return child_trim;
                            if (ch == '\\' && j + 1 < part.len) {
                                j += 1;
                                if (!cssAppendBytes(tmp[0..], &out_pos, part[j .. j + 1])) return child_trim;
                                continue;
                            }
                            if (ch == qj) qj = 0;
                        } else {
                            if (ch == '"' || ch == '\'') {
                                qj = ch;
                                if (!cssAppendBytes(tmp[0..], &out_pos, part[j .. j + 1])) return child_trim;
                            } else if (ch == '&') {
                                if (!cssAppendBytes(tmp[0..], &out_pos, ":is(")) return child_trim;
                                if (!cssAppendBytes(tmp[0..], &out_pos, parent_trim)) return child_trim;
                                if (!cssAppendBytes(tmp[0..], &out_pos, ")")) return child_trim;
                            } else {
                                if (!cssAppendBytes(tmp[0..], &out_pos, part[j .. j + 1])) return child_trim;
                            }
                        }
                    }
                } else {
                    if (!cssAppendBytes(tmp[0..], &out_pos, ":is(")) return child_trim;
                    if (!cssAppendBytes(tmp[0..], &out_pos, parent_trim)) return child_trim;
                    if (!cssAppendBytes(tmp[0..], &out_pos, ") ")) return child_trim;
                    if (!cssAppendBytes(tmp[0..], &out_pos, part)) return child_trim;
                }
            }
            part_start = i + 1;
        }
        i += 1;
    }

    if (out_pos == 0) return child_trim;
    if (g_nested_sel_pos + out_pos > g_nested_sel_pool.len) {
        return child_trim;
    }
    const start = g_nested_sel_pos;
    @memcpy(g_nested_sel_pool[start .. start + out_pos], tmp[0..out_pos]);
    g_nested_sel_pos += out_pos;
    return g_nested_sel_pool[start .. start + out_pos];
}

pub const MAX_SHEET_RULES: usize = 512;

pub struct KeyframeStop {
    offset: f32 = 0.0;
    properties: [16]CssProperty = [CssProperty{}; 16];
    prop_count: usize = 0;
}

pub struct KeyframesRuleEntry {
    name: []const u8 = "";
    layer_order: u16 = UNLAYERED_ORDER;
    stops: [12]KeyframeStop = [KeyframeStop{}; 12];
    stop_count: usize = 0;
}

pub struct StyleSheet {
    rules: [512]StyleRuleEntry = [StyleRuleEntry{}; 512];
    rule_count: usize = 0;
    container_rules: [64]ContainerRuleEntry = [ContainerRuleEntry{}; 64];
    container_rule_count: usize = 0;
    font_faces: [16]CssFontFaceRule = [CssFontFaceRule{}; 16];
    font_face_count: usize = 0;
    counter_styles: [16]CssCounterStyleRule = [CssCounterStyleRule{}; 16];
    counter_style_count: usize = 0;
    property_rules: [16]CssPropertyRule = [CssPropertyRule{}; 16];
    property_rule_count: usize = 0;
    keyframes: [16]KeyframesRuleEntry = [KeyframesRuleEntry{}; 16];
    keyframe_count: usize = 0;
    layers: [64]CascadeLayerEntry = [CascadeLayerEntry{}; 64];
    layer_count: usize = 0;
    page_margin: PageMarginRule = PageMarginRule{};
    viewport_w: f32 = 800.0;
    viewport_h: f32 = 600.0;
    is_print: bool = false;
    dpr: f32 = 1.0;

    fn findPropertyRule(name: []const u8): CssPropertyRule? {
        let i: usize = 0;
        while (i < _.property_rule_count) : (i += 1) {
            if (ComputedStyle.eqlCssCustomPropName(_.property_rules[i].name, name)) {
                return _.property_rules[i];
            }
        }
        return null;
    }

    fn isCustomPropValueValid(name: []const u8, val: []const u8): bool {
        if (_.property_rule_count == 0) return true;
        const trimmed = std.mem.trim(u8, val, " \t\r\n");
        if (isCssWideKeyword(trimmed) || ComputedStyle.hasVarCallIgnoreCase(trimmed)) return true;
        if (pr := _.findPropertyRule(name)) {
            return pr.isValidValue(trimmed);
        }
        return true;
    }

    fn appendPropertyRule(*_, rule: CssPropertyRule) {
        let i: usize = 0;
        while (i < _.property_rule_count) : (i += 1) {
            if (ComputedStyle.eqlCssCustomPropName(_.property_rules[i].name, rule.name)) {
                _.property_rules[i] = rule;
                return;
            }
        }
        if (_.property_rule_count < 16) {
            _.property_rules[_.property_rule_count] = rule;
            _.property_rule_count += 1;
        }
    }

    fn findCounterStyle(name: []const u8): CssCounterStyleRule? {
        let i: usize = 0;
        while (i < _.counter_style_count) : (i += 1) {
            if (std.mem.eql(u8, _.counter_styles[i].name, name)) {
                return _.counter_styles[i];
            }
        }
        return null;
    }

    fn resolveCounterStyleExtends(name: []const u8): ListStyleType? {
        if (lt := ListStyleType.parse(name)) return lt;
        let cur = std.mem.trim(u8, name, " \t\r\n");
        let depth: usize = 0;
        while (depth < 8) : (depth += 1) {
            if (cs := _.findCounterStyle(cur)) {
                if (cs.extends_name.len > 0) {
                    if (lt := ListStyleType.parse(cs.extends_name)) return lt;
                    cur = cs.extends_name;
                    continue;
                }
                break;
            } else {
                break;
            }
        }
        return null;
    }

    static fn supportsDeclPredicate(p_name: []const u8, p_val_raw: []const u8): bool {
        let empty_ns: [0][]const u8 = [];
        return cssEvalSupportsDecl(p_name, p_val_raw, empty_ns[0..0]);
    }

    static fn supportsSelPredicate(sel_in: []const u8): bool {
        let empty_ns: [0][]const u8 = [];
        return cssValidateSupportsSelector(sel_in, empty_ns[0..0]);
    }

    static fn evalSupportsCondition(cond_raw: []const u8): bool {
        let empty_ns: [0][]const u8 = [];
        return cssEvalSupports(cond_raw, empty_ns[0..0]);
    }

    static fn evalSupportsConditionWithNs(cond_raw: []const u8, ns_prefixes: []const []const u8): bool {
        return cssEvalSupports(cond_raw, ns_prefixes);
    }

    static fn evalMediaPrelude(r: *const CssRule, viewport_w: f32, is_dark: bool): bool {
        return StyleSheet.evalMediaPreludeWithMediaAndDpr(r, viewport_w, is_dark, false, 1.0);
    }

    static fn evalMediaPreludeWithMedia(r: *const CssRule, viewport_w: f32, is_dark: bool, is_print: bool): bool {
        return StyleSheet.evalMediaPreludeWithMediaAndDpr(r, viewport_w, is_dark, is_print, 1.0);
    }

    static fn parseResolutionDpr(val_raw: []const u8): f32? {
        let s = std.mem.trim(u8, val_raw, " \t\r\n");
        if (s.len == 0) return null;
        let num_end: usize = 0;
        while (num_end < s.len && ((s[num_end] >= '0' && s[num_end] <= '9') || s[num_end] == '.')) : (num_end += 1) {}
        if (num_end == 0) return null;
        const num = std.fmt.parseFloat(f32, s[0..num_end]) catch return null;
        const unit = std.mem.trim(u8, s[num_end..], " \t\r\n");
        if (unit.len == 0 || std.ascii.eqlIgnoreCase(unit, "dppx") || std.ascii.eqlIgnoreCase(unit, "x")) return num;
        if (std.ascii.eqlIgnoreCase(unit, "dpi")) return num / 96.0;
        if (std.ascii.eqlIgnoreCase(unit, "dpcm")) return (num * 2.54) / 96.0;
        return null;
    }

    static fn evalResolutionMediaCond(cond: []const u8, dpr: f32): bool? {
        const lpos = std.mem.indexOfScalar(u8, cond, '(') orelse return null;
        const rpos = std.mem.indexOfScalarPos(u8, cond, lpos + 1, ')') orelse return null;
        if (std.mem.indexOfScalarPos(u8, cond, rpos + 1, '(') != null) return null;
        const inner = std.mem.trim(u8, cond[lpos + 1 .. rpos], " \t\r\n");
        const colon = std.mem.indexOfScalar(u8, inner, ':') orelse return null;
        const feat = std.mem.trim(u8, inner[0..colon], " \t\r\n");
        const val = std.mem.trim(u8, inner[colon + 1 ..], " \t\r\n");
        if (std.ascii.eqlIgnoreCase(feat, "min-resolution") ||
            std.ascii.eqlIgnoreCase(feat, "-webkit-min-device-pixel-ratio") ||
            std.ascii.eqlIgnoreCase(feat, "min-device-pixel-ratio"))
        {
            const target = StyleSheet.parseResolutionDpr(val) orelse return false;
            return dpr >= target;
        }
        if (std.ascii.eqlIgnoreCase(feat, "max-resolution") ||
            std.ascii.eqlIgnoreCase(feat, "-webkit-max-device-pixel-ratio") ||
            std.ascii.eqlIgnoreCase(feat, "max-device-pixel-ratio"))
        {
            const target = StyleSheet.parseResolutionDpr(val) orelse return false;
            return dpr <= target;
        }
        if (std.ascii.eqlIgnoreCase(feat, "resolution") ||
            std.ascii.eqlIgnoreCase(feat, "-webkit-device-pixel-ratio") ||
            std.ascii.eqlIgnoreCase(feat, "device-pixel-ratio"))
        {
            const target = StyleSheet.parseResolutionDpr(val) orelse return false;
            return @abs(dpr - target) < 0.001;
        }
        return null;
    }

    static fn evalMediaCalcExpr(expr_raw: []const u8, vw: f64, vh: f64): f64? {
        let s = std.mem.trim(u8, expr_raw, " \t\r\n");
        if (s.len == 0) return null;
        while (s.len >= 2 && s[0] == '(' && s[s.len - 1] == ')') {
            let depth: i32 = 0;
            let wraps = true;
            let i: usize = 0;
            while (i < s.len) : (i += 1) {
                if (s[i] == '(') depth += 1
                else if (s[i] == ')') {
                    depth -= 1;
                    if (depth == 0 && i + 1 < s.len) {
                        wraps = false;
                        break;
                    }
                }
            }
            if (!wraps) break;
            s = std.mem.trim(u8, s[1 .. s.len - 1], " \t\r\n");
        }
        if (s.len >= 5 && std.ascii.startsWithIgnoreCase(s, "calc(") && s[s.len - 1] == ')') {
            return StyleSheet.evalMediaCalcExpr(s[5 .. s.len - 1], vw, vh);
        }
        let depth: i32 = 0;
        let i: usize = s.len;
        while (i > 0) {
            i -= 1;
            const c = s[i];
            if (c == ')') depth += 1
            else if (c == '(') depth -= 1
            else if (depth == 0 && (c == '+' || c == '-') && i > 0 && cssIsWs(s[i - 1]) && i + 1 < s.len && cssIsWs(s[i + 1])) {
                const lhs = StyleSheet.evalMediaCalcExpr(s[0..i], vw, vh) ?? return null;
                const rhs = StyleSheet.evalMediaCalcExpr(s[i + 1 ..], vw, vh) ?? return null;
                return if (c == '+') lhs + rhs else lhs - rhs;
            }
        }
        depth = 0;
        i = s.len;
        while (i > 0) {
            i -= 1;
            const c = s[i];
            if (c == ')') depth += 1
            else if (c == '(') depth -= 1
            else if (depth == 0 && (c == '*' || c == '/') && i > 0 && i + 1 < s.len) {
                const lhs = StyleSheet.evalMediaCalcExpr(s[0..i], vw, vh) ?? return null;
                const rhs = StyleSheet.evalMediaCalcExpr(s[i + 1 ..], vw, vh) ?? return null;
                if (c == '*') return lhs * rhs;
                if (rhs == 0.0) return null;
                return lhs / rhs;
            }
        }
        let k: usize = 0;
        if (k < s.len && (s[k] == '+' || s[k] == '-')) k += 1;
        let has_d = false;
        while (k < s.len && std.ascii.isDigit(s[k])) : (k += 1) has_d = true;
        if (k < s.len && s[k] == '.') {
            k += 1;
            while (k < s.len && std.ascii.isDigit(s[k])) : (k += 1) has_d = true;
        }
        if (!has_d) return null;
        const num = std.fmt.parseFloat(f64, s[0..k]) catch return null;
        const unit = std.mem.trim(u8, s[k..], " \t\r\n");
        if (unit.len == 0 || std.ascii.eqlIgnoreCase(unit, "px")) return num;
        if (std.ascii.eqlIgnoreCase(unit, "em") || std.ascii.eqlIgnoreCase(unit, "rem")) return num * 16.0;
        if (std.ascii.eqlIgnoreCase(unit, "pt")) return num * (96.0 / 72.0);
        if (std.ascii.eqlIgnoreCase(unit, "pc")) return num * 16.0;
        if (std.ascii.eqlIgnoreCase(unit, "in")) return num * 96.0;
        if (std.ascii.eqlIgnoreCase(unit, "cm")) return num * (96.0 / 2.54);
        if (std.ascii.eqlIgnoreCase(unit, "mm")) return num * (96.0 / 25.4);
        if (std.ascii.eqlIgnoreCase(unit, "q")) return num * (96.0 / 101.6);
        if (std.ascii.eqlIgnoreCase(unit, "ch")) return num * 8.0;
        if (std.ascii.eqlIgnoreCase(unit, "ex")) return num * 8.0;
        if (std.ascii.eqlIgnoreCase(unit, "lh") || std.ascii.eqlIgnoreCase(unit, "rlh")) return num * 19.2;
        if (vp := parseViewportLength(s)) {
            return resolveViewportUnitPx(vp.value, vp.kind, @floatCast(vw), @floatCast(vh), false);
        }
        return null;
    }

    static fn normalizeMediaPreludeBuf(cond: []const u8, vw: f64, vh: f64, out_buf: *[512]u8): []const u8 {
        let out_len: usize = 0;
        let i: usize = 0;
        while (i < cond.len) {
            if (i + 5 <= cond.len && std.ascii.startsWithIgnoreCase(cond[i..], "calc(")) {
                let j: usize = i + 5;
                let depth: i32 = 1;
                while (j < cond.len && depth > 0) : (j += 1) {
                    if (cond[j] == '(') depth += 1
                    else if (cond[j] == ')') depth -= 1;
                }
                if (depth == 0) {
                    if (px := StyleSheet.evalMediaCalcExpr(cond[i + 5 .. j - 1], vw, vh)) {
                        let tmp: [48]u8 = undefined;
                        const fs = std.fmt.bufPrint(&tmp, "{d:.4}px", .{px}) catch "";
                        if (fs.len > 0 && out_len + fs.len <= out_buf.len) {
                            @memcpy(out_buf[out_len .. out_len + fs.len], fs);
                            out_len += fs.len;
                            i = j;
                            continue;
                        }
                    }
                }
            }
            if (std.ascii.isDigit(cond[i]) || (cond[i] == '.' && i + 1 < cond.len && std.ascii.isDigit(cond[i + 1]))) {
                const prev_ok = (i == 0) || (!std.ascii.isAlphanumeric(cond[i - 1]) && cond[i - 1] != '-' && cond[i - 1] != '_');
                if (prev_ok) {
                    let j: usize = i;
                    while (j < cond.len && (std.ascii.isDigit(cond[j]) || cond[j] == '.')) : (j += 1) {}
                    const u_start = j;
                    while (j < cond.len && std.ascii.isAlphabetic(cond[j])) : (j += 1) {}
                    if (j > u_start) {
                        if (vp := parseViewportLength(cond[i..j])) {
                            const px = resolveViewportUnitPx(vp.value, vp.kind, @floatCast(vw), @floatCast(vh), false);
                            let tmp: [48]u8 = undefined;
                            const fs = std.fmt.bufPrint(&tmp, "{d:.4}px", .{px}) catch "";
                            if (fs.len > 0 && out_len + fs.len <= out_buf.len) {
                                @memcpy(out_buf[out_len .. out_len + fs.len], fs);
                                out_len += fs.len;
                                i = j;
                                continue;
                            }
                        }
                    }
                }
            }
            if (out_len < out_buf.len) {
                out_buf[out_len] = cond[i];
                out_len += 1;
            }
            i += 1;
        }
        return out_buf[0..out_len];
    }

    static fn evalMediaPreludeWithMediaAndDpr(r: *const CssRule, viewport_w: f32, is_dark: bool, is_print: bool, dpr: f32): bool {
        let cond = std.mem.trim(u8, r.prelude, " \t\r\n");
        if (cond.len >= 6 && std.ascii.startsWithIgnoreCase(cond, "@media")) {
            if (cond.len == 6 || cssIsWs(cond[6]) || cond[6] == '(') {
                cond = std.mem.trim(u8, cond[6..], " \t\r\n");
            }
        }
        if (cond.len == 0) return true;
        if (res_match := StyleSheet.evalResolutionMediaCond(cond, dpr)) {
            return res_match;
        }
        const env_h: f64 = if (viewport_w == 800.0) @as(f64, 600.0) else @as(f64, 720.0);
        let norm_buf: [512]u8 = undefined;
        const eval_cond = if (cond.len <= 480) StyleSheet.normalizeMediaPreludeBuf(cond, @as(f64, viewport_w), env_h, &norm_buf) else cond;
        if (mql := MediaQueryList.parse(eval_cond) catch null) {
            const env = MediaEnv {
                media_type: if (is_print) MediaType.print else MediaType.screen,
                width: @as(f64, viewport_w),
                height: env_h,
                color_scheme: if (is_dark) .dark else .light,
            };
            return mql.evaluate(env);
        }
        if (std.mem.indexOf(u8, cond, "aspect-ratio") != null ||
            std.mem.indexOf(u8, cond, "device-pixel-ratio") != null ||
            std.mem.indexOf(u8, cond, "resolution") != null)
        {
            return r.media.matches(@as(f64, viewport_w), is_dark);
        }
        return false;
    }

    static fn parseNamespacePrefix(prelude: []const u8): ([]const u8)? {
        const s = std.mem.trim(u8, prelude, " \t\r\n");
        if (s.len == 0) return null;
        if (s[0] == '"' || s[0] == '\'') return null;
        if (s.len >= 4 && std.ascii.startsWithIgnoreCase(s, "url(")) return null;
        let i: usize = 0;
        while (i < s.len && cssIsIdentChar(s[i])) : (i += 1) {}
        if (i == 0 || i >= s.len || !cssIsWs(s[i])) return null;
        return s[0..i];
    }

    static fn trimTrailingWsAndComments(raw: []const u8): []const u8 {
        let s = std.mem.trim(u8, raw, " \t\r\n");
        while (s.len >= 4 && s[s.len - 2] == '*' && s[s.len - 1] == '/') {
            if (open_c := std.mem.lastIndexOf(u8, s[0 .. s.len - 2], "/*")) {
                s = std.mem.trim(u8, s[0..open_c], " \t\r\n");
            } else {
                break;
            }
        }
        return s;
    }

    static fn stripTrailingImportant(raw: []const u8): ([]const u8)? {
        const s = StyleSheet.trimTrailingWsAndComments(raw);
        if (s.len < 10) return null;
        if (!std.ascii.endsWithIgnoreCase(s, "important")) return null;
        const before_kw = StyleSheet.trimTrailingWsAndComments(s[0 .. s.len - 9]);
        if (before_kw.len == 0 || before_kw[before_kw.len - 1] != '!') return null;
        return StyleSheet.trimTrailingWsAndComments(before_kw[0 .. before_kw.len - 1]);
    }

    static fn normalizeImportantProp(p: CssProperty): CssProperty? {
        if (p.important) {
            if (StyleSheet.stripTrailingImportant(p.value) != null) return null;
            return p;
        }
        if (cleaned := StyleSheet.stripTrailingImportant(p.value)) {
            if (StyleSheet.stripTrailingImportant(cleaned) != null) return null;
            return CssProperty{
                name: p.name,
                value: cleaned,
                important: true,
            };
        }
        return p;
    }

    static fn parsePropertyNormalized(raw_decl: []const u8): CssProperty? {
        if (p := CssProperty.parse(raw_decl)) {
            return StyleSheet.normalizeImportantProp(p);
        }
        return null;
    }

    static fn parseDeclsFromBody(body: []const u8, rule: *CssRule) {
        let i: usize = 0;
        let start: usize = 0;
        let p_depth: usize = 0;
        let sq_depth: usize = 0;
        let b_depth: usize = 0;
        let in_q: u8 = 0;
        while (i <= body.len && rule.prop_count < 16) {
            let is_split = false;
            if (i == body.len) {
                is_split = true;
            } else {
                const c = body[i];
                if (in_q != 0) {
                    if (c == '\\' && i + 1 < body.len) {
                        i += 2;
                        continue;
                    }
                    if (c == in_q) in_q = 0;
                } else {
                    if (i + 1 < body.len && c == '/' && body[i + 1] == '*') {
                        const was_leading = (std.mem.trim(u8, body[start..i], " \t\r\n").len == 0);
                        i += 2;
                        while (i + 1 < body.len && !(body[i] == '*' && body[i + 1] == '/')) : (i += 1) {}
                        if (i + 1 < body.len) {
                            i += 2;
                        } else {
                            i = body.len;
                        }
                        if (was_leading) start = i;
                        continue;
                    }
                    if (c == '"' || c == '\'') { in_q = c; }
                    else if (c == '(') { p_depth += 1; }
                    else if (c == ')' && p_depth > 0) { p_depth -= 1; }
                    else if (c == '[') { sq_depth += 1; }
                    else if (c == ']' && sq_depth > 0) { sq_depth -= 1; }
                    else if (c == '{') { b_depth += 1; }
                    else if (c == '}' && b_depth > 0) { b_depth -= 1; }
                    else if (c == ';' && p_depth == 0 && sq_depth == 0 && b_depth == 0) { is_split = true; }
                }
            }
            if (is_split) {
                if (b_depth == 0) {
                    if (p := StyleSheet.parsePropertyNormalized(body[start..i])) {
                        rule.properties[rule.prop_count] = p;
                        rule.prop_count += 1;
                    }
                }
                start = i + 1;
            }
            i += 1;
        }
    }

    static fn appendNestedStyleConditionals(
        sheet: *StyleSheet,
        parent_sel: []const u8,
        nested_body: []const u8,
        ns_prefixes: []const []const u8,
        viewport_w: f32,
        is_dark: bool,
    ) {
        StyleSheet.appendNestedStyleConditionalsDepth(sheet, parent_sel, nested_body, ns_prefixes, viewport_w, is_dark, 0);
    }

    static fn appendNestedStyleConditionalsDepth(
        sheet: *StyleSheet,
        parent_sel: []const u8,
        nested_body: []const u8,
        ns_prefixes: []const []const u8,
        viewport_w: f32,
        is_dark: bool,
        depth: u8,
    ) {
        if (depth >= 8) return;
        if (std.mem.indexOfScalar(u8, nested_body, '{') == null) return;
        const nested_opt = std.heap.page_allocator.alloc(CssRule, 32) catch null;
        if (nested_opt == null) return;
        let nested_rules = nested_opt.?;
        defer std.heap.page_allocator.free(nested_rules);
        let ni: usize = 0;
        while (ni < 32) : (ni += 1) {
            nested_rules[ni] = CssRule{};
        }
        const n_cnt = CssStylesheetParser.parseStylesheet(nested_body, nested_rules);
        let j: usize = 0;
        while (j < n_cnt) : (j += 1) {
            const nr = &nested_rules[j];
            if (nr.kind == CssRuleKind.Style && sheet.rule_count < MAX_SHEET_RULES) {
                const expanded_sel = cssExpandNestedSelector(parent_sel, nr.prelude);
                if (!cssHasUndeclaredSelectorNs(expanded_sel, ns_prefixes)) {
                    let sr = CssRule{};
                    sr.kind = CssRuleKind.Style;
                    sr.prelude = expanded_sel;
                    sr.nested_body = nr.nested_body;
                    StyleSheet.parseDeclsFromBody(nr.nested_body, &sr);
                    if (sr.prop_count > 0) {
                        StyleSheet.appendStyleRule(sheet, &sr);
                    }
                    if (std.mem.indexOfScalar(u8, nr.nested_body, '{') != null) {
                        StyleSheet.appendNestedStyleConditionalsDepth(sheet, expanded_sel, nr.nested_body, ns_prefixes, viewport_w, is_dark, depth + 1);
                    }
                }
            } else {
                let matched = false;
                if (nr.kind == CssRuleKind.Supports) {
                    matched = StyleSheet.evalSupportsConditionWithNs(nr.prelude, ns_prefixes);
                } else if (nr.kind == CssRuleKind.Media) {
                    matched = StyleSheet.evalMediaPreludeWithMediaAndDpr(nr, viewport_w, is_dark, sheet.is_print, sheet.dpr);
                }
                if (matched && sheet.rule_count < MAX_SHEET_RULES) {
                    let sr = CssRule{};
                    sr.kind = CssRuleKind.Style;
                    sr.prelude = parent_sel;
                    sr.nested_body = nr.nested_body;
                    StyleSheet.parseDeclsFromBody(nr.nested_body, &sr);
                    if (sr.prop_count > 0) {
                        StyleSheet.appendStyleRule(sheet, &sr);
                    }
                    if (std.mem.indexOfScalar(u8, nr.nested_body, '{') != null) {
                        StyleSheet.appendNestedStyleConditionalsDepth(sheet, parent_sel, nr.nested_body, ns_prefixes, viewport_w, is_dark, depth + 1);
                    }
                }
            }
        }
    }

    static fn registerLayer(sheet: *StyleSheet, parent_layer: i16, raw_name: []const u8): i16 {
        const trimmed = std.mem.trim(u8, raw_name, " \t\r\n");
        if (trimmed.len == 0) {
            if (sheet.layer_count >= MAX_CASCADE_LAYERS) return parent_layer;
            const idx = sheet.layer_count;
            sheet.layers[idx] = CascadeLayerEntry {
                is_anonymous: true,
                parent_idx: parent_layer,
            };
            sheet.layer_count += 1;
            return @intCast(idx);
        }
        let cur_parent = parent_layer;
        let it = std.mem.splitScalar(u8, trimmed, '.');
        while (seg_raw := it.next()) {
            const seg = std.mem.trim(u8, seg_raw, " \t\r\n");
            if (seg.len == 0) continue;
            let found_idx: i16 = -1;
            let li: usize = 0;
            while (li < sheet.layer_count) : (li += 1) {
                const le = &sheet.layers[li];
                if (!le.is_anonymous && le.parent_idx == cur_parent && le.name_len == seg.len) {
                    if (std.mem.eql(u8, le.name_buf[0..le.name_len], seg)) {
                        found_idx = @intCast(li);
                        break;
                    }
                }
            }
            if (found_idx >= 0) {
                cur_parent = found_idx;
            } else if (sheet.layer_count < MAX_CASCADE_LAYERS) {
                const idx = sheet.layer_count;
                let entry = CascadeLayerEntry {
                    is_anonymous: false,
                    parent_idx: cur_parent,
                };
                const clen = @min(seg.len, 128);
                @memcpy(entry.name_buf[0..clen], seg[0..clen]);
                entry.name_len = clen;
                sheet.layers[idx] = entry;
                sheet.layer_count += 1;
                cur_parent = @intCast(idx);
            }
        }
        return cur_parent;
    }

    static fn assignLayerOrdersDfs(sheet: *StyleSheet, parent_idx: i16, next_order: *u16) {
        let li: usize = 0;
        while (li < sheet.layer_count) : (li += 1) {
            if (sheet.layers[li].parent_idx == parent_idx) {
                StyleSheet.assignLayerOrdersDfs(sheet, @intCast(li), next_order);
                sheet.layers[li].order = next_order.*;
                if (next_order.* < UNLAYERED_ORDER - 1) {
                    next_order.* += 1;
                }
            }
        }
    }

    static fn preScanLayerStatements(sheet: *StyleSheet, css_text: []const u8) {
        let i: usize = 0;
        let depth: usize = 0;
        let in_q: u8 = 0;
        while (i < css_text.len) {
            const c = css_text[i];
            if (in_q != 0) {
                if (c == '\\' && i + 1 < css_text.len) { i += 2; continue; }
                if (c == in_q) in_q = 0;
                i += 1;
                continue;
            }
            if (c == '/' && i + 1 < css_text.len && css_text[i + 1] == '*') {
                i += 2;
                while (i + 1 < css_text.len && !(css_text[i] == '*' && css_text[i + 1] == '/')) : (i += 1) {}
                if (i + 1 < css_text.len) i += 2;
                continue;
            }
            if (c == '"' || c == '\'') { in_q = c; i += 1; continue; }
            if (c == '{') { depth += 1; i += 1; continue; }
            if (c == '}' && depth > 0) { depth -= 1; i += 1; continue; }
            if (depth == 0 && c == '@' && i + 6 <= css_text.len && std.ascii.eqlIgnoreCase(css_text[i .. i + 6], "@layer")) {
                let j = i + 6;
                if (j < css_text.len && (css_text[j] == ' ' || css_text[j] == '\t' || css_text[j] == '\r' || css_text[j] == '\n')) {
                    while (j < css_text.len && css_text[j] != ';' && css_text[j] != '{') : (j += 1) {}
                    if (j < css_text.len && css_text[j] == ';') {
                        const names_raw = css_text[i + 6 .. j];
                        let nit = std.mem.splitScalar(u8, names_raw, ',');
                        while (npart := nit.next()) {
                            const np = std.mem.trim(u8, npart, " \t\r\n");
                            if (np.len > 0) {
                                * = StyleSheet.registerLayer(sheet, -1, np);
                            }
                        }
                        i = j + 1;
                        continue;
                    }
                }
            }
            i += 1;
        }
    }

    static fn appendStyleRuleWithNs(
        sheet: *StyleSheet,
        r: *const CssRule,
        ns_prefixes: []const []const u8,
        viewport_w: f32,
        is_dark: bool,
        layer_idx: i16,
    ) {
        if (cssHasUndeclaredSelectorNs(r.prelude, ns_prefixes)) return;
        const prev_cnt = sheet.rule_count;
        StyleSheet.appendStyleRule(sheet, r);
        if (sheet.rule_count > prev_cnt) {
            sheet.rules[prev_cnt].layer_order = if (layer_idx >= 0) @as(u16, @intCast(layer_idx)) else UNLAYERED_ORDER;
        }
        StyleSheet.appendNestedStyleConditionals(sheet, r.prelude, r.nested_body, ns_prefixes, viewport_w, is_dark);
    }

    static fn appendNestedRulesWithNs(
        sheet: *StyleSheet,
        nested_body: []const u8,
        ns_prefixes: []const []const u8,
        viewport_w: f32,
        is_dark: bool,
        depth: u8,
        current_layer: i16,
    ) {
        if (depth >= 16) return;
        const nested_opt = std.heap.page_allocator.alloc(CssRule, 32) catch null;
        if (nested_opt != null) {
            let nested_rules = nested_opt.?;
            defer std.heap.page_allocator.free(nested_rules);
            let ni_init: usize = 0;
            while (ni_init < 32) : (ni_init += 1) {
                nested_rules[ni_init] = CssRule{};
            }
            const n_cnt = CssStylesheetParser.parseStylesheet(nested_body, nested_rules);
            let j: usize = 0;
            while (j < n_cnt) : (j += 1) {
                const nr = &nested_rules[j];
                if (nr.kind == CssRuleKind.Style && sheet.rule_count < MAX_SHEET_RULES) {
                    StyleSheet.appendStyleRuleWithNs(sheet, nr, ns_prefixes, viewport_w, is_dark, current_layer);
                } else if (nr.kind == CssRuleKind.Layer) {
                    let lname = std.mem.trim(u8, nr.prelude, " \t\r\n");
                    if (lname.len >= 6 && std.ascii.startsWithIgnoreCase(lname, "@layer")) {
                        lname = std.mem.trim(u8, lname[6..], " \t\r\n");
                    }
                    const sub_layer = StyleSheet.registerLayer(sheet, current_layer, lname);
                    StyleSheet.appendNestedRulesWithNs(sheet, nr.nested_body, ns_prefixes, viewport_w, is_dark, depth + 1, sub_layer);
                } else if (nr.kind == CssRuleKind.Media) {
                    if (StyleSheet.evalMediaPreludeWithMediaAndDpr(nr, viewport_w, is_dark, sheet.is_print, sheet.dpr)) {
                        StyleSheet.appendNestedRulesWithNs(sheet, nr.nested_body, ns_prefixes, viewport_w, is_dark, depth + 1, current_layer);
                    }
                } else if (nr.kind == CssRuleKind.Supports) {
                    if (StyleSheet.evalSupportsConditionWithNs(nr.prelude, ns_prefixes)) {
                        StyleSheet.appendNestedRulesWithNs(sheet, nr.nested_body, ns_prefixes, viewport_w, is_dark, depth + 1, current_layer);
                    }
                } else if (nr.kind == CssRuleKind.Container && sheet.container_rule_count < 64) {
                    StyleSheet.appendContainerRule(sheet, nr);
                } else if (nr.kind == CssRuleKind.Keyframes) {
                    StyleSheet.appendKeyframesRule(sheet, nr, current_layer);
                } else if (nr.kind == CssRuleKind.Page) {
                    let pi: usize = 0;
                    while (pi < nr.prop_count) : (pi += 1) {
                        sheet.page_margin.applyDecl(&nr.properties[pi]);
                    }
                } else if (nr.kind == CssRuleKind.FontFace && sheet.font_face_count < 16) {
                    if (ff := CssFontFaceRule.parseBlock(nr.nested_body)) {
                        sheet.font_faces[sheet.font_face_count] = ff;
                        sheet.font_face_count += 1;
                    }
                } else if (nr.kind == CssRuleKind.Property || nr.kind == CssRuleKind.Unknown) {
                    if (pr := CssPropertyRule.parse(nr.prelude, nr.nested_body)) {
                        sheet.appendPropertyRule(pr);
                    } else if (sheet.counter_style_count < 16) {
                        if (cs_rule := CssCounterStyleRule.parse(nr.prelude, nr.nested_body)) {
                            sheet.counter_styles[sheet.counter_style_count] = cs_rule;
                            sheet.counter_style_count += 1;
                        }
                    }
                }
            }
        }
    }

    static fn appendNestedRules(sheet: *StyleSheet, nested_body: []const u8) {
        let empty_ns: [0][]const u8 = [];
        StyleSheet.appendNestedRulesWithNs(sheet, nested_body, empty_ns[0..0], 1280.0, false, 0, -1);
    }

    static fn parseInto(sheet: *StyleSheet, css_text: []const u8, viewport_w: f32, is_dark: bool) {
        StyleSheet.parseIntoWithMedia(sheet, css_text, viewport_w, is_dark, false);
    }

    static fn parseIntoWithMedia(sheet: *StyleSheet, css_text: []const u8, viewport_w: f32, is_dark: bool, is_print: bool) {
        if (g_nested_sel_pos > 49152) {
            g_nested_sel_pos = 0;
        }
        sheet.is_print = is_print;
        sheet.rule_count = 0;
        sheet.container_rule_count = 0;
        sheet.font_face_count = 0;
        sheet.counter_style_count = 0;
        sheet.property_rule_count = 0;
        sheet.keyframe_count = 0;
        sheet.layer_count = 0;
        sheet.page_margin = PageMarginRule{};
        const eff_vw: f32 = if (std.math.isFinite(viewport_w) && viewport_w > 0.0) viewport_w else 800.0;
        const eff_vh: f32 = if (eff_vw == 800.0) 600.0 else if (eff_vw == 1280.0) 720.0 else 600.0;
        sheet.viewport_w = eff_vw;
        sheet.viewport_h = eff_vh;
        StyleSheet.preScanLayerStatements(sheet, css_text);
        let raw_rules_opt = std.heap.page_allocator.alloc(CssRule, MAX_SHEET_RULES) catch null;
        if (raw_rules_opt == null) return;
        let raw_rules = raw_rules_opt.?;
        defer std.heap.page_allocator.free(raw_rules);
        let ri_init: usize = 0;
        while (ri_init < MAX_SHEET_RULES) : (ri_init += 1) {
            raw_rules[ri_init] = CssRule{};
        }
        const eff_css = cssStripCollectorNewlineOnOpenString(css_text);
        const parsed_count = CssStylesheetParser.parseStylesheet(eff_css, raw_rules);
        if (parsed_count > 0 && cssEndsWithBadStringAtEof(eff_css)) {
            if (raw_rules[parsed_count - 1].kind == CssRuleKind.Style && raw_rules[parsed_count - 1].prop_count > 0) {
                raw_rules[parsed_count - 1].prop_count -= 1;
            }
        }

        let ns_buf: [32][]const u8 = [""; 32];
        let ns_count: usize = 0;
        let seen_other_rule = false;

        let i: usize = 0;
        while (i < parsed_count) : (i += 1) {
            const r = &raw_rules[i];
            if (r.kind == CssRuleKind.Import) {
                continue;
            }
            if (r.kind == CssRuleKind.Namespace) {
                if (!seen_other_rule && ns_count < 32) {
                    if (pfx := StyleSheet.parseNamespacePrefix(r.prelude)) {
                        ns_buf[ns_count] = pfx;
                        ns_count += 1;
                    }
                }
                continue;
            }
            seen_other_rule = true;
            const ns_slice = ns_buf[0..ns_count];

            if (r.kind == CssRuleKind.Style) {
                if (sheet.rule_count < MAX_SHEET_RULES) {
                    StyleSheet.appendStyleRuleWithNs(sheet, r, ns_slice, viewport_w, is_dark, -1);
                }
            } else if (r.kind == CssRuleKind.Layer) {
                let lname = std.mem.trim(u8, r.prelude, " \t\r\n");
                if (lname.len >= 6 && std.ascii.startsWithIgnoreCase(lname, "@layer")) {
                    lname = std.mem.trim(u8, lname[6..], " \t\r\n");
                }
                const sub_layer = StyleSheet.registerLayer(sheet, -1, lname);
                StyleSheet.appendNestedRulesWithNs(sheet, r.nested_body, ns_slice, viewport_w, is_dark, 0, sub_layer);
            } else if (r.kind == CssRuleKind.Page) {
                let pi: usize = 0;
                while (pi < r.prop_count) : (pi += 1) {
                    sheet.page_margin.applyDecl(&r.properties[pi]);
                }
            } else if (r.kind == CssRuleKind.FontFace) {
                if (sheet.font_face_count < 16) {
                    if (ff := CssFontFaceRule.parseBlock(r.nested_body)) {
                        sheet.font_faces[sheet.font_face_count] = ff;
                        sheet.font_face_count += 1;
                    }
                }
            } else if (r.kind == CssRuleKind.Media) {
                if (StyleSheet.evalMediaPreludeWithMediaAndDpr(r, viewport_w, is_dark, sheet.is_print, sheet.dpr)) {
                    StyleSheet.appendNestedRulesWithNs(sheet, r.nested_body, ns_slice, viewport_w, is_dark, 0, -1);
                }
            } else if (r.kind == CssRuleKind.Supports) {
                if (StyleSheet.evalSupportsConditionWithNs(r.prelude, ns_slice)) {
                    StyleSheet.appendNestedRulesWithNs(sheet, r.nested_body, ns_slice, viewport_w, is_dark, 0, -1);
                }
            } else if (r.kind == CssRuleKind.Container && sheet.container_rule_count < 64) {
                StyleSheet.appendContainerRule(sheet, r);
            } else if (r.kind == CssRuleKind.Keyframes) {
                StyleSheet.appendKeyframesRule(sheet, r, -1);
            } else if (r.kind == CssRuleKind.Property || r.kind == CssRuleKind.Unknown) {
                if (pr := CssPropertyRule.parse(r.prelude, r.nested_body)) {
                    sheet.appendPropertyRule(pr);
                } else if (sheet.counter_style_count < 16) {
                    if (cs_rule := CssCounterStyleRule.parse(r.prelude, r.nested_body)) {
                        sheet.counter_styles[sheet.counter_style_count] = cs_rule;
                        sheet.counter_style_count += 1;
                    }
                }
            }
        }

        if (sheet.layer_count > 0) {
            let next_ord: u16 = 0;
            StyleSheet.assignLayerOrdersDfs(sheet, -1, &next_ord);
            let ri_ord: usize = 0;
            while (ri_ord < sheet.rule_count) : (ri_ord += 1) {
                const lidx = sheet.rules[ri_ord].layer_order;
                if (lidx != UNLAYERED_ORDER && @as(usize, lidx) < sheet.layer_count) {
                    sheet.rules[ri_ord].layer_order = sheet.layers[@as(usize, lidx)].order;
                }
            }
            let ki_ord: usize = 0;
            while (ki_ord < sheet.keyframe_count && ki_ord < 16) : (ki_ord += 1) {
                const klidx = sheet.keyframes[ki_ord].layer_order;
                if (klidx != UNLAYERED_ORDER && @as(usize, klidx) < sheet.layer_count) {
                    sheet.keyframes[ki_ord].layer_order = sheet.layers[@as(usize, klidx)].order;
                }
            }
        }
    }

    static fn parse(css_text: []const u8, viewport_w: f32, is_dark: bool): StyleSheet {
        let sheet = StyleSheet{};
        StyleSheet.parseInto(&sheet, css_text, viewport_w, is_dark);
        return sheet;
    }

    static fn appendScopedCss(
        sheet: *StyleSheet,
        allocator: std.mem.Allocator,
        css_text: []const u8,
        viewport_w: f32,
        is_dark: bool,
        scope_shadow_root: NodeId,
    )! {
        if (css_text.len == 0 || sheet.rule_count >= MAX_SHEET_RULES) return;
        let sub_sheet = allocator.create(StyleSheet)?;
        defer allocator.destroy(sub_sheet);
        StyleSheet.parseInto(sub_sheet, css_text, viewport_w, is_dark);
        let i: usize = 0;
        while (i < sub_sheet.rule_count && sheet.rule_count < MAX_SHEET_RULES) : (i += 1) {
            let entry = sub_sheet.rules[i];
            entry.scope_shadow_root = scope_shadow_root;
            sheet.rules[sheet.rule_count] = entry;
            sheet.rule_count += 1;
        }
    }

    static fn fillStyleRuleEntry(entry: *StyleRuleEntry, r: *const CssRule) {
        entry.selectors = SelectorList.parse(r.prelude);
        entry.decl_count = 0;
        entry.important_count = 0;
        entry.layer_order = UNLAYERED_ORDER;
        entry.scope_shadow_root = NULL_NODE;
        let reparsed = CssRule{};
        const use_reparsed = (r.nested_body.len > 0 &&
            std.mem.indexOfScalar(u8, r.nested_body, '[') != null &&
            std.mem.indexOfScalar(u8, r.nested_body, ';') != null);
        if (use_reparsed) {
            StyleSheet.parseDeclsFromBody(r.nested_body, &reparsed);
        }
        const src_cnt = if (use_reparsed) reparsed.prop_count else r.prop_count;
        let p_i: usize = 0;
        while (p_i < src_cnt) : (p_i += 1) {
            const raw_prop = if (use_reparsed) reparsed.properties[p_i] else r.properties[p_i];
            const prop_opt = StyleSheet.normalizeImportantProp(raw_prop);
            if (prop_opt == null) continue;
            const prop = prop_opt.?;
            if (prop.important) {
                if (entry.important_count < 16) {
                    entry.important_declarations[entry.important_count] = prop;
                    entry.important_count += 1;
                }
            } else {
                if (entry.decl_count < 24) {
                    entry.declarations[entry.decl_count] = prop;
                    entry.decl_count += 1;
                }
            }
        }
    }

    static fn appendStyleRule(sheet: *StyleSheet, r: *const CssRule) {
        if (sheet.rule_count >= MAX_SHEET_RULES) return;
        StyleSheet.fillStyleRuleEntry(&sheet.rules[sheet.rule_count], r);
        sheet.rule_count += 1;
    }

    static fn appendContainerRule(sheet: *StyleSheet, r: *const CssRule) {
        if (sheet.container_rule_count >= 64) return;
        let prel = std.mem.trim(u8, r.prelude, " \t\r\n");
        if (prel.len >= 10 && std.ascii.startsWithIgnoreCase(prel, "@container")) {
            prel = std.mem.trim(u8, prel[10..], " \t\r\n");
        }
        let cname: []const u8 = "";
        let cond: []const u8 = prel;
        if (lp := std.mem.indexOfScalar(u8, prel, '(')) {
            let cond_start: usize = lp;
            if (cond_start >= 5 && std.ascii.eqlIgnoreCase(prel[cond_start - 5 .. cond_start], "style") &&
                (cond_start == 5 || prel[cond_start - 6] == ' ' || prel[cond_start - 6] == '\t'))
            {
                cond_start -= 5;
            } else if (cond_start >= 8 && std.ascii.eqlIgnoreCase(prel[cond_start - 8 .. cond_start], "anchored") &&
                (cond_start == 8 || prel[cond_start - 9] == ' ' || prel[cond_start - 9] == '\t'))
            {
                cond_start -= 8;
            }
            const before = std.mem.trim(u8, prel[0..cond_start], " \t\r\n");
            if (before.len == 0) {
                cond = std.mem.trim(u8, prel[cond_start..], " \t\r\n");
            } else if (!std.ascii.eqlIgnoreCase(before, "not")) {
                if (before.len >= 4 && std.ascii.endsWithIgnoreCase(before, "not") &&
                    (before[before.len - 4] == ' ' || before[before.len - 4] == '\t'))
                {
                    cname = std.mem.trim(u8, before[0 .. before.len - 3], " \t\r\n");
                    const not_start = before.len - 3;
                    cond = std.mem.trim(u8, prel[not_start..], " \t\r\n");
                } else {
                    cname = before;
                    cond = std.mem.trim(u8, prel[cond_start..], " \t\r\n");
                }
            }
        }
        sheet.container_rules[sheet.container_rule_count] = ContainerRuleEntry {
            name: cname,
            condition: cond,
            nested_body: r.nested_body,
        };
        sheet.container_rule_count += 1;
    }

    static fn parseKeyframeOffset(tok_raw: []const u8): f32? {
        const tok = std.mem.trim(u8, tok_raw, " \t\r\n");
        if (tok.len == 0) return null;
        if (std.ascii.eqlIgnoreCase(tok, "from")) return 0.0;
        if (std.ascii.eqlIgnoreCase(tok, "to")) return 1.0;
        if (tok[tok.len - 1] == '%') {
            const num_s = std.mem.trim(u8, tok[0 .. tok.len - 1], " \t\r\n");
            if (pct := std.fmt.parseFloat(f32, num_s) catch null) {
                const off = pct / 100.0;
                if (off >= 0.0 && off <= 1.0) return off;
            }
        }
        return null;
    }

    static fn appendKeyframesRule(sheet: *StyleSheet, r: *const CssRule, layer_idx: i32) {
        let kname = std.mem.trim(u8, r.prelude, " \t\r\n");
        if (kname.len >= 18 && std.ascii.startsWithIgnoreCase(kname, "@-webkit-keyframes")) {
            kname = std.mem.trim(u8, kname[18..], " \t\r\n");
        } else if (kname.len >= 10 && std.ascii.startsWithIgnoreCase(kname, "@keyframes")) {
            kname = std.mem.trim(u8, kname[10..], " \t\r\n");
        }
        kname = std.mem.trim(u8, kname, "\"'");
        if (kname.len == 0 || std.ascii.eqlIgnoreCase(kname, "none")) return;

        const kf_opt = std.heap.page_allocator.alloc(CssRule, 16) catch null;
        if (kf_opt == null) return;
        let kf_rules = kf_opt.?;
        defer std.heap.page_allocator.free(kf_rules);
        let ki: usize = 0;
        while (ki < 16) : (ki += 1) {
            kf_rules[ki] = CssRule{};
        }
        const k_cnt = CssStylesheetParser.parseStylesheet(r.nested_body, kf_rules);
        if (k_cnt == 0) return;

        let entry = KeyframesRuleEntry {
            name: kname,
            layer_order: if (layer_idx >= 0) @as(u16, @intCast(layer_idx)) else UNLAYERED_ORDER,
        };
        let ri: usize = 0;
        while (ri < k_cnt) : (ri += 1) {
            const kr = &kf_rules[ri];
            if (kr.prop_count == 0) continue;
            let sel_it = std.mem.splitScalar(u8, kr.prelude, ',');
            while (sel_tok := sel_it.next()) {
                if (off := StyleSheet.parseKeyframeOffset(sel_tok)) {
                    if (entry.stop_count < 12) {
                        let stop = KeyframeStop { offset: off };
                        const p_take = @min(kr.prop_count, 16);
                        let pi: usize = 0;
                        while (pi < p_take) : (pi += 1) {
                            const kp_opt = StyleSheet.normalizeImportantProp(kr.properties[pi]);
                            if (kp_opt == null) continue;
                            const kp = kp_opt.?;
                            if (kp.important) continue;
                            stop.properties[stop.prop_count] = kp;
                            stop.prop_count += 1;
                        }
                        entry.stops[entry.stop_count] = stop;
                        entry.stop_count += 1;
                    }
                }
            }
        }
        if (entry.stop_count == 0) return;

        // Sort stops by offset ascending
        let i: usize = 1;
        while (i < entry.stop_count) : (i += 1) {
            const key = entry.stops[i];
            let j: usize = i;
            while (j > 0 && entry.stops[j - 1].offset > key.offset) : (j -= 1) {
                entry.stops[j] = entry.stops[j - 1];
            }
            entry.stops[j] = key;
        }

        // Overwrite existing @keyframes with the same name in the same layer, or append
        let ei: usize = 0;
        while (ei < sheet.keyframe_count && ei < 16) : (ei += 1) {
            if (std.mem.eql(u8, sheet.keyframes[ei].name, kname) && sheet.keyframes[ei].layer_order == entry.layer_order) {
                sheet.keyframes[ei] = entry;
                return;
            }
        }
        if (sheet.keyframe_count < 16) {
            sheet.keyframes[sheet.keyframe_count] = entry;
            sheet.keyframe_count += 1;
        }
    }

    static fn findKeyframes(sheet: *const StyleSheet, name: []const u8): (*const KeyframesRuleEntry)? {
        let best: (*const KeyframesRuleEntry)? = null;
        let best_order: u16 = 0;
        let i: usize = 0;
        while (i < sheet.keyframe_count && i < 16) : (i += 1) {
            if (std.mem.eql(u8, sheet.keyframes[i].name, name)) {
                if (best == null || sheet.keyframes[i].layer_order >= best_order) {
                    best = &sheet.keyframes[i];
                    best_order = sheet.keyframes[i].layer_order;
                }
            }
        }
        return best;
    }
}

pub struct Cascade {
    /// Packs `important`, `is_inline`, 30-bit `specificity`, and 32-bit `source_order` into a single `u64` register:
    /// `weight = (important << 63) | (is_inline << 62) | (specificity_30bit << 32) | source_order`
    static fn packWeight(important: bool, is_inline: bool, specificity: u32, source_order: u32): u64 {
        return Cascade.packWeightLayered(important, is_inline, UNLAYERED_ORDER, specificity, source_order);
    }

    static fn packWeightLayered(important: bool, is_inline: bool, layer_order: u16, specificity: u32, source_order: u32): u64 {
        return Cascade.packWeightLayeredScoped(important, is_inline, false, layer_order, specificity, source_order);
    }

    static fn packWeightLayeredScoped(important: bool, is_inline: bool, is_shadow: bool, layer_order: u16, specificity: u32, source_order: u32): u64 {
        const imp_bit: u64 = if (important) (@as(u64, 1) << @as(u6, 63)) else 0;
        const inl_bit: u64 = if (is_inline) (@as(u64, 1) << @as(u6, 62)) else 0;
        const tree_ctx_bit: u64 = if (important) (if (is_shadow) (@as(u64, 1) << @as(u6, 61)) else 0) else (if (is_shadow) 0 else (@as(u64, 1) << @as(u6, 61)));
        const clamped_layer = @min(layer_order, UNLAYERED_ORDER);
        const eff_layer: u64 = if (important) @as(u64, UNLAYERED_ORDER - clamped_layer) else @as(u64, clamped_layer);
        const layer_bits: u64 = (eff_layer & 0x3FF) << @as(u6, 51);
        const spec_bits: u64 = (@as(u64, specificity & 0x3FFFFFFF) << @as(u6, 21));
        const ord_bits: u64 = @as(u64, source_order & 0x1FFFFF);
        return imp_bit | inl_bit | tree_ctx_bit | layer_bits | spec_bits | ord_bits;
    }

    static fn getNodeShadowRoot(doc: *const Document, node_id: NodeId): NodeId {
        let cur = node_id;
        let hops: usize = 0;
        const total = doc.nodes.items.len;
        while (cur != NULL_NODE && @as(usize, cur) < total && hops < 256) : (hops += 1) {
            const n = &doc.nodes.items[@as(usize, cur)];
            if (n.node_type == NodeType.Document && std.mem.eql(u8, n.tag_name, "#shadow-root")) {
                return cur;
            }
            cur = n.parent;
        }
        return NULL_NODE;
    }

    static fn matchHostSelector(doc: *const Document, node_id: NodeId, raw_sel: []const u8): u32? {
        const t = std.mem.trim(u8, raw_sel, " \t\r\n");
        if (t.len < 5 || !std.ascii.startsWithIgnoreCase(t, ":host")) return null;
        if (t.len == 5) {
            return @as(u32, 1) << @as(u5, 10);
        }
        if (t[5] == '(' && t[t.len - 1] == ')') {
            let depth: usize = 0;
            let i: usize = 5;
            while (i < t.len) : (i += 1) {
                if (t[i] == '(') {
                    depth += 1;
                } else if (t[i] == ')') {
                    depth -= 1;
                    if (depth == 0) break;
                }
            }
            if (i != t.len - 1) return null;
            const inner = std.mem.trim(u8, t[6 .. t.len - 1], " \t\r\n");
            if (inner.len == 0) return null;
            const host_list = SelectorList.parse(inner);
            if (sp := Matcher.matchBestSpecificity(doc, node_id, &host_list)) {
                return (@as(u32, 1) << @as(u5, 10)) + sp;
            }
        }
        return null;
    }

    static fn matchSlottedSelector(doc: *const Document, node_id: NodeId, scope_sr: NodeId, raw_sel: []const u8): u32? {
        const t = std.mem.trim(u8, raw_sel, " \t\r\n");
        if (t.len < 11 || !std.ascii.startsWithIgnoreCase(t, "::slotted(")) return null;
        let depth: usize = 0;
        let i: usize = 9;
        while (i < t.len) : (i += 1) {
            if (t[i] == '(') {
                depth += 1;
            } else if (t[i] == ')') {
                depth -= 1;
                if (depth == 0) break;
            }
        }
        if (i != t.len - 1) return null;
        const inner = std.mem.trim(u8, t[10 .. t.len - 1], " \t\r\n");
        if (inner.len == 0) return null;

        const total = doc.nodes.items.len;
        if (node_id == NULL_NODE || @as(usize, node_id) >= total) return null;
        const node = &doc.nodes.items[@as(usize, node_id)];
        if (!node.isElement()) return null;
        const flat_p = doc.resolveFlatTreeParent(node_id);
        if (flat_p == NULL_NODE || @as(usize, flat_p) >= total || flat_p == node.parent) return null;
        const flat_p_node = &doc.nodes.items[@as(usize, flat_p)];
        if (!flat_p_node.isElement() || !flat_p_node.hasTag("slot")) return null;
        if (Cascade.getNodeShadowRoot(doc, flat_p) != scope_sr) return null;

        const sl_list = SelectorList.parse(inner);
        if (sp := Matcher.matchBestSpecificity(doc, node_id, &sl_list)) {
            return sp + 1;
        }
        return null;
    }

    static fn hasCqUnit(s: []const u8): bool {
        if (s.len < 4) return false;
        let i: usize = 0;
        while (i + 2 < s.len) : (i += 1) {
            if ((s[i] == 'c' || s[i] == 'C') && (s[i + 1] == 'q' || s[i + 1] == 'Q')) {
                const n = s[i + 2];
                if (n == 'w' || n == 'W' || n == 'h' || n == 'H' ||
                    n == 'i' || n == 'I' || n == 'b' || n == 'B' ||
                    n == 'm' || n == 'M')
                {
                    return true;
                }
            }
        }
        return false;
    }

    static fn resolveContainerBoxDims(
        doc: *const Document,
        node_id: NodeId,
        out_styles: []const ComputedStyle,
        box_widths: []const f32,
        box_heights: []const f32,
        root_font_px: f32,
        out_cqw: *f32,
        out_cqh: *f32,
        out_cqi: *f32,
        out_cqb: *f32,
    ) {
        let cw: f32 = 0.0;
        let ch: f32 = 0.0;
        let cqi_v: f32 = 0.0;
        let cqb_v: f32 = 0.0;
        let found_inline = false;
        let found_block = false;
        let anc = doc.nodes.items[@as(usize, node_id)].parent;
        while (anc != NULL_NODE && @as(usize, anc) < out_styles.len) {
            const aidx = @as(usize, anc);
            const ast = &out_styles[aidx];
            if (ast.container_type != ContainerType.Normal) {
                const is_vert = (ast.writing_mode == WritingMode.VerticalRl ||
                    ast.writing_mode == WritingMode.VerticalLr ||
                    ast.writing_mode == WritingMode.SidewaysRl ||
                    ast.writing_mode == WritingMode.SidewaysLr);
                const eff_sb_w: u8 = if (ast.scrollbar_width == 0 && ast.webkit_scrollbar_hidden && !ast.scrollbar_color_non_auto) 2 else ast.scrollbar_width;
                const sb_thickness: f32 = if (eff_sb_w == 2) 0.0 else if (eff_sb_w == 1) 8.0 else 15.0;
                if (!found_inline && (ast.container_type == ContainerType.InlineSize || ast.container_type == ContainerType.Size)) {
                    let w_px: f32 = 0.0;
                    if (aidx < box_widths.len && box_widths[aidx] > 0.0) {
                        w_px = box_widths[aidx];
                    } else if (!ast.width.is_auto && !ast.width.is_none && !ast.width.isIntrinsic()) {
                        if (ast.width.is_calc || ast.width.length.unit != CssUnit.Percent) {
                            w_px = ast.width.resolvePx(0.0, ast.font_size_px, root_font_px, g_cascade_viewport_w, g_cascade_viewport_h);
                            if (ast.box_sizing == BoxSizing.BorderBox) {
                                const pl = ast.padding_left.resolvePx(0.0, ast.font_size_px, root_font_px, g_cascade_viewport_w, g_cascade_viewport_h);
                                const pr = ast.padding_right.resolvePx(0.0, ast.font_size_px, root_font_px, g_cascade_viewport_w, g_cascade_viewport_h);
                                w_px = @max(0.0, w_px - pl - pr - ast.border_left_width - ast.border_right_width);
                            }
                        }
                    }
                    if (sb_thickness > 0.0) {
                        const inline_sb_ov = if (is_vert) ast.overflow_x else ast.overflow_y;
                        const has_forced_inline_sb = (inline_sb_ov == OverflowMode.Scroll) || (inline_sb_ov == OverflowMode.Auto && ast.scrollbar_gutter_stable);
                        if (has_forced_inline_sb) {
                            w_px = @max(0.0, w_px - sb_thickness);
                        }
                    }
                    if (is_vert) {
                        ch = w_px;
                        cqi_v = w_px;
                    } else {
                        cw = w_px;
                        cqi_v = w_px;
                    }
                    found_inline = true;
                }
                if (!found_block && ast.container_type == ContainerType.Size) {
                    let h_px: f32 = 0.0;
                    if (aidx < box_heights.len && box_heights[aidx] > 0.0) {
                        h_px = box_heights[aidx];
                    } else if (!ast.height.is_auto && !ast.height.is_none && !ast.height.isIntrinsic()) {
                        if (ast.height.is_calc || ast.height.length.unit != CssUnit.Percent) {
                            h_px = ast.height.resolvePx(0.0, ast.font_size_px, root_font_px, g_cascade_viewport_w, g_cascade_viewport_h);
                            if (ast.box_sizing == BoxSizing.BorderBox) {
                                const pt = ast.padding_top.resolvePx(0.0, ast.font_size_px, root_font_px, g_cascade_viewport_w, g_cascade_viewport_h);
                                const pb = ast.padding_bottom.resolvePx(0.0, ast.font_size_px, root_font_px, g_cascade_viewport_w, g_cascade_viewport_h);
                                h_px = @max(0.0, h_px - pt - pb - ast.border_top_width - ast.border_bottom_width);
                            }
                        }
                    }
                    if (sb_thickness > 0.0) {
                        const block_sb_ov = if (is_vert) ast.overflow_y else ast.overflow_x;
                        const has_forced_block_sb = (block_sb_ov == OverflowMode.Scroll) || (block_sb_ov == OverflowMode.Auto && ast.scrollbar_gutter_stable);
                        if (has_forced_block_sb) {
                            h_px = @max(0.0, h_px - sb_thickness);
                        }
                    }
                    if (is_vert) {
                        cw = h_px;
                        cqb_v = h_px;
                    } else {
                        ch = h_px;
                        cqb_v = h_px;
                    }
                    found_block = true;
                }
                if (found_inline && found_block) break;
            }
            anc = doc.nodes.items[aidx].parent;
        }
        out_cqw.* = cw;
        out_cqh.* = ch;
        out_cqi.* = cqi_v;
        out_cqb.* = cqb_v;
    }

    static fn resolveContainerUnitsInValue(
        raw_val: []const u8,
        doc: *const Document,
        node_id: NodeId,
        out_styles: []const ComputedStyle,
        box_widths: []const f32,
        box_heights: []const f32,
        root_font_px: f32,
        out_buf: []u8,
    ): []const u8 {
        if (!Cascade.hasCqUnit(raw_val)) return raw_val;
        let cw: f32 = 0.0;
        let ch: f32 = 0.0;
        let cqi_v: f32 = 0.0;
        let cqb_v: f32 = 0.0;
        Cascade.resolveContainerBoxDims(doc, node_id, out_styles, box_widths, box_heights, root_font_px, &cw, &ch, &cqi_v, &cqb_v);
        const cqmin_v = @min(cqi_v, cqb_v);
        const cqmax_v = @max(cqi_v, cqb_v);

        let out_len: usize = 0;
        let i: usize = 0;
        let changed = false;
        while (i < raw_val.len) {
            const c = raw_val[i];
            const prev_ok = (i == 0) || !(std.ascii.isAlphanumeric(raw_val[i - 1]) || raw_val[i - 1] == '_');
            const is_num_start = prev_ok && ((c >= '0' && c <= '9') || (c == '.' && i + 1 < raw_val.len && raw_val[i + 1] >= '0' && raw_val[i + 1] <= '9'));
            if (is_num_start) {
                let ne = i;
                let seen_dot = false;
                while (ne < raw_val.len) : (ne += 1) {
                    const nc = raw_val[ne];
                    if (nc >= '0' && nc <= '9') continue;
                    if (nc == '.' && !seen_dot) { seen_dot = true; continue; }
                    break;
                }
                let ue = ne;
                while (ue < raw_val.len && std.ascii.isAlphabetic(raw_val[ue])) : (ue += 1) {}
                const unit_s = raw_val[ne..ue];
                let base_px: f32 = -1.0;
                if (std.ascii.eqlIgnoreCase(unit_s, "cqw")) {
                    base_px = cw;
                } else if (std.ascii.eqlIgnoreCase(unit_s, "cqh")) {
                    base_px = ch;
                } else if (std.ascii.eqlIgnoreCase(unit_s, "cqi")) {
                    base_px = cqi_v;
                } else if (std.ascii.eqlIgnoreCase(unit_s, "cqb")) {
                    base_px = cqb_v;
                } else if (std.ascii.eqlIgnoreCase(unit_s, "cqmin")) {
                    base_px = cqmin_v;
                } else if (std.ascii.eqlIgnoreCase(unit_s, "cqmax")) {
                    base_px = cqmax_v;
                }
                if (base_px >= 0.0) {
                    if (num := std.fmt.parseFloat(f32, raw_val[i..ne]) catch null) {
                        const px = (num * base_px) / 100.0;
                        let tmp: [48]u8 = [0; 48];
                        const rounded = @round(px);
                        let fmt_s: []const u8 = "";
                        if (@abs(px - rounded) < 0.0005) {
                            fmt_s = std.fmt.bufPrint(&tmp, "{d}px", .{@as(i32, @intFromFloat(rounded))}) catch "";
                        } else {
                            fmt_s = std.fmt.bufPrint(&tmp, "{d:.4}px", .{px}) catch "";
                        }
                        if (fmt_s.len > 0 && out_len + fmt_s.len <= out_buf.len) {
                            @memcpy(out_buf[out_len .. out_len + fmt_s.len], fmt_s);
                            out_len += fmt_s.len;
                            changed = true;
                            i = ue;
                            continue;
                        }
                    }
                }
            }
            if (out_len < out_buf.len) {
                out_buf[out_len] = c;
                out_len += 1;
            }
            i += 1;
        }
        if (!changed) return raw_val;
        const res = std.mem.trim(u8, out_buf[0..out_len], " \t\r\n");
        if (std.ascii.startsWithIgnoreCase(res, "calc(") ||
            std.ascii.startsWithIgnoreCase(res, "min(") ||
            std.ascii.startsWithIgnoreCase(res, "max(") ||
            std.ascii.startsWithIgnoreCase(res, "clamp("))
        {
            if (ev := LengthPercentageOrAuto.evalCalcPx(res, 0.0, root_font_px, root_font_px, g_cascade_viewport_w, g_cascade_viewport_h) ?? CssCalc.evalPx(res, @as(f64, root_font_px), @as(f64, g_cascade_viewport_w), @as(f64, g_cascade_viewport_h))) {
                let eval_tmp: [48]u8 = [0; 48];
                const rounded_ev = @round(ev);
                let ev_s: []const u8 = "";
                if (@abs(ev - rounded_ev) < 0.0005) {
                    ev_s = std.fmt.bufPrint(&eval_tmp, "{d}px", .{@as(i64, @intFromFloat(rounded_ev))}) catch "";
                } else {
                    ev_s = std.fmt.bufPrint(&eval_tmp, "{d:.4}px", .{ev}) catch "";
                }
                if (ev_s.len > 0 && ev_s.len <= out_buf.len) {
                    @memcpy(out_buf[0..ev_s.len], ev_s);
                    return out_buf[0..ev_s.len];
                }
            }
        }
        return out_buf[0..out_len];
    }

    static fn canonicalRevertPropName(raw_name: []const u8): []const u8 {
        const s = std.mem.trim(u8, raw_name, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "margin-block-start")) return "margin-top";
        if (std.ascii.eqlIgnoreCase(s, "margin-block-end")) return "margin-bottom";
        if (std.ascii.eqlIgnoreCase(s, "margin-inline-start")) return "margin-left";
        if (std.ascii.eqlIgnoreCase(s, "margin-inline-end")) return "margin-right";
        if (std.ascii.eqlIgnoreCase(s, "padding-block-start")) return "padding-top";
        if (std.ascii.eqlIgnoreCase(s, "padding-block-end")) return "padding-bottom";
        if (std.ascii.eqlIgnoreCase(s, "padding-inline-start")) return "padding-left";
        if (std.ascii.eqlIgnoreCase(s, "padding-inline-end")) return "padding-right";
        return s;
    }

    static fn propsOverlapForRevert(a_raw: []const u8, b_raw: []const u8): bool {
        const a = Cascade.canonicalRevertPropName(a_raw);
        const b = Cascade.canonicalRevertPropName(b_raw);
        if (std.ascii.eqlIgnoreCase(a, b)) return true;
        if (std.ascii.eqlIgnoreCase(a, "background") && std.ascii.startsWithIgnoreCase(b, "background-")) return true;
        if (std.ascii.eqlIgnoreCase(b, "background") && std.ascii.startsWithIgnoreCase(a, "background-")) return true;
        if (std.ascii.eqlIgnoreCase(a, "margin") && std.ascii.startsWithIgnoreCase(b, "margin-")) return true;
        if (std.ascii.eqlIgnoreCase(b, "margin") && std.ascii.startsWithIgnoreCase(a, "margin-")) return true;
        if (std.ascii.eqlIgnoreCase(a, "padding") && std.ascii.startsWithIgnoreCase(b, "padding-")) return true;
        if (std.ascii.eqlIgnoreCase(b, "padding") && std.ascii.startsWithIgnoreCase(a, "padding-")) return true;
        if (std.ascii.eqlIgnoreCase(a, "border") && std.ascii.startsWithIgnoreCase(b, "border-")) return true;
        if (std.ascii.eqlIgnoreCase(b, "border") && std.ascii.startsWithIgnoreCase(a, "border-")) return true;
        return false;
    }

    static fn isRevertOrAllDecl(prop: *const CssProperty): bool {
        const dname = std.mem.trim(u8, prop.name, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(dname, "all")) return true;
        const dval = std.mem.trim(u8, prop.value, " \t\r\n");
        if (isCssRevertKeyword(dval)) return true;
        if (ComputedStyle.hasVarCallIgnoreCase(dval)) {
            if (std.mem.startsWith(u8, dname, "--")) return true;
            if (dval.len >= 6) {
                let ri: usize = 0;
                while (ri + 6 <= dval.len) : (ri += 1) {
                    if (std.ascii.eqlIgnoreCase(dval[ri .. ri + 6], "revert")) return true;
                }
            }
        }
        return false;
    }

    static fn isVisitedAllowedProp(name: []const u8): bool {
        const n = std.mem.trim(u8, name, " \t\r\n");
        return std.ascii.eqlIgnoreCase(n, "color") ||
            std.ascii.eqlIgnoreCase(n, "background-color") ||
            std.ascii.eqlIgnoreCase(n, "border-color") ||
            std.ascii.eqlIgnoreCase(n, "border-top-color") ||
            std.ascii.eqlIgnoreCase(n, "border-right-color") ||
            std.ascii.eqlIgnoreCase(n, "border-bottom-color") ||
            std.ascii.eqlIgnoreCase(n, "border-left-color") ||
            std.ascii.eqlIgnoreCase(n, "outline-color") ||
            std.ascii.eqlIgnoreCase(n, "column-rule-color") ||
            std.ascii.eqlIgnoreCase(n, "text-decoration-color") ||
            std.ascii.eqlIgnoreCase(n, "text-emphasis-color") ||
            std.ascii.eqlIgnoreCase(n, "caret-color") ||
            std.ascii.eqlIgnoreCase(n, "fill") ||
            std.ascii.eqlIgnoreCase(n, "stroke");
    }

    static fn appendDeclForRevert(
        decls: []MatchedDeclEntry,
        decl_count: *usize,
        prop: *const CssProperty,
        weight: u64,
        layer_order: u16,
        rule_id: u32,
        scope_shadow_root: NodeId,
        is_inline: bool,
        important: bool,
        is_visited_only: bool,
    ) {
        const dname = std.mem.trim(u8, prop.name, " \t\r\n");
        const dval = std.mem.trim(u8, prop.value, " \t\r\n");
        if ((std.ascii.eqlIgnoreCase(dname, "margin") || std.ascii.eqlIgnoreCase(dname, "padding")) &&
            !isCssWideKeyword(dval) && !ComputedStyle.hasVarCallIgnoreCase(dval) && decl_count.* + 4 <= decls.len)
        {
            let tokens: [4][]const u8 = [""; 4];
            let tcnt: usize = 0;
            let ti: usize = 0;
            let too_many = false;
            let depth: i32 = 0;
            while (ti < dval.len) {
                while (ti < dval.len && (dval[ti] == ' ' || dval[ti] == '\t' || dval[ti] == '\r' || dval[ti] == '\n')) : (ti += 1) {}
                if (ti >= dval.len) break;
                const tstart = ti;
                while (ti < dval.len) : (ti += 1) {
                    const ch = dval[ti];
                    if (ch == '(') {
                        depth += 1;
                    } else if (ch == ')') {
                        if (depth > 0) depth -= 1;
                    } else if (depth == 0 && (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n')) {
                        break;
                    }
                }
                if (tcnt < 4) {
                    tokens[tcnt] = dval[tstart..ti];
                    tcnt += 1;
                } else {
                    too_many = true;
                    break;
                }
            }
            if (!too_many && depth == 0 && tcnt >= 1 && tcnt <= 4) {
                const top_v = tokens[0];
                const right_v = if (tcnt >= 2) tokens[1] else tokens[0];
                const bot_v = if (tcnt >= 3) tokens[2] else tokens[0];
                const left_v = if (tcnt == 4) tokens[3] else right_v;
                const is_m = std.ascii.eqlIgnoreCase(dname, "margin");
                const names: [4][]const u8 = if (is_m) ["margin-top", "margin-right", "margin-bottom", "margin-left"] else ["padding-top", "padding-right", "padding-bottom", "padding-left"];
                const vals: [4][]const u8 = [top_v, right_v, bot_v, left_v];
                let qi: usize = 0;
                while (qi < 4) : (qi += 1) {
                    decls[decl_count.*] = MatchedDeclEntry {
                        prop: CssProperty { name: names[qi], value: vals[qi], important: prop.important },
                        weight: weight,
                        layer_order: layer_order,
                        rule_id: rule_id,
                        scope_shadow_root: scope_shadow_root,
                        is_inline: is_inline,
                        important: important,
                        is_visited_only: is_visited_only,
                    };
                    decl_count.* += 1;
                }
                return;
            }
        }
        if (decl_count.* < decls.len) {
            decls[decl_count.*] = MatchedDeclEntry {
                prop: prop.*,
                weight: weight,
                layer_order: layer_order,
                rule_id: rule_id,
                scope_shadow_root: scope_shadow_root,
                is_inline: is_inline,
                important: important,
                is_visited_only: is_visited_only,
            };
            decl_count.* += 1;
        }
    }

    static fn hasSiblingFnIgnoreCase(s: []const u8): bool {
        if (s.len < 15) return false;
        let i: usize = 0;
        while (i + 13 <= s.len) : (i += 1) {
            if (std.ascii.startsWithIgnoreCase(s[i..], "sibling-index") ||
                std.ascii.startsWithIgnoreCase(s[i..], "sibling-count"))
            {
                let j = i + 13;
                while (j < s.len && (s[j] == ' ' || s[j] == '\t' || s[j] == '\r' || s[j] == '\n')) : (j += 1) {}
                if (j < s.len && s[j] == '(') return true;
            }
        }
        return false;
    }

    static fn computeSiblingIndexAndCount(doc: *const Document, node_id: NodeId): [2]i32 {
        if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len) {
            const def_r: [2]i32 = [1, 1];
            return def_r;
        }
        const parent = doc.nodes.items[@as(usize, node_id)].parent;
        if (parent == NULL_NODE || @as(usize, parent) >= doc.nodes.items.len) {
            const def_r: [2]i32 = [1, 1];
            return def_r;
        }
        let idx: i32 = 1;
        let cnt: i32 = 0;
        let cur = doc.nodes.items[@as(usize, parent)].first_child;
        while (cur != NULL_NODE && @as(usize, cur) < doc.nodes.items.len) {
            const cn = &doc.nodes.items[@as(usize, cur)];
            if (cn.node_type == NodeType.Element) {
                cnt += 1;
                if (cur == node_id) idx = cnt;
            }
            cur = cn.next_sibling;
        }
        if (cnt == 0) cnt = 1;
        const res: [2]i32 = [idx, cnt];
        return res;
    }

    static fn resolveSiblingFnsInValue(raw_val: []const u8, doc: *const Document, node_id: NodeId, out_buf: []u8): []const u8 {
        if (!Cascade.hasSiblingFnIgnoreCase(raw_val)) return raw_val;
        const sib = Cascade.computeSiblingIndexAndCount(doc, node_id);
        const si = sib[0];
        const sc = sib[1];
        let out_len: usize = 0;
        let i: usize = 0;
        let changed = false;
        while (i < raw_val.len) {
            let is_idx = false;
            let is_cnt = false;
            if (i + 13 <= raw_val.len) {
                if (std.ascii.startsWithIgnoreCase(raw_val[i..], "sibling-index")) is_idx = true
                else if (std.ascii.startsWithIgnoreCase(raw_val[i..], "sibling-count")) is_cnt = true;
            }
            if (is_idx || is_cnt) {
                let j = i + 13;
                while (j < raw_val.len && (raw_val[j] == ' ' || raw_val[j] == '\t' || raw_val[j] == '\r' || raw_val[j] == '\n')) : (j += 1) {}
                if (j < raw_val.len && raw_val[j] == '(') {
                    j += 1;
                    while (j < raw_val.len && (raw_val[j] == ' ' || raw_val[j] == '\t' || raw_val[j] == '\r' || raw_val[j] == '\n')) : (j += 1) {}
                    if (j < raw_val.len && raw_val[j] == ')') {
                        let num_buf: [24]u8 = [0; 24];
                        const num_s = std.fmt.bufPrint(&num_buf, "{d}", .{if (is_idx) si else sc}) catch "1";
                        if (out_len + num_s.len <= out_buf.len) {
                            @memcpy(out_buf[out_len .. out_len + num_s.len], num_s);
                            out_len += num_s.len;
                        }
                        i = j + 1;
                        changed = true;
                        continue;
                    }
                }
            }
            if (out_len < out_buf.len) {
                out_buf[out_len] = raw_val[i];
                out_len += 1;
            }
            i += 1;
        }
        if (!changed) return raw_val;
        return out_buf[0..out_len];
    }

    static fn hasAttrFnIgnoreCase(s: []const u8): bool {
        if (s.len < 6) return false;
        let i: usize = 0;
        while (i + 5 <= s.len) : (i += 1) {
            if (std.ascii.eqlIgnoreCase(s[i .. i + 5], "attr(")) {
                if (i == 0) return true;
                const prev = s[i - 1];
                const is_ident_prev = (prev >= 'a' && prev <= 'z') || (prev >= 'A' && prev <= 'Z') || (prev >= '0' && prev <= '9') || prev == '_' || prev == '-';
                if (!is_ident_prev) return true;
            }
        }
        return false;
    }

    static fn applyPropertyWithCq(
        style: *ComputedStyle,
        prop: *const CssProperty,
        weight: u64,
        doc: *const Document,
        node_id: NodeId,
        out_styles: []const ComputedStyle,
        box_widths: []const f32,
        box_heights: []const f32,
        root_font_px: f32,
    ) {
        let attr_buf: [512]u8 = undefined;
        const trimmed_name = std.mem.trim(u8, prop.name, " \t\r\n");
        let val_after_attr = if (!std.ascii.eqlIgnoreCase(trimmed_name, "content") && Cascade.hasAttrFnIgnoreCase(prop.value) && @as(usize, node_id) < doc.nodes.items.len)
            Cascade.expandCssAttrInValue(prop.value, &doc.nodes.items[@as(usize, node_id)], attr_buf[0..])
        else
            prop.value;
        if (val_after_attr.len > 0 && !std.mem.eql(u8, val_after_attr, prop.value)) {
            if (ComputedStyle.isCustomPropName(trimmed_name)) {
                val_after_attr = internResolvedCustomProp(val_after_attr);
            }
        }
        let sib_buf: [256]u8 = [0; 256];
        let val_after_sib = if (Cascade.hasSiblingFnIgnoreCase(val_after_attr))
            Cascade.resolveSiblingFnsInValue(val_after_attr, doc, node_id, sib_buf[0..])
        else
            val_after_attr;
        if (!Cascade.hasCqUnit(val_after_sib)) {
            if (std.mem.eql(u8, val_after_sib, prop.value)) {
                style.applyProperty(prop, weight, root_font_px);
            } else {
                // Intern stack-buffered value so calc_expr / custom props never hold a dangling slice
                val_after_sib = internResolvedCustomProp(val_after_sib);
                let p_sib = prop.*;
                p_sib.value = val_after_sib;
                style.applyProperty(&p_sib, weight, root_font_px);
            }
            return;
        }
        let cq_buf: [256]u8 = [0; 256];
        let resolved_val = Cascade.resolveContainerUnitsInValue(
            val_after_sib,
            doc,
            node_id,
            out_styles,
            box_widths,
            box_heights,
            root_font_px,
            cq_buf[0..],
        );
        if (!std.mem.eql(u8, resolved_val, prop.value)) {
            resolved_val = internResolvedCustomProp(resolved_val);
        }
        let p_copy = prop.*;
        p_copy.value = resolved_val;
        style.applyProperty(&p_copy, weight, root_font_px);
    }

    /// Expands 1..4 space-separated box values (`margin: 10px 20px`) into `BoxQuad`.
    static fn parseBoxQuad(val_str: []const u8): BoxQuad? {
        let items: [4]LengthPercentageOrAuto = [LengthPercentageOrAuto.zeroPx(); 4];
        let count: usize = 0;
        let i: usize = 0;
        const s = std.mem.trim(u8, val_str, " \t\r\n");
        while (i < s.len && count < 4) {
            while (i < s.len && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) : (i += 1) {}
            if (i >= s.len) break;
            const start = i;
            let depth: i32 = 0;
            while (i < s.len) : (i += 1) {
                const c = s[i];
                if (c == '(') {
                    depth += 1;
                } else if (c == ')') {
                    if (depth > 0) depth -= 1;
                } else if (depth == 0 && (c == ' ' || c == '\t' || c == '\r' || c == '\n')) {
                    break;
                }
            }
            const tok = s[start..i];
            if (tok.len > 0) {
                if (parsed := LengthPercentageOrAuto.parse(tok)) {
                    items[count] = parsed;
                    count += 1;
                } else {
                    return null;
                }
            }
        }
        if (count == 0) return null;
        if (count == 1) {
            return BoxQuad{ top: items[0], right: items[0], bottom: items[0], left: items[0] };
        }
        if (count == 2) {
            return BoxQuad{ top: items[0], right: items[1], bottom: items[0], left: items[1] };
        }
        if (count == 3) {
            return BoxQuad{ top: items[0], right: items[1], bottom: items[2], left: items[1] };
        }
        return BoxQuad{ top: items[0], right: items[1], bottom: items[2], left: items[3] };
    }

    static fn parseBorderWidthToken(val_str: []const u8, root_font_px: f32): f32 {
        let style_it = std.mem.tokenizeAny(u8, val_str, " \t\r\n");
        while (tok := style_it.next()) {
            if (std.ascii.eqlIgnoreCase(tok, "none") || std.ascii.eqlIgnoreCase(tok, "hidden")) {
                return 0.0;
            }
        }
        let it = std.mem.tokenizeAny(u8, val_str, " \t\r\n");
        while (tok := it.next()) {
            if (std.ascii.eqlIgnoreCase(tok, "thin")) return 1.0;
            if (std.ascii.eqlIgnoreCase(tok, "medium")) return 3.0;
            if (std.ascii.eqlIgnoreCase(tok, "thick")) return 5.0;
            if (len_v := CssLength.parse(tok)) {
                return @floatCast(len_v.toPx(@as(f64, root_font_px), @as(f64, g_cascade_viewport_w), @as(f64, g_cascade_viewport_h)));
            }
            if (vp := parseViewportLength(tok)) {
                return @floatCast(resolveViewportUnitPx(vp.value, vp.kind, g_cascade_viewport_w, g_cascade_viewport_h, false));
            }
        }
        return 0.0;
    }

    /// Parses a color value either directly (`#2563eb`, `rgb(1, 2, 3)`) or from a shorthand (`1px solid #2563eb`).
    static fn parseColorTokenFromShorthand(val_str: []const u8): CssColor? {
        const s = std.mem.trim(u8, val_str, " \t\r\n");
        if (direct := CssColor.parse(s)) {
            return direct;
        }
        // Check for `rgb(...)` / `rgba(...)` / `hsl(...)` functional notation inside shorthand
        if (paren_open := std.mem.indexOfScalar(u8, s, '(')) {
            if (paren_close := std.mem.indexOfScalarPos(u8, s, paren_open, ')')) {
                let start = paren_open;
                while (start > 0 && s[start - 1] != ' ' && s[start - 1] != '\t') : (start -= 1) {}
                if (func_color := CssColor.parse(s[start .. paren_close + 1])) {
                    return func_color;
                }
            }
        }
        let pos: usize = 0;
        while (tok := nextCssValueToken(s, &pos)) {
            if (std.ascii.eqlIgnoreCase(tok, "solid") ||
                std.ascii.eqlIgnoreCase(tok, "dashed") ||
                std.ascii.eqlIgnoreCase(tok, "dotted") ||
                std.ascii.eqlIgnoreCase(tok, "double") ||
                std.ascii.eqlIgnoreCase(tok, "none") ||
                std.ascii.eqlIgnoreCase(tok, "hidden") ||
                std.ascii.eqlIgnoreCase(tok, "thin") ||
                std.ascii.eqlIgnoreCase(tok, "medium") ||
                std.ascii.eqlIgnoreCase(tok, "thick")) {
                continue;
            }
            if (std.ascii.startsWithIgnoreCase(tok, "linear-gradient(") ||
                std.ascii.startsWithIgnoreCase(tok, "radial-gradient(") ||
                std.ascii.startsWithIgnoreCase(tok, "conic-gradient(") ||
                std.ascii.startsWithIgnoreCase(tok, "url(")) {
                continue;
            }
            if (c := CssColor.parse(tok)) {
                return c;
            }
        }
        return null;
    }

    static fn findBeforeMarkerPseudo(raw_sel: []const u8): usize? {
        if (p := std.mem.indexOf(u8, raw_sel, "::before::marker")) return p;
        if (p := std.mem.indexOf(u8, raw_sel, ":before::marker")) return p;
        return null;
    }

    static fn findAfterMarkerPseudo(raw_sel: []const u8): usize? {
        if (p := std.mem.indexOf(u8, raw_sel, "::after::marker")) return p;
        if (p := std.mem.indexOf(u8, raw_sel, ":after::marker")) return p;
        return null;
    }

    static fn findBeforePseudo(raw_sel: []const u8): usize? {
        if (p := std.mem.indexOf(u8, raw_sel, "::before")) return p;
        let i: usize = 0;
        while (i < raw_sel.len) : (i += 1) {
            if (raw_sel[i] == ':') {
                if (i + 8 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 8], "::before")) return i;
                if (i + 7 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 7], ":before")) {
                    if (i + 7 == raw_sel.len || raw_sel[i + 7] == ' ' || raw_sel[i + 7] == '\t') return i;
                }
            }
        }
        return null;
    }

    static fn findAfterPseudo(raw_sel: []const u8): usize? {
        if (p := std.mem.indexOf(u8, raw_sel, "::after")) return p;
        let i: usize = 0;
        while (i < raw_sel.len) : (i += 1) {
            if (raw_sel[i] == ':') {
                if (i + 7 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 7], "::after")) return i;
                if (i + 6 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 6], ":after")) {
                    if (i + 6 == raw_sel.len || raw_sel[i + 6] == ' ' || raw_sel[i + 6] == '\t') return i;
                }
            }
        }
        return null;
    }

    static fn findWebkitScrollbarPseudo(raw_sel: []const u8): usize? {
        if (p := std.mem.indexOf(u8, raw_sel, "::-webkit-scrollbar")) {
            if (p + 19 == raw_sel.len) return p;
        }
        return null;
    }

    static fn findMarkerPseudo(raw_sel: []const u8): usize? {
        if (p := std.mem.indexOf(u8, raw_sel, "::marker")) return p;
        let i: usize = 0;
        while (i < raw_sel.len) : (i += 1) {
            if (raw_sel[i] == ':') {
                if (i + 8 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 8], "::marker")) return i;
            }
        }
        return null;
    }

    static fn findFirstLetterPseudo(raw_sel: []const u8): usize? {
        if (p := std.mem.indexOf(u8, raw_sel, "::first-letter")) return p;
        if (p := std.mem.indexOf(u8, raw_sel, ":first-letter")) return p;
        let i: usize = 0;
        while (i < raw_sel.len) : (i += 1) {
            if (raw_sel[i] == ':') {
                if (i + 14 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 14], "::first-letter")) return i;
                if (i + 13 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 13], ":first-letter")) return i;
            }
        }
        return null;
    }

    static fn findFirstLinePseudo(raw_sel: []const u8): usize? {
        if (p := std.mem.indexOf(u8, raw_sel, "::first-line")) return p;
        if (p := std.mem.indexOf(u8, raw_sel, ":first-line")) return p;
        let i: usize = 0;
        while (i < raw_sel.len) : (i += 1) {
            if (raw_sel[i] == ':') {
                if (i + 12 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 12], "::first-line")) return i;
                if (i + 11 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 11], ":first-line")) return i;
            }
        }
        return null;
    }

    static fn applyFirstLetterDecl(st: *ComputedStyle, decl: *const CssProperty) {
        if (std.ascii.eqlIgnoreCase(decl.name, "color")) {
            if (c := CssColor.parse(decl.value)) {
                st.has_first_letter_color = true;
                st.first_letter_color = c;
            }
        }
    }

    static fn applyFirstLineDecl(st: *ComputedStyle, decl: *const CssProperty) {
        if (std.ascii.eqlIgnoreCase(decl.name, "color")) {
            if (c := CssColor.parse(decl.value)) {
                st.has_first_line_color = true;
                st.first_line_color = c;
            }
        }
    }

    static fn findPlaceholderPseudo(raw_sel: []const u8): usize? {
        if (p := std.mem.indexOf(u8, raw_sel, "::placeholder")) return p;
        if (p := std.mem.indexOf(u8, raw_sel, "::-webkit-input-placeholder")) return p;
        if (p := std.mem.indexOf(u8, raw_sel, "::-moz-placeholder")) return p;
        if (p := std.mem.indexOf(u8, raw_sel, ":-ms-input-placeholder")) return p;
        // Case-insensitive fallback scan
        let i: usize = 0;
        while (i < raw_sel.len) : (i += 1) {
            if (raw_sel[i] == ':') {
                if (i + 13 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 13], "::placeholder")) return i;
                if (i + 27 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 27], "::-webkit-input-placeholder")) return i;
                if (i + 18 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 18], "::-moz-placeholder")) return i;
                if (i + 22 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 22], ":-ms-input-placeholder")) return i;
            }
        }
        return null;
    }

    static fn expandCssAttrInValue(raw: []const u8, node: *const NodeData, out_buf: []u8): []const u8 {
        let cur = raw;
        let scratch: [256]u8 = [0; 256];
        let pass: usize = 0;
        let any_changed = false;
        while (pass < 8) : (pass += 1) {
            let out_len: usize = 0;
            let i: usize = 0;
            let changed = false;
            while (i < cur.len) {
                let is_attr_start = false;
                if (i + 5 <= cur.len && std.ascii.eqlIgnoreCase(cur[i .. i + 5], "attr(")) {
                    if (i == 0) {
                        is_attr_start = true;
                    } else {
                        const prev = cur[i - 1];
                        const is_ident_prev = (prev >= 'a' && prev <= 'z') || (prev >= 'A' && prev <= 'Z') || (prev >= '0' && prev <= '9') || prev == '_' || prev == '-';
                        if (!is_ident_prev) is_attr_start = true;
                    }
                }
                if (is_attr_start) {
                    let depth: usize = 0;
                    let in_quote: u8 = 0;
                    let j: usize = i + 4;
                    let close_pos: usize? = null;
                    while (j < cur.len) : (j += 1) {
                        const ch = cur[j];
                        if (in_quote != 0) {
                            if (ch == '\\' && j + 1 < cur.len) {
                                j += 1;
                                continue;
                            }
                            if (ch == in_quote) in_quote = 0;
                            continue;
                        }
                        if (ch == '"' || ch == '\'') {
                            in_quote = ch;
                            continue;
                        }
                        if (ch == '(') {
                            depth += 1;
                        } else if (ch == ')') {
                            if (depth > 0) depth -= 1;
                            if (depth == 0) {
                                close_pos = j;
                                break;
                            }
                        }
                    }
                    if (cp := close_pos) {
                        const expr = cur[i .. cp + 1];
                        const parsed = parseAttrExpr(expr);
                        if (parsed.is_valid) {
                            const attr_val = node.getAttribute(parsed.attr_name);
                            const repl = evaluateCssAttr(expr, attr_val);
                            const t_trim = std.mem.trim(u8, parsed.type_name, " \t\r\n");
                            const is_unit_kw = t_trim.len > 0 && !std.ascii.startsWithIgnoreCase(t_trim, "type(") &&
                                !std.ascii.eqlIgnoreCase(t_trim, "raw-string") &&
                                !std.ascii.eqlIgnoreCase(t_trim, "string") &&
                                !std.ascii.eqlIgnoreCase(t_trim, "number") &&
                                !std.ascii.eqlIgnoreCase(t_trim, "integer") &&
                                !std.ascii.eqlIgnoreCase(t_trim, "color") &&
                                !std.ascii.eqlIgnoreCase(t_trim, "url");
                            const copy_len = @min(repl.len, out_buf.len - out_len);
                            if (copy_len > 0) {
                                const lower_units = attr_val != null && t_trim.len > 0;
                                let ci: usize = 0;
                                while (ci < copy_len) : (ci += 1) {
                                    const b = repl[ci];
                                    out_buf[out_len + ci] = if (lower_units && b >= 'A' && b <= 'Z') (b + 32) else b;
                                }
                                out_len += copy_len;
                                if (is_unit_kw && attr_val != null && repl.len > 0) {
                                    const trimmed_r = std.mem.trim(u8, repl, " \t\r\n");
                                    let all_num = trimmed_r.len > 0;
                                    for (nb of trimmed_r) {
                                        if (!((nb >= '0' && nb <= '9') || nb == '.' || nb == '+' || nb == '-')) {
                                            all_num = false;
                                            break;
                                        }
                                    }
                                    if (all_num) {
                                        const ulen = @min(t_trim.len, out_buf.len - out_len);
                                        let ui: usize = 0;
                                        while (ui < ulen) : (ui += 1) {
                                            const ub = t_trim[ui];
                                            out_buf[out_len + ui] = if (ub >= 'A' && ub <= 'Z') (ub + 32) else ub;
                                        }
                                        out_len += ulen;
                                    }
                                }
                            }
                            changed = true;
                            i = cp + 1;
                            continue;
                        }
                    }
                }
                if (out_len < out_buf.len) {
                    out_buf[out_len] = cur[i];
                    out_len += 1;
                }
                i += 1;
            }
            if (!changed) break;
            any_changed = true;
            const s_len = @min(out_len, scratch.len);
            if (s_len > 0) @memcpy(scratch[0..s_len], out_buf[0..s_len]);
            cur = scratch[0..s_len];
        }
        if (!any_changed) return raw;
        const final_len = @min(cur.len, out_buf.len);
        if (final_len > 0) @memcpy(out_buf[0..final_len], cur[0..final_len]);
        return out_buf[0..final_len];
    }

    /// Forwarder to ComputedStyle.applyProperty
    static fn applyProperty(style: *ComputedStyle, prop: *const CssProperty, weight: u64, root_font_px: f32) {
        style.applyProperty(prop, weight, root_font_px);
    }

    /// Computes `ComputedStyle` for every node in `doc` into `out_styles[0..doc.nodeCount()]`
    /// in a single topological pass (`parent_id < node_id`), resolving stylesheet rules,
    /// inline `style="..."` attributes, `!important` flags, and CSS inheritance.
    static fn computeStyles(
        doc: *const Document,
        sheet: *const StyleSheet,
        out_styles: []ComputedStyle,
        root_font_px: f32,
    ) {
        let empty_bw: [0]f32 = [];
        let empty_bh: [0]f32 = [];
        Cascade.computeStylesInternal(doc, sheet, out_styles, empty_bw[0..0], empty_bh[0..0], root_font_px);
    }

    static fn computeStylesInternal(
        doc: *const Document,
        sheet: *const StyleSheet,
        out_styles: []ComputedStyle,
        box_widths: []const f32,
        box_heights: []const f32,
        root_font_px: f32,
    ) {
        const prev_vw = g_cascade_viewport_w;
        const prev_vh = g_cascade_viewport_h;
        const prev_root_lh = g_cascade_root_lh_px;
        g_cascade_viewport_w = if (std.math.isFinite(sheet.viewport_w) && sheet.viewport_w > 0.0) sheet.viewport_w else 800.0;
        g_cascade_viewport_h = if (std.math.isFinite(sheet.viewport_h) && sheet.viewport_h > 0.0) sheet.viewport_h else 600.0;
        g_cascade_root_lh_px = root_font_px * 1.2;
        defer {
            g_cascade_viewport_w = prev_vw;
            g_cascade_viewport_h = prev_vh;
            g_cascade_root_lh_px = prev_root_lh;
        }
        const total = doc.nodes.items.len;
        if (out_styles.len == 0) return;
        g_resolved_cp_pos = 0;
        out_styles[0] = ComputedStyle{};

        let effective_root_font_px: f32 = root_font_px;
        let nid: usize = 1;
        while (nid < total && nid < out_styles.len) : (nid += 1) {
            const node = &doc.nodes.items[nid];
            let style = ComputedStyle{};

            if (node.node_type != NodeType.Element) {
                if (node.node_type == NodeType.Document && std.mem.eql(u8, node.tag_name, "#shadow-root") && node.parent != NULL_NODE && @as(usize, node.parent) < nid) {
                    style.initForNode(node, &out_styles[@as(usize, node.parent)]);
                } else if (node.node_type == NodeType.Text && node.parent != NULL_NODE && @as(usize, node.parent) < nid) {
                    style.webfont = out_styles[@as(usize, node.parent)].webfont;
                }
                out_styles[nid] = style;
                continue;
            }

            let parent_style_ptr: (*const ComputedStyle)? = null;
            if (node.parent != NULL_NODE && @as(usize, node.parent) < nid) {
                parent_style_ptr = &out_styles[@as(usize, node.parent)];
            }
            style.initForNode(node, parent_style_ptr);

            let source_order: u32 = 1;
            const node_id_u32: NodeId = @intCast(nid);

            // 0a. HTML BiDi presentational hints (`dir` attribute, <bdi>, <bdo>)
            if (node.node_type == NodeType.Element) {
                const is_bdi = node.hasTag("bdi");
                const is_bdo = node.hasTag("bdo");
                if (dir_attr := node.getAttribute("dir")) {
                    const ds = std.mem.trim(u8, dir_attr, " \t\r\n");
                    if (std.ascii.eqlIgnoreCase(ds, "ltr")) {
                        style.direction = Direction.Ltr;
                        style.is_dir_auto = false;
                        style.has_explicit_direction = true;
                        style.unicode_bidi = if (is_bdo) UnicodeBidi.IsolateOverride else UnicodeBidi.Isolate;
                    } else if (std.ascii.eqlIgnoreCase(ds, "rtl")) {
                        style.direction = Direction.Rtl;
                        style.is_dir_auto = false;
                        style.has_explicit_direction = true;
                        style.unicode_bidi = if (is_bdo) UnicodeBidi.IsolateOverride else UnicodeBidi.Isolate;
                    } else if (std.ascii.eqlIgnoreCase(ds, "auto")) {
                        style.is_dir_auto = true;
                        style.has_explicit_direction = true;
                        if (node.hasTag("textarea") || node.hasTag("input")) {
                            if (dyn_val := node.getAttribute("__capsurf_form_value")) {
                                style.direction = cascadeFirstStrongInText(dyn_val);
                            } else {
                                style.direction = resolveFirstStrongDirection(doc, node_id_u32);
                            }
                        } else {
                            style.direction = resolveFirstStrongDirection(doc, node_id_u32);
                        }
                        if (node.hasTag("pre") || node.hasTag("textarea")) {
                            style.unicode_bidi = UnicodeBidi.Plaintext;
                        } else {
                            style.unicode_bidi = UnicodeBidi.Isolate;
                        }
                    } else if (is_bdi) {
                        style.is_dir_auto = true;
                        style.has_explicit_direction = true;
                        style.direction = resolveFirstStrongDirection(doc, node_id_u32);
                        style.unicode_bidi = UnicodeBidi.Isolate;
                    }
                } else if (is_bdi) {
                    style.is_dir_auto = true;
                    style.has_explicit_direction = true;
                    style.direction = resolveFirstStrongDirection(doc, node_id_u32);
                    style.unicode_bidi = UnicodeBidi.Isolate;
                }
            }

            // 0. Presentation attributes for SVG (e.g. fill)
            if (fill_attr := node.getAttribute("fill")) {
                const prop = CssProperty{
                    name: "fill",
                    value: fill_attr,
                    important: false,
                };
                const w: u64 = 0;
                style.applyProperty(&prop, w, effective_root_font_px);
            }

            // 0b. HTML Table presentational hints (`cellspacing`, `cellpadding`) at weight 0
            if (node.node_type == NodeType.Element) {
                if (node.hasTag("table")) {
                    if (cs_attr := node.getAttribute("cellspacing")) {
                        let cs_str = std.mem.trim(u8, cs_attr, " \t\r\n");
                        if (cs_str.len > 2 && std.ascii.endsWithIgnoreCase(cs_str, "px")) {
                            cs_str = std.mem.trim(u8, cs_str[0 .. cs_str.len - 2], " \t\r\n");
                        }
                        if (cs_str.len > 0 && cs_str[cs_str.len - 1] != '%') {
                            if (tbl_cs_px := std.fmt.parseFloat(f32, cs_str) catch null) {
                                if (std.math.isFinite(tbl_cs_px) && tbl_cs_px >= 0.0) {
                                    style.border_spacing_h = tbl_cs_px;
                                    style.border_spacing_v = tbl_cs_px;
                                }
                            }
                        }
                    }
                } else if (node.hasTag("td") || node.hasTag("th")) {
                    let anc = node.parent;
                    let found_tbl = false;
                    let depth_guard: usize = 0;
                    while (anc != NULL_NODE && @as(usize, anc) < doc.nodes.items.len && depth_guard < 32) : (depth_guard += 1) {
                        const an = &doc.nodes.items[@as(usize, anc)];
                        if (an.node_type == NodeType.Element && an.hasTag("table")) {
                            if (cp_attr := an.getAttribute("cellpadding")) {
                                let cp_str = std.mem.trim(u8, cp_attr, " \t\r\n");
                                if (cp_str.len > 2 && std.ascii.endsWithIgnoreCase(cp_str, "px")) {
                                    cp_str = std.mem.trim(u8, cp_str[0 .. cp_str.len - 2], " \t\r\n");
                                }
                                if (cp_str.len > 0 && cp_str[cp_str.len - 1] != '%') {
                                    if (tbl_cp_px := std.fmt.parseFloat(f32, cp_str) catch null) {
                                        if (std.math.isFinite(tbl_cp_px) && tbl_cp_px >= 0.0) {
                                            const pad_lpa = LengthPercentageOrAuto.px(tbl_cp_px);
                                            style.padding_top = pad_lpa;
                                            style.padding_right = pad_lpa;
                                            style.padding_bottom = pad_lpa;
                                            style.padding_left = pad_lpa;
                                        }
                                    }
                                }
                            }
                            found_tbl = true;
                            break;
                        }
                        anc = an.parent;
                    }
                    * = found_tbl;
                }
            }

            // 0c. HTML `width`/`height` presentational hints at weight 0 (HTML §15.3.2).
            // For replaced elements (`img`, `iframe`, `object`, `embed`, `video`), both percentage
            // and non-negative pixel dimension attributes map to CSS `width`/`height` at weight 0.
            // For `table`/`td`/`th`, only percentage hints are mapped here (px hints are handled
            // by table layout).
            if (node.node_type == NodeType.Element) {
                const is_replaced_dim_el = node.hasTag("img") || node.hasTag("iframe") || node.hasTag("object") || node.hasTag("embed") || node.hasTag("video");
                const is_table_dim_el = node.hasTag("table") || node.hasTag("td") || node.hasTag("th");
                if (is_replaced_dim_el || is_table_dim_el) {
                    if (w_attr := node.getAttribute("width")) {
                        const ws = std.mem.trim(u8, w_attr, " \t\r\n");
                        let end: usize = 0;
                        let seen_dot = false;
                        let seen_digit = false;
                        while (end < ws.len) : (end += 1) {
                            const ch = ws[end];
                            if (ch >= '0' && ch <= '9') {
                                seen_digit = true;
                            } else if (ch == '.' && !seen_dot) {
                                seen_dot = true;
                            } else {
                                break;
                            }
                        }
                        if (seen_digit) {
                            if (wp := std.fmt.parseFloat(f32, ws[0..end]) catch null) {
                                if (std.math.isFinite(wp) && wp >= 0.0) {
                                    if (end < ws.len && ws[end] == '%') {
                                        style.width = LengthPercentageOrAuto{ is_auto: false, length: CssLength{ value: wp, unit: CssUnit.Percent } };
                                    } else if (is_replaced_dim_el) {
                                        style.width = LengthPercentageOrAuto{ is_auto: false, length: CssLength{ value: wp, unit: CssUnit.Px } };
                                    }
                                }
                            }
                        }
                    }
                    if (h_attr := node.getAttribute("height")) {
                        const hs = std.mem.trim(u8, h_attr, " \t\r\n");
                        let end: usize = 0;
                        let seen_dot = false;
                        let seen_digit = false;
                        while (end < hs.len) : (end += 1) {
                            const ch = hs[end];
                            if (ch >= '0' && ch <= '9') {
                                seen_digit = true;
                            } else if (ch == '.' && !seen_dot) {
                                seen_dot = true;
                            } else {
                                break;
                            }
                        }
                        if (seen_digit) {
                            if (hp := std.fmt.parseFloat(f32, hs[0..end]) catch null) {
                                if (std.math.isFinite(hp) && hp >= 0.0) {
                                    if (end < hs.len && hs[end] == '%') {
                                        style.height = LengthPercentageOrAuto{ is_auto: false, length: CssLength{ value: hp, unit: CssUnit.Percent } };
                                    } else if (is_replaced_dim_el) {
                                        style.height = LengthPercentageOrAuto{ is_auto: false, length: CssLength{ value: hp, unit: CssUnit.Px } };
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // 1. Match stylesheet rules in source order
            const is_range_input = node.hasTag("input") && std.ascii.eqlIgnoreCase(node.getAttribute("type") ?? "", "range");
            let placeholder_color_raw: []const u8 = "";
            let placeholder_color_weight: u64 = 0;
            let has_revert_or_all = false;
            let matched_rules: [64]usize = [0; 64];
            let matched_specs: [64]u32 = [0; 64];
            let matched_visited: [64]bool = [false; 64];
            let matched_rule_cnt: usize = 0;

            const node_shadow_root = Cascade.getNodeShadowRoot(doc, node_id_u32);
            let r_i: usize = 0;
            while (r_i < sheet.rule_count) : (r_i += 1) {
                const rule = &sheet.rules[r_i];
                const is_shadow_scoped_rule = (rule.scope_shadow_root != NULL_NODE);
                if (is_shadow_scoped_rule) {
                    let matched_shadow = false;
                    let best_shadow_spec: u32 = 0;
                    let si_s: usize = 0;
                    while (si_s < rule.selectors.count) : (si_s += 1) {
                        const raw_sel = rule.selectors.selectors[si_s].raw;
                        if (node.shadow_root == rule.scope_shadow_root) {
                            if (sp := Cascade.matchHostSelector(doc, node_id_u32, raw_sel)) {
                                if (!matched_shadow || sp >= best_shadow_spec) {
                                    best_shadow_spec = sp;
                                }
                                matched_shadow = true;
                                continue;
                            }
                        }
                        if (sp := Cascade.matchSlottedSelector(doc, node_id_u32, rule.scope_shadow_root, raw_sel)) {
                            if (!matched_shadow || sp >= best_shadow_spec) {
                                best_shadow_spec = sp;
                            }
                            matched_shadow = true;
                            continue;
                        }
                        if (node_shadow_root == rule.scope_shadow_root) {
                            if (Cascade.matchHostSelector(doc, node_id_u32, raw_sel) == null &&
                                !std.ascii.startsWithIgnoreCase(std.mem.trim(u8, raw_sel, " \t\r\n"), "::slotted("))
                            {
                                const sel_ptr = &rule.selectors.selectors[si_s];
                                if (Matcher.matchesSelector(doc, node_id_u32, sel_ptr)) {
                                    const sp = sel_ptr.specificityU32();
                                    if (!matched_shadow || sp >= best_shadow_spec) {
                                        best_shadow_spec = sp;
                                    }
                                    matched_shadow = true;
                                }
                            }
                        }
                    }
                    if (matched_shadow) {
                        if (matched_rule_cnt < 64) {
                            matched_rules[matched_rule_cnt] = r_i;
                            matched_specs[matched_rule_cnt] = best_shadow_spec;
                            matched_rule_cnt += 1;
                        }
                        if (!has_revert_or_all) {
                            let cd_s: usize = 0;
                            while (cd_s < rule.decl_count) : (cd_s += 1) {
                                if (Cascade.isRevertOrAllDecl(&rule.declarations[cd_s])) {
                                    has_revert_or_all = true;
                                    break;
                                }
                            }
                        }
                        if (!has_revert_or_all) {
                            let ci_s: usize = 0;
                            while (ci_s < rule.important_count) : (ci_s += 1) {
                                if (Cascade.isRevertOrAllDecl(&rule.important_declarations[ci_s])) {
                                    has_revert_or_all = true;
                                    break;
                                }
                            }
                        }
                    }
                    if (node_shadow_root != rule.scope_shadow_root) {
                        continue;
                    }
                }
                if (!is_shadow_scoped_rule && node_shadow_root != NULL_NODE) {
                    continue;
                }
                let has_range_thumb_pseudo = false;
                let has_non_pseudo_sel = false;
                let matched_range_thumb = false;
                let matched_before_pseudo = false;
                let matched_after_pseudo = false;
                let matched_before_marker_pseudo = false;
                let matched_after_marker_pseudo = false;
                let matched_marker_pseudo = false;
                let matched_first_letter_pseudo = false;
                let matched_first_line_pseudo = false;
                let matched_webkit_scrollbar_pseudo = false;
                let matched_placeholder_pseudo = false;
                let placeholder_spec: u32 = 0;
                let si_p: usize = 0;
                while (si_p < rule.selectors.count) : (si_p += 1) {
                    const raw_sel = rule.selectors.selectors[si_p].raw;
                    let thumb_pos: usize? = std.mem.indexOf(u8, raw_sel, "::-webkit-slider-thumb");
                    if (thumb_pos == null) {
                        thumb_pos = std.mem.indexOf(u8, raw_sel, "::-moz-range-thumb");
                    }
                    if (tp := thumb_pos) {
                        has_range_thumb_pseudo = true;
                        if (is_range_input && !matched_range_thumb) {
                            const base_raw = std.mem.trim(u8, raw_sel[0..tp], " \t\r\n");
                            const base_sel_str = if (base_raw.len > 0) base_raw else "*";
                            const base_list = SelectorList.parse(base_sel_str);
                            if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                matched_range_thumb = true;
                            }
                        }
                    } else if (pp := Cascade.findPlaceholderPseudo(raw_sel)) {
                        const base_raw = std.mem.trim(u8, raw_sel[0..pp], " \t\r\n");
                        const base_sel_str = if (base_raw.len > 0) base_raw else "*";
                        const base_list = SelectorList.parse(base_sel_str);
                        if (sp := Matcher.matchBestSpecificity(doc, node_id_u32, &base_list)) {
                            if (!matched_placeholder_pseudo || sp > placeholder_spec) {
                                placeholder_spec = sp;
                            }
                            matched_placeholder_pseudo = true;
                        }
                    } else if (bmp := Cascade.findBeforeMarkerPseudo(raw_sel)) {
                        if (!matched_before_marker_pseudo) {
                            const base_raw = std.mem.trim(u8, raw_sel[0..bmp], " \t\r\n");
                            const base_sel_str = if (base_raw.len > 0) base_raw else "*";
                            const base_list = SelectorList.parse(base_sel_str);
                            if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                matched_before_marker_pseudo = true;
                            }
                        }
                    } else if (amp := Cascade.findAfterMarkerPseudo(raw_sel)) {
                        if (!matched_after_marker_pseudo) {
                            const base_raw = std.mem.trim(u8, raw_sel[0..amp], " \t\r\n");
                            const base_sel_str = if (base_raw.len > 0) base_raw else "*";
                            const base_list = SelectorList.parse(base_sel_str);
                            if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                matched_after_marker_pseudo = true;
                            }
                        }
                    } else if (bp := Cascade.findBeforePseudo(raw_sel)) {
                        if (!matched_before_pseudo) {
                            const base_raw = std.mem.trim(u8, raw_sel[0..bp], " \t\r\n");
                            const base_sel_str = if (base_raw.len > 0) base_raw else "*";
                            const base_list = SelectorList.parse(base_sel_str);
                            if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                matched_before_pseudo = true;
                            }
                        }
                    } else if (ap := Cascade.findAfterPseudo(raw_sel)) {
                        if (!matched_after_pseudo) {
                            const base_raw = std.mem.trim(u8, raw_sel[0..ap], " \t\r\n");
                            const base_sel_str = if (base_raw.len > 0) base_raw else "*";
                            const base_list = SelectorList.parse(base_sel_str);
                            if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                matched_after_pseudo = true;
                            }
                        }
                    } else if (wsp := Cascade.findWebkitScrollbarPseudo(raw_sel)) {
                        if (!matched_webkit_scrollbar_pseudo) {
                            const base_raw = std.mem.trim(u8, raw_sel[0..wsp], " \t\r\n");
                            const base_sel_str = if (base_raw.len > 0) base_raw else "*";
                            const base_list = SelectorList.parse(base_sel_str);
                            if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                matched_webkit_scrollbar_pseudo = true;
                            }
                        }
                    } else if (mp := Cascade.findMarkerPseudo(raw_sel)) {
                        if (!matched_marker_pseudo) {
                            const base_raw = std.mem.trim(u8, raw_sel[0..mp], " \t\r\n");
                            let base_buf: [256]u8 = undefined;
                            const base_sel_str = Cascade.normalizePseudoBase(base_raw, &base_buf);
                            const base_list = SelectorList.parse(base_sel_str);
                            if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                matched_marker_pseudo = true;
                            }
                        }
                    } else if (flp := Cascade.findFirstLetterPseudo(raw_sel)) {
                        if (!matched_first_letter_pseudo) {
                            const base_raw = std.mem.trim(u8, raw_sel[0..flp], " \t\r\n");
                            let base_buf: [256]u8 = undefined;
                            const base_sel_str = Cascade.normalizePseudoBase(base_raw, &base_buf);
                            const base_list = SelectorList.parse(base_sel_str);
                            if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                matched_first_letter_pseudo = true;
                            }
                        }
                    } else if (flnp := Cascade.findFirstLinePseudo(raw_sel)) {
                        if (!matched_first_line_pseudo) {
                            const base_raw = std.mem.trim(u8, raw_sel[0..flnp], " \t\r\n");
                            let base_buf: [256]u8 = undefined;
                            const base_sel_str = Cascade.normalizePseudoBase(base_raw, &base_buf);
                            const base_list = SelectorList.parse(base_sel_str);
                            if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                matched_first_line_pseudo = true;
                            }
                        }
                    } else if (std.mem.indexOf(u8, raw_sel, "::") == null && Cascade.findBeforePseudo(raw_sel) == null && Cascade.findAfterPseudo(raw_sel) == null && Cascade.findMarkerPseudo(raw_sel) == null && Cascade.findFirstLetterPseudo(raw_sel) == null && Cascade.findFirstLinePseudo(raw_sel) == null) {
                        has_non_pseudo_sel = true;
                    }
                }
                if (matched_webkit_scrollbar_pseudo) {
                    let wd_i: usize = 0;
                    while (wd_i < rule.decl_count) : (wd_i += 1) {
                        const decl = &rule.declarations[wd_i];
                        if (std.ascii.eqlIgnoreCase(decl.name, "display")) {
                            const dv = std.mem.trim(u8, decl.value, " \t\r\n");
                            if (std.ascii.eqlIgnoreCase(dv, "none")) {
                                style.webkit_scrollbar_hidden = true;
                            }
                        }
                    }
                }
                if (matched_placeholder_pseudo) {
                    let pd_i: usize = 0;
                    while (pd_i < rule.decl_count) : (pd_i += 1) {
                        const decl = &rule.declarations[pd_i];
                        if (std.ascii.eqlIgnoreCase(decl.name, "color")) {
                            const w = Cascade.packWeightLayered(false, false, rule.layer_order, placeholder_spec, source_order);
                            source_order += 1;
                            if (w >= placeholder_color_weight) {
                                placeholder_color_weight = w;
                                placeholder_color_raw = decl.value;
                            }
                        }
                    }
                    let pi_i: usize = 0;
                    while (pi_i < rule.important_count) : (pi_i += 1) {
                        const decl = &rule.important_declarations[pi_i];
                        if (std.ascii.eqlIgnoreCase(decl.name, "color")) {
                            const w = Cascade.packWeightLayered(true, false, rule.layer_order, placeholder_spec, source_order);
                            source_order += 1;
                            if (w >= placeholder_color_weight) {
                                placeholder_color_weight = w;
                                placeholder_color_raw = decl.value;
                            }
                        }
                    }
                }
                if (matched_before_pseudo || matched_after_pseudo) {
                    let pd_i: usize = 0;
                    while (pd_i < rule.decl_count) : (pd_i += 1) {
                        const decl = &rule.declarations[pd_i];
                        if (std.ascii.eqlIgnoreCase(decl.name, "content")) {
                            if (matched_before_pseudo) {
                                if (hasDynamicPseudoContent(decl.value)) {
                                    const elen = @min(decl.value.len, 128);
                                    std.mem.copyForwards(u8, style.before_content_expr_buf[0..elen], decl.value[0..elen]);
                                    style.before_content_expr_len = elen;
                                    style.has_before_content = true;
                                } else if (clen := parsePseudoContentValue(decl.value, style.before_content_buf[0..])) {
                                    style.before_content_len = clen;
                                    style.before_content_expr_len = 0;
                                    style.has_before_content = true;
                                } else {
                                    style.before_content_len = 0;
                                    style.before_content_expr_len = 0;
                                    style.has_before_content = false;
                                }
                            }
                            if (matched_after_pseudo) {
                                if (hasDynamicPseudoContent(decl.value)) {
                                    const elen = @min(decl.value.len, 128);
                                    std.mem.copyForwards(u8, style.after_content_expr_buf[0..elen], decl.value[0..elen]);
                                    style.after_content_expr_len = elen;
                                    style.has_after_content = true;
                                } else if (clen := parsePseudoContentValue(decl.value, style.after_content_buf[0..])) {
                                    style.after_content_len = clen;
                                    style.after_content_expr_len = 0;
                                    style.has_after_content = true;
                                } else {
                                    style.after_content_len = 0;
                                    style.after_content_expr_len = 0;
                                    style.has_after_content = false;
                                }
                            }
                        } else if (std.ascii.eqlIgnoreCase(decl.name, "visibility")) {
                            if (v := Visibility.parse(decl.value)) {
                                if (matched_before_pseudo) style.before_visibility = v;
                                if (matched_after_pseudo) style.after_visibility = v;
                            }
                        } else if (std.ascii.eqlIgnoreCase(decl.name, "display")) {
                            if (d := Display.parse(decl.value)) {
                                if (matched_before_pseudo) style.before_display = d;
                                if (matched_after_pseudo) style.after_display = d;
                            }
                        } else if (std.ascii.eqlIgnoreCase(decl.name, "counter-reset")) {
                            let tmp_ops: [4]CssCounterOp = [CssCounterOp{}; 4];
                            const cnt = parseCounterOps(decl.value, 0, true, &tmp_ops);
                            const take = @min(cnt, 2);
                            if (matched_before_pseudo) {
                                let ci: usize = 0;
                                while (ci < take) : (ci += 1) style.before_counter_resets[ci] = tmp_ops[ci];
                                style.before_counter_reset_count = take;
                            }
                            if (matched_after_pseudo) {
                                let ci: usize = 0;
                                while (ci < take) : (ci += 1) style.after_counter_resets[ci] = tmp_ops[ci];
                                style.after_counter_reset_count = take;
                            }
                        } else if (std.ascii.eqlIgnoreCase(decl.name, "counter-increment")) {
                            let tmp_ops: [4]CssCounterOp = [CssCounterOp{}; 4];
                            const cnt = parseCounterOps(decl.value, 1, false, &tmp_ops);
                            const take = @min(cnt, 2);
                            if (matched_before_pseudo) {
                                let ci: usize = 0;
                                while (ci < take) : (ci += 1) style.before_counter_incs[ci] = tmp_ops[ci];
                                style.before_counter_inc_count = take;
                            }
                            if (matched_after_pseudo) {
                                let ci: usize = 0;
                                while (ci < take) : (ci += 1) style.after_counter_incs[ci] = tmp_ops[ci];
                                style.after_counter_inc_count = take;
                            }
                        } else if (std.ascii.eqlIgnoreCase(decl.name, "counter-set")) {
                            let tmp_ops: [4]CssCounterOp = [CssCounterOp{}; 4];
                            const cnt = parseCounterOps(decl.value, 0, false, &tmp_ops);
                            const take = @min(cnt, 2);
                            if (matched_before_pseudo) {
                                let ci: usize = 0;
                                while (ci < take) : (ci += 1) style.before_counter_sets[ci] = tmp_ops[ci];
                                style.before_counter_set_count = take;
                            }
                            if (matched_after_pseudo) {
                                let ci: usize = 0;
                                while (ci < take) : (ci += 1) style.after_counter_sets[ci] = tmp_ops[ci];
                                style.after_counter_set_count = take;
                            }
                        } else {
                            style.applyPseudoStyleDecl(matched_before_pseudo, matched_after_pseudo, decl.name, decl.value, effective_root_font_px);
                        }
                    }
                    let pi_i: usize = 0;
                    while (pi_i < rule.important_count) : (pi_i += 1) {
                        const decl = &rule.important_declarations[pi_i];
                        if (std.ascii.eqlIgnoreCase(decl.name, "content")) {
                            if (matched_before_pseudo) {
                                if (hasDynamicPseudoContent(decl.value)) {
                                    const elen = @min(decl.value.len, 128);
                                    std.mem.copyForwards(u8, style.before_content_expr_buf[0..elen], decl.value[0..elen]);
                                    style.before_content_expr_len = elen;
                                    style.has_before_content = true;
                                } else if (clen := parsePseudoContentValue(decl.value, style.before_content_buf[0..])) {
                                    style.before_content_len = clen;
                                    style.before_content_expr_len = 0;
                                    style.has_before_content = true;
                                } else {
                                    style.before_content_len = 0;
                                    style.before_content_expr_len = 0;
                                    style.has_before_content = false;
                                }
                            }
                            if (matched_after_pseudo) {
                                if (hasDynamicPseudoContent(decl.value)) {
                                    const elen = @min(decl.value.len, 128);
                                    std.mem.copyForwards(u8, style.after_content_expr_buf[0..elen], decl.value[0..elen]);
                                    style.after_content_expr_len = elen;
                                    style.has_after_content = true;
                                } else if (clen := parsePseudoContentValue(decl.value, style.after_content_buf[0..])) {
                                    style.after_content_len = clen;
                                    style.after_content_expr_len = 0;
                                    style.has_after_content = true;
                                } else {
                                    style.after_content_len = 0;
                                    style.after_content_expr_len = 0;
                                    style.has_after_content = false;
                                }
                            }
                        } else if (std.ascii.eqlIgnoreCase(decl.name, "visibility")) {
                            if (v := Visibility.parse(decl.value)) {
                                if (matched_before_pseudo) style.before_visibility = v;
                                if (matched_after_pseudo) style.after_visibility = v;
                            }
                        } else if (std.ascii.eqlIgnoreCase(decl.name, "display")) {
                            if (d := Display.parse(decl.value)) {
                                if (matched_before_pseudo) style.before_display = d;
                                if (matched_after_pseudo) style.after_display = d;
                            }
                        } else if (std.ascii.eqlIgnoreCase(decl.name, "counter-reset")) {
                            let tmp_ops: [4]CssCounterOp = [CssCounterOp{}; 4];
                            const cnt = parseCounterOps(decl.value, 0, true, &tmp_ops);
                            const take = @min(cnt, 2);
                            if (matched_before_pseudo) {
                                let ci: usize = 0;
                                while (ci < take) : (ci += 1) style.before_counter_resets[ci] = tmp_ops[ci];
                                style.before_counter_reset_count = take;
                            }
                            if (matched_after_pseudo) {
                                let ci: usize = 0;
                                while (ci < take) : (ci += 1) style.after_counter_resets[ci] = tmp_ops[ci];
                                style.after_counter_reset_count = take;
                            }
                        } else if (std.ascii.eqlIgnoreCase(decl.name, "counter-increment")) {
                            let tmp_ops: [4]CssCounterOp = [CssCounterOp{}; 4];
                            const cnt = parseCounterOps(decl.value, 1, false, &tmp_ops);
                            const take = @min(cnt, 2);
                            if (matched_before_pseudo) {
                                let ci: usize = 0;
                                while (ci < take) : (ci += 1) style.before_counter_incs[ci] = tmp_ops[ci];
                                style.before_counter_inc_count = take;
                            }
                            if (matched_after_pseudo) {
                                let ci: usize = 0;
                                while (ci < take) : (ci += 1) style.after_counter_incs[ci] = tmp_ops[ci];
                                style.after_counter_inc_count = take;
                            }
                        } else if (std.ascii.eqlIgnoreCase(decl.name, "counter-set")) {
                            let tmp_ops: [4]CssCounterOp = [CssCounterOp{}; 4];
                            const cnt = parseCounterOps(decl.value, 0, false, &tmp_ops);
                            const take = @min(cnt, 2);
                            if (matched_before_pseudo) {
                                let ci: usize = 0;
                                while (ci < take) : (ci += 1) style.before_counter_sets[ci] = tmp_ops[ci];
                                style.before_counter_set_count = take;
                            }
                            if (matched_after_pseudo) {
                                let ci: usize = 0;
                                while (ci < take) : (ci += 1) style.after_counter_sets[ci] = tmp_ops[ci];
                                style.after_counter_set_count = take;
                            }
                        } else {
                            style.applyPseudoStyleDecl(matched_before_pseudo, matched_after_pseudo, decl.name, decl.value, effective_root_font_px);
                        }
                    }
                }
                if (matched_before_marker_pseudo || matched_after_marker_pseudo) {
                    let bmd_i: usize = 0;
                    while (bmd_i < rule.decl_count) : (bmd_i += 1) {
                        const decl = &rule.declarations[bmd_i];
                        if (std.ascii.eqlIgnoreCase(decl.name, "content")) {
                            if (matched_before_marker_pseudo) {
                                if (clen := parsePseudoContentValue(decl.value, style.before_marker_content_buf[0..])) {
                                    style.before_marker_content_len = clen;
                                    style.has_before_marker_content = true;
                                }
                            }
                            if (matched_after_marker_pseudo) {
                                if (clen := parsePseudoContentValue(decl.value, style.after_marker_content_buf[0..])) {
                                    style.after_marker_content_len = clen;
                                    style.has_after_marker_content = true;
                                }
                            }
                        }
                    }
                }
                if (matched_marker_pseudo) {
                    let md_i: usize = 0;
                    while (md_i < rule.decl_count) : (md_i += 1) {
                        const decl = &rule.declarations[md_i];
                        Cascade.applyMarkerDecl(*style, decl, effective_root_font_px);
                    }
                    let mi_i: usize = 0;
                    while (mi_i < rule.important_count) : (mi_i += 1) {
                        const decl = &rule.important_declarations[mi_i];
                        Cascade.applyMarkerDecl(*style, decl, effective_root_font_px);
                    }
                }
                if (matched_first_letter_pseudo) {
                    let fld_i: usize = 0;
                    while (fld_i < rule.decl_count) : (fld_i += 1) {
                        Cascade.applyFirstLetterDecl(*style, &rule.declarations[fld_i]);
                    }
                    let fli_i: usize = 0;
                    while (fli_i < rule.important_count) : (fli_i += 1) {
                        Cascade.applyFirstLetterDecl(*style, &rule.important_declarations[fli_i]);
                    }
                }
                if (matched_first_line_pseudo) {
                    let flnd_i: usize = 0;
                    while (flnd_i < rule.decl_count) : (flnd_i += 1) {
                        Cascade.applyFirstLineDecl(*style, &rule.declarations[flnd_i]);
                    }
                    let flni_i: usize = 0;
                    while (flni_i < rule.important_count) : (flni_i += 1) {
                        Cascade.applyFirstLineDecl(*style, &rule.important_declarations[flni_i]);
                    }
                }
                if (is_shadow_scoped_rule) {
                    continue;
                }
                if (has_range_thumb_pseudo && !has_non_pseudo_sel) {
                    if (matched_range_thumb) {
                        let d_i: usize = 0;
                        while (d_i < rule.decl_count) : (d_i += 1) {
                            const decl = &rule.declarations[d_i];
                            if (std.ascii.eqlIgnoreCase(decl.name, "background-color") || std.ascii.eqlIgnoreCase(decl.name, "background")) {
                                if (c := Cascade.parseColorTokenFromShorthand(decl.value)) {
                                    const w = Cascade.packWeight(false, false, 0, source_order);
                                    source_order += 1;
                                    if (style.tryClaimSlot(PROP_ACCENT_COLOR, w)) {
                                        style.has_accent_color = true;
                                        style.accent_color = c;
                                    }
                                }
                            }
                        }
                        let imp_i: usize = 0;
                        while (imp_i < rule.important_count) : (imp_i += 1) {
                            const decl = &rule.important_declarations[imp_i];
                            if (std.ascii.eqlIgnoreCase(decl.name, "background-color") || std.ascii.eqlIgnoreCase(decl.name, "background")) {
                                if (c := Cascade.parseColorTokenFromShorthand(decl.value)) {
                                    const w = Cascade.packWeight(false, false, 0, source_order);
                                    source_order += 1;
                                    if (style.tryClaimSlot(PROP_ACCENT_COLOR, w)) {
                                        style.has_accent_color = true;
                                        style.accent_color = c;
                                    }
                                }
                            }
                        }
                    }
                    continue;
                }
                if (!has_non_pseudo_sel && rule.selectors.count > 0) {
                    continue;
                }
                let vis_only = false;
                if (best_spec := Matcher.matchBestSpecificityWithVisited(doc, node_id_u32, &rule.selectors, &vis_only)) {
                    if (matched_rule_cnt < 64) {
                        matched_rules[matched_rule_cnt] = r_i;
                        matched_specs[matched_rule_cnt] = best_spec;
                        matched_visited[matched_rule_cnt] = vis_only;
                        matched_rule_cnt += 1;
                    }
                    if (!has_revert_or_all) {
                        let cd_c: usize = 0;
                        while (cd_c < rule.decl_count) : (cd_c += 1) {
                            if (Cascade.isRevertOrAllDecl(&rule.declarations[cd_c])) {
                                has_revert_or_all = true;
                                break;
                            }
                        }
                    }
                    if (!has_revert_or_all) {
                        let ci_c: usize = 0;
                        while (ci_c < rule.important_count) : (ci_c += 1) {
                            if (Cascade.isRevertOrAllDecl(&rule.important_declarations[ci_c])) {
                                has_revert_or_all = true;
                                break;
                            }
                        }
                    }
                }
            }

            const clean_inline_style = if (node.inline_style.len > 0) sanitizeInlineStyle(node.inline_style) else "";
            if (!has_revert_or_all && clean_inline_style.len > 0) {
                let it_chk = std.mem.splitScalar(u8, clean_inline_style, ';');
                while (raw_decl := it_chk.next()) {
                    if (prop := StyleSheet.parsePropertyNormalized(raw_decl)) {
                        if (Cascade.isRevertOrAllDecl(&prop)) {
                            has_revert_or_all = true;
                            break;
                        }
                    }
                }
            }

            if (!has_revert_or_all) {
                // Pass 0: seed registered @property initial values
                if (sheet.property_rule_count > 0) {
                    let pri: usize = 0;
                    while (pri < sheet.property_rule_count) : (pri += 1) {
                        const pr = &sheet.property_rules[pri];
                        if (pr.has_initial) {
                            if (!pr.inherits || style.getCustomProp(pr.name) == null) {
                                style.setCustomProp(pr.name, pr.initial_value, 0);
                            }
                        }
                    }
                }
                // Pass 1: custom properties (--*) across all matched rules and inline style before regular properties
                let cp_order: u32 = source_order;
                let cp_mr_i: usize = 0;
                while (cp_mr_i < matched_rule_cnt) : (cp_mr_i += 1) {
                    const rule = &sheet.rules[matched_rules[cp_mr_i]];
                    const best_spec = matched_specs[cp_mr_i];
                    let cd_i: usize = 0;
                    while (cd_i < rule.decl_count) : (cd_i += 1) {
                        const dname = std.mem.trim(u8, rule.declarations[cd_i].name, " \t\r\n");
                        if (ComputedStyle.isCustomPropName(dname) && sheet.isCustomPropValueValid(dname, rule.declarations[cd_i].value)) {
                            const w = Cascade.packWeightLayeredScoped(false, false, rule.scope_shadow_root != NULL_NODE, rule.layer_order, best_spec, cp_order + @as(u32, @intCast(cd_i)));
                            style.applyProperty(&rule.declarations[cd_i], w, effective_root_font_px);
                        }
                    }
                    let cimp_i: usize = 0;
                    while (cimp_i < rule.important_count) : (cimp_i += 1) {
                        const iname = std.mem.trim(u8, rule.important_declarations[cimp_i].name, " \t\r\n");
                        if (ComputedStyle.isCustomPropName(iname) && sheet.isCustomPropValueValid(iname, rule.important_declarations[cimp_i].value)) {
                            const w = Cascade.packWeightLayeredScoped(true, false, rule.scope_shadow_root != NULL_NODE, rule.layer_order, best_spec, cp_order + @as(u32, @intCast(rule.decl_count + cimp_i)));
                            style.applyProperty(&rule.important_declarations[cimp_i], w, effective_root_font_px);
                        }
                    }
                    cp_order += @as(u32, @intCast(rule.decl_count + rule.important_count));
                }
                if (clean_inline_style.len > 0) {
                    let it_cp = std.mem.splitScalar(u8, clean_inline_style, ';');
                    while (raw_decl := it_cp.next()) {
                        if (prop := StyleSheet.parsePropertyNormalized(raw_decl)) {
                            const pname = std.mem.trim(u8, prop.name, " \t\r\n");
                            if (ComputedStyle.isCustomPropName(pname) && sheet.isCustomPropValueValid(pname, prop.value)) {
                                const w = Cascade.packWeightLayered(prop.important, true, UNLAYERED_ORDER, 0, cp_order);
                                style.applyProperty(&prop, w, effective_root_font_px);
                            }
                            cp_order += 1;
                        }
                    }
                }
                style.resolveAllCustomProps();

                // SVG presentation attributes with var() support (weight 0 so author CSS overrides)
                if (node.node_type == NodeType.Element) {
                    if (sw_attr := node.getAttribute("stroke-width")) {
                        const sw_prop = CssProperty{ name: "stroke-width", value: sw_attr, important: false };
                        const sw_w: u64 = 0;
                        style.applyProperty(&sw_prop, sw_w, effective_root_font_px);
                    }
                    if (clip_attr := node.getAttribute("clip")) {
                        const cl_prop = CssProperty{ name: "clip", value: clip_attr, important: false };
                        const cl_w: u64 = 0;
                        style.applyProperty(&cl_prop, cl_w, effective_root_font_px);
                    }
                }

                // Pass 2: regular declarations across all matched rules
                let mr_i: usize = 0;
                while (mr_i < matched_rule_cnt) : (mr_i += 1) {
                    const rule = &sheet.rules[matched_rules[mr_i]];
                    const best_spec = matched_specs[mr_i];
                    const rule_vis_only = matched_visited[mr_i];
                    // Normal declarations
                    let d_i: usize = 0;
                    while (d_i < rule.decl_count) : (d_i += 1) {
                        const w = Cascade.packWeightLayeredScoped(false, false, rule.scope_shadow_root != NULL_NODE, rule.layer_order, best_spec, source_order);
                        source_order += 1;
                        const dname = std.mem.trim(u8, rule.declarations[d_i].name, " \t\r\n");
                        if (!ComputedStyle.isCustomPropName(dname) && (!rule_vis_only || Cascade.isVisitedAllowedProp(dname))) {
                            Cascade.applyPropertyWithCq(&style, &rule.declarations[d_i], w, doc, node_id_u32, out_styles, box_widths, box_heights, effective_root_font_px);
                        }
                    }
                    // !important declarations
                    let imp_i: usize = 0;
                    while (imp_i < rule.important_count) : (imp_i += 1) {
                        const w = Cascade.packWeightLayeredScoped(true, false, rule.scope_shadow_root != NULL_NODE, rule.layer_order, best_spec, source_order);
                        source_order += 1;
                        const iname = std.mem.trim(u8, rule.important_declarations[imp_i].name, " \t\r\n");
                        if (!ComputedStyle.isCustomPropName(iname) && (!rule_vis_only || Cascade.isVisitedAllowedProp(iname))) {
                            Cascade.applyPropertyWithCq(&style, &rule.important_declarations[imp_i], w, doc, node_id_u32, out_styles, box_widths, box_heights, effective_root_font_px);
                        }
                    }
                }

                // 2. Apply inline `style="..."` regular declarations (`is_inline = true`, bit 62 set)
                if (clean_inline_style.len > 0) {
                    let it = std.mem.splitScalar(u8, clean_inline_style, ';');
                    while (raw_decl := it.next()) {
                        if (prop := StyleSheet.parsePropertyNormalized(raw_decl)) {
                            const w = Cascade.packWeightLayered(prop.important, true, UNLAYERED_ORDER, 0, source_order);
                            source_order += 1;
                            const pname = std.mem.trim(u8, prop.name, " \t\r\n");
                            if (!ComputedStyle.isCustomPropName(pname)) {
                                Cascade.applyPropertyWithCq(&style, &prop, w, doc, node_id_u32, out_styles, box_widths, box_heights, effective_root_font_px);
                            }
                        }
                    }
                }
            } else {
                // Revert / All path: collect, sort by weight ascending, resolve revert/revert-layer/revert-rule/all, and replay
                let decls: [256]MatchedDeclEntry = [MatchedDeclEntry{}; 256];
                let decl_count: usize = 0;
                let mr_i: usize = 0;
                while (mr_i < matched_rule_cnt) : (mr_i += 1) {
                    const rule = &sheet.rules[matched_rules[mr_i]];
                    const best_spec = matched_specs[mr_i];
                    const rule_vis_only = matched_visited[mr_i];
                    const rid: u32 = @intCast(matched_rules[mr_i] + 1);
                    let d_i: usize = 0;
                    while (d_i < rule.decl_count) : (d_i += 1) {
                        const w = Cascade.packWeightLayeredScoped(false, false, rule.scope_shadow_root != NULL_NODE, rule.layer_order, best_spec, source_order);
                        source_order += 1;
                        Cascade.appendDeclForRevert(decls[0..], &decl_count, &rule.declarations[d_i], w, rule.layer_order, rid, rule.scope_shadow_root, false, false, rule_vis_only);
                    }
                    let imp_i: usize = 0;
                    while (imp_i < rule.important_count) : (imp_i += 1) {
                        const w = Cascade.packWeightLayeredScoped(true, false, rule.scope_shadow_root != NULL_NODE, rule.layer_order, best_spec, source_order);
                        source_order += 1;
                        Cascade.appendDeclForRevert(decls[0..], &decl_count, &rule.important_declarations[imp_i], w, rule.layer_order, rid, rule.scope_shadow_root, false, true, rule_vis_only);
                    }
                }
                if (clean_inline_style.len > 0) {
                    let it = std.mem.splitScalar(u8, clean_inline_style, ';');
                    while (raw_decl := it.next()) {
                        if (prop := StyleSheet.parsePropertyNormalized(raw_decl)) {
                            const w = Cascade.packWeightLayered(prop.important, true, UNLAYERED_ORDER, 0, source_order);
                            source_order += 1;
                            Cascade.appendDeclForRevert(decls[0..], &decl_count, &prop, w, UNLAYERED_ORDER, 0x7FFFFFFF, NULL_NODE, true, prop.important, false);
                        }
                    }
                }

                // Insertion sort ascending by weight
                let si_s: usize = 1;
                while (si_s < decl_count) : (si_s += 1) {
                    const key = decls[si_s];
                    let sj: usize = si_s;
                    while (sj > 0 && decls[sj - 1].weight > key.weight) : (sj -= 1) {
                        decls[sj] = decls[sj - 1];
                    }
                    decls[sj] = key;
                }

                // Pre-resolve non-revert custom properties into a probe style so var() in `--*`
                // can be expanded before checking revert / revert-layer / revert-rule.
                let probe_style = style;
                let cp_p1: usize = 0;
                while (cp_p1 < decl_count) : (cp_p1 += 1) {
                    const p_name = std.mem.trim(u8, decls[cp_p1].prop.name, " \t\r\n");
                    if (!std.mem.startsWith(u8, p_name, "--")) continue;
                    const p_val = std.mem.trim(u8, decls[cp_p1].prop.value, " \t\r\n");
                    if (!isCssRevertKeyword(p_val) && !ComputedStyle.hasVarCallIgnoreCase(p_val)) {
                        probe_style.applyProperty(&decls[cp_p1].prop, decls[cp_p1].weight, effective_root_font_px);
                    }
                }
                let cp_p2: usize = 0;
                while (cp_p2 < decl_count) : (cp_p2 += 1) {
                    const p_name = std.mem.trim(u8, decls[cp_p2].prop.name, " \t\r\n");
                    if (!std.mem.startsWith(u8, p_name, "--")) continue;
                    const p_val = std.mem.trim(u8, decls[cp_p2].prop.value, " \t\r\n");
                    if (ComputedStyle.hasVarCallIgnoreCase(p_val)) {
                        let cp_buf: [1024]u8 = undefined;
                        let cp_syn_inv = false;
                        let cp_cmp_inv = false;
                        const resolved_cp = probe_style.resolveVarExprBuf(p_val, &cp_buf, &cp_syn_inv, &cp_cmp_inv);
                        if (!cp_syn_inv && !cp_cmp_inv && !isCssRevertKeyword(std.mem.trim(u8, resolved_cp, " \t\r\n"))) {
                            probe_style.applyProperty(&decls[cp_p2].prop, decls[cp_p2].weight, effective_root_font_px);
                        }
                    }
                }

                // Resolve revert / revert-layer / revert-rule / all
                let has_rev_w = false;
                let rev_w_inline = false;
                let rev_w_layer: u16 = 0;
                let has_rev_h = false;
                let rev_h_inline = false;
                let rev_h_layer: u16 = 0;
                let di: usize = 0;
                while (di < decl_count) : (di += 1) {
                    const cur = &decls[di];
                    const dname = std.mem.trim(u8, cur.prop.name, " \t\r\n");
                    let dval = std.mem.trim(u8, cur.prop.value, " \t\r\n");
                    let var_buf: [1024]u8 = undefined;
                    if (ComputedStyle.hasVarCallIgnoreCase(dval)) {
                        let syn_inv = false;
                        let cmp_inv = false;
                        const resolved = probe_style.resolveVarExprBuf(dval, &var_buf, &syn_inv, &cmp_inv);
                        if (!syn_inv && !cmp_inv) {
                            dval = std.mem.trim(u8, resolved, " \t\r\n");
                        }
                    }
                    const is_all = std.ascii.eqlIgnoreCase(dname, "all");
                    const is_rev = std.ascii.eqlIgnoreCase(dval, "revert");
                    const is_rev_layer = std.ascii.eqlIgnoreCase(dval, "revert-layer");
                    const is_rev_rule = std.ascii.eqlIgnoreCase(dval, "revert-rule");
                    if (is_all || is_rev || is_rev_layer || is_rev_rule) {
                        const keep_all_for_replay = is_all && (std.ascii.eqlIgnoreCase(dval, "initial") || std.ascii.eqlIgnoreCase(dval, "unset"));
                        if (!keep_all_for_replay) {
                            decls[di].cancelled = true;
                        }
                        if (is_rev) {
                            if (is_all || Cascade.propsOverlapForRevert(dname, "width")) {
                                style.width = LengthPercentageOrAuto.autoVal();
                                style.width_reverted_to_ua = true;
                                has_rev_w = true;
                                rev_w_inline = cur.is_inline;
                                rev_w_layer = cur.layer_order;
                            }
                            if (is_all || Cascade.propsOverlapForRevert(dname, "height")) {
                                style.height = LengthPercentageOrAuto.autoVal();
                                style.height_reverted_to_ua = true;
                                has_rev_h = true;
                                rev_h_inline = cur.is_inline;
                                rev_h_layer = cur.layer_order;
                            }
                        } else if (is_rev_layer) {
                            if (has_rev_w && (is_all || Cascade.propsOverlapForRevert(dname, "width"))) {
                                if ((cur.is_inline && rev_w_inline) || (!cur.is_inline && !rev_w_inline && rev_w_layer >= cur.layer_order)) {
                                    style.width_reverted_to_ua = false;
                                    has_rev_w = false;
                                }
                            }
                            if (has_rev_h && (is_all || Cascade.propsOverlapForRevert(dname, "height"))) {
                                if ((cur.is_inline && rev_h_inline) || (!cur.is_inline && !rev_h_inline && rev_h_layer >= cur.layer_order)) {
                                    style.height_reverted_to_ua = false;
                                    has_rev_h = false;
                                }
                            }
                        }
                        let pj: usize = 0;
                        while (pj < di) : (pj += 1) {
                            if (decls[pj].cancelled) continue;
                            const pname = std.mem.trim(u8, decls[pj].prop.name, " \t\r\n");
                            if (cur.is_visited_only) {
                                if (is_all) {
                                    if (!Cascade.isVisitedAllowedProp(pname)) continue;
                                } else if (!Cascade.isVisitedAllowedProp(dname)) {
                                    continue;
                                }
                            }
                            if (is_all && (std.mem.startsWith(u8, pname, "--") || std.ascii.eqlIgnoreCase(pname, "direction") || std.ascii.eqlIgnoreCase(pname, "unicode-bidi"))) {
                                continue;
                            }
                            if (!is_all && !Cascade.propsOverlapForRevert(dname, pname)) {
                                continue;
                            }
                            if (is_rev_rule) {
                                if (decls[pj].rule_id == cur.rule_id) {
                                    decls[pj].cancelled = true;
                                }
                            } else if (is_rev_layer) {
                                if (cur.is_inline) {
                                    if (decls[pj].is_inline) {
                                        decls[pj].cancelled = true;
                                    }
                                } else if (!decls[pj].is_inline && decls[pj].scope_shadow_root == cur.scope_shadow_root && decls[pj].layer_order >= cur.layer_order) {
                                    decls[pj].cancelled = true;
                                }
                            } else {
                                // `revert` or `all: initial/unset/inherit/revert`
                                decls[pj].cancelled = true;
                            }
                        }
                    }
                }

                // Seed registered @property initial values before replay
                if (sheet.property_rule_count > 0) {
                    let pri: usize = 0;
                    while (pri < sheet.property_rule_count) : (pri += 1) {
                        const pr = &sheet.property_rules[pri];
                        if (pr.has_initial) {
                            if (!pr.inherits || style.getCustomProp(pr.name) == null) {
                                style.setCustomProp(pr.name, pr.initial_value, 0);
                            }
                        }
                    }
                }
                // Replay custom properties first, then direction/writing-mode so logical properties resolve accurately, then regular properties
                let r_c: usize = 0;
                while (r_c < decl_count) : (r_c += 1) {
                    if (decls[r_c].cancelled) continue;
                    const dname = std.mem.trim(u8, decls[r_c].prop.name, " \t\r\n");
                    if (ComputedStyle.isCustomPropName(dname) && sheet.isCustomPropValueValid(dname, decls[r_c].prop.value)) {
                        style.applyProperty(&decls[r_c].prop, decls[r_c].weight, effective_root_font_px);
                    }
                }
                style.resolveAllCustomProps();
                let r_dw: usize = 0;
                while (r_dw < decl_count) : (r_dw += 1) {
                    if (decls[r_dw].cancelled) continue;
                    const dname = std.mem.trim(u8, decls[r_dw].prop.name, " \t\r\n");
                    if (std.ascii.eqlIgnoreCase(dname, "direction") || std.ascii.eqlIgnoreCase(dname, "writing-mode")) {
                        Cascade.applyPropertyWithCq(&style, &decls[r_dw].prop, decls[r_dw].weight, doc, node_id_u32, out_styles, box_widths, box_heights, effective_root_font_px);
                    }
                }
                let r_p: usize = 0;
                while (r_p < decl_count) : (r_p += 1) {
                    if (decls[r_p].cancelled) continue;
                    const dname = std.mem.trim(u8, decls[r_p].prop.name, " \t\r\n");
                    if (!ComputedStyle.isCustomPropName(dname)) {
                        if (std.ascii.eqlIgnoreCase(dname, "all")) {
                            const aval = std.mem.trim(u8, decls[r_p].prop.value, " \t\r\n");
                            if (decls[r_p].is_visited_only) {
                                if (std.ascii.eqlIgnoreCase(aval, "initial") || std.ascii.eqlIgnoreCase(aval, "unset")) {
                                    if (std.ascii.eqlIgnoreCase(aval, "unset")) {
                                        if (ps := parent_style_ptr) {
                                            style.color = ps.color;
                                            style.inherited_color = ps.color;
                                        } else {
                                            style.color = CssColor.rgb(0, 0, 0);
                                        }
                                    } else {
                                        style.color = CssColor.rgb(0, 0, 0);
                                    }
                                    style.background_color = CssColor.rgba(0, 0, 0, 0);
                                    style.border_top_color = CssColor.rgba(0, 0, 0, 0);
                                    style.border_right_color = CssColor.rgba(0, 0, 0, 0);
                                    style.border_bottom_color = CssColor.rgba(0, 0, 0, 0);
                                    style.border_left_color = CssColor.rgba(0, 0, 0, 0);
                                    style.has_border_top_color = false;
                                    style.has_border_right_color = false;
                                    style.has_border_bottom_color = false;
                                    style.has_border_left_color = false;
                                    style.text_decoration_color = CssColor.rgba(0, 0, 0, 0);
                                    style.has_text_decoration_color = false;
                                    style.caret_color = CssColor.rgba(0, 0, 0, 0);
                                    style.has_caret_color = false;
                                }
                                continue;
                            }
                            if (std.ascii.eqlIgnoreCase(aval, "initial") || std.ascii.eqlIgnoreCase(aval, "unset")) {
                                const saved_dir = style.direction;
                                const saved_exp_dir = style.has_explicit_direction;
                                const saved_dir_auto = style.is_dir_auto;
                                const saved_p_dir = style.parent_direction;
                                const saved_p_wm = style.parent_writing_mode;
                                const saved_bidi = style.unicode_bidi;
                                const saved_dir_w = style.weights[PROP_DIRECTION];
                                const saved_bidi_w = style.weights[PROP_UNICODE_BIDI];
                                const saved_cp = style.custom_props;
                                const saved_cp_cnt = style.custom_prop_count;
                                style = ComputedStyle{};
                                style.display = Display.inlineFlow();
                                if (std.ascii.eqlIgnoreCase(aval, "unset")) {
                                    if (ps := parent_style_ptr) {
                                        style.visibility = ps.visibility;
                                        style.color = ps.color;
                                        style.inherited_color = ps.color;
                                        style.font_size_px = ps.font_size_px;
                                        style.font_weight = ps.font_weight;
                                        style.has_line_height = ps.has_line_height;
                                        style.line_height_is_number = ps.line_height_is_number;
                                        style.line_height_number = ps.line_height_number;
                                        style.line_height_px = if (ps.line_height_is_number) (style.font_size_px * ps.line_height_number) else ps.line_height_px;
                                        style.white_space = ps.white_space;
                                        style.tab_size = ps.tab_size;
                                        style.tab_size_is_length = ps.tab_size_is_length;
                                        style.has_own_tab_size_lpa = false;
                                        style.writing_mode = ps.writing_mode;
                                        style.overflow_wrap = ps.overflow_wrap;
                                        style.line_break = ps.line_break;
                                        style.list_style_type = ps.list_style_type;
                                        style.list_style_position = ps.list_style_position;
                                        if (ps.font_family_len > 0) {
                                            const copy_len = @min(ps.font_family_len, style.font_family_buf.len);
                                            @memcpy(style.font_family_buf[0..copy_len], ps.font_family_buf[0..copy_len]);
                                            style.font_family_len = copy_len;
                                        }
                                    }
                                }
                                style.direction = saved_dir;
                                style.has_explicit_direction = saved_exp_dir;
                                style.is_dir_auto = saved_dir_auto;
                                style.parent_direction = saved_p_dir;
                                style.parent_writing_mode = saved_p_wm;
                                style.unicode_bidi = saved_bidi;
                                style.weights[PROP_DIRECTION] = saved_dir_w;
                                style.weights[PROP_UNICODE_BIDI] = saved_bidi_w;
                                style.custom_props = saved_cp;
                                style.custom_prop_count = saved_cp_cnt;
                                style.has_all_shorthand = true;
                            }
                            continue;
                        }
                        if (decls[r_p].is_visited_only && !Cascade.isVisitedAllowedProp(dname)) {
                            continue;
                        }
                        Cascade.applyPropertyWithCq(&style, &decls[r_p].prop, decls[r_p].weight, doc, node_id_u32, out_styles, box_widths, box_heights, effective_root_font_px);
                    }
                }
            }

            if (placeholder_color_raw.len > 0) {
                const ph_v1 = style.resolveVarValue(placeholder_color_raw);
                let attr_buf: [256]u8 = [0; 256];
                const ph_v2 = Cascade.expandCssAttrInValue(ph_v1, node, attr_buf[0..]);
                const ph_v3 = style.resolveVarValue(ph_v2);
                const ph_trimmed = std.mem.trim(u8, ph_v3, " \t\r\n");
                if (ph_trimmed.len > 0) {
                    if (ph_col := CssColor.parse(ph_trimmed)) {
                        style.placeholder_color = ph_col;
                        style.has_placeholder_color = true;
                    }
                }
            }

            if (style.has_own_tab_size_lpa) {
                const ts_px = style.own_tab_size_lpa.resolvePx(0.0, style.font_size_px, effective_root_font_px, 0.0, 0.0);
                if (std.math.isFinite(ts_px) && ts_px >= 0.0) {
                    style.tab_size = ts_px;
                    style.tab_size_is_length = true;
                }
            }

            if (style.has_own_border_spacing_lpa) {
                const bs_h = style.own_border_spacing_h_lpa.resolvePx(0.0, style.font_size_px, effective_root_font_px, g_cascade_viewport_w, g_cascade_viewport_h);
                const bs_v = style.own_border_spacing_v_lpa.resolvePx(0.0, style.font_size_px, effective_root_font_px, g_cascade_viewport_w, g_cascade_viewport_h);
                if (std.math.isFinite(bs_h) && bs_h >= 0.0 && std.math.isFinite(bs_v) && bs_v >= 0.0) {
                    style.border_spacing_h = bs_h;
                    style.border_spacing_v = bs_v;
                }
            }

            if (style.has_own_word_spacing_lpa) {
                const ws_px = style.own_word_spacing_lpa.resolvePx(0.0, style.font_size_px, effective_root_font_px, g_cascade_viewport_w, g_cascade_viewport_h);
                if (std.math.isFinite(ws_px)) {
                    style.word_spacing_px = ws_px;
                }
            }

            if (sheet.font_face_count > 0 && style.font_family_len > 0) {
                style.webfont = WebfontStyleMetrics.resolveForFamily(
                    style.font_family_buf[0..style.font_family_len],
                    sheet.font_faces[0..sheet.font_face_count],
                );
            }

            if (sheet.counter_style_count > 0 && style.custom_list_style_len > 0) {
                const cs_name = style.custom_list_style_buf[0..style.custom_list_style_len];
                if (resolved_lt := sheet.resolveCounterStyleExtends(cs_name)) {
                    style.list_style_type = resolved_lt;
                }
                if (cs_entry := sheet.findCounterStyle(cs_name)) {
                    if (cs_entry.has_prefix) {
                        const ptake = @min(cs_entry.prefix.len, 16);
                        if (ptake > 0) {
                            std.mem.copyForwards(u8, style.counter_prefix_buf[0..ptake], cs_entry.prefix[0..ptake]);
                        }
                        style.counter_prefix_len = ptake;
                        style.has_custom_counter_prefix = true;
                    }
                    if (cs_entry.has_suffix) {
                        const stake = @min(cs_entry.suffix.len, 16);
                        if (stake > 0) {
                            std.mem.copyForwards(u8, style.counter_suffix_buf[0..stake], cs_entry.suffix[0..stake]);
                        }
                        style.counter_suffix_len = stake;
                        style.has_custom_counter_suffix = true;
                    }
                }
            }

            if (node_id_u32 == doc.root_element && style.display.isContents()) {
                style.display = Display.block();
            }

            if (style.display.isWebkitBox()) {
                if (style.box_orient == BoxOrient.Vertical && style.webkit_line_clamp > 0) {
                    style.display = Display.flowRoot();
                    style.is_line_clamped = true;
                } else {
                    style.flex_direction = if (style.box_orient == BoxOrient.Vertical) FlexDirection.Column else FlexDirection.Row;
                }
            }

            if (style.has_bg_light_dark) {
                style.background_color = if (style.color_scheme.isDarkUsed()) style.bg_dark_color else style.bg_light_color;
            }
            if (style.has_color_light_dark) {
                style.color = if (style.color_scheme.isDarkUsed()) style.color_dark else style.color_light;
            } else if (node_id_u32 == doc.root_element && style.weights[PROP_COLOR] == 0 && style.color_scheme.isDarkUsed()) {
                style.color = CssColor.rgb(255, 255, 255);
            }
            if (style.has_border_top_light_dark) {
                style.border_top_color = if (style.color_scheme.isDarkUsed()) style.border_top_dark_color else style.border_top_light_color;
            }
            if (style.has_border_right_light_dark) {
                style.border_right_color = if (style.color_scheme.isDarkUsed()) style.border_right_dark_color else style.border_right_light_color;
            }
            if (style.has_border_bottom_light_dark) {
                style.border_bottom_color = if (style.color_scheme.isDarkUsed()) style.border_bottom_dark_color else style.border_bottom_light_color;
            }
            if (style.has_border_left_light_dark) {
                style.border_left_color = if (style.color_scheme.isDarkUsed()) style.border_left_dark_color else style.border_left_light_color;
            }

            if (node.parent != NULL_NODE && @as(usize, node.parent) < doc.nodes.items.len) {
                const p_node = &doc.nodes.items[@as(usize, node.parent)];
                if (p_node.hasTag("details") && !p_node.hasAttribute("open")) {
                    let first_sum: NodeId = NULL_NODE;
                    let ch = p_node.first_child;
                    while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
                        const ch_node = &doc.nodes.items[@as(usize, ch)];
                        if (ch_node.node_type == .Element && ch_node.hasTag("summary")) {
                            first_sum = ch;
                            break;
                        }
                        ch = ch_node.next_sibling;
                    }
                    if (nid != @as(usize, first_sum)) {
                        style.display = Display.none();
                    }
                }
            }

            Cascade.applyAnimationKeyframes(&style, sheet, effective_root_font_px, matched_rules[0..matched_rule_cnt], matched_specs[0..matched_rule_cnt], doc, node_id_u32, out_styles);
            style.finalizeBorders();

            const eff_zoom = style.parent_zoom * style.zoom;
            if (eff_zoom != 1.0 && std.math.isFinite(eff_zoom) && eff_zoom > 0.0) {
                if (!style.width.is_auto && !style.width.is_none && !style.width.is_calc && style.width.length.unit == CssUnit.Px) {
                    style.width.length.value *= eff_zoom;
                }
                if (!style.height.is_auto && !style.height.is_none && !style.height.is_calc && style.height.length.unit == CssUnit.Px) {
                    style.height.length.value *= eff_zoom;
                }
                if (!style.margin_top.is_auto && !style.margin_top.is_none && !style.margin_top.is_calc && style.margin_top.length.unit == CssUnit.Px) {
                    style.margin_top.length.value *= eff_zoom;
                }
                if (!style.margin_right.is_auto && !style.margin_right.is_none && !style.margin_right.is_calc && style.margin_right.length.unit == CssUnit.Px) {
                    style.margin_right.length.value *= eff_zoom;
                }
                if (!style.margin_bottom.is_auto && !style.margin_bottom.is_none && !style.margin_bottom.is_calc && style.margin_bottom.length.unit == CssUnit.Px) {
                    style.margin_bottom.length.value *= eff_zoom;
                }
                if (!style.margin_left.is_auto && !style.margin_left.is_none && !style.margin_left.is_calc && style.margin_left.length.unit == CssUnit.Px) {
                    style.margin_left.length.value *= eff_zoom;
                }
                if (style.clip_path.kind == ClipPathKind.Polygon) {
                    let zpi: usize = 0;
                    const zpcnt = @min(@as(usize, style.clip_path.point_count), 32);
                    while (zpi < zpcnt) : (zpi += 1) {
                        if (!style.clip_path.points[zpi].x.is_auto && !style.clip_path.points[zpi].x.is_none && !style.clip_path.points[zpi].x.is_calc && style.clip_path.points[zpi].x.length.unit == CssUnit.Px) {
                            style.clip_path.points[zpi].x.length.value *= eff_zoom;
                        }
                        if (!style.clip_path.points[zpi].y.is_auto && !style.clip_path.points[zpi].y.is_none && !style.clip_path.points[zpi].y.is_calc && style.clip_path.points[zpi].y.length.unit == CssUnit.Px) {
                            style.clip_path.points[zpi].y.length.value *= eff_zoom;
                        }
                    }
                } else if (style.clip_path.kind == ClipPathKind.Circle || style.clip_path.kind == ClipPathKind.Ellipse) {
                    if (!style.clip_path.cx.is_auto && !style.clip_path.cx.is_none && !style.clip_path.cx.is_calc && style.clip_path.cx.length.unit == CssUnit.Px) {
                        style.clip_path.cx.length.value *= eff_zoom;
                    }
                    if (!style.clip_path.cy.is_auto && !style.clip_path.cy.is_none && !style.clip_path.cy.is_calc && style.clip_path.cy.length.unit == CssUnit.Px) {
                        style.clip_path.cy.length.value *= eff_zoom;
                    }
                    if (style.clip_path.rx.kind == ClipRadiusKind.Length && !style.clip_path.rx.value.is_auto && !style.clip_path.rx.value.is_none && !style.clip_path.rx.value.is_calc && style.clip_path.rx.value.length.unit == CssUnit.Px) {
                        style.clip_path.rx.value.length.value *= eff_zoom;
                    }
                    if (style.clip_path.ry.kind == ClipRadiusKind.Length && !style.clip_path.ry.value.is_auto && !style.clip_path.ry.value.is_none && !style.clip_path.ry.value.is_calc && style.clip_path.ry.value.length.unit == CssUnit.Px) {
                        style.clip_path.ry.value.length.value *= eff_zoom;
                    }
                }
            }

            out_styles[nid] = style;
            if (node_id_u32 == doc.root_element) {
                const eff_sb_w: u8 = if (style.scrollbar_width == 0 && style.webkit_scrollbar_hidden && !style.scrollbar_color_non_auto) 2 else style.scrollbar_width;
                const sb_thickness: f32 = if (eff_sb_w == 2) 0.0 else if (eff_sb_w == 1) 8.0 else 15.0;
                if (sb_thickness > 0.0) {
                    const gutter_mult: f32 = if (style.scrollbar_gutter_stable && style.scrollbar_gutter_both_edges) 2.0 else 1.0;
                    const has_root_y_sb = (style.overflow_y == OverflowMode.Scroll) || (style.overflow_y == OverflowMode.Auto && style.scrollbar_gutter_stable);
                    const has_root_x_sb = (style.overflow_x == OverflowMode.Scroll) || (style.overflow_x == OverflowMode.Auto && style.scrollbar_gutter_stable);
                    if (style.writing_mode.isVertical()) {
                        if (has_root_x_sb) g_cascade_viewport_h = @max(0.0, g_cascade_viewport_h - sb_thickness * gutter_mult);
                        if (style.overflow_y == OverflowMode.Scroll) g_cascade_viewport_w = @max(0.0, g_cascade_viewport_w - sb_thickness);
                    } else {
                        if (has_root_y_sb) g_cascade_viewport_w = @max(0.0, g_cascade_viewport_w - sb_thickness * gutter_mult);
                        if (style.overflow_x == OverflowMode.Scroll) g_cascade_viewport_h = @max(0.0, g_cascade_viewport_h - sb_thickness);
                    }
                }
                if (std.math.isFinite(style.font_size_px) && style.font_size_px > 0.0) {
                    effective_root_font_px = style.font_size_px;
                    const rlh = style.resolvedLineHeight();
                    if (std.math.isFinite(rlh) && rlh > 0.0) {
                        g_cascade_root_lh_px = rlh;
                    }
                }
            }
        }
        let dir_nid: usize = 1;
        while (dir_nid < total && dir_nid < out_styles.len) : (dir_nid += 1) {
            const dir_node = &doc.nodes.items[dir_nid];
            if (dir_node.node_type == NodeType.Text && !out_styles[dir_nid].webfont.loaded && dir_node.parent != NULL_NODE && @as(usize, dir_node.parent) < out_styles.len) {
                let wf_st = out_styles[dir_nid];
                wf_st.webfont = out_styles[@as(usize, dir_node.parent)].webfont;
                out_styles[dir_nid] = wf_st;
            }
            if (!out_styles[dir_nid].has_explicit_direction) {
                let cur = doc.resolveFlatTreeParent(@intCast(dir_nid));
                let hops: usize = 0;
                while (cur != NULL_NODE && @as(usize, cur) < out_styles.len && hops < 64) : (hops += 1) {
                    if (out_styles[@as(usize, cur)].has_explicit_direction) {
                        let dir_st = out_styles[dir_nid];
                        dir_st.direction = out_styles[@as(usize, cur)].direction;
                        out_styles[dir_nid] = dir_st;
                        break;
                    }
                    cur = doc.resolveFlatTreeParent(cur);
                }
            }
        }
        Cascade.resolveCountersAndPseudo(doc, out_styles);
    }

    static fn getKeyframeLpaProp(stop: *const KeyframeStop, canon_name: []const u8): LengthPercentageOrAuto? {
        let i: usize = 0;
        let found: LengthPercentageOrAuto? = null;
        while (i < stop.prop_count) : (i += 1) {
            const p = &stop.properties[i];
            const pn = canonicalizeCssPropertyName(std.mem.trim(u8, p.name, " \t\r\n"));
            if (std.ascii.eqlIgnoreCase(pn, canon_name)) {
                if (lpa := LengthPercentageOrAuto.parse(p.value)) {
                    found = lpa;
                }
            }
        }
        return found;
    }

    static fn keyframeHasKeyword(stop: *const KeyframeStop, canon_name: []const u8, kw: []const u8): bool {
        let i: usize = 0;
        let matched = false;
        while (i < stop.prop_count) : (i += 1) {
            const p = &stop.properties[i];
            const pn = canonicalizeCssPropertyName(std.mem.trim(u8, p.name, " \t\r\n"));
            if (std.ascii.eqlIgnoreCase(pn, canon_name)) {
                const tv = std.mem.trim(u8, p.value, " \t\r\n");
                matched = std.ascii.eqlIgnoreCase(tv, kw);
            }
        }
        return matched;
    }

    static fn getKeyframeColorProp(stop: *const KeyframeStop, canon_name: []const u8): CssColor? {
        let i: usize = 0;
        let found: CssColor? = null;
        while (i < stop.prop_count) : (i += 1) {
            const p = &stop.properties[i];
            if (p.important) continue;
            const pn = canonicalizeCssPropertyName(std.mem.trim(u8, p.name, " \t\r\n"));
            let matches = std.ascii.eqlIgnoreCase(pn, canon_name);
            if (!matches && std.ascii.eqlIgnoreCase(canon_name, "background-color") && std.ascii.eqlIgnoreCase(pn, "background")) {
                matches = true;
            }
            if (!matches && std.ascii.eqlIgnoreCase(pn, "border-color") &&
                (std.ascii.eqlIgnoreCase(canon_name, "border-top-color") ||
                std.ascii.eqlIgnoreCase(canon_name, "border-right-color") ||
                std.ascii.eqlIgnoreCase(canon_name, "border-bottom-color") ||
                std.ascii.eqlIgnoreCase(canon_name, "border-left-color")))
            {
                matches = true;
            }
            if (matches) {
                if (c := CssColor.parse(std.mem.trim(u8, p.value, " \t\r\n"))) {
                    found = c;
                }
            }
        }
        return found;
    }

    static fn interpolateCssColor(a: CssColor, b: CssColor, t: f32): CssColor {
        const cl_t = if (t <= 0.0) 0.0 else if (t >= 1.0) 1.0 else t;
        const r = @as(u8, @intFromFloat(@round(@as(f32, @floatFromInt(a.r)) + (@as(f32, @floatFromInt(b.r)) - @as(f32, @floatFromInt(a.r))) * cl_t)));
        const g = @as(u8, @intFromFloat(@round(@as(f32, @floatFromInt(a.g)) + (@as(f32, @floatFromInt(b.g)) - @as(f32, @floatFromInt(a.g))) * cl_t)));
        const bv = @as(u8, @intFromFloat(@round(@as(f32, @floatFromInt(a.b)) + (@as(f32, @floatFromInt(b.b)) - @as(f32, @floatFromInt(a.b))) * cl_t)));
        const av = @as(u8, @intFromFloat(@round(@as(f32, @floatFromInt(a.a)) + (@as(f32, @floatFromInt(b.a)) - @as(f32, @floatFromInt(a.a))) * cl_t)));
        return CssColor.rgba(r, g, bv, av);
    }

    static fn getKeyframeRawProp(stop: *const KeyframeStop, name: []const u8): ([]const u8)? {
        let i: usize = 0;
        let found: ([]const u8)? = null;
        while (i < stop.prop_count) : (i += 1) {
            const p = &stop.properties[i];
            if (ComputedStyle.eqlCssCustomPropName(p.name, name)) {
                found = std.mem.trim(u8, p.value, " \t\r\n");
            }
        }
        return found;
    }

    static fn parseClipPathValue(raw: []const u8): ClipPath? {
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

    static fn getKeyframeClipPathProp(stop: *const KeyframeStop): ClipPath? {
        let i: usize = 0;
        let found: ClipPath? = null;
        while (i < stop.prop_count) : (i += 1) {
            const p = &stop.properties[i];
            const pn = canonicalizeCssPropertyName(std.mem.trim(u8, p.name, " \t\r\n"));
            if (std.ascii.eqlIgnoreCase(pn, "clip-path")) {
                if (cp := Cascade.parseClipPathValue(p.value)) {
                    found = cp;
                }
            }
        }
        return found;
    }

    static fn interpolateClipPath(
        out: *ClipPath,
        a: ClipPath,
        b: ClipPath,
        t: f32,
        fs: f32,
        root_font_px: f32,
        vw: f32,
        vh: f32,
        is_vert: bool,
    ) {
        if (a.kind == ClipPathKind.Polygon && b.kind == ClipPathKind.Polygon && a.point_count == b.point_count && a.point_count > 0 && a.fill_rule_evenodd == b.fill_rule_evenodd) {
            out.* = a;
            const cnt = @min(@as(usize, a.point_count), 32);
            let i: usize = 0;
            while (i < cnt) : (i += 1) {
                out.points[i].x = interpolateLpa(a.points[i].x, b.points[i].x, t, fs, root_font_px, vw, vh, is_vert);
                out.points[i].y = interpolateLpa(a.points[i].y, b.points[i].y, t, fs, root_font_px, vw, vh, is_vert);
            }
            out.round_radius = interpolateLpa(a.round_radius, b.round_radius, t, fs, root_font_px, vw, vh, is_vert);
            return;
        }
        if (a.kind == b.kind && (a.kind == ClipPathKind.Circle || a.kind == ClipPathKind.Ellipse)) {
            out.* = a;
            out.cx = interpolateLpa(a.cx, b.cx, t, fs, root_font_px, vw, vh, is_vert);
            out.cy = interpolateLpa(a.cy, b.cy, t, fs, root_font_px, vw, vh, is_vert);
            if (a.rx.kind == ClipRadiusKind.Length && b.rx.kind == ClipRadiusKind.Length) {
                out.rx.value = interpolateLpa(a.rx.value, b.rx.value, t, fs, root_font_px, vw, vh, is_vert);
            } else {
                out.rx = if (t < 0.5) a.rx else b.rx;
            }
            if (a.ry.kind == ClipRadiusKind.Length && b.ry.kind == ClipRadiusKind.Length) {
                out.ry.value = interpolateLpa(a.ry.value, b.ry.value, t, fs, root_font_px, vw, vh, is_vert);
            } else {
                out.ry = if (t < 0.5) a.ry else b.ry;
            }
            return;
        }
        out.* = if (t < 0.5) a else b;
    }

    static fn applyAnimationKeyframes(
        style: *ComputedStyle,
        sheet: *const StyleSheet,
        root_font_px: f32,
        matched_rules: []const usize,
        matched_specs: []const u32,
        doc: *const Document,
        node_id: NodeId,
        out_styles: []const ComputedStyle,
    ) {
        if (style.animation_name_len == 0 || style.animation_duration_s <= 0.0 || sheet.keyframe_count == 0) return;
        if (style.animation_delay_s > 0.0) return;
        const anim_name = style.animation_name_buf[0..style.animation_name_len];
        const kf = StyleSheet.findKeyframes(sheet, anim_name) ?? return;
        if (kf.stop_count == 0) return;

        const elapsed: f32 = 0.0 - style.animation_delay_s;
        if (elapsed >= style.animation_duration_s && style.animation_fill_mode != 1 && style.animation_fill_mode != 3) return;
        let t: f32 = elapsed / style.animation_duration_s;
        if (t < 0.0) t = 0.0;
        if (t > 1.0) t = 1.0;
        if (style.animation_timing_len > 0) {
            const tf_str = style.animation_timing_buf[0..style.animation_timing_len];
            if (ef := CssEasingFunction.parse(tf_str) catch null) {
                const eased = ef.sample(@as(f64, t));
                if (std.math.isFinite(eased)) {
                    t = @floatCast(eased);
                }
            }
        }

        let stop_a: *const KeyframeStop = &kf.stops[0];
        let stop_b: *const KeyframeStop = &kf.stops[0];
        let local_t: f32 = 0.0;
        if (t <= kf.stops[0].offset) {
            stop_a = &kf.stops[0];
            stop_b = &kf.stops[0];
            local_t = 0.0;
        } else if (t >= kf.stops[kf.stop_count - 1].offset) {
            const last = kf.stop_count - 1;
            stop_a = &kf.stops[last];
            stop_b = &kf.stops[last];
            local_t = 0.0;
        } else {
            let si: usize = 0;
            while (si + 1 < kf.stop_count) : (si += 1) {
                if (kf.stops[si].offset <= t && t <= kf.stops[si + 1].offset) {
                    stop_a = &kf.stops[si];
                    stop_b = &kf.stops[si + 1];
                    const span = stop_b.offset - stop_a.offset;
                    local_t = if (span > 0.000001) (t - stop_a.offset) / span else 0.0;
                    break;
                }
            }
        }

        const vw = g_cascade_viewport_w;
        const vh = g_cascade_viewport_h;
        const is_vert = style.writing_mode.isVertical();
        const fs = style.font_size_px;

        const lpa_names: [18][]const u8 = [
            "width", "height", "min-width", "min-height", "max-width", "max-height",
            "margin-top", "margin-right", "margin-bottom", "margin-left",
            "padding-top", "padding-right", "padding-bottom", "padding-left",
            "top", "right", "bottom", "left",
        ];
        let pi: usize = 0;
        while (pi < lpa_names.len) : (pi += 1) {
            const pname = lpa_names[pi];
            const opt_a = Cascade.getKeyframeLpaProp(stop_a, pname);
            const opt_b = Cascade.getKeyframeLpaProp(stop_b, pname);
            if (opt_a == null && opt_b == null) {
                if (pi == 0 && (Cascade.keyframeHasKeyword(stop_a, "width", "revert") || Cascade.keyframeHasKeyword(stop_b, "width", "revert"))) {
                    style.width = LengthPercentageOrAuto.autoVal();
                    style.width_reverted_to_ua = true;
                } else if (pi == 1 && (Cascade.keyframeHasKeyword(stop_a, "height", "revert") || Cascade.keyframeHasKeyword(stop_b, "height", "revert"))) {
                    style.height = LengthPercentageOrAuto.autoVal();
                    style.height_reverted_to_ua = true;
                }
                continue;
            }

            let base_val = LengthPercentageOrAuto.autoVal();
            if (pi == 0) base_val = style.width
            else if (pi == 1) base_val = style.height
            else if (pi == 2) base_val = style.min_width
            else if (pi == 3) base_val = style.min_height
            else if (pi == 4) base_val = style.max_width
            else if (pi == 5) base_val = style.max_height
            else if (pi == 6) base_val = style.margin_top
            else if (pi == 7) base_val = style.margin_right
            else if (pi == 8) base_val = style.margin_bottom
            else if (pi == 9) base_val = style.margin_left
            else if (pi == 10) base_val = style.padding_top
            else if (pi == 11) base_val = style.padding_right
            else if (pi == 12) base_val = style.padding_bottom
            else if (pi == 13) base_val = style.padding_left
            else if (pi == 14) base_val = style.top
            else if (pi == 15) base_val = style.right
            else if (pi == 16) base_val = style.bottom
            else if (pi == 17) base_val = style.left;

            const va = opt_a ?? base_val;
            const vb = opt_b ?? base_val;
            const interp = interpolateLpa(va, vb, local_t, fs, root_font_px, vw, vh, is_vert);

            if (pi == 0) style.width = interp
            else if (pi == 1) style.height = interp
            else if (pi == 2) style.min_width = interp
            else if (pi == 3) style.min_height = interp
            else if (pi == 4) style.max_width = interp
            else if (pi == 5) style.max_height = interp
            else if (pi == 6) style.margin_top = interp
            else if (pi == 7) style.margin_right = interp
            else if (pi == 8) style.margin_bottom = interp
            else if (pi == 9) style.margin_left = interp
            else if (pi == 10) style.padding_top = interp
            else if (pi == 11) style.padding_right = interp
            else if (pi == 12) style.padding_bottom = interp
            else if (pi == 13) style.padding_left = interp
            else if (pi == 14) style.top = interp
            else if (pi == 15) style.right = interp
            else if (pi == 16) style.bottom = interp
            else if (pi == 17) style.left = interp;
        }

        const color_names: [6][]const u8 = [
            "color", "background-color",
            "border-top-color", "border-right-color", "border-bottom-color", "border-left-color",
        ];
        const color_slots: [6]usize = [
            PROP_COLOR, PROP_BG_COLOR,
            PROP_BORDER_TOP_COLOR, PROP_BORDER_RIGHT_COLOR, PROP_BORDER_BOTTOM_COLOR, PROP_BORDER_LEFT_COLOR,
        ];
        let ci: usize = 0;
        while (ci < color_names.len) : (ci += 1) {
            const slot = color_slots[ci];
            if ((style.weights[slot] >> 63) != 0) continue;
            if (ci >= 2 && (style.weights[PROP_BORDER_COLOR] >> 63) != 0) continue;
            const opt_a = Cascade.getKeyframeColorProp(stop_a, color_names[ci]);
            const opt_b = Cascade.getKeyframeColorProp(stop_b, color_names[ci]);
            if (opt_a == null && opt_b == null) continue;
            let base_c = style.color;
            if (ci == 1) base_c = style.background_color
            else if (ci == 2) base_c = style.border_top_color
            else if (ci == 3) base_c = style.border_right_color
            else if (ci == 4) base_c = style.border_bottom_color
            else if (ci == 5) base_c = style.border_left_color;
            const ca = opt_a ?? base_c;
            const cb = opt_b ?? base_c;
            const ic = Cascade.interpolateCssColor(ca, cb, local_t);
            if (ci == 0) style.color = ic
            else if (ci == 1) style.background_color = ic
            else if (ci == 2) { style.border_top_color = ic; style.has_border_top_color = true; }
            else if (ci == 3) { style.border_right_color = ic; style.has_border_right_color = true; }
            else if (ci == 4) { style.border_bottom_color = ic; style.has_border_bottom_color = true; }
            else if (ci == 5) { style.border_left_color = ic; style.has_border_left_color = true; }
        }

        if ((style.weights[PROP_CLIP_PATH] >> 63) == 0) {
            const cp_a = Cascade.getKeyframeClipPathProp(stop_a);
            const cp_b = Cascade.getKeyframeClipPathProp(stop_b);
            if (cp_a != null || cp_b != null) {
                const ca = cp_a ?? style.clip_path;
                const cb = cp_b ?? style.clip_path;
                if (ca.kind != ClipPathKind.None && cb.kind != ClipPathKind.None) {
                    Cascade.interpolateClipPath(&style.clip_path, ca, cb, local_t, fs, root_font_px, vw, vh, is_vert);
                } else {
                    style.clip_path = if (local_t < 0.5) ca else cb;
                }
                style.clip_path_inset = ClipPathInset{};
            }
        }

        // Custom properties (--*) in @keyframes (supports revert / revert-layer to underlying value)
        let cp_names: [8][]const u8 = [""; 8];
        let cp_cnt: usize = 0;
        let sa_i: usize = 0;
        while (sa_i < stop_a.prop_count) : (sa_i += 1) {
            const pn = std.mem.trim(u8, stop_a.properties[sa_i].name, " \t\r\n");
            if (std.mem.startsWith(u8, pn, "--") && cp_cnt < 8) {
                let dup = false;
                let di: usize = 0;
                while (di < cp_cnt) : (di += 1) {
                    if (ComputedStyle.eqlCssCustomPropName(cp_names[di], pn)) { dup = true; break; }
                }
                if (!dup) { cp_names[cp_cnt] = pn; cp_cnt += 1; }
            }
        }
        let sb_i: usize = 0;
        while (sb_i < stop_b.prop_count) : (sb_i += 1) {
            const pn = std.mem.trim(u8, stop_b.properties[sb_i].name, " \t\r\n");
            if (std.mem.startsWith(u8, pn, "--") && cp_cnt < 8) {
                let dup = false;
                let di: usize = 0;
                while (di < cp_cnt) : (di += 1) {
                    if (ComputedStyle.eqlCssCustomPropName(cp_names[di], pn)) { dup = true; break; }
                }
                if (!dup) { cp_names[cp_cnt] = pn; cp_cnt += 1; }
            }
        }
        if (cp_cnt > 0) {
            const saved_cp = style.custom_props;
            const saved_cp_cnt = style.custom_prop_count;
            let anim_cp_bufs: [8][48]u8 = [[0; 48]; 8];
            let animated_any_cp = false;
            let cpi: usize = 0;
            while (cpi < cp_cnt) : (cpi += 1) {
                const cp_name = cp_names[cpi];
                const under_opt = style.getCustomProp(cp_name);
                const raw_a = Cascade.getKeyframeRawProp(stop_a, cp_name);
                const raw_b = Cascade.getKeyframeRawProp(stop_b, cp_name);
                let val_a_opt: ([]const u8)? = under_opt;
                if (ra := raw_a) {
                    if (!isCssRevertKeyword(ra)) val_a_opt = ra;
                }
                let val_b_opt: ([]const u8)? = under_opt;
                if (rb := raw_b) {
                    if (!isCssRevertKeyword(rb)) val_b_opt = rb;
                }
                if (val_a_opt != null && val_b_opt != null) {
                    if (lpa_a := LengthPercentageOrAuto.parse(val_a_opt.?)) {
                        if (lpa_b := LengthPercentageOrAuto.parse(val_b_opt.?)) {
                            const interp_lpa = interpolateLpa(lpa_a, lpa_b, local_t, fs, root_font_px, vw, vh, is_vert);
                            const px_v = interp_lpa.resolvePx(0.0, fs, root_font_px, vw, vh);
                            const formatted = std.fmt.bufPrint(anim_cp_bufs[cpi][0..], "{d}px", .{px_v}) catch "";
                            if (formatted.len > 0) {
                                style.setCustomProp(cp_name, formatted, 0xFFFF_FFFF_FFFF_FFFF);
                                animated_any_cp = true;
                            }
                        }
                    }
                }
            }
            if (animated_any_cp) {
                let empty_bw: [0]f32 = [];
                let empty_bh: [0]f32 = [];
                let mr_i: usize = 0;
                while (mr_i < matched_rules.len) : (mr_i += 1) {
                    const rule = &sheet.rules[matched_rules[mr_i]];
                    const best_spec = matched_specs[mr_i];
                    let d_i: usize = 0;
                    while (d_i < rule.decl_count) : (d_i += 1) {
                        const decl = &rule.declarations[d_i];
                        const dname = std.mem.trim(u8, decl.name, " \t\r\n");
                        if (!std.mem.startsWith(u8, dname, "--") && ComputedStyle.hasVarCallIgnoreCase(decl.value)) {
                            const rw = Cascade.packWeightLayeredScoped(false, false, rule.scope_shadow_root != NULL_NODE, rule.layer_order, best_spec, 0x00FF_FFFF) | (@as(u64, 1) << 61);
                            Cascade.applyPropertyWithCq(style, decl, rw, doc, node_id, out_styles, empty_bw[0..0], empty_bh[0..0], root_font_px);
                        }
                    }
                    let imp_i: usize = 0;
                    while (imp_i < rule.important_count) : (imp_i += 1) {
                        const decl = &rule.important_declarations[imp_i];
                        const iname = std.mem.trim(u8, decl.name, " \t\r\n");
                        if (!std.mem.startsWith(u8, iname, "--") && ComputedStyle.hasVarCallIgnoreCase(decl.value)) {
                            const rw = Cascade.packWeightLayeredScoped(true, false, rule.scope_shadow_root != NULL_NODE, rule.layer_order, best_spec, 0x00FF_FFFF);
                            Cascade.applyPropertyWithCq(style, decl, rw, doc, node_id, out_styles, empty_bw[0..0], empty_bh[0..0], root_font_px);
                        }
                    }
                }
                const cnode = &doc.nodes.items[@as(usize, node_id)];
                if (cnode.inline_style.len > 0) {
                    const clean_c_inline = sanitizeInlineStyle(cnode.inline_style);
                    let it = std.mem.splitScalar(u8, clean_c_inline, ';');
                    while (raw_decl := it.next()) {
                        if (prop := StyleSheet.parsePropertyNormalized(raw_decl)) {
                            const pname = std.mem.trim(u8, prop.name, " \t\r\n");
                            if (!std.mem.startsWith(u8, pname, "--") && ComputedStyle.hasVarCallIgnoreCase(prop.value)) {
                                const rw = Cascade.packWeightLayered(prop.important, true, UNLAYERED_ORDER, 0, 0x00FF_FFFF);
                                Cascade.applyPropertyWithCq(style, &prop, rw, doc, node_id, out_styles, empty_bw[0..0], empty_bh[0..0], root_font_px);
                            }
                        }
                    }
                }
            }
            style.custom_props = saved_cp;
            style.custom_prop_count = saved_cp_cnt;
        }
    }

    static fn styleHasCounterReset(st: *const ComputedStyle, cname: []const u8): bool {
        if (!st.has_counter_reset) return false;
        let i: usize = 0;
        while (i < st.counter_reset_count) : (i += 1) {
            const op = &st.counter_resets[i];
            if (std.mem.eql(u8, op.name[0..op.name_len], cname)) return true;
        }
        return false;
    }

    static fn styleGetCounterInc(st: *const ComputedStyle, cname: []const u8): i32? {
        if (!st.has_counter_inc) return null;
        let i: usize = 0;
        while (i < st.counter_inc_count) : (i += 1) {
            const op = &st.counter_incs[i];
            if (std.mem.eql(u8, op.name[0..op.name_len], cname)) return op.val;
        }
        return if (st.counter_inc_count == 0) @as(i32, 0) else null;
    }

    static fn styleGetCounterSet(st: *const ComputedStyle, cname: []const u8): i32? {
        if (!st.has_counter_set) return null;
        let i: usize = 0;
        while (i < st.counter_set_count) : (i += 1) {
            const op = &st.counter_sets[i];
            if (std.mem.eql(u8, op.name[0..op.name_len], cname)) return op.val;
        }
        return null;
    }

    static fn collectReversedElementAndChildren(
        doc: *const Document,
        styles: []const ComputedStyle,
        node_id: NodeId,
        cname: []const u8,
        sum_inc: *i32,
        last_inc: *i32,
        found_set: *bool,
        resolved_start: *i32,
        is_root_reset: bool,
    ) {
        if (found_set.* || node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len) return;
        const cnode = &doc.nodes.items[@as(usize, node_id)];
        let is_contents = false;
        if (cnode.node_type == NodeType.Element && @as(usize, node_id) < styles.len) {
            const cst = &styles[@as(usize, node_id)];
            if (cst.display.isNone()) return;
            is_contents = cst.display.isContents();
            if (!is_contents) {
                const is_list_item = cst.display.isListItem() || (cnode.hasTag("li") && cst.weights[PROP_DISPLAY] == 0);
                const is_list_container = (cnode.hasTag("ol") || cnode.hasTag("ul") || cnode.hasTag("menu")) && !cst.has_counter_reset;
                const resets_cname = !is_root_reset && (Cascade.styleHasCounterReset(cst, cname) || (std.mem.eql(u8, cname, "list-item") && is_list_container));
                if (resets_cname) return;

                let inc: i32 = 0;
                if (explicit_inc := Cascade.styleGetCounterInc(cst, cname)) {
                    inc = explicit_inc;
                } else if (std.mem.eql(u8, cname, "list-item") && is_list_item && (!cst.has_counter_inc || cst.counter_inc_count > 0)) {
                    inc = -1;
                }

                let set_val_opt = Cascade.styleGetCounterSet(cst, cname);
                if (set_val_opt == null && std.mem.eql(u8, cname, "list-item") && cnode.hasTag("li")) {
                    if (v_attr := cnode.getAttribute("value")) {
                        set_val_opt = std.fmt.parseInt(i32, std.mem.trim(u8, v_attr, " \t\r\n"), 10) catch null;
                    }
                }
                if (sv := set_val_opt) {
                    const eff_inc = if (inc != 0) inc else last_inc.*;
                    resolved_start.* = sv - eff_inc - sum_inc.*;
                    found_set.* = true;
                    return;
                }
                if (inc != 0) {
                    last_inc.* = inc;
                    sum_inc.* += inc;
                }
            }
            let bci: usize = 0;
            while (bci < cst.before_counter_inc_count) : (bci += 1) {
                const bop = &cst.before_counter_incs[bci];
                if (std.mem.eql(u8, bop.name[0..bop.name_len], cname) && bop.val != 0) {
                    last_inc.* = bop.val;
                    sum_inc.* += bop.val;
                }
            }
        }
        let ch = cnode.first_child;
        while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
            if (found_set.*) return;
            Cascade.collectReversedElementAndChildren(doc, styles, ch, cname, sum_inc, last_inc, found_set, resolved_start, false);
            ch = doc.nodes.items[@as(usize, ch)].next_sibling;
        }
        if (!found_set.* && cnode.node_type == NodeType.Element && @as(usize, node_id) < styles.len) {
            const cst_after = &styles[@as(usize, node_id)];
            let aci: usize = 0;
            while (aci < cst_after.after_counter_inc_count) : (aci += 1) {
                const aop = &cst_after.after_counter_incs[aci];
                if (std.mem.eql(u8, aop.name[0..aop.name_len], cname) && aop.val != 0) {
                    last_inc.* = aop.val;
                    sum_inc.* += aop.val;
                }
            }
        }
    }

    static fn computeReversedStart(doc: *const Document, styles: []const ComputedStyle, container_id: NodeId, cname: []const u8, include_following_siblings: bool): i32 {
        let sum_inc: i32 = 0;
        let last_inc: i32 = -1;
        let found_set = false;
        let resolved_start: i32 = 0;
        Cascade.collectReversedElementAndChildren(doc, styles, container_id, cname, &sum_inc, &last_inc, &found_set, &resolved_start, true);
        if (include_following_siblings && !found_set) {
            let sib = doc.nodes.items[@as(usize, container_id)].next_sibling;
            while (sib != NULL_NODE && @as(usize, sib) < doc.nodes.items.len) {
                if (found_set) break;
                const snode = &doc.nodes.items[@as(usize, sib)];
                if (snode.node_type == NodeType.Element && @as(usize, sib) < styles.len) {
                    const sst = &styles[@as(usize, sib)];
                    if (!sst.display.isNone()) {
                        const is_list_container = (snode.hasTag("ol") || snode.hasTag("ul") || snode.hasTag("menu")) && !sst.has_counter_reset;
                        const resets_cname = Cascade.styleHasCounterReset(sst, cname) || (std.mem.eql(u8, cname, "list-item") && is_list_container);
                        if (resets_cname) break;
                    }
                }
                Cascade.collectReversedElementAndChildren(doc, styles, sib, cname, &sum_inc, &last_inc, &found_set, &resolved_start, false);
                sib = snode.next_sibling;
            }
        }
        if (found_set) return resolved_start;
        return -sum_inc - last_inc;
    }

    static fn resolveSlotCountersRecursive(
        doc: *const Document,
        styles: []ComputedStyle,
        slot_id: NodeId,
        stack: *CssCounterStack,
        pass_scope: usize,
        depth: usize,
    ) {
        if (depth > 8 || slot_id == NULL_NODE || @as(usize, slot_id) >= doc.nodes.items.len) return;
        const slot_node = &doc.nodes.items[@as(usize, slot_id)];
        const sr_id = Cascade.getNodeShadowRoot(doc, slot_id);
        let matched: usize = 0;
        if (sr_id != NULL_NODE && @as(usize, sr_id) < doc.nodes.items.len) {
            const host_id = doc.nodes.items[@as(usize, sr_id)].parent;
            if (host_id != NULL_NODE && @as(usize, host_id) < doc.nodes.items.len) {
                const slot_name = slot_node.getAttribute("name") ?? "";
                let lc = doc.nodes.items[@as(usize, host_id)].first_child;
                while (lc != NULL_NODE && @as(usize, lc) < doc.nodes.items.len) {
                    const lnode = &doc.nodes.items[@as(usize, lc)];
                    let matches = false;
                    if (lnode.node_type == NodeType.Element) {
                        const target_slot = lnode.getAttribute("slot") ?? "";
                        matches = std.mem.eql(u8, target_slot, slot_name);
                    } else if (lnode.node_type == NodeType.Text) {
                        matches = (slot_name.len == 0);
                    }
                    if (matches) {
                        if (lnode.node_type == NodeType.Element && lnode.hasTag("slot")) {
                            Cascade.resolveSlotCountersRecursive(doc, styles, lc, stack, pass_scope, depth + 1);
                        } else {
                            Cascade.resolveCountersRecursive(doc, styles, lc, stack, pass_scope);
                        }
                        matched += 1;
                    }
                    lc = lnode.next_sibling;
                }
            }
        }
        if (matched == 0) {
            let fc = slot_node.first_child;
            while (fc != NULL_NODE && @as(usize, fc) < doc.nodes.items.len) {
                Cascade.resolveCountersRecursive(doc, styles, fc, stack, pass_scope);
                fc = doc.nodes.items[@as(usize, fc)].next_sibling;
            }
        }
    }

    static fn stackHasCounterBefore(stack: *const CssCounterStack, cname: []const u8, limit: usize): bool {
        const trimmed = std.mem.trim(u8, cname, " \t\r\n");
        if (trimmed.len == 0) return false;
        const bound = @min(limit, stack.count);
        let i: usize = 0;
        while (i < bound) : (i += 1) {
            const e = &stack.entries[i];
            if (std.mem.eql(u8, e.name[0..e.name_len], trimmed)) return true;
        }
        return false;
    }

    static fn resolveCountersRecursive(
        doc: *const Document,
        styles: []ComputedStyle,
        node_id: NodeId,
        stack: *CssCounterStack,
        scope_base: usize,
    ) {
        if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len || @as(usize, node_id) >= styles.len) return;
        const node = &doc.nodes.items[@as(usize, node_id)];
        let is_contain_style = false;
        let is_contents = false;
        const entry_stack_count = stack.count;
        let has_shadowing_reset = false;
        let pre_marker_scope_base = stack.count;
        let has_marker_reset = false;
        if (node.node_type == NodeType.Element) {
            let st = &styles[@as(usize, node_id)];
            if (st.display.isNone()) return;
            is_contain_style = st.contain_style;
            is_contents = st.display.isContents() || node.hasTag("slot");

            // Elements without boxes (display: contents) must not reset, increment, or set counters.
            if (!is_contents) {
                // 1. counter-reset (explicit or implicit <ol>/<ul>/<menu>)
                let reset_list_item = false;
                let has_reversed_reset = false;
                if (st.has_counter_reset) {
                    const is_lc = node.hasTag("ol") || node.hasTag("ul") || node.hasTag("menu");
                    let ri: usize = 0;
                    while (ri < st.counter_reset_count) : (ri += 1) {
                        const op = &st.counter_resets[ri];
                        const cname = op.name[0..op.name_len];
                        if (std.mem.eql(u8, cname, "list-item")) reset_list_item = true;
                        if (op.reversed) has_reversed_reset = true;
                        let rval = op.val;
                        if (op.reversed && !op.has_val) {
                            const include_sibs = !is_lc || !Cascade.stackHasCounterBefore(stack, cname, scope_base);
                            rval = Cascade.computeReversedStart(doc, styles, node_id, cname, include_sibs);
                        }
                        if ((is_lc || !op.reversed) && Cascade.stackHasCounterBefore(stack, cname, scope_base)) {
                            has_shadowing_reset = true;
                        }
                        stack.pushResetScoped(cname, rval, op.reversed, scope_base);
                    }
                }
                if (!reset_list_item && (!st.has_counter_reset || has_reversed_reset)) {
                    if (node.hasTag("ol")) {
                        const is_rev = node.hasAttribute("reversed");
                        let init_val: i32 = 0;
                        if (s_attr := node.getAttribute("start")) {
                            const s_parsed = std.fmt.parseInt(i32, std.mem.trim(u8, s_attr, " \t\r\n"), 10) catch 1;
                            init_val = if (is_rev) s_parsed + 1 else s_parsed - 1;
                        } else if (is_rev) {
                            const include_sibs_ol = !Cascade.stackHasCounterBefore(stack, "list-item", scope_base);
                            init_val = Cascade.computeReversedStart(doc, styles, node_id, "list-item", include_sibs_ol);
                        }
                        let has_prev_elem_sib = false;
                        let ps = node.prev_sibling;
                        while (ps != NULL_NODE && @as(usize, ps) < doc.nodes.items.len) {
                            const psn = &doc.nodes.items[@as(usize, ps)];
                            if (psn.node_type == NodeType.Element) {
                                has_prev_elem_sib = true;
                                break;
                            }
                            ps = psn.prev_sibling;
                        }
                        if ((is_rev || !has_prev_elem_sib) && Cascade.stackHasCounterBefore(stack, "list-item", scope_base)) {
                            has_shadowing_reset = true;
                        }
                        stack.pushResetScoped("list-item", init_val, is_rev, scope_base);
                    } else if (node.hasTag("ul") || node.hasTag("menu")) {
                        if (Cascade.stackHasCounterBefore(stack, "list-item", scope_base)) {
                            has_shadowing_reset = true;
                        }
                        stack.pushResetScoped("list-item", 0, false, scope_base);
                    }
                }

                // 2. counter-increment (explicit or implicit display: list-item)
                let inc_list_item = false;
                if (st.has_counter_inc) {
                    let ii: usize = 0;
                    while (ii < st.counter_inc_count) : (ii += 1) {
                        const op = &st.counter_incs[ii];
                        const cname = op.name[0..op.name_len];
                        if (std.mem.eql(u8, cname, "list-item")) inc_list_item = true;
                        stack.increment(cname, op.val);
                    }
                    if (st.counter_inc_count == 0) inc_list_item = true; // counter-increment: none
                }
                const is_li_elem = st.display.isListItem() || (node.hasTag("li") && st.weights[PROP_DISPLAY] == 0);
                if (!inc_list_item && is_li_elem) {
                    const delta: i32 = if (stack.isCounterReversed("list-item")) -1 else 1;
                    stack.increment("list-item", delta);
                }

                // 3. counter-set (explicit or <li value="N">)
                let set_list_item = false;
                if (st.has_counter_set) {
                    let si: usize = 0;
                    while (si < st.counter_set_count) : (si += 1) {
                        const op = &st.counter_sets[si];
                        const cname = op.name[0..op.name_len];
                        if (std.mem.eql(u8, cname, "list-item")) set_list_item = true;
                        stack.setCounter(cname, op.val);
                    }
                }
                if (!set_list_item && node.hasTag("li")) {
                    if (v_attr := node.getAttribute("value")) {
                        if (v_parsed := std.fmt.parseInt(i32, std.mem.trim(u8, v_attr, " \t\r\n"), 10) catch null) {
                            stack.setCounter("list-item", v_parsed);
                        }
                    }
                }

                if (is_li_elem) {
                    if (li_val := stack.getCounterValue("list-item")) {
                        st.resolved_list_item_val = li_val;
                        st.has_resolved_list_item_val = true;
                    }
                }
            }

            // ::marker counter-reset / counter-increment / counter-set and content resolution
            // ::marker only exists on list-item boxes; avoid running marker counter ops on html/body/ol.
            pre_marker_scope_base = stack.count;
            const has_marker_box = !is_contents && !st.has_marker_content_none && (st.display.isListItem() || (node.hasTag("li") && st.weights[PROP_DISPLAY] == 0));
            if (has_marker_box) {
                if (st.marker_counter_reset_count > 0) {
                    has_marker_reset = true;
                    let mri: usize = 0;
                    while (mri < st.marker_counter_reset_count) : (mri += 1) {
                        const mop = &st.marker_counter_resets[mri];
                        stack.pushResetScoped(mop.name[0..mop.name_len], mop.val, mop.reversed, pre_marker_scope_base);
                    }
                }
                if (st.marker_counter_inc_count > 0) {
                    let mii: usize = 0;
                    while (mii < st.marker_counter_inc_count) : (mii += 1) {
                        const mop = &st.marker_counter_incs[mii];
                        stack.increment(mop.name[0..mop.name_len], mop.val);
                    }
                }
                if (st.marker_counter_set_count > 0) {
                    let msi: usize = 0;
                    while (msi < st.marker_counter_set_count) : (msi += 1) {
                        const mop = &st.marker_counter_sets[msi];
                        stack.setCounter(mop.name[0..mop.name_len], mop.val);
                    }
                }
                if (st.has_marker_content && st.marker_content_expr_len > 0) {
                    if (wlen := resolveMarkerContentWithStack(st.marker_content_expr_buf[0..st.marker_content_expr_len], node, st, stack, st.marker_resolved_content_buf[0..])) {
                        st.marker_resolved_content_len = wlen;
                        st.has_marker_resolved_content = true;
                    }
                }
            }

            const pre_before_scope = stack.count;
            let has_before_reset = false;
            if (st.before_counter_reset_count > 0) {
                has_before_reset = true;
                let bri: usize = 0;
                while (bri < st.before_counter_reset_count) : (bri += 1) {
                    const bop = &st.before_counter_resets[bri];
                    stack.pushResetScoped(bop.name[0..bop.name_len], bop.val, bop.reversed, pre_before_scope);
                }
            }
            let before_inc_list_item = false;
            let bci: usize = 0;
            while (bci < st.before_counter_inc_count) : (bci += 1) {
                const bop = &st.before_counter_incs[bci];
                if (std.mem.eql(u8, bop.name[0..bop.name_len], "list-item")) before_inc_list_item = true;
                stack.increment(bop.name[0..bop.name_len], bop.val);
            }
            if (!before_inc_list_item && st.has_before_content) {
                if (bd := st.before_display) {
                    if (bd.isListItem()) {
                        const b_delta: i32 = if (stack.isCounterReversed("list-item")) -1 else 1;
                        stack.increment("list-item", b_delta);
                        if (li_val_b := stack.getCounterValue("list-item")) {
                            st.before_resolved_list_item_val = li_val_b;
                            st.has_before_resolved_list_item_val = true;
                        }
                    }
                }
            }
            if (st.before_counter_set_count > 0) {
                let bsi: usize = 0;
                while (bsi < st.before_counter_set_count) : (bsi += 1) {
                    const bop = &st.before_counter_sets[bsi];
                    stack.setCounter(bop.name[0..bop.name_len], bop.val);
                }
            }
            if (st.before_content_expr_len > 0) {
                if (wlen := resolvePseudoContentExpr(st.before_content_expr_buf[0..st.before_content_expr_len], node, stack, st.before_content_buf[0..])) {
                    st.before_content_len = wlen;
                    st.has_before_content = true;
                }
            }
            if (has_before_reset) {
                let bw_idx = pre_before_scope;
                let br_idx = pre_before_scope;
                while (br_idx < stack.count) : (br_idx += 1) {
                    const bent = stack.entries[br_idx];
                    const bent_name = bent.name[0..bent.name_len];
                    if (!Cascade.stackHasCounterBefore(stack, bent_name, pre_before_scope)) {
                        if (bw_idx != br_idx) {
                            stack.entries[bw_idx] = bent;
                        }
                        bw_idx += 1;
                    }
                }
                stack.count = bw_idx;
            }
        }
        const child_scope_base = if (node.node_type == NodeType.Element) pre_marker_scope_base else stack.count;
        const is_slot = (node.node_type == NodeType.Element) && node.hasTag("slot");
        const has_shadow = (node.node_type == NodeType.Element) && (node.shadow_root != NULL_NODE) && (@as(usize, node.shadow_root) < doc.nodes.items.len);
        let ch = node.first_child;
        if (is_contain_style) {
            let sub_stack = CssCounterStack{};
            if (has_shadow) {
                Cascade.resolveCountersRecursive(doc, styles, node.shadow_root, &sub_stack, 0);
            } else if (is_slot) {
                Cascade.resolveSlotCountersRecursive(doc, styles, node_id, &sub_stack, 0, 0);
            } else {
                while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
                    Cascade.resolveCountersRecursive(doc, styles, ch, &sub_stack, 0);
                    ch = doc.nodes.items[@as(usize, ch)].next_sibling;
                }
            }
        } else {
            const pass_scope = if (is_contents) scope_base else child_scope_base;
            if (has_shadow) {
                Cascade.resolveCountersRecursive(doc, styles, node.shadow_root, stack, pass_scope);
            } else if (is_slot) {
                Cascade.resolveSlotCountersRecursive(doc, styles, node_id, stack, pass_scope, 0);
            } else {
                while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
                    Cascade.resolveCountersRecursive(doc, styles, ch, stack, pass_scope);
                    ch = doc.nodes.items[@as(usize, ch)].next_sibling;
                }
            }
            if (node.node_type == NodeType.Element) {
                let st_after = &styles[@as(usize, node_id)];
                let after_is_li = false;
                if (st_after.has_after_content) {
                    if (ad := st_after.after_display) {
                        after_is_li = ad.isListItem();
                    }
                }
                if (after_is_li || st_after.after_counter_reset_count > 0 || st_after.after_counter_inc_count > 0 || st_after.after_counter_set_count > 0) {
                    const pre_after_scope = stack.count;
                    let has_after_reset = false;
                    if (st_after.after_counter_reset_count > 0) {
                        has_after_reset = true;
                        let ari: usize = 0;
                        while (ari < st_after.after_counter_reset_count) : (ari += 1) {
                            const aop = &st_after.after_counter_resets[ari];
                            stack.pushResetScoped(aop.name[0..aop.name_len], aop.val, aop.reversed, pre_after_scope);
                        }
                    }
                    let after_inc_list_item = false;
                    let aci: usize = 0;
                    while (aci < st_after.after_counter_inc_count) : (aci += 1) {
                        const aop = &st_after.after_counter_incs[aci];
                        if (std.mem.eql(u8, aop.name[0..aop.name_len], "list-item")) after_inc_list_item = true;
                        stack.increment(aop.name[0..aop.name_len], aop.val);
                    }
                    if (after_is_li && !after_inc_list_item) {
                        const a_delta: i32 = if (stack.isCounterReversed("list-item")) -1 else 1;
                        stack.increment("list-item", a_delta);
                        if (li_val_a := stack.getCounterValue("list-item")) {
                            st_after.after_resolved_list_item_val = li_val_a;
                            st_after.has_after_resolved_list_item_val = true;
                        }
                    }
                    if (st_after.after_counter_set_count > 0) {
                        let asi: usize = 0;
                        while (asi < st_after.after_counter_set_count) : (asi += 1) {
                            const aop = &st_after.after_counter_sets[asi];
                            stack.setCounter(aop.name[0..aop.name_len], aop.val);
                        }
                    }
                    if (st_after.after_content_expr_len > 0) {
                        if (wlen := resolvePseudoContentExpr(st_after.after_content_expr_buf[0..st_after.after_content_expr_len], node, stack, st_after.after_content_buf[0..])) {
                            st_after.after_content_len = wlen;
                            st_after.has_after_content = true;
                        }
                    }
                    if (has_after_reset) {
                        stack.count = pre_after_scope;
                    }
                } else if (st_after.after_content_expr_len > 0) {
                    if (wlen := resolvePseudoContentExpr(st_after.after_content_expr_buf[0..st_after.after_content_expr_len], node, stack, st_after.after_content_buf[0..])) {
                        st_after.after_content_len = wlen;
                        st_after.has_after_content = true;
                    }
                }
            }
            if (!is_contents) {
                const limit_base = if (has_marker_reset) pre_marker_scope_base else child_scope_base;
                if (has_shadowing_reset) {
                    const is_lc_exit = node.hasTag("ol") || node.hasTag("ul") || node.hasTag("menu");
                    let write_idx = entry_stack_count;
                    let read_idx = entry_stack_count;
                    while (read_idx < limit_base && read_idx < stack.count) : (read_idx += 1) {
                        const ent = stack.entries[read_idx];
                        const ent_name = ent.name[0..ent.name_len];
                        if ((!is_lc_exit && ent.reversed) || !Cascade.stackHasCounterBefore(stack, ent_name, scope_base)) {
                            if (write_idx != read_idx) {
                                stack.entries[write_idx] = ent;
                            }
                            write_idx += 1;
                        }
                    }
                    stack.count = write_idx;
                } else {
                    stack.count = limit_base;
                }
            }
        }
    }

    static fn resolveCountersAndPseudo(doc: *const Document, styles: []ComputedStyle) {
        let stack = CssCounterStack{};
        const root_id = if (doc.root_element != NULL_NODE) doc.root_element else 1;
        Cascade.resolveCountersRecursive(doc, styles, root_id, &stack, 0);
    }

    static fn evalContainerCalcExpr(expr_raw: []const u8, container_style: *const ComputedStyle, container_font_px: f32, root_font_px: f32, root_lh_px: f32): f32? {
        let s = std.mem.trim(u8, expr_raw, " \t\r\n");
        if (s.len == 0) return null;
        while (s.len >= 2 && s[0] == '(' && s[s.len - 1] == ')') {
            let d: i32 = 0;
            let wraps = true;
            let k: usize = 0;
            while (k + 1 < s.len) : (k += 1) {
                if (s[k] == '(') d += 1
                else if (s[k] == ')') {
                    d -= 1;
                    if (d == 0) { wraps = false; break; }
                }
            }
            if (!wraps) break;
            s = std.mem.trim(u8, s[1 .. s.len - 1], " \t\r\n");
        }
        // Pass 1: right-to-left + / - at depth 0 (with whitespace around operator for -)
        let depth: i32 = 0;
        let i: usize = s.len;
        while (i > 0) {
            i -= 1;
            const c = s[i];
            if (c == ')') depth += 1
            else if (c == '(') { if (depth > 0) depth -= 1; }
            else if (depth == 0 && (c == '+' || c == '-') && i > 0 && (s[i - 1] == ' ' || s[i - 1] == '\t' || s[i - 1] == ')') && i + 1 < s.len && (s[i + 1] == ' ' || s[i + 1] == '\t' || s[i + 1] == '(')) {
                if (lhs := Cascade.evalContainerCalcExpr(s[0..i], container_style, container_font_px, root_font_px, root_lh_px)) {
                    if (rhs := Cascade.evalContainerCalcExpr(s[i + 1 ..], container_style, container_font_px, root_font_px, root_lh_px)) {
                        return if (c == '+') (lhs + rhs) else (lhs - rhs);
                    }
                }
                return null;
            }
        }
        // Pass 2: right-to-left * / / at depth 0
        depth = 0;
        i = s.len;
        while (i > 0) {
            i -= 1;
            const c = s[i];
            if (c == ')') depth += 1
            else if (c == '(') { if (depth > 0) depth -= 1; }
            else if (depth == 0 && (c == '*' || c == '/') && i > 0 && i + 1 < s.len) {
                if (lhs := Cascade.evalContainerCalcExpr(s[0..i], container_style, container_font_px, root_font_px, root_lh_px)) {
                    if (rhs := Cascade.evalContainerCalcExpr(s[i + 1 ..], container_style, container_font_px, root_font_px, root_lh_px)) {
                        if (c == '*') return lhs * rhs;
                        if (rhs == 0.0) return null;
                        return lhs / rhs;
                    }
                }
                return null;
            }
        }
        return Cascade.parseContainerLengthPx(s, container_style, container_font_px, root_font_px, root_lh_px);
    }

    static fn parseContainerLengthPx(raw: []const u8, container_style: *const ComputedStyle, container_font_px: f32, root_font_px: f32, root_lh_px: f32): f32? {
        let var_buf: [1024]u8 = undefined;
        let syn_inv = false;
        let comp_inv = false;
        let s = std.mem.trim(u8, raw, " \t\r\n");
        if (ComputedStyle.hasVarCallIgnoreCase(s)) {
            s = container_style.resolveVarExprBuf(s, &var_buf, &syn_inv, &comp_inv);
            if (syn_inv || comp_inv) return null;
        }
        if (s.len == 0) return null;
        if (s.len >= 6 && std.ascii.startsWithIgnoreCase(s, "calc(") && s[s.len - 1] == ')') {
            return Cascade.evalContainerCalcExpr(s[5 .. s.len - 1], container_style, container_font_px, root_font_px, root_lh_px);
        }
        if (s.len > 3 && std.ascii.endsWithIgnoreCase(s, "rlh") && !std.ascii.isAlphabetic(s[s.len - 4])) {
            const num_s = std.mem.trim(u8, s[0 .. s.len - 3], " \t\r\n");
            if (v := std.fmt.parseFloat(f32, num_s) catch null) {
                return v * root_lh_px;
            }
        }
        if (s.len > 2 && std.ascii.endsWithIgnoreCase(s, "lh") && !std.ascii.isAlphabetic(s[s.len - 3])) {
            const num_s = std.mem.trim(u8, s[0 .. s.len - 2], " \t\r\n");
            if (v := std.fmt.parseFloat(f32, num_s) catch null) {
                return v * container_style.resolvedLineHeight();
            }
        }
        if (s.len > 4 && std.ascii.endsWithIgnoreCase(s, "rcap") && !std.ascii.isAlphabetic(s[s.len - 5])) {
            const num_s = std.mem.trim(u8, s[0 .. s.len - 4], " \t\r\n");
            if (v := std.fmt.parseFloat(f32, num_s) catch null) {
                return v * root_font_px * 0.8;
            }
        }
        if (s.len > 3 && std.ascii.endsWithIgnoreCase(s, "cap") && !std.ascii.isAlphabetic(s[s.len - 4])) {
            const num_s = std.mem.trim(u8, s[0 .. s.len - 3], " \t\r\n");
            if (v := std.fmt.parseFloat(f32, num_s) catch null) {
                return v * container_font_px * 0.8;
            }
        }
        if (s.len > 3 && (std.ascii.endsWithIgnoreCase(s, "rex") || std.ascii.endsWithIgnoreCase(s, "rch")) && !std.ascii.isAlphabetic(s[s.len - 4])) {
            const num_s = std.mem.trim(u8, s[0 .. s.len - 3], " \t\r\n");
            if (v := std.fmt.parseFloat(f32, num_s) catch null) {
                return v * root_font_px * 0.5;
            }
        }
        if (s.len > 3 && std.ascii.endsWithIgnoreCase(s, "ric") && !std.ascii.isAlphabetic(s[s.len - 4])) {
            const num_s = std.mem.trim(u8, s[0 .. s.len - 3], " \t\r\n");
            if (v := std.fmt.parseFloat(f32, num_s) catch null) {
                return v * root_font_px;
            }
        }
        if (s.len > 2 && std.ascii.endsWithIgnoreCase(s, "ic") && !std.ascii.isAlphabetic(s[s.len - 3])) {
            const num_s = std.mem.trim(u8, s[0 .. s.len - 2], " \t\r\n");
            if (v := std.fmt.parseFloat(f32, num_s) catch null) {
                return v * container_font_px;
            }
        }
        if (l := CssLength.parse(s)) {
            const is_root_rel = std.ascii.endsWithIgnoreCase(s, "rem") ||
                std.ascii.endsWithIgnoreCase(s, "rex") ||
                std.ascii.endsWithIgnoreCase(s, "rcap") ||
                std.ascii.endsWithIgnoreCase(s, "rch") ||
                std.ascii.endsWithIgnoreCase(s, "ric") ||
                std.ascii.endsWithIgnoreCase(s, "rlh");
            const fpx = if (is_root_rel) root_font_px else container_font_px;
            return @floatCast(l.toPx(@as(f64, fpx), @as(f64, g_cascade_viewport_w), @as(f64, g_cascade_viewport_h)));
        }
        if (vp := parseViewportLength(s)) {
            return @floatCast(resolveViewportUnitPx(vp.value, vp.kind, g_cascade_viewport_w, g_cascade_viewport_h, false));
        }
        return std.fmt.parseFloat(f32, s) catch null;
    }

    static fn parseContainerRatio(raw: []const u8): f32? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (s.len == 0) return null;
        if (slash := std.mem.indexOfScalar(u8, s, '/')) {
            const num_s = std.mem.trim(u8, s[0..slash], " \t\r\n");
            const den_s = std.mem.trim(u8, s[slash + 1 ..], " \t\r\n");
            const num = std.fmt.parseFloat(f32, num_s) catch return null;
            const den = std.fmt.parseFloat(f32, den_s) catch return null;
            if (den <= 0.0 || num < 0.0) return null;
            return num / den;
        }
        const v = std.fmt.parseFloat(f32, s) catch return null;
        if (v < 0.0) return null;
        return v;
    }

    static fn evalContainerRatioCompare(a: f32, op_kind: u8, b: f32): bool {
        return switch (op_kind) {
            1 => a > b + 0.0001,
            2 => a < b - 0.0001,
            3 => a >= b - 0.0001,
            4 => a <= b + 0.0001,
            5 => @abs(a - b) < 0.0001,
            * => false,
        };
    }

    static fn hasStyleQueryIgnoreCase(raw: []const u8): bool {
        if (raw.len < 6) return false;
        let i: usize = 0;
        while (i + 6 <= raw.len) : (i += 1) {
            if (std.ascii.eqlIgnoreCase(raw[i .. i + 6], "style(")) return true;
        }
        return false;
    }

    static fn evalContainerCompare(a: f32, op_kind: u8, b: f32): bool {
        return switch (op_kind) {
            1 => a > b,
            2 => a < b,
            3 => a >= b,
            4 => a <= b,
            5 => @abs(a - b) < 0.01,
            * => false,
        };
    }

    static fn findNextContainerCmpOp(s: []const u8, out_pos: *usize, out_len: *usize, out_kind: *u8): bool {
        let i: usize = 0;
        let p_depth: usize = 0;
        while (i < s.len) : (i += 1) {
            if (s[i] == '(') { p_depth += 1; continue; }
            if (s[i] == ')' && p_depth > 0) { p_depth -= 1; continue; }
            if (p_depth > 0) continue;
            if (s[i] == '>') {
                out_pos.* = i;
                if (i + 1 < s.len && s[i + 1] == '=') { out_len.* = 2; out_kind.* = 3; } else { out_len.* = 1; out_kind.* = 1; }
                return true;
            }
            if (s[i] == '<') {
                out_pos.* = i;
                if (i + 1 < s.len && s[i + 1] == '=') { out_len.* = 2; out_kind.* = 4; } else { out_len.* = 1; out_kind.* = 2; }
                return true;
            }
            if (s[i] == '=') {
                out_pos.* = i;
                out_len.* = 1;
                out_kind.* = 5;
                return true;
            }
        }
        return false;
    }

    static fn stripOuterContainerParens(raw: []const u8): []const u8 {
        let s = std.mem.trim(u8, raw, " \t\r\n");
        while (s.len >= 2 && s[0] == '(' && s[s.len - 1] == ')') {
            let d: i32 = 0;
            let wraps = true;
            let k: usize = 0;
            while (k + 1 < s.len) : (k += 1) {
                if (s[k] == '(') {
                    d += 1;
                } else if (s[k] == ')') {
                    d -= 1;
                    if (d == 0) {
                        wraps = false;
                        break;
                    }
                }
            }
            if (!wraps) break;
            s = std.mem.trim(u8, s[1 .. s.len - 1], " \t\r\n");
        }
        return s;
    }

    static fn hasTopLevelContainerCombinator(s: []const u8): bool {
        if (s.len >= 4 && std.ascii.eqlIgnoreCase(s[0..3], "not") && (s[3] == ' ' || s[3] == '\t' || s[3] == '\r' || s[3] == '\n' || s[3] == '(')) {
            return true;
        }
        let depth: i32 = 0;
        let pos: usize = 0;
        while (pos < s.len) : (pos += 1) {
            if (s[pos] == '(') {
                depth += 1;
            } else if (s[pos] == ')') {
                if (depth > 0) depth -= 1;
                if (depth == 0) {
                    if (pos + 4 <= s.len && std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 4], "and") &&
                        (pos + 4 == s.len || s[pos + 4] == ' ' || s[pos + 4] == '\t' || s[pos + 4] == '\r' || s[pos + 4] == '\n' || s[pos + 4] == '('))
                    {
                        return true;
                    }
                    if (pos + 3 <= s.len && std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 3], "or") &&
                        (pos + 3 == s.len || s[pos + 3] == ' ' || s[pos + 3] == '\t' || s[pos + 3] == '\r' || s[pos + 3] == '\n' || s[pos + 3] == '('))
                    {
                        return true;
                    }
                }
            } else if (depth == 0) {
                if (s[pos] == ',') return true;
                if (pos + 5 <= s.len &&
                    (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n') &&
                    std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 4], "and") &&
                    (s[pos + 4] == ' ' || s[pos + 4] == '\t' || s[pos + 4] == '\r' || s[pos + 4] == '\n' || s[pos + 4] == '('))
                {
                    return true;
                }
                if (pos + 4 <= s.len &&
                    (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n') &&
                    std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 3], "or") &&
                    (s[pos + 3] == ' ' || s[pos + 3] == '\t' || s[pos + 3] == '\r' || s[pos + 3] == '\n' || s[pos + 3] == '('))
                {
                    return true;
                }
            }
        }
        return false;
    }

    static fn evalSingleContainerClause(clause_raw: []const u8, container_style: *const ComputedStyle, cw: f32, ch: f32, has_block: bool, container_font_px: f32, root_font_px: f32, root_lh_px: f32): bool {
        const trimmed = std.mem.trim(u8, clause_raw, " \t\r\n");
        const s = Cascade.stripOuterContainerParens(trimmed);
        if (s.len == 0) return false;
        if (s.len < trimmed.len && Cascade.hasTopLevelContainerCombinator(s)) {
            return Cascade.evalContainerCondition(s, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
        }

        if (s.len >= 7 && std.ascii.startsWithIgnoreCase(s, "style(") && s[s.len - 1] == ')') {
            let inner = std.mem.trim(u8, s[6 .. s.len - 1], " \t\r\n");
            while (inner.len >= 2 && inner[0] == '(' && inner[inner.len - 1] == ')') {
                inner = std.mem.trim(u8, inner[1 .. inner.len - 1], " \t\r\n");
            }
            if (inner.len == 0) return false;
            if (colon := std.mem.indexOfScalar(u8, inner, ':')) {
                const prop = std.mem.trim(u8, inner[0..colon], " \t\r\n");
                let expected = std.mem.trim(u8, inner[colon + 1 ..], " \t\r\n");
                if (!std.mem.startsWith(u8, prop, "--")) return false;
                let exp_buf: [1024]u8 = undefined;
                if (ComputedStyle.hasVarCallIgnoreCase(expected)) {
                    let syn_inv = false;
                    let comp_inv = false;
                    expected = container_style.resolveVarExprBuf(expected, &exp_buf, &syn_inv, &comp_inv);
                    if (syn_inv || comp_inv) return false;
                }
                if (actual_raw := container_style.getCustomProp(prop)) {
                    let actual = std.mem.trim(u8, actual_raw, " \t\r\n");
                    let act_buf: [1024]u8 = undefined;
                    if (ComputedStyle.hasVarCallIgnoreCase(actual)) {
                        let syn_inv2 = false;
                        let comp_inv2 = false;
                        actual = container_style.resolveVarExprBuf(actual, &act_buf, &syn_inv2, &comp_inv2);
                        if (syn_inv2 || comp_inv2) return false;
                    }
                    return std.mem.eql(u8, actual, expected);
                }
                return false;
            } else {
                if (!std.mem.startsWith(u8, inner, "--")) return false;
                if (actual_raw := container_style.getCustomProp(inner)) {
                    return std.mem.trim(u8, actual_raw, " \t\r\n").len > 0;
                }
                return false;
            }
        }

        if (container_style.container_type == ContainerType.Normal) return false;

        // Colon syntax: min-width: 500px, max-width: 800px, width: 500px, aspect-ratio: 16/9, orientation: landscape
        if (colon := std.mem.indexOfScalar(u8, s, ':')) {
            const prop = std.mem.trim(u8, s[0..colon], " \t\r\n");
            const val_s = std.mem.trim(u8, s[colon + 1 ..], " \t\r\n");
            if (std.ascii.eqlIgnoreCase(prop, "orientation")) {
                if (!has_block) return false;
                if (std.ascii.eqlIgnoreCase(val_s, "portrait")) return ch >= cw;
                if (std.ascii.eqlIgnoreCase(val_s, "landscape")) return cw > ch;
                return false;
            }
            if (std.ascii.eqlIgnoreCase(prop, "min-aspect-ratio")) {
                if (!has_block || ch <= 0.0) return false;
                const rhs = Cascade.parseContainerRatio(val_s) orelse return false;
                return (cw / ch) >= rhs - 0.0001;
            }
            if (std.ascii.eqlIgnoreCase(prop, "max-aspect-ratio")) {
                if (!has_block || ch <= 0.0) return false;
                const rhs = Cascade.parseContainerRatio(val_s) orelse return false;
                return (cw / ch) <= rhs + 0.0001;
            }
            if (std.ascii.eqlIgnoreCase(prop, "aspect-ratio")) {
                if (!has_block || ch <= 0.0) return false;
                const rhs = Cascade.parseContainerRatio(val_s) orelse return false;
                return @abs((cw / ch) - rhs) < 0.0001;
            }
            const rhs_opt = Cascade.parseContainerLengthPx(val_s, container_style, container_font_px, root_font_px, root_lh_px);
            if (rhs_opt == null) return false;
            const rhs = rhs_opt.?;
            if (std.ascii.eqlIgnoreCase(prop, "min-width") || std.ascii.eqlIgnoreCase(prop, "min-inline-size")) {
                return cw >= rhs;
            }
            if (std.ascii.eqlIgnoreCase(prop, "max-width") || std.ascii.eqlIgnoreCase(prop, "max-inline-size")) {
                return cw <= rhs;
            }
            if (std.ascii.eqlIgnoreCase(prop, "width") || std.ascii.eqlIgnoreCase(prop, "inline-size")) {
                return @abs(cw - rhs) < 0.01;
            }
            if (std.ascii.eqlIgnoreCase(prop, "min-height") || std.ascii.eqlIgnoreCase(prop, "min-block-size")) {
                return has_block && ch >= rhs;
            }
            if (std.ascii.eqlIgnoreCase(prop, "max-height") || std.ascii.eqlIgnoreCase(prop, "max-block-size")) {
                return has_block && ch <= rhs;
            }
            if (std.ascii.eqlIgnoreCase(prop, "height") || std.ascii.eqlIgnoreCase(prop, "block-size")) {
                return has_block && @abs(ch - rhs) < 0.01;
            }
            return false;
        }

        // Range syntax: width > 730px, 75px <= width <= 150px, etc.
        let op1_pos: usize = 0;
        let op1_len: usize = 0;
        let op1_kind: u8 = 0; // 1=>, 2=<, 3=>=, 4=<=, 5==
        if (!Cascade.findNextContainerCmpOp(s, &op1_pos, &op1_len, &op1_kind)) return false;
        const lhs_s = std.mem.trim(u8, s[0..op1_pos], " \t\r\n");
        const rest_s = std.mem.trim(u8, s[op1_pos + op1_len ..], " \t\r\n");

        let op2_pos: usize = 0;
        let op2_len: usize = 0;
        let op2_kind: u8 = 0;
        if (Cascade.findNextContainerCmpOp(rest_s, &op2_pos, &op2_len, &op2_kind)) {
            const both_lt = (op1_kind == 2 || op1_kind == 4) && (op2_kind == 2 || op2_kind == 4);
            const both_gt = (op1_kind == 1 || op1_kind == 3) && (op2_kind == 1 || op2_kind == 3);
            if (!both_lt && !both_gt) return false;
            const mid_s = std.mem.trim(u8, rest_s[0..op2_pos], " \t\r\n");
            const rhs_s = std.mem.trim(u8, rest_s[op2_pos + op2_len ..], " \t\r\n");
            if (std.ascii.eqlIgnoreCase(mid_s, "aspect-ratio")) {
                if (!has_block || ch <= 0.0) return false;
                const ratio_val = cw / ch;
                const r1 = Cascade.parseContainerRatio(lhs_s) orelse return false;
                const r2 = Cascade.parseContainerRatio(rhs_s) orelse return false;
                return Cascade.evalContainerRatioCompare(r1, op1_kind, ratio_val) && Cascade.evalContainerRatioCompare(ratio_val, op2_kind, r2);
            }
            let prop_val: f32 = 0.0;
            if (std.ascii.eqlIgnoreCase(mid_s, "width") || std.ascii.eqlIgnoreCase(mid_s, "inline-size")) {
                prop_val = cw;
            } else if (std.ascii.eqlIgnoreCase(mid_s, "height") || std.ascii.eqlIgnoreCase(mid_s, "block-size")) {
                if (!has_block) return false;
                prop_val = ch;
            } else {
                return false;
            }
            const v1 = Cascade.parseContainerLengthPx(lhs_s, container_style, container_font_px, root_font_px, root_lh_px) orelse return false;
            const v2 = Cascade.parseContainerLengthPx(rhs_s, container_style, container_font_px, root_font_px, root_lh_px) orelse return false;
            return Cascade.evalContainerCompare(v1, op1_kind, prop_val) && Cascade.evalContainerCompare(prop_val, op2_kind, v2);
        }

        if (std.ascii.eqlIgnoreCase(lhs_s, "aspect-ratio")) {
            if (!has_block || ch <= 0.0) return false;
            const r_cmp = Cascade.parseContainerRatio(rest_s) orelse return false;
            return Cascade.evalContainerRatioCompare(cw / ch, op1_kind, r_cmp);
        }
        if (std.ascii.eqlIgnoreCase(rest_s, "aspect-ratio")) {
            if (!has_block || ch <= 0.0) return false;
            const r_cmp = Cascade.parseContainerRatio(lhs_s) orelse return false;
            return Cascade.evalContainerRatioCompare(r_cmp, op1_kind, cw / ch);
        }

        let lhs_is_prop = false;
        let prop_val: f32 = 0.0;
        if (std.ascii.eqlIgnoreCase(lhs_s, "width") || std.ascii.eqlIgnoreCase(lhs_s, "inline-size")) {
            lhs_is_prop = true;
            prop_val = cw;
        } else if (std.ascii.eqlIgnoreCase(lhs_s, "height") || std.ascii.eqlIgnoreCase(lhs_s, "block-size")) {
            if (!has_block) return false;
            lhs_is_prop = true;
            prop_val = ch;
        }

        if (lhs_is_prop) {
            const cmp_v = Cascade.parseContainerLengthPx(rest_s, container_style, container_font_px, root_font_px, root_lh_px) orelse return false;
            return Cascade.evalContainerCompare(prop_val, op1_kind, cmp_v);
        } else {
            const cmp_v = Cascade.parseContainerLengthPx(lhs_s, container_style, container_font_px, root_font_px, root_lh_px) orelse return false;
            if (std.ascii.eqlIgnoreCase(rest_s, "width") || std.ascii.eqlIgnoreCase(rest_s, "inline-size")) {
                prop_val = cw;
            } else if (std.ascii.eqlIgnoreCase(rest_s, "height") || std.ascii.eqlIgnoreCase(rest_s, "block-size")) {
                if (!has_block) return false;
                prop_val = ch;
            } else {
                return false;
            }
            return Cascade.evalContainerCompare(cmp_v, op1_kind, prop_val);
        }
    }

    static fn evalContainerAndClause(cond_raw: []const u8, container_style: *const ComputedStyle, cw: f32, ch: f32, has_block: bool, container_font_px: f32, root_font_px: f32, root_lh_px: f32): bool {
        const s = std.mem.trim(u8, cond_raw, " \t\r\n");
        if (s.len == 0) return false;
        if (s.len >= 4 && std.ascii.eqlIgnoreCase(s[0..3], "not") && (s[3] == ' ' || s[3] == '\t' || s[3] == '\r' || s[3] == '\n' || s[3] == '(')) {
            return !Cascade.evalContainerAndClause(s[3..], container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
        }
        let pos: usize = 0;
        let seg_start: usize = 0;
        let depth: i32 = 0;
        let any_clause = false;
        while (pos < s.len) : (pos += 1) {
            if (s[pos] == '(') {
                depth += 1;
            } else if (s[pos] == ')') {
                if (depth > 0) depth -= 1;
                if (depth == 0 && pos + 4 <= s.len &&
                    std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 4], "and") &&
                    (pos + 4 == s.len || s[pos + 4] == ' ' || s[pos + 4] == '\t' || s[pos + 4] == '\r' || s[pos + 4] == '\n' || s[pos + 4] == '('))
                {
                    const seg = std.mem.trim(u8, s[seg_start .. pos + 1], " \t\r\n");
                    if (seg.len > 0) {
                        any_clause = true;
                        if (!Cascade.evalSingleContainerClause(seg, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px)) return false;
                    }
                    seg_start = pos + 4;
                    pos += 3;
                }
            } else if (depth == 0 && pos + 5 <= s.len &&
                (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n') &&
                std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 4], "and") &&
                (s[pos + 4] == ' ' || s[pos + 4] == '\t' || s[pos + 4] == '\r' || s[pos + 4] == '\n' || s[pos + 4] == '(')) {
                const seg = std.mem.trim(u8, s[seg_start..pos], " \t\r\n");
                if (seg.len > 0) {
                    any_clause = true;
                    if (!Cascade.evalSingleContainerClause(seg, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px)) return false;
                }
                seg_start = pos + 4;
                pos += 3;
            }
        }
        const tail = std.mem.trim(u8, s[seg_start..], " \t\r\n");
        if (tail.len > 0) {
            any_clause = true;
            if (!Cascade.evalSingleContainerClause(tail, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px)) return false;
        }
        return any_clause;
    }

    static fn evalContainerOrClause(cond_raw: []const u8, container_style: *const ComputedStyle, cw: f32, ch: f32, has_block: bool, container_font_px: f32, root_font_px: f32, root_lh_px: f32): bool {
        const s = std.mem.trim(u8, cond_raw, " \t\r\n");
        if (s.len == 0) return false;
        let pos: usize = 0;
        let seg_start: usize = 0;
        let depth: i32 = 0;
        while (pos < s.len) : (pos += 1) {
            if (s[pos] == '(') {
                depth += 1;
            } else if (s[pos] == ')') {
                if (depth > 0) depth -= 1;
                if (depth == 0 && pos + 3 <= s.len &&
                    std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 3], "or") &&
                    (pos + 3 == s.len || s[pos + 3] == ' ' || s[pos + 3] == '\t' || s[pos + 3] == '\r' || s[pos + 3] == '\n' || s[pos + 3] == '('))
                {
                    const seg = std.mem.trim(u8, s[seg_start .. pos + 1], " \t\r\n");
                    if (seg.len > 0 && Cascade.evalContainerAndClause(seg, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px)) return true;
                    seg_start = pos + 3;
                    pos += 2;
                }
            } else if (depth == 0 && pos + 4 <= s.len &&
                (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n') &&
                std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 3], "or") &&
                (s[pos + 3] == ' ' || s[pos + 3] == '\t' || s[pos + 3] == '\r' || s[pos + 3] == '\n' || s[pos + 3] == '(')) {
                const seg = std.mem.trim(u8, s[seg_start..pos], " \t\r\n");
                if (seg.len > 0 && Cascade.evalContainerAndClause(seg, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px)) return true;
                seg_start = pos + 3;
                pos += 2;
            }
        }
        const tail = std.mem.trim(u8, s[seg_start..], " \t\r\n");
        return tail.len > 0 && Cascade.evalContainerAndClause(tail, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
    }

    static fn evalSingleContainerClause3(clause_raw: []const u8, container_style: *const ComputedStyle, cw: f32, ch: f32, has_block: bool, container_font_px: f32, root_font_px: f32, root_lh_px: f32): CqEval {
        const trimmed = std.mem.trim(u8, clause_raw, " \t\r\n");
        const s = Cascade.stripOuterContainerParens(trimmed);
        if (s.len == 0) return CqEval.False;
        if (s.len < trimmed.len && Cascade.hasTopLevelContainerCombinator(s)) {
            return Cascade.evalContainerCondition3(s, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
        }
        if (s.len >= 10 && std.ascii.startsWithIgnoreCase(s, "anchored(") && s[s.len - 1] == ')') {
            const inner = std.mem.trim(u8, s[9 .. s.len - 1], " \t\r\n");
            if (colon := std.mem.indexOfScalar(u8, inner, ':')) {
                const feat = std.mem.trim(u8, inner[0..colon], " \t\r\n");
                const val = std.mem.trim(u8, inner[colon + 1 ..], " \t\r\n");
                if (std.ascii.eqlIgnoreCase(feat, "fallback")) {
                    return if (isValidAnchoredFallbackValue(val)) CqEval.False else CqEval.Unknown;
                }
            }
            return CqEval.False;
        }
        return if (Cascade.evalSingleContainerClause(clause_raw, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px)) CqEval.True else CqEval.False;
    }

    static fn evalContainerAndClause3(cond_raw: []const u8, container_style: *const ComputedStyle, cw: f32, ch: f32, has_block: bool, container_font_px: f32, root_font_px: f32, root_lh_px: f32): CqEval {
        const s = std.mem.trim(u8, cond_raw, " \t\r\n");
        if (s.len == 0) return CqEval.False;
        if (s.len >= 4 && std.ascii.eqlIgnoreCase(s[0..3], "not") && (s[3] == ' ' || s[3] == '\t' || s[3] == '\r' || s[3] == '\n' || s[3] == '(')) {
            const sub = Cascade.evalContainerAndClause3(s[3..], container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
            if (sub == CqEval.True) return CqEval.False;
            if (sub == CqEval.False) return CqEval.True;
            return CqEval.Unknown;
        }
        let pos: usize = 0;
        let seg_start: usize = 0;
        let depth: i32 = 0;
        let any_clause = false;
        let saw_unknown = false;
        while (pos < s.len) : (pos += 1) {
            if (s[pos] == '(') {
                depth += 1;
            } else if (s[pos] == ')') {
                if (depth > 0) depth -= 1;
                if (depth == 0 && pos + 4 <= s.len &&
                    std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 4], "and") &&
                    (pos + 4 == s.len || s[pos + 4] == ' ' || s[pos + 4] == '\t' || s[pos + 4] == '\r' || s[pos + 4] == '\n' || s[pos + 4] == '('))
                {
                    const seg = std.mem.trim(u8, s[seg_start .. pos + 1], " \t\r\n");
                    if (seg.len > 0) {
                        any_clause = true;
                        const r = Cascade.evalSingleContainerClause3(seg, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
                        if (r == CqEval.False) return CqEval.False;
                        if (r == CqEval.Unknown) saw_unknown = true;
                    }
                    seg_start = pos + 4;
                    pos += 3;
                }
            } else if (depth == 0 && pos + 5 <= s.len &&
                (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n') &&
                std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 4], "and") &&
                (s[pos + 4] == ' ' || s[pos + 4] == '\t' || s[pos + 4] == '\r' || s[pos + 4] == '\n' || s[pos + 4] == '(')) {
                const seg = std.mem.trim(u8, s[seg_start..pos], " \t\r\n");
                if (seg.len > 0) {
                    any_clause = true;
                    const r = Cascade.evalSingleContainerClause3(seg, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
                    if (r == CqEval.False) return CqEval.False;
                    if (r == CqEval.Unknown) saw_unknown = true;
                }
                seg_start = pos + 4;
                pos += 3;
            }
        }
        const tail = std.mem.trim(u8, s[seg_start..], " \t\r\n");
        if (tail.len > 0) {
            any_clause = true;
            const r = Cascade.evalSingleContainerClause3(tail, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
            if (r == CqEval.False) return CqEval.False;
            if (r == CqEval.Unknown) saw_unknown = true;
        }
        if (!any_clause) return CqEval.False;
        return if (saw_unknown) CqEval.Unknown else CqEval.True;
    }

    static fn evalContainerOrClause3(cond_raw: []const u8, container_style: *const ComputedStyle, cw: f32, ch: f32, has_block: bool, container_font_px: f32, root_font_px: f32, root_lh_px: f32): CqEval {
        const s = std.mem.trim(u8, cond_raw, " \t\r\n");
        if (s.len == 0) return CqEval.False;
        let pos: usize = 0;
        let seg_start: usize = 0;
        let depth: i32 = 0;
        let saw_unknown = false;
        while (pos < s.len) : (pos += 1) {
            if (s[pos] == '(') {
                depth += 1;
            } else if (s[pos] == ')') {
                if (depth > 0) depth -= 1;
                if (depth == 0 && pos + 3 <= s.len &&
                    std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 3], "or") &&
                    (pos + 3 == s.len || s[pos + 3] == ' ' || s[pos + 3] == '\t' || s[pos + 3] == '\r' || s[pos + 3] == '\n' || s[pos + 3] == '('))
                {
                    const seg = std.mem.trim(u8, s[seg_start .. pos + 1], " \t\r\n");
                    if (seg.len > 0) {
                        const r = Cascade.evalContainerAndClause3(seg, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
                        if (r == CqEval.True) return CqEval.True;
                        if (r == CqEval.Unknown) saw_unknown = true;
                    }
                    seg_start = pos + 3;
                    pos += 2;
                }
            } else if (depth == 0 && pos + 4 <= s.len &&
                (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n') &&
                std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 3], "or") &&
                (s[pos + 3] == ' ' || s[pos + 3] == '\t' || s[pos + 3] == '\r' || s[pos + 3] == '\n' || s[pos + 3] == '(')) {
                const seg = std.mem.trim(u8, s[seg_start..pos], " \t\r\n");
                if (seg.len > 0) {
                    const r = Cascade.evalContainerAndClause3(seg, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
                    if (r == CqEval.True) return CqEval.True;
                    if (r == CqEval.Unknown) saw_unknown = true;
                }
                seg_start = pos + 3;
                pos += 2;
            }
        }
        const tail = std.mem.trim(u8, s[seg_start..], " \t\r\n");
        if (tail.len > 0) {
            const r = Cascade.evalContainerAndClause3(tail, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
            if (r == CqEval.True) return CqEval.True;
            if (r == CqEval.Unknown) saw_unknown = true;
        }
        return if (saw_unknown) CqEval.Unknown else CqEval.False;
    }

    static fn evalContainerCondition3(cond_raw: []const u8, container_style: *const ComputedStyle, cw: f32, ch: f32, has_block: bool, container_font_px: f32, root_font_px: f32, root_lh_px: f32): CqEval {
        const s = std.mem.trim(u8, cond_raw, " \t\r\n");
        if (s.len == 0) return CqEval.False;
        let pos: usize = 0;
        let seg_start: usize = 0;
        let depth: i32 = 0;
        let saw_unknown = false;
        while (pos < s.len) : (pos += 1) {
            if (s[pos] == '(') {
                depth += 1;
            } else if (s[pos] == ')') {
                if (depth > 0) depth -= 1;
            } else if (depth == 0 && s[pos] == ',') {
                const seg = std.mem.trim(u8, s[seg_start..pos], " \t\r\n");
                if (seg.len > 0) {
                    const r = Cascade.evalContainerOrClause3(seg, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
                    if (r == CqEval.True) return CqEval.True;
                    if (r == CqEval.Unknown) saw_unknown = true;
                }
                seg_start = pos + 1;
            }
        }
        const tail = std.mem.trim(u8, s[seg_start..], " \t\r\n");
        if (tail.len > 0) {
            const r = Cascade.evalContainerOrClause3(tail, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
            if (r == CqEval.True) return CqEval.True;
            if (r == CqEval.Unknown) saw_unknown = true;
        }
        return if (saw_unknown) CqEval.Unknown else CqEval.False;
    }

    static fn evalContainerCondition(cond_raw: []const u8, container_style: *const ComputedStyle, cw: f32, ch: f32, has_block: bool, container_font_px: f32, root_font_px: f32, root_lh_px: f32): bool {
        return Cascade.evalContainerCondition3(cond_raw, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px) == CqEval.True;
    }

    static fn applyPseudoRuleDecl(
        st: *ComputedStyle,
        matched_before: bool,
        matched_after: bool,
        decl: *const CssProperty,
        effective_root_font_px: f32,
    ) {
        if (std.ascii.eqlIgnoreCase(decl.name, "content")) {
            if (matched_before) {
                if (hasDynamicPseudoContent(decl.value)) {
                    const elen = @min(decl.value.len, 128);
                    std.mem.copyForwards(u8, st.before_content_expr_buf[0..elen], decl.value[0..elen]);
                    st.before_content_expr_len = elen;
                    st.has_before_content = true;
                } else if (clen := parsePseudoContentValue(decl.value, st.before_content_buf[0..])) {
                    st.before_content_len = clen;
                    st.before_content_expr_len = 0;
                    st.has_before_content = true;
                } else {
                    st.before_content_len = 0;
                    st.before_content_expr_len = 0;
                    st.has_before_content = false;
                }
            }
            if (matched_after) {
                if (hasDynamicPseudoContent(decl.value)) {
                    const elen = @min(decl.value.len, 128);
                    std.mem.copyForwards(u8, st.after_content_expr_buf[0..elen], decl.value[0..elen]);
                    st.after_content_expr_len = elen;
                    st.has_after_content = true;
                } else if (clen := parsePseudoContentValue(decl.value, st.after_content_buf[0..])) {
                    st.after_content_len = clen;
                    st.after_content_expr_len = 0;
                    st.has_after_content = true;
                } else {
                    st.after_content_len = 0;
                    st.after_content_expr_len = 0;
                    st.has_after_content = false;
                }
            }
        } else if (std.ascii.eqlIgnoreCase(decl.name, "visibility")) {
            if (v := Visibility.parse(decl.value)) {
                if (matched_before) st.before_visibility = v;
                if (matched_after) st.after_visibility = v;
            }
        } else if (std.ascii.eqlIgnoreCase(decl.name, "display")) {
            if (d := Display.parse(decl.value)) {
                if (matched_before) st.before_display = d;
                if (matched_after) st.after_display = d;
            }
        } else if (std.ascii.eqlIgnoreCase(decl.name, "counter-reset")) {
            let tmp_ops: [4]CssCounterOp = [CssCounterOp{}; 4];
            const cnt = parseCounterOps(decl.value, 0, true, &tmp_ops);
            const take = @min(cnt, 2);
            if (matched_before) {
                let ci_op: usize = 0;
                while (ci_op < take) : (ci_op += 1) st.before_counter_resets[ci_op] = tmp_ops[ci_op];
                st.before_counter_reset_count = take;
            }
            if (matched_after) {
                let ci_op: usize = 0;
                while (ci_op < take) : (ci_op += 1) st.after_counter_resets[ci_op] = tmp_ops[ci_op];
                st.after_counter_reset_count = take;
            }
        } else if (std.ascii.eqlIgnoreCase(decl.name, "counter-increment")) {
            let tmp_ops: [4]CssCounterOp = [CssCounterOp{}; 4];
            const cnt = parseCounterOps(decl.value, 1, false, &tmp_ops);
            const take = @min(cnt, 2);
            if (matched_before) {
                let ci_op: usize = 0;
                while (ci_op < take) : (ci_op += 1) st.before_counter_incs[ci_op] = tmp_ops[ci_op];
                st.before_counter_inc_count = take;
            }
            if (matched_after) {
                let ci_op: usize = 0;
                while (ci_op < take) : (ci_op += 1) st.after_counter_incs[ci_op] = tmp_ops[ci_op];
                st.after_counter_inc_count = take;
            }
        } else if (std.ascii.eqlIgnoreCase(decl.name, "counter-set")) {
            let tmp_ops: [4]CssCounterOp = [CssCounterOp{}; 4];
            const cnt = parseCounterOps(decl.value, 0, false, &tmp_ops);
            const take = @min(cnt, 2);
            if (matched_before) {
                let ci_op: usize = 0;
                while (ci_op < take) : (ci_op += 1) st.before_counter_sets[ci_op] = tmp_ops[ci_op];
                st.before_counter_set_count = take;
            }
            if (matched_after) {
                let ci_op: usize = 0;
                while (ci_op < take) : (ci_op += 1) st.after_counter_sets[ci_op] = tmp_ops[ci_op];
                st.after_counter_set_count = take;
            }
        } else {
            st.applyPseudoStyleDecl(matched_before, matched_after, decl.name, decl.value, effective_root_font_px);
        }
    }

    static fn setWebkitScrollbarHidden(st: *ComputedStyle) {
        st.webkit_scrollbar_hidden = true;
    }

    static fn setMarkerContentNone(st: *ComputedStyle, v: bool) {
        st.has_marker_content_none = v;
        if (v) {
            st.has_marker_content = false;
            st.marker_content_expr_len = 0;
        }
    }

    static fn applyMarkerContentDecl(st: *ComputedStyle, raw_val: []const u8) {
        const mv = std.mem.trim(u8, raw_val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(mv, "none")) {
            st.has_marker_content_none = true;
            st.has_marker_content = false;
            st.marker_content_expr_len = 0;
        } else if (std.ascii.eqlIgnoreCase(mv, "normal")) {
            st.has_marker_content_none = false;
            st.has_marker_content = false;
            st.marker_content_expr_len = 0;
        } else if (mv.len > 0) {
            st.has_marker_content_none = false;
            st.has_marker_content = true;
            const take = @min(mv.len, 128);
            std.mem.copyForwards(u8, st.marker_content_expr_buf[0..take], mv[0..take]);
            st.marker_content_expr_len = take;
        }
    }

    static fn applyMarkerDecl(st: *ComputedStyle, decl: *const CssProperty, root_font_px: f32) {
        if (std.ascii.eqlIgnoreCase(decl.name, "content")) {
            Cascade.applyMarkerContentDecl(st, decl.value);
            return;
        }
        if (std.ascii.eqlIgnoreCase(decl.name, "counter-reset")) {
            st.marker_counter_reset_count = parseCounterOps(decl.value, 0, true, &st.marker_counter_resets);
            return;
        }
        if (std.ascii.eqlIgnoreCase(decl.name, "counter-increment")) {
            st.marker_counter_inc_count = parseCounterOps(decl.value, 1, false, &st.marker_counter_incs);
            return;
        }
        if (std.ascii.eqlIgnoreCase(decl.name, "counter-set")) {
            st.marker_counter_set_count = parseCounterOps(decl.value, 0, false, &st.marker_counter_sets);
            return;
        }
        if (std.ascii.eqlIgnoreCase(decl.name, "quotes")) {
            const trimmed_q = std.mem.trim(u8, decl.value, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trimmed_q, "inherit") || std.ascii.eqlIgnoreCase(trimmed_q, "unset")) {
                st.marker_has_quotes = false;
                st.marker_quote_open_len = 0;
                st.marker_quote_close_len = 0;
                return;
            }
            if (parseQuotesPair(trimmed_q, &st.marker_quote_open_buf, &st.marker_quote_open_len, &st.marker_quote_close_buf, &st.marker_quote_close_len)) {
                st.marker_has_quotes = true;
            } else {
                st.marker_has_quotes = false;
                st.marker_quote_open_len = 0;
                st.marker_quote_close_len = 0;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(decl.name, "font-size")) {
            const trimmed_fs = std.mem.trim(u8, decl.value, " \t\r\n");
            const base_fs = if (st.font_size_px > 0.0) st.font_size_px else 16.0;
            if (std.ascii.eqlIgnoreCase(trimmed_fs, "initial")) {
                st.has_marker_font_size = true;
                st.marker_font_size_px = 16.0;
                return;
            }
            if (std.ascii.eqlIgnoreCase(trimmed_fs, "inherit") || std.ascii.eqlIgnoreCase(trimmed_fs, "unset")) {
                st.has_marker_font_size = false;
                st.marker_font_size_px = 0.0;
                return;
            }
            if (kw_px := parseFontSizeKeywordPx(trimmed_fs, base_fs)) {
                st.has_marker_font_size = true;
                st.marker_font_size_px = kw_px;
                return;
            }
            if (l := CssLength.parse(trimmed_fs)) {
                if (l.value < 0.0) return;
                if (l.unit == CssUnit.Unitless && l.value != 0.0) return;
                let fs: f32 = base_fs;
                if (l.unit == CssUnit.Percent) {
                    const ratio: f32 = @floatCast(l.value / 100.0);
                    fs = base_fs * ratio;
                } else if (l.unit == CssUnit.Em) {
                    const mult: f32 = @floatCast(l.value);
                    fs = base_fs * mult;
                } else if (l.unit == CssUnit.Rem) {
                    const mult: f32 = @floatCast(l.value);
                    fs = root_font_px * mult;
                } else {
                    fs = @floatCast(l.toPx(0.0, base_fs, root_font_px));
                }
                if (std.math.isFinite(fs) && fs >= 0.0) {
                    st.has_marker_font_size = true;
                    st.marker_font_size_px = fs;
                }
            }
        }
    }

    static fn normalizePseudoBase(base_raw: []const u8, buf: []u8): []const u8 {
        if (base_raw.len == 0) return "*";
        const last_c = base_raw[base_raw.len - 1];
        if ((last_c == '>' || last_c == '+' || last_c == '~') && base_raw.len + 2 <= buf.len) {
            std.mem.copyForwards(u8, buf[0..base_raw.len], base_raw);
            buf[base_raw.len] = ' ';
            buf[base_raw.len + 1] = '*';
            return buf[0 .. base_raw.len + 2];
        }
        return base_raw;
    }

    static fn setAccentColorSlot(st: *ComputedStyle, w: u64, c: CssColor) {
        if (st.tryClaimSlot(PROP_ACCENT_COLOR, w)) {
            st.has_accent_color = true;
            st.accent_color = c;
        }
    }

    static fn setPlaceholderColor(st: *ComputedStyle, c: CssColor) {
        st.placeholder_color = c;
        st.has_placeholder_color = true;
    }

    static fn containerMatchesName(anc_cname: []const u8, req_name: []const u8): bool {
        if (req_name.len == 0) return true;
        if (anc_cname.len == 0) return false;
        let it = std.mem.tokenizeAny(u8, anc_cname, " \t\r\n");
        while (tok := it.next()) {
            if (std.mem.eql(u8, tok, req_name)) return true;
        }
        return false;
    }

    static fn applyContainerDecl(st: *ComputedStyle, node: *const NodeData, decl: *const CssProperty, weight: u64, root_font_px: f32) {
        const dname = std.mem.trim(u8, decl.name, " \t\r\n");
        const dval = std.mem.trim(u8, decl.value, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(dname, "display") && std.ascii.eqlIgnoreCase(dval, "revert")) {
            if (st.tryClaimSlot(PROP_DISPLAY, weight)) {
                let ua_st = ComputedStyle{};
                ua_st.initForNode(node, null);
                st.display = ua_st.display;
            }
            return;
        }
        st.applyProperty(decl, weight, root_font_px);
    }

    /// Recomputes styles including `@container` queries resolved against the laid-out ancestor container boxes.
    static fn computeStylesWithContainers(
        doc: *const Document,
        sheet: *const StyleSheet,
        out_styles: []ComputedStyle,
        box_widths: []const f32,
        box_heights: []const f32,
        root_font_px: f32,
    ) {
        Cascade.computeStylesInternal(doc, sheet, out_styles, box_widths, box_heights, root_font_px);
        if (sheet.container_rule_count == 0) return;

        const total = doc.nodes.items.len;
        let effective_root_font_px: f32 = root_font_px;
        let effective_root_lh_px: f32 = root_font_px * 1.2;
        if (doc.root_element != NULL_NODE && @as(usize, doc.root_element) < out_styles.len) {
            effective_root_font_px = out_styles[@as(usize, doc.root_element)].font_size_px;
            effective_root_lh_px = out_styles[@as(usize, doc.root_element)].resolvedLineHeight();
        }
        let nid: usize = 1;
        while (nid < total && nid < out_styles.len) : (nid += 1) {
            const node = &doc.nodes.items[nid];
            const is_shadow_root = (node.node_type == NodeType.Document && std.mem.eql(u8, node.tag_name, "#shadow-root"));
            if (node.node_type != NodeType.Element && !is_shadow_root) continue;

            // Sync inherited properties from parent (which may have been updated by @container rules)
            if (node.parent != NULL_NODE && @as(usize, node.parent) < nid && @as(usize, node.parent) < out_styles.len) {
                const p_st = &out_styles[@as(usize, node.parent)];
                let st = &out_styles[nid];
                const tag = HtmlTag.fromName(node.tag_name);
                if (st.weights[PROP_COLOR] == 0) {
                    st.color = p_st.color;
                    st.inherited_color = p_st.color;
                }
                if (st.weights[PROP_FONT_SIZE] == 0 && tag != .H1 && tag != .H2 && tag != .H3 && tag != .H4 && tag != .H5 && tag != .H6) {
                    st.font_size_px = p_st.font_size_px;
                }
                if (st.weights[PROP_FONT_WEIGHT] == 0 && tag != .B && tag != .Strong) {
                    st.font_weight = p_st.font_weight;
                }
                if (st.weights[PROP_FONT_FAMILY] == 0 && p_st.font_family_len > 0) {
                    const copy_len = @min(p_st.font_family_len, st.font_family_buf.len);
                    @memcpy(st.font_family_buf[0..copy_len], p_st.font_family_buf[0..copy_len]);
                    st.font_family_len = copy_len;
                    st.webfont = p_st.webfont;
                }
                if (st.weights[PROP_LINE_HEIGHT] == 0) {
                    st.has_line_height = p_st.has_line_height;
                    st.line_height_is_number = p_st.line_height_is_number;
                    st.line_height_number = p_st.line_height_number;
                    st.line_height_px = if (p_st.line_height_is_number) (st.font_size_px * p_st.line_height_number) else p_st.line_height_px;
                }
                if (st.weights[PROP_VISIBILITY] == 0) {
                    st.visibility = p_st.visibility;
                }
                if (st.weights[PROP_WHITE_SPACE] == 0 && !node.hasTag("pre")) {
                    st.white_space = p_st.white_space;
                }
                if (st.weights[PROP_COLOR_SCHEME] == 0) {
                    st.color_scheme = p_st.color_scheme;
                }
                if (st.weights[PROP_DIRECTION] == 0 && !st.has_explicit_direction) {
                    st.direction = p_st.direction;
                }
                if (st.weights[PROP_TEXT_ALIGN] == 0) {
                    st.text_align = p_st.text_align;
                }
                if (st.weights[PROP_TEXT_FILL_COLOR] == 0) {
                    st.text_fill_color = p_st.text_fill_color;
                    st.has_text_fill_color = p_st.has_text_fill_color;
                }
                if (st.weights[PROP_ACCENT_COLOR] == 0) {
                    st.accent_color = p_st.accent_color;
                    st.has_accent_color = p_st.has_accent_color;
                }
                if (st.weights[PROP_CARET_COLOR] == 0) {
                    st.caret_color = p_st.caret_color;
                    st.has_caret_color = p_st.has_caret_color;
                }
                if (st.weights[PROP_POINTER_EVENTS] == 0) {
                    st.pointer_events_none = p_st.pointer_events_none;
                }
                if (st.weights[PROP_BORDER_COLLAPSE] == 0) {
                    st.border_collapse = p_st.border_collapse;
                }
                if (st.weights[PROP_BORDER_SPACING] == 0 && tag != .Table) {
                    st.border_spacing_h = p_st.border_spacing_h;
                    st.border_spacing_v = p_st.border_spacing_v;
                }
                if (st.weights[PROP_WORD_SPACING] == 0) {
                    st.word_spacing_px = p_st.word_spacing_px;
                }
                if (st.weights[PROP_CAPTION_SIDE] == 0) {
                    st.caption_side = p_st.caption_side;
                }
                if (st.weights[PROP_EMPTY_CELLS] == 0) {
                    st.empty_cells_hide = p_st.empty_cells_hide;
                }
                let p_cpi: usize = 0;
                while (p_cpi < p_st.custom_prop_count && p_cpi < 16) : (p_cpi += 1) {
                    const p_cp = p_st.custom_props[p_cpi];
                    if (p_cp.is_unset || p_cp.value.len == 0) continue;
                    let found_cp = false;
                    let c_cpi: usize = 0;
                    while (c_cpi < st.custom_prop_count) : (c_cpi += 1) {
                        if (ComputedStyle.eqlCssCustomPropName(st.custom_props[c_cpi].name, p_cp.name)) {
                            found_cp = true;
                            if (st.custom_props[c_cpi].weight == 0) {
                                st.custom_props[c_cpi].value = p_cp.value;
                                st.custom_props[c_cpi].inherited_value = p_cp.value;
                                st.custom_props[c_cpi].is_unset = false;
                            }
                            break;
                        }
                    }
                    if (!found_cp && st.custom_prop_count < 16) {
                        st.custom_props[st.custom_prop_count] = CustomProp{
                            name: p_cp.name,
                            value: p_cp.value,
                            inherited_value: p_cp.value,
                            is_unset: false,
                            weight: 0,
                        };
                        st.custom_prop_count += 1;
                    }
                }
            }
            if (node.node_type != NodeType.Element) continue;

            const node_id_u32: NodeId = @intCast(nid);
            let source_order: u32 = 100000;
            let matched_any = false;
            const is_range_input = node.hasTag("input") && std.ascii.eqlIgnoreCase(node.getAttribute("type") ?? "", "range");
            let placeholder_color_raw: []const u8 = "";
            let placeholder_color_weight: u64 = 0;

            let ci: usize = 0;
            while (ci < sheet.container_rule_count) : (ci += 1) {
                const cr = &sheet.container_rules[ci];
                const has_style_query = Cascade.hasStyleQueryIgnoreCase(cr.condition);
                let anc = node.parent;
                let found_anc: NodeId = NULL_NODE;
                while (anc != NULL_NODE && @as(usize, anc) < out_styles.len) {
                    const anc_st = &out_styles[@as(usize, anc)];
                    const is_size_container = (anc_st.container_type != ContainerType.Normal);
                    if (is_size_container || has_style_query) {
                        const anc_cname = anc_st.container_name_buf[0..anc_st.container_name_len];
                        if (Cascade.containerMatchesName(anc_cname, cr.name)) {
                            found_anc = anc;
                            break;
                        }
                    }
                    anc = doc.nodes.items[@as(usize, anc)].parent;
                }
                let normal_cond_ok = false;
                if (found_anc != NULL_NODE) {
                    const anc_idx = @as(usize, found_anc);
                    const cw = if (anc_idx < box_widths.len) box_widths[anc_idx] else 0.0;
                    const ch = if (anc_idx < box_heights.len) box_heights[anc_idx] else 0.0;
                    const has_block = (out_styles[anc_idx].container_type == ContainerType.Size);
                    const container_font_px = out_styles[anc_idx].font_size_px;
                    let cq_sib_buf: [256]u8 = [0; 256];
                    const cond_eff = if (Cascade.hasSiblingFnIgnoreCase(cr.condition))
                        Cascade.resolveSiblingFnsInValue(cr.condition, doc, found_anc, cq_sib_buf[0..])
                    else
                        cr.condition;
                    normal_cond_ok = Cascade.evalContainerCondition(cond_eff, &out_styles[anc_idx], cw, ch, has_block, container_font_px, effective_root_font_px, effective_root_lh_px);
                }

                // Pseudo-elements can query their originating element as a container.
                let pseudo_anc: NodeId = found_anc;
                const self_st = &out_styles[nid];
                const self_is_size_container = (self_st.container_type != ContainerType.Normal);
                if (self_is_size_container || has_style_query) {
                    const self_cname = self_st.container_name_buf[0..self_st.container_name_len];
                    if (Cascade.containerMatchesName(self_cname, cr.name)) {
                        pseudo_anc = node_id_u32;
                    }
                }
                let pseudo_cond_ok = false;
                if (pseudo_anc == found_anc) {
                    pseudo_cond_ok = normal_cond_ok;
                } else if (pseudo_anc != NULL_NODE) {
                    const p_anc_idx = @as(usize, pseudo_anc);
                    const pcw = if (p_anc_idx < box_widths.len) box_widths[p_anc_idx] else 0.0;
                    const pch = if (p_anc_idx < box_heights.len) box_heights[p_anc_idx] else 0.0;
                    const p_has_block = (out_styles[p_anc_idx].container_type == ContainerType.Size);
                    const p_container_font_px = out_styles[p_anc_idx].font_size_px;
                    let pq_sib_buf: [256]u8 = [0; 256];
                    const p_cond_eff = if (Cascade.hasSiblingFnIgnoreCase(cr.condition))
                        Cascade.resolveSiblingFnsInValue(cr.condition, doc, pseudo_anc, pq_sib_buf[0..])
                    else
                        cr.condition;
                    pseudo_cond_ok = Cascade.evalContainerCondition(p_cond_eff, &out_styles[p_anc_idx], pcw, pch, p_has_block, p_container_font_px, effective_root_font_px, effective_root_lh_px);
                }

                if (!normal_cond_ok && !pseudo_cond_ok) continue;

                const nested_opt = std.heap.page_allocator.alloc(CssRule, 8) catch null;
                if (nested_opt == null) continue;
                let nested_rules = nested_opt.?;
                defer std.heap.page_allocator.free(nested_rules);
                let ni_init: usize = 0;
                while (ni_init < 8) : (ni_init += 1) {
                    nested_rules[ni_init] = CssRule{};
                }
                const n_cnt = CssStylesheetParser.parseStylesheet(cr.nested_body, nested_rules);
                const tmp_entry_opt = std.heap.page_allocator.alloc(StyleRuleEntry, 1) catch null;
                if (tmp_entry_opt == null) continue;
                let tmp_entry_slice = tmp_entry_opt.?;
                defer std.heap.page_allocator.free(tmp_entry_slice);

                let ri: usize = 0;
                while (ri < n_cnt) : (ri += 1) {
                    if (nested_rules[ri].kind != CssRuleKind.Style) continue;
                    tmp_entry_slice[0] = StyleRuleEntry{};
                    StyleSheet.fillStyleRuleEntry(&tmp_entry_slice[0], &nested_rules[ri]);
                    const rule = &tmp_entry_slice[0];

                    let has_range_thumb_pseudo = false;
                    let has_non_pseudo_sel = false;
                    let matched_range_thumb = false;
                    let matched_before_pseudo = false;
                    let matched_after_pseudo = false;
                    let matched_before_marker_pseudo = false;
                    let matched_after_marker_pseudo = false;
                    let matched_marker_pseudo = false;
                    let matched_first_letter_pseudo = false;
                    let matched_first_line_pseudo = false;
                    let matched_webkit_scrollbar_pseudo = false;
                    let matched_placeholder_pseudo = false;
                    let placeholder_spec: u32 = 0;
                    let si_p: usize = 0;
                    while (si_p < rule.selectors.count) : (si_p += 1) {
                        const raw_sel = rule.selectors.selectors[si_p].raw;
                        let thumb_pos: usize? = std.mem.indexOf(u8, raw_sel, "::-webkit-slider-thumb");
                        if (thumb_pos == null) {
                            thumb_pos = std.mem.indexOf(u8, raw_sel, "::-moz-range-thumb");
                        }
                        if (tp := thumb_pos) {
                            has_range_thumb_pseudo = true;
                            if (pseudo_cond_ok && is_range_input && !matched_range_thumb) {
                                const base_raw = std.mem.trim(u8, raw_sel[0..tp], " \t\r\n");
                                const base_sel_str = if (base_raw.len > 0) base_raw else "*";
                                const base_list = SelectorList.parse(base_sel_str);
                                if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                    matched_range_thumb = true;
                                }
                            }
                        } else if (pp := Cascade.findPlaceholderPseudo(raw_sel)) {
                            if (pseudo_cond_ok) {
                                const base_raw = std.mem.trim(u8, raw_sel[0..pp], " \t\r\n");
                                const base_sel_str = if (base_raw.len > 0) base_raw else "*";
                                const base_list = SelectorList.parse(base_sel_str);
                                if (sp := Matcher.matchBestSpecificity(doc, node_id_u32, &base_list)) {
                                    if (!matched_placeholder_pseudo || sp > placeholder_spec) {
                                        placeholder_spec = sp;
                                    }
                                    matched_placeholder_pseudo = true;
                                }
                            }
                        } else if (bmp := Cascade.findBeforeMarkerPseudo(raw_sel)) {
                            if (pseudo_cond_ok && !matched_before_marker_pseudo) {
                                const base_raw = std.mem.trim(u8, raw_sel[0..bmp], " \t\r\n");
                                const base_sel_str = if (base_raw.len > 0) base_raw else "*";
                                const base_list = SelectorList.parse(base_sel_str);
                                if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                    matched_before_marker_pseudo = true;
                                }
                            }
                        } else if (amp := Cascade.findAfterMarkerPseudo(raw_sel)) {
                            if (pseudo_cond_ok && !matched_after_marker_pseudo) {
                                const base_raw = std.mem.trim(u8, raw_sel[0..amp], " \t\r\n");
                                const base_sel_str = if (base_raw.len > 0) base_raw else "*";
                                const base_list = SelectorList.parse(base_sel_str);
                                if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                    matched_after_marker_pseudo = true;
                                }
                            }
                        } else if (bp := Cascade.findBeforePseudo(raw_sel)) {
                            if (pseudo_cond_ok && !matched_before_pseudo) {
                                const base_raw = std.mem.trim(u8, raw_sel[0..bp], " \t\r\n");
                                const base_sel_str = if (base_raw.len > 0) base_raw else "*";
                                const base_list = SelectorList.parse(base_sel_str);
                                if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                    matched_before_pseudo = true;
                                }
                            }
                        } else if (ap := Cascade.findAfterPseudo(raw_sel)) {
                            if (pseudo_cond_ok && !matched_after_pseudo) {
                                const base_raw = std.mem.trim(u8, raw_sel[0..ap], " \t\r\n");
                                const base_sel_str = if (base_raw.len > 0) base_raw else "*";
                                const base_list = SelectorList.parse(base_sel_str);
                                if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                    matched_after_pseudo = true;
                                }
                            }
                        } else if (wsp := Cascade.findWebkitScrollbarPseudo(raw_sel)) {
                            if (pseudo_cond_ok && !matched_webkit_scrollbar_pseudo) {
                                const base_raw = std.mem.trim(u8, raw_sel[0..wsp], " \t\r\n");
                                const base_sel_str = if (base_raw.len > 0) base_raw else "*";
                                const base_list = SelectorList.parse(base_sel_str);
                                if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                    matched_webkit_scrollbar_pseudo = true;
                                }
                            }
                        } else if (mp := Cascade.findMarkerPseudo(raw_sel)) {
                            if (pseudo_cond_ok && !matched_marker_pseudo) {
                                const base_raw = std.mem.trim(u8, raw_sel[0..mp], " \t\r\n");
                                let base_buf: [256]u8 = undefined;
                                const base_sel_str = Cascade.normalizePseudoBase(base_raw, &base_buf);
                                const base_list = SelectorList.parse(base_sel_str);
                                if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                    matched_marker_pseudo = true;
                                }
                            }
                        } else if (flp := Cascade.findFirstLetterPseudo(raw_sel)) {
                            if (pseudo_cond_ok && !matched_first_letter_pseudo) {
                                const base_raw = std.mem.trim(u8, raw_sel[0..flp], " \t\r\n");
                                let base_buf: [256]u8 = undefined;
                                const base_sel_str = Cascade.normalizePseudoBase(base_raw, &base_buf);
                                const base_list = SelectorList.parse(base_sel_str);
                                if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                    matched_first_letter_pseudo = true;
                                }
                            }
                        } else if (flnp := Cascade.findFirstLinePseudo(raw_sel)) {
                            if (pseudo_cond_ok && !matched_first_line_pseudo) {
                                const base_raw = std.mem.trim(u8, raw_sel[0..flnp], " \t\r\n");
                                let base_buf: [256]u8 = undefined;
                                const base_sel_str = Cascade.normalizePseudoBase(base_raw, &base_buf);
                                const base_list = SelectorList.parse(base_sel_str);
                                if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                    matched_first_line_pseudo = true;
                                }
                            }
                        } else if (std.mem.indexOf(u8, raw_sel, "::") == null && Cascade.findBeforePseudo(raw_sel) == null && Cascade.findAfterPseudo(raw_sel) == null && Cascade.findMarkerPseudo(raw_sel) == null && Cascade.findFirstLetterPseudo(raw_sel) == null && Cascade.findFirstLinePseudo(raw_sel) == null) {
                            has_non_pseudo_sel = true;
                        }
                    }

                    if (pseudo_cond_ok) {
                        if (matched_webkit_scrollbar_pseudo) {
                            let wd_i: usize = 0;
                            while (wd_i < rule.decl_count) : (wd_i += 1) {
                                const decl = &rule.declarations[wd_i];
                                if (std.ascii.eqlIgnoreCase(decl.name, "display")) {
                                    const dv = std.mem.trim(u8, decl.value, " \t\r\n");
                                    if (std.ascii.eqlIgnoreCase(dv, "none")) {
                                        Cascade.setWebkitScrollbarHidden(*out_styles[nid]);
                                    }
                                }
                            }
                        }
                        if (matched_placeholder_pseudo) {
                            let pd_i: usize = 0;
                            while (pd_i < rule.decl_count) : (pd_i += 1) {
                                const decl = &rule.declarations[pd_i];
                                if (std.ascii.eqlIgnoreCase(decl.name, "color")) {
                                    const w = Cascade.packWeightLayered(false, false, rule.layer_order, placeholder_spec, source_order);
                                    source_order += 1;
                                    if (w >= placeholder_color_weight) {
                                        placeholder_color_weight = w;
                                        placeholder_color_raw = decl.value;
                                    }
                                }
                            }
                            let pi_i: usize = 0;
                            while (pi_i < rule.important_count) : (pi_i += 1) {
                                const decl = &rule.important_declarations[pi_i];
                                if (std.ascii.eqlIgnoreCase(decl.name, "color")) {
                                    const w = Cascade.packWeightLayered(true, false, rule.layer_order, placeholder_spec, source_order);
                                    source_order += 1;
                                    if (w >= placeholder_color_weight) {
                                        placeholder_color_weight = w;
                                        placeholder_color_raw = decl.value;
                                    }
                                }
                            }
                        }
                        if (matched_before_pseudo || matched_after_pseudo) {
                            let pd_i: usize = 0;
                            while (pd_i < rule.decl_count) : (pd_i += 1) {
                                Cascade.applyPseudoRuleDecl(*out_styles[nid], matched_before_pseudo, matched_after_pseudo, &rule.declarations[pd_i], effective_root_font_px);
                            }
                            let pi_i: usize = 0;
                            while (pi_i < rule.important_count) : (pi_i += 1) {
                                Cascade.applyPseudoRuleDecl(*out_styles[nid], matched_before_pseudo, matched_after_pseudo, &rule.important_declarations[pi_i], effective_root_font_px);
                            }
                        }
                        if (matched_before_marker_pseudo || matched_after_marker_pseudo) {
                            let bmd_i: usize = 0;
                            while (bmd_i < rule.decl_count) : (bmd_i += 1) {
                                const decl = &rule.declarations[bmd_i];
                                if (std.ascii.eqlIgnoreCase(decl.name, "content")) {
                                    if (matched_before_marker_pseudo) {
                                        if (clen := parsePseudoContentValue(decl.value, out_styles[nid].before_marker_content_buf[0..])) {
                                            out_styles[nid].before_marker_content_len = clen;
                                            out_styles[nid].has_before_marker_content = true;
                                        }
                                    }
                                    if (matched_after_marker_pseudo) {
                                        if (clen := parsePseudoContentValue(decl.value, out_styles[nid].after_marker_content_buf[0..])) {
                                            out_styles[nid].after_marker_content_len = clen;
                                            out_styles[nid].has_after_marker_content = true;
                                        }
                                    }
                                }
                            }
                        }
                        if (matched_marker_pseudo) {
                            let md_i: usize = 0;
                            while (md_i < rule.decl_count) : (md_i += 1) {
                                const decl = &rule.declarations[md_i];
                                Cascade.applyMarkerDecl(*out_styles[nid], decl, effective_root_font_px);
                            }
                            let mi_i: usize = 0;
                            while (mi_i < rule.important_count) : (mi_i += 1) {
                                const decl = &rule.important_declarations[mi_i];
                                Cascade.applyMarkerDecl(*out_styles[nid], decl, effective_root_font_px);
                            }
                        }
                        if (matched_first_letter_pseudo) {
                            let fld_i: usize = 0;
                            while (fld_i < rule.decl_count) : (fld_i += 1) {
                                Cascade.applyFirstLetterDecl(*out_styles[nid], &rule.declarations[fld_i]);
                            }
                            let fli_i: usize = 0;
                            while (fli_i < rule.important_count) : (fli_i += 1) {
                                Cascade.applyFirstLetterDecl(*out_styles[nid], &rule.important_declarations[fli_i]);
                            }
                        }
                        if (matched_first_line_pseudo) {
                            let flnd_i: usize = 0;
                            while (flnd_i < rule.decl_count) : (flnd_i += 1) {
                                Cascade.applyFirstLineDecl(*out_styles[nid], &rule.declarations[flnd_i]);
                            }
                            let flni_i: usize = 0;
                            while (flni_i < rule.important_count) : (flni_i += 1) {
                                Cascade.applyFirstLineDecl(*out_styles[nid], &rule.important_declarations[flni_i]);
                            }
                        }
                        if (has_range_thumb_pseudo && !has_non_pseudo_sel) {
                            if (matched_range_thumb) {
                                let d_i: usize = 0;
                                while (d_i < rule.decl_count) : (d_i += 1) {
                                    const decl = &rule.declarations[d_i];
                                    if (std.ascii.eqlIgnoreCase(decl.name, "background-color") || std.ascii.eqlIgnoreCase(decl.name, "background")) {
                                        if (c := Cascade.parseColorTokenFromShorthand(decl.value)) {
                                            const w = Cascade.packWeight(false, false, 0, source_order);
                                            source_order += 1;
                                            Cascade.setAccentColorSlot(*out_styles[nid], w, c);
                                        }
                                    }
                                }
                                let imp_i: usize = 0;
                                while (imp_i < rule.important_count) : (imp_i += 1) {
                                    const decl = &rule.important_declarations[imp_i];
                                    if (std.ascii.eqlIgnoreCase(decl.name, "background-color") || std.ascii.eqlIgnoreCase(decl.name, "background")) {
                                        if (c := Cascade.parseColorTokenFromShorthand(decl.value)) {
                                            const w = Cascade.packWeight(false, false, 0, source_order);
                                            source_order += 1;
                                            Cascade.setAccentColorSlot(*out_styles[nid], w, c);
                                        }
                                    }
                                }
                            }
                            continue;
                        }
                    }

                    if (!normal_cond_ok) continue;
                    if (!has_non_pseudo_sel && rule.selectors.count > 0) continue;

                    if (best_spec := Matcher.matchBestSpecificity(doc, node_id_u32, &rule.selectors)) {
                        matched_any = true;
                        let di: usize = 0;
                        while (di < rule.decl_count) : (di += 1) {
                            const w = Cascade.packWeight(false, false, best_spec, source_order);
                            source_order += 1;
                            Cascade.applyContainerDecl(*out_styles[nid], node, &rule.declarations[di], w, root_font_px);
                        }
                        let ii: usize = 0;
                        while (ii < rule.important_count) : (ii += 1) {
                            const w = Cascade.packWeight(true, false, best_spec, source_order);
                            source_order += 1;
                            Cascade.applyContainerDecl(*out_styles[nid], node, &rule.important_declarations[ii], w, root_font_px);
                        }
                    }
                }
            }

            if (placeholder_color_raw.len > 0) {
                const ph_v1 = out_styles[nid].resolveVarValue(placeholder_color_raw);
                if (ph_col := CssColor.parse(ph_v1)) {
                    Cascade.setPlaceholderColor(*out_styles[nid], ph_col);
                }
            }

            if (matched_any && node.inline_style.len > 0) {
                const clean_inline_m = sanitizeInlineStyle(node.inline_style);
                let it = std.mem.splitScalar(u8, clean_inline_m, ';');
                while (raw_decl := it.next()) {
                    if (prop := StyleSheet.parsePropertyNormalized(raw_decl)) {
                        const w = Cascade.packWeight(prop.important, true, 0, source_order);
                        source_order += 1;
                        out_styles[nid].applyProperty(&prop, w, root_font_px);
                    }
                }
            }
            if (out_styles[nid].has_own_tab_size_lpa) {
                out_styles[nid].finalizeTabSize(root_font_px);
            }
            out_styles[nid].finalizeBorders();
        }
        Cascade.resolveCountersAndPseudo(doc, out_styles);
    }
}

struct CascadeGapCalc {
    has_calc: bool = false;
    px: f32 = 0.0;
    pct: f32 = 0.0;
}

fn cascadeParseGapCalc(raw: []const u8, font_px: f32, root_font_px: f32): CascadeGapCalc {
    let out = CascadeGapCalc{};
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len < 6) return out;
    if (!std.ascii.eqlIgnoreCase(s[0..5], "calc(") || s[s.len - 1] != ')') return out;
    const inner = std.mem.trim(u8, s[5 .. s.len - 1], " \t\r\n");
    if (inner.len == 0) return out;
    let px_sum: f32 = 0.0;
    let pct_sum: f32 = 0.0;
    let sign: f32 = 1.0;
    let i: usize = 0;
    let any_term = false;
    while (i < inner.len) {
        while (i < inner.len && (inner[i] == ' ' || inner[i] == '\t' || inner[i] == '\r' || inner[i] == '\n')) : (i += 1) {}
        if (i >= inner.len) break;
        if (inner[i] == '+') {
            sign = 1.0;
            i += 1;
            continue;
        }
        if (inner[i] == '-') {
            if (i + 1 < inner.len && (inner[i + 1] == ' ' || inner[i + 1] == '\t')) {
                sign = -1.0;
                i += 1;
                continue;
            }
        }
        const start = i;
        while (i < inner.len && inner[i] != ' ' && inner[i] != '\t' && inner[i] != '\r' && inner[i] != '\n') : (i += 1) {}
        const tok = inner[start..i];
        if (tok.len == 0) continue;
        if (tok.len == 1 && tok[0] == '+') {
            sign = 1.0;
            continue;
        }
        if (tok.len == 1 && tok[0] == '-') {
            sign = -1.0;
            continue;
        }
        if (l := CssLength.parse(tok)) {
            any_term = true;
            if (l.unit == CssUnit.Percent) {
                const pct_v: f32 = @floatCast(l.value);
                pct_sum += sign * (pct_v / 100.0);
            } else if (l.unit == CssUnit.Em) {
                const em_v: f32 = @floatCast(l.value);
                px_sum += sign * em_v * font_px;
            } else {
                const px_v: f32 = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, g_cascade_viewport_w), @as(f64, g_cascade_viewport_h)));
                px_sum += sign * px_v;
            }
            sign = 1.0;
        } else if (vp := parseViewportLength(tok)) {
            any_term = true;
            const vp_px: f32 = @floatCast(resolveViewportUnitPx(vp.value, vp.kind, g_cascade_viewport_w, g_cascade_viewport_h, false));
            px_sum += sign * vp_px;
            sign = 1.0;
        } else {
            return CascadeGapCalc{};
        }
    }
    if (!any_term) return out;
    out.has_calc = true;
    out.px = px_sum;
    out.pct = pct_sum;
    return out;
}
