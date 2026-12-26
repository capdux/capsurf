// src/js/impl/cssom_norm/grid_font.cp
// CSS Grid template/areas/line/shorthand parsers, contain-intrinsic-size, image-set(), and font shorthand.
// Integrates cap:css gridTemplate.cp (`parseGridTemplateAreas`, `parseGridTemplateTracks`,
// `serializeGridTemplateTracks`, `parseGridLinePlacement`) and ident.cp (`isCssWideKeyword`).

import { OwnedBytes, ManagedVec } from "cap:col";
import {
    isCssWideKeyword,
    parseGridTemplateAreas,
    parseGridTemplateTracks,
    serializeGridTemplateTracks,
    parseGridLinePlacement,
} from "cap:css";

import {
    EMPTY_STR_LIST,
    NormCtx,
    isCssWs,
    trimCss,
    toLowerAlloc,
    eqlIgnoreCase,
    startsWithIgnoreCase,
    endsWithIgnoreCase,
    containsIgnoreCase,
    indexOfChar,
    indexOfStr,
    isDigitAscii,
    isZeroToken,
    isCssWideKw5,
    hasWordPrefixCI,
    dupeStr,
    callIsValidCssValue,
    callIsValidColor,
    joinSlices,
    splitCssTokens,
    splitTopLevelComma,
    parseNumberPrefix,
    parseFullNumber,
    normZeroPx,
    addLeadingZeroEverywhere,
    decodeCssEscapes,
    escapeCssQuotedInner,
    serializeCssIdent,
    stripComments,
    isCalcMinMaxClampPrefix,
} from "./common.cp";

import { canonicalizeCalcToken } from "./math.cp";

// ============================================================================
// Grid Line Parsing (delegating standard cases to cap:css parseGridLinePlacement)
// ============================================================================

pub struct GridLineRes {
    canon: []const u8,
    is_pure_ident: bool,
}

fn normalizeGridIdent(alloc: std.mem.Allocator, raw_ident: []const u8): []const u8 {
    return serializeCssIdent(alloc, decodeCssEscapes(alloc, raw_ident));
}

fn isGridIdent(t: []const u8): bool {
    if (indexOfChar(t, ',') != null) return false;
    if (eqlIgnoreCase(t, "auto") || eqlIgnoreCase(t, "span") || isCssWideKeyword(t)) return false;
    if (t.len == 0) return false;
    if (isDigitAscii(t[0]) || ((t[0] == '+' || t[0] == '-') && t.len > 1 && isDigitAscii(t[1])) ||
        (t[0] == '.' && t.len > 1 && isDigitAscii(t[1])) ||
        ((t[0] == '+' || t[0] == '-') && t.len > 2 && t[1] == '.' && isDigitAscii(t[2]))) return false;
    if (indexOfChar(t, '(') != null) return false;
    return true;
}

fn parseGridInt(alloc: std.mem.Allocator, t: []const u8, positive_only: bool): ([]const u8)? {
    let i: usize = 0;
    if (i < t.len && (t[i] == '+' || t[i] == '-')) i += 1;
    let all_digits = i < t.len;
    while (i < t.len) : (i += 1) {
        if (!isDigitAscii(t[i])) { all_digits = false; break; }
    }
    if (all_digits) {
        const n = std.fmt.parseInt(i64, t, 10) catch return null;
        if (n == 0) return null;
        if (positive_only && n <= 0) return null;
        return std.fmt.allocPrint(alloc, "{d}", .{ n }) catch null;
    }
    const g_fns: [9][]const u8 = [ "calc", "min", "max", "clamp", "round", "mod", "rem", "abs", "sign" ];
    for (gf of g_fns) {
        if (startsWithIgnoreCase(t, gf) && t.len > gf.len + 1 && t[gf.len] == '(' && t[t.len - 1] == ')') {
            const inner = trimCss(t[gf.len + 1 .. t.len - 1]);
            if (std.mem.eql(u8, gf, "min") || std.mem.eql(u8, gf, "max")) {
                const parts = splitTopLevelComma(alloc, inner);
                if (parts.len >= 2) {
                    let ok = true;
                    let best: i64 = 0;
                    let pi: usize = 0;
                    while (pi < parts.len) : (pi += 1) {
                        const v = std.fmt.parseInt(i64, trimCss(parts[pi]), 10) catch { ok = false; break; };
                        if (pi == 0) best = v
                        else if (std.mem.eql(u8, gf, "min")) best = @min(best, v)
                        else best = @max(best, v);
                    }
                    if (ok) return std.fmt.allocPrint(alloc, "calc({d})", .{ best }) catch t;
                }
            }
            if (std.mem.eql(u8, gf, "calc")) {
                if (p_idx := indexOfStr(inner, "()")) {
                    const after = trimCss(inner[p_idx + 2 ..]);
                    if (after.len >= 2 && after[0] == '-') {
                        const num_part = trimCss(after[1..]);
                        if (nv := std.fmt.parseInt(i64, num_part, 10) catch null) {
                            return std.fmt.allocPrint(alloc, "calc(-{d} + {s})", .{ nv, trimCss(inner[0 .. p_idx + 2]) }) catch t;
                        }
                    }
                }
            }
            return t;
        }
    }
    return null;
}

pub fn parseGridLine(alloc: std.mem.Allocator, raw: []const u8): GridLineRes? {
    const s = trimCss(raw);
    if (s.len == 0) return null;
    if (indexOfChar(s, '"') != null || indexOfChar(s, '\'') != null || indexOfChar(s, '/') != null) return null;

    // Fast path via `cap:css` `parseGridLinePlacement` when no CSS escapes or math functions are present.
    if (indexOfChar(s, '\\') == null && indexOfChar(s, '(') == null) {
        if (pl := parseGridLinePlacement(alloc, s) catch null) {
            // Reject CSS-wide keywords (ident.cp `isCssWideKeyword`) used as named grid lines.
            if ((pl.kind == .Named || pl.kind == .SpanNamed) && isCssWideKeyword(pl.name())) return null;
            // For `span <int> <ident>` require `span` at first or last position (CSS Grid §8.1).
            const toks_chk = splitCssTokens(alloc, s);
            if (pl.kind == .SpanNamed && toks_chk.len == 3 && eqlIgnoreCase(toks_chk[1], "span")) return null;
            if (pl.kind == .Auto) return GridLineRes{ canon: "auto", is_pure_ident: false };
            if (pl.kind == .Line) {
                return GridLineRes{ canon: std.fmt.allocPrint(alloc, "{d}", .{ pl.index }) catch return null, is_pure_ident: false };
            }
            if (pl.kind == .Named) {
                const nm = serializeCssIdent(alloc, pl.name());
                if (pl.index == 0) return GridLineRes{ canon: nm, is_pure_ident: true };
                return GridLineRes{ canon: std.fmt.allocPrint(alloc, "{d} {s}", .{ pl.index, nm }) catch return null, is_pure_ident: false };
            }
            if (pl.kind == .Span) {
                return GridLineRes{ canon: std.fmt.allocPrint(alloc, "span {d}", .{ pl.span }) catch return null, is_pure_ident: false };
            }
            // .SpanNamed
            const nm = serializeCssIdent(alloc, pl.name());
            if (pl.span == 1) {
                return GridLineRes{ canon: std.fmt.allocPrint(alloc, "span {s}", .{ nm }) catch return null, is_pure_ident: false };
            }
            return GridLineRes{ canon: std.fmt.allocPrint(alloc, "span {d} {s}", .{ pl.span, nm }) catch return null, is_pure_ident: false };
        }
    }

    const toks = splitCssTokens(alloc, s);
    if (toks.len == 0 || toks.len > 3) return null;
    if (toks.len == 1 && eqlIgnoreCase(toks[0], "auto")) {
        return GridLineRes{ canon: "auto", is_pure_ident: false };
    }
    let span_idx: usize? = null;
    let i: usize = 0;
    while (i < toks.len) : (i += 1) {
        if (eqlIgnoreCase(toks[i], "span")) {
            if (span_idx != null) return null;
            span_idx = i;
        }
    }
    if (si := span_idx) {
        if (si != 0 && si != toks.len - 1) return null;
        let rest = ManagedVec<[]const u8>.init(alloc);
        let j: usize = 0;
        while (j < toks.len) : (j += 1) if (j != si) rest.push(toks[j]) catch {};
        if (rest.items.len == 0 || rest.items.len > 2) return null;
        let int_str: ([]const u8)? = null;
        let ident_str: ([]const u8)? = null;
        for (rt of rest.items) {
            if (int_str == null) {
                if (pi := parseGridInt(alloc, rt, true)) { int_str = pi; continue; }
            }
            if (ident_str == null && isGridIdent(rt)) {
                ident_str = normalizeGridIdent(alloc, rt);
                continue;
            }
            return null;
        }
        if (int_str != null && std.mem.eql(u8, int_str.?, "1") && ident_str != null) int_str = null;
        let out = ManagedVec<[]const u8>.init(alloc);
        out.push("span") catch {};
        if (is := int_str) out.push(is) catch {};
        if (ids := ident_str) out.push(ids) catch {};
        return GridLineRes{ canon: joinSlices(alloc, out.items, " "), is_pure_ident: false };
    }
    if (toks.len == 1) {
        if (pi := parseGridInt(alloc, toks[0], false)) return GridLineRes{ canon: pi, is_pure_ident: false };
        if (isGridIdent(toks[0])) return GridLineRes{ canon: normalizeGridIdent(alloc, toks[0]), is_pure_ident: true };
        return null;
    }
    if (toks.len == 2) {
        let int_str: ([]const u8)? = null;
        let ident_str: ([]const u8)? = null;
        for (t of toks) {
            if (int_str == null) {
                if (pi := parseGridInt(alloc, t, false)) { int_str = pi; continue; }
            }
            if (ident_str == null && isGridIdent(t)) {
                ident_str = normalizeGridIdent(alloc, t);
                continue;
            }
            return null;
        }
        if (int_str != null && ident_str != null) {
            return GridLineRes{ canon: std.fmt.allocPrint(alloc, "{s} {s}", .{ int_str.?, ident_str.? }) catch return null, is_pure_ident: false };
        }
    }
    return null;
}

pub fn splitGridSlashParts(alloc: std.mem.Allocator, str: []const u8, parts: *ManagedVec<[]const u8>): bool {
    let cur = OwnedBytes.init(alloc);
    let paren: i32 = 0;
    let quote: u8 = 0;
    let i: usize = 0;
    while (i < str.len) : (i += 1) {
        const ch = str[i];
        if (quote != 0) {
            cur.appendByte(ch) catch {};
            if (ch == '\\' && i + 1 < str.len) { i += 1; cur.appendByte(str[i]) catch {}; }
            else if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; cur.appendByte(ch) catch {}; continue; }
        if (ch == '(') { paren += 1; cur.appendByte(ch) catch {}; continue; }
        if (ch == ')') { if (paren > 0) paren -= 1; cur.appendByte(ch) catch {}; continue; }
        if (ch == '/' && paren == 0) {
            const owned = cur.toOwnedSlice() catch return false;
            const t = trimCss(owned);
            if (t.len == 0) return false;
            parts.push(t) catch {};
            continue;
        }
        cur.appendByte(ch) catch {};
    }
    const owned_tail = cur.toOwnedSlice() catch return false;
    const tail = trimCss(owned_tail);
    if (tail.len == 0) return false;
    parts.push(tail) catch {};
    return true;
}

// ============================================================================
// Grid Template Areas & Track Lists (delegated to cap:css gridTemplate.cp)
// ============================================================================

fn unescapeAreaQuotes(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    if (indexOfChar(s, '\\') == null) return s;
    let out = OwnedBytes.init(alloc);
    let q: u8 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (q != 0) {
            if (ch == '\\' && i + 1 < s.len) {
                i += 1;
                out.appendByte(s[i]) catch {};
                continue;
            }
            if (ch == q) q = 0;
            out.appendByte(ch) catch {};
        } else {
            if (ch == '"' || ch == '\'') q = ch;
            out.appendByte(ch) catch {};
        }
    }
    const owned = out.toOwnedSlice() catch return s;
    return owned;
}

/// Validates and serializes `grid-template-areas` via `cap:css` `parseGridTemplateAreas`.
pub fn normalizeGridTemplateAreasValue(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    if (eqlIgnoreCase(s, "none")) return "none";
    const clean = unescapeAreaQuotes(alloc, s);
    const parsed = parseGridTemplateAreas(alloc, clean) catch return "none";
    if (parsed.isNone() || parsed.rows == 0 || parsed.cols == 0) return "none";
    const nrows: usize = @intCast(parsed.rows);
    const ncols: usize = @intCast(parsed.cols);
    const total = nrows * ncols;
    let grid = ManagedVec<[]const u8>.init(alloc);
    let idx: usize = 0;
    while (idx < total) : (idx += 1) grid.push(".") catch return "none";
    for (area of parsed.areas.items) {
        const nm = dupeStr(alloc, area.name);
        let r: usize = @intCast(area.row_start - 1);
        const r_end: usize = @intCast(area.row_end - 1);
        while (r < r_end && r < nrows) : (r += 1) {
            let c: usize = @intCast(area.col_start - 1);
            const c_end: usize = @intCast(area.col_end - 1);
            while (c < c_end && c < ncols) : (c += 1) {
                grid.items[r * ncols + c] = nm;
            }
        }
    }
    let out_rows = ManagedVec<[]const u8>.init(alloc);
    let r: usize = 0;
    while (r < nrows) : (r += 1) {
        const row_slice = grid.items[r * ncols .. (r + 1) * ncols];
        out_rows.push(std.fmt.allocPrint(alloc, "\"{s}\"", .{ joinSlices(alloc, row_slice, " ") }) catch "") catch {};
    }
    return joinSlices(alloc, out_rows.items, " ");
}

pub fn tokGridTemplate(alloc: std.mem.Allocator, str: []const u8): []const []const u8 {
    let out = ManagedVec<[]const u8>.init(alloc);
    let c = OwnedBytes.init(alloc);
    let p: i32 = 0;
    let b: i32 = 0;
    let qt: u8 = 0;
    let i: usize = 0;
    while (i < str.len) : (i += 1) {
        const ch = str[i];
        if (qt != 0) {
            c.appendByte(ch) catch {};
            if (ch == '\\' && i + 1 < str.len) { i += 1; c.appendByte(str[i]) catch {}; }
            else if (ch == qt) { qt = 0; out.push(c.toOwnedSlice() catch &.{}) catch {}; }
            continue;
        }
        if (ch == '"' || ch == '\'') {
            if (c.items.len > 0) out.push(c.toOwnedSlice() catch &.{}) catch {};
            qt = ch;
            c.appendByte(ch) catch {};
            continue;
        }
        if (ch == '(') p += 1
        else if (ch == ')' && p > 0) p -= 1
        else if (ch == '[' && p == 0) {
            if (c.items.len > 0) out.push(c.toOwnedSlice() catch &.{}) catch {};
            b += 1;
        } else if (ch == ']' && p == 0 && b > 0) {
            b -= 1;
            c.appendByte(ch) catch {};
            if (b == 0) out.push(c.toOwnedSlice() catch &.{}) catch {};
            continue;
        }
        if (p == 0 && b == 0 && isCssWs(ch)) {
            if (c.items.len > 0) out.push(c.toOwnedSlice() catch &.{}) catch {};
        } else {
            c.appendByte(ch) catch {};
        }
    }
    if (c.items.len > 0) out.push(c.toOwnedSlice() catch &.{}) catch {};
    return out.toOwnedSlice() catch [];
}

pub fn canonGridTrackExpr(alloc: std.mem.Allocator, str: []const u8): []const u8 {
    const toks = tokGridTemplate(alloc, str);
    let out = ManagedVec<[]const u8>.init(alloc);
    for (tk of toks) {
        if (isCalcMinMaxClampPrefix(tk)) {
            out.push(canonicalizeCalcToken(alloc, tk)) catch {};
        } else if (startsWithIgnoreCase(tk, "minmax(") && tk[tk.len - 1] == ')') {
            const parts = splitTopLevelComma(alloc, trimCss(tk[7 .. tk.len - 1]));
            let np = ManagedVec<[]const u8>.init(alloc);
            for (pt of parts) np.push(canonGridTrackExpr(alloc, trimCss(pt))) catch {};
            out.push(std.fmt.allocPrint(alloc, "minmax({s})", .{ joinSlices(alloc, np.items, ", ") }) catch tk) catch {};
        } else if (startsWithIgnoreCase(tk, "fit-content(") && tk[tk.len - 1] == ')') {
            out.push(std.fmt.allocPrint(alloc, "fit-content({s})", .{ canonGridTrackExpr(alloc, trimCss(tk[12 .. tk.len - 1])) }) catch tk) catch {};
        } else if (startsWithIgnoreCase(tk, "repeat(") && tk[tk.len - 1] == ')') {
            const inner = trimCss(tk[7 .. tk.len - 1]);
            if (ci := indexOfChar(inner, ',')) {
                const arg0 = toLowerAlloc(alloc, trimCss(inner[0..ci]));
                const arg1 = trimCss(inner[ci + 1 ..]);
                out.push(std.fmt.allocPrint(alloc, "repeat({s}, {s})", .{ arg0, canonGridTrackExpr(alloc, arg1) }) catch tk) catch {};
            } else {
                out.push(tk) catch {};
            }
        } else if (isZeroToken(tk)) {
            out.push("0px") catch {};
        } else {
            out.push(tk) catch {};
        }
    }
    return joinSlices(alloc, out.items, " ");
}

fn hasAbsNonPxUnit(s: []const u8): bool {
    return containsIgnoreCase(s, "pt") || containsIgnoreCase(s, "pc") ||
        containsIgnoreCase(s, "in") || containsIgnoreCase(s, "cm") ||
        containsIgnoreCase(s, "mm") || containsIgnoreCase(s, "q");
}

/// Normalizes `grid-template-columns` / `grid-template-rows`, using `cap:css`
/// `parseGridTemplateTracks` + `serializeGridTemplateTracks` when safe.
pub fn normalizeGridTrackListValue(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    let s = trimCss(raw);
    if (indexOfChar(s, '"') == null && indexOfChar(s, '\'') == null &&
        indexOfStr(s, "var(") == null && indexOfStr(s, "url(") == null) {
        s = addLeadingZeroEverywhere(alloc, s);
    }
    if (isCssWideKw5(s)) return toLowerAlloc(alloc, s);

    // Fast path via `cap:css` `parseGridTemplateTracks` + `serializeGridTemplateTracks`
    // (skip when calc/min/max/clamp need math folding or absolute non-px units must stay unconverted).
    if (!containsIgnoreCase(s, "calc(") && !containsIgnoreCase(s, "min(") &&
        !containsIgnoreCase(s, "max(") && !containsIgnoreCase(s, "clamp(") &&
        !hasAbsNonPxUnit(s) && indexOfChar(s, '\\') == null) {
        if (parsed := parseGridTemplateTracks(alloc, s) catch null) {
            if (ser := serializeGridTemplateTracks(alloc, &parsed) catch null) {
                return dupeStr(alloc, ser.asSlice());
            }
        }
    }

    let res = s;
    const trimmed_res = trimCss(res);
    const is_subgrid = trimmed_res.len >= 7 && startsWithIgnoreCase(trimmed_res, "subgrid") && (trimmed_res.len == 7 || isCssWs(trimmed_res[7]));
    if (!is_subgrid && indexOfChar(res, '[') != null) {
        let cleaned = OwnedBytes.init(alloc);
        let ci: usize = 0;
        while (ci < res.len) {
            if (res[ci] == '[') {
                let cj = ci + 1;
                while (cj < res.len && isCssWs(res[cj])) cj += 1;
                if (cj < res.len && res[cj] == ']') { ci = cj + 1; continue; }
            }
            cleaned.appendByte(res[ci]) catch {};
            ci += 1;
        }
        res = joinSlices(alloc, splitCssTokens(alloc, cleaned.items), " ");
    } else if (is_subgrid && indexOfChar(res, '[') != null) {
        res = joinSlices(alloc, splitCssTokens(alloc, trimmed_res), " ");
    }
    if (containsIgnoreCase(res, "calc(") || containsIgnoreCase(res, "min(") || containsIgnoreCase(res, "max(") || containsIgnoreCase(res, "clamp(") || containsIgnoreCase(res, "repeat(") || containsIgnoreCase(res, "minmax(") || containsIgnoreCase(res, "fit-content(")) {
        res = canonGridTrackExpr(alloc, res);
    }
    return res;
}

pub fn normalizeGridAutoTrackValue(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    let s = trimCss(raw);
    if (indexOfChar(s, '"') == null && indexOfChar(s, '\'') == null) {
        s = addLeadingZeroEverywhere(alloc, s);
    }
    if (isCssWideKw5(s)) return toLowerAlloc(alloc, s);
    return joinSlices(alloc, splitCssTokens(alloc, stripComments(alloc, s)), " ");
}

// ============================================================================
// Grid Shorthand Parsers (grid-template, grid-lanes, grid)
// ============================================================================

pub struct GridTemplateRes {
    rows: []const u8,
    columns: []const u8,
    areas: []const u8,
    canonical: []const u8,
}

pub struct GridLanesRes {
    rows: []const u8,
    columns: []const u8,
    areas: []const u8,
    direction: []const u8,
    canonical: []const u8,
}

pub struct GridRes {
    rows: []const u8,
    columns: []const u8,
    areas: []const u8,
    auto_flow: []const u8,
    auto_rows: []const u8,
    auto_columns: []const u8,
    canonical: []const u8,
}

fn splitGridBracketSlash(alloc: std.mem.Allocator, trimmed: []const u8, parts: *ManagedVec<[]const u8>): bool {
    let cur = OwnedBytes.init(alloc);
    let pd: i32 = 0;
    let bd: i32 = 0;
    let q: u8 = 0;
    let i: usize = 0;
    while (i < trimmed.len) : (i += 1) {
        const ch = trimmed[i];
        if (q != 0) {
            cur.appendByte(ch) catch {};
            if (ch == '\\' && i + 1 < trimmed.len) { i += 1; cur.appendByte(trimmed[i]) catch {}; }
            else if (ch == q) q = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { q = ch; cur.appendByte(ch) catch {}; continue; }
        if (ch == '(') pd += 1
        else if (ch == ')' && pd > 0) pd -= 1
        else if (ch == '[' && pd == 0) bd += 1
        else if (ch == ']' && pd == 0 && bd > 0) bd -= 1;
        if (pd == 0 && bd == 0 && ch == '/') {
            parts.push(trimCss(cur.toOwnedSlice() catch &.{})) catch {};
        } else {
            cur.appendByte(ch) catch {};
        }
    }
    parts.push(trimCss(cur.toOwnedSlice() catch &.{})) catch {};
    return q == 0 && pd == 0 && bd == 0;
}

fn isGridLineTok(t: []const u8): bool {
    return t.len >= 2 && t[0] == '[' && t[t.len - 1] == ']';
}

fn isGridStrTok(t: []const u8): bool {
    return t.len >= 2 && ((t[0] == '"' && t[t.len - 1] == '"') || (t[0] == '\'' && t[t.len - 1] == '\''));
}

pub fn parseGridLanesShorthand(nctx: NormCtx, trimmed: []const u8): GridLanesRes? {
    const low = toLowerAlloc(nctx.alloc, trimmed);
    if (hasWordPrefixCI(low, "var(")) {
        return GridLanesRes{ rows: trimmed, columns: trimmed, areas: trimmed, direction: trimmed, canonical: trimmed };
    }
    if (std.mem.eql(u8, low, "none")) {
        return GridLanesRes{ rows: "none", columns: "none", areas: "none", direction: "column", canonical: "none" };
    }
    const toks = tokGridTemplate(nctx.alloc, trimmed);
    if (toks.len == 0) return null;
    let area_raw: []const u8 = "";
    let has_area = false;
    let has_normal = false;
    let axis: []const u8 = "";
    let has_fill_rev = false;
    let has_track_rev = false;
    let first_rev_fill = false;
    let dir_done = false;
    let in_dir = false;
    let track_toks = ManagedVec<[]const u8>.init(nctx.alloc);
    for (tk of toks) {
        const tl = toLowerAlloc(nctx.alloc, tk);
        if (isGridStrTok(tk)) {
            if (has_area) return null;
            const inner_area = trimCss(tk[1 .. tk.len - 1]);
            if (inner_area.len == 0) return null;
            area_raw = inner_area;
            has_area = true;
            if (in_dir) { dir_done = true; in_dir = false; }
        } else if (std.mem.eql(u8, tl, "normal")) {
            if (has_normal || axis.len > 0 || has_fill_rev || has_track_rev || dir_done) return null;
            has_normal = true;
            dir_done = true;
        } else if (std.mem.eql(u8, tl, "row") || std.mem.eql(u8, tl, "column")) {
            if (has_normal || axis.len > 0 || dir_done) return null;
            axis = tl;
            in_dir = true;
        } else if (std.mem.eql(u8, tl, "fill-reverse")) {
            if (has_normal || axis.len == 0 || has_fill_rev || dir_done) return null;
            if (!has_track_rev) first_rev_fill = true;
            has_fill_rev = true;
            in_dir = true;
        } else if (std.mem.eql(u8, tl, "track-reverse")) {
            if (has_normal || axis.len == 0 || has_track_rev || dir_done) return null;
            has_track_rev = true;
            in_dir = true;
        } else {
            if (in_dir) { dir_done = true; in_dir = false; }
            track_toks.push(tk) catch return null;
        }
    }
    let dir: []const u8 = "column";
    if (has_normal) {
        dir = "normal";
    } else if (axis.len > 0) {
        let d_parts = ManagedVec<[]const u8>.init(nctx.alloc);
        d_parts.push(axis) catch {};
        if (has_fill_rev && has_track_rev) {
            if (first_rev_fill) { d_parts.push("fill-reverse") catch {}; d_parts.push("track-reverse") catch {}; }
            else { d_parts.push("track-reverse") catch {}; d_parts.push("fill-reverse") catch {}; }
        } else if (has_fill_rev) {
            d_parts.push("fill-reverse") catch {};
        } else if (has_track_rev) {
            d_parts.push("track-reverse") catch {};
        }
        dir = joinSlices(nctx.alloc, d_parts.items, " ");
    }
    const is_row = std.mem.eql(u8, axis, "row");
    const tracks_raw = if (track_toks.items.len > 0) joinSlices(nctx.alloc, track_toks.items, " ") else "";
    let tracks_n: []const u8 = "none";
    if (tracks_raw.len > 0) {
        if (is_row) {
            if (!callIsValidCssValue(nctx, "grid-template-rows", tracks_raw)) return null;
            tracks_n = normalizeGridTrackListValue(nctx.alloc, tracks_raw);
        } else {
            if (!callIsValidCssValue(nctx, "grid-template-columns", tracks_raw)) return null;
            tracks_n = normalizeGridTrackListValue(nctx.alloc, tracks_raw);
        }
    }
    let areas_n: []const u8 = "none";
    let area_canon: []const u8 = "";
    if (has_area) {
        const cells = splitCssTokens(nctx.alloc, area_raw);
        let norm_cells = ManagedVec<[]const u8>.init(nctx.alloc);
        let row_areas = ManagedVec<[]const u8>.init(nctx.alloc);
        for (c of cells) {
            let all_dots = c.len > 0;
            for (ch of c) if (ch != '.') { all_dots = false; break; }
            const nc = if (all_dots) "." else c;
            norm_cells.push(nc) catch {};
            row_areas.push(std.fmt.allocPrint(nctx.alloc, "\"{s}\"", .{ nc }) catch nc) catch {};
        }
        area_canon = std.fmt.allocPrint(nctx.alloc, "\"{s}\"", .{ joinSlices(nctx.alloc, norm_cells.items, " ") }) catch "";
        areas_n = if (is_row) joinSlices(nctx.alloc, row_areas.items, " ") else area_canon;
    }
    let canon_parts = ManagedVec<[]const u8>.init(nctx.alloc);
    if (area_canon.len > 0) canon_parts.push(area_canon) catch {};
    if (!std.mem.eql(u8, tracks_n, "none")) canon_parts.push(tracks_n) catch {};
    canon_parts.push(dir) catch {};
    return GridLanesRes{
        rows: if (is_row) tracks_n else "none",
        columns: if (is_row) "none" else tracks_n,
        areas: areas_n,
        direction: dir,
        canonical: joinSlices(nctx.alloc, canon_parts.items, " "),
    };
}

pub fn serializeGridLanesFromLonghands(alloc: std.mem.Allocator, r: []const u8, c: []const u8, a: []const u8, d: []const u8): []const u8 {
    const is_row = std.mem.eql(u8, d, "row") || std.mem.startsWith(u8, d, "row ");
    const tracks = if (is_row) r else c;
    let parts = ManagedVec<[]const u8>.init(alloc);
    if (a.len > 0 && !std.mem.eql(u8, a, "none")) {
        const a_toks = tokGridTemplate(alloc, a);
        let cells = ManagedVec<[]const u8>.init(alloc);
        for (at of a_toks) {
            if (isGridStrTok(at)) {
                const inner = trimCss(at[1 .. at.len - 1]);
                for (cell of splitCssTokens(alloc, inner)) cells.push(cell) catch {};
            }
        }
        if (cells.items.len > 0) {
            parts.push(std.fmt.allocPrint(alloc, "\"{s}\"", .{ joinSlices(alloc, cells.items, " ") }) catch a) catch {};
        }
    }
    if (tracks.len > 0 && !std.mem.eql(u8, tracks, "none")) parts.push(tracks) catch {};
    if (d.len > 0) parts.push(d) catch {};
    return joinSlices(alloc, parts.items, " ");
}

pub fn parseGridTemplateShorthand(nctx: NormCtx, trimmed: []const u8): GridTemplateRes? {
    const low = toLowerAlloc(nctx.alloc, trimmed);
    if (hasWordPrefixCI(low, "var(")) {
        return GridTemplateRes{ rows: trimmed, columns: trimmed, areas: trimmed, canonical: trimmed };
    }
    if (std.mem.eql(u8, low, "none")) {
        return GridTemplateRes{ rows: "none", columns: "none", areas: "none", canonical: "none" };
    }
    let slash_list = ManagedVec<[]const u8>.init(nctx.alloc);
    if (!splitGridBracketSlash(nctx.alloc, trimmed, &slash_list)) return null;
    const slash_parts = slash_list.items;
    if (slash_parts.len > 2) return null;
    const has_quotes = indexOfChar(slash_parts[0], '"') != null || indexOfChar(slash_parts[0], '\'') != null;
    if (!has_quotes) {
        if (slash_parts.len != 2 || slash_parts[0].len == 0 || slash_parts[1].len == 0) return null;
        if (!callIsValidCssValue(nctx, "grid-template-rows", slash_parts[0])) return null;
        if (!callIsValidCssValue(nctx, "grid-template-columns", slash_parts[1])) return null;
        const rows_n = normalizeGridTrackListValue(nctx.alloc, slash_parts[0]);
        const cols_n = normalizeGridTrackListValue(nctx.alloc, slash_parts[1]);
        if (std.mem.eql(u8, rows_n, "none") && std.mem.eql(u8, cols_n, "none")) {
            return GridTemplateRes{ rows: "none", columns: "none", areas: "none", canonical: "none" };
        }
        return GridTemplateRes{
            rows: rows_n,
            columns: cols_n,
            areas: "none",
            canonical: std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ rows_n, cols_n }) catch rows_n,
        };
    }

    let cols_n: []const u8 = "none";
    if (slash_parts.len == 2) {
        const col_str = slash_parts[1];
        if (col_str.len == 0 || eqlIgnoreCase(col_str, "none") || containsIgnoreCase(col_str, "repeat(")) return null;
        if (!callIsValidCssValue(nctx, "grid-template-columns", col_str)) return null;
        cols_n = normZeroPx(normalizeGridTrackListValue(nctx.alloc, col_str));
    }
    const toks = tokGridTemplate(nctx.alloc, slash_parts[0]);
    if (toks.len == 0) return null;
    let area_toks = ManagedVec<[]const u8>.init(nctx.alloc);
    let row_out = ManagedVec<[]const u8>.init(nctx.alloc);
    let canon_out = ManagedVec<[]const u8>.init(nctx.alloc);
    let ti: usize = 0;
    let prev_trailing: []const []const u8 = EMPTY_STR_LIST[0..0];
    while (ti < toks.len) {
        let leading: []const []const u8 = EMPTY_STR_LIST[0..0];
        if (ti < toks.len && isGridLineTok(toks[ti])) {
            const probe = std.fmt.allocPrint(nctx.alloc, "{s} 10px", .{ toks[ti] }) catch "";
            if (!callIsValidCssValue(nctx, "grid-template-rows", probe)) return null;
            leading = splitCssTokens(nctx.alloc, trimCss(toks[ti][1 .. toks[ti].len - 1]));
            ti += 1;
        }
        if (ti >= toks.len || !isGridStrTok(toks[ti])) return null;
        let merged = ManagedVec<[]const u8>.init(nctx.alloc);
        for (pt of prev_trailing) merged.push(pt) catch {};
        for (lt of leading) merged.push(lt) catch {};
        prev_trailing = EMPTY_STR_LIST[0..0];
        if (merged.items.len > 0) {
            const ln_str = std.fmt.allocPrint(nctx.alloc, "[{s}]", .{ joinSlices(nctx.alloc, merged.items, " ") }) catch "";
            row_out.push(ln_str) catch {};
            canon_out.push(ln_str) catch {};
        }
        const str_raw = toks[ti];
        ti += 1;
        const inner_area = trimCss(str_raw[1 .. str_raw.len - 1]);
        if (inner_area.len == 0) return null;
        const cells = splitCssTokens(nctx.alloc, inner_area);
        let norm_cells = ManagedVec<[]const u8>.init(nctx.alloc);
        for (c of cells) {
            let all_dots = c.len > 0;
            for (ch of c) if (ch != '.') { all_dots = false; break; }
            norm_cells.push(if (all_dots) "." else c) catch {};
        }
        const norm_area = std.fmt.allocPrint(nctx.alloc, "\"{s}\"", .{ joinSlices(nctx.alloc, norm_cells.items, " ") }) catch "";
        area_toks.push(norm_area) catch {};

        let track_sz: []const u8 = "auto";
        if (ti < toks.len && !isGridLineTok(toks[ti]) && !isGridStrTok(toks[ti])) {
            const cand = toks[ti];
            ti += 1;
            if (eqlIgnoreCase(cand, "none") || startsWithIgnoreCase(cand, "repeat(")) return null;
            if (!callIsValidCssValue(nctx, "grid-template-rows", cand)) return null;
            track_sz = if (isZeroToken(cand)) "0px" else if (startsWithIgnoreCase(cand, "calc(")) canonicalizeCalcToken(nctx.alloc, cand) else cand;
        }
        row_out.push(track_sz) catch {};
        canon_out.push(norm_area) catch {};
        if (!eqlIgnoreCase(track_sz, "auto")) canon_out.push(track_sz) catch {};

        if (ti < toks.len && isGridLineTok(toks[ti])) {
            const probe = std.fmt.allocPrint(nctx.alloc, "{s} 10px", .{ toks[ti] }) catch "";
            if (!callIsValidCssValue(nctx, "grid-template-rows", probe)) return null;
            prev_trailing = splitCssTokens(nctx.alloc, trimCss(toks[ti][1 .. toks[ti].len - 1]));
            ti += 1;
        }
    }
    if (area_toks.items.len == 0) return null;
    if (prev_trailing.len > 0) {
        const ln_str = std.fmt.allocPrint(nctx.alloc, "[{s}]", .{ joinSlices(nctx.alloc, prev_trailing, " ") }) catch "";
        row_out.push(ln_str) catch {};
        canon_out.push(ln_str) catch {};
    }
    const areas_str = joinSlices(nctx.alloc, area_toks.items, " ");
    const rows_str = joinSlices(nctx.alloc, row_out.items, " ");
    const canon_base = joinSlices(nctx.alloc, canon_out.items, " ");
    const canon_str = if (!std.mem.eql(u8, cols_n, "none"))
        (std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ canon_base, cols_n }) catch canon_base)
    else
        canon_base;
    return GridTemplateRes{ rows: rows_str, columns: cols_n, areas: areas_str, canonical: canon_str };
}

struct GridAutoSideRes {
    dense: bool,
    track: []const u8,
}

fn parseGridAutoSide(nctx: NormCtx, side_str: []const u8): GridAutoSideRes? {
    const toks = splitCssTokens(nctx.alloc, side_str);
    let has_af = false;
    let has_dense = false;
    let idx: usize = 0;
    while (idx < toks.len && idx < 2) {
        if (eqlIgnoreCase(toks[idx], "auto-flow") && !has_af) { has_af = true; idx += 1; continue; }
        if (eqlIgnoreCase(toks[idx], "dense") && !has_dense) { has_dense = true; idx += 1; continue; }
        break;
    }
    if (!has_af) return null;
    const rest = joinSlices(nctx.alloc, toks[idx..], " ");
    if (rest.len > 0 && !callIsValidCssValue(nctx, "grid-auto-rows", rest)) return null;
    const rest_n = if (rest.len > 0) normalizeGridAutoTrackValue(nctx.alloc, rest) else "";
    return GridAutoSideRes{ dense: has_dense, track: rest_n };
}

pub fn parseGridShorthand(nctx: NormCtx, trimmed: []const u8): GridRes? {
    const low = toLowerAlloc(nctx.alloc, trimmed);
    if (hasWordPrefixCI(low, "var(")) {
        return GridRes{ rows: trimmed, columns: trimmed, areas: trimmed, auto_flow: trimmed, auto_rows: trimmed, auto_columns: trimmed, canonical: trimmed };
    }
    if (containsIgnoreCase(low, "auto-flow")) {
        let slash_list = ManagedVec<[]const u8>.init(nctx.alloc);
        if (!splitGridBracketSlash(nctx.alloc, trimmed, &slash_list)) return null;
        const slash_parts = slash_list.items;
        if (slash_parts.len != 2 || slash_parts[0].len == 0 || slash_parts[1].len == 0) return null;
        const left_af = containsIgnoreCase(slash_parts[0], "auto-flow");
        const right_af = containsIgnoreCase(slash_parts[1], "auto-flow");
        if (left_af && right_af) return null;
        if (left_af) {
            const af = parseGridAutoSide(nctx, slash_parts[0]) ?? return null;
            if (!callIsValidCssValue(nctx, "grid-template-columns", slash_parts[1])) return null;
            const cols_n = normalizeGridTrackListValue(nctx.alloc, slash_parts[1]);
            const flow = if (af.dense) "dense" else "row";
            const auto_r = if (af.track.len > 0) af.track else "auto";
            const canon = std.fmt.allocPrint(nctx.alloc, "auto-flow{s}{s}{s} / {s}", .{
                if (af.dense) " dense" else "",
                if (af.track.len > 0) " " else "",
                af.track,
                cols_n,
            }) catch "";
            return GridRes{ rows: "none", columns: cols_n, areas: "none", auto_flow: flow, auto_rows: auto_r, auto_columns: "auto", canonical: canon };
        } else {
            const af = parseGridAutoSide(nctx, slash_parts[1]) ?? return null;
            if (!callIsValidCssValue(nctx, "grid-template-rows", slash_parts[0])) return null;
            const rows_n = normalizeGridTrackListValue(nctx.alloc, slash_parts[0]);
            const flow = if (af.dense) "column dense" else "column";
            const auto_c = if (af.track.len > 0) af.track else "auto";
            const canon = std.fmt.allocPrint(nctx.alloc, "{s} / auto-flow{s}{s}{s}", .{
                rows_n,
                if (af.dense) " dense" else "",
                if (af.track.len > 0) " " else "",
                af.track,
            }) catch "";
            return GridRes{ rows: rows_n, columns: "none", areas: "none", auto_flow: flow, auto_rows: "auto", auto_columns: auto_c, canonical: canon };
        }
    }
    const gt = parseGridTemplateShorthand(nctx, trimmed) ?? return null;
    return GridRes{ rows: gt.rows, columns: gt.columns, areas: gt.areas, auto_flow: "row", auto_rows: "auto", auto_columns: "auto", canonical: gt.canonical };
}

// ============================================================================
// contain-intrinsic-size, image-set(), and font Shorthand
// ============================================================================

fn isIntrinsicLength(t: []const u8): bool {
    if (t.len == 0) return false;
    if (indexOfChar(t, '%') != null) return false;
    if (t.len >= 2 && t[0] == '-' && isDigitAscii(t[1])) return false;
    if (isCalcMinMaxClampPrefix(t)) return true;
    if (std.mem.eql(u8, t, "0") || std.mem.eql(u8, t, "+0")) return true;
    let s = t;
    if (s[0] == '+') s = s[1..];
    const pn = parseNumberPrefix(s) ?? return false;
    const u = s[pn.end..];
    if (u.len == 0) return false;
    const units: [21][]const u8 = [
        "px", "em", "rem", "vw", "vh", "vmin", "vmax", "cqw", "cqh", "cqi", "cqb", "cqmin", "cqmax",
        "ex", "ch", "pt", "pc", "in", "cm", "mm", "q",
    ];
    for (cand of units) if (eqlIgnoreCase(u, cand)) return true;
    return false;
}

pub fn parseSingleIntrinsic(alloc: std.mem.Allocator, toks: []const []const u8): ([]const u8)? {
    if (toks.len == 0) return null;
    if (toks.len == 1) {
        if (eqlIgnoreCase(toks[0], "none")) return "none";
        if (isIntrinsicLength(toks[0])) { const t0 = toks[0]; return t0; }
        return null;
    }
    if (toks.len == 2) {
        if (eqlIgnoreCase(toks[0], "auto")) {
            if (eqlIgnoreCase(toks[1], "none")) return "auto none";
            if (isIntrinsicLength(toks[1])) return std.fmt.allocPrint(alloc, "auto {s}", .{ toks[1] }) catch null;
        }
        return null;
    }
    return null;
}

pub fn parseContainIntrinsicSize(alloc: std.mem.Allocator, str: []const u8): ([2][]const u8)? {
    const toks = splitCssTokens(alloc, trimCss(str));
    if (toks.len == 0) return null;
    if (toks.len == 1) {
        const it = parseSingleIntrinsic(alloc, toks[0..1]) ?? return null;
        const p: [2][]const u8 = [ it, it ];
        return p;
    }
    if (toks.len == 2) {
        if (eqlIgnoreCase(toks[0], "auto")) {
            const it = parseSingleIntrinsic(alloc, toks[0..2]) ?? return null;
            const p: [2][]const u8 = [ it, it ];
            return p;
        }
        const it1 = parseSingleIntrinsic(alloc, toks[0..1]) ?? return null;
        const it2 = parseSingleIntrinsic(alloc, toks[1..2]) ?? return null;
        const p: [2][]const u8 = [ it1, it2 ];
        return p;
    }
    if (toks.len == 3) {
        if (eqlIgnoreCase(toks[0], "auto")) {
            const it1 = parseSingleIntrinsic(alloc, toks[0..2]) ?? return null;
            const it2 = parseSingleIntrinsic(alloc, toks[2..3]) ?? return null;
            const p: [2][]const u8 = [ it1, it2 ];
            return p;
        } else if (eqlIgnoreCase(toks[1], "auto")) {
            const it1 = parseSingleIntrinsic(alloc, toks[0..1]) ?? return null;
            const it2 = parseSingleIntrinsic(alloc, toks[1..3]) ?? return null;
            const p: [2][]const u8 = [ it1, it2 ];
            return p;
        }
        return null;
    }
    if (toks.len == 4) {
        if (eqlIgnoreCase(toks[0], "auto") && eqlIgnoreCase(toks[2], "auto")) {
            const it1 = parseSingleIntrinsic(alloc, toks[0..2]) ?? return null;
            const it2 = parseSingleIntrinsic(alloc, toks[2..4]) ?? return null;
            const p: [2][]const u8 = [ it1, it2 ];
            return p;
        }
        return null;
    }
    return null;
}

pub fn parseNormalizeImageSet(nctx: NormCtx, raw: []const u8): ([]const u8)? {
    const s = trimCss(raw);
    let body_start: usize = 0;
    if (startsWithIgnoreCase(s, "image-set(")) body_start = 10
    else if (startsWithIgnoreCase(s, "-webkit-image-set(")) body_start = 18
    else return null;
    if (s.len == 0 || s[s.len - 1] != ')') return null;
    const inner_raw = trimCss(s[body_start .. s.len - 1]);
    if (inner_raw.len == 0) return null;
    const items = splitTopLevelComma(nctx.alloc, inner_raw);
    if (items.len == 0) return null;

    let out_items = ManagedVec<[]const u8>.init(nctx.alloc);
    for (it_raw of items) {
        const it = trimCss(it_raw);
        if (it.len == 0) return null;
        const toks = splitCssTokens(nctx.alloc, it);
        if (toks.len < 1 || toks.len > 3) return null;
        const img_tk = toks[0];
        let img_norm: []const u8 = "";
        if (img_tk.len >= 2 && ((img_tk[0] == '"' && img_tk[img_tk.len - 1] == '"') || (img_tk[0] == '\'' && img_tk[img_tk.len - 1] == '\''))) {
            img_norm = std.fmt.allocPrint(nctx.alloc, "url(\"{s}\")", .{ img_tk[1 .. img_tk.len - 1] }) catch return null;
        } else if (startsWithIgnoreCase(img_tk, "url(") && img_tk[img_tk.len - 1] == ')') {
            let u_in = trimCss(img_tk[4 .. img_tk.len - 1]);
            if (u_in.len >= 2 && ((u_in[0] == '"' && u_in[u_in.len - 1] == '"') || (u_in[0] == '\'' && u_in[u_in.len - 1] == '\''))) {
                u_in = trimCss(u_in[1 .. u_in.len - 1]);
            }
            img_norm = std.fmt.allocPrint(nctx.alloc, "url(\"{s}\")", .{ u_in }) catch return null;
        } else if (startsWithIgnoreCase(img_tk, "linear-gradient(") || startsWithIgnoreCase(img_tk, "radial-gradient(") ||
            startsWithIgnoreCase(img_tk, "conic-gradient(") || startsWithIgnoreCase(img_tk, "repeating-linear-gradient(") ||
            startsWithIgnoreCase(img_tk, "repeating-radial-gradient(") || startsWithIgnoreCase(img_tk, "repeating-conic-gradient(")) {
            img_norm = img_tk;
        } else if (startsWithIgnoreCase(img_tk, "image(") && img_tk[img_tk.len - 1] == ')') {
            const im_in = trimCss(img_tk[6 .. img_tk.len - 1]);
            if (im_in.len == 0 || !callIsValidColor(nctx, im_in)) return null;
            img_norm = img_tk;
        } else {
            return null;
        }

        let res_norm: []const u8 = "";
        let type_norm: []const u8 = "";
        let ti: usize = 1;
        while (ti < toks.len) : (ti += 1) {
            const tkl = toLowerAlloc(nctx.alloc, toks[ti]);
            if (endsWithIgnoreCase(tkl, "x") || endsWithIgnoreCase(tkl, "dppx") || endsWithIgnoreCase(tkl, "dpi") || endsWithIgnoreCase(tkl, "dpcm")) {
                if (pn := parseNumberPrefix(tkl)) {
                    const u = tkl[pn.end..];
                    if (std.mem.eql(u8, u, "x") || std.mem.eql(u8, u, "dppx") || std.mem.eql(u8, u, "dpi") || std.mem.eql(u8, u, "dpcm")) {
                        if (res_norm.len > 0) return null;
                        res_norm = tkl;
                        continue;
                    }
                }
            }
            if (isCalcMinMaxClampPrefix(tkl)) {
                if (res_norm.len > 0) return null;
                res_norm = canonicalizeCalcToken(nctx.alloc, toks[ti]);
                continue;
            }
            if (startsWithIgnoreCase(toks[ti], "type(") && toks[ti][toks[ti].len - 1] == ')') {
                if (type_norm.len > 0) return null;
                const t_in = trimCss(toks[ti][5 .. toks[ti].len - 1]);
                if (t_in.len >= 2 && ((t_in[0] == '"' && t_in[t_in.len - 1] == '"') || (t_in[0] == '\'' && t_in[t_in.len - 1] == '\''))) {
                    type_norm = std.fmt.allocPrint(nctx.alloc, "type(\"{s}\")", .{ t_in[1 .. t_in.len - 1] }) catch return null;
                    continue;
                }
                return null;
            }
            return null;
        }
        let parts = ManagedVec<[]const u8>.init(nctx.alloc);
        parts.push(img_norm) catch {};
        parts.push(if (res_norm.len > 0) res_norm else "1x") catch {};
        if (type_norm.len > 0) parts.push(type_norm) catch {};
        out_items.push(joinSlices(nctx.alloc, parts.items, " ")) catch {};
    }
    return std.fmt.allocPrint(nctx.alloc, "image-set({s})", .{ joinSlices(nctx.alloc, out_items.items, ", ") }) catch null;
}

pub fn isFontStretchKw(t: []const u8): bool {
    const kws: [8][]const u8 = [
        "ultra-condensed", "extra-condensed", "condensed", "semi-condensed",
        "semi-expanded", "expanded", "extra-expanded", "ultra-expanded",
    ];
    for (kw of kws) if (eqlIgnoreCase(t, kw)) return true;
    return false;
}

fn isFontSizeKw(t: []const u8): bool {
    const kws: [10][]const u8 = [
        "xx-small", "x-small", "small", "medium", "large", "x-large", "xx-large", "xxx-large", "smaller", "larger",
    ];
    for (kw of kws) if (eqlIgnoreCase(t, kw)) return true;
    return false;
}

fn isFontLenPctTok(t: []const u8): bool {
    if (isCalcMinMaxClampPrefix(t)) return true;
    if (std.mem.eql(u8, t, "0") || std.mem.eql(u8, t, "+0")) return true;
    let s = t;
    if (s.len > 0 && s[0] == '+') s = s[1..];
    const pn = parseNumberPrefix(s) ?? return false;
    return s[pn.end..].len > 0;
}

pub fn parseObliqueAngleDeg(t: []const u8): f64? {
    const pn = parseNumberPrefix(t) ?? return null;
    const u = t[pn.end..];
    if (eqlIgnoreCase(u, "deg")) return pn.val;
    if (eqlIgnoreCase(u, "turn")) return pn.val * 360.0;
    if (eqlIgnoreCase(u, "grad")) return pn.val * 0.9;
    if (eqlIgnoreCase(u, "rad")) return pn.val * 180.0 / std.math.pi;
    return null;
}

pub fn parseAndNormalizeFontShorthand(nctx: NormCtx, trimmed: []const u8): ([]const u8)? {
    const low = toLowerAlloc(nctx.alloc, trimmed);
    if (hasWordPrefixCI(low, "var(")) return trimmed;
    const sys_fonts: [6][]const u8 = [ "caption", "icon", "menu", "message-box", "small-caption", "status-bar" ];
    for (sf of sys_fonts) if (std.mem.eql(u8, low, sf)) return sf;

    let toks = ManagedVec<[]const u8>.init(nctx.alloc);
    let cur = OwnedBytes.init(nctx.alloc);
    let d: i32 = 0;
    let q: u8 = 0;
    let i: usize = 0;
    while (i < trimmed.len) : (i += 1) {
        const ch = trimmed[i];
        if (q != 0) {
            cur.appendByte(ch) catch {};
            if (ch == '\\' && i + 1 < trimmed.len) { i += 1; cur.appendByte(trimmed[i]) catch {}; }
            else if (ch == q) q = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { q = ch; cur.appendByte(ch) catch {}; continue; }
        if (ch == '(') { d += 1; cur.appendByte(ch) catch {}; continue; }
        if (ch == ')' && d > 0) { d -= 1; cur.appendByte(ch) catch {}; continue; }
        if (d == 0 && isCssWs(ch)) {
            if (cur.items.len > 0) toks.push(cur.toOwnedSlice() catch &.{}) catch {};
            continue;
        }
        if (d == 0 && ch == '/') {
            if (cur.items.len > 0) toks.push(cur.toOwnedSlice() catch &.{}) catch {};
            toks.push("/") catch {};
            continue;
        }
        cur.appendByte(ch) catch {};
    }
    if (cur.items.len > 0) toks.push(cur.toOwnedSlice() catch &.{}) catch {};
    if (q != 0 || d != 0 || toks.items.len < 2) return null;

    let idx: usize = 0;
    let style_val: []const u8 = "";
    let variant_val: []const u8 = "";
    let weight_val: []const u8 = "";
    let stretch_val: []const u8 = "";
    let has_style = false;
    let has_variant = false;
    let has_weight = false;
    let has_stretch = false;
    let normal_count: i32 = 0;
    while (idx < toks.items.len) {
        const t = toks.items[idx];
        const tl = toLowerAlloc(nctx.alloc, t);
        if (std.mem.eql(u8, tl, "normal")) {
            normal_count += 1;
            const total = (if (has_style) @as(i32, 1) else 0) + (if (has_variant) @as(i32, 1) else 0) + (if (has_weight) @as(i32, 1) else 0) + (if (has_stretch) @as(i32, 1) else 0) + normal_count;
            if (total > 4) return null;
            idx += 1;
            continue;
        }
        if (std.mem.eql(u8, tl, "italic") || std.mem.eql(u8, tl, "oblique")) {
            if (has_style) return null;
            has_style = true;
            style_val = tl;
            idx += 1;
            if (std.mem.eql(u8, tl, "oblique") && idx < toks.items.len) {
                if (adeg := parseObliqueAngleDeg(toks.items[idx])) {
                    if (adeg < -90.0 || adeg > 90.0) return null;
                    if (adeg == 0.0) style_val = "normal"
                    else style_val = std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ style_val, toLowerAlloc(nctx.alloc, toks.items[idx]) }) catch style_val;
                    idx += 1;
                }
            }
            continue;
        }
        if (std.mem.eql(u8, tl, "small-caps")) {
            if (has_variant) return null;
            has_variant = true;
            variant_val = "small-caps";
            idx += 1;
            continue;
        }
        let is_wt = std.mem.eql(u8, tl, "bold") || std.mem.eql(u8, tl, "bolder") || std.mem.eql(u8, tl, "lighter");
        if (!is_wt) {
            if (nv := parseFullNumber(tl)) {
                if (nv >= 1.0 && nv <= 1000.0 && tl[0] != '+' && tl[0] != '-') is_wt = true;
            }
        }
        if (!is_wt && isCalcMinMaxClampPrefix(tl)) {
            if (callIsValidCssValue(nctx, "font-weight", t)) is_wt = true;
        }
        if (is_wt) {
            if (has_weight) return null;
            has_weight = true;
            weight_val = if (isCalcMinMaxClampPrefix(tl)) canonicalizeCalcToken(nctx.alloc, t) else tl;
            idx += 1;
            continue;
        }
        if (isFontStretchKw(tl)) {
            if (has_stretch) return null;
            has_stretch = true;
            stretch_val = tl;
            idx += 1;
            continue;
        }
        break;
    }

    const total = (if (has_style) @as(i32, 1) else 0) + (if (has_variant) @as(i32, 1) else 0) + (if (has_weight) @as(i32, 1) else 0) + (if (has_stretch) @as(i32, 1) else 0) + normal_count;
    if (total > 4) return null;
    if (idx >= toks.items.len || (!isFontSizeKw(toks.items[idx]) && !isFontLenPctTok(toks.items[idx]))) return null;
    const size_tok = toks.items[idx];
    idx += 1;
    let lh_tok: []const u8 = "";
    if (idx < toks.items.len && std.mem.eql(u8, toks.items[idx], "/")) {
        idx += 1;
        if (idx >= toks.items.len) return null;
        const raw_lh = toks.items[idx];
        let is_lh = eqlIgnoreCase(raw_lh, "normal") || isFontLenPctTok(raw_lh);
        if (!is_lh) {
            if (nv := parseFullNumber(raw_lh)) if (nv >= 0.0) { is_lh = true; }
        }
        if (!is_lh) return null;
        idx += 1;
        if (!eqlIgnoreCase(raw_lh, "normal")) lh_tok = raw_lh;
    }
    if (idx >= toks.items.len) return null;
    for (tk of toks.items[idx..]) if (std.mem.eql(u8, tk, "/")) return null;
    const fam_str = joinSlices(nctx.alloc, toks.items[idx..], " ");
    if (!callIsValidCssValue(nctx, "font-family", fam_str)) return null;
    let out = ManagedVec<[]const u8>.init(nctx.alloc);
    if (style_val.len > 0) out.push(style_val) catch {};
    if (variant_val.len > 0) out.push(variant_val) catch {};
    if (weight_val.len > 0) out.push(weight_val) catch {};
    if (stretch_val.len > 0) out.push(stretch_val) catch {};
    out.push(if (startsWithIgnoreCase(size_tok, "calc(")) canonicalizeCalcToken(nctx.alloc, size_tok) else toLowerAlloc(nctx.alloc, size_tok)) catch {};
    if (lh_tok.len > 0) {
        out.push("/") catch {};
        out.push(if (startsWithIgnoreCase(lh_tok, "calc(")) canonicalizeCalcToken(nctx.alloc, lh_tok) else toLowerAlloc(nctx.alloc, lh_tok)) catch {};
    }
    for (tk of toks.items[idx..]) {
        if (tk.len >= 2 && ((tk[0] == '"' && tk[tk.len - 1] == '"') || (tk[0] == '\'' && tk[tk.len - 1] == '\''))) {
            out.push(escapeCssQuotedInner(nctx.alloc, tk[1 .. tk.len - 1])) catch {};
        } else {
            out.push(tk) catch {};
        }
    }
    return joinSlices(nctx.alloc, out.items, " ");
}
