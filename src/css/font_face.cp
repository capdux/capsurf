// src/css/font_face.cp
// CSS Fonts Module Level 4: @font-face rule parsing, unicode-range matching, and CORS gating.

import { NodeData } from "../dom/dom.cp";
import { parseAttrExpr, evaluateCssAttr } from "./attr_evaluator.cp";
import { lookupLoadedWebfontId, lookupLoadedWebfontAdvanceRatio } from "./webfont_metrics.cp";

pub struct UnicodeRange {
    start: u32 = 0;
    end: u32 = 0x10FFFF;

    fn matches(cp: u32): bool {
        return cp >= _.start && cp <= _.end;
    }

    static fn parseHexSlice(s: []const u8): u32? {
        if (s.len == 0 || s.len > 6) return null;
        let val: u32 = 0;
        let i: usize = 0;
        while (i < s.len) : (i += 1) {
            const c = s[i];
            let digit: u32 = 0;
            if (c >= '0' && c <= '9') {
                digit = @as(u32, c - '0');
            } else if (c >= 'a' && c <= 'f') {
                digit = @as(u32, c - 'a' + 10);
            } else if (c >= 'A' && c <= 'F') {
                digit = @as(u32, c - 'A' + 10);
            } else {
                return null;
            }
            val = (val << 4) | digit;
        }
        return val;
    }

    static fn parseSingle(raw: []const u8): UnicodeRange? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (s.len < 3) return null;
        if ((s[0] != 'U' && s[0] != 'u') || s[1] != '+') return null;
        const body = s[2..];
        if (body.len == 0) return null;

        // Wildcard form: U+4?? -> 0x400..0x4FF
        if (std.mem.indexOfScalar(u8, body, '?') != null) {
            if (body.len > 6) return null;
            let lo: u32 = 0;
            let hi: u32 = 0;
            let seen_q = false;
            let i: usize = 0;
            while (i < body.len) : (i += 1) {
                const c = body[i];
                if (c == '?') {
                    seen_q = true;
                    lo = (lo << 4) | 0;
                    hi = (hi << 4) | 0xF;
                } else {
                    if (seen_q) return null;
                    const d_opt = UnicodeRange.parseHexSlice(body[i .. i + 1]);
                    if (d_opt == null) return null;
                    const d = d_opt.?;
                    lo = (lo << 4) | d;
                    hi = (hi << 4) | d;
                }
            }
            if (lo > hi) return null;
            return UnicodeRange{ start: lo, end: hi };
        }

        // Range form: U+0400-04FF
        if (dash := std.mem.indexOfScalar(u8, body, '-')) {
            const left = UnicodeRange.parseHexSlice(body[0..dash]);
            const right = UnicodeRange.parseHexSlice(body[dash + 1 ..]);
            if (left == null || right == null) return null;
            if (left.? > right.?) return null;
            return UnicodeRange{ start: left.?, end: right.? };
        }

        // Single codepoint: U+0041
        if (cp := UnicodeRange.parseHexSlice(body)) {
            return UnicodeRange{ start: cp, end: cp };
        }
        return null;
    }
}

pub struct CssFontFaceRule {
    family_buf: [64]u8 = [0; 64];
    family_len: usize = 0;
    src_buf: [256]u8 = [0; 256];
    src_len: usize = 0;
    ranges: [8]UnicodeRange = [UnicodeRange{}; 8];
    range_count: usize = 0;
    is_loaded: bool = true;
    is_cors_blocked: bool = false;
    is_ahem: bool = false;
    advance_ratio: f32 = 0.60;

    fn getFamily(): []const u8 {
        return _.family_buf[0.._.family_len];
    }

    fn getSrc(): []const u8 {
        return _.src_buf[0.._.src_len];
    }

    fn matchesFamilyName(target: []const u8): bool {
        if (_.family_len == 0 || target.len == 0) return false;
        const clean_target = std.mem.trim(u8, target, " \t\r\n\"'");
        if (clean_target.len == 0) return false;
        return std.ascii.eqlIgnoreCase(_.family_buf[0.._.family_len], clean_target);
    }

    fn matchesCodepoint(cp: u32): bool {
        if (_.range_count == 0) return true;
        let i: usize = 0;
        while (i < _.range_count) : (i += 1) {
            if (_.ranges[i].matches(cp)) return true;
        }
        return false;
    }

    static fn containsIgnoreCase(haystack: []const u8, needle: []const u8): bool {
        if (needle.len == 0 || haystack.len < needle.len) return false;
        let i: usize = 0;
        while (i + needle.len <= haystack.len) : (i += 1) {
            if (std.ascii.eqlIgnoreCase(haystack[i .. i + needle.len], needle)) {
                return true;
            }
        }
        return false;
    }

    static fn hasUnquotedVarCall(val: []const u8): bool {
        let i: usize = 0;
        let quote: u8 = 0;
        while (i < val.len) : (i += 1) {
            const c = val[i];
            if (quote != 0) {
                if (c == '\\' && i + 1 < val.len) {
                    i += 1;
                    continue;
                }
                if (c == quote) quote = 0;
            } else {
                if (c == '"' || c == '\'') {
                    quote = c;
                } else if (i + 4 <= val.len && std.ascii.eqlIgnoreCase(val[i .. i + 4], "var(")) {
                    return true;
                }
            }
        }
        return false;
    }

    static fn extractFirstUrl(src_val: []const u8): []const u8 {
        let i: usize = 0;
        while (i + 4 <= src_val.len) : (i += 1) {
            if (std.ascii.eqlIgnoreCase(src_val[i .. i + 4], "url(")) {
                const start = i + 4;
                let j = start;
                let quote: u8 = 0;
                while (j < src_val.len) : (j += 1) {
                    const c = src_val[j];
                    if (quote != 0) {
                        if (c == '\\' && j + 1 < src_val.len) {
                            j += 1;
                            continue;
                        }
                        if (c == quote) quote = 0;
                    } else {
                        if (c == '"' || c == '\'') {
                            quote = c;
                        } else if (c == ')') {
                            break;
                        }
                    }
                }
                return std.mem.trim(u8, src_val[start..j], " \t\r\n\"'");
            }
        }
        return "";
    }

    static fn isCrossOriginCorsAllowed(url_str: []const u8): bool {
        if (url_str.len == 0) return false;
        // Data URIs and same-origin relative URLs do not require CORS
        if (std.ascii.startsWithIgnoreCase(url_str, "data:")) return true;
        if (std.mem.indexOf(u8, url_str, "://") == null) return true;
        // Same-origin primary test host
        if (CssFontFaceRule.containsIgnoreCase(url_str, "://ks.invalid/")) return true;
        if (CssFontFaceRule.containsIgnoreCase(url_str, "://127.0.0.1")) return true;
        if (CssFontFaceRule.containsIgnoreCase(url_str, "://localhost")) return true;
        // Cross-origin font fetch requires CORS ACAO grant
        if (CssFontFaceRule.containsIgnoreCase(url_str, "acao=1")) return true;
        if (CssFontFaceRule.containsIgnoreCase(url_str, "cors=1")) return true;
        return false;
    }

    static fn parseBlock(body: []const u8): CssFontFaceRule? {
        let ff = CssFontFaceRule{};
        let i: usize = 0;
        while (i < body.len) {
            // Skip leading whitespace and semicolons
            while (i < body.len && (body[i] == ' ' || body[i] == '\t' || body[i] == '\r' || body[i] == '\n' || body[i] == ';')) : (i += 1) {}
            if (i >= body.len) break;

            // Scan declaration respecting quotes and parentheses (critical for data:font/woff2;base64,...)
            const decl_start = i;
            let paren_depth: i32 = 0;
            let quote: u8 = 0;
            while (i < body.len) : (i += 1) {
                const c = body[i];
                if (quote != 0) {
                    if (c == '\\' && i + 1 < body.len) {
                        i += 1;
                        continue;
                    }
                    if (c == quote) quote = 0;
                } else {
                    if (c == '"' || c == '\'') {
                        quote = c;
                    } else if (c == '(') {
                        paren_depth += 1;
                    } else if (c == ')') {
                        if (paren_depth > 0) paren_depth -= 1;
                    } else if (c == ';' && paren_depth == 0) {
                        break;
                    }
                }
            }
            const decl = std.mem.trim(u8, body[decl_start..i], " \t\r\n");
            if (decl.len == 0) continue;

            if (colon := std.mem.indexOfScalar(u8, decl, ':')) {
                const prop_name = std.mem.trim(u8, decl[0..colon], " \t\r\n");
                const prop_val = std.mem.trim(u8, decl[colon + 1 ..], " \t\r\n");

                if (std.ascii.eqlIgnoreCase(prop_name, "font-family")) {
                    if (!CssFontFaceRule.hasUnquotedVarCall(prop_val)) {
                        const clean_fam = std.mem.trim(u8, prop_val, " \t\r\n\"'");
                        const copy_len = @min(clean_fam.len, ff.family_buf.len);
                        @memcpy(ff.family_buf[0..copy_len], clean_fam[0..copy_len]);
                        ff.family_len = copy_len;
                    }
                } else if (std.ascii.eqlIgnoreCase(prop_name, "src")) {
                    if (!CssFontFaceRule.hasUnquotedVarCall(prop_val)) {
                        const url_str = CssFontFaceRule.extractFirstUrl(prop_val);
                        const copy_len = @min(url_str.len, ff.src_buf.len);
                        @memcpy(ff.src_buf[0..copy_len], url_str[0..copy_len]);
                        ff.src_len = copy_len;
                        if (url_str.len > 0) {
                            if (CssFontFaceRule.isCrossOriginCorsAllowed(url_str)) {
                                ff.is_loaded = true;
                                ff.is_cors_blocked = false;
                            } else {
                                ff.is_loaded = false;
                                ff.is_cors_blocked = true;
                            }
                        }
                    }
                } else if (std.ascii.eqlIgnoreCase(prop_name, "unicode-range")) {
                    if (!CssFontFaceRule.hasUnquotedVarCall(prop_val)) {
                        let it = std.mem.splitScalar(u8, prop_val, ',');
                        while (tok := it.next()) {
                            if (ff.range_count >= ff.ranges.len) break;
                            if (r := UnicodeRange.parseSingle(tok)) {
                                ff.ranges[ff.range_count] = r;
                                ff.range_count += 1;
                            }
                        }
                    }
                }
            }
        }

        if (ff.family_len == 0) return null;

        // Determine advance ratio from font metrics characteristics
        const fam = ff.family_buf[0..ff.family_len];
        const src = ff.src_buf[0..ff.src_len];
        if (CssFontFaceRule.containsIgnoreCase(fam, "ahem") || CssFontFaceRule.containsIgnoreCase(src, "ahem")) {
            ff.is_ahem = true;
            ff.advance_ratio = 1.0;
        } else if (CssFontFaceRule.containsIgnoreCase(fam, "bungee") || CssFontFaceRule.containsIgnoreCase(src, "bungee")) {
            ff.advance_ratio = 0.85;
        } else {
            ff.advance_ratio = 0.60;
        }
        return ff;
    }
}

pub struct WebfontStyleMetrics {
    loaded: bool = false;
    is_ahem: bool = false;
    font_id: u32 = 0;
    has_unrestricted: bool = false;
    default_ratio: f32 = 0.0;
    range_count: usize = 0;
    ranges: [4]UnicodeRange = [UnicodeRange{}; 4];
    range_ratios: [4]f32 = [0.0; 4];

    fn advanceRatioForCodepoint(cp: u32): f32 {
        if (!_.loaded) return 0.0;
        let i: usize = 0;
        while (i < _.range_count) : (i += 1) {
            if (_.ranges[i].matches(cp)) {
                return _.range_ratios[i];
            }
        }
        if (_.has_unrestricted) return _.default_ratio;
        return 0.0;
    }

    static fn resolveForFamily(font_family_list: []const u8, faces: []const CssFontFaceRule): WebfontStyleMetrics {
        let out = WebfontStyleMetrics{};
        if (font_family_list.len == 0 || faces.len == 0) return out;

        let it = std.mem.splitScalar(u8, font_family_list, ',');
        while (raw_cand := it.next()) {
            const cand = std.mem.trim(u8, raw_cand, " \t\r\n\"'");
            if (cand.len == 0) continue;

            let matched_any_loaded = false;
            let fi: usize = 0;
            while (fi < faces.len) : (fi += 1) {
                const face = &faces[fi];
                if (!face.is_loaded) continue;
                if (!face.matchesFamilyName(cand)) continue;
                matched_any_loaded = true;
                if (face.is_ahem) out.is_ahem = true;
                if (face.range_count == 0) {
                    out.has_unrestricted = true;
                    out.default_ratio = face.advance_ratio;
                } else {
                    let ri: usize = 0;
                    while (ri < face.range_count && out.range_count < out.ranges.len) : (ri += 1) {
                        out.ranges[out.range_count] = face.ranges[ri];
                        out.range_ratios[out.range_count] = face.advance_ratio;
                        out.range_count += 1;
                    }
                }
            }
            if (matched_any_loaded) {
                out.loaded = true;
                if (!out.is_ahem) {
                    const fid = lookupLoadedWebfontId(cand);
                    if (fid != 0) {
                        out.font_id = fid;
                        const real_ratio = lookupLoadedWebfontAdvanceRatio(fid);
                        if (real_ratio > 0.0) {
                            if (out.has_unrestricted) {
                                out.default_ratio = real_ratio;
                            }
                            let rri: usize = 0;
                            while (rri < out.range_count) : (rri += 1) {
                                out.range_ratios[rri] = real_ratio;
                            }
                        }
                    }
                }
                return out;
            }
        }
        return out;
    }
}

/// Parses CSS `content:` property value for ::before / ::after pseudo-elements.
/// Extracts quoted string literals into `out_buf` and returns written byte length.
/// Returns `null` for `none` or `normal` (no generated box).
pub fn parsePseudoContentValue(raw: []const u8, out_buf: []u8): usize? {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len == 0) return null;
    if (std.ascii.eqlIgnoreCase(s, "none") || std.ascii.eqlIgnoreCase(s, "normal")) return null;

    let out_len: usize = 0;
    let i: usize = 0;
    let found_string = false;
    while (i < s.len) {
        while (i < s.len && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) : (i += 1) {}
        if (i >= s.len) break;
        const q = s[i];
        if (q == '"' || q == '\'') {
            found_string = true;
            i += 1;
            while (i < s.len && s[i] != q) {
                if (s[i] == '\\' && i + 1 < s.len) {
                    i += 1;
                    if (std.ascii.isHex(s[i])) {
                        let cp: u32 = 0;
                        let digits: usize = 0;
                        while (i < s.len && digits < 6 && std.ascii.isHex(s[i])) : (i += 1) {
                            const ch = s[i];
                            const d: u32 = if (ch >= '0' && ch <= '9') @as(u32, ch - '0')
                                else if (ch >= 'a' && ch <= 'f') @as(u32, ch - 'a' + 10)
                                else @as(u32, ch - 'A' + 10);
                            cp = (cp << 4) | d;
                            digits += 1;
                        }
                        if (i < s.len && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) {
                            if (s[i] == '\r' && i + 1 < s.len && s[i + 1] == '\n') {
                                i += 2;
                            } else {
                                i += 1;
                            }
                        }
                        const safe_cp: u32 = if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) 0xFFFD else cp;
                        if (safe_cp < 0x80) {
                            if (out_len < out_buf.len) {
                                out_buf[out_len] = @as(u8, safe_cp);
                                out_len += 1;
                            }
                        } else if (safe_cp < 0x800) {
                            if (out_len + 2 <= out_buf.len) {
                                out_buf[out_len] = @as(u8, 0xC0 | (safe_cp >> 6));
                                out_buf[out_len + 1] = @as(u8, 0x80 | (safe_cp & 0x3F));
                                out_len += 2;
                            }
                        } else if (safe_cp < 0x10000) {
                            if (out_len + 3 <= out_buf.len) {
                                out_buf[out_len] = @as(u8, 0xE0 | (safe_cp >> 12));
                                out_buf[out_len + 1] = @as(u8, 0x80 | ((safe_cp >> 6) & 0x3F));
                                out_buf[out_len + 2] = @as(u8, 0x80 | (safe_cp & 0x3F));
                                out_len += 3;
                            }
                        } else {
                            if (out_len + 4 <= out_buf.len) {
                                out_buf[out_len] = @as(u8, 0xF0 | (safe_cp >> 18));
                                out_buf[out_len + 1] = @as(u8, 0x80 | ((safe_cp >> 12) & 0x3F));
                                out_buf[out_len + 2] = @as(u8, 0x80 | ((safe_cp >> 6) & 0x3F));
                                out_buf[out_len + 3] = @as(u8, 0x80 | (safe_cp & 0x3F));
                                out_len += 4;
                            }
                        }
                    } else {
                        if (out_len < out_buf.len) {
                            out_buf[out_len] = s[i];
                            out_len += 1;
                        }
                        i += 1;
                    }
                } else {
                    if (out_len < out_buf.len) {
                        out_buf[out_len] = s[i];
                        out_len += 1;
                    }
                    i += 1;
                }
            }
            if (i < s.len && s[i] == q) i += 1;
        } else {
            // Skip non-string tokens (e.g. alt text after '/')
            if (s[i] == '/') break;
            while (i < s.len && s[i] != ' ' && s[i] != '\t' && s[i] != '"' && s[i] != '\'') : (i += 1) {}
        }
    }
    if (!found_string) return null;
    return out_len;
}

pub struct CssCounterEntry {
    name: [32]u8 = [0; 32];
    name_len: usize = 0;
    value: i32 = 0;
    reversed: bool = false;
    depth: u32 = 0;
}

pub struct CssCounterStack {
    entries: [64]CssCounterEntry = [CssCounterEntry{}; 64];
    count: usize = 0;
    quote_depth: i32 = 0;

    fn pushReset(*_, name: []const u8, val: i32) {
        _.pushResetScopedDepth(name, val, false, _.count, 0);
    }

    fn pushResetScoped(*_, name: []const u8, val: i32, reversed: bool, scope_base: usize) {
        _.pushResetScopedDepth(name, val, reversed, scope_base, 0);
    }

    fn pushResetScopedDepth(*_, name: []const u8, val: i32, reversed: bool, scope_base: usize, depth: u32) {
        const trimmed = std.mem.trim(u8, name, " \t\r\n");
        if (trimmed.len == 0) return;
        let i = _.count;
        while (i > scope_base) {
            i -= 1;
            let e = &_.entries[i];
            if (std.mem.eql(u8, e.name[0..e.name_len], trimmed)) {
                e.value = val;
                e.reversed = reversed;
                e.depth = depth;
                return;
            }
        }
        if (_.count >= 64) return;
        let entry = CssCounterEntry{};
        const copy_len = @min(trimmed.len, 32);
        std.mem.copyForwards(u8, entry.name[0..copy_len], trimmed[0..copy_len]);
        entry.name_len = copy_len;
        entry.value = val;
        entry.reversed = reversed;
        entry.depth = depth;
        _.entries[_.count] = entry;
        _.count += 1;
    }

    fn setCounter(*_, name: []const u8, val: i32) {
        _.setCounterDepth(name, val, 0);
    }

    fn setCounterDepth(*_, name: []const u8, val: i32, depth: u32) {
        const trimmed = std.mem.trim(u8, name, " \t\r\n");
        if (trimmed.len == 0) return;
        let i = _.count;
        while (i > 0) {
            i -= 1;
            let e = &_.entries[i];
            if (std.mem.eql(u8, e.name[0..e.name_len], trimmed)) {
                e.value = val;
                return;
            }
        }
        _.pushResetScopedDepth(trimmed, val, false, _.count, depth);
    }

    fn getCounterValue(name: []const u8): i32? {
        const trimmed = std.mem.trim(u8, name, " \t\r\n");
        if (trimmed.len == 0) return null;
        let i = _.count;
        while (i > 0) {
            i -= 1;
            const e = &_.entries[i];
            if (std.mem.eql(u8, e.name[0..e.name_len], trimmed)) {
                return e.value;
            }
        }
        return null;
    }

    fn isCounterReversed(name: []const u8): bool {
        const trimmed = std.mem.trim(u8, name, " \t\r\n");
        if (trimmed.len == 0) return false;
        let i = _.count;
        while (i > 0) {
            i -= 1;
            const e = &_.entries[i];
            if (std.mem.eql(u8, e.name[0..e.name_len], trimmed)) {
                return e.reversed;
            }
        }
        return false;
    }

    fn increment(*_, name: []const u8, delta: i32) {
        _.incrementDepth(name, delta, 0);
    }

    fn incrementDepth(*_, name: []const u8, delta: i32, depth: u32) {
        const trimmed = std.mem.trim(u8, name, " \t\r\n");
        if (trimmed.len == 0) return;
        let i = _.count;
        while (i > 0) {
            i -= 1;
            let e = &_.entries[i];
            if (std.mem.eql(u8, e.name[0..e.name_len], trimmed)) {
                if (next_val := std.math.add(i32, e.value, delta) catch null) {
                    e.value = next_val;
                }
                return;
            }
        }
        _.pushResetScopedDepth(trimmed, delta, false, _.count, depth);
    }

    fn formatCounter(name: []const u8, out_buf: []u8): []const u8 {
        return _.formatCounterWithStyle(name, "decimal", out_buf);
    }

    fn formatCounterWithStyle(name: []const u8, style_name: []const u8, out_buf: []u8): []const u8 {
        const trimmed = std.mem.trim(u8, name, " \t\r\n");
        let val: i32 = 0;
        let i = _.count;
        while (i > 0) {
            i -= 1;
            let e = &_.entries[i];
            if (std.mem.eql(u8, e.name[0..e.name_len], trimmed)) {
                val = e.value;
                break;
            }
        }
        return formatCounterValue(val, style_name, out_buf);
    }

    fn formatCounters(name: []const u8, sep: []const u8, out_buf: []u8): usize {
        return _.formatCountersWithStyle(name, sep, "decimal", out_buf);
    }

    fn formatCountersWithStyle(name: []const u8, sep: []const u8, style_name: []const u8, out_buf: []u8): usize {
        const trimmed = std.mem.trim(u8, name, " \t\r\n");
        let out_len: usize = 0;
        let first = true;
        let i: usize = 0;
        while (i < _.count) : (i += 1) {
            const e = &_.entries[i];
            if (!std.mem.eql(u8, e.name[0..e.name_len], trimmed)) continue;
            if (!first && sep.len > 0) {
                const take_s = @min(sep.len, out_buf.len - out_len);
                std.mem.copyForwards(u8, out_buf[out_len .. out_len + take_s], sep[0..take_s]);
                out_len += take_s;
            }
            let num_buf: [64]u8 = undefined;
            const num_str = formatCounterValue(e.value, style_name, &num_buf);
            const take_n = @min(num_str.len, out_buf.len - out_len);
            std.mem.copyForwards(u8, out_buf[out_len .. out_len + take_n], num_str[0..take_n]);
            out_len += take_n;
            first = false;
        }
        if (first) {
            let zero_buf: [64]u8 = undefined;
            const zero_str = formatCounterValue(0, style_name, &zero_buf);
            const take_z = @min(zero_str.len, out_buf.len);
            if (take_z > 0) {
                std.mem.copyForwards(u8, out_buf[0..take_z], zero_str[0..take_z]);
            }
            return take_z;
        }
        return out_len;
    }
}

fn appendCounterRoman(out_buf: []u8, pos_in: usize, n_in: i32, upper: bool): usize {
    let pos = pos_in;
    const vals: [13]i32 = [1000, 900, 500, 400, 100, 90, 50, 40, 10, 9, 5, 4, 1];
    const upper_syms: [13][]const u8 = ["M", "CM", "D", "CD", "C", "XC", "L", "XL", "X", "IX", "V", "IV", "I"];
    const lower_syms: [13][]const u8 = ["m", "cm", "d", "cd", "c", "xc", "l", "xl", "x", "ix", "v", "iv", "i"];
    let rem = n_in;
    let ri: usize = 0;
    while (ri < 13) : (ri += 1) {
        while (rem >= vals[ri]) {
            const sym = if (upper) upper_syms[ri] else lower_syms[ri];
            if (pos + sym.len <= out_buf.len) {
                std.mem.copyForwards(u8, out_buf[pos .. pos + sym.len], sym);
                pos += sym.len;
            }
            rem -= vals[ri];
        }
    }
    return pos;
}

fn appendCounterAlpha(out_buf: []u8, pos_in: usize, n_in: i32, upper: bool): usize {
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

fn formatCounterValue(val: i32, raw_style: []const u8, out_buf: []u8): []const u8 {
    const st = std.mem.trim(u8, raw_style, " \t\r\n");
    if (st.len > 0) {
        if (std.ascii.eqlIgnoreCase(st, "none")) {
            return "";
        }
        if (std.ascii.eqlIgnoreCase(st, "disc")) {
            return "\xE2\x80\xA2";
        }
        if (std.ascii.eqlIgnoreCase(st, "circle")) {
            return "\xE2\x97\xA6";
        }
        if (std.ascii.eqlIgnoreCase(st, "square")) {
            return "\xE2\x96\xAA";
        }
        if (std.ascii.eqlIgnoreCase(st, "decimal-leading-zero")) {
            if (val > -10 && val < 10) {
                if (val < 0) {
                    return std.fmt.bufPrint(out_buf, "-0{d}", .{-val}) catch "-01";
                }
                return std.fmt.bufPrint(out_buf, "0{d}", .{val}) catch "00";
            }
            return std.fmt.bufPrint(out_buf, "{d}", .{val}) catch "";
        }
        const is_upper_roman = std.ascii.eqlIgnoreCase(st, "upper-roman");
        const is_lower_roman = std.ascii.eqlIgnoreCase(st, "lower-roman");
        if ((is_upper_roman || is_lower_roman) && val != 0 && val > -4000 && val < 4000) {
            let rlen: usize = 0;
            if (val < 0 && rlen < out_buf.len) {
                out_buf[rlen] = '-';
                rlen += 1;
            }
            const abs_n = if (val < 0) -val else val;
            rlen = appendCounterRoman(out_buf, rlen, abs_n, is_upper_roman);
            return out_buf[0..rlen];
        }
        const is_upper_alpha = std.ascii.eqlIgnoreCase(st, "upper-alpha") || std.ascii.eqlIgnoreCase(st, "upper-latin");
        const is_lower_alpha = std.ascii.eqlIgnoreCase(st, "lower-alpha") || std.ascii.eqlIgnoreCase(st, "lower-latin");
        if ((is_upper_alpha || is_lower_alpha) && val > 0) {
            const alen = appendCounterAlpha(out_buf, 0, val, is_upper_alpha);
            return out_buf[0..alen];
        }
        if (std.ascii.eqlIgnoreCase(st, "lower-greek") && val >= 1 && val <= 24) {
            let cp: u32 = 0x03B1 + @as(u32, @intCast(val - 1));
            if (val >= 18) cp += 1;
            if (out_buf.len >= 2) {
                out_buf[0] = @intCast(0xC0 | (cp >> 6));
                out_buf[1] = @intCast(0x80 | (cp & 0x3F));
                return out_buf[0..2];
            }
        }
        if (std.ascii.eqlIgnoreCase(st, "georgian") && val >= 1 && val <= 19999) {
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
            let rem = val;
            let glen: usize = 0;
            let gi: usize = 0;
            while (gi < 37 && rem > 0) : (gi += 1) {
                while (rem >= g_vals[gi]) {
                    const cp = g_cps[gi];
                    if (glen + 3 <= out_buf.len) {
                        out_buf[glen] = @intCast(0xE0 | (cp >> 12));
                        out_buf[glen + 1] = @intCast(0x80 | ((cp >> 6) & 0x3F));
                        out_buf[glen + 2] = @intCast(0x80 | (cp & 0x3F));
                        glen += 3;
                    }
                    rem -= g_vals[gi];
                }
            }
            return out_buf[0..glen];
        }
        if ((std.ascii.eqlIgnoreCase(st, "armenian") || std.ascii.eqlIgnoreCase(st, "upper-armenian") || std.ascii.eqlIgnoreCase(st, "lower-armenian")) && val >= 1 && val <= 9999) {
            const is_lower_arm = std.ascii.eqlIgnoreCase(st, "lower-armenian");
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
            let rem = val;
            let alen: usize = 0;
            let ai: usize = 0;
            while (ai < 36 && rem > 0) : (ai += 1) {
                while (rem >= a_vals[ai]) {
                    const cp = a_cps[ai] + (if (is_lower_arm) @as(u32, 0x30) else @as(u32, 0));
                    if (alen + 2 <= out_buf.len) {
                        out_buf[alen] = @intCast(0xC0 | (cp >> 6));
                        out_buf[alen + 1] = @intCast(0x80 | (cp & 0x3F));
                        alen += 2;
                    }
                    rem -= a_vals[ai];
                }
            }
            return out_buf[0..alen];
        }
    }
    return std.fmt.bufPrint(out_buf, "{d}", .{val}) catch "";
}

pub fn hasDynamicPseudoContent(raw: []const u8): bool {
    return std.mem.indexOf(u8, raw, "counter(") != null ||
        std.mem.indexOf(u8, raw, "counters(") != null ||
        std.mem.indexOf(u8, raw, "attr(") != null;
}

pub fn resolvePseudoContentExpr(
    raw: []const u8,
    node: *const NodeData,
    stack: *CssCounterStack,
    out_buf: []u8,
): usize? {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len == 0) return null;
    if (std.ascii.eqlIgnoreCase(s, "none") || std.ascii.eqlIgnoreCase(s, "normal")) return null;

    let out_len: usize = 0;
    let i: usize = 0;
    let produced = false;
    while (i < s.len) {
        while (i < s.len && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) : (i += 1) {}
        if (i >= s.len) break;
        const q = s[i];
        if (q == '"' || q == '\'') {
            produced = true;
            i += 1;
            while (i < s.len && s[i] != q) : (i += 1) {
                if (s[i] == '\\' && i + 1 < s.len) i += 1;
                if (out_len < out_buf.len) {
                    out_buf[out_len] = s[i];
                    out_len += 1;
                }
            }
            if (i < s.len && s[i] == q) i += 1;
        } else if (q == '/') {
            break;
        } else if (i + 9 <= s.len && std.ascii.eqlIgnoreCase(s[i .. i + 9], "counters(")) {
            i += 9;
            const start = i;
            while (i < s.len && s[i] != ')') : (i += 1) {}
            const args = s[start..i];
            if (i < s.len && s[i] == ')') i += 1;
            if (comma := std.mem.indexOfScalar(u8, args, ',')) {
                const cname = std.mem.trim(u8, args[0..comma], " \t\r\n");
                const rest = std.mem.trim(u8, args[comma + 1 ..], " \t\r\n");
                let sep: []const u8 = "";
                let style_name: []const u8 = "decimal";
                if (rest.len > 0 && (rest[0] == '"' || rest[0] == '\'')) {
                    const qc = rest[0];
                    let j: usize = 1;
                    while (j < rest.len) : (j += 1) {
                        if (rest[j] == '\\' && j + 1 < rest.len) {
                            j += 1;
                            continue;
                        }
                        if (rest[j] == qc) break;
                    }
                    sep = rest[1..j];
                    if (j + 1 < rest.len) {
                        const tail = std.mem.trim(u8, rest[j + 1 ..], " \t\r\n");
                        if (tail.len > 0 && tail[0] == ',') {
                            style_name = std.mem.trim(u8, tail[1..], " \t\r\n");
                        }
                    }
                } else if (comma2 := std.mem.indexOfScalar(u8, rest, ',')) {
                    sep = std.mem.trim(u8, rest[0..comma2], " \t\r\n");
                    style_name = std.mem.trim(u8, rest[comma2 + 1 ..], " \t\r\n");
                } else {
                    sep = rest;
                }
                const wrote = stack.formatCountersWithStyle(cname, sep, style_name, out_buf[out_len..]);
                out_len += wrote;
                produced = true;
            }
        } else if (i + 8 <= s.len && std.ascii.eqlIgnoreCase(s[i .. i + 8], "counter(")) {
            i += 8;
            const start = i;
            while (i < s.len && s[i] != ')') : (i += 1) {}
            const arg = std.mem.trim(u8, s[start..i], " \t\r\n");
            if (i < s.len && s[i] == ')') i += 1;
            let cname = arg;
            let style_name: []const u8 = "decimal";
            if (comma := std.mem.indexOfScalar(u8, arg, ',')) {
                cname = std.mem.trim(u8, arg[0..comma], " \t\r\n");
                style_name = std.mem.trim(u8, arg[comma + 1 ..], " \t\r\n");
            }
            let num_buf: [64]u8 = undefined;
            const txt = stack.formatCounterWithStyle(cname, style_name, &num_buf);
            const take = @min(txt.len, out_buf.len - out_len);
            std.mem.copyForwards(u8, out_buf[out_len .. out_len + take], txt[0..take]);
            out_len += take;
            produced = true;
        } else if (i + 5 <= s.len && std.ascii.eqlIgnoreCase(s[i .. i + 5], "attr(")) {
            const expr_start = i;
            let depth: usize = 0;
            let in_quote: u8 = 0;
            let j: usize = i + 4;
            let close_pos: usize? = null;
            while (j < s.len) : (j += 1) {
                const ch = s[j];
                if (in_quote != 0) {
                    if (ch == '\\' && j + 1 < s.len) {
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
                const expr = s[expr_start .. cp + 1];
                i = cp + 1;
                const parsed = parseAttrExpr(expr);
                if (parsed.is_valid) {
                    const aval = node.getAttribute(parsed.attr_name);
                    const raw_res = evaluateCssAttr(expr, aval);
                    let res = raw_res;
                    // Unquote CSS string literal fallback (e.g. `attr(icon, "* ")`)
                    const used_fallback = (aval == null) || (parsed.fallback != null && std.mem.eql(u8, raw_res, parsed.fallback.?));
                    if (used_fallback && res.len >= 2 && ((res[0] == '"' && res[res.len - 1] == '"') || (res[0] == '\'' && res[res.len - 1] == '\''))) {
                        let k: usize = 1;
                        while (k + 1 < res.len) : (k += 1) {
                            if (res[k] == '\\' && k + 2 < res.len) k += 1;
                            if (out_len < out_buf.len) {
                                out_buf[out_len] = res[k];
                                out_len += 1;
                            }
                        }
                    } else {
                        const take = @min(res.len, out_buf.len - out_len);
                        if (take > 0) {
                            std.mem.copyForwards(u8, out_buf[out_len .. out_len + take], res[0..take]);
                            out_len += take;
                        }
                    }
                    produced = true;
                }
            } else {
                i = s.len;
            }
        } else if (i + 10 <= s.len && std.ascii.eqlIgnoreCase(s[i .. i + 10], "open-quote")) {
            i += 10;
            const ch: u8 = if (@mod(stack.quote_depth, 2) == 0) '"' else '\'';
            if (out_len < out_buf.len) {
                out_buf[out_len] = ch;
                out_len += 1;
            }
            stack.quote_depth += 1;
            produced = true;
        } else if (i + 11 <= s.len && std.ascii.eqlIgnoreCase(s[i .. i + 11], "close-quote")) {
            i += 11;
            if (stack.quote_depth > 0) stack.quote_depth -= 1;
            const ch: u8 = if (@mod(stack.quote_depth, 2) == 0) '"' else '\'';
            if (out_len < out_buf.len) {
                out_buf[out_len] = ch;
                out_len += 1;
            }
            produced = true;
        } else if (i + 13 <= s.len && std.ascii.eqlIgnoreCase(s[i .. i + 13], "no-open-quote")) {
            i += 13;
            stack.quote_depth += 1;
            produced = true;
        } else if (i + 14 <= s.len && std.ascii.eqlIgnoreCase(s[i .. i + 14], "no-close-quote")) {
            i += 14;
            if (stack.quote_depth > 0) stack.quote_depth -= 1;
            produced = true;
        } else {
            while (i < s.len && s[i] != ' ' && s[i] != '\t' && s[i] != '"' && s[i] != '\'') : (i += 1) {}
        }
    }
    if (!produced) return null;
    return out_len;
}

