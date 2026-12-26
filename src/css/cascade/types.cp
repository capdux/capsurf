// src/css/cascade/types.cp
// Core CSS Cascade types, enums, PROP_* slot indices, TLS viewport/pool state, and pure helpers.

import { Direction, BidiClass, decodeUtf8Next, bidiClassOf } from "../bidi.cp";
import { CssColor } from "cap:css";

pub fn cascadeFirstStrongInText(text: []const u8): Direction {
    let i: usize = 0;
    while (i < text.len) {
        const cp = decodeUtf8Next(text, &i);
        const cls = bidiClassOf(cp);
        if (cls == BidiClass.L) return Direction.Ltr;
        if (cls == BidiClass.R || cls == BidiClass.AL) return Direction.Rtl;
    }
    return Direction.Ltr;
}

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

pub fn isCssWideKeyword(s: []const u8): bool {
    return std.ascii.eqlIgnoreCase(s, "inherit") ||
        std.ascii.eqlIgnoreCase(s, "initial") ||
        std.ascii.eqlIgnoreCase(s, "unset") ||
        std.ascii.eqlIgnoreCase(s, "revert") ||
        std.ascii.eqlIgnoreCase(s, "revert-layer") ||
        std.ascii.eqlIgnoreCase(s, "revert-rule");
}

pub fn isCssRevertKeyword(s: []const u8): bool {
    return std.ascii.eqlIgnoreCase(s, "revert") ||
        std.ascii.eqlIgnoreCase(s, "revert-layer") ||
        std.ascii.eqlIgnoreCase(s, "revert-rule");
}

pub fn isSubgridTrackListStart(trimmed: []const u8): bool {
    if (trimmed.len < 7) return false;
    if (!std.ascii.startsWithIgnoreCase(trimmed, "subgrid")) return false;
    if (trimmed.len == 7) return true;
    const c = trimmed[7];
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\x0c' || c == '[';
}

pub fn isValidSubgridTrackList(trimmed: []const u8): bool {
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

pub fn hasCssMathOrEnvFunc(s: []const u8): bool {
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

pub fn normalizeSpaceLower(raw: []const u8, out_buf: []u8): []const u8 {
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

pub fn isValidJustifyItemsOrSelfTokenSet(norm: []const u8, is_self: bool): bool {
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

pub fn canonicalizeAlignValue(raw: []const u8, is_justify_items: bool, out_buf: []u8): []const u8 {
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

pub fn copyAlignBuf(dst: []u8, dst_len: *u8, src: []const u8) {
    const n = @min(src.len, dst.len);
    if (n > 0) @memcpy(dst[0..n], src[0..n]);
    dst_len.* = @as(u8, @intCast(n));
}

pub fn cssFonts4Weight(inh: f32, is_bolder: bool): f32 {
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

pub fn isValidObliqueAngleToken(tok: []const u8): bool {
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

pub fn parseFontSizeKeywordPx(s: []const u8, parent_fs: f32): f32? {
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

pub fn parseTextTransform(raw: []const u8, out_case: *u8, out_fw: *bool, out_fsk: *bool): bool {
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

pub fn appendRomanStr(out_buf: []u8, pos_in: usize, n_in: i32, upper: bool): usize {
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

pub fn appendAlphabeticStr(out_buf: []u8, pos_in: usize, n_in: i32, upper: bool): usize {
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

pub fn appendGreekStr(out_buf: []u8, pos_in: usize, n_in: i32): usize {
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

pub fn appendGeorgianStr(out_buf: []u8, pos_in: usize, n_in: i32): usize {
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

pub fn appendArmenianStr(out_buf: []u8, pos_in: usize, n_in: i32): usize {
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

pub fn appendMarkerAffix(out_buf: []u8, pos_in: usize, affix: []const u8): usize {
    let pos = pos_in;
    const take = @min(affix.len, if (out_buf.len > pos) out_buf.len - pos else 0);
    if (take > 0) {
        std.mem.copyForwards(u8, out_buf[pos .. pos + take], affix[0..take]);
        pos += take;
    }
    return pos;
}


pub fn evalMarkerContentExpr(expr: []const u8, li_val: i32, out_buf: []u8): []const u8 {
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

pub fn decodeCssStringInto(src: []const u8, out_buf: []u8): usize {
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

pub fn parseQuotesPair(raw: []const u8, open_buf: []u8, open_len: *usize, close_buf: []u8, close_len: *usize): bool {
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


pub struct CssCounterOp {
    name: [32]u8 = [0; 32];
    name_len: usize = 0;
    val: i32 = 0;
    reversed: bool = false;
    has_val: bool = false;
}

pub fn parseCounterOps(raw: []const u8, default_val: i32, allow_reversed: bool, out: *[4]CssCounterOp): usize {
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
@tls let g_cascade_root_lh_px: f32 = 22.0;
@tls let g_cascade_current_lh_px: f32 = 0.0;
@tls let g_resolved_cp_pool: [65536]u8 = [0; 65536];
@tls let g_resolved_cp_pos: usize = 0;


pub fn cascadeViewportW(): f32 {
    return g_cascade_viewport_w;
}

pub fn cascadeViewportH(): f32 {
    return g_cascade_viewport_h;
}

pub fn setCascadeViewportW(v: f32) {
    g_cascade_viewport_w = v;
}

pub fn setCascadeViewportH(v: f32) {
    g_cascade_viewport_h = v;
}

pub fn cascadeRootLhPx(): f32 {
    return g_cascade_root_lh_px;
}

pub fn setCascadeRootLhPx(v: f32) {
    g_cascade_root_lh_px = v;
}

pub fn cascadeCurrentLhPx(): f32 {
    return g_cascade_current_lh_px;
}

pub fn setCascadeCurrentLhPx(v: f32) {
    g_cascade_current_lh_px = v;
}

pub fn resetResolvedCpPool() {
    g_resolved_cp_pos = 0;
}

pub fn setGridLineRaw(buf: *[48]u8, len_out: *u8, raw: []const u8) {
    const trimmed = std.mem.trim(u8, raw, " \t\r\n");
    const n = @min(trimmed.len, 48);
    if (n > 0) {
        @memcpy(buf[0..n], trimmed[0..n]);
    }
    len_out.* = @intCast(n);
}

pub fn hasVarCallIgnoreCase(raw: []const u8): bool {
    let i: usize = 0;
    while (i + 4 <= raw.len) : (i += 1) {
        if (std.ascii.startsWithIgnoreCase(raw[i..], "var(")) return true;
    }
    return false;
}

pub fn cssIsIdentChar(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '-' || c == '_' || c >= 0x80;
}

pub fn internResolvedCustomProp(src: []const u8): []const u8 {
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

pub fn sanitizeInlineStyle(raw: []const u8): []const u8 {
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
    if (out_len == 0) return " ";
    const cp_n = @min(out_len, g_resolved_cp_pool.len);
    if (g_resolved_cp_pos + cp_n > g_resolved_cp_pool.len) {
        g_resolved_cp_pos = 0;
    }
    const cp_start = g_resolved_cp_pos;
    @memcpy(g_resolved_cp_pool[cp_start .. cp_start + cp_n], buf[0..cp_n]);
    g_resolved_cp_pos += cp_n;
    return g_resolved_cp_pool[cp_start .. cp_start + cp_n];
}

pub fn cssStripCollectorNewlineOnOpenString(css_text: []const u8): []const u8 {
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

pub fn cssEndsWithBadStringAtEof(css_text: []const u8): bool {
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

pub fn parseViewportLength(raw: []const u8): ViewportLengthResult? {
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

pub fn resolveViewportUnitPx(val: f64, kind: ViewportUnitKind, viewport_w: f32, viewport_h: f32, is_vertical: bool): f64 {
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
pub fn isPureCustomIdent(s: []const u8): bool {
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
pub const PROP_WILL_CHANGE: usize = 171;
pub const PROP_MIX_BLEND_MODE: usize = 172;
pub const PROP_COLOR_INTERPOLATION_FILTERS: usize = 173;
pub const PROP_FLOOD_COLOR: usize = 174;
pub const PROP_FLOOD_OPACITY: usize = 175;
pub const PROP_LIGHTING_COLOR: usize = 176;
pub const PROP_BORDER_IMAGE_SOURCE: usize = 177;
pub const PROP_BORDER_IMAGE_SLICE: usize = 178;
pub const PROP_BORDER_IMAGE_WIDTH: usize = 179;
pub const PROP_BORDER_IMAGE_OUTSET: usize = 180;
pub const PROP_BORDER_IMAGE_REPEAT: usize = 181;
pub const PROP_TRANSFORM_ORIGIN: usize = 182;
pub const PROP_TEXT_EMPHASIS_STYLE: usize = 183;
pub const PROP_TEXT_EMPHASIS_POSITION: usize = 184;
pub enum BoxDecorationBreak {
    Slice,
    Clone;

    static fn parse(raw: []const u8): BoxDecorationBreak? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (s.len == 0) return null;
        if (std.ascii.eqlIgnoreCase(s, "slice")) return BoxDecorationBreak.Slice;
        if (std.ascii.eqlIgnoreCase(s, "clone")) return BoxDecorationBreak.Clone;
        return null;
    }
}

pub enum ColumnFill {
    Balance,
    Auto;

    static fn parse(raw: []const u8): ColumnFill? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (s.len == 0) return null;
        if (std.ascii.eqlIgnoreCase(s, "balance")) return ColumnFill.Balance;
        if (std.ascii.eqlIgnoreCase(s, "auto")) return ColumnFill.Auto;
        return null;
    }
}

pub enum TextBoxTrim {
    None,
    TrimStart,
    TrimEnd,
    TrimBoth;

    static fn parse(raw: []const u8): TextBoxTrim? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (s.len == 0) return null;
        if (std.ascii.eqlIgnoreCase(s, "none")) return TextBoxTrim.None;
        if (std.ascii.eqlIgnoreCase(s, "trim-start")) return TextBoxTrim.TrimStart;
        if (std.ascii.eqlIgnoreCase(s, "trim-end")) return TextBoxTrim.TrimEnd;
        if (std.ascii.eqlIgnoreCase(s, "trim-both")) return TextBoxTrim.TrimBoth;
        return null;
    }

    fn trimsStart(): bool {
        return _ == TextBoxTrim.TrimStart || _ == TextBoxTrim.TrimBoth;
    }

    fn trimsEnd(): bool {
        return _ == TextBoxTrim.TrimEnd || _ == TextBoxTrim.TrimBoth;
    }
}

pub struct CssFontFeature {
    tag: [4]u8 = [0; 4],
    value: u32 = 1,
}

pub enum CssFontVariantCaps: u8 {
    Normal,
    SmallCaps,
    AllSmallCaps,
    PetiteCaps,
    AllPetiteCaps,
    Unicase,
    TitlingCaps;

    static fn parse(raw: []const u8): CssFontVariantCaps? {
        const s = std.mem.trim(u8, raw, " \t\r\n\x0c");
        if (std.ascii.eqlIgnoreCase(s, "normal")) return CssFontVariantCaps.Normal;
        if (std.ascii.eqlIgnoreCase(s, "small-caps")) return CssFontVariantCaps.SmallCaps;
        if (std.ascii.eqlIgnoreCase(s, "all-small-caps")) return CssFontVariantCaps.AllSmallCaps;
        if (std.ascii.eqlIgnoreCase(s, "petite-caps")) return CssFontVariantCaps.PetiteCaps;
        if (std.ascii.eqlIgnoreCase(s, "all-petite-caps")) return CssFontVariantCaps.AllPetiteCaps;
        if (std.ascii.eqlIgnoreCase(s, "unicase")) return CssFontVariantCaps.Unicase;
        if (std.ascii.eqlIgnoreCase(s, "titling-caps")) return CssFontVariantCaps.TitlingCaps;
        return null;
    }
}

pub struct ParsedFontFeatures {
    items: [16]CssFontFeature = [CssFontFeature{}; 16],
    count: u8 = 0,
}


pub const PROP_WORD_BREAK: usize = 185;
pub const PROP_BOX_DECORATION_BREAK: usize = 186;
pub const PROP_COLUMN_FILL: usize = 187;
pub const PROP_TEXT_BOX_TRIM: usize = 188;
pub const PROP_FONT_VARIANT_CAPS: usize = 189;
pub const PROP_FONT_FEATURE_SETTINGS: usize = 190;
pub const TOTAL_PROP_SLOTS: usize = 191;

pub struct ParsedBorderWidth {
    value: f32 = 3.0;
    unit: u8 = 0; // 0=px, 1=em, 2=ex, 3=ch
}

pub struct ParsedBorderShorthand {
    width: ParsedBorderWidth = ParsedBorderWidth { value: 3.0, unit: 0 };
    style: u8 = 0;
    has_color: bool = false;
    color: CssColor = CssColor.rgb(0, 0, 0);
    has_light_dark: bool = false;
    light_color: CssColor = CssColor.rgb(0, 0, 0);
    dark_color: CssColor = CssColor.rgb(0, 0, 0);
}


pub fn parseGradColor(tok: []const u8): CssColor? {
    const s = std.mem.trim(u8, tok, " \t\r\n");
    if (s.len == 0) return null;
    if (std.ascii.eqlIgnoreCase(s, "transparent")) {
        return CssColor.rgba(0, 0, 0, 0);
    }
    return CssColor.parse(s);
}

pub fn parseGradPxToken(tok: []const u8): f32? {
    const s = std.mem.trim(u8, tok, " \t\r\n");
    if (s.len == 0) return null;
    if (std.mem.eql(u8, s, "0")) return 0.0;
    if (std.ascii.endsWithIgnoreCase(s, "px") && s.len > 2) {
        return std.fmt.parseFloat(f32, s[0 .. s.len - 2]) catch null;
    }
    return std.fmt.parseFloat(f32, s) catch null;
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


pub enum CqEval {
    False,
    True,
    Unknown,
}

pub fn isValidPositionAreaKw(kw: []const u8): bool {
    const kws: [29][]const u8 = [
        "left", "center", "right", "span-left", "span-right",
        "x-start", "x-end", "span-x-start", "span-x-end",
        "top", "bottom", "span-top", "span-bottom",
        "y-start", "y-end", "span-y-start", "span-y-end",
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

pub fn tryTacticBit(kw: []const u8): u8 {
    if (std.ascii.eqlIgnoreCase(kw, "flip-block")) return 1;
    if (std.ascii.eqlIgnoreCase(kw, "flip-inline")) return 2;
    if (std.ascii.eqlIgnoreCase(kw, "flip-start")) return 4;
    if (std.ascii.eqlIgnoreCase(kw, "flip-x")) return 8;
    if (std.ascii.eqlIgnoreCase(kw, "flip-y")) return 16;
    return 0;
}

pub fn isValidDashedIdent(tok: []const u8): bool {
    if (tok.len <= 2 || tok[0] != '-' || tok[1] != '-') return false;
    let i: usize = 2;
    while (i < tok.len) : (i += 1) {
        const c = tok[i];
        const ok = (c >= 'a' && c <= 'z') ||
            (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') ||
            c == '-' ||
            c == '_' ||
            c >= 0x80;
        if (!ok) return false;
    }
    return true;
}

pub fn isValidAnchoredFallbackValue(raw: []const u8): bool {
    let it = std.mem.tokenizeAny(u8, raw, " \t\r\n");
    let toks: [8][]const u8 = [""; 8];
    let count: usize = 0;
    while (tok := it.next()) {
        if (count >= 8) return false;
        toks[count] = tok;
        count += 1;
    }
    if (count == 0) return false;
    if (count == 1) {
        const t1 = toks[0];
        return std.ascii.eqlIgnoreCase(t1, "none") ||
            tryTacticBit(t1) != 0 ||
            isValidDashedIdent(t1) ||
            isValidPositionAreaKw(t1);
    }

    // Check `[ <dashed-ident> || <try-tactic> ]`
    let dashed_cnt: usize = 0;
    let tactic_mask: u8 = 0;
    let all_try = true;
    let ti: usize = 0;
    while (ti < count) : (ti += 1) {
        const tok = toks[ti];
        const bit = tryTacticBit(tok);
        if (bit != 0) {
            if ((tactic_mask & bit) != 0) {
                all_try = false;
                break;
            }
            tactic_mask |= bit;
        } else if (isValidDashedIdent(tok)) {
            if (dashed_cnt >= 1) {
                all_try = false;
                break;
            }
            dashed_cnt += 1;
        } else {
            all_try = false;
            break;
        }
    }
    if (all_try) return true;

    if (count == 2) {
        const t1 = toks[0];
        const t2 = toks[1];
        if (std.ascii.eqlIgnoreCase(t1, "none") || std.ascii.eqlIgnoreCase(t2, "none")) return false;
        return isValidPositionAreaKw(t1) && isValidPositionAreaKw(t2);
    }
    return false;
}

pub enum ContainerType {
    Normal,
    Size,
    InlineSize,
    Anchored,

    static fn parse(raw: []const u8): ContainerType? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "normal")) return ContainerType.Normal;
        if (std.ascii.eqlIgnoreCase(s, "size")) return ContainerType.Size;
        if (std.ascii.eqlIgnoreCase(s, "inline-size")) return ContainerType.InlineSize;
        if (std.ascii.eqlIgnoreCase(s, "anchored")) return ContainerType.Anchored;
        return null;
    }

    fn asStr(): []const u8 {
        return switch (_) {
            .Normal => "normal",
            .Size => "size",
            .InlineSize => "inline-size",
            .Anchored => "anchored",
        };
    }
}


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

pub fn parseCssMaskCompositeSingle(tok: []const u8): CssMaskComposite? {
    const t = std.mem.trim(u8, tok, " \t\r\n");
    if (std.ascii.eqlIgnoreCase(t, "add")) return CssMaskComposite.Add;
    if (std.ascii.eqlIgnoreCase(t, "subtract")) return CssMaskComposite.Subtract;
    if (std.ascii.eqlIgnoreCase(t, "intersect")) return CssMaskComposite.Intersect;
    if (std.ascii.eqlIgnoreCase(t, "exclude")) return CssMaskComposite.Exclude;
    return null;
}

pub fn parseMaskClipSingle(tok: []const u8): MaskClip? {
    const t = std.mem.trim(u8, tok, " \t\r\n");
    if (std.ascii.eqlIgnoreCase(t, "border-box")) return MaskClip.BorderBox;
    if (std.ascii.eqlIgnoreCase(t, "padding-box")) return MaskClip.PaddingBox;
    if (std.ascii.eqlIgnoreCase(t, "content-box")) return MaskClip.ContentBox;
    return null;
}

pub fn splitTopLevelCssCommas(val: []const u8, out: *[4][]const u8): usize {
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

pub struct MaskPosOffset {
    is_percent: bool = false;
    value: f32 = 0.0;
}

pub struct MaskPosPair {
    x: MaskPosAxis = MaskPosAxis{};
    y: MaskPosAxis = MaskPosAxis{};
}


pub enum FilterOpKind: u8 {
    None = 0,
    Blur = 1,
    Brightness = 2,
    Contrast = 3,
    Grayscale = 4,
    HueRotate = 5,
    Invert = 6,
    Opacity = 7,
    Saturate = 8,
    Sepia = 9,
    DropShadow = 10,
}

pub struct FilterOp {
    kind: FilterOpKind = FilterOpKind.None;
    amount: f32 = 0.0;
    offset_x: f32 = 0.0;
    offset_y: f32 = 0.0;
    blur_radius: f32 = 0.0;
    color: CssColor = CssColor.rgb(0, 0, 0);
    has_color: bool = false;
}

pub struct FilterChain {
    ops: [12]FilterOp = [FilterOp{}; 12];
    count: u8 = 0;
    url_id: []const u8 = "";
}

pub struct ParsedCssFilterImage {
    image_str: []const u8 = "";
    chain: FilterChain = FilterChain{};
}


pub fn nextCssValueToken(s: []const u8, pos: *usize): ([]const u8)? {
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

pub fn canonicalizeCssPropertyName(name: []const u8): []const u8 {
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


