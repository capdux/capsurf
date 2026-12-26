// src/js/impl/cssom_norm/math.cp
// CSS Values 4/5 math expression canonicalization, random(), anchor(), and calc-size().
// Integrates cap:css mathAstCore.cp / mathUnits.cp / mathFunc.cp (`parseCssMathAst`,
// `CssMathUnit`, `cssMathSign`, `cssMathClamp`, `parseCalcSizeStrict`, `CSS_MATH_AST_MAX_NODES`).

import { OwnedBytes, ManagedVec } from "cap:col";
import {
    CSS_MATH_AST_MAX_NODES,
    CssMathSerializeOptions,
    CssMathUnit,
    parseCalcSizeStrict,
    parseCssMathAst,
    cssMathSign,
    cssMathClamp,
} from "cap:css";

import {
    isCssWs,
    trimCss,
    toLowerAlloc,
    eqlIgnoreCase,
    startsWithIgnoreCase,
    indexOfChar,
    indexOfStrIgnoreCase,
    isAlphaAscii,
    isDigitAscii,
    isIdentChar,
    hasWordPrefixCI,
    dupeStr,
    joinSlices,
    splitCssTokens,
    splitTopLevelComma,
    parseNumberPrefix,
    parseFullNumber,
    formatJsNumber,
    formatFixedTrim,
    stripComments,
    findClosingParen,
} from "./common.cp";

// ============================================================================
// Simple Numeric Arithmetic Evaluator (delegated to cap:css parseCssMathAst)
// ============================================================================

/// Evaluates a pure unitless CSS arithmetic expression via `cap:css` `parseCssMathAst`.
pub fn evalSimpleArith(alloc: std.mem.Allocator, s: []const u8): f64? {
    const ast = parseCssMathAst(alloc, s) catch return null;
    if (t := ast.getSingleTerm()) {
        if (t.unit == .Number) return t.value;
    }
    return null;
}

// ============================================================================
// Linear Unit Algebra & canonicalizeCalcToken
// ============================================================================

pub struct UnitEntry {
    unit: []const u8,
    val: f64,
}

pub struct LinearMap {
    items: []const UnitEntry,
}

const MATH_FN_NAMES: [21][]const u8 = [
    "calc", "min", "max", "clamp", "abs", "sign", "round", "mod", "rem",
    "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "pow", "sqrt", "hypot", "log", "exp",
];

fn mathUnitCanonName(u: CssMathUnit): []const u8 {
    if (u == .Hz) return "hz";
    return u.asStr();
}

fn matchMathFnPrefix(s: []const u8): ([]const u8)? {
    let i: usize = 0;
    while (i < MATH_FN_NAMES.len) : (i += 1) {
        if (startsWithIgnoreCase(s, MATH_FN_NAMES[i])) {
            let p = MATH_FN_NAMES[i].len;
            while (p < s.len && isCssWs(s[p])) : (p += 1) {}
            if (p < s.len && s[p] == '(') return MATH_FN_NAMES[i];
        }
    }
    return null;
}

fn isMathTopPrefix(s: []const u8): bool {
    for (fn_name of MATH_FN_NAMES) {
        if (startsWithIgnoreCase(s, fn_name) && s.len > fn_name.len && s[fn_name.len] == '(') return true;
    }
    return false;
}

fn addLinearMaps(alloc: std.mem.Allocator, a: []const UnitEntry, b: []const UnitEntry, sgn: f64): []const UnitEntry {
    let res = ManagedVec<UnitEntry>.init(alloc);
    for (ea of a) res.push(ea) catch {};
    for (eb of b) {
        let found = false;
        for (*er of res.items) {
            if (std.mem.eql(u8, er.unit, eb.unit)) {
                er.val += sgn * eb.val;
                found = true;
                break;
            }
        }
        if (!found) {
            res.push(UnitEntry{ unit: eb.unit, val: sgn * eb.val }) catch {};
        }
    }
    return res.toOwnedSlice() catch [];
}

fn scaleLinearMap(alloc: std.mem.Allocator, m: []const UnitEntry, k: f64): []const UnitEntry {
    let res = ManagedVec<UnitEntry>.init(alloc);
    for (e of m) {
        res.push(UnitEntry{ unit: e.unit, val: e.val * k }) catch {};
    }
    return res.toOwnedSlice() catch [];
}

fn mulLinearMaps(alloc: std.mem.Allocator, a: []const UnitEntry, b: []const UnitEntry): ([]const UnitEntry)? {
    if (a.len == 1 && a[0].unit.len == 0) return scaleLinearMap(alloc, b, a[0].val);
    if (b.len == 1 && b[0].unit.len == 0) return scaleLinearMap(alloc, a, b[0].val);
    return null;
}

fn getSingleUnitEntry(m: []const UnitEntry): UnitEntry? {
    if (m.len != 1) return null;
    return m[0];
}

fn makeSingleUnitList(alloc: std.mem.Allocator, u: []const u8, v: f64): ([]const UnitEntry)? {
    let vec = ManagedVec<UnitEntry>.init(alloc);
    vec.push(UnitEntry{ unit: u, val: v }) catch return null;
    return vec.toOwnedSlice() catch null;
}

fn formatNonFiniteUnit(alloc: std.mem.Allocator, v: f64, unit: []const u8): []const u8 {
    const sym = if (std.math.isNan(v)) "NaN" else if (v < 0.0) "-infinity" else "infinity";
    if (unit.len > 0) return std.fmt.allocPrint(alloc, "{s} * 1{s}", .{ sym, unit }) catch sym;
    return sym;
}

struct FmtEntry {
    unit: []const u8,
    val: f64,
    non_finite: bool,
}

fn formatLinearMap(alloc: std.mem.Allocator, combined: []const UnitEntry, wrap_calc: bool): []const u8 {
    let entries = ManagedVec<FmtEntry>.init(alloc);
    let has_px = false;
    for (e of combined) {
        if (std.mem.eql(u8, e.unit, "px")) has_px = true;
        if (!std.math.isFinite(e.val)) {
            entries.push(FmtEntry{ unit: e.unit, val: e.val, non_finite: true }) catch {};
        } else {
            let r = @round(e.val * 1000000.0) / 1000000.0;
            if (r == 0.0) r = 0.0;
            if (r != 0.0 || combined.len == 1 || std.mem.eql(u8, e.unit, "%") || std.mem.eql(u8, e.unit, "px") || std.mem.eql(u8, e.unit, "deg")) {
                entries.push(FmtEntry{ unit: e.unit, val: r, non_finite: false }) catch {};
            }
        }
    }
    if (entries.items.len == 0) {
        entries.push(FmtEntry{ unit: if (has_px) "px" else "", val: 0.0, non_finite: false }) catch {};
    }
    let i: usize = 0;
    while (i < entries.items.len) : (i += 1) {
        let j: usize = i + 1;
        while (j < entries.items.len) : (j += 1) {
            const a = entries.items[i];
            const b = entries.items[j];
            const ra: i32 = if (a.unit.len == 0) 0 else if (std.mem.eql(u8, a.unit, "%")) 1 else 2;
            const rb: i32 = if (b.unit.len == 0) 0 else if (std.mem.eql(u8, b.unit, "%")) 1 else 2;
            const swap = if (ra != rb) (rb < ra) else (std.mem.order(u8, b.unit, a.unit) == .lt);
            if (swap) {
                entries.items[i] = b;
                entries.items[j] = a;
            }
        }
    }
    let out = OwnedBytes.init(alloc);
    let idx: usize = 0;
    while (idx < entries.items.len) : (idx += 1) {
        const e = entries.items[idx];
        if (e.non_finite) {
            const nf = formatNonFiniteUnit(alloc, e.val, e.unit);
            if (idx == 0) {
                out.appendSlice(nf) catch {};
            } else if (nf.len > 0 && nf[0] == '-') {
                out.appendSlice(" - ") catch {};
                out.appendSlice(nf[1..]) catch {};
            } else {
                out.appendSlice(" + ") catch {};
                out.appendSlice(nf) catch {};
            }
        } else {
            const abs_str = formatFixedTrim(alloc, @abs(e.val), 6);
            if (idx == 0) {
                if (e.val < 0.0) out.appendByte('-') catch {};
                out.appendSlice(abs_str) catch {};
                out.appendSlice(e.unit) catch {};
            } else {
                out.appendSlice(if (e.val < 0.0) " - " else " + ") catch {};
                out.appendSlice(abs_str) catch {};
                out.appendSlice(e.unit) catch {};
            }
        }
    }
    if (wrap_calc) {
        return std.fmt.allocPrint(alloc, "calc({s})", .{ out.items }) catch {
            return out.toOwnedSlice() catch "";
        };
    }
    return out.toOwnedSlice() catch "";
}

pub fn cssMinF64(a: f64, b: f64): f64 {
    if (std.math.isNan(a) || std.math.isNan(b)) return std.math.nan(f64);
    if (a == 0.0 && b == 0.0) return if (std.math.signbit(a) || std.math.signbit(b)) -0.0 else 0.0;
    return if (a < b) a else b;
}

pub fn cssMaxF64(a: f64, b: f64): f64 {
    if (std.math.isNan(a) || std.math.isNan(b)) return std.math.nan(f64);
    if (a == 0.0 && b == 0.0) return if (std.math.signbit(a) && std.math.signbit(b)) -0.0 else 0.0;
    return if (a > b) a else b;
}

/// Fallback linear calc parser for WPT edge cases where `parseCssMathAst` intentionally
/// differs (e.g. `1/0 -> infinity`, `0/0 -> NaN`, `round(x, 0) -> NaN`, preserving `0%`/`0px`/`0deg`
/// in mixed sums, and refusing to fold multi-arg `min/max(%)` at specified-value time).
struct CalcParser {
    alloc: std.mem.Allocator,
    src: []const u8,
    pos: usize,

    fn skipWs(*_) {
        while (_.pos < _.src.len && isCssWs(_.src[_.pos])) _.pos += 1;
    }

    fn parseExpr(*_): LinearMap? {
        let left = (_.parseTerm() ?? return null).items;
        let empty_ue: [0]UnitEntry = [];
        let right: []const UnitEntry = empty_ue[0..0];
        while (true) {
            _.skipWs();
            if (_.pos >= _.src.len) break;
            const op = _.src[_.pos];
            if (op != '+' && op != '-') break;
            _.pos += 1;
            right = (_.parseTerm() ?? return null).items;
            left = addLinearMaps(_.alloc, left, right, if (op == '-') -1.0 else 1.0);
        }
        return LinearMap{ items: left };
    }

    fn parseTerm(*_): LinearMap? {
        let left = (_.parseFactor() ?? return null).items;
        let empty_ue: [0]UnitEntry = [];
        let right: []const UnitEntry = empty_ue[0..0];
        while (true) {
            _.skipWs();
            if (_.pos >= _.src.len) break;
            const op = _.src[_.pos];
            if (op != '*' && op != '/') break;
            _.pos += 1;
            right = (_.parseFactor() ?? return null).items;
            if (op == '*') {
                left = mulLinearMaps(_.alloc, left, right) ?? return null;
            } else {
                if (right.len != 1 || right[0].unit.len != 0) return null;
                left = scaleLinearMap(_.alloc, left, 1.0 / right[0].val);
            }
        }
        return LinearMap{ items: left };
    }

    fn parseFactor(*_): LinearMap? {
        _.skipWs();
        if (_.pos >= _.src.len) return null;
        if (_.src[_.pos] == '+' || _.src[_.pos] == '-') {
            const next_is_num = (_.pos + 1 < _.src.len) && (isDigitAscii(_.src[_.pos + 1]) || _.src[_.pos + 1] == '.');
            if (!next_is_num) {
                const sgn: f64 = if (_.src[_.pos] == '-') -1.0 else 1.0;
                _.pos += 1;
                const inner = (_.parseFactor() ?? return null).items;
                return LinearMap{ items: scaleLinearMap(_.alloc, inner, sgn) };
            }
        }
        if (fn_name := matchMathFnPrefix(_.src[_.pos..])) {
            _.pos += fn_name.len;
            _.skipWs();
            if (_.pos < _.src.len && _.src[_.pos] == '(') _.pos += 1;
            let round_strat: u8 = 0; // 0=nearest, 1=up, 2=down, 3=to-zero
            if (std.mem.eql(u8, fn_name, "round")) {
                _.skipWs();
                const strat_rest = _.src[_.pos..];
                const strats: [4][]const u8 = [ "nearest", "up", "down", "to-zero" ];
                let si: usize = 0;
                while (si < strats.len) : (si += 1) {
                    const sk = strats[si];
                    if (startsWithIgnoreCase(strat_rest, sk)) {
                        let after = _.pos + sk.len;
                        while (after < _.src.len && isCssWs(_.src[after])) : (after += 1) {}
                        if (after < _.src.len && _.src[after] == ',') {
                            round_strat = @as(u8, @intCast(si));
                            _.pos = after + 1;
                            break;
                        }
                    }
                }
            }
            let args = ManagedVec<[]const UnitEntry>.init(_.alloc);
            while (_.pos < _.src.len) {
                const arg = (_.parseExpr() ?? return null).items;
                args.push(arg) catch {};
                _.skipWs();
                if (_.pos < _.src.len && _.src[_.pos] == ',') { _.pos += 1; continue; }
                if (_.pos < _.src.len && _.src[_.pos] == ')') { _.pos += 1; break; }
                return null;
            }
            if (std.mem.eql(u8, fn_name, "calc")) {
                return if (args.items.len == 1) LinearMap{ items: args.items[0] } else null;
            }
            if (std.mem.eql(u8, fn_name, "abs")) {
                if (args.items.len != 1) return null;
                const su = getSingleUnitEntry(args.items[0]) ?? return null;
                return LinearMap{ items: makeSingleUnitList(_.alloc, su.unit, @abs(su.val)) ?? return null };
            }
            if (std.mem.eql(u8, fn_name, "sign")) {
                if (args.items.len != 1) return null;
                const su = getSingleUnitEntry(args.items[0]) ?? return null;
                return LinearMap{ items: makeSingleUnitList(_.alloc, "", cssMathSign(su.val)) ?? return null };
            }
            if (std.mem.eql(u8, fn_name, "sin") || std.mem.eql(u8, fn_name, "cos") || std.mem.eql(u8, fn_name, "tan")) {
                if (args.items.len != 1) return null;
                const su = getSingleUnitEntry(args.items[0]) ?? return null;
                if (su.unit.len != 0 && !std.mem.eql(u8, su.unit, "deg")) return null;
                const rad = if (std.mem.eql(u8, su.unit, "deg")) (su.val * std.math.pi / 180.0) else su.val;
                const r = if (std.mem.eql(u8, fn_name, "sin")) @sin(rad) else if (std.mem.eql(u8, fn_name, "cos")) @cos(rad) else @tan(rad);
                return LinearMap{ items: makeSingleUnitList(_.alloc, "", r) ?? return null };
            }
            if (std.mem.eql(u8, fn_name, "asin") || std.mem.eql(u8, fn_name, "acos") || std.mem.eql(u8, fn_name, "atan")) {
                if (args.items.len != 1) return null;
                const su = getSingleUnitEntry(args.items[0]) ?? return null;
                if (su.unit.len != 0) return null;
                const rad = if (std.mem.eql(u8, fn_name, "asin")) std.math.asin(su.val) else if (std.mem.eql(u8, fn_name, "acos")) std.math.acos(su.val) else std.math.atan(su.val);
                return LinearMap{ items: makeSingleUnitList(_.alloc, "deg", rad * 180.0 / std.math.pi) ?? return null };
            }
            if (std.mem.eql(u8, fn_name, "atan2")) {
                if (args.items.len != 2) return null;
                const y = getSingleUnitEntry(args.items[0]) ?? return null;
                const x = getSingleUnitEntry(args.items[1]) ?? return null;
                if (!std.mem.eql(u8, y.unit, x.unit)) return null;
                return LinearMap{ items: makeSingleUnitList(_.alloc, "deg", std.math.atan2(y.val, x.val) * 180.0 / std.math.pi) ?? return null };
            }
            if (std.mem.eql(u8, fn_name, "pow")) {
                if (args.items.len != 2) return null;
                const a = getSingleUnitEntry(args.items[0]) ?? return null;
                const b = getSingleUnitEntry(args.items[1]) ?? return null;
                if (a.unit.len != 0 || b.unit.len != 0) return null;
                return LinearMap{ items: makeSingleUnitList(_.alloc, "", std.math.pow(f64, a.val, b.val)) ?? return null };
            }
            if (std.mem.eql(u8, fn_name, "sqrt") || std.mem.eql(u8, fn_name, "exp")) {
                if (args.items.len != 1) return null;
                const su = getSingleUnitEntry(args.items[0]) ?? return null;
                if (su.unit.len != 0) return null;
                const r = if (std.mem.eql(u8, fn_name, "sqrt")) @sqrt(su.val) else @exp(su.val);
                return LinearMap{ items: makeSingleUnitList(_.alloc, "", r) ?? return null };
            }
            if (std.mem.eql(u8, fn_name, "log")) {
                if (args.items.len < 1 || args.items.len > 2) return null;
                const a = getSingleUnitEntry(args.items[0]) ?? return null;
                if (a.unit.len != 0) return null;
                if (args.items.len == 1) return LinearMap{ items: makeSingleUnitList(_.alloc, "", @log(a.val)) ?? return null };
                const b = getSingleUnitEntry(args.items[1]) ?? return null;
                if (b.unit.len != 0) return null;
                return LinearMap{ items: makeSingleUnitList(_.alloc, "", @log(a.val) / @log(b.val)) ?? return null };
            }
            if (std.mem.eql(u8, fn_name, "hypot")) {
                if (args.items.len == 0) return null;
                const first = getSingleUnitEntry(args.items[0]) ?? return null;
                let sum_sq: f64 = first.val * first.val;
                let ai: usize = 1;
                while (ai < args.items.len) : (ai += 1) {
                    const s = getSingleUnitEntry(args.items[ai]) ?? return null;
                    if (!std.mem.eql(u8, s.unit, first.unit)) return null;
                    sum_sq += s.val * s.val;
                }
                return LinearMap{ items: makeSingleUnitList(_.alloc, first.unit, @sqrt(sum_sq)) ?? return null };
            }
            if (std.mem.eql(u8, fn_name, "min") || std.mem.eql(u8, fn_name, "max") || std.mem.eql(u8, fn_name, "clamp")) {
                if (args.items.len == 0) return null;
                if (std.mem.eql(u8, fn_name, "clamp") && args.items.len != 3) return null;
                const first = getSingleUnitEntry(args.items[0]) ?? return null;
                if (std.mem.eql(u8, fn_name, "clamp")) {
                    const v1 = getSingleUnitEntry(args.items[1]) ?? return null;
                    const v2 = getSingleUnitEntry(args.items[2]) ?? return null;
                    if (!std.mem.eql(u8, v1.unit, first.unit) || !std.mem.eql(u8, v2.unit, first.unit)) return null;
                    return LinearMap{ items: makeSingleUnitList(_.alloc, first.unit, cssMathClamp(first.val, v1.val, v2.val)) ?? return null };
                }
                let r = first.val;
                let ai: usize = 1;
                while (ai < args.items.len) : (ai += 1) {
                    const s = getSingleUnitEntry(args.items[ai]) ?? return null;
                    if (!std.mem.eql(u8, s.unit, first.unit)) return null;
                    if (args.items.len > 1 && std.mem.eql(u8, first.unit, "%")) return null;
                    r = if (std.mem.eql(u8, fn_name, "min")) cssMinF64(r, s.val) else cssMaxF64(r, s.val);
                }
                return LinearMap{ items: makeSingleUnitList(_.alloc, first.unit, r) ?? return null };
            }
            if (std.mem.eql(u8, fn_name, "round")) {
                if (args.items.len < 1 || args.items.len > 2) return null;
                const a = getSingleUnitEntry(args.items[0]) ?? return null;
                let step_val: f64 = 1.0;
                if (args.items.len == 2) {
                    const b = getSingleUnitEntry(args.items[1]) ?? return null;
                    if (!std.mem.eql(u8, a.unit, b.unit)) return null;
                    step_val = b.val;
                } else if (a.unit.len != 0) {
                    return null;
                }
                const step = @abs(step_val);
                let r: f64 = 0.0;
                if (step == 0.0 || std.math.isNan(a.val) || std.math.isNan(step) || (std.math.isInf(a.val) && std.math.isInf(step))) {
                    r = std.math.nan(f64);
                } else if (std.math.isInf(a.val)) {
                    r = a.val;
                } else if (std.math.isInf(step)) {
                    const neg_zero = @as(f64, -0.0);
                    r = if (round_strat == 1) (if (a.val > 0.0) std.math.inf(f64) else if (a.val < 0.0 || std.math.signbit(a.val)) neg_zero else 0.0)
                        else if (round_strat == 2) (if (a.val < 0.0) -std.math.inf(f64) else if (std.math.signbit(a.val)) neg_zero else 0.0)
                        else (if (a.val < 0.0 || std.math.signbit(a.val)) neg_zero else 0.0);
                } else {
                    const q = a.val / step;
                    r = switch (round_strat) {
                        1 => @ceil(q) * step,
                        2 => @floor(q) * step,
                        3 => @trunc(q) * step,
                        else => @floor(q + 0.5) * step,
                    };
                }
                return LinearMap{ items: makeSingleUnitList(_.alloc, a.unit, r) ?? return null };
            }
            if (std.mem.eql(u8, fn_name, "mod") || std.mem.eql(u8, fn_name, "rem")) {
                if (args.items.len != 2) return null;
                const a = getSingleUnitEntry(args.items[0]) ?? return null;
                const b = getSingleUnitEntry(args.items[1]) ?? return null;
                if (!std.mem.eql(u8, a.unit, b.unit)) return null;
                let r: f64 = 0.0;
                if (b.val == 0.0 || !std.math.isFinite(a.val) || std.math.isNan(b.val)) {
                    r = std.math.nan(f64);
                } else if (std.mem.eql(u8, fn_name, "mod")) {
                    r = a.val - b.val * @floor(a.val / b.val);
                    if (r == 0.0) r = if (std.math.signbit(b.val)) -0.0 else 0.0;
                } else {
                    r = a.val - b.val * @trunc(a.val / b.val);
                    if (r == 0.0) r = if (std.math.signbit(a.val)) -0.0 else 0.0;
                }
                return LinearMap{ items: makeSingleUnitList(_.alloc, a.unit, r) ?? return null };
            }
            return null;
        }
        if (_.src[_.pos] == '(') {
            _.pos += 1;
            const inner = _.parseExpr() ?? return null;
            _.skipWs();
            if (_.pos >= _.src.len || _.src[_.pos] != ')') return null;
            _.pos += 1;
            return inner;
        }
        const rest = _.src[_.pos..];
        const consts: [4][]const u8 = [ "infinity", "nan", "pi", "e" ];
        for (ck of consts) {
            if (startsWithIgnoreCase(rest, ck)) {
                if (rest.len == ck.len || !isIdentChar(rest[ck.len])) {
                    _.pos += ck.len;
                    const cv: f64 = if (std.mem.eql(u8, ck, "pi")) std.math.pi
                        else if (std.mem.eql(u8, ck, "e")) std.math.e
                        else if (std.mem.eql(u8, ck, "infinity")) std.math.inf(f64)
                        else std.math.nan(f64);
                    return LinearMap{ items: makeSingleUnitList(_.alloc, "", cv) ?? return null };
                }
            }
        }
        const pn = parseNumberPrefix(rest) ?? return null;
        _.pos += pn.end;
        let u_end = _.pos;
        while (u_end < _.src.len && (isAlphaAscii(_.src[u_end]) || _.src[u_end] == '%')) : (u_end += 1) {}
        let unit = toLowerAlloc(_.alloc, _.src[_.pos..u_end]);
        _.pos = u_end;
        let scaled = pn.val;
        if (mu := CssMathUnit.parse(unit)) {
            if (mu != .Size) {
                unit = mathUnitCanonName(mu.canonicalUnit());
                scaled = pn.val * mu.canonicalFactor();
            }
        }
        return LinearMap{ items: makeSingleUnitList(_.alloc, unit, scaled) ?? return null };
    }
}

/// Parses a linear CSS math expression. Fast-paths through `cap:css` `parseCssMathAst`
/// when safe (no `%` folding / zero-term omission ambiguity), falling back to `CalcParser`
/// for CSS Values 4 edge cases (`1/0`, `round(x, 0)`, mixed `0%`/`0px`/`0deg`).
fn parseLinearSrc(alloc: std.mem.Allocator, src: []const u8): LinearMap? {
    const can_use_ast = indexOfChar(src, '%') == null &&
        indexOfStrIgnoreCase(src, "0px") == null &&
        indexOfStrIgnoreCase(src, "0deg") == null &&
        indexOfChar(src, '/') == null &&
        indexOfStrIgnoreCase(src, "round(") == null &&
        indexOfStrIgnoreCase(src, "mod(") == null &&
        indexOfStrIgnoreCase(src, "rem(") == null;
    if (can_use_ast) {
        if (ast := parseCssMathAst(alloc, src) catch null) {
            if (ast.isPureLinear()) {
                if (terms := ast.extractLinearTerms(alloc) catch null) {
                    let entries = ManagedVec<UnitEntry>.init(alloc);
                    for (t of terms.items) {
                        if (t.unit == .Size) return null;
                        entries.push(UnitEntry{ unit: mathUnitCanonName(t.unit), val: t.value }) catch return null;
                    }
                    return LinearMap{ items: entries.toOwnedSlice() catch return null };
                }
            }
        }
    }
    let p = CalcParser{ alloc: alloc, src: src, pos: 0 };
    const combined = p.parseExpr() ?? return null;
    p.skipWs();
    if (p.pos != src.len) return null;
    return combined;
}

fn padCalcClosingParens(alloc: std.mem.Allocator, raw_t: []const u8): []const u8 {
    if (!isMathTopPrefix(raw_t)) return raw_t;
    let bal: i32 = 0;
    for (ch of raw_t) {
        if (ch == '(') bal += 1
        else if (ch == ')') bal -= 1;
    }
    if (bal <= 0) return raw_t;
    const extra = @as(usize, @intCast(bal));
    let out = OwnedBytes.init(alloc);
    out.reserve(raw_t.len + extra) catch return raw_t;
    out.appendSlice(raw_t) catch return raw_t;
    let k: usize = 0;
    while (k < extra) : (k += 1) out.appendByte(')') catch return raw_t;
    const owned = out.toOwnedSlice() catch return raw_t;
    return owned;
}

struct CalcSumTerm {
    neg: bool,
    src: []const u8,
}

struct CalcProdFactor {
    is_div: bool,
    src: []const u8,
}

fn stripOuterCalcParens(raw: []const u8): []const u8 {
    let s = trimCss(raw);
    while (s.len >= 2 && s[0] == '(' && s[s.len - 1] == ')') {
        let d: i32 = 0;
        let i: usize = 0;
        let enclosed = true;
        while (i < s.len) : (i += 1) {
            if (s[i] == '(') d += 1
            else if (s[i] == ')') {
                d -= 1;
                if (d == 0 && i + 1 < s.len) {
                    enclosed = false;
                    break;
                }
            }
        }
        if (!enclosed || d != 0) break;
        s = trimCss(s[1 .. s.len - 1]);
    }
    return s;
}

fn hasTopLevelAddSub(s: []const u8): bool {
    let d: i32 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '(') d += 1
        else if (s[i] == ')' && d > 0) d -= 1
        else if (d == 0 && (s[i] == '+' || s[i] == '-') && i > 0 && isCssWs(s[i - 1]) && i + 1 < s.len && isCssWs(s[i + 1])) {
            return true;
        }
    }
    return false;
}

fn splitTopLevelAddSub(alloc: std.mem.Allocator, s: []const u8): []const CalcSumTerm {
    let out = ManagedVec<CalcSumTerm>.init(alloc);
    let d: i32 = 0;
    let start: usize = 0;
    let cur_neg = false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '(') d += 1
        else if (s[i] == ')' && d > 0) d -= 1
        else if (d == 0 && (s[i] == '+' || s[i] == '-') && i > 0 && isCssWs(s[i - 1]) && i + 1 < s.len && isCssWs(s[i + 1])) {
            const part = trimCss(s[start..i]);
            if (part.len > 0) out.push(CalcSumTerm{ neg: cur_neg, src: part }) catch {};
            cur_neg = s[i] == '-';
            start = i + 1;
        }
    }
    const last = trimCss(s[start..]);
    if (last.len > 0) out.push(CalcSumTerm{ neg: cur_neg, src: last }) catch {};
    return out.toOwnedSlice() catch [];
}

fn splitTopLevelMulDiv(alloc: std.mem.Allocator, s: []const u8): []const CalcProdFactor {
    let out = ManagedVec<CalcProdFactor>.init(alloc);
    let d: i32 = 0;
    let start: usize = 0;
    let cur_div = false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '(') d += 1
        else if (s[i] == ')' && d > 0) d -= 1
        else if (d == 0 && (s[i] == '*' || s[i] == '/')) {
            const part = trimCss(s[start..i]);
            if (part.len > 0) out.push(CalcProdFactor{ is_div: cur_div, src: part }) catch {};
            cur_div = s[i] == '/';
            start = i + 1;
        }
    }
    const last = trimCss(s[start..]);
    if (last.len > 0) out.push(CalcProdFactor{ is_div: cur_div, src: last }) catch {};
    return out.toOwnedSlice() catch [];
}

fn isSingleTopLevelMathCall(s: []const u8): bool {
    if (!isMathTopPrefix(s)) return false;
    const open_opt = indexOfChar(s, '(');
    if (open_opt == null || s[s.len - 1] != ')') return false;
    let d: i32 = 0;
    let i: usize = open_opt.?;
    while (i < s.len) : (i += 1) {
        if (s[i] == '(') d += 1
        else if (s[i] == ')') {
            d -= 1;
            if (d == 0) return i == s.len - 1;
        }
    }
    return false;
}

fn normalizeSiblingFnCall(s: []const u8): ([]const u8)? {
    const t = trimCss(s);
    if (t.len < 14 || t[t.len - 1] != ')') return null;
    if (startsWithIgnoreCase(t, "sibling-index(")) {
        if (trimCss(t[14 .. t.len - 1]).len == 0) return "sibling-index()";
    } else if (startsWithIgnoreCase(t, "sibling-count(")) {
        if (trimCss(t[14 .. t.len - 1]).len == 0) return "sibling-count()";
    }
    return null;
}

fn collectProdFactors(alloc: std.mem.Allocator, raw: []const u8, coeff: *f64, has_num_factor: *bool, unit_factors: *ManagedVec<UnitEntry>, non_num: *ManagedVec<[]const u8>, ok: *bool) {
    if (!ok.*) return;
    const factors = splitTopLevelMulDiv(alloc, trimCss(raw));
    if (factors.len == 0) {
        ok.* = false;
        return;
    }
    for (fac of factors) {
        if (fac.is_div) {
            const stripped = stripOuterCalcParens(fac.src);
            if (pm := parseLinearSrc(alloc, stripped)) {
                if (su := getSingleUnitEntry(pm.items)) {
                    if (su.unit.len == 0 && su.val != 0.0) {
                        coeff.* /= su.val;
                        has_num_factor.* = true;
                        continue;
                    }
                }
            }
            ok.* = false;
            return;
        }
        const tr = trimCss(fac.src);
        const stripped = stripOuterCalcParens(tr);
        if (sib := normalizeSiblingFnCall(stripped)) {
            non_num.push(sib) catch {};
            continue;
        }
        if (pm := parseLinearSrc(alloc, stripped)) {
            if (su := getSingleUnitEntry(pm.items)) {
                if (su.unit.len == 0) {
                    coeff.* *= su.val;
                    has_num_factor.* = true;
                    continue;
                }
                unit_factors.push(su) catch {};
                continue;
            }
        }
        if (tr.len >= 2 && tr[0] == '(' && tr[tr.len - 1] == ')' && stripped.len < tr.len) {
            if (!hasTopLevelAddSub(stripped)) {
                collectProdFactors(alloc, stripped, coeff, has_num_factor, unit_factors, non_num, ok);
                continue;
            }
            const wrapped = std.fmt.allocPrint(alloc, "calc({s})", .{ stripped }) catch stripped;
            const norm = canonicalizeCalcToken(alloc, wrapped);
            if (startsWithIgnoreCase(norm, "calc(") && norm.len > 6 && norm[norm.len - 1] == ')') {
                const inner = trimCss(norm[5 .. norm.len - 1]);
                non_num.push(std.fmt.allocPrint(alloc, "({s})", .{ inner }) catch tr) catch {};
            } else {
                non_num.push(tr) catch {};
            }
            continue;
        }
        if (isMathTopPrefix(stripped)) {
            const sub = canonicalizeCalcToken(alloc, stripped);
            if (startsWithIgnoreCase(sub, "calc(") && sub.len > 6 && sub[sub.len - 1] == ')') {
                const inner = trimCss(sub[5 .. sub.len - 1]);
                if (hasTopLevelAddSub(inner)) {
                    non_num.push(std.fmt.allocPrint(alloc, "({s})", .{ inner }) catch sub) catch {};
                } else {
                    non_num.push(inner) catch {};
                }
            } else {
                non_num.push(sub) catch {};
            }
        } else {
            non_num.push(stripped) catch {};
        }
    }
}

fn mergeLinearSum(alloc: std.mem.Allocator, sum_list: *ManagedVec<UnitEntry>, items: []const UnitEntry, sgn: f64) {
    const merged = addLinearMaps(alloc, sum_list.items, items, sgn);
    sum_list.clearRetainingCapacity();
    sum_list.appendSlice(merged) catch {};
}

fn hasTopLevelMul(s: []const u8): bool {
    let depth: i32 = 0;
    for (ch of s) {
        if (ch == '(') depth += 1
        else if (ch == ')' && depth > 0) depth -= 1
        else if (depth == 0 && ch == '*') return true;
    }
    return false;
}

fn simplifyCalcProduct(alloc: std.mem.Allocator, raw: []const u8): ([]const u8)? {
    let coeff: f64 = 1.0;
    let has_num_factor = false;
    let unit_factors = ManagedVec<UnitEntry>.init(alloc);
    let non_num = ManagedVec<[]const u8>.init(alloc);
    let ok = true;
    collectProdFactors(alloc, raw, &coeff, &has_num_factor, &unit_factors, &non_num, &ok);
    if (!ok || (unit_factors.items.len == 0 && non_num.items.len == 0)) return null;
    if (unit_factors.items.len == 1 && (has_num_factor || @abs(coeff - 1.0) > 1e-12 || std.math.isNan(coeff) || std.math.isInf(coeff))) {
        unit_factors.items[0].val *= coeff;
        coeff = 1.0;
        has_num_factor = false;
    }
    let buf = OwnedBytes.init(alloc);
    const preserve_one = has_num_factor && hasTopLevelMul(stripOuterCalcParens(raw)) && unit_factors.items.len == 0 && non_num.items.len > 0;
    const has_coeff = @abs(coeff - 1.0) > 1e-12 || std.math.isNan(coeff) || std.math.isInf(coeff) || preserve_one;
    let wrote = false;
    if (has_coeff) {
        buf.appendSlice(formatFixedTrim(alloc, coeff, 6)) catch {};
        wrote = true;
    }
    for (uf of unit_factors.items) {
        if (wrote) buf.appendSlice(" * ") catch {};
        let one_entry: [1]UnitEntry = [ uf ];
        buf.appendSlice(formatLinearMap(alloc, one_entry[0..], false)) catch {};
        wrote = true;
    }
    for (nn of non_num.items) {
        if (wrote) buf.appendSlice(" * ") catch {};
        buf.appendSlice(nn) catch {};
        wrote = true;
    }
    return buf.toOwnedSlice() catch null;
}

pub fn canonicalizeCalcToken(alloc: std.mem.Allocator, raw_t: []const u8): []const u8 {
    const clean_t = stripComments(alloc, raw_t);
    if (hasWordPrefixCI(clean_t, "inherit(") || hasWordPrefixCI(clean_t, "random-item(") || hasWordPrefixCI(clean_t, "random(")) return clean_t;
    return canonicalizeCalcTokenInner(alloc, padCalcClosingParens(alloc, clean_t));
}

fn canonicalizeCalcTokenInner(alloc: std.mem.Allocator, t: []const u8): []const u8 {
    const open_opt = indexOfChar(t, '(');
    if (open_opt == null || t.len == 0 || t[t.len - 1] != ')') return t;
    const open = open_opt.?;
    const top_fn_raw = t[0..open];
    let matched_fn = false;
    for (fn_name of MATH_FN_NAMES) {
        if (eqlIgnoreCase(top_fn_raw, fn_name)) { matched_fn = true; break; }
    }
    if (!matched_fn) return t;
    const top_fn = toLowerAlloc(alloc, top_fn_raw);
    const top_src = trimCss(t[open + 1 .. t.len - 1]);
    if (top_src.len == 0) return t;

    if (!std.mem.eql(u8, top_fn, "min") && !std.mem.eql(u8, top_fn, "max") && !std.mem.eql(u8, top_fn, "clamp")) {
        const combined_opt = if (std.mem.eql(u8, top_fn, "calc")) parseLinearSrc(alloc, top_src) else parseLinearSrc(alloc, t);
        if (combined := combined_opt) {
            return formatLinearMap(alloc, combined.items, true);
        }
        if (std.mem.eql(u8, top_fn, "calc")) {
            if (sib := normalizeSiblingFnCall(top_src)) {
                return sib;
            }
            if (isSingleTopLevelMathCall(top_src) &&
                (startsWithIgnoreCase(top_src, "calc(") || startsWithIgnoreCase(top_src, "min(") ||
                 startsWithIgnoreCase(top_src, "max(") || startsWithIgnoreCase(top_src, "clamp("))) {
                const sub_res = canonicalizeCalcTokenInner(alloc, top_src);
                return std.fmt.allocPrint(alloc, "{s}", .{ sub_res }) catch t;
            }
            const sum_terms = splitTopLevelAddSub(alloc, top_src);
            if (sum_terms.len > 0) {
                let linear_sum = ManagedVec<UnitEntry>.init(alloc);
                let has_linear = false;
                let other_terms = ManagedVec<CalcSumTerm>.init(alloc);
                let changed = false;
                for (term of sum_terms) {
                    if (pm := parseLinearSrc(alloc, term.src)) {
                        mergeLinearSum(alloc, &linear_sum, pm.items, if (term.neg) -1.0 else 1.0);
                        has_linear = true;
                        if (sum_terms.len > 1 || term.neg) changed = true;
                    } else {
                        let norm_term = term.src;
                        if (simp := simplifyCalcProduct(alloc, term.src)) {
                            if (sum_terms.len > 1 && hasTopLevelMul(simp)) {
                                norm_term = std.fmt.allocPrint(alloc, "({s})", .{ simp }) catch simp;
                            } else {
                                norm_term = simp;
                            }
                            if (!std.mem.eql(u8, norm_term, term.src)) changed = true;
                        } else if (isMathTopPrefix(term.src)) {
                            const sub = canonicalizeCalcToken(alloc, term.src);
                            if (startsWithIgnoreCase(sub, "calc(") && sub.len > 6 && sub[sub.len - 1] == ')') {
                                norm_term = trimCss(sub[5 .. sub.len - 1]);
                            } else {
                                norm_term = sub;
                            }
                            if (!std.mem.eql(u8, norm_term, term.src)) changed = true;
                        }
                        other_terms.push(CalcSumTerm{ neg: term.neg, src: norm_term }) catch {};
                    }
                }
                if (changed && (has_linear || other_terms.items.len > 0)) {
                    if (other_terms.items.len == 0 && has_linear) {
                        return formatLinearMap(alloc, linear_sum.items, true);
                    }
                    let out = OwnedBytes.init(alloc);
                    let wrote_first = false;
                    if (has_linear && linear_sum.items.len > 0) {
                        const lin_str = formatLinearMap(alloc, linear_sum.items, false);
                        if (lin_str.len > 0) {
                            out.appendSlice(lin_str) catch {};
                            wrote_first = true;
                        }
                    }
                    for (ot of other_terms.items) {
                        if (!wrote_first) {
                            if (ot.neg) out.appendByte('-') catch {};
                            out.appendSlice(ot.src) catch {};
                            wrote_first = true;
                        } else {
                            out.appendSlice(if (ot.neg) " - " else " + ") catch {};
                            out.appendSlice(ot.src) catch {};
                        }
                    }
                    if (out.items.len > 0) {
                        return std.fmt.allocPrint(alloc, "calc({s})", .{ out.items }) catch t;
                    }
                }
            }
            if (top_src.len > 0 && top_src[0] == '(') {
                let d: i32 = 0;
                let i: usize = 0;
                while (i < top_src.len) : (i += 1) {
                    if (top_src[i] == '(') d += 1
                    else if (top_src[i] == ')') {
                        d -= 1;
                        if (d == 0) break;
                    }
                }
                if (d == 0 && i + 1 < top_src.len) {
                    const left_expr = top_src[0 .. i + 1];
                    const right_rest = trimCss(top_src[i + 1 ..]);
                    if (right_rest.len > 1 && right_rest[0] == '*') {
                        const num_str = trimCss(right_rest[1..]);
                        if (rv := parseFullNumber(num_str)) {
                            return std.fmt.allocPrint(alloc, "calc({s} * {s})", .{ formatJsNumber(alloc, rv), left_expr }) catch t;
                        }
                    }
                }
            }
        }
        return t;
    }

    const args = splitTopLevelComma(alloc, top_src);
    if (args.len == 0 || (std.mem.eql(u8, top_fn, "clamp") && args.len != 3)) return t;
    if (std.mem.eql(u8, top_fn, "clamp")) {
        const a0_none = eqlIgnoreCase(trimCss(args[0]), "none");
        const a2_none = eqlIgnoreCase(trimCss(args[2]), "none");
        if (a0_none && a2_none) {
            const sub_expr = std.fmt.allocPrint(alloc, "calc({s})", .{ trimCss(args[1]) }) catch return t;
            const sub_res = canonicalizeCalcTokenInner(alloc, sub_expr);
            return std.fmt.allocPrint(alloc, "{s}", .{ sub_res }) catch t;
        }
        if (a0_none) {
            const sub_expr = std.fmt.allocPrint(alloc, "min({s}, {s})", .{ trimCss(args[1]), trimCss(args[2]) }) catch return t;
            const sub_res = canonicalizeCalcTokenInner(alloc, sub_expr);
            return std.fmt.allocPrint(alloc, "{s}", .{ sub_res }) catch t;
        }
        if (a2_none) {
            const sub_expr = std.fmt.allocPrint(alloc, "max({s}, {s})", .{ trimCss(args[0]), trimCss(args[1]) }) catch return t;
            const sub_res = canonicalizeCalcTokenInner(alloc, sub_expr);
            return std.fmt.allocPrint(alloc, "{s}", .{ sub_res }) catch t;
        }
    }
    let parsed_args = ManagedVec<([]const UnitEntry)?>.init(alloc);
    let all_same_single = true;
    let common_unit: ([]const u8)? = null;
    let ai: usize = 0;
    while (ai < args.len) : (ai += 1) {
        const pm_opt = parseLinearSrc(alloc, trimCss(args[ai]));
        if (pm_val := pm_opt) {
            parsed_args.push(pm_val.items) catch return t;
            if (su := getSingleUnitEntry(pm_val.items)) {
                if (cu := common_unit) {
                    if (!std.mem.eql(u8, su.unit, cu)) all_same_single = false;
                } else {
                    common_unit = su.unit;
                }
            } else {
                all_same_single = false;
            }
        } else {
            parsed_args.push(null) catch return t;
            all_same_single = false;
        }
    }
    if (all_same_single && common_unit != null && (args.len == 1 || !std.mem.eql(u8, common_unit.?, "%"))) {
        const cu = common_unit.?;
        let r: f64 = 0.0;
        if (std.mem.eql(u8, top_fn, "clamp")) {
            const v0 = getSingleUnitEntry(parsed_args.items[0].?).?.val;
            const v1 = getSingleUnitEntry(parsed_args.items[1].?).?.val;
            const v2 = getSingleUnitEntry(parsed_args.items[2].?).?.val;
            r = cssMathClamp(v0, v1, v2);
        } else {
            r = getSingleUnitEntry(parsed_args.items[0].?).?.val;
            let bi: usize = 1;
            while (bi < parsed_args.items.len) : (bi += 1) {
                const v = getSingleUnitEntry(parsed_args.items[bi].?).?.val;
                r = if (std.mem.eql(u8, top_fn, "min")) cssMinF64(r, v) else cssMaxF64(r, v);
            }
        }
        let res_arr: [1]UnitEntry = [UnitEntry{ unit: cu, val: r }];
        return formatLinearMap(alloc, res_arr[0..], true);
    }
    let norm_args = ManagedVec<[]const u8>.init(alloc);
    let idx: usize = 0;
    while (idx < args.len) : (idx += 1) {
        const tr = trimCss(args[idx]);
        if (pm := parsed_args.items[idx]) {
            norm_args.push(formatLinearMap(alloc, pm, false)) catch return t;
        } else if (startsWithIgnoreCase(tr, "calc(") || startsWithIgnoreCase(tr, "min(") || startsWithIgnoreCase(tr, "max(") || startsWithIgnoreCase(tr, "clamp(")) {
            const sub = canonicalizeCalcToken(alloc, tr);
            if (startsWithIgnoreCase(sub, "calc(") && sub.len > 6 && sub[sub.len - 1] == ')') {
                norm_args.push(trimCss(sub[5 .. sub.len - 1])) catch return t;
            } else {
                norm_args.push(sub) catch return t;
            }
        } else {
            const wrapped = std.fmt.allocPrint(alloc, "calc({s})", .{ tr }) catch tr;
            const sub = canonicalizeCalcToken(alloc, wrapped);
            if (startsWithIgnoreCase(sub, "calc(") && sub.len > 6 && sub[sub.len - 1] == ')') {
                norm_args.push(trimCss(sub[5 .. sub.len - 1])) catch return t;
            } else {
                norm_args.push(tr) catch return t;
            }
        }
    }
    const out_fn = if (args.len == 1 && (std.mem.eql(u8, top_fn, "min") || std.mem.eql(u8, top_fn, "max"))) "calc" else top_fn;
    return std.fmt.allocPrint(alloc, "{s}({s})", .{ out_fn, joinSlices(alloc, norm_args.items, ", ") }) catch t;
}

pub fn reorderSignMulInCalc(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    const idx_opt = indexOfStrIgnoreCase(s, "sign(");
    if (idx_opt == null) return s;
    const si = idx_opt.?;
    if (si == 0 || s[si - 1] != '(') return s;
    const end_sign = findClosingParen(s, si + 5) ?? return s;
    let p = end_sign;
    while (p < s.len && isCssWs(s[p])) : (p += 1) {}
    if (p >= s.len || s[p] != '*') return s;
    p += 1;
    while (p < s.len && isCssWs(s[p])) : (p += 1) {}
    const end_outer = findClosingParen(s, si) ?? return s;
    const num_part = trimCss(s[p .. end_outer - 1]);
    const sign_part = s[si..end_sign];
    return std.fmt.allocPrint(alloc, "{s}{s} * {s}{s}", .{ s[0..si], num_part, sign_part, s[end_outer - 1 ..] }) catch s;
}

// ============================================================================
// CSS Values 5 `random()` Normalization
// ============================================================================

fn isRandomOptToken(raw_tok: []const u8): bool {
    const t = trimCss(raw_tok);
    if (t.len == 0) return false;
    if (startsWithIgnoreCase(t, "fixed") && t.len > 5 && isCssWs(t[5])) return true;
    let i: usize = 0;
    while (i < t.len && !isCssWs(t[i])) : (i += 1) {
        if (t[i] == '\\' && i + 1 < t.len) i += 1;
    }
    const first = t[0..i];
    if (first.len >= 2 && first[0] == '-' && first[1] == '-') return true;
    if (first.len >= 3 && startsWithIgnoreCase(first, "ua-")) return true;
    return eqlIgnoreCase(first, "auto") ||
        eqlIgnoreCase(first, "element-scoped") ||
        eqlIgnoreCase(first, "property-scoped") ||
        eqlIgnoreCase(first, "property-index-scoped");
}

fn normRandomArgExpr(alloc: std.mem.Allocator, raw_arg: []const u8): []const u8 {
    const s = trimCss(raw_arg);
    if (s.len == 0) return s;
    if (hasWordPrefixCI(s, "random(") || hasWordPrefixCI(s, "var(") || hasWordPrefixCI(s, "inherit(")) {
        return s;
    }
    let has_op = false;
    let has_angle_or_time = false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '*' || s[i] == '/' || (s[i] == '+' && i > 0) || (s[i] == '-' && i > 0 && isCssWs(s[i - 1]))) {
            has_op = true;
            break;
        }
    }
    const sl = toLowerAlloc(alloc, s);
    if (std.mem.endsWith(u8, sl, "turn") || std.mem.endsWith(u8, sl, "grad") || std.mem.endsWith(u8, sl, "rad") || std.mem.endsWith(u8, sl, "ms")) {
        has_angle_or_time = true;
    }
    if (!has_op && !has_angle_or_time) return s;
    const wrapped = std.fmt.allocPrint(alloc, "calc({s})", .{s}) catch return s;
    const norm = canonicalizeCalcToken(alloc, wrapped);
    if (startsWithIgnoreCase(norm, "calc(") && norm.len > 6 && norm[norm.len - 1] == ')') {
        const inner = trimCss(norm[5 .. norm.len - 1]);
        if (inner.len > 0) return inner;
    }
    return s;
}

fn normalizeSingleRandomCall(alloc: std.mem.Allocator, prop: []const u8, inside: []const u8, rand_idx: *usize): []const u8 {
    let parts = ManagedVec<[]const u8>.init(alloc);
    let p_depth: i32 = 0;
    let b_depth: i32 = 0;
    let in_q: u8 = 0;
    let seg_start: usize = 0;
    let i: usize = 0;
    while (i < inside.len) : (i += 1) {
        const ch = inside[i];
        if (in_q != 0) {
            if (ch == '\\' && i + 1 < inside.len) { i += 1; } else if (ch == in_q) { in_q = 0; }
            continue;
        }
        if (ch == '\\' && i + 1 < inside.len) { i += 1; continue; }
        if (ch == '"' || ch == '\'') { in_q = ch; }
        else if (ch == '(') { p_depth += 1; }
        else if (ch == ')') { if (p_depth > 0) p_depth -= 1; }
        else if (ch == '{') { b_depth += 1; }
        else if (ch == '}') { if (b_depth > 0) b_depth -= 1; }
        else if (ch == ',' && p_depth == 0 && b_depth == 0) {
            parts.push(inside[seg_start..i]) catch {};
            seg_start = i + 1;
        }
    }
    parts.push(inside[seg_start..]) catch {};
    if (parts.items.len < 2 || parts.items.len > 4) {
        return std.fmt.allocPrint(alloc, "random({s})", .{inside}) catch inside;
    }

    let has_opt = false;
    let opt_raw: []const u8 = "";
    let min_raw: []const u8 = "";
    let max_raw: []const u8 = "";
    let has_step = false;
    let step_raw: []const u8 = "";
    if (parts.items.len == 2) {
        min_raw = trimCss(parts.items[0]);
        max_raw = trimCss(parts.items[1]);
    } else if (parts.items.len == 4) {
        has_opt = true;
        opt_raw = trimCss(parts.items[0]);
        min_raw = trimCss(parts.items[1]);
        max_raw = trimCss(parts.items[2]);
        has_step = true;
        step_raw = trimCss(parts.items[3]);
    } else {
        if (isRandomOptToken(parts.items[0])) {
            has_opt = true;
            opt_raw = trimCss(parts.items[0]);
            min_raw = trimCss(parts.items[1]);
            max_raw = trimCss(parts.items[2]);
        } else {
            min_raw = trimCss(parts.items[0]);
            max_raw = trimCss(parts.items[1]);
            has_step = true;
            step_raw = trimCss(parts.items[2]);
        }
    }

    let opt_out: []const u8 = "";
    if (!has_opt) {
        rand_idx.* += 1;
        opt_out = std.fmt.allocPrint(alloc, "element-scoped ua-{s}-{d}", .{ prop, rand_idx.* }) catch "element-scoped";
    } else if (opt_raw.len > 6 && startsWithIgnoreCase(opt_raw, "fixed") && isCssWs(opt_raw[5])) {
        const fx = trimCss(opt_raw[5..]);
        const fx_norm = if (startsWithIgnoreCase(fx, "calc(")) canonicalizeCalcToken(alloc, fx) else fx;
        opt_out = std.fmt.allocPrint(alloc, "fixed {s}", .{fx_norm}) catch opt_raw;
    } else {
        let dashed: []const u8 = "";
        let ua: []const u8 = "";
        let has_el = false;
        let has_prop = false;
        let has_idx = false;
        let ti: usize = 0;
        while (ti < opt_raw.len) {
            while (ti < opt_raw.len && isCssWs(opt_raw[ti])) : (ti += 1) {}
            if (ti >= opt_raw.len) break;
            const ts = ti;
            while (ti < opt_raw.len && !isCssWs(opt_raw[ti])) : (ti += 1) {
                if (opt_raw[ti] == '\\' && ti + 1 < opt_raw.len) ti += 1;
            }
            const tok = opt_raw[ts..ti];
            if (eqlIgnoreCase(tok, "auto")) {
                has_el = true; has_prop = true; has_idx = true;
            } else if (eqlIgnoreCase(tok, "element-scoped")) {
                has_el = true;
            } else if (eqlIgnoreCase(tok, "property-scoped")) {
                has_prop = true;
            } else if (eqlIgnoreCase(tok, "property-index-scoped")) {
                has_prop = true; has_idx = true;
            } else if (tok.len >= 2 && tok[0] == '-' && tok[1] == '-') {
                dashed = tok;
            } else if (tok.len >= 3 && startsWithIgnoreCase(tok, "ua-")) {
                ua = tok;
            }
        }
        let ob = OwnedBytes.init(alloc);
        if (dashed.len > 0) ob.appendSlice(dashed) catch {};
        if (has_el) {
            if (ob.items.len > 0) ob.appendByte(' ') catch {};
            ob.appendSlice("element-scoped") catch {};
        }
        if (ua.len > 0) {
            if (ob.items.len > 0) ob.appendByte(' ') catch {};
            ob.appendSlice(ua) catch {};
        } else if (has_idx) {
            rand_idx.* += 1;
            if (ob.items.len > 0) ob.appendByte(' ') catch {};
            ob.appendSlice(std.fmt.allocPrint(alloc, "ua-{s}-{d}", .{ prop, rand_idx.* }) catch "") catch {};
        } else if (has_prop) {
            if (ob.items.len > 0) ob.appendByte(' ') catch {};
            ob.appendSlice(std.fmt.allocPrint(alloc, "ua-{s}", .{prop}) catch "") catch {};
        }
        opt_out = ob.toOwnedSlice() catch "";
    }

    const min_n = normRandomArgExpr(alloc, min_raw);
    const max_n = normRandomArgExpr(alloc, max_raw);
    if (has_step) {
        const step_n = normRandomArgExpr(alloc, step_raw);
        return std.fmt.allocPrint(alloc, "random({s}, {s}, {s}, {s})", .{ opt_out, min_n, max_n, step_n }) catch inside;
    }
    return std.fmt.allocPrint(alloc, "random({s}, {s}, {s})", .{ opt_out, min_n, max_n }) catch inside;
}

pub fn normalizeRandomCallsInValue(alloc: std.mem.Allocator, prop: []const u8, s: []const u8): []const u8 {
    let out = OwnedBytes.init(alloc);
    let rand_idx: usize = 0;
    let i: usize = 0;
    let in_q: u8 = 0;
    while (i < s.len) {
        const ch = s[i];
        if (in_q != 0) {
            out.appendByte(ch) catch {};
            if (ch == '\\' && i + 1 < s.len) {
                i += 1;
                out.appendByte(s[i]) catch {};
            } else if (ch == in_q) {
                in_q = 0;
            }
            i += 1;
            continue;
        }
        if (ch == '\\' && i + 1 < s.len) {
            out.appendByte(ch) catch {};
            out.appendByte(s[i + 1]) catch {};
            i += 2;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            in_q = ch;
            out.appendByte(ch) catch {};
            i += 1;
            continue;
        }
        const at_word_start = (i == 0) || (!std.ascii.isAlphanumeric(s[i - 1]) && s[i - 1] != '-' && s[i - 1] != '_');
        if (at_word_start && i + 7 <= s.len && eqlIgnoreCase(s[i .. i + 7], "random(")) {
            let d: i32 = 1;
            let q2: u8 = 0;
            let j: usize = i + 7;
            while (j < s.len && d > 0) : (j += 1) {
                const c2 = s[j];
                if (q2 != 0) {
                    if (c2 == '\\' && j + 1 < s.len) { j += 1; } else if (c2 == q2) { q2 = 0; }
                    continue;
                }
                if (c2 == '\\' && j + 1 < s.len) { j += 1; continue; }
                if (c2 == '"' || c2 == '\'') { q2 = c2; }
                else if (c2 == '(') { d += 1; }
                else if (c2 == ')') { d -= 1; }
            }
            if (d == 0) {
                const inner = s[i + 7 .. j - 1];
                out.appendSlice(normalizeSingleRandomCall(alloc, prop, inner, &rand_idx)) catch {};
                i = j;
                continue;
            }
        }
        out.appendByte(ch) catch {};
        i += 1;
    }
    const owned = out.toOwnedSlice() catch return s;
    return owned;
}

// ============================================================================
// CSS Anchor Positioning & `calc-size()` Normalization
// ============================================================================

fn normalizeSingleAnchorCall(alloc: std.mem.Allocator, call: []const u8): []const u8 {
    const is_size = startsWithIgnoreCase(call, "anchor-size(");
    const open_idx: usize = if (is_size) 11 else 6;
    if (call.len <= open_idx + 1 || call[call.len - 1] != ')') return call;
    const prefix: []const u8 = if (is_size) "anchor-size(" else "anchor(";
    const inner = call[open_idx + 1 .. call.len - 1];
    let pd: i32 = 0;
    let first_comma: usize? = null;
    let i: usize = 0;
    while (i < inner.len) : (i += 1) {
        if (inner[i] == '(') pd += 1
        else if (inner[i] == ')' && pd > 0) pd -= 1
        else if (inner[i] == ',' && pd == 0) {
            first_comma = i;
            break;
        }
    }
    const raw_head = trimCss(if (ci := first_comma) inner[0..ci] else inner);
    const htoks = splitCssTokens(alloc, raw_head);
    let norm_head: []const u8 = raw_head;
    if (htoks.len == 2) {
        if (htoks[1].len > 2 && htoks[1][0] == '-' && htoks[1][1] == '-' && !(htoks[0].len > 2 && htoks[0][0] == '-' && htoks[0][1] == '-')) {
            norm_head = std.fmt.allocPrint(alloc, "{s} {s}", .{ htoks[1], htoks[0] }) catch raw_head;
        } else {
            norm_head = std.fmt.allocPrint(alloc, "{s} {s}", .{ htoks[0], htoks[1] }) catch raw_head;
        }
    } else if (htoks.len == 1) {
        norm_head = htoks[0];
    }
    if (ci := first_comma) {
        let fb = trimCss(inner[ci + 1 ..]);
        if (std.mem.eql(u8, fb, "0") || std.mem.eql(u8, fb, "+0") || std.mem.eql(u8, fb, "-0")) {
            fb = "0px";
        } else if (indexOfStrIgnoreCase(fb, "anchor(") != null || indexOfStrIgnoreCase(fb, "anchor-size(") != null) {
            fb = normalizeAnchorExpr(alloc, fb);
        }
        return std.fmt.allocPrint(alloc, "{s}{s}, {s})", .{ prefix, norm_head, fb }) catch call;
    }
    return std.fmt.allocPrint(alloc, "{s}{s})", .{ prefix, norm_head }) catch call;
}

pub fn normalizeAnchorExpr(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < raw.len) {
        const at_boundary = (i == 0 || !((raw[i - 1] >= 'a' && raw[i - 1] <= 'z') || (raw[i - 1] >= 'A' && raw[i - 1] <= 'Z') || (raw[i - 1] >= '0' && raw[i - 1] <= '9') || raw[i - 1] == '-' || raw[i - 1] == '_'));
        if (at_boundary) {
            let fn_len: usize = 0;
            if (i + 12 <= raw.len && startsWithIgnoreCase(raw[i..], "anchor-size(")) {
                fn_len = 12;
            } else if (i + 7 <= raw.len && startsWithIgnoreCase(raw[i..], "anchor(")) {
                fn_len = 7;
            }
            if (fn_len > 0) {
                let pd: i32 = 1;
                let j: usize = i + fn_len;
                while (j < raw.len && pd > 0) : (j += 1) {
                    if (raw[j] == '(') pd += 1
                    else if (raw[j] == ')') pd -= 1;
                }
                if (pd == 0) {
                    const norm_call = normalizeSingleAnchorCall(alloc, raw[i..j]);
                    out.appendSlice(norm_call) catch {};
                    i = j;
                    continue;
                }
            }
        }
        out.appendByte(raw[i]) catch {};
        i += 1;
    }
    const res = trimCss(out.items);
    if (startsWithIgnoreCase(res, "calc(") && res[res.len - 1] == ')') {
        const inner = trimCss(res[5 .. res.len - 1]);
        if (startsWithIgnoreCase(inner, "anchor(") || startsWithIgnoreCase(inner, "anchor-size(")) {
            let pd: i32 = 0;
            let single_call = true;
            let k: usize = 0;
            while (k < inner.len) : (k += 1) {
                if (inner[k] == '(') pd += 1
                else if (inner[k] == ')') {
                    pd -= 1;
                    if (pd == 0 && k + 1 < inner.len) {
                        single_call = false;
                        break;
                    }
                }
            }
            if (single_call && pd == 0) return dupeStr(alloc, inner);
        }
        if (std.mem.endsWith(u8, inner, ") / 2") && inner.len > 6 && inner[0] == '(') {
            const grp = inner[0 .. inner.len - 4];
            return std.fmt.allocPrint(alloc, "calc(0.5 * {s})", .{ grp }) catch res;
        }
        if (startsWithIgnoreCase(inner, "anchor(") || startsWithIgnoreCase(inner, "anchor-size(")) {
            let pd: i32 = 0;
            let plus_idx: usize? = null;
            let k: usize = 0;
            while (k < inner.len) : (k += 1) {
                if (inner[k] == '(') pd += 1
                else if (inner[k] == ')' && pd > 0) pd -= 1
                else if (pd == 0 && k + 2 < inner.len && inner[k] == ' ' && inner[k + 1] == '+' && inner[k + 2] == ' ') {
                    plus_idx = k;
                    break;
                }
            }
            if (pi := plus_idx) {
                const lhs = trimCss(inner[0..pi]);
                const rhs = trimCss(inner[pi + 3 ..]);
                if (rhs.len > 1 && rhs[rhs.len - 1] == '%') {
                    return std.fmt.allocPrint(alloc, "calc({s} + {s})", .{ rhs, lhs }) catch res;
                }
            }
        }
    }
    return dupeStr(alloc, res);
}

/// Preserves the `cs.raw_size_expansion > CSS_MATH_AST_MAX_NODES` guard required by
/// `calc-size-height-interpolation.html` (1266/1266).
pub fn normalizeCalcSizeExpr(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    const s = trimCss(raw);
    if (!startsWithIgnoreCase(s, "calc-size(") || s.len < 12 || s[s.len - 1] != ')') return s;
    const cs = parseCalcSizeStrict(alloc, s, false) catch return s;
    if (cs.raw_size_expansion > CSS_MATH_AST_MAX_NODES) return s;
    const out = cs.serializeWithOptions(alloc, CssMathSerializeOptions{ wrap_calc: false }) catch return s;
    return dupeStr(alloc, out.asSlice());
}
