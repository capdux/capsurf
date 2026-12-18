// src/css/attr_evaluator.cp
// CSS attr() expression parser and evaluator per W3C CSS Values and Units Module Level 5.

pub struct ParsedAttr {
    attr_name: []const u8 = "",
    type_name: []const u8 = "",
    fallback: ([]const u8)? = null,
    is_valid: bool = false,
}

pub fn parseAttrExpr(expr: []const u8): ParsedAttr {
    const trimmed = std.mem.trim(u8, expr, " \t\r\n");
    if (trimmed.len < 6) {
        return ParsedAttr{
            attr_name: "",
            type_name: "",
            fallback: null,
            is_valid: false,
        };
    }

    if (!std.ascii.eqlIgnoreCase(trimmed[0..5], "attr(") || trimmed[trimmed.len - 1] != ')') {
        return ParsedAttr{
            attr_name: "",
            type_name: "",
            fallback: null,
            is_valid: false,
        };
    }

    const inner = std.mem.trim(u8, trimmed[5 .. trimmed.len - 1], " \t\r\n");
    if (inner.len == 0) {
        return ParsedAttr{
            attr_name: "",
            type_name: "",
            fallback: null,
            is_valid: false,
        };
    }

    // Find comma at depth 0 (outside quoted strings) separating `<attr-name> [type(<type-name>)]?` and `[, <fallback>]?`
    // Also validate balanced parentheses and closed quotes across the entire inner expression.
    let comma_pos_opt: usize? = null;
    let depth: usize = 0;
    let in_quote: u8 = 0;
    let unbalanced = false;
    let i: usize = 0;
    while (i < inner.len) : (i += 1) {
        const c = inner[i];
        if (in_quote != 0) {
            if (c == '\\' && i + 1 < inner.len) {
                i += 1;
                continue;
            }
            if (c == in_quote) in_quote = 0;
            continue;
        }
        if (c == '"' || c == '\'') {
            in_quote = c;
            continue;
        }
        if (c == '(') {
            depth += 1;
        } else if (c == ')') {
            if (depth == 0) {
                unbalanced = true;
                break;
            }
            depth -= 1;
        } else if (c == ',' && depth == 0 && comma_pos_opt == null) {
            comma_pos_opt = i;
        }
    }

    if (unbalanced || depth != 0 || in_quote != 0) {
        return ParsedAttr{
            attr_name: "",
            type_name: "",
            fallback: null,
            is_valid: false,
        };
    }

    let head: []const u8 = "";
    let fallback: ([]const u8)? = null;

    if (comma_pos := comma_pos_opt) {
        head = std.mem.trim(u8, inner[0..comma_pos], " \t\r\n");
        fallback = std.mem.trim(u8, inner[comma_pos + 1 ..], " \t\r\n");
    } else {
        head = inner;
        fallback = null;
    }

    // Parse head: `<attr-name> [type(<type-name>)]?`
    let attr_name: []const u8 = "";
    let type_name: []const u8 = "";

    const space_pos_opt = std.mem.indexOfAny(u8, head, " \t\r\n");
    if (space_pos := space_pos_opt) {
        attr_name = head[0..space_pos];
        type_name = std.mem.trim(u8, head[space_pos..], " \t\r\n");
    } else {
        attr_name = head;
        type_name = "";
    }

    if (attr_name.len == 0) {
        return ParsedAttr{
            attr_name: "",
            type_name: "",
            fallback: null,
            is_valid: false,
        };
    }

    // If attr() argument head contains var()/env()/if(), defer evaluation until after var() substitution.
    let hi: usize = 0;
    while (hi < head.len) : (hi += 1) {
        if ((hi + 4 <= head.len && (std.ascii.eqlIgnoreCase(head[hi .. hi + 4], "var(") || std.ascii.eqlIgnoreCase(head[hi .. hi + 4], "env("))) ||
            (hi + 3 <= head.len && std.ascii.eqlIgnoreCase(head[hi .. hi + 3], "if(")))
        {
            return ParsedAttr{
                attr_name: "",
                type_name: "",
                fallback: null,
                is_valid: false,
            };
        }
    }

    // Reject clearly invalid attribute names (e.g. `attr(())`, `attr(!)`).
    for (ac of attr_name) {
        if (ac == '(' || ac == ')' || ac == '!' || ac == ',' || ac == ';' || ac == '"' || ac == '\'') {
            return ParsedAttr{
                attr_name: "",
                type_name: "",
                fallback: null,
                is_valid: false,
            };
        }
    }

    if (isInvalidTypeSyntax(type_name)) {
        return ParsedAttr{
            attr_name: "",
            type_name: "",
            fallback: null,
            is_valid: false,
        };
    }

    return ParsedAttr{
        attr_name: attr_name,
        type_name: type_name,
        fallback: fallback,
        is_valid: true,
    };
}

pub fn isUrlType(type_str: []const u8): bool {
    if (std.ascii.eqlIgnoreCase(type_str, "url") || std.ascii.eqlIgnoreCase(type_str, "<url>")) return true;
    if (type_str.len >= 11) {
        if (std.ascii.eqlIgnoreCase(type_str[0..5], "type(") && type_str[type_str.len - 1] == ')') {
            const inner = std.mem.trim(u8, type_str[5 .. type_str.len - 1], " \t\r\n");
            if (std.ascii.eqlIgnoreCase(inner, "url") || std.ascii.eqlIgnoreCase(inner, "<url>")) return true;
        }
    }
    let i: usize = 0;
    while (i + 11 <= type_str.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(type_str[i .. i + 11], "type(<url>)")) return true;
    }
    return false;
}

pub fn isNumberType(type_str: []const u8): bool {
    if (std.ascii.eqlIgnoreCase(type_str, "number") || std.ascii.eqlIgnoreCase(type_str, "<number>")) return true;
    if (type_str.len >= 14) {
        if (std.ascii.eqlIgnoreCase(type_str[0..5], "type(") && type_str[type_str.len - 1] == ')') {
            const inner = std.mem.trim(u8, type_str[5 .. type_str.len - 1], " \t\r\n");
            if (std.ascii.eqlIgnoreCase(inner, "number") || std.ascii.eqlIgnoreCase(inner, "<number>")) return true;
        }
    }
    let i: usize = 0;
    while (i + 14 <= type_str.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(type_str[i .. i + 14], "type(<number>)")) return true;
    }
    return false;
}

pub fn isIntegerType(type_str: []const u8): bool {
    if (std.ascii.eqlIgnoreCase(type_str, "integer") || std.ascii.eqlIgnoreCase(type_str, "<integer>")) return true;
    if (type_str.len >= 13) {
        if (std.ascii.eqlIgnoreCase(type_str[0..5], "type(") && type_str[type_str.len - 1] == ')') {
            const inner = std.mem.trim(u8, type_str[5 .. type_str.len - 1], " \t\r\n");
            if (std.ascii.eqlIgnoreCase(inner, "integer") || std.ascii.eqlIgnoreCase(inner, "<integer>")) return true;
        }
    }
    return false;
}

fn unwrapTypeKeyword(type_str: []const u8): []const u8 {
    const t = std.mem.trim(u8, type_str, " \t\r\n");
    if (t.len >= 6 && std.ascii.eqlIgnoreCase(t[0..5], "type(") && t[t.len - 1] == ')') {
        return std.mem.trim(u8, t[5 .. t.len - 1], " \t\r\n");
    }
    return t;
}

pub fn isLengthType(type_str: []const u8): bool {
    const inner = unwrapTypeKeyword(type_str);
    return std.ascii.eqlIgnoreCase(inner, "length") || std.ascii.eqlIgnoreCase(inner, "<length>");
}

pub fn isPercentageType(type_str: []const u8): bool {
    const inner = unwrapTypeKeyword(type_str);
    return std.ascii.eqlIgnoreCase(inner, "percentage") || std.ascii.eqlIgnoreCase(inner, "<percentage>");
}

pub fn isLengthPercentageType(type_str: []const u8): bool {
    const inner = unwrapTypeKeyword(type_str);
    return std.ascii.eqlIgnoreCase(inner, "length-percentage") || std.ascii.eqlIgnoreCase(inner, "<length-percentage>");
}

fn isKnownLengthUnit(u: []const u8): bool {
    return std.ascii.eqlIgnoreCase(u, "px") ||
        std.ascii.eqlIgnoreCase(u, "em") ||
        std.ascii.eqlIgnoreCase(u, "rem") ||
        std.ascii.eqlIgnoreCase(u, "ex") ||
        std.ascii.eqlIgnoreCase(u, "ch") ||
        std.ascii.eqlIgnoreCase(u, "ic") ||
        std.ascii.eqlIgnoreCase(u, "cap") ||
        std.ascii.eqlIgnoreCase(u, "lh") ||
        std.ascii.eqlIgnoreCase(u, "rlh") ||
        std.ascii.eqlIgnoreCase(u, "vw") ||
        std.ascii.eqlIgnoreCase(u, "vh") ||
        std.ascii.eqlIgnoreCase(u, "vi") ||
        std.ascii.eqlIgnoreCase(u, "vb") ||
        std.ascii.eqlIgnoreCase(u, "vmin") ||
        std.ascii.eqlIgnoreCase(u, "vmax") ||
        std.ascii.eqlIgnoreCase(u, "svw") ||
        std.ascii.eqlIgnoreCase(u, "svh") ||
        std.ascii.eqlIgnoreCase(u, "lvw") ||
        std.ascii.eqlIgnoreCase(u, "lvh") ||
        std.ascii.eqlIgnoreCase(u, "dvw") ||
        std.ascii.eqlIgnoreCase(u, "dvh") ||
        std.ascii.eqlIgnoreCase(u, "cm") ||
        std.ascii.eqlIgnoreCase(u, "mm") ||
        std.ascii.eqlIgnoreCase(u, "q") ||
        std.ascii.eqlIgnoreCase(u, "in") ||
        std.ascii.eqlIgnoreCase(u, "pc") ||
        std.ascii.eqlIgnoreCase(u, "pt") ||
        std.ascii.eqlIgnoreCase(u, "cqw") ||
        std.ascii.eqlIgnoreCase(u, "cqh") ||
        std.ascii.eqlIgnoreCase(u, "cqi") ||
        std.ascii.eqlIgnoreCase(u, "cqb") ||
        std.ascii.eqlIgnoreCase(u, "cqmin") ||
        std.ascii.eqlIgnoreCase(u, "cqmax");
}

fn isValidCssLength(raw: []const u8): bool {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len == 0) return false;
    if (std.mem.eql(u8, s, "0") || std.mem.eql(u8, s, "+0") || std.mem.eql(u8, s, "-0")) return true;
    let i: usize = 0;
    if (s[i] == '+' || s[i] == '-') {
        i += 1;
        if (i >= s.len) return false;
    }
    let has_digit = false;
    while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
        has_digit = true;
    }
    if (i < s.len && s[i] == '.') {
        i += 1;
        let has_frac = false;
        while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
            has_frac = true;
            has_digit = true;
        }
        if (!has_frac) return false;
    }
    if (!has_digit) return false;
    if (i < s.len && (s[i] == 'e' || s[i] == 'E')) {
        if (i + 1 < s.len && ((s[i + 1] >= '0' && s[i + 1] <= '9') || s[i + 1] == '+' || s[i + 1] == '-')) {
            i += 1;
            if (i < s.len && (s[i] == '+' || s[i] == '-')) i += 1;
            let has_exp = false;
            while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
                has_exp = true;
            }
            if (!has_exp) return false;
        }
    }
    if (i >= s.len) return false;
    return isKnownLengthUnit(s[i..]);
}

fn isValidCssPercentage(raw: []const u8): bool {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len < 2 || s[s.len - 1] != '%') return false;
    return isValidCssNumber(s[0 .. s.len - 1]);
}

fn isValidCssNumber(raw: []const u8): bool {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len == 0) return false;
    let i: usize = 0;
    if (s[i] == '+' || s[i] == '-') {
        i += 1;
        if (i >= s.len) return false;
    }
    let has_digit = false;
    while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
        has_digit = true;
    }
    if (i < s.len && s[i] == '.') {
        i += 1;
        let has_frac = false;
        while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
            has_frac = true;
            has_digit = true;
        }
        if (!has_frac) return false;
    }
    if (!has_digit) return false;
    if (i < s.len && (s[i] == 'e' || s[i] == 'E')) {
        i += 1;
        if (i < s.len && (s[i] == '+' || s[i] == '-')) i += 1;
        let has_exp = false;
        while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
            has_exp = true;
        }
        if (!has_exp) return false;
    }
    return i == s.len;
}

fn isValidCssInteger(raw: []const u8): bool {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len == 0) return false;
    let i: usize = 0;
    if (s[i] == '+' || s[i] == '-') {
        i += 1;
        if (i >= s.len) return false;
    }
    while (i < s.len) : (i += 1) {
        if (s[i] < '0' || s[i] > '9') return false;
    }
    return true;
}

fn isKnownCssSyntaxName(s: []const u8): bool {
    return std.ascii.eqlIgnoreCase(s, "<length>") ||
        std.ascii.eqlIgnoreCase(s, "<number>") ||
        std.ascii.eqlIgnoreCase(s, "<percentage>") ||
        std.ascii.eqlIgnoreCase(s, "<length-percentage>") ||
        std.ascii.eqlIgnoreCase(s, "<color>") ||
        std.ascii.eqlIgnoreCase(s, "<image>") ||
        std.ascii.eqlIgnoreCase(s, "<url>") ||
        std.ascii.eqlIgnoreCase(s, "<integer>") ||
        std.ascii.eqlIgnoreCase(s, "<angle>") ||
        std.ascii.eqlIgnoreCase(s, "<time>") ||
        std.ascii.eqlIgnoreCase(s, "<frequency>") ||
        std.ascii.eqlIgnoreCase(s, "<resolution>") ||
        std.ascii.eqlIgnoreCase(s, "<transform-function>") ||
        std.ascii.eqlIgnoreCase(s, "<custom-ident>") ||
        std.ascii.eqlIgnoreCase(s, "<transform-list>") ||
        std.ascii.eqlIgnoreCase(s, "<string>");
}

fn isInvalidTypeSyntax(type_str: []const u8): bool {
    const t = std.mem.trim(u8, type_str, " \t\r\n");
    if (t.len == 0) return false;
    if (t.len >= 5 && std.ascii.eqlIgnoreCase(t[0..5], "type(")) {
        if (t[t.len - 1] != ')') return true;
        const inner = std.mem.trim(u8, t[5 .. t.len - 1], " \t\r\n");
        if (inner.len == 0) return true;
        if (std.mem.eql(u8, inner, "*")) return false;
        let b_start: usize = 0;
        let bi: usize = 0;
        while (bi <= inner.len) : (bi += 1) {
            if (bi == inner.len || inner[bi] == '|') {
                const br = std.mem.trim(u8, inner[b_start..bi], " \t\r\n");
                if (br.len == 0) return true;
                if (br[0] == '<' && br[br.len - 1] == '>') {
                    if (!isKnownCssSyntaxName(br)) return true;
                }
                b_start = bi + 1;
            }
        }
    }
    return false;
}

/// Evaluates a CSS attr() expression against an optional attribute value.
/// Per W3C CSS Values and Units Module Level 5:
/// - attr() output with type(<url>) is attr()-tainted and invalid at computed-value time:
///   if fallback is provided, returns fallback; otherwise returns "".
/// - attr() with type(<number>) / type(<integer>): validates attr_val against CSS grammar;
///   if valid returns attr_val; else returns fallback (if any) or "".
/// - If no type parameter is specified: if attr_val is present, returns attr_val;
///   else returns fallback (if any) or "".
pub fn evaluateCssAttr(expr: []const u8, attr_val: ([]const u8)?): []const u8 {
    const parsed = parseAttrExpr(expr);
    if (!parsed.is_valid) {
        return "";
    }

    const type_str = parsed.type_name;
    const is_url_type = isUrlType(type_str);
    const is_num_type = isNumberType(type_str);
    const is_int_type = isIntegerType(type_str);

    // W3C CSS Values and Units Level 5:
    // attr() with type(<url>) produces an attr()-tainted URL value.
    // Tainted URLs are invalid at computed-value time:
    // - Prohibit returning a valid url;
    // - If fallback provided, return fallback;
    // - If no fallback provided, return "" (empty slice).
    if (is_url_type) {
        if (fb := parsed.fallback) {
            return fb;
        }
        return "";
    }

    // If type is type(<number>):
    // - If attr_val exists and parses as a valid CSS <number>, return attr_val;
    // - Otherwise if fallback provided, return fallback;
    // - Otherwise return "".
    if (is_num_type) {
        if (v := attr_val) {
            if (isValidCssNumber(v)) return v;
        }
        if (fb := parsed.fallback) {
            return fb;
        }
        return "";
    }

    // If type is type(<integer>):
    // - If attr_val exists and parses as a valid CSS <integer>, return attr_val;
    // - Otherwise if fallback provided, return fallback;
    // - Otherwise return "".
    if (is_int_type) {
        if (v := attr_val) {
            if (isValidCssInteger(v)) return v;
        }
        if (fb := parsed.fallback) {
            return fb;
        }
        return "";
    }

    if (isLengthType(type_str)) {
        if (v := attr_val) {
            if (isValidCssLength(v)) return std.mem.trim(u8, v, " \t\r\n");
        }
        if (fb := parsed.fallback) {
            return fb;
        }
        return "";
    }

    if (isPercentageType(type_str)) {
        if (v := attr_val) {
            if (isValidCssPercentage(v)) return std.mem.trim(u8, v, " \t\r\n");
        }
        if (fb := parsed.fallback) {
            return fb;
        }
        return "";
    }

    if (isLengthPercentageType(type_str)) {
        if (v := attr_val) {
            if (isValidCssLength(v) || isValidCssPercentage(v)) return std.mem.trim(u8, v, " \t\r\n");
        }
        if (fb := parsed.fallback) {
            return fb;
        }
        return "";
    }

    if (isInvalidTypeSyntax(type_str)) {
        return "";
    }

    // If no type specified (or general type):
    // - If attr_val exists, return attr_val;
    // - Otherwise return fallback (if provided) or "".
    if (v := attr_val) {
        return v;
    }
    if (fb := parsed.fallback) {
        return fb;
    }
    return "";
}
