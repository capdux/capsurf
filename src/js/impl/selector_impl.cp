// src/js/impl/selector_impl.cp
// Native CP implementation for CSS Selector validation, canonicalization, and DOM matching (replaces src/js/shim/selector.js)

import { webidlBindReceiverRealmProto } from "./realm_proto_impl.cp";
import {
    JSRuntime,
    JSContext,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_BOOL,
    JS_TAG_FLOAT64,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_NewArray,
    JS_IsArray,
    JS_IsFunction,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_Call,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    JS_DupValue,
    JS_ToBool,
    JS_ToInt32,
    JS_GetException,
    JS_PROP_C_W_E,
    JS_DefinePropertyValueStr,
    jsInt,
    jsBool,
    jsNull,
    jsUndefined,
    jsNewString,
    jsIsNull,
    jsIsUndefined,
    jsIsException,
    jsException,
    defineMethod,
} from "../qjs_engine.cp";
import { OwnedBytes, ManagedVec } from "cap:col";
import {
    webidlThrowTypeError,
    webidlThrowDOMException,
} from "../webidl_runtime.cp";

// ============================================================================
// ASCII / UTF-8 / String Utilities
// ============================================================================

fn isCssWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0C;
}

fn trimCssWs(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len && isCssWs(s[start])) : (start += 1) {}
    let end: usize = s.len;
    while (end > start && isCssWs(s[end - 1])) : (end -= 1) {}
    return s[start..end];
}

fn trimCssWsEnd(s: []const u8): []const u8 {
    let end: usize = s.len;
    while (end > 0 && isCssWs(s[end - 1])) : (end -= 1) {}
    return s[0..end];
}

fn trimCssWsStart(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len && isCssWs(s[start])) : (start += 1) {}
    return s[start..s.len];
}

fn toLowerAsciiChar(c: u8): u8 {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

fn eqlIgnoreCaseAscii(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (toLowerAsciiChar(a[i]) != toLowerAsciiChar(b[i])) return false;
    }
    return true;
}

fn startsWithIgnoreCaseAscii(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return eqlIgnoreCaseAscii(s[0..prefix.len], prefix);
}

// Low-level byte slice helpers for selector tokenization & JS-bridge string buffers.
fn selFreeBytes(alloc: std.mem.Allocator, s: []const u8) {
    if (s.len > 0) {
        unsafe { alloc.free(s); }
    }
}

fn selAllocBytes(alloc: std.mem.Allocator, n: usize): ([]u8)? {
    return unsafe { alloc.alloc(u8, n) } catch return null;
}

fn toLowerAsciiAlloc(alloc: std.mem.Allocator, s: []const u8): []u8 {
    let out = selAllocBytes(alloc, s.len) orelse return "";
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = toLowerAsciiChar(s[i]);
    }
    return out;
}

fn dupSlice(alloc: std.mem.Allocator, s: []const u8): []u8 {
    const out = selAllocBytes(alloc, s.len) orelse return "";
    if (s.len > 0) @memcpy(out, s);
    return out;
}

fn isHexDigit(c: u8): bool {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

fn hexVal(c: u8): u32 {
    if (c >= '0' && c <= '9') return @as(u32, c - '0');
    if (c >= 'a' && c <= 'f') return @as(u32, c - 'a' + 10);
    return @as(u32, c - 'A' + 10);
}

fn isIdentStartByte(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c >= 0x80;
}

fn isIdentCharByte(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c >= 0x80;
}

fn isPseudoNameChar(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
}

fn parseInt64Decimal(s: []const u8): i64? {
    if (s.len == 0) return null;
    let i: usize = 0;
    let neg = false;
    if (s[0] == '-') {
        neg = true;
        i = 1;
    } else if (s[0] == '+') {
        i = 1;
    }
    if (i >= s.len) return null;
    let acc: i64 = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (ch < '0' || ch > '9') return null;
        acc = acc * 10 + @as(i64, ch - '0');
    }
    return if (neg) -acc else acc;
}

fn appendUtf8Codepoint(list: *OwnedBytes, alloc: std.mem.Allocator, raw_cp: u32) {
    * = alloc;
    let cp = raw_cp;
    if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
        cp = 0xFFFD;
    }
    if (cp <= 0x7F) {
        list.appendByte(@as(u8, @intCast(cp))) catch {};
    } else if (cp <= 0x7FF) {
        list.appendByte(@as(u8, @intCast(0xC0 | (cp >> 6)))) catch {};
        list.appendByte(@as(u8, @intCast(0x80 | (cp & 0x3F)))) catch {};
    } else if (cp <= 0xFFFF) {
        list.appendByte(@as(u8, @intCast(0xE0 | (cp >> 12)))) catch {};
        list.appendByte(@as(u8, @intCast(0x80 | ((cp >> 6) & 0x3F)))) catch {};
        list.appendByte(@as(u8, @intCast(0x80 | (cp & 0x3F)))) catch {};
    } else {
        list.appendByte(@as(u8, @intCast(0xF0 | (cp >> 18)))) catch {};
        list.appendByte(@as(u8, @intCast(0x80 | ((cp >> 12) & 0x3F)))) catch {};
        list.appendByte(@as(u8, @intCast(0x80 | ((cp >> 6) & 0x3F)))) catch {};
        list.appendByte(@as(u8, @intCast(0x80 | (cp & 0x3F)))) catch {};
    }
}

// ============================================================================
// Pseudo-Class / Pseudo-Element Lookup Tables
// ============================================================================

fn isFuncSelectorPseudo(p: []const u8): bool {
    return std.mem.eql(u8, p, ":not") ||
        std.mem.eql(u8, p, ":is") ||
        std.mem.eql(u8, p, ":where") ||
        std.mem.eql(u8, p, ":has") ||
        std.mem.eql(u8, p, "::slotted");
}

fn isRequiredFuncPseudo(p: []const u8): bool {
    return std.mem.eql(u8, p, ":not") ||
        std.mem.eql(u8, p, ":is") ||
        std.mem.eql(u8, p, ":where") ||
        std.mem.eql(u8, p, ":has") ||
        std.mem.eql(u8, p, ":state") ||
        std.mem.eql(u8, p, ":lang") ||
        std.mem.eql(u8, p, ":dir") ||
        std.mem.eql(u8, p, ":host-context") ||
        std.mem.eql(u8, p, ":nth-child") ||
        std.mem.eql(u8, p, ":nth-last-child") ||
        std.mem.eql(u8, p, ":nth-of-type") ||
        std.mem.eql(u8, p, ":nth-last-of-type") ||
        std.mem.eql(u8, p, "::slotted") ||
        std.mem.eql(u8, p, "::part") ||
        std.mem.eql(u8, p, "::scroll-button") ||
        std.mem.eql(u8, p, "::picker") ||
        std.mem.eql(u8, p, ":active-view-transition-type") ||
        std.mem.eql(u8, p, "::view-transition-group") ||
        std.mem.eql(u8, p, "::view-transition-image-pair") ||
        std.mem.eql(u8, p, "::view-transition-new") ||
        std.mem.eql(u8, p, "::view-transition-old");
}

fn isNonEmptyFuncPseudo(p: []const u8): bool {
    return std.mem.eql(u8, p, ":not") ||
        std.mem.eql(u8, p, ":has") ||
        std.mem.eql(u8, p, ":state") ||
        std.mem.eql(u8, p, ":host-context") ||
        std.mem.eql(u8, p, "::slotted") ||
        std.mem.eql(u8, p, "::part") ||
        std.mem.eql(u8, p, ":lang") ||
        std.mem.eql(u8, p, ":dir") ||
        std.mem.eql(u8, p, ":active-view-transition-type") ||
        std.mem.eql(u8, p, "::view-transition-group") ||
        std.mem.eql(u8, p, "::view-transition-image-pair") ||
        std.mem.eql(u8, p, "::view-transition-new") ||
        std.mem.eql(u8, p, "::view-transition-old");
}

fn isPartDisallowedPseudo(p: []const u8): bool {
    return std.mem.eql(u8, p, ":empty") ||
        std.mem.eql(u8, p, ":first-child") ||
        std.mem.eql(u8, p, ":first-of-type") ||
        std.mem.eql(u8, p, ":last-child") ||
        std.mem.eql(u8, p, ":last-of-type") ||
        std.mem.eql(u8, p, ":nth-child") ||
        std.mem.eql(u8, p, ":nth-last-child") ||
        std.mem.eql(u8, p, ":nth-last-of-type") ||
        std.mem.eql(u8, p, ":nth-of-type") ||
        std.mem.eql(u8, p, ":only-child") ||
        std.mem.eql(u8, p, ":only-of-type") ||
        std.mem.eql(u8, p, ":host") ||
        std.mem.eql(u8, p, ":host-context") ||
        std.mem.eql(u8, p, ":has") ||
        std.mem.eql(u8, p, ":scope") ||
        std.mem.eql(u8, p, ":left") ||
        std.mem.eql(u8, p, ":right") ||
        std.mem.eql(u8, p, ":first") ||
        std.mem.eql(u8, p, "::part") ||
        std.mem.eql(u8, p, ":not");
}

fn isKnownPseudoClass(p: []const u8): bool {
    const known: [77][]const u8 = [
        ":hover", ":active", ":focus", ":focus-visible", ":focus-within", ":target",
        ":visited", ":link", ":any-link", ":local-link", ":enabled", ":disabled",
        ":read-only", ":read-write", ":placeholder-shown", ":default", ":checked",
        ":indeterminate", ":valid", ":invalid", ":in-range", ":out-of-range",
        ":required", ":optional", ":user-valid", ":user-invalid", ":root", ":empty",
        ":first-child", ":last-child", ":only-child", ":first-of-type", ":last-of-type",
        ":only-of-type", ":nth-child", ":nth-last-child", ":nth-of-type", ":nth-last-of-type",
        ":not", ":is", ":where", ":has", ":lang", ":dir", ":scope", ":defined", ":state",
        ":host", ":host-context", ":fullscreen", ":modal", ":picture-in-picture",
        ":popover-open", ":autofill", ":playing", ":paused", ":muted", ":seeking",
        ":stalled", ":buffering", ":volume-locked", ":open", ":closed", ":target-within",
        ":past", ":current", ":future", ":blank", ":heading", ":before", ":after",
        ":first-line", ":first-letter", ":active-view-transition", ":active-view-transition-type",
        ":xr-overlay", ":has-slotted",
    ];
    for (k of known) {
        if (std.mem.eql(u8, p, k)) return true;
    }
    return false;
}

fn isKnownPseudoElement(p: []const u8): bool {
    const known: [29][]const u8 = [
        "::before", "::after", "::first-line", "::first-letter", "::selection",
        "::marker", "::placeholder", "::backdrop", "::slotted", "::part",
        "::file-selector-button", "::target-text", "::spelling-error", "::grammar-error",
        "::highlight", "::search-text", "::view-transition", "::details-content",
        "::column", "::scroll-marker", "::scroll-button", "::picker", "::picker-icon",
        "::checkmark", "::cue", "::view-transition-group", "::view-transition-image-pair",
        "::view-transition-new", "::view-transition-old",
    ];
    for (k of known) {
        if (std.mem.eql(u8, p, k)) return true;
    }
    return false;
}

// ============================================================================
// CSS Escape & Ident Scanning
// ============================================================================

fn consumeCssEscape(s: []const u8, i: usize): isize {
    if (i >= s.len || s[i] != '\\') return -1;
    if (i + 1 >= s.len) return @as(isize, @intCast(i + 1));
    if (isHexDigit(s[i + 1])) {
        let j = i + 1;
        let count: usize = 0;
        while (j < s.len && count < 6 && isHexDigit(s[j])) : (j += 1) {
            count += 1;
        }
        if (j < s.len && (s[j] == ' ' || s[j] == '\t' || s[j] == '\r' || s[j] == '\n' || s[j] == 0x0C)) {
            j += 1;
        }
        return @as(isize, @intCast(j));
    }
    if (s[i + 1] == '\n' || s[i + 1] == '\r' || s[i + 1] == 0x0C) return -1;
    return @as(isize, @intCast(i + 2));
}

fn unescapeCssIdent(alloc: std.mem.Allocator, raw: []const u8): []u8 {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < raw.len) {
        if (raw[i] == '\\') {
            if (i + 1 >= raw.len) {
                out.appendSlice("\xEF\xBF\xBD") catch {};
                i += 1;
                continue;
            }
            if (isHexDigit(raw[i + 1])) {
                let j = i + 1;
                let count: usize = 0;
                let cp: u32 = 0;
                while (j < raw.len && count < 6 && isHexDigit(raw[j])) : (j += 1) {
                    cp = (cp << 4) | hexVal(raw[j]);
                    count += 1;
                }
                if (j < raw.len && (raw[j] == ' ' || raw[j] == '\t' || raw[j] == '\r' || raw[j] == '\n' || raw[j] == 0x0C)) {
                    j += 1;
                }
                appendUtf8Codepoint(&out, alloc, cp);
                i = j;
                continue;
            }
            out.appendByte(raw[i + 1]) catch {};
            i += 2;
            continue;
        }
        out.appendByte(raw[i]) catch {};
        i += 1;
    }
    return out.toOwnedSlice() catch "";
}

fn unescapeCssStringOrIdent(alloc: std.mem.Allocator, raw: []const u8, is_quoted: bool): []u8 {
    let tmp = OwnedBytes.init(alloc);
    defer tmp.deinit();
    let i: usize = 0;
    while (i < raw.len) {
        if (raw[i] == 0) {
            tmp.appendSlice("\xEF\xBF\xBD") catch {};
            i += 1;
            continue;
        }
        if (is_quoted && raw[i] == '\\' && i + 1 < raw.len) {
            if (raw[i + 1] == '\r' && i + 2 < raw.len && raw[i + 2] == '\n') {
                i += 3;
                continue;
            }
            if (raw[i + 1] == '\n' || raw[i + 1] == '\r' || raw[i + 1] == 0x0C) {
                i += 2;
                continue;
            }
        }
        tmp.appendByte(raw[i]) catch {};
        i += 1;
    }
    return unescapeCssIdent(alloc, tmp.items);
}

fn scanIdentWithEscapes(s: []const u8, start: usize): usize {
    let i = start;
    while (i < s.len) {
        if (s[i] == '\\') {
            const nx = consumeCssEscape(s, i);
            if (nx > @as(isize, @intCast(i))) {
                i = @as(usize, @intCast(nx));
                continue;
            }
        }
        const c = s[i];
        if (c == '.' || c == '#' || c == ':' || c == '[' || c == '|' || isCssWs(c)) break;
        i += 1;
    }
    return i;
}

fn consumeSelectorIdent(s: []const u8, pos: usize): isize {
    let k = pos;
    if (k >= s.len) return -1;
    if (s[k] == '-') {
        k += 1;
        if (k >= s.len) return -1;
        if (s[k] >= '0' && s[k] <= '9') return -1;
        if (s[k] == '\\') {
            const nx = consumeCssEscape(s, k);
            if (nx < 0) return -1;
            k = @as(usize, @intCast(nx));
        } else if (isIdentCharByte(s[k])) {
            k += 1;
        } else {
            return -1;
        }
    } else if (s[k] == '\\') {
        const nx = consumeCssEscape(s, k);
        if (nx < 0) return -1;
        k = @as(usize, @intCast(nx));
    } else if (isIdentStartByte(s[k])) {
        k += 1;
    } else {
        return -1;
    }
    while (k < s.len) {
        const ch = s[k];
        if (ch == '\\') {
            const nx = consumeCssEscape(s, k);
            if (nx < 0) return -1;
            k = @as(usize, @intCast(nx));
            continue;
        }
        if (isIdentCharByte(ch)) {
            k += 1;
            continue;
        }
        break;
    }
    return @as(isize, @intCast(k));
}

fn validateQuotedCssString(raw_quoted: []const u8): bool {
    if (raw_quoted.len < 2) return false;
    let qi: usize = 1;
    while (qi < raw_quoted.len - 1) : (qi += 1) {
        const ch = raw_quoted[qi];
        if (ch == '\\') {
            if (qi + 1 >= raw_quoted.len - 1) return false;
            if (raw_quoted[qi + 1] == '\r' && qi + 2 < raw_quoted.len - 1 && raw_quoted[qi + 2] == '\n') {
                qi += 2;
            } else {
                qi += 1;
            }
            continue;
        }
        if (ch == '\n' || ch == '\r' || ch == 0x0C) return false;
    }
    return true;
}

fn isValidUnquotedAttrIdent(raw_val: []const u8): bool {
    let k: usize = 0;
    while (k < raw_val.len && isCssWs(raw_val[k])) : (k += 1) {}
    if (k >= raw_val.len) return false;
    if (raw_val[k] == '-') {
        k += 1;
        if (k >= raw_val.len) return false;
        if (raw_val[k] >= '0' && raw_val[k] <= '9') return false;
        if (raw_val[k] == '\\') {
            const nx = consumeCssEscape(raw_val, k);
            if (nx < 0) return false;
            k = @as(usize, @intCast(nx));
        } else if (!isIdentCharByte(raw_val[k]) && raw_val[k] != 0) {
            return false;
        } else {
            k += 1;
        }
    } else if (raw_val[k] == '\\') {
        const nx = consumeCssEscape(raw_val, k);
        if (nx < 0) return false;
        k = @as(usize, @intCast(nx));
    } else if (isIdentStartByte(raw_val[k]) || raw_val[k] == 0) {
        k += 1;
    } else {
        return false;
    }
    while (k < raw_val.len) {
        const ch = raw_val[k];
        if (ch == '\\') {
            const nx = consumeCssEscape(raw_val, k);
            if (nx < 0) return false;
            k = @as(usize, @intCast(nx));
            continue;
        }
        if (isIdentCharByte(ch) || ch == 0) {
            k += 1;
            continue;
        }
        if (isCssWs(ch)) {
            while (k < raw_val.len && isCssWs(raw_val[k])) : (k += 1) {}
            return k == raw_val.len;
        }
        return false;
    }
    return true;
}

// ============================================================================
// Preprocessing, Comment Stripping, Top-Level Splitting
// ============================================================================

fn hasControlChars(s: []const u8): bool {
    for (c of s) {
        if ((c >= 0x01 && c <= 0x08) || c == 0x0B || (c >= 0x0E && c <= 0x1F) || c == 0x7F) {
            return true;
        }
    }
    return false;
}

fn preprocessCssInput(alloc: std.mem.Allocator, str: []const u8): []u8 {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < str.len) : (i += 1) {
        const c = str[i];
        if (c == 0) {
            out.appendSlice("\xEF\xBF\xBD") catch {};
        } else if (c == 0xED && i + 2 < str.len && str[i + 1] >= 0xA0 && str[i + 1] <= 0xBF && str[i + 2] >= 0x80 && str[i + 2] <= 0xBF) {
            out.appendSlice("\xEF\xBF\xBD") catch {};
            i += 2;
        } else if (c == '\r') {
            if (i + 1 < str.len && str[i + 1] == '\n') i += 1;
            out.appendByte('\n') catch {};
        } else if (c == 0x0C) {
            out.appendByte('\n') catch {};
        } else {
            out.appendByte(c) catch {};
        }
    }
    return out.toOwnedSlice() catch "";
}

fn stripSelectorComments(alloc: std.mem.Allocator, str: []const u8): ([]u8)? {
    if (std.mem.indexOf(u8, str, "/*") == null) return unsafe { @constCast(str) };
    let out = OwnedBytes.init(alloc);
    out.reserve(str.len) catch {};
    let q: u8 = 0;
    let i: usize = 0;
    while (i < str.len) : (i += 1) {
        const ch = str[i];
        if (q != 0) {
            out.appendByte(ch) catch {};
            if (ch == '\\' && i + 1 < str.len) {
                i += 1;
                out.appendByte(str[i]) catch {};
                continue;
            }
            if (ch == q) q = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            q = ch;
            out.appendByte(ch) catch {};
            continue;
        }
        if (ch == '/' && i + 1 < str.len && str[i + 1] == '*') {
            if (end_pos := std.mem.indexOfPos(u8, str, i + 2, "*/")) {
                i = end_pos + 1;
                continue;
            } else {
                out.deinit();
                return null;
            }
        }
        out.appendByte(ch) catch {};
    }
    return out.toOwnedSlice() catch null;
}

fn splitTopLevelSelectorList(alloc: std.mem.Allocator, str: []const u8): (ManagedVec<[]const u8>)? {
    let out = ManagedVec<[]const u8>.init(alloc);
    let start: usize = 0;
    let depth_p: i32 = 0;
    let depth_b: i32 = 0;
    let quote: u8 = 0;
    let i: usize = 0;
    while (i < str.len) : (i += 1) {
        const ch = str[i];
        if (quote != 0) {
            if (ch == '\\' && i + 1 < str.len) {
                i += 1;
                continue;
            }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '\\' && i + 1 < str.len) {
            i += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            continue;
        }
        if (ch == '(') {
            depth_p += 1;
        } else if (ch == ')') {
            if (depth_p == 0) {
                out.deinit();
                return null;
            }
            depth_p -= 1;
        } else if (ch == '[') {
            depth_b += 1;
        } else if (ch == ']') {
            if (depth_b == 0) {
                out.deinit();
                return null;
            }
            depth_b -= 1;
        }
        if (depth_p == 0 && depth_b == 0 && ch == ',') {
            out.push(str[start..i]) catch {};
            start = i + 1;
        }
    }
    if (quote != 0) {
        out.deinit();
        return null;
    }
    out.push(str[start..str.len]) catch {};
    return out;
}

fn splitSelectorList(alloc: std.mem.Allocator, sel: []const u8): ManagedVec<[]const u8> {
    let list = ManagedVec<[]const u8>.init(alloc);
    let start: usize = 0;
    let in_bracket: i32 = 0;
    let in_paren: i32 = 0;
    let quote: u8 = 0;
    let i: usize = 0;
    while (i < sel.len) : (i += 1) {
        const ch = sel[i];
        if (quote != 0) {
            if (ch == '\\' && i + 1 < sel.len) {
                i += 1;
                continue;
            }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '\\' && i + 1 < sel.len) {
            i += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            continue;
        }
        if (ch == '[') { in_bracket += 1; continue; }
        if (ch == ']') { if (in_bracket > 0) in_bracket -= 1; continue; }
        if (ch == '(') { in_paren += 1; continue; }
        if (ch == ')') { if (in_paren > 0) in_paren -= 1; continue; }
        if (ch == ',' && in_bracket == 0 && in_paren == 0) {
            const trimmed = trimCssWs(sel[start..i]);
            if (trimmed.len > 0) list.push(trimmed) catch {};
            start = i + 1;
        }
    }
    const last = trimCssWs(sel[start..sel.len]);
    if (last.len > 0) list.push(last) catch {};
    return list;
}

fn hasTopLevelPseudoElement(sel: []const u8): bool {
    let dp: i32 = 0;
    let db: i32 = 0;
    let q: u8 = 0;
    let i: usize = 0;
    while (i < sel.len) : (i += 1) {
        const ch = sel[i];
        if (q != 0) {
            if (ch == '\\' && i + 1 < sel.len) { i += 1; continue; }
            if (ch == q) q = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { q = ch; continue; }
        if (ch == '(') { dp += 1; continue; }
        if (ch == ')') { if (dp > 0) dp -= 1; continue; }
        if (ch == '[') { db += 1; continue; }
        if (ch == ']') { if (db > 0) db -= 1; continue; }
        if (dp == 0 && db == 0 && ch == ':') {
            if (i + 1 < sel.len && sel[i + 1] == ':') return true;
            const rest = sel[i + 1 .. sel.len];
            const leg: [4][]const u8 = [ "before", "after", "first-line", "first-letter" ];
            for (l of leg) {
                if (startsWithIgnoreCaseAscii(rest, l)) {
                    if (rest.len == l.len || !isPseudoNameChar(rest[l.len])) return true;
                }
            }
        }
    }
    return false;
}

fn stripPseudoElementSelectors(alloc: std.mem.Allocator, s: []const u8): []u8 {
    let parts = splitTopLevelSelectorList(alloc, s) orelse return dupSlice(alloc, s);
    let out = OwnedBytes.init(alloc);
    let first = true;
    for (p_raw of parts.items) {
        const p = trimCssWs(p_raw);
        if (p.len > 0 && !hasTopLevelPseudoElement(p)) {
            if (!first) out.appendSlice(", ") catch {};
            out.appendSlice(p) catch {};
            first = false;
        }
    }
    return out.toOwnedSlice() catch "";
}

// ============================================================================
// JS Property & Helper Accessors
// ============================================================================

fn jsToDomStringAlloc(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return dupSlice(alloc, s);
}

fn jsToSliceAlloc(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    if (jsIsNull(val) || jsIsUndefined(val)) return null;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return null;
    }
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return dupSlice(alloc, s);
}

fn jsGetProp(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8): JSValue {
    if (obj.tag != JS_TAG_OBJECT) return jsUndefined();
    const v = JS_GetPropertyStr(ctx, obj, prop);
    if (jsIsException(v)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return jsUndefined();
    }
    return v;
}

fn jsGetPropStrAlloc(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8, alloc: std.mem.Allocator): ([]u8)? {
    const v = jsGetProp(ctx, obj, prop);
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return null;
    return jsToSliceAlloc(ctx, v, alloc);
}

fn jsGetPropInt(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8, default_val: i32): i32 {
    const v = jsGetProp(ctx, obj, prop);
    defer JS_FreeValue(ctx, v);
    if (v.tag == JS_TAG_INT) return @as(i32, @truncate(@as(i64, @bitCast(v.u.uint64))));
    if (v.tag == JS_TAG_FLOAT64) {
        let res: i32 = default_val;
        if (JS_ToInt32(ctx, &res, v) == 0) return res;
    }
    return default_val;
}

fn jsGetPropBool(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8): bool {
    const v = jsGetProp(ctx, obj, prop);
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return false;
    return JS_ToBool(ctx, v) > 0;
}

fn jsGetNid(ctx: *JSContext, obj: JSValue): i32 {
    return jsGetPropInt(ctx, obj, "_nid", -1);
}

fn jsSameNode(ctx: *JSContext, a: JSValue, b: JSValue): bool {
    if (jsIsNull(a) || jsIsUndefined(a) || jsIsNull(b) || jsIsUndefined(b)) return false;
    if (a.tag == b.tag && a.u.uint64 == b.u.uint64) return true;
    const na = jsGetNid(ctx, a);
    const nb = jsGetNid(ctx, b);
    return na > 0 && na == nb;
}

fn jsCallMethod0(ctx: *JSContext, obj: JSValue, method: [*:0]const u8): JSValue {
    if (obj.tag != JS_TAG_OBJECT) return jsUndefined();
    const f = jsGetProp(ctx, obj, method);
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return jsUndefined();
    let dummy: [1]JSValue = [jsUndefined()];
    const res = unsafe { JS_Call(ctx, f, obj, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(res)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return jsUndefined();
    }
    return res;
}

fn jsCallMethod1Str(ctx: *JSContext, obj: JSValue, method: [*:0]const u8, arg: []const u8): JSValue {
    if (obj.tag != JS_TAG_OBJECT) return jsUndefined();
    const f = jsGetProp(ctx, obj, method);
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return jsUndefined();
    let argv: [1]JSValue = [jsNewString(ctx, arg)];
    defer JS_FreeValue(ctx, argv[0]);
    const res = unsafe { JS_Call(ctx, f, obj, 1, @ptrCast(&argv[0])) };
    if (jsIsException(res)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return jsUndefined();
    }
    return res;
}

fn jsCallGlobal1(ctx: *JSContext, global_name: [*:0]const u8, arg: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const f = jsGetProp(ctx, g, global_name);
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return jsUndefined();
    let argv: [1]JSValue = [arg];
    const res = unsafe { JS_Call(ctx, f, jsUndefined(), 1, @ptrCast(&argv[0])) };
    if (jsIsException(res)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return jsUndefined();
    }
    return res;
}

fn jsHasGlobalFn(ctx: *JSContext, global_name: [*:0]const u8): bool {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const f = jsGetProp(ctx, g, global_name);
    defer JS_FreeValue(ctx, f);
    return JS_IsFunction(ctx, f);
}

fn jsGetElTagLower(ctx: *JSContext, el: JSValue, alloc: std.mem.Allocator): []u8 {
    if (ln := jsGetPropStrAlloc(ctx, el, "localName", alloc)) {
        if (ln.len > 0) {
            defer selFreeBytes(alloc, ln);
            return toLowerAsciiAlloc(alloc, ln);
        }
        selFreeBytes(alloc, ln);
    }
    if (tn := jsGetPropStrAlloc(ctx, el, "tagName", alloc)) {
        defer selFreeBytes(alloc, tn);
        return toLowerAsciiAlloc(alloc, tn);
    }
    return "";
}

fn jsGetAttr(ctx: *JSContext, el: JSValue, name: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    const res = jsCallMethod1Str(ctx, el, "getAttribute", name);
    defer JS_FreeValue(ctx, res);
    if (jsIsNull(res) || jsIsUndefined(res)) return null;
    return jsToSliceAlloc(ctx, res, alloc);
}

fn jsHasAttr(ctx: *JSContext, el: JSValue, name: []const u8): bool {
    const res = jsCallMethod1Str(ctx, el, "hasAttribute", name);
    defer JS_FreeValue(ctx, res);
    return JS_ToBool(ctx, res) > 0;
}

fn jsHasAttrAnyNs(ctx: *JSContext, el: JSValue, local_name: []const u8, alloc: std.mem.Allocator): bool {
    if (jsHasAttr(ctx, el, local_name)) return true;
    const attrs = jsGetProp(ctx, el, "attributes");
    defer JS_FreeValue(ctx, attrs);
    if (attrs.tag != JS_TAG_OBJECT) return false;
    const len_v = jsGetProp(ctx, attrs, "length");
    let len: i32 = 0;
    if (JS_ToInt32(ctx, &len, len_v) < 0) len = 0;
    JS_FreeValue(ctx, len_v);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const a = JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(i)));
        defer JS_FreeValue(ctx, a);
        if (a.tag != JS_TAG_OBJECT) continue;
        if (ln := jsGetPropStrAlloc(ctx, a, "localName", alloc)) {
            defer selFreeBytes(alloc, ln);
            if (std.ascii.eqlIgnoreCase(ln, local_name)) return true;
        } else if (an := jsGetPropStrAlloc(ctx, a, "name", alloc)) {
            defer selFreeBytes(alloc, an);
            const colon = std.mem.indexOfScalar(u8, an, ':');
            const part = if (c := colon) an[c + 1 .. an.len] else an;
            if (std.ascii.eqlIgnoreCase(part, local_name)) return true;
        }
    }
    return false;
}

fn jsGetAttrAnyNs(ctx: *JSContext, el: JSValue, local_name: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    if (v := jsGetAttr(ctx, el, local_name, alloc)) return v;
    const attrs = jsGetProp(ctx, el, "attributes");
    defer JS_FreeValue(ctx, attrs);
    if (attrs.tag != JS_TAG_OBJECT) return null;
    const len_v = jsGetProp(ctx, attrs, "length");
    let len: i32 = 0;
    if (JS_ToInt32(ctx, &len, len_v) < 0) len = 0;
    JS_FreeValue(ctx, len_v);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const a = JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(i)));
        defer JS_FreeValue(ctx, a);
        if (a.tag != JS_TAG_OBJECT) continue;
        let matched = false;
        if (ln := jsGetPropStrAlloc(ctx, a, "localName", alloc)) {
            defer selFreeBytes(alloc, ln);
            matched = std.ascii.eqlIgnoreCase(ln, local_name);
        } else if (an := jsGetPropStrAlloc(ctx, a, "name", alloc)) {
            defer selFreeBytes(alloc, an);
            const colon = std.mem.indexOfScalar(u8, an, ':');
            const part = if (c := colon) an[c + 1 .. an.len] else an;
            matched = std.ascii.eqlIgnoreCase(part, local_name);
        }
        if (matched) {
            if (val := jsGetPropStrAlloc(ctx, a, "value", alloc)) return val;
            return dupSlice(alloc, "");
        }
    }
    return null;
}

fn jsGetOwnerDocOrGlobal(ctx: *JSContext, el: JSValue): JSValue {
    const od = jsGetProp(ctx, el, "ownerDocument");
    if (od.tag == JS_TAG_OBJECT) return od;
    JS_FreeValue(ctx, od);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    return jsGetProp(ctx, g, "document");
}

fn jsNsMapHasPrefix(ctx: *JSContext, ns_map: JSValue, prefix: []const u8, out_uri: *([]u8)?, alloc: std.mem.Allocator): bool {
    if (ns_map.tag != JS_TAG_OBJECT) return false;
    const prefixes = jsGetProp(ctx, ns_map, "prefixes");
    defer JS_FreeValue(ctx, prefixes);
    if (prefixes.tag != JS_TAG_OBJECT) return false;
    const has_res = jsCallMethod1Str(ctx, prefixes, "has", prefix);
    defer JS_FreeValue(ctx, has_res);
    if (JS_ToBool(ctx, has_res) <= 0) return false;
    const get_res = jsCallMethod1Str(ctx, prefixes, "get", prefix);
    defer JS_FreeValue(ctx, get_res);
    out_uri.* = jsToSliceAlloc(ctx, get_res, alloc);
    return true;
}

fn jsNsOptsHasPrefix(ctx: *JSContext, ns_opts: JSValue, prefix: []const u8): bool {
    if (ns_opts.tag != JS_TAG_OBJECT) return false;
    const dp = jsGetProp(ctx, ns_opts, "declaredPrefixes");
    defer JS_FreeValue(ctx, dp);
    if (dp.tag != JS_TAG_OBJECT) return false;
    const has_res = jsCallMethod1Str(ctx, dp, "has", prefix);
    defer JS_FreeValue(ctx, has_res);
    return JS_ToBool(ctx, has_res) > 0;
}

// ============================================================================
// Selector Canonicalization
// ============================================================================

fn parseAnPlusBCanonical(alloc: std.mem.Allocator, anb_in: []const u8): ([]u8)? {
    const al = toLowerAsciiAlloc(alloc, anb_in);
    defer selFreeBytes(alloc, al);
    let a: i64 = 0;
    let b: i64 = 0;
    if (std.mem.eql(u8, al, "odd")) {
        a = 2;
        b = 1;
    } else if (std.mem.eql(u8, al, "even")) {
        a = 2;
        b = 0;
    } else if (v := parseInt64Decimal(al)) {
        a = 0;
        b = v;
    } else {
        // Parse [+-]?\d*n(?:\s*[+-]\s*\d+)?
        const n_pos_opt = std.mem.indexOfScalar(u8, al, 'n');
        if (n_pos_opt == null) return null;
        const n_pos = n_pos_opt.?;
        const a_part = al[0..n_pos];
        if (a_part.len == 0 || std.mem.eql(u8, a_part, "+")) {
            a = 1;
        } else if (std.mem.eql(u8, a_part, "-")) {
            a = -1;
        } else if (av := parseInt64Decimal(a_part)) {
            a = av;
        } else {
            return null;
        }
        const rest = trimCssWs(al[n_pos + 1 .. al.len]);
        if (rest.len == 0) {
            b = 0;
        } else {
            const sign_ch = rest[0];
            if (sign_ch != '+' && sign_ch != '-') return null;
            const num_str = trimCssWsStart(rest[1..rest.len]);
            if (num_str.len == 0) return null;
            for (d of num_str) {
                if (d < '0' || d > '9') return null;
            }
            const b_abs = parseInt64Decimal(num_str) ?? return null;
            b = if (sign_ch == '-') -b_abs else b_abs;
        }
    }
    let buf: [128]u8 = undefined;
    if (a == 0) {
        const s = std.fmt.bufPrint(buf[0..], "{d}", .{b}) catch return null;
        return dupSlice(alloc, s);
    }
    let out = OwnedBytes.init(alloc);
    if (a == 1) {
        out.appendByte('n') catch {};
    } else if (a == -1) {
        out.appendSlice("-n") catch {};
    } else {
        const sa = std.fmt.bufPrint(buf[0..], "{d}n", .{a}) catch return null;
        out.appendSlice(sa) catch {};
    }
    if (b > 0) {
        const sb = std.fmt.bufPrint(buf[0..], "+{d}", .{b}) catch return null;
        out.appendSlice(sb) catch {};
    } else if (b < 0) {
        const sb = std.fmt.bufPrint(buf[0..], "{d}", .{b}) catch return null;
        out.appendSlice(sb) catch {};
    }
    return out.toOwnedSlice() catch null;
}

fn findOfKeywordPos(s: []const u8): usize? {
    // Match /\s+of\s+/i
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (isCssWs(s[i])) {
            let j = i;
            while (j < s.len && isCssWs(s[j])) : (j += 1) {}
            if (j + 2 < s.len && toLowerAsciiChar(s[j]) == 'o' && toLowerAsciiChar(s[j + 1]) == 'f' && isCssWs(s[j + 2])) {
                return i;
            }
        }
    }
    return null;
}

fn isValidStateIdent(s: []const u8): bool {
    if (s.len == 0) return false;
    return consumeSelectorIdent(s, 0) == @as(isize, @intCast(s.len));
}

fn isValidVtIdent(id: []const u8): bool {
    if (id.len == 0) return false;
    const excluded: [6][]const u8 = [ "default", "unset", "initial", "inherit", "revert", "revert-layer" ];
    for (ex of excluded) {
        if (eqlIgnoreCaseAscii(id, ex)) return false;
    }
    if (id.len >= 2 && id[0] == '-' && id[1] == '-') {
        let i: usize = 2;
        while (i < id.len) : (i += 1) {
            if (!isIdentCharByte(id[i])) return false;
        }
        return true;
    }
    if (!isIdentStartByte(id[0])) return false;
    let i: usize = 1;
    while (i < id.len) : (i += 1) {
        if (!isIdentCharByte(id[i])) return false;
    }
    return true;
}

fn isSimpleAsciiStart(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

fn isSimpleAsciiIdent(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
}

fn isSimpleSingleAsciiSelector(s: []const u8): bool {
    if (s.len == 0) return false;
    if (s.len == 1 && s[0] == '*') return true;
    let i: usize = 0;
    if (s[0] == '.' || s[0] == '#') {
        if (s.len < 2) return false;
        i = 1;
    }
    if (!isSimpleAsciiStart(s[i])) return false;
    i += 1;
    while (i < s.len) : (i += 1) {
        if (!isSimpleAsciiIdent(s[i])) return false;
    }
    return true;
}

fn isSimpleAsciiSelector(s: []const u8, allow_comma: bool): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    let need_compound = true;
    while (i < s.len) {
        const c = s[i];
        if (need_compound) {
            if (c == '.' || c == '#') {
                i += 1;
                if (i >= s.len || !isSimpleAsciiStart(s[i])) return false;
                i += 1;
                while (i < s.len && isSimpleAsciiIdent(s[i])) : (i += 1) {}
                need_compound = false;
                continue;
            }
            if (!isSimpleAsciiStart(c)) return false;
            i += 1;
            while (i < s.len && isSimpleAsciiIdent(s[i])) : (i += 1) {}
            need_compound = false;
            continue;
        }
        if (c == '.' || c == '#') {
            i += 1;
            if (i >= s.len || !isSimpleAsciiStart(s[i])) return false;
            i += 1;
            while (i < s.len && isSimpleAsciiIdent(s[i])) : (i += 1) {}
            continue;
        }
        if (c == ' ') {
            if (i + 1 >= s.len) return false;
            i += 1;
            need_compound = true;
            continue;
        }
        if (allow_comma && c == ',') {
            if (i + 2 >= s.len || s[i + 1] != ' ') return false;
            i += 2;
            need_compound = true;
            continue;
        }
        return false;
    }
    return !need_compound;
}

fn canonicalizeComplexSelector(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    raw: []const u8,
    in_has: bool,
    in_func: bool,
    in_part: bool,
    ns_opts: JSValue,
): ([]u8)? {
    if (!in_part && (isSimpleSingleAsciiSelector(raw) || isSimpleAsciiSelector(raw, false))) return dupSlice(alloc, raw);
    const has_default_ns = jsGetPropBool(ctx, ns_opts, "hasDefaultNs");
    if (hasControlChars(raw)) return null;
    const s = trimCssWs(raw);
    if (s.len == 0) return null;

    let i: usize = 0;
    let out = OwnedBytes.init(alloc);
    let prev_was_combinator = false;
    let at_start = true;
    let seen_terminal_pseudo_el = false;
    let seen_part = in_part;
    let last_pseudo_el: []const u8 = "";
    let last_pseudo_el_owned: ([]u8)? = null;
    defer if (own_p := last_pseudo_el_owned) selFreeBytes(alloc, own_p);

    while (i < s.len) {
        if (isCssWs(s[i])) {
            while (i < s.len && isCssWs(s[i])) : (i += 1) {}
            if (i < s.len && s[i] != '>' && s[i] != '+' && s[i] != '~' && !prev_was_combinator && !at_start) {
                if ((seen_terminal_pseudo_el || seen_part) && s[i] != ':') {
                    out.deinit();
                    return null;
                }
                out.appendByte(' ') catch {};
                prev_was_combinator = true;
            }
            continue;
        }
        if (s[i] == '>' || s[i] == '+' || s[i] == '~') {
            if ((seen_terminal_pseudo_el || seen_part) && s[i] != ':') {
                out.deinit();
                return null;
            }
            const comb = s[i];
            i += 1;
            while (i < s.len && isCssWs(s[i])) : (i += 1) {}
            if (i >= s.len || s[i] == '>' || s[i] == '+' || s[i] == '~') {
                out.deinit();
                return null;
            }
            if (at_start) {
                if (!in_has) {
                    out.deinit();
                    return null;
                }
                out.appendByte(comb) catch {};
                out.appendByte(' ') catch {};
            } else {
                while (out.items.len > 0 && isCssWs(out.items[out.items.len - 1])) {
                    out.truncate(out.len - 1);
                }
                out.appendByte(' ') catch {};
                out.appendByte(comb) catch {};
                out.appendByte(' ') catch {};
            }
            prev_was_combinator = true;
            at_start = false;
            continue;
        }
        if ((seen_terminal_pseudo_el || seen_part) && s[i] != ':') {
            out.deinit();
            return null;
        }
        const at_simple_start = at_start || prev_was_combinator;
        at_start = false;
        prev_was_combinator = false;
        if (at_simple_start && s[i] >= '0' && s[i] <= '9') {
            out.deinit();
            return null;
        }
        if (s[i] == '\\') {
            const nx = consumeCssEscape(s, i);
            if (nx < 0) {
                out.deinit();
                return null;
            }
            const nxi = @as(usize, @intCast(nx));
            out.appendSlice(s[i..nxi]) catch {};
            i = nxi;
            continue;
        }

        // Attribute selector [...]
        if (s[i] == '[') {
            let j = i + 1;
            let q: u8 = 0;
            while (j < s.len) : (j += 1) {
                if (q != 0) {
                    if (s[j] == '\\' && j + 1 < s.len) { j += 1; continue; }
                    if (s[j] == q) q = 0;
                } else {
                    if (s[j] == '"' || s[j] == '\'') q = s[j];
                    else if (s[j] == ']') break;
                }
            }
            const inner = trimCssWs(s[i + 1 .. j]);
            if (inner.len == 0) {
                out.deinit();
                return null;
            }
            let a_pos: usize = 0;
            let attr_prefix: []const u8 = "";
            if (std.mem.startsWith(u8, inner, "*|")) {
                attr_prefix = "*|";
                a_pos = 2;
            } else if (std.mem.startsWith(u8, inner, "|")) {
                attr_prefix = "|";
                a_pos = 1;
            } else {
                const ns_end = consumeSelectorIdent(inner, 0);
                if (ns_end > 0) {
                    const nsu = @as(usize, @intCast(ns_end));
                    if (nsu < inner.len && inner[nsu] == '|' && (nsu + 1 >= inner.len || inner[nsu + 1] != '=')) {
                        attr_prefix = inner[0 .. nsu + 1];
                        a_pos = nsu + 1;
                    }
                }
            }
            const attr_end = consumeSelectorIdent(inner, a_pos);
            if (attr_end < 0) {
                out.deinit();
                return null;
            }
            const aeu = @as(usize, @intCast(attr_end));
            const attr_local = inner[a_pos..aeu];
            if (attr_local.len == 0 || (attr_prefix.len == 0 && std.mem.eql(u8, attr_local, "*")) || std.mem.eql(u8, attr_local, "*")) {
                out.deinit();
                return null;
            }
            const eff_prefix = if (std.mem.eql(u8, attr_prefix, "|")) "" else attr_prefix;
            const rest_attr = trimCssWsStart(inner[aeu..inner.len]);
            if (rest_attr.len > 0) {
                let op_len: usize = 0;
                if (rest_attr[0] == '=') {
                    op_len = 1;
                } else if (rest_attr.len >= 2 && rest_attr[1] == '=' && (rest_attr[0] == '~' || rest_attr[0] == '|' || rest_attr[0] == '^' || rest_attr[0] == '$' || rest_attr[0] == '*')) {
                    op_len = 2;
                } else {
                    out.deinit();
                    return null;
                }
                const op = rest_attr[0..op_len];
                const init_raw_attr_val = trimCssWsStart(rest_attr[op_len..rest_attr.len]);
                let raw_attr_val = init_raw_attr_val;
                let attr_val = trimCssWs(init_raw_attr_val);
                let mod_str: []const u8 = "";

                // Check optional trailing i/I/s/S modifier
                if (attr_val.len >= 2) {
                    const last_c = attr_val[attr_val.len - 1];
                    if (last_c == 'i' || last_c == 'I' || last_c == 's' || last_c == 'S') {
                        if (attr_val[0] == '"' || attr_val[0] == '\'') {
                            const qch = attr_val[0];
                            // Find closing quote
                            let qi: usize = 1;
                            while (qi < attr_val.len - 1) : (qi += 1) {
                                if (attr_val[qi] == '\\' && qi + 1 < attr_val.len - 1) { qi += 1; continue; }
                                if (attr_val[qi] == qch) break;
                            }
                            if (qi < attr_val.len - 1 && attr_val[qi] == qch) {
                                const between = trimCssWs(attr_val[qi + 1 .. attr_val.len - 1]);
                                if (between.len == 0) {
                                    attr_val = attr_val[0 .. qi + 1];
                                    raw_attr_val = attr_val;
                                    mod_str = if (last_c == 'i' || last_c == 'I') " i" else " s";
                                }
                            }
                        } else if (isCssWs(attr_val[attr_val.len - 2])) {
                            const candidate = trimCssWsEnd(attr_val[0 .. attr_val.len - 1]);
                            let has_ws = false;
                            for (cc of candidate) {
                                if (isCssWs(cc) || cc == '"' || cc == '\'') { has_ws = true; break; }
                            }
                            if (candidate.len > 0 && !has_ws) {
                                attr_val = candidate;
                                raw_attr_val = attr_val;
                                mod_str = if (last_c == 'i' || last_c == 'I') " i" else " s";
                            }
                        }
                    }
                }

                out.appendByte('[') catch {};
                out.appendSlice(eff_prefix) catch {};
                out.appendSlice(attr_local) catch {};
                out.appendSlice(op) catch {};
                if (attr_val.len >= 2 && ((attr_val[0] == '"' && attr_val[attr_val.len - 1] == '"') || (attr_val[0] == '\'' && attr_val[attr_val.len - 1] == '\''))) {
                    if (!validateQuotedCssString(attr_val)) {
                        out.deinit();
                        return null;
                    }
                    const inner_v = attr_val[1 .. attr_val.len - 1];
                    out.appendByte('"') catch {};
                    let vi: usize = 0;
                    while (vi < inner_v.len) : (vi += 1) {
                        if (inner_v[vi] == '\\' && vi + 1 < inner_v.len) {
                            if (inner_v[vi + 1] == '\'') {
                                out.appendByte('\'') catch {};
                                vi += 1;
                            } else {
                                out.appendByte(inner_v[vi]) catch {};
                                out.appendByte(inner_v[vi + 1]) catch {};
                                vi += 1;
                            }
                        } else if (inner_v[vi] == '"') {
                            out.appendSlice("\\\"") catch {};
                        } else {
                            out.appendByte(inner_v[vi]) catch {};
                        }
                    }
                    out.appendByte('"') catch {};
                } else {
                    if (!isValidUnquotedAttrIdent(raw_attr_val)) {
                        out.deinit();
                        return null;
                    }
                    out.appendByte('"') catch {};
                    for (c of attr_val) {
                        if (c == '"') out.appendSlice("\\\"") catch {}
                        else out.appendByte(c) catch {};
                    }
                    out.appendByte('"') catch {};
                }
                out.appendSlice(mod_str) catch {};
                out.appendByte(']') catch {};
            } else {
                out.appendByte('[') catch {};
                out.appendSlice(eff_prefix) catch {};
                out.appendSlice(attr_local) catch {};
                out.appendByte(']') catch {};
            }
            i = if (j < s.len) j + 1 else j;
            continue;
        }

        // Pseudo-element ::name or pseudo-class :name
        if (s[i] == ':') {
            const is_double = i + 1 < s.len && s[i + 1] == ':';
            let j = i + (if (is_double) @as(usize, 2) else @as(usize, 1));
            if (j >= s.len || !isPseudoNameChar(s[j]) || (s[j] >= '0' && s[j] <= '9')) {
                out.deinit();
                return null;
            }
            while (j < s.len && isPseudoNameChar(s[j])) : (j += 1) {}
            const p_name = toLowerAsciiAlloc(alloc, s[i..j]);
            defer selFreeBytes(alloc, p_name);

            let out_p_name: []const u8 = p_name;
            let out_p_owned: ([]u8)? = null;
            defer if (opo := out_p_owned) selFreeBytes(alloc, opo);

            if (!is_double && (std.mem.eql(u8, p_name, ":before") || std.mem.eql(u8, p_name, ":after") || std.mem.eql(u8, p_name, ":first-line") || std.mem.eql(u8, p_name, ":first-letter"))) {
                let tmp_op = selAllocBytes(alloc, p_name.len + 1) orelse {
                    out.deinit();
                    return null;
                };
                tmp_op[0] = ':';
                @memcpy(tmp_op[1..], p_name);
                out_p_owned = tmp_op;
                out_p_name = tmp_op;
            }
            const is_pseudo_el = is_double || !std.mem.eql(u8, out_p_name, p_name);

            let chained_pseudo_ok = false;
            if (seen_terminal_pseudo_el) {
                let allow_chain = false;
                if (is_double) {
                    if ((std.mem.eql(u8, p_name, "::column") || std.mem.eql(u8, p_name, "::marker")) &&
                        (std.mem.eql(u8, last_pseudo_el, "::before") || std.mem.eql(u8, last_pseudo_el, "::after")))
                    {
                        allow_chain = true;
                    } else if (std.mem.eql(u8, p_name, "::scroll-marker") && std.mem.eql(u8, last_pseudo_el, "::column")) {
                        allow_chain = true;
                    } else if (std.mem.eql(u8, last_pseudo_el, "::picker") &&
                        (std.mem.eql(u8, p_name, "::picker") || std.mem.eql(u8, p_name, "::before") || std.mem.eql(u8, p_name, "::after") || std.mem.eql(u8, p_name, "::marker") || std.mem.eql(u8, p_name, "::placeholder")))
                    {
                        allow_chain = true;
                    }
                } else {
                    if (std.mem.startsWith(u8, last_pseudo_el, "::-webkit-scrollbar") &&
                        (std.mem.eql(u8, p_name, ":hover") || std.mem.eql(u8, p_name, ":active") || std.mem.eql(u8, p_name, ":focus") ||
                        std.mem.eql(u8, p_name, ":horizontal") || std.mem.eql(u8, p_name, ":vertical") || std.mem.eql(u8, p_name, ":decrement") || std.mem.eql(u8, p_name, ":increment") ||
                        std.mem.eql(u8, p_name, ":start") || std.mem.eql(u8, p_name, ":end") || std.mem.eql(u8, p_name, ":double-button") || std.mem.eql(u8, p_name, ":single-button") ||
                        std.mem.eql(u8, p_name, ":no-button") || std.mem.eql(u8, p_name, ":corner-present") || std.mem.eql(u8, p_name, ":window-inactive")))
                    {
                        allow_chain = true;
                    } else if (std.mem.eql(u8, last_pseudo_el, "::selection") && std.mem.eql(u8, p_name, ":window-inactive")) {
                        allow_chain = true;
                    } else if (std.mem.eql(u8, last_pseudo_el, "::scroll-marker") && std.mem.eql(u8, p_name, ":target-current")) {
                        allow_chain = true;
                    } else if ((std.mem.eql(u8, last_pseudo_el, "::before") || std.mem.eql(u8, last_pseudo_el, "::after")) &&
                        (std.mem.eql(u8, p_name, ":is") || std.mem.eql(u8, p_name, ":where")))
                    {
                        allow_chain = true;
                    } else if (std.mem.eql(u8, last_pseudo_el, "::file-selector-button") &&
                        (std.mem.eql(u8, p_name, ":hover") || std.mem.eql(u8, p_name, ":focus") || std.mem.eql(u8, p_name, ":active") || std.mem.eql(u8, p_name, ":focus-visible") || std.mem.eql(u8, p_name, ":focus-within") || std.mem.eql(u8, p_name, ":is") || std.mem.eql(u8, p_name, ":where")))
                    {
                        allow_chain = true;
                    } else if (std.mem.eql(u8, last_pseudo_el, "::search-text") && (std.mem.eql(u8, p_name, ":current") || std.mem.eql(u8, p_name, ":not"))) {
                        allow_chain = true;
                    } else if (std.mem.eql(u8, last_pseudo_el, "::scroll-button") &&
                        (std.mem.eql(u8, p_name, ":focus") || std.mem.eql(u8, p_name, ":disabled") || std.mem.eql(u8, p_name, ":enabled") || std.mem.eql(u8, p_name, ":hover") || std.mem.eql(u8, p_name, ":active") || std.mem.eql(u8, p_name, ":focus-visible") || std.mem.eql(u8, p_name, ":focus-within")))
                    {
                        allow_chain = true;
                    } else if (std.mem.eql(u8, last_pseudo_el, "::slotted") && (std.mem.eql(u8, p_name, ":is") || std.mem.eql(u8, p_name, ":where"))) {
                        allow_chain = true;
                    } else if ((std.mem.eql(u8, last_pseudo_el, "::view-transition-group") ||
                        std.mem.eql(u8, last_pseudo_el, "::view-transition-image-pair") ||
                        std.mem.eql(u8, last_pseudo_el, "::view-transition-new") ||
                        std.mem.eql(u8, last_pseudo_el, "::view-transition-old")) && std.mem.eql(u8, p_name, ":only-child"))
                    {
                        allow_chain = true;
                    }
                }
                if (is_double && std.mem.eql(u8, last_pseudo_el, "::slotted") &&
                    (std.mem.eql(u8, p_name, "::before") || std.mem.eql(u8, p_name, "::after") || std.mem.eql(u8, p_name, "::details-content") ||
                    std.mem.eql(u8, p_name, "::file-selector-button") || std.mem.eql(u8, p_name, "::placeholder") || std.mem.eql(u8, p_name, "::marker") ||
                    std.mem.eql(u8, p_name, "::picker") || std.mem.eql(u8, p_name, "::picker-icon") || std.mem.eql(u8, p_name, "::checkmark") || std.mem.eql(u8, p_name, "::backdrop")))
                {
                    allow_chain = true;
                }
                if (!allow_chain) {
                    out.deinit();
                    return null;
                }
                chained_pseudo_ok = true;
            }
            if (seen_part && !seen_terminal_pseudo_el && isPartDisallowedPseudo(p_name)) {
                out.deinit();
                return null;
            }
            if (is_double) {
                const is_webkit = std.mem.startsWith(u8, p_name, "::-webkit-") && !std.mem.eql(u8, p_name, "::-webkit-autofill");
                if (in_func || (!isKnownPseudoElement(p_name) && !is_webkit)) {
                    out.deinit();
                    return null;
                }
            } else {
                if (!isKnownPseudoClass(p_name) && !chained_pseudo_ok) {
                    out.deinit();
                    return null;
                }
            }

            if (j < s.len && s[j] == '(') {
                if (std.mem.eql(u8, p_name, "::view-transition") || std.mem.eql(u8, p_name, ":current")) {
                    out.deinit();
                    return null;
                }
                if (!isRequiredFuncPseudo(p_name) && !std.mem.eql(u8, p_name, ":host") && !std.mem.eql(u8, p_name, ":host-context") &&
                    !std.mem.eql(u8, p_name, ":has-slotted") && !std.mem.eql(u8, p_name, ":heading") &&
                    !std.mem.eql(u8, p_name, "::highlight") && !std.mem.eql(u8, p_name, "::cue"))
                {
                    out.deinit();
                    return null;
                }
                let k = j + 1;
                let dp: i32 = 1;
                let q: u8 = 0;
                while (k < s.len && dp > 0) {
                    if (s[k] == '\\' && k + 1 < s.len) { k += 2; continue; }
                    if (q != 0) {
                        if (s[k] == q) q = 0;
                    } else {
                        if (s[k] == '"' || s[k] == '\'') q = s[k];
                        else if (s[k] == '(') dp += 1;
                        else if (s[k] == ')') dp -= 1;
                    }
                    k += 1;
                }
                const closed_at_eof = (dp > 0 && k == s.len);
                if (dp != 0 && !closed_at_eof) {
                    out.deinit();
                    return null;
                }
                const raw_inner = s[j + 1 .. (if (closed_at_eof) k else k - 1)];
                const inner = trimCssWs(raw_inner);
                if (isNonEmptyFuncPseudo(p_name) && inner.len == 0) {
                    out.deinit();
                    return null;
                }
                if (std.mem.eql(u8, p_name, ":has") && in_has) {
                    out.deinit();
                    return null;
                }

                if (std.mem.eql(u8, p_name, "::part")) {
                    let p_out = OwnedBytes.init(alloc);
                    defer p_out.deinit();
                    let pi: usize = 0;
                    while (pi < raw_inner.len && isCssWs(raw_inner[pi])) : (pi += 1) {}
                    let in_ws = false;
                    while (pi < raw_inner.len) {
                        if (raw_inner[pi] == '\\' && pi + 1 < raw_inner.len) {
                            if (in_ws && p_out.items.len > 0) p_out.appendByte(' ') catch {};
                            in_ws = false;
                            p_out.appendByte(raw_inner[pi]) catch {};
                            p_out.appendByte(raw_inner[pi + 1]) catch {};
                            pi += 2;
                        } else if (isCssWs(raw_inner[pi])) {
                            in_ws = true;
                            pi += 1;
                        } else {
                            if (in_ws && p_out.items.len > 0) p_out.appendByte(' ') catch {};
                            in_ws = false;
                            p_out.appendByte(raw_inner[pi]) catch {};
                            pi += 1;
                        }
                    }
                    if (p_out.items.len == 0) {
                        out.deinit();
                        return null;
                    }
                    let it = std.mem.splitScalar(u8, p_out.items, ' ');
                    while (pn := it.next()) {
                        if (pn.len == 0 || consumeSelectorIdent(pn, 0) != @as(isize, @intCast(pn.len))) {
                            out.deinit();
                            return null;
                        }
                    }
                    out.appendSlice("::part(") catch {};
                    out.appendSlice(p_out.items) catch {};
                    out.appendByte(')') catch {};
                    seen_part = true;
                    i = k;
                    continue;
                }

                if (std.mem.eql(u8, p_name, "::slotted")) {
                    const sub = canonicalizeComplexSelector(ctx, alloc, inner, false, true, false, ns_opts) orelse {
                        out.deinit();
                        return null;
                    };
                    defer selFreeBytes(alloc, sub);
                    // Must be a compound selector (no top-level combinators outside [] and ())
                    if (hasTopLevelCombinatorOutsideBracketsParens(sub)) {
                        out.deinit();
                        return null;
                    }
                    out.appendSlice("::slotted(") catch {};
                    out.appendSlice(sub) catch {};
                    out.appendByte(')') catch {};
                    seen_terminal_pseudo_el = true;
                    if (old := last_pseudo_el_owned) selFreeBytes(alloc, old);
                    last_pseudo_el_owned = dupSlice(alloc, "::slotted");
                    last_pseudo_el = last_pseudo_el_owned.?;
                } else if (std.mem.eql(u8, p_name, ":host") || std.mem.eql(u8, p_name, ":host-context")) {
                    if (inner.len == 0) { out.deinit(); return null; }
                    const sub = canonicalizeComplexSelector(ctx, alloc, inner, false, true, false, ns_opts) orelse {
                        out.deinit();
                        return null;
                    };
                    defer selFreeBytes(alloc, sub);
                    if (hasTopLevelCombinatorOutsideBracketsParens(sub)) {
                        out.deinit();
                        return null;
                    }
                    out.appendSlice(p_name) catch {};
                    out.appendByte('(') catch {};
                    out.appendSlice(sub) catch {};
                    out.appendByte(')') catch {};
                } else if (std.mem.eql(u8, p_name, ":has-slotted")) {
                    if (inner.len == 0) { out.deinit(); return null; }
                    const sub = canonicalizeComplexSelector(ctx, alloc, inner, false, true, false, ns_opts) orelse {
                        out.deinit();
                        return null;
                    };
                    defer selFreeBytes(alloc, sub);
                    if (hasTopLevelSpaceOrChildOutsideBracketsParens(sub)) {
                        out.deinit();
                        return null;
                    }
                    out.appendSlice(":has-slotted(") catch {};
                    out.appendSlice(sub) catch {};
                    out.appendByte(')') catch {};
                } else if (std.mem.eql(u8, p_name, ":is") || std.mem.eql(u8, p_name, ":where")) {
                    out.appendSlice(p_name) catch {};
                    out.appendByte('(') catch {};
                    if (inner.len > 0) {
                        let items = splitTopLevelSelectorList(alloc, inner) orelse { out.deinit(); return null; };
                        let first_k = true;
                        for (item of items.items) {
                            const allow_pseudo = std.mem.eql(u8, last_pseudo_el, "::slotted") &&
                                std.mem.eql(u8, p_name, ":where") &&
                                isSlottedWherePseudoEl(trimCssWs(item));
                            if (c := canonicalizeComplexSelector(ctx, alloc, item, in_has, !allow_pseudo, false, ns_opts)) {
                                defer selFreeBytes(alloc, c);
                                if (!first_k) out.appendSlice(", ") catch {};
                                out.appendSlice(c) catch {};
                                first_k = false;
                            }
                        }
                    }
                    out.appendByte(')') catch {};
                } else if (std.mem.eql(u8, p_name, ":not") && seen_part && !seen_terminal_pseudo_el) {
                    if (inner.len == 0) { out.deinit(); return null; }
                    let items = splitTopLevelSelectorList(alloc, inner) orelse { out.deinit(); return null; };
                    out.appendSlice(":not(") catch {};
                    let first_k = true;
                    for (item of items.items) {
                        const c = canonicalizeComplexSelector(ctx, alloc, item, in_has, true, true, ns_opts) orelse {
                            out.deinit();
                            return null;
                        };
                        defer selFreeBytes(alloc, c);
                        if (!first_k) out.appendSlice(", ") catch {};
                        out.appendSlice(c) catch {};
                        first_k = false;
                    }
                    out.appendByte(')') catch {};
                } else if (isFuncSelectorPseudo(p_name)) {
                    out.appendSlice(p_name) catch {};
                    out.appendByte('(') catch {};
                    if (inner.len > 0) {
                        const sub = canonicalizeSelectorList(ctx, alloc, inner, std.mem.eql(u8, p_name, ":has"), true, ns_opts) orelse {
                            out.deinit();
                            return null;
                        };
                        defer selFreeBytes(alloc, sub);
                        out.appendSlice(sub) catch {};
                    }
                    out.appendByte(')') catch {};
                } else if (std.mem.eql(u8, p_name, ":dir")) {
                    if (inner.len == 0 || consumeSelectorIdent(inner, 0) != @as(isize, @intCast(inner.len))) {
                        out.deinit();
                        return null;
                    }
                    out.appendSlice(":dir(") catch {};
                    out.appendSlice(inner) catch {};
                    out.appendByte(')') catch {};
                } else if (std.mem.eql(u8, p_name, ":state")) {
                    if (!isValidStateIdent(inner)) { out.deinit(); return null; }
                    out.appendSlice(":state(") catch {};
                    out.appendSlice(inner) catch {};
                    out.appendByte(')') catch {};
                } else if (std.mem.eql(u8, p_name, ":nth-child") || std.mem.eql(u8, p_name, ":nth-last-child") ||
                    std.mem.eql(u8, p_name, ":nth-of-type") || std.mem.eql(u8, p_name, ":nth-last-of-type"))
                {
                    let anb_part = inner;
                    let of_part: ([]const u8)? = null;
                    if (std.mem.eql(u8, p_name, ":nth-child") || std.mem.eql(u8, p_name, ":nth-last-child")) {
                        if (of_pos := findOfKeywordPos(inner)) {
                            anb_part = trimCssWs(inner[0..of_pos]);
                            let j_of = of_pos;
                            while (j_of < inner.len && isCssWs(inner[j_of])) : (j_of += 1) {}
                            j_of += 2; // skip "of"
                            of_part = trimCssWs(inner[j_of..inner.len]);
                        }
                    }
                    const anb_str = parseAnPlusBCanonical(alloc, anb_part) orelse {
                        out.deinit();
                        return null;
                    };
                    defer selFreeBytes(alloc, anb_str);
                    out.appendSlice(p_name) catch {};
                    out.appendByte('(') catch {};
                    out.appendSlice(anb_str) catch {};
                    if (of_p := of_part) {
                        const sub = canonicalizeSelectorList(ctx, alloc, of_p, in_has, true, ns_opts) orelse {
                            out.deinit();
                            return null;
                        };
                        defer selFreeBytes(alloc, sub);
                        out.appendSlice(" of ") catch {};
                        out.appendSlice(sub) catch {};
                    }
                    out.appendByte(')') catch {};
                } else if (std.mem.eql(u8, p_name, ":heading")) {
                    if (inner.len == 0) { out.deinit(); return null; }
                    let h_items = splitTopLevelSelectorList(alloc, inner) orelse { out.deinit(); return null; };
                    if (h_items.items.len == 0) { out.deinit(); return null; }
                    out.appendSlice(":heading(") catch {};
                    let first_h = true;
                    let buf: [32]u8 = undefined;
                    for (hi_raw of h_items.items) {
                        const h_tok = trimCssWs(hi_raw);
                        const hv = parseInt64Decimal(h_tok) orelse {
                            out.deinit();
                            return null;
                        };
                        const hs = std.fmt.bufPrint(buf[0..], "{d}", .{hv}) catch return null;
                        if (!first_h) out.appendSlice(", ") catch {};
                        out.appendSlice(hs) catch {};
                        first_h = false;
                    }
                    out.appendByte(')') catch {};
                } else if (std.mem.eql(u8, p_name, "::scroll-button")) {
                    const sb_arg = toLowerAsciiAlloc(alloc, inner);
                    defer selFreeBytes(alloc, sb_arg);
                    const valid_sb = std.mem.eql(u8, sb_arg, "*") || std.mem.eql(u8, sb_arg, "up") ||
                        std.mem.eql(u8, sb_arg, "down") || std.mem.eql(u8, sb_arg, "left") ||
                        std.mem.eql(u8, sb_arg, "right") || std.mem.eql(u8, sb_arg, "block-start") ||
                        std.mem.eql(u8, sb_arg, "block-end") || std.mem.eql(u8, sb_arg, "inline-start") ||
                        std.mem.eql(u8, sb_arg, "inline-end");
                    if (!valid_sb) { out.deinit(); return null; }
                    out.appendSlice("::scroll-button(") catch {};
                    out.appendSlice(sb_arg) catch {};
                    out.appendByte(')') catch {};
                    seen_terminal_pseudo_el = true;
                    if (old := last_pseudo_el_owned) selFreeBytes(alloc, old);
                    last_pseudo_el_owned = dupSlice(alloc, "::scroll-button");
                    last_pseudo_el = last_pseudo_el_owned.?;
                } else if (std.mem.eql(u8, p_name, "::view-transition-group") ||
                    std.mem.eql(u8, p_name, "::view-transition-image-pair") ||
                    std.mem.eql(u8, p_name, "::view-transition-new") ||
                    std.mem.eql(u8, p_name, "::view-transition-old"))
                {
                    if (inner.len == 0) { out.deinit(); return null; }
                    for (c of inner) {
                        if (isCssWs(c) || c == ',' || c == '>' || c == '+' || c == '~' || c == '#' || c == '(' || c == ')' || c == '[' || c == ']') {
                            out.deinit();
                            return null;
                        }
                    }
                    let vt_it = std.mem.splitScalar(u8, inner, '.');
                    let vi: usize = 0;
                    while (vp := vt_it.next()) : (vi += 1) {
                        if (vi == 0) {
                            if (!std.mem.eql(u8, vp, "*") && !isValidVtIdent(vp)) {
                                out.deinit();
                                return null;
                            }
                        } else {
                            if (!isValidVtIdent(vp)) {
                                out.deinit();
                                return null;
                            }
                        }
                    }
                    out.appendSlice(p_name) catch {};
                    out.appendByte('(') catch {};
                    out.appendSlice(inner) catch {};
                    out.appendByte(')') catch {};
                    seen_terminal_pseudo_el = true;
                    if (old := last_pseudo_el_owned) selFreeBytes(alloc, old);
                    last_pseudo_el_owned = dupSlice(alloc, p_name);
                    last_pseudo_el = last_pseudo_el_owned.?;
                } else if (std.mem.eql(u8, p_name, "::picker")) {
                    if (!eqlIgnoreCaseAscii(inner, "select")) { out.deinit(); return null; }
                    out.appendSlice("::picker(select)") catch {};
                    seen_terminal_pseudo_el = true;
                    if (old := last_pseudo_el_owned) selFreeBytes(alloc, old);
                    last_pseudo_el_owned = dupSlice(alloc, "::picker");
                    last_pseudo_el = last_pseudo_el_owned.?;
                } else {
                    out.appendSlice(p_name) catch {};
                    out.appendByte('(') catch {};
                    out.appendSlice(inner) catch {};
                    out.appendByte(')') catch {};
                    if (is_double && !std.mem.eql(u8, p_name, "::part")) {
                        seen_terminal_pseudo_el = true;
                        if (old := last_pseudo_el_owned) selFreeBytes(alloc, old);
                        last_pseudo_el_owned = dupSlice(alloc, p_name);
                        last_pseudo_el = last_pseudo_el_owned.?;
                    }
                }
                i = k;
                continue;
            } else {
                if (isRequiredFuncPseudo(p_name)) {
                    out.deinit();
                    return null;
                }
                out.appendSlice(out_p_name) catch {};
                if (is_pseudo_el && !std.mem.eql(u8, out_p_name, "::part")) {
                    seen_terminal_pseudo_el = true;
                    if (old := last_pseudo_el_owned) selFreeBytes(alloc, old);
                    last_pseudo_el_owned = dupSlice(alloc, out_p_name);
                    last_pseudo_el = last_pseudo_el_owned.?;
                }
                i = j;
                continue;
            }
        }

        // Class (.ident) and ID (#ident)
        if (s[i] == '.' || s[i] == '#') {
            const ch = s[i];
            const nx = consumeSelectorIdent(s, i + 1);
            if (nx < 0) {
                out.deinit();
                return null;
            }
            const nxi = @as(usize, @intCast(nx));
            out.appendByte(ch) catch {};
            out.appendSlice(s[i + 1 .. nxi]) catch {};
            i = nxi;
            continue;
        }

        // Universal *|*, *|ident, *
        if (i + 3 <= s.len && std.mem.eql(u8, s[i .. i + 3], "*|*")) {
            if (!at_simple_start) { out.deinit(); return null; }
            if (has_default_ns) {
                out.appendSlice("*|*") catch {};
            } else {
                const next_ch: u8 = if (i + 3 < s.len) s[i + 3] else 0;
                if (next_ch == ':' || next_ch == '.' || next_ch == '#' || next_ch == '[') {
                    // elided
                } else {
                    out.appendByte('*') catch {};
                }
            }
            i += 3;
            continue;
        }
        if (i + 2 <= s.len && std.mem.eql(u8, s[i .. i + 2], "*|")) {
            if (!at_simple_start) { out.deinit(); return null; }
            const nx = consumeSelectorIdent(s, i + 2);
            if (nx < 0) { out.deinit(); return null; }
            const nxi = @as(usize, @intCast(nx));
            if (has_default_ns) out.appendSlice("*|") catch {};
            out.appendSlice(s[i + 2 .. nxi]) catch {};
            i = nxi;
            continue;
        }
        if (s[i] == '|') {
            if (!at_simple_start) { out.deinit(); return null; }
            if (i + 1 < s.len && s[i + 1] == '*') {
                out.appendSlice("|*") catch {};
                i += 2;
                continue;
            }
            const nx = consumeSelectorIdent(s, i + 1);
            if (nx < 0) { out.deinit(); return null; }
            const nxi = @as(usize, @intCast(nx));
            out.appendByte('|') catch {};
            out.appendSlice(s[i + 1 .. nxi]) catch {};
            i = nxi;
            continue;
        }
        if (s[i] == '*') {
            if (!at_simple_start) { out.deinit(); return null; }
            const next_ch: u8 = if (i + 1 < s.len) s[i + 1] else 0;
            if (next_ch == '.' || next_ch == '#' || next_ch == '[' || next_ch == ':') {
                i += 1;
                continue;
            }
            out.appendByte('*') catch {};
            i += 1;
            continue;
        }

        // Type selector / named namespace prefix
        if (s[i] == '-' || isIdentStartByte(s[i])) {
            const nx = consumeSelectorIdent(s, i);
            if (nx < 0) { out.deinit(); return null; }
            const nxi = @as(usize, @intCast(nx));
            if (nxi < s.len && s[nxi] == '|') {
                if (!at_simple_start) { out.deinit(); return null; }
                const prefix = s[i..nxi];
                if (!jsNsOptsHasPrefix(ctx, ns_opts, prefix)) {
                    out.deinit();
                    return null;
                }
                if (nxi + 1 < s.len && s[nxi + 1] == '*') {
                    out.appendSlice(prefix) catch {};
                    out.appendSlice("|*") catch {};
                    i = nxi + 2;
                    continue;
                }
                const nx2 = consumeSelectorIdent(s, nxi + 1);
                if (nx2 < 0) { out.deinit(); return null; }
                const nx2i = @as(usize, @intCast(nx2));
                out.appendSlice(prefix) catch {};
                out.appendByte('|') catch {};
                out.appendSlice(s[nxi + 1 .. nx2i]) catch {};
                i = nx2i;
                continue;
            }
            out.appendSlice(s[i..nxi]) catch {};
            i = nxi;
            continue;
        }

        if (s[i] == '&') {
            out.appendByte('&') catch {};
            i += 1;
            continue;
        }
        const ch = s[i];
        if (ch == '!' || ch == '@' || ch == '$' || ch == '%' || ch == '^' || ch == ';' ||
            ch == '{' || ch == '}' || ch == '(' || ch == ')' || ch == ']' || ch == '=' ||
            ch == '<' || ch == '>' || ch == '?' || ch == '`' || ch == '"' || ch == '\'' || ch == '/')
        {
            out.deinit();
            return null;
        }
        out.appendByte(ch) catch {};
        i += 1;
    }

    if (prev_was_combinator) {
        out.deinit();
        return null;
    }
    const res = trimCssWs(out.items);
    const final_slice = dupSlice(alloc, res);
    out.deinit();
    return final_slice;
}

fn hasTopLevelCombinatorOutsideBracketsParens(s: []const u8): bool {
    let db: i32 = 0;
    let dp: i32 = 0;
    let q: u8 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (q != 0) {
            if (c == '\\' && i + 1 < s.len) { i += 1; continue; }
            if (c == q) q = 0;
            continue;
        }
        if (c == '\\' && i + 1 < s.len) { i += 1; continue; }
        if (c == '"' || c == '\'') { q = c; continue; }
        if (c == '[') { db += 1; continue; }
        if (c == ']') { if (db > 0) db -= 1; continue; }
        if (c == '(') { dp += 1; continue; }
        if (c == ')') { if (dp > 0) dp -= 1; continue; }
        if (db == 0 && dp == 0 && (isCssWs(c) || c == '>' || c == '+' || c == '~')) return true;
    }
    return false;
}

fn hasTopLevelSpaceOrChildOutsideBracketsParens(s: []const u8): bool {
    let db: i32 = 0;
    let dp: i32 = 0;
    let q: u8 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (q != 0) {
            if (c == '\\' && i + 1 < s.len) { i += 1; continue; }
            if (c == q) q = 0;
            continue;
        }
        if (c == '\\' && i + 1 < s.len) { i += 1; continue; }
        if (c == '"' || c == '\'') { q = c; continue; }
        if (c == '[') { db += 1; continue; }
        if (c == ']') { if (db > 0) db -= 1; continue; }
        if (c == '(') { dp += 1; continue; }
        if (c == ')') { if (dp > 0) dp -= 1; continue; }
        if (db == 0 && dp == 0 && c == '>') return true;
        if (db == 0 && dp == 0 && isCssWs(c)) {
            // Check if whitespace is only surrounding + or ~
            let k = i;
            while (k < s.len && isCssWs(s[k])) : (k += 1) {}
            const next_is_sib = k < s.len && (s[k] == '+' || s[k] == '~');
            const prev_is_sib = i > 0 && (s[i - 1] == '+' || s[i - 1] == '~');
            if (!next_is_sib && !prev_is_sib) return true;
        }
    }
    return false;
}

fn isSlottedWherePseudoEl(s: []const u8): bool {
    return eqlIgnoreCaseAscii(s, "::before") ||
        eqlIgnoreCaseAscii(s, "::after") ||
        eqlIgnoreCaseAscii(s, "::marker") ||
        eqlIgnoreCaseAscii(s, "::placeholder") ||
        eqlIgnoreCaseAscii(s, "::file-selector-button") ||
        eqlIgnoreCaseAscii(s, "::details-content") ||
        eqlIgnoreCaseAscii(s, "::picker-icon") ||
        eqlIgnoreCaseAscii(s, "::backdrop");
}

fn canonicalizeSelectorList(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    selector: []const u8,
    in_has: bool,
    in_func: bool,
    ns_opts: JSValue,
): ([]u8)? {
    if (isSimpleSingleAsciiSelector(selector) || isSimpleAsciiSelector(selector, true)) return dupSlice(alloc, selector);
    const prep = preprocessCssInput(alloc, selector);
    defer selFreeBytes(alloc, prep);
    if (hasControlChars(prep)) return null;
    const no_comments = stripSelectorComments(alloc, prep) orelse return null;
    defer if (no_comments.ptr != prep.ptr) selFreeBytes(alloc, no_comments);
    let parts = splitTopLevelSelectorList(alloc, trimCssWs(no_comments)) orelse return null;
    defer parts.deinit();
    if (parts.items.len == 0) return null;

    let out = OwnedBytes.init(alloc);
    let first = true;
    for (p of parts.items) {
        const c = canonicalizeComplexSelector(ctx, alloc, p, in_has, in_func, false, ns_opts) orelse {
            out.deinit();
            return null;
        };
        defer selFreeBytes(alloc, c);
        if (!first) out.appendSlice(", ") catch {};
        out.appendSlice(c) catch {};
        first = false;
    }
    return out.toOwnedSlice() catch null;
}

// ============================================================================
// DOM Validity & Matching Engine
// ============================================================================

const ValidityState = enum {
    none,
    valid,
    invalid,
};

fn getElementValidityState(ctx: *JSContext, el: JSValue, alloc: std.mem.Allocator, depth: usize): ValidityState {
    if (depth > 256 || jsGetPropInt(ctx, el, "nodeType", 0) != 1) return .none;
    const tag = jsGetElTagLower(ctx, el, alloc);
    defer if (tag.len > 0) selFreeBytes(alloc, tag);

    if (std.mem.eql(u8, tag, "fieldset") || std.mem.eql(u8, tag, "form")) {
        let stack = ManagedVec<JSValue>.init(alloc);
        defer {
            for (sv of stack.items) JS_FreeValue(ctx, sv);
            stack.deinit();
        }
        let c = jsGetProp(ctx, el, "firstElementChild");
        while (c.tag == JS_TAG_OBJECT) {
            stack.push(JS_DupValue(ctx, c)) catch {};
            const nx = jsGetProp(ctx, c, "nextElementSibling");
            JS_FreeValue(ctx, c);
            c = nx;
        }
        JS_FreeValue(ctx, c);

        while (stack.items.len > 0) {
            const cur = stack.pop().?;
            defer JS_FreeValue(ctx, cur);
            const c_tag = jsGetElTagLower(ctx, cur, alloc);
            const is_fs_or_form = std.mem.eql(u8, c_tag, "fieldset") || std.mem.eql(u8, c_tag, "form");
            if (c_tag.len > 0) selFreeBytes(alloc, c_tag);
            if (!is_fs_or_form && getElementValidityState(ctx, cur, alloc, depth + 1) == .invalid) {
                return .invalid;
            }
            let ch = jsGetProp(ctx, cur, "firstElementChild");
            while (ch.tag == JS_TAG_OBJECT) {
                stack.push(JS_DupValue(ctx, ch)) catch {};
                const nx = jsGetProp(ctx, ch, "nextElementSibling");
                JS_FreeValue(ctx, ch);
                ch = nx;
            }
            JS_FreeValue(ctx, ch);
        }

        if (std.mem.eql(u8, tag, "form")) {
            const elems = jsGetProp(ctx, el, "elements");
            defer JS_FreeValue(ctx, elems);
            if (elems.tag == JS_TAG_OBJECT) {
                const len = jsGetPropInt(ctx, elems, "length", 0);
                let k: i32 = 0;
                while (k < len) : (k += 1) {
                    const ctrl = JS_GetPropertyUint32(ctx, elems, @as(u32, @intCast(k)));
                    defer JS_FreeValue(ctx, ctrl);
                    if (ctrl.tag == JS_TAG_OBJECT && getElementValidityState(ctx, ctrl, alloc, depth + 1) == .invalid) {
                        return .invalid;
                    }
                }
            }
        }
        return .valid;
    }

    const is_control = std.mem.eql(u8, tag, "input") || std.mem.eql(u8, tag, "select") ||
        std.mem.eql(u8, tag, "textarea") || std.mem.eql(u8, tag, "button") || std.mem.eql(u8, tag, "output");
    let wv_val = jsGetProp(ctx, el, "willValidate");
    let val_obj = jsGetProp(ctx, el, "validity");
    let valid_prop = jsGetProp(ctx, val_obj, "valid");
    if (!is_control && (wv_val.tag != JS_TAG_BOOL || val_obj.tag != JS_TAG_OBJECT || valid_prop.tag != JS_TAG_BOOL)) {
        const fi = jsGetProp(ctx, el, "_capsurf_form_internals");
        if (fi.tag == JS_TAG_OBJECT) {
            JS_FreeValue(ctx, wv_val);
            JS_FreeValue(ctx, val_obj);
            JS_FreeValue(ctx, valid_prop);
            wv_val = jsGetProp(ctx, fi, "willValidate");
            val_obj = jsGetProp(ctx, fi, "validity");
            valid_prop = jsGetProp(ctx, val_obj, "valid");
        }
        JS_FreeValue(ctx, fi);
    }
    defer JS_FreeValue(ctx, wv_val);
    defer JS_FreeValue(ctx, val_obj);
    defer JS_FreeValue(ctx, valid_prop);

    if (is_control || (wv_val.tag == JS_TAG_BOOL && val_obj.tag == JS_TAG_OBJECT && valid_prop.tag == JS_TAG_BOOL)) {
        if (wv_val.tag == JS_TAG_BOOL && JS_ToBool(ctx, wv_val) == 0) return .none;
        if (valid_prop.tag == JS_TAG_BOOL) {
            return if (JS_ToBool(ctx, valid_prop) > 0) .valid else .invalid;
        }
        return .valid;
    }
    return .none;
}

fn splitComplexSelector(alloc: std.mem.Allocator, sel: []const u8): ManagedVec<[]u8> {
    let parts = ManagedVec<[]u8>.init(alloc);
    let buf = OwnedBytes.init(alloc);
    defer buf.deinit();

    let i: usize = 0;
    let in_bracket: i32 = 0;
    let in_paren: i32 = 0;
    let quote: u8 = 0;

    while (i < sel.len) {
        const ch = sel[i];
        if (quote != 0) {
            buf.appendByte(ch) catch {};
            if (ch == quote) quote = 0;
            i += 1;
            continue;
        }
        if (ch == '\\') {
            const nx = consumeCssEscape(sel, i);
            if (nx > @as(isize, @intCast(i))) {
                const nxi = @as(usize, @intCast(nx));
                buf.appendSlice(sel[i..nxi]) catch {};
                i = nxi;
                continue;
            }
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            buf.appendByte(ch) catch {};
            i += 1;
            continue;
        }
        if (ch == '[') { in_bracket += 1; buf.appendByte(ch) catch {}; i += 1; continue; }
        if (ch == ']') { if (in_bracket > 0) in_bracket -= 1; buf.appendByte(ch) catch {}; i += 1; continue; }
        if (ch == '(') { in_paren += 1; buf.appendByte(ch) catch {}; i += 1; continue; }
        if (ch == ')') { if (in_paren > 0) in_paren -= 1; buf.appendByte(ch) catch {}; i += 1; continue; }
        if (in_bracket == 0 && in_paren == 0 && (ch == '>' || ch == '+' || ch == '~' || isCssWs(ch))) {
            const bt = trimCssWs(buf.items);
            if (bt.len > 0) parts.push(dupSlice(alloc, bt)) catch {};
            buf.clearRetainingCapacity();
            let comb: u8 = ' ';
            while (i < sel.len && isCssWs(sel[i])) : (i += 1) {}
            if (i < sel.len && (sel[i] == '>' || sel[i] == '+' || sel[i] == '~')) {
                comb = sel[i];
                i += 1;
                while (i < sel.len && isCssWs(sel[i])) : (i += 1) {}
            }
            if (parts.items.len > 0 && i < sel.len) {
                let c_slice = selAllocBytes(alloc, 1) orelse continue;
                c_slice[0] = comb;
                parts.push(c_slice) catch {};
            }
            continue;
        }
        buf.appendByte(ch) catch {};
        i += 1;
    }
    const last = trimCssWs(buf.items);
    if (last.len > 0) parts.push(dupSlice(alloc, last)) catch {};
    return parts;
}

fn freeSplitComplexParts(alloc: std.mem.Allocator, parts: *ManagedVec<[]u8>) {
    for (p of parts.items) selFreeBytes(alloc, p);
    parts.deinit();
}

fn getParentOrHost(ctx: *JSContext, n: JSValue): JSValue {
    const pe = jsGetProp(ctx, n, "parentElement");
    if (pe.tag == JS_TAG_OBJECT) return pe;
    JS_FreeValue(ctx, pe);
    const pn = jsGetProp(ctx, n, "parentNode");
    if (pn.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, pn);
        return jsNull();
    }
    const nt = jsGetPropInt(ctx, pn, "nodeType", 0);
    if (nt == 1) return pn;
    if (nt == 11) {
        const host = jsGetProp(ctx, pn, "host");
        JS_FreeValue(ctx, pn);
        if (host.tag == JS_TAG_OBJECT) return host;
        JS_FreeValue(ctx, host);
        return jsNull();
    }
    JS_FreeValue(ctx, pn);
    return jsNull();
}

fn matchesNthChild(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    el: JSValue,
    expr_raw: []const u8,
    from_last: bool,
    of_type: bool,
    scope_root: JSValue,
    ns_map: JSValue,
): bool {
    let anb_raw = trimCssWs(expr_raw);
    let of_sel: []const u8 = "";
    if (!of_type) {
        if (of_pos := findOfKeywordPos(anb_raw)) {
            let j_of = of_pos;
            while (j_of < anb_raw.len && isCssWs(anb_raw[j_of])) : (j_of += 1) {}
            j_of += 2;
            of_sel = trimCssWs(anb_raw[j_of..anb_raw.len]);
            anb_raw = trimCssWs(anb_raw[0..of_pos]);
        }
    }
    if (of_sel.len > 0 && !matchesElementSelectorInternal(ctx, alloc, el, of_sel, scope_root, true, ns_map)) {
        return false;
    }

    const p = jsGetProp(ctx, el, "parentNode");
    defer JS_FreeValue(ctx, p);
    let idx: i64 = 0;
    let total: i64 = 0;

    if (p.tag != JS_TAG_OBJECT || jsGetPropInt(ctx, p, "nodeType", 0) == 9) {
        idx = 1;
        total = 1;
    } else {
        const el_tag = if (of_type) jsGetElTagLower(ctx, el, alloc) else "";
        defer if (el_tag.len > 0) selFreeBytes(alloc, el_tag);

        let kids = jsGetProp(ctx, p, "_children");
        if (kids.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, kids);
            kids = jsGetProp(ctx, p, "childNodes");
        }
        defer JS_FreeValue(ctx, kids);
        if (kids.tag == JS_TAG_OBJECT) {
            const klen = jsGetPropInt(ctx, kids, "length", 0);
            let ki: i32 = 0;
            while (ki < klen) : (ki += 1) {
                const kch = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(ki)));
                defer JS_FreeValue(ctx, kch);
                if (kch.tag == JS_TAG_OBJECT && jsGetPropInt(ctx, kch, "nodeType", 0) == 1) {
                    let match_type = true;
                    if (of_type) {
                        const ch_tag = jsGetElTagLower(ctx, kch, alloc);
                        match_type = std.mem.eql(u8, ch_tag, el_tag);
                        if (ch_tag.len > 0) selFreeBytes(alloc, ch_tag);
                    }
                    if (match_type && (of_sel.len == 0 || matchesElementSelectorInternal(ctx, alloc, kch, of_sel, scope_root, true, jsUndefined()))) {
                        total += 1;
                        if (jsSameNode(ctx, kch, el)) idx = total;
                    }
                }
            }
        } else {
            let ch = jsGetProp(ctx, p, "firstChild");
            while (ch.tag == JS_TAG_OBJECT) {
                if (jsGetPropInt(ctx, ch, "nodeType", 0) == 1) {
                    let match_type = true;
                    if (of_type) {
                        const ch_tag = jsGetElTagLower(ctx, ch, alloc);
                        match_type = std.mem.eql(u8, ch_tag, el_tag);
                        if (ch_tag.len > 0) selFreeBytes(alloc, ch_tag);
                    }
                    if (match_type && (of_sel.len == 0 || matchesElementSelectorInternal(ctx, alloc, ch, of_sel, scope_root, true, jsUndefined()))) {
                        total += 1;
                        if (jsSameNode(ctx, ch, el)) idx = total;
                    }
                }
                const nx = jsGetProp(ctx, ch, "nextSibling");
                JS_FreeValue(ctx, ch);
                ch = nx;
            }
            JS_FreeValue(ctx, ch);
        }
    }

    if (idx == 0) return false;
    const target_idx = if (from_last) (total - idx + 1) else idx;

    // Strip all whitespace and lowercase
    let expr_buf = OwnedBytes.init(alloc);
    defer expr_buf.deinit();
    for (c of anb_raw) {
        if (!isCssWs(c)) expr_buf.appendByte(toLowerAsciiChar(c)) catch {};
    }
    const expr = expr_buf.items;
    if (std.mem.eql(u8, expr, "odd")) return @mod(target_idx, 2) == 1;
    if (std.mem.eql(u8, expr, "even")) return @mod(target_idx, 2) == 0;
    if (v := parseInt64Decimal(expr)) return target_idx == v;

    const n_pos = std.mem.indexOfScalar(u8, expr, 'n') orelse return false;
    const a_str = expr[0..n_pos];
    let a: i64 = 1;
    if (a_str.len == 0 || std.mem.eql(u8, a_str, "+")) a = 1
    else if (std.mem.eql(u8, a_str, "-")) a = -1
    else a = parseInt64Decimal(a_str) orelse return false;

    const b_str = expr[n_pos + 1 .. expr.len];
    let b: i64 = 0;
    if (b_str.len > 0) {
        if (b_str[0] != '+' && b_str[0] != '-') return false;
        b = parseInt64Decimal(b_str) orelse return false;
    }

    if (a == 0) return target_idx == b;
    const diff = target_idx - b;
    if (a > 0) return diff >= 0 && @mod(diff, a) == 0;
    return diff <= 0 && @mod(diff, -a) == 0;
}

fn findInSubtreeNative(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    root: JSValue,
    parts: []const []const u8,
    scope_root: JSValue,
    has_anchor: JSValue,
    ns_map: JSValue,
    pierce_shadow: bool,
): bool {
    if (root.tag != JS_TAG_OBJECT) return false;
    // Iterative DFS/stack or recursive walk for first matching element
    let kids = jsGetProp(ctx, root, "_children");
    let use_kids_array = kids.tag == JS_TAG_OBJECT && jsGetPropInt(ctx, kids, "length", 0) > 0;
    if (!use_kids_array) {
        JS_FreeValue(ctx, kids);
        if (jsGetPropInt(ctx, root, "nodeType", 0) == 9 && !jsGetPropBool(ctx, root, "_isJsDocument")) {
            const de = jsGetProp(ctx, root, "documentElement");
            if (de.tag == JS_TAG_OBJECT) {
                if (jsGetPropInt(ctx, de, "nodeType", 0) == 1) {
                    if (matchesComplexPartsSlice(ctx, alloc, de, parts, scope_root, has_anchor, ns_map)) {
                        JS_FreeValue(ctx, de);
                        return true;
                    }
                }
                const found = findInSubtreeNative(ctx, alloc, de, parts, scope_root, has_anchor, ns_map, pierce_shadow);
                JS_FreeValue(ctx, de);
                if (found) return true;
            } else {
                JS_FreeValue(ctx, de);
            }
        } else {
            let c = jsGetProp(ctx, root, "firstChild");
            if (c.tag == JS_TAG_OBJECT) {
                while (c.tag == JS_TAG_OBJECT) {
                    if (jsGetPropInt(ctx, c, "nodeType", 0) == 1) {
                        if (matchesComplexPartsSlice(ctx, alloc, c, parts, scope_root, has_anchor, ns_map)) {
                            JS_FreeValue(ctx, c);
                            return true;
                        }
                    }
                    if (findInSubtreeNative(ctx, alloc, c, parts, scope_root, has_anchor, ns_map, pierce_shadow)) {
                        JS_FreeValue(ctx, c);
                        return true;
                    }
                    const nx = jsGetProp(ctx, c, "nextSibling");
                    JS_FreeValue(ctx, c);
                    c = nx;
                }
                JS_FreeValue(ctx, c);
            } else {
                JS_FreeValue(ctx, c);
                const cn = jsGetProp(ctx, root, "childNodes");
                defer JS_FreeValue(ctx, cn);
                if (cn.tag == JS_TAG_OBJECT) {
                    const clen = jsGetPropInt(ctx, cn, "length", 0);
                    let ci: i32 = 0;
                    while (ci < clen) : (ci += 1) {
                        const child = JS_GetPropertyUint32(ctx, cn, @as(u32, @intCast(ci)));
                        defer JS_FreeValue(ctx, child);
                        if (child.tag == JS_TAG_OBJECT) {
                            if (jsGetPropInt(ctx, child, "nodeType", 0) == 1) {
                                if (matchesComplexPartsSlice(ctx, alloc, child, parts, scope_root, has_anchor, ns_map)) return true;
                            }
                            if (findInSubtreeNative(ctx, alloc, child, parts, scope_root, has_anchor, ns_map, pierce_shadow)) return true;
                        }
                    }
                }
            }
        }
    } else {
        defer JS_FreeValue(ctx, kids);
        const klen = jsGetPropInt(ctx, kids, "length", 0);
        let ki: i32 = 0;
        while (ki < klen) : (ki += 1) {
            const child = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(ki)));
            defer JS_FreeValue(ctx, child);
            if (child.tag == JS_TAG_OBJECT) {
                if (jsGetPropInt(ctx, child, "nodeType", 0) == 1) {
                    if (matchesComplexPartsSlice(ctx, alloc, child, parts, scope_root, has_anchor, ns_map)) return true;
                }
                if (findInSubtreeNative(ctx, alloc, child, parts, scope_root, has_anchor, ns_map, pierce_shadow)) return true;
            }
        }
    }

    if (pierce_shadow) {
        const sr = jsGetProp(ctx, root, "shadowRoot");
        defer JS_FreeValue(ctx, sr);
        if (sr.tag == JS_TAG_OBJECT) {
            if (findInSubtreeNative(ctx, alloc, sr, parts, scope_root, has_anchor, ns_map, pierce_shadow)) return true;
        }
    }
    return false;
}

fn matchHasPseudo(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    el: JSValue,
    has_inner: []const u8,
    scope_root: JSValue,
    ns_map: JSValue,
): bool {
    let has_items = splitTopLevelSelectorList(alloc, has_inner) orelse return false;
    if (has_items.items.len == 0) return false;

    for (raw_item_in of has_items.items) {
        const raw_item = trimCssWs(raw_item_in);
        if (raw_item.len == 0) continue;
        let lead_comb: []const u8 = " ";
        let rest = raw_item;
        if (raw_item[0] == '>' || raw_item[0] == '+' || raw_item[0] == '~') {
            lead_comb = raw_item[0..1];
            rest = trimCssWs(raw_item[1..raw_item.len]);
        }
        let sub_parts = splitComplexSelector(alloc, rest);
        defer freeSplitComplexParts(alloc, &sub_parts);
        if (sub_parts.items.len == 0) continue;

        const has_scope_head = std.mem.eql(u8, lead_comb, " ") && std.mem.eql(u8, sub_parts.items[0], ":scope");
        let rel_parts = ManagedVec<[]const u8>.init(alloc);
        defer rel_parts.deinit();
        rel_parts.push("__HAS_ANCHOR__") catch {};
        rel_parts.push(lead_comb) catch {};
        for (sp of sub_parts.items) {
            rel_parts.push(sp) catch {};
        }

        const match_scope = if (scope_root.tag == JS_TAG_OBJECT) scope_root else el;
        let has_descendant_comb = false;
        let has_sib_comb = false;
        for (sp of sub_parts.items) {
            if (std.mem.eql(u8, sp, " ") || std.mem.eql(u8, sp, ">")) has_descendant_comb = true;
            if (std.mem.eql(u8, sp, "+") || std.mem.eql(u8, sp, "~")) has_sib_comb = true;
        }

        if (std.mem.eql(u8, lead_comb, " ") && sub_parts.items.len == 1 && startsWithIgnoreCaseAscii(sub_parts.items[0], ":scope")) {
            let sub_slices = ManagedVec<[]const u8>.init(alloc);
            defer sub_slices.deinit();
            sub_slices.push(sub_parts.items[0]) catch {};
            if (matchesComplexPartsSlice(ctx, alloc, el, sub_slices.items, match_scope, jsUndefined(), ns_map)) {
                return true;
            }
        }

        if (has_scope_head) {
            if (findInSubtreeNative(ctx, alloc, el, rel_parts.items, match_scope, el, ns_map, true)) {
                return true;
            } else if (has_sib_comb) {
                let ns = jsGetProp(ctx, el, "nextElementSibling");
                while (ns.tag == JS_TAG_OBJECT) {
                    if (matchesComplexPartsSlice(ctx, alloc, ns, rel_parts.items, match_scope, el, ns_map) ||
                        findInSubtreeNative(ctx, alloc, ns, rel_parts.items, match_scope, el, ns_map, true))
                    {
                        JS_FreeValue(ctx, ns);
                        return true;
                    }
                    const nx = jsGetProp(ctx, ns, "nextElementSibling");
                    JS_FreeValue(ctx, ns);
                    ns = nx;
                }
                JS_FreeValue(ctx, ns);
            }
        } else if (std.mem.eql(u8, lead_comb, "+") || std.mem.eql(u8, lead_comb, "~")) {
            let ns = jsGetProp(ctx, el, "nextElementSibling");
            while (ns.tag == JS_TAG_OBJECT) {
                if (matchesComplexPartsSlice(ctx, alloc, ns, rel_parts.items, match_scope, el, ns_map)) {
                    JS_FreeValue(ctx, ns);
                    return true;
                }
                if (has_descendant_comb && findInSubtreeNative(ctx, alloc, ns, rel_parts.items, match_scope, el, ns_map, true)) {
                    JS_FreeValue(ctx, ns);
                    return true;
                }
                if (std.mem.eql(u8, lead_comb, "+") && !has_sib_comb) {
                    break;
                }
                const nx = jsGetProp(ctx, ns, "nextElementSibling");
                JS_FreeValue(ctx, ns);
                ns = nx;
            }
            JS_FreeValue(ctx, ns);
        } else {
            if (std.mem.eql(u8, lead_comb, ">") && !has_descendant_comb) {
                let c = jsGetProp(ctx, el, "firstElementChild");
                while (c.tag == JS_TAG_OBJECT) {
                    if (matchesComplexPartsSlice(ctx, alloc, c, rel_parts.items, match_scope, el, ns_map)) {
                        JS_FreeValue(ctx, c);
                        return true;
                    }
                    const nx = jsGetProp(ctx, c, "nextElementSibling");
                    JS_FreeValue(ctx, c);
                    c = nx;
                }
                JS_FreeValue(ctx, c);

                const sr = jsGetProp(ctx, el, "shadowRoot");
                defer JS_FreeValue(ctx, sr);
                if (sr.tag == JS_TAG_OBJECT) {
                    let sc = jsGetProp(ctx, sr, "firstElementChild");
                    while (sc.tag == JS_TAG_OBJECT) {
                        if (matchesComplexPartsSlice(ctx, alloc, sc, rel_parts.items, match_scope, el, ns_map)) {
                            JS_FreeValue(ctx, sc);
                            return true;
                        }
                        const nx = jsGetProp(ctx, sc, "nextElementSibling");
                        JS_FreeValue(ctx, sc);
                        sc = nx;
                    }
                    JS_FreeValue(ctx, sc);
                }
            } else {
                if (findInSubtreeNative(ctx, alloc, el, rel_parts.items, match_scope, el, ns_map, true)) {
                    return true;
                }
            }
        }
    }
    return false;
}

fn jsGetTreeRootDoc(ctx: *JSContext, el: JSValue): JSValue {
    let cur = JS_DupValue(ctx, el);
    let guard: usize = 0;
    while (cur.tag == JS_TAG_OBJECT && guard < 1024) : (guard += 1) {
        const nt = jsGetPropInt(ctx, cur, "nodeType", 0);
        if (nt == 9) return cur;
        let next = if (nt == 11) jsGetProp(ctx, cur, "host") else jsGetProp(ctx, cur, "parentNode");
        if (next.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, next);
            next = jsGetProp(ctx, cur, "parentElement");
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return jsGetOwnerDocOrGlobal(ctx, el);
}

fn extractUrlFragmentAlloc(url_s: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    if (hpos := std.mem.indexOfScalar(u8, url_s, '#')) {
        if (hpos + 1 < url_s.len) {
            return dupSlice(alloc, url_s[hpos + 1 ..]);
        }
    }
    return null;
}

fn matchesTargetPseudo(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue): bool {
    const ic_v = jsGetProp(ctx, el, "isConnected");
    const is_conn = if (jsIsUndefined(ic_v)) true else (JS_ToBool(ctx, ic_v) > 0);
    JS_FreeValue(ctx, ic_v);
    if (!is_conn) return false;

    const doc = jsGetTreeRootDoc(ctx, el);
    defer JS_FreeValue(ctx, doc);
    if (doc.tag != JS_TAG_OBJECT) return false;

    let frag_opt: ([]u8)? = null;
    defer if (f := frag_opt) selFreeBytes(alloc, f);

    let loc = jsGetProp(ctx, doc, "location");
    if (loc.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, loc);
        const dv = jsGetProp(ctx, doc, "defaultView");
        if (dv.tag == JS_TAG_OBJECT) {
            loc = jsGetProp(ctx, dv, "location");
        } else {
            loc = jsNull();
        }
        JS_FreeValue(ctx, dv);
    }
    if (loc.tag == JS_TAG_OBJECT) {
        if (hash_s := jsGetPropStrAlloc(ctx, loc, "hash", alloc)) {
            if (hash_s.len > 1 && hash_s[0] == '#') {
                frag_opt = dupSlice(alloc, hash_s[1..]);
            }
            selFreeBytes(alloc, hash_s);
        }
    }
    JS_FreeValue(ctx, loc);

    if (frag_opt == null) {
        if (url_s := jsGetPropStrAlloc(ctx, doc, "URL", alloc)) {
            frag_opt = extractUrlFragmentAlloc(url_s, alloc);
            selFreeBytes(alloc, url_s);
        }
    }
    if (frag_opt == null) {
        if (uri_s := jsGetPropStrAlloc(ctx, doc, "documentURI", alloc)) {
            frag_opt = extractUrlFragmentAlloc(uri_s, alloc);
            selFreeBytes(alloc, uri_s);
        }
    }

    if (frag := frag_opt) {
        if (frag.len == 0) return false;
        if (id_s := jsGetPropStrAlloc(ctx, el, "id", alloc)) {
            const eq = std.mem.eql(u8, id_s, frag);
            selFreeBytes(alloc, id_s);
            if (eq) return true;
        }
        const tag_s = jsGetElTagLower(ctx, el, alloc);
        const is_a = std.mem.eql(u8, tag_s, "a");
        if (tag_s.len > 0) selFreeBytes(alloc, tag_s);
        if (is_a) {
            if (nm_s := jsGetPropStrAlloc(ctx, el, "name", alloc)) {
                const eq = std.mem.eql(u8, nm_s, frag);
                selFreeBytes(alloc, nm_s);
                if (eq) return true;
            }
            if (nm_attr := jsGetAttr(ctx, el, "name", alloc)) {
                const eq = std.mem.eql(u8, nm_attr, frag);
                selFreeBytes(alloc, nm_attr);
                if (eq) return true;
            }
        }
    }
    return false;
}

fn matchesCompoundSelector(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    el: JSValue,
    compound: []const u8,
    scope_root: JSValue,
    ns_map: JSValue,
): bool {
    if (el.tag != JS_TAG_OBJECT || jsGetPropInt(ctx, el, "nodeType", 0) != 1) return false;
    const s = trimCssWs(compound);
    if (s.len == 0) return false;

    const default_ns_opt: ([]u8)? = if (ns_map.tag == JS_TAG_OBJECT) jsGetPropStrAlloc(ctx, ns_map, "defaultNs", alloc) else null;
    defer if (dn := default_ns_opt) selFreeBytes(alloc, dn);

    if (std.mem.eql(u8, s, "*")) {
        if (dn := default_ns_opt) {
            const el_ns = jsGetPropStrAlloc(ctx, el, "namespaceURI", alloc) orelse "";
            defer if (el_ns.len > 0) selFreeBytes(alloc, el_ns);
            return std.mem.eql(u8, el_ns, dn);
        }
        return true;
    }

    let i: usize = 0;
    const len = s.len;
    let has_explicit_ns_or_type = false;

    while (i < len) {
        const ch = s[i];
        if (ch == '&') {
            i += 1;
            let sr = if (scope_root.tag == JS_TAG_OBJECT) JS_DupValue(ctx, scope_root) else jsUndefined();
            if (sr.tag != JS_TAG_OBJECT) {
                JS_FreeValue(ctx, sr);
                const g = JS_GetGlobalObject(ctx);
                const doc = jsGetProp(ctx, g, "document");
                sr = jsGetProp(ctx, doc, "documentElement");
                JS_FreeValue(ctx, doc);
                JS_FreeValue(ctx, g);
            }
            defer JS_FreeValue(ctx, sr);
            if (!jsSameNode(ctx, el, sr)) return false;
        } else if (ch == '#') {
            i += 1;
            const start = i;
            i = scanIdentWithEscapes(s, i);
            const id = unescapeCssIdent(alloc, s[start..i]);
            defer selFreeBytes(alloc, id);

            let actual_id = jsGetPropStrAlloc(ctx, el, "id", alloc);
            if (actual_id == null || actual_id.?.len == 0) {
                if (aid := actual_id) selFreeBytes(alloc, aid);
                actual_id = jsGetAttr(ctx, el, "id", alloc);
            }
            const aid_str = actual_id orelse "";
            defer if (aid := actual_id) selFreeBytes(alloc, aid);

            if (!std.mem.eql(u8, aid_str, id)) {
                if (!eqlIgnoreCaseAscii(aid_str, id)) return false;
                const doc = jsGetOwnerDocOrGlobal(ctx, el);
                defer JS_FreeValue(ctx, doc);
                const cm = jsGetPropStrAlloc(ctx, doc, "compatMode", alloc);
                defer if (c_m := cm) selFreeBytes(alloc, c_m);
                const quirks = if (c_m := cm) std.mem.eql(u8, c_m, "BackCompat") else false;
                if (!quirks) return false;
            }
        } else if (ch == '.') {
            i += 1;
            const start = i;
            i = scanIdentWithEscapes(s, i);
            const cls = unescapeCssIdent(alloc, s[start..i]);
            defer selFreeBytes(alloc, cls);

            let has_class = false;
            let has_ci_match = false;
            let cls_str_opt = jsGetAttr(ctx, el, "class", alloc);
            if (cls_str_opt == null) {
                const ga_fn = jsGetProp(ctx, el, "getAttribute");
                const has_ga = JS_IsFunction(ctx, ga_fn);
                JS_FreeValue(ctx, ga_fn);
                if (!has_ga) {
                    const cl = jsGetProp(ctx, el, "classList");
                    defer JS_FreeValue(ctx, cl);
                    if (cl.tag == JS_TAG_OBJECT) {
                        const cr = jsCallMethod1Str(ctx, cl, "contains", cls);
                        defer JS_FreeValue(ctx, cr);
                        has_class = JS_ToBool(ctx, cr) > 0;
                    }
                    if (!has_class) {
                        cls_str_opt = jsGetPropStrAlloc(ctx, el, "className", alloc);
                    }
                }
            }
            if (!has_class) {
                if (cls_str := cls_str_opt) {
                    defer selFreeBytes(alloc, cls_str);
                    let k: usize = 0;
                    while (k < cls_str.len) {
                        while (k < cls_str.len && isCssWs(cls_str[k])) : (k += 1) {}
                        const ws_start = k;
                        while (k < cls_str.len && !isCssWs(cls_str[k])) : (k += 1) {}
                        if (k > ws_start) {
                            const tok = cls_str[ws_start..k];
                            if (std.mem.eql(u8, tok, cls)) {
                                has_class = true;
                                break;
                            }
                            if (eqlIgnoreCaseAscii(tok, cls)) {
                                has_ci_match = true;
                            }
                        }
                    }
                }
            }
            if (!has_class && has_ci_match) {
                const doc = jsGetOwnerDocOrGlobal(ctx, el);
                defer JS_FreeValue(ctx, doc);
                const cm = jsGetPropStrAlloc(ctx, doc, "compatMode", alloc);
                defer if (c_m := cm) selFreeBytes(alloc, c_m);
                if (c_m := cm) {
                    has_class = std.mem.eql(u8, c_m, "BackCompat");
                }
            }
            if (!has_class) return false;
        } else if (ch == '[') {
            let close_idx = i + 1;
            let bq: u8 = 0;
            while (close_idx < len) : (close_idx += 1) {
                if (bq != 0) {
                    if (s[close_idx] == '\\' && close_idx + 1 < len) { close_idx += 1; continue; }
                    if (s[close_idx] == bq) bq = 0;
                } else {
                    if (s[close_idx] == '"' || s[close_idx] == '\'') bq = s[close_idx];
                    else if (s[close_idx] == ']') break;
                }
            }
            if (close_idx >= len) return false;
            const inside = trimCssWs(s[i + 1 .. close_idx]);
            i = close_idx + 1;

            const eq_idx_opt = std.mem.indexOfScalar(u8, inside, '=');
            if (eq_idx_opt == null) {
                let attr_raw = inside;
                const is_any_ns = std.mem.startsWith(u8, attr_raw, "*|");
                if (is_any_ns) attr_raw = attr_raw[2..];
                else if (std.mem.startsWith(u8, attr_raw, "|")) attr_raw = attr_raw[1..];
                const attr_name = unescapeCssIdent(alloc, attr_raw);
                defer selFreeBytes(alloc, attr_name);
                const has_a = if (is_any_ns) jsHasAttrAnyNs(ctx, el, attr_name, alloc) else jsHasAttr(ctx, el, attr_name);
                if (!has_a) return false;
            } else {
                const eq_idx = eq_idx_opt.?;
                let op: []const u8 = "=";
                let attr_raw = trimCssWs(inside[0..eq_idx]);
                if (attr_raw.len > 0) {
                    const lc = attr_raw[attr_raw.len - 1];
                    if (lc == '~' || lc == '|' || lc == '^' || lc == '$' || lc == '*') {
                        if (lc == '~') op = "~=";
                        else if (lc == '|') op = "|=";
                        else if (lc == '^') op = "^=";
                        else if (lc == '$') op = "$=";
                        else op = "*=";
                        attr_raw = trimCssWs(attr_raw[0 .. attr_raw.len - 1]);
                    }
                }
                let expected_raw = trimCssWs(inside[eq_idx + 1 .. inside.len]);
                let case_insensitive = false;
                if (expected_raw.len >= 2) {
                    const lc = expected_raw[expected_raw.len - 1];
                    const prev_c = expected_raw[expected_raw.len - 2];
                    if ((lc == 'i' || lc == 'I') && (isCssWs(prev_c) || prev_c == '"' || prev_c == '\'')) {
                        case_insensitive = true;
                        expected_raw = trimCssWs(expected_raw[0 .. expected_raw.len - 1]);
                    } else if ((lc == 's' || lc == 'S') && (isCssWs(prev_c) || prev_c == '"' || prev_c == '\'')) {
                        expected_raw = trimCssWs(expected_raw[0 .. expected_raw.len - 1]);
                    }
                }
                const is_quoted = expected_raw.len >= 2 &&
                    ((expected_raw[0] == '"' && expected_raw[expected_raw.len - 1] == '"') ||
                    (expected_raw[0] == '\'' && expected_raw[expected_raw.len - 1] == '\''));
                if (is_quoted) expected_raw = expected_raw[1 .. expected_raw.len - 1];
                let expected_val = unescapeCssStringOrIdent(alloc, expected_raw, is_quoted);
                defer selFreeBytes(alloc, expected_val);

                const is_any_ns = std.mem.startsWith(u8, attr_raw, "*|");
                if (is_any_ns) attr_raw = attr_raw[2..];
                else if (std.mem.startsWith(u8, attr_raw, "|")) attr_raw = attr_raw[1..];
                const attr_name = unescapeCssIdent(alloc, attr_raw);
                defer selFreeBytes(alloc, attr_name);

                let actual_val = (if (is_any_ns) jsGetAttrAnyNs(ctx, el, attr_name, alloc) else jsGetAttr(ctx, el, attr_name, alloc)) orelse return false;
                defer selFreeBytes(alloc, actual_val);

                if (case_insensitive) {
                    const low_a = toLowerAsciiAlloc(alloc, actual_val);
                    const low_e = toLowerAsciiAlloc(alloc, expected_val);
                    selFreeBytes(alloc, actual_val);
                    selFreeBytes(alloc, expected_val);
                    actual_val = low_a;
                    expected_val = low_e;
                }

                if (std.mem.eql(u8, op, "=")) {
                    if (!std.mem.eql(u8, actual_val, expected_val)) return false;
                } else if (std.mem.eql(u8, op, "~=")) {
                    let found_tok = false;
                    if (expected_val.len > 0) {
                        let k: usize = 0;
                        while (k < actual_val.len) {
                            while (k < actual_val.len && isCssWs(actual_val[k])) : (k += 1) {}
                            const ws_s = k;
                            while (k < actual_val.len && !isCssWs(actual_val[k])) : (k += 1) {}
                            if (k > ws_s && std.mem.eql(u8, actual_val[ws_s..k], expected_val)) {
                                found_tok = true;
                                break;
                            }
                        }
                    }
                    if (!found_tok) return false;
                } else if (std.mem.eql(u8, op, "|=")) {
                    if (!std.mem.eql(u8, actual_val, expected_val)) {
                        if (!(actual_val.len > expected_val.len && std.mem.startsWith(u8, actual_val, expected_val) && actual_val[expected_val.len] == '-')) {
                            return false;
                        }
                    }
                } else if (std.mem.eql(u8, op, "^=")) {
                    if (expected_val.len == 0 || !std.mem.startsWith(u8, actual_val, expected_val)) return false;
                } else if (std.mem.eql(u8, op, "$=")) {
                    if (expected_val.len == 0 || !std.mem.endsWith(u8, actual_val, expected_val)) return false;
                } else if (std.mem.eql(u8, op, "*=")) {
                    if (expected_val.len == 0 || std.mem.indexOf(u8, actual_val, expected_val) == null) return false;
                }
            }
        } else if (ch == ':') {
            const start = i;
            i += 1;
            while (i < len && s[i] != '.' && s[i] != '#' && s[i] != ':' && s[i] != '[' && s[i] != '(' && !isCssWs(s[i])) : (i += 1) {}
            if (i < len && s[i] == '(') {
                let depth: i32 = 1;
                i += 1;
                while (i < len && depth > 0) : (i += 1) {
                    if (s[i] == '(') depth += 1;
                    else if (s[i] == ')') depth -= 1;
                }
            }
            const pseudo_raw = s[start..i];
            const pseudo = toLowerAsciiAlloc(alloc, pseudo_raw);
            defer selFreeBytes(alloc, pseudo);

            if (std.mem.eql(u8, pseudo, ":checked")) {
                if (!jsGetPropBool(ctx, el, "checked")) {
                    const tag_up = jsGetElTagLower(ctx, el, alloc);
                    const is_opt = std.mem.eql(u8, tag_up, "option");
                    if (tag_up.len > 0) selFreeBytes(alloc, tag_up);
                    if (!is_opt || !jsGetPropBool(ctx, el, "selected")) return false;
                }
            } else if (std.mem.eql(u8, pseudo, ":valid") || std.mem.eql(u8, pseudo, ":invalid")) {
                const vs = getElementValidityState(ctx, el, alloc, 0);
                if (std.mem.eql(u8, pseudo, ":valid") && vs != .valid) return false;
                if (std.mem.eql(u8, pseudo, ":invalid") && vs != .invalid) return false;
            } else if (std.mem.eql(u8, pseudo, ":popover-open")) {
                if (!jsGetPropBool(ctx, el, "_popoverOpen")) return false;
            } else if (std.mem.eql(u8, pseudo, ":disabled")) {
                if (jsHasGlobalFn(ctx, "__capsurf_isElementDisabled")) {
                    const res = jsCallGlobal1(ctx, "__capsurf_isElementDisabled", el);
                    defer JS_FreeValue(ctx, res);
                    if (JS_ToBool(ctx, res) <= 0) return false;
                } else if (!jsGetPropBool(ctx, el, "disabled")) {
                    return false;
                }
            } else if (std.mem.eql(u8, pseudo, ":enabled")) {
                if (jsHasGlobalFn(ctx, "__capsurf_isElementDisabled")) {
                    const r1 = jsCallGlobal1(ctx, "__capsurf_isElementCanBeDisabled", el);
                    defer JS_FreeValue(ctx, r1);
                    const r2 = jsCallGlobal1(ctx, "__capsurf_isElementDisabled", el);
                    defer JS_FreeValue(ctx, r2);
                    if (JS_ToBool(ctx, r1) <= 0 || JS_ToBool(ctx, r2) > 0) return false;
                } else if (jsGetPropBool(ctx, el, "disabled")) {
                    return false;
                }
            } else if (std.mem.eql(u8, pseudo, ":read-write") || std.mem.eql(u8, pseudo, ":read-only")) {
                const doc = jsGetOwnerDocOrGlobal(ctx, el);
                defer JS_FreeValue(ctx, doc);
                const dm = jsGetPropStrAlloc(ctx, doc, "designMode", alloc);
                defer if (d_m := dm) selFreeBytes(alloc, d_m);
                const ic_val = jsGetProp(ctx, el, "isConnected");
                defer JS_FreeValue(ctx, ic_val);
                const is_conn = !(ic_val.tag == JS_TAG_BOOL && JS_ToBool(ctx, ic_val) == 0);
                const in_design = (if (d_m := dm) eqlIgnoreCaseAscii(d_m, "on") else false) && is_conn;

                const t = jsGetElTagLower(ctx, el, alloc);
                defer if (t.len > 0) selFreeBytes(alloc, t);
                let is_dis = false;
                if (jsHasGlobalFn(ctx, "__capsurf_isElementDisabled")) {
                    const r = jsCallGlobal1(ctx, "__capsurf_isElementDisabled", el);
                    defer JS_FreeValue(ctx, r);
                    is_dis = JS_ToBool(ctx, r) > 0;
                } else {
                    is_dis = jsGetPropBool(ctx, el, "disabled");
                }
                const is_edit_ctrl = (std.mem.eql(u8, t, "input") || std.mem.eql(u8, t, "textarea")) &&
                    !jsGetPropBool(ctx, el, "readOnly") && !is_dis;
                const rw = in_design || jsGetPropBool(ctx, el, "isContentEditable") || is_edit_ctrl;
                if (std.mem.eql(u8, pseudo, ":read-write") && !rw) return false;
                if (std.mem.eql(u8, pseudo, ":read-only") && rw) return false;
            } else if (std.mem.eql(u8, pseudo, ":focus")) {
                const doc = jsGetOwnerDocOrGlobal(ctx, el);
                defer JS_FreeValue(ctx, doc);
                let ae = jsGetProp(ctx, doc, "activeElement");
                if (ae.tag != JS_TAG_OBJECT) {
                    JS_FreeValue(ctx, ae);
                    ae = jsGetProp(ctx, doc, "_activeElement");
                }
                defer JS_FreeValue(ctx, ae);
                if (!jsSameNode(ctx, ae, el)) return false;
            } else if (std.mem.eql(u8, pseudo, ":link") || std.mem.eql(u8, pseudo, ":any-link")) {
                const tag_s = jsGetElTagLower(ctx, el, alloc);
                const is_link_tag = std.mem.eql(u8, tag_s, "a") || std.mem.eql(u8, tag_s, "area");
                if (tag_s.len > 0) selFreeBytes(alloc, tag_s);
                if (!is_link_tag || !jsHasAttr(ctx, el, "href")) return false;
            } else if (std.mem.eql(u8, pseudo, ":visited")) {
                return false;
            } else if (std.mem.eql(u8, pseudo, ":target")) {
                if (!matchesTargetPseudo(ctx, alloc, el)) return false;
            } else if (std.mem.eql(u8, pseudo, ":hover")) {
                const g = JS_GetGlobalObject(ctx);
                defer JS_FreeValue(ctx, g);
                const hn = jsGetPropInt(ctx, g, "__capsurf_hovered_nid", 0);
                if (hn <= 0) return false;
                const el_nid = jsGetNid(ctx, el);
                let matched_hover = (el_nid == hn);
                if (!matched_hover && jsHasGlobalFn(ctx, "__capsurf_find_node_by_id")) {
                    let cur = jsCallGlobal1(ctx, "__capsurf_find_node_by_id", jsInt(hn));
                    let guard: usize = 0;
                    while (cur.tag == JS_TAG_OBJECT && guard < 128) : (guard += 1) {
                        if (jsSameNode(ctx, cur, el)) {
                            matched_hover = true;
                            break;
                        }
                        const next_cur = getParentOrHost(ctx, cur);
                        JS_FreeValue(ctx, cur);
                        cur = next_cur;
                    }
                    JS_FreeValue(ctx, cur);
                }
                if (!matched_hover) return false;
            } else if (std.mem.eql(u8, pseudo, ":host")) {
                if (scope_root.tag != JS_TAG_OBJECT) return false;
                const h = jsGetProp(ctx, scope_root, "host");
                defer JS_FreeValue(ctx, h);
                if (!jsSameNode(ctx, el, h)) return false;
            } else if (std.mem.startsWith(u8, pseudo, ":host(") && std.mem.endsWith(u8, pseudo, ")")) {
                if (scope_root.tag != JS_TAG_OBJECT) return false;
                const h = jsGetProp(ctx, scope_root, "host");
                defer JS_FreeValue(ctx, h);
                if (!jsSameNode(ctx, el, h)) return false;
                const inner = trimCssWs(pseudo_raw[6 .. pseudo_raw.len - 1]);
                if (inner.len == 0 || !matchesCompoundSelector(ctx, alloc, el, inner, scope_root, ns_map)) return false;
            } else if (std.mem.eql(u8, pseudo, ":scope")) {
                let sr = if (scope_root.tag == JS_TAG_OBJECT) JS_DupValue(ctx, scope_root) else jsUndefined();
                if (sr.tag != JS_TAG_OBJECT) {
                    JS_FreeValue(ctx, sr);
                    const g = JS_GetGlobalObject(ctx);
                    const doc = jsGetProp(ctx, g, "document");
                    sr = jsGetProp(ctx, doc, "documentElement");
                    JS_FreeValue(ctx, doc);
                    JS_FreeValue(ctx, g);
                }
                defer JS_FreeValue(ctx, sr);
                if (!jsSameNode(ctx, el, sr)) return false;
            } else if (std.mem.eql(u8, pseudo, ":root")) {
                const pn = jsGetProp(ctx, el, "parentNode");
                defer JS_FreeValue(ctx, pn);
                if (pn.tag != JS_TAG_OBJECT || jsGetPropInt(ctx, pn, "nodeType", 0) != 9) return false;
            } else if (std.mem.eql(u8, pseudo, ":has-slotted")) {
                const t = jsGetElTagLower(ctx, el, alloc);
                const is_slot = std.mem.eql(u8, t, "slot");
                if (t.len > 0) selFreeBytes(alloc, t);
                if (!is_slot) return false;
                const an = jsCallMethod0(ctx, el, "assignedNodes");
                defer JS_FreeValue(ctx, an);
                if (an.tag != JS_TAG_OBJECT || jsGetPropInt(ctx, an, "length", 0) == 0) return false;
            } else if (std.mem.startsWith(u8, pseudo, ":has-slotted(") && std.mem.endsWith(u8, pseudo, ")")) {
                const t = jsGetElTagLower(ctx, el, alloc);
                const is_slot = std.mem.eql(u8, t, "slot");
                if (t.len > 0) selFreeBytes(alloc, t);
                if (!is_slot) return false;
                const inner = trimCssWs(pseudo_raw[13 .. pseudo_raw.len - 1]);
                if (inner.len == 0) return false;
                const assigned = jsCallMethod0(ctx, el, "assignedNodes");
                defer JS_FreeValue(ctx, assigned);
                if (assigned.tag != JS_TAG_OBJECT) return false;
                const alen = jsGetPropInt(ctx, assigned, "length", 0);
                let any_match = false;
                let ai: i32 = 0;
                while (ai < alen) : (ai += 1) {
                    const an = JS_GetPropertyUint32(ctx, assigned, @as(u32, @intCast(ai)));
                    defer JS_FreeValue(ctx, an);
                    if (an.tag == JS_TAG_OBJECT && jsGetPropInt(ctx, an, "nodeType", 0) == 1) {
                        let rn = jsCallMethod0(ctx, an, "getRootNode");
                        if (rn.tag != JS_TAG_OBJECT) {
                            JS_FreeValue(ctx, rn);
                            rn = JS_DupValue(ctx, scope_root);
                        }
                        defer JS_FreeValue(ctx, rn);
                        if (matchesComplexSelector(ctx, alloc, an, inner, rn, ns_map)) {
                            any_match = true;
                            break;
                        }
                    }
                }
                if (!any_match) return false;
            } else if (std.mem.eql(u8, pseudo, ":first-child")) {
                const prev = jsGetProp(ctx, el, "previousElementSibling");
                defer JS_FreeValue(ctx, prev);
                if (prev.tag == JS_TAG_OBJECT) return false;
            } else if (std.mem.eql(u8, pseudo, ":last-child")) {
                const next = jsGetProp(ctx, el, "nextElementSibling");
                defer JS_FreeValue(ctx, next);
                if (next.tag == JS_TAG_OBJECT) return false;
            } else if (std.mem.eql(u8, pseudo, ":only-child")) {
                const prev = jsGetProp(ctx, el, "previousElementSibling");
                defer JS_FreeValue(ctx, prev);
                if (prev.tag == JS_TAG_OBJECT) return false;
                const next = jsGetProp(ctx, el, "nextElementSibling");
                defer JS_FreeValue(ctx, next);
                if (next.tag == JS_TAG_OBJECT) return false;
            } else if (std.mem.eql(u8, pseudo, ":first-of-type")) {
                if (!matchesNthChild(ctx, alloc, el, "1", false, true, scope_root, ns_map)) return false;
            } else if (std.mem.eql(u8, pseudo, ":last-of-type")) {
                if (!matchesNthChild(ctx, alloc, el, "1", true, true, scope_root, ns_map)) return false;
            } else if (std.mem.eql(u8, pseudo, ":only-of-type")) {
                if (!matchesNthChild(ctx, alloc, el, "1", false, true, scope_root, ns_map) ||
                    !matchesNthChild(ctx, alloc, el, "1", true, true, scope_root, ns_map)) return false;
            } else if (std.mem.eql(u8, pseudo, ":empty")) {
                let ech = jsGetProp(ctx, el, "firstChild");
                let has_content = false;
                while (ech.tag == JS_TAG_OBJECT) {
                    const cnt = jsGetPropInt(ctx, ech, "nodeType", 0);
                    if (cnt == 1) {
                        has_content = true;
                        JS_FreeValue(ctx, ech);
                        break;
                    }
                    if (cnt == 3) {
                        if (txt := jsGetPropStrAlloc(ctx, ech, "data", alloc)) {
                            const non_empty = txt.len > 0;
                            selFreeBytes(alloc, txt);
                            if (non_empty) {
                                has_content = true;
                                JS_FreeValue(ctx, ech);
                                break;
                            }
                        }
                    }
                    const nx = jsGetProp(ctx, ech, "nextSibling");
                    JS_FreeValue(ctx, ech);
                    ech = nx;
                }
                if (!has_content) JS_FreeValue(ctx, ech);
                if (has_content) return false;
            } else if (std.mem.eql(u8, pseudo, ":defined")) {
                if (jsHasGlobalFn(ctx, "__capsurf_isElementDefined")) {
                    const r = jsCallGlobal1(ctx, "__capsurf_isElementDefined", el);
                    defer JS_FreeValue(ctx, r);
                    if (JS_ToBool(ctx, r) <= 0) return false;
                }
            } else if (std.mem.startsWith(u8, pseudo, ":lang(") && std.mem.endsWith(u8, pseudo, ")")) {
                const lang_arg = trimCssWs(pseudo_raw[6 .. pseudo_raw.len - 1]);
                if (lang_arg.len == 0) return false;
                let el_lang: ([]u8)? = null;
                let cur = JS_DupValue(ctx, el);
                while (cur.tag == JS_TAG_OBJECT && jsGetPropInt(ctx, cur, "nodeType", 0) == 1) {
                    // 1. Check XML namespace lang attribute (xml:lang in XML NS)
                    let found_lang = false;
                    const attrs = jsGetProp(ctx, cur, "attributes");
                    if (attrs.tag == JS_TAG_OBJECT) {
                        const alen_v = jsGetProp(ctx, attrs, "length");
                        let alen: i32 = 0;
                        if (JS_ToInt32(ctx, &alen, alen_v) < 0) alen = 0;
                        JS_FreeValue(ctx, alen_v);
                        let ai: i32 = 0;
                        while (ai < alen) : (ai += 1) {
                            const a = JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(ai)));
                            if (a.tag == JS_TAG_OBJECT) {
                                if (ans := jsGetPropStrAlloc(ctx, a, "namespaceURI", alloc)) {
                                    const is_xml_ns = std.mem.eql(u8, ans, "http://www.w3.org/XML/1998/namespace");
                                    selFreeBytes(alloc, ans);
                                    if (is_xml_ns) {
                                        if (aln := jsGetPropStrAlloc(ctx, a, "localName", alloc)) {
                                            const is_lang_ln = std.mem.eql(u8, aln, "lang");
                                            selFreeBytes(alloc, aln);
                                            if (is_lang_ln) {
                                                el_lang = jsGetPropStrAlloc(ctx, a, "value", alloc);
                                                found_lang = true;
                                                JS_FreeValue(ctx, a);
                                                break;
                                            }
                                        }
                                    }
                                }
                            }
                            JS_FreeValue(ctx, a);
                        }
                    }
                    JS_FreeValue(ctx, attrs);
                    if (found_lang) break;

                    // 2. Unnamespaced lang attribute only works on elements in the HTML namespace
                    const cur_ns = jsGetPropStrAlloc(ctx, cur, "namespaceURI", alloc);
                    let is_html_ns = true;
                    if (ns := cur_ns) {
                        is_html_ns = ns.len == 0 || std.mem.eql(u8, ns, "http://www.w3.org/1999/xhtml");
                        selFreeBytes(alloc, ns);
                    }
                    if (is_html_ns && jsHasAttr(ctx, cur, "lang")) {
                        el_lang = jsGetAttr(ctx, cur, "lang", alloc);
                        break;
                    }
                    let nxt = jsGetProp(ctx, cur, "parentElement");
                    if (nxt.tag != JS_TAG_OBJECT) {
                        JS_FreeValue(ctx, nxt);
                        const pn = jsGetProp(ctx, cur, "parentNode");
                        if (pn.tag == JS_TAG_OBJECT && jsGetPropInt(ctx, pn, "nodeType", 0) == 1) {
                            nxt = pn;
                        } else {
                            JS_FreeValue(ctx, pn);
                            nxt = jsNull();
                        }
                    }
                    JS_FreeValue(ctx, cur);
                    cur = nxt;
                }
                JS_FreeValue(ctx, cur);
                const raw_el_lang = el_lang orelse return false;
                defer selFreeBytes(alloc, raw_el_lang);
                const norm_lang = toLowerAsciiAlloc(alloc, trimCssWs(raw_el_lang));
                defer selFreeBytes(alloc, norm_lang);
                if (norm_lang.len == 0) return false;

                let e_subtags = ManagedVec<[]const u8>.init(alloc);
                defer e_subtags.deinit();
                let es_it = std.mem.splitScalar(u8, norm_lang, '-');
                while (es := es_it.next()) e_subtags.push(es) catch {};

                let matched_lang = false;
                let rng_it = std.mem.splitScalar(u8, lang_arg, ',');
                while (rng_raw := rng_it.next()) {
                    if (matched_lang) break;
                    let r_trim = trimCssWs(rng_raw);
                    if (r_trim.len >= 2 && ((r_trim[0] == '"' && r_trim[r_trim.len - 1] == '"') || (r_trim[0] == '\'' && r_trim[r_trim.len - 1] == '\''))) {
                        r_trim = trimCssWs(r_trim[1 .. r_trim.len - 1]);
                    }
                    const r = toLowerAsciiAlloc(alloc, r_trim);
                    defer selFreeBytes(alloc, r);
                    if (r.len == 0) continue;
                    if (std.mem.eql(u8, r, "*")) {
                        matched_lang = true;
                        break;
                    }
                    if (std.mem.indexOfScalar(u8, r, '*') == null) {
                        if (std.mem.eql(u8, norm_lang, r) ||
                            (norm_lang.len > r.len && std.mem.startsWith(u8, norm_lang, r) && norm_lang[r.len] == '-'))
                        {
                            matched_lang = true;
                            break;
                        }
                    } else {
                        let r_subtags = ManagedVec<[]const u8>.init(alloc);
                        defer r_subtags.deinit();
                        let rs_it = std.mem.splitScalar(u8, r, '-');
                        while (rs := rs_it.next()) r_subtags.push(rs) catch {};
                        if (r_subtags.items.len == 0 || e_subtags.items.len == 0) continue;
                        if (!std.mem.eql(u8, r_subtags.items[0], "*") && !std.mem.eql(u8, r_subtags.items[0], e_subtags.items[0])) continue;
                        let r_idx: usize = 1;
                        let e_idx: usize = 1;
                        let ok = true;
                        while (r_idx < r_subtags.items.len) : (r_idx += 1) {
                            const rs = r_subtags.items[r_idx];
                            if (std.mem.eql(u8, rs, "*")) continue;
                            let found = false;
                            while (e_idx < e_subtags.items.len) {
                                if (std.mem.eql(u8, e_subtags.items[e_idx], rs)) {
                                    e_idx += 1;
                                    found = true;
                                    break;
                                }
                                if (e_subtags.items[e_idx].len == 1) break;
                                e_idx += 1;
                            }
                            if (!found) { ok = false; break; }
                        }
                        if (ok) { matched_lang = true; break; }
                    }
                }
                if (!matched_lang) return false;
            } else if (std.mem.startsWith(u8, pseudo, ":dir(") && std.mem.endsWith(u8, pseudo, ")")) {
                const d_val = trimCssWs(pseudo[5 .. pseudo.len - 1]);
                if (!eqlIgnoreCaseAscii(d_val, "ltr") && !eqlIgnoreCaseAscii(d_val, "rtl")) return false;
                if (!jsHasGlobalFn(ctx, "__capsurf_getNodeDirectionality")) return false;
                const dir_res = jsCallGlobal1(ctx, "__capsurf_getNodeDirectionality", el);
                defer JS_FreeValue(ctx, dir_res);
                const dir_str = jsToSliceAlloc(ctx, dir_res, alloc) orelse return false;
                defer selFreeBytes(alloc, dir_str);
                if (!eqlIgnoreCaseAscii(dir_str, d_val)) return false;
            } else if (std.mem.startsWith(u8, pseudo, ":state(") && std.mem.endsWith(u8, pseudo, ")")) {
                const st_name = trimCssWs(pseudo_raw[7 .. pseudo_raw.len - 1]);
                const cs = jsGetProp(ctx, el, "_customStates");
                defer JS_FreeValue(ctx, cs);
                if (cs.tag != JS_TAG_OBJECT) return false;
                const hr = jsCallMethod1Str(ctx, cs, "has", st_name);
                defer JS_FreeValue(ctx, hr);
                if (JS_ToBool(ctx, hr) <= 0) return false;
            } else if (std.mem.startsWith(u8, pseudo, ":nth-child(") && std.mem.endsWith(u8, pseudo, ")")) {
                if (!matchesNthChild(ctx, alloc, el, pseudo_raw[11 .. pseudo_raw.len - 1], false, false, scope_root, ns_map)) return false;
            } else if (std.mem.startsWith(u8, pseudo, ":nth-last-child(") && std.mem.endsWith(u8, pseudo, ")")) {
                if (!matchesNthChild(ctx, alloc, el, pseudo_raw[16 .. pseudo_raw.len - 1], true, false, scope_root, ns_map)) return false;
            } else if (std.mem.startsWith(u8, pseudo, ":nth-of-type(") && std.mem.endsWith(u8, pseudo, ")")) {
                if (!matchesNthChild(ctx, alloc, el, pseudo_raw[13 .. pseudo_raw.len - 1], false, true, scope_root, ns_map)) return false;
            } else if (std.mem.startsWith(u8, pseudo, ":nth-last-of-type(") && std.mem.endsWith(u8, pseudo, ")")) {
                if (!matchesNthChild(ctx, alloc, el, pseudo_raw[18 .. pseudo_raw.len - 1], true, true, scope_root, ns_map)) return false;
            } else if (std.mem.startsWith(u8, pseudo, ":is(") && std.mem.endsWith(u8, pseudo, ")")) {
                if (!matchesElementSelectorInternal(ctx, alloc, el, pseudo_raw[4 .. pseudo_raw.len - 1], scope_root, true, ns_map)) return false;
            } else if (std.mem.startsWith(u8, pseudo, ":where(") && std.mem.endsWith(u8, pseudo, ")")) {
                if (!matchesElementSelectorInternal(ctx, alloc, el, pseudo_raw[7 .. pseudo_raw.len - 1], scope_root, true, ns_map)) return false;
            } else if (std.mem.startsWith(u8, pseudo, ":matches(") && std.mem.endsWith(u8, pseudo, ")")) {
                if (!matchesElementSelectorInternal(ctx, alloc, el, pseudo_raw[9 .. pseudo_raw.len - 1], scope_root, true, ns_map)) return false;
            } else if (std.mem.startsWith(u8, pseudo, ":not(") && std.mem.endsWith(u8, pseudo, ")")) {
                if (matchesElementSelectorInternal(ctx, alloc, el, pseudo_raw[5 .. pseudo_raw.len - 1], scope_root, true, ns_map)) return false;
            } else if (std.mem.startsWith(u8, pseudo, ":has(") && std.mem.endsWith(u8, pseudo, ")")) {
                if (!matchHasPseudo(ctx, alloc, el, pseudo_raw[5 .. pseudo_raw.len - 1], scope_root, ns_map)) return false;
            } else {
                return false;
            }
        } else if (ch == '|') {
            has_explicit_ns_or_type = true;
            i += 1;
            const el_ns = jsGetPropStrAlloc(ctx, el, "namespaceURI", alloc) orelse "";
            defer if (el_ns.len > 0) selFreeBytes(alloc, el_ns);
            if (el_ns.len != 0) return false;
            if (i < len && s[i] == '*') {
                i += 1;
            } else if (i < len && s[i] != '.' && s[i] != '#' && s[i] != ':' && s[i] != '[' && s[i] != '|' && !isCssWs(s[i])) {
                const start = i;
                i = scanIdentWithEscapes(s, i);
                const tag_raw = unescapeCssIdent(alloc, s[start..i]);
                defer selFreeBytes(alloc, tag_raw);
                const el_tag = jsGetElTagLower(ctx, el, alloc);
                defer if (el_tag.len > 0) selFreeBytes(alloc, el_tag);
                if (!eqlIgnoreCaseAscii(el_tag, tag_raw)) return false;
            } else {
                return false;
            }
        } else if (ch == '*') {
            has_explicit_ns_or_type = true;
            i += 1;
            if (i < len && s[i] == '|') {
                i += 1;
                if (i < len && s[i] == '*') {
                    i += 1;
                } else if (i < len && s[i] != '.' && s[i] != '#' && s[i] != ':' && s[i] != '[' && s[i] != '|' && !isCssWs(s[i])) {
                    const start = i;
                    i = scanIdentWithEscapes(s, i);
                    const tag_raw = unescapeCssIdent(alloc, s[start..i]);
                    defer selFreeBytes(alloc, tag_raw);
                    const el_tag = jsGetElTagLower(ctx, el, alloc);
                    defer if (el_tag.len > 0) selFreeBytes(alloc, el_tag);
                    if (!eqlIgnoreCaseAscii(el_tag, tag_raw)) return false;
                } else {
                    return false;
                }
            } else {
                if (dn := default_ns_opt) {
                    const el_ns = jsGetPropStrAlloc(ctx, el, "namespaceURI", alloc) orelse "";
                    defer if (el_ns.len > 0) selFreeBytes(alloc, el_ns);
                    if (!std.mem.eql(u8, el_ns, dn)) return false;
                }
            }
        } else {
            has_explicit_ns_or_type = true;
            const start = i;
            i = scanIdentWithEscapes(s, i);
            if (i < len && s[i] == '|') {
                const ns_prefix = unescapeCssIdent(alloc, s[start..i]);
                defer selFreeBytes(alloc, ns_prefix);
                i += 1;
                let expected_ns: ([]u8)? = null;
                if (!jsNsMapHasPrefix(ctx, ns_map, ns_prefix, &expected_ns, alloc)) return false;
                defer if (en := expected_ns) selFreeBytes(alloc, en);
                const el_ns = jsGetPropStrAlloc(ctx, el, "namespaceURI", alloc) orelse "";
                defer if (el_ns.len > 0) selFreeBytes(alloc, el_ns);
                if (!std.mem.eql(u8, el_ns, expected_ns orelse "")) return false;
                if (i < len && s[i] == '*') {
                    i += 1;
                } else if (i < len && s[i] != '.' && s[i] != '#' && s[i] != ':' && s[i] != '[' && s[i] != '|' && !isCssWs(s[i])) {
                    const t_start = i;
                    i = scanIdentWithEscapes(s, i);
                    const tag_raw = unescapeCssIdent(alloc, s[t_start..i]);
                    defer selFreeBytes(alloc, tag_raw);
                    const el_tag = jsGetElTagLower(ctx, el, alloc);
                    defer if (el_tag.len > 0) selFreeBytes(alloc, el_tag);
                    if (!eqlIgnoreCaseAscii(el_tag, tag_raw)) return false;
                } else {
                    return false;
                }
            } else {
                if (dn := default_ns_opt) {
                    const el_ns = jsGetPropStrAlloc(ctx, el, "namespaceURI", alloc) orelse "";
                    defer if (el_ns.len > 0) selFreeBytes(alloc, el_ns);
                    if (!std.mem.eql(u8, el_ns, dn)) return false;
                }
                const tag_raw = unescapeCssIdent(alloc, s[start..i]);
                defer selFreeBytes(alloc, tag_raw);
                const el_tag = jsGetElTagLower(ctx, el, alloc);
                defer if (el_tag.len > 0) selFreeBytes(alloc, el_tag);
                if (!eqlIgnoreCaseAscii(el_tag, tag_raw)) return false;
            }
        }
    }

    if (!has_explicit_ns_or_type) {
        if (dn := default_ns_opt) {
            const el_ns = jsGetPropStrAlloc(ctx, el, "namespaceURI", alloc) orelse "";
            defer if (el_ns.len > 0) selFreeBytes(alloc, el_ns);
            if (!std.mem.eql(u8, el_ns, dn)) return false;
        }
    }
    return true;
}

fn matchCompPart(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    node: JSValue,
    comp: []const u8,
    scope_root: JSValue,
    has_anchor: JSValue,
    ns_map: JSValue,
): bool {
    if (std.mem.eql(u8, comp, "__HAS_ANCHOR__")) {
        return jsSameNode(ctx, node, has_anchor);
    }
    return matchesCompoundSelector(ctx, alloc, node, comp, scope_root, ns_map);
}

fn matchFromComplex(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    node: JSValue,
    parts: []const []const u8,
    idx: isize,
    scope_root: JSValue,
    has_anchor: JSValue,
    ns_map: JSValue,
): bool {
    if (idx < 0) return true;
    const uidx = @as(usize, @intCast(idx));
    const comb = parts[uidx];
    const target_compound = parts[uidx - 1];
    if (std.mem.eql(u8, comb, " ")) {
        let anc = getParentOrHost(ctx, node);
        while (anc.tag == JS_TAG_OBJECT) {
            if (matchCompPart(ctx, alloc, anc, target_compound, scope_root, has_anchor, ns_map) &&
                matchFromComplex(ctx, alloc, anc, parts, idx - 2, scope_root, has_anchor, ns_map))
            {
                JS_FreeValue(ctx, anc);
                return true;
            }
            const next_anc = getParentOrHost(ctx, anc);
            JS_FreeValue(ctx, anc);
            anc = next_anc;
        }
        JS_FreeValue(ctx, anc);
        return false;
    }
    if (std.mem.eql(u8, comb, ">")) {
        const p = getParentOrHost(ctx, node);
        defer JS_FreeValue(ctx, p);
        if (p.tag != JS_TAG_OBJECT) return false;
        return matchCompPart(ctx, alloc, p, target_compound, scope_root, has_anchor, ns_map) &&
            matchFromComplex(ctx, alloc, p, parts, idx - 2, scope_root, has_anchor, ns_map);
    }
    if (std.mem.eql(u8, comb, "+")) {
        const prev = jsGetProp(ctx, node, "previousElementSibling");
        defer JS_FreeValue(ctx, prev);
        if (prev.tag != JS_TAG_OBJECT) return false;
        return matchCompPart(ctx, alloc, prev, target_compound, scope_root, has_anchor, ns_map) &&
            matchFromComplex(ctx, alloc, prev, parts, idx - 2, scope_root, has_anchor, ns_map);
    }
    if (std.mem.eql(u8, comb, "~")) {
        let prev = jsGetProp(ctx, node, "previousElementSibling");
        while (prev.tag == JS_TAG_OBJECT) {
            if (matchCompPart(ctx, alloc, prev, target_compound, scope_root, has_anchor, ns_map) &&
                matchFromComplex(ctx, alloc, prev, parts, idx - 2, scope_root, has_anchor, ns_map))
            {
                JS_FreeValue(ctx, prev);
                return true;
            }
            const next_prev = jsGetProp(ctx, prev, "previousElementSibling");
            JS_FreeValue(ctx, prev);
            prev = next_prev;
        }
        JS_FreeValue(ctx, prev);
        return false;
    }
    return false;
}

fn matchesComplexPartsSlice(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    el: JSValue,
    parts: []const []const u8,
    scope_root: JSValue,
    has_anchor: JSValue,
    ns_map: JSValue,
): bool {
    if (parts.len == 0) return false;
    if (!matchCompPart(ctx, alloc, el, parts[parts.len - 1], scope_root, has_anchor, ns_map)) return false;
    if (parts.len == 1) return true;
    return matchFromComplex(ctx, alloc, el, parts, @as(isize, @intCast(parts.len - 2)), scope_root, has_anchor, ns_map);
}

fn matchesComplexSelector(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    el: JSValue,
    sel: []const u8,
    scope_root: JSValue,
    ns_map: JSValue,
): bool {
    let parts = splitComplexSelector(alloc, sel);
    defer freeSplitComplexParts(alloc, &parts);
    return matchesComplexPartsSlice(ctx, alloc, el, parts.items, scope_root, jsUndefined(), ns_map);
}

fn matchesElementSelectorInternal(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    el: JSValue,
    selector: []const u8,
    scope_root: JSValue,
    no_native_fallback: bool,
    ns_map: JSValue,
): bool {
    if (el.tag != JS_TAG_OBJECT || jsGetPropInt(ctx, el, "nodeType", 0) != 1 || selector.len == 0) return false;
    const s = trimCssWs(selector);
    if (std.mem.eql(u8, s, "*")) {
        if (ns_map.tag == JS_TAG_OBJECT) {
            if (dn := jsGetPropStrAlloc(ctx, ns_map, "defaultNs", alloc)) {
                defer selFreeBytes(alloc, dn);
                const el_ns = jsGetPropStrAlloc(ctx, el, "namespaceURI", alloc) orelse "";
                defer if (el_ns.len > 0) selFreeBytes(alloc, el_ns);
                return std.mem.eql(u8, el_ns, dn);
            }
        }
        return true;
    }
    let list = splitSelectorList(alloc, s);
    defer list.deinit();
    for (item of list.items) {
        if (item.len > 0 && matchesComplexSelector(ctx, alloc, el, item, scope_root, ns_map)) return true;
    }
    if (no_native_fallback) return false;

    const root = jsCallMethod0(ctx, el, "getRootNode");
    defer JS_FreeValue(ctx, root);
    let has_host = false;
    if (root.tag == JS_TAG_OBJECT) {
        const h = jsGetProp(ctx, root, "host");
        has_host = h.tag == JS_TAG_OBJECT;
        JS_FreeValue(ctx, h);
    }
    if (!has_host && jsGetPropBool(ctx, el, "isConnected")) {
        const res = jsCallMethod1Str(ctx, el, "matches", s);
        defer JS_FreeValue(ctx, res);
        if (res.tag == JS_TAG_BOOL) return JS_ToBool(ctx, res) > 0;
    }
    return false;
}

// ============================================================================
// Scope & Subtree Traversal
// ============================================================================

fn hasTopLevelScope(sel: []const u8): bool {
    if (std.mem.indexOf(u8, sel, ":scope") == null && std.mem.indexOf(u8, sel, ":SCOPE") == null) {
        // Also check case-insensitive just in case
        let has_sc = false;
        let k: usize = 0;
        while (k + 6 <= sel.len) : (k += 1) {
            if (eqlIgnoreCaseAscii(sel[k .. k + 6], ":scope")) { has_sc = true; break; }
        }
        if (!has_sc) return false;
    }
    let i: usize = 0;
    let in_bracket: i32 = 0;
    let quote: u8 = 0;
    while (i < sel.len) {
        const ch = sel[i];
        if (quote != 0) {
            if (ch == '\\' && i + 1 < sel.len) { i += 2; continue; }
            if (ch == quote) quote = 0;
            i += 1;
            continue;
        }
        if (ch == '\\' && i + 1 < sel.len) { i += 2; continue; }
        if (ch == '"' || ch == '\'') { quote = ch; i += 1; continue; }
        if (ch == '[') { in_bracket += 1; i += 1; continue; }
        if (ch == ']') { if (in_bracket > 0) in_bracket -= 1; i += 1; continue; }
        if (in_bracket == 0) {
            if (i + 5 <= sel.len && eqlIgnoreCaseAscii(sel[i .. i + 5], ":has(")) {
                i += 5;
                let depth: i32 = 1;
                let hq: u8 = 0;
                while (i < sel.len && depth > 0) {
                    const hc = sel[i];
                    if (hq != 0) {
                        if (hc == '\\' && i + 1 < sel.len) { i += 2; continue; }
                        if (hc == hq) hq = 0;
                    } else {
                        if (hc == '\\' && i + 1 < sel.len) { i += 2; continue; }
                        if (hc == '"' || hc == '\'') hq = hc;
                        else if (hc == '(') depth += 1;
                        else if (hc == ')') depth -= 1;
                    }
                    i += 1;
                }
                continue;
            }
            if (i + 6 <= sel.len && eqlIgnoreCaseAscii(sel[i .. i + 6], ":scope")) {
                if (i + 6 >= sel.len || !isIdentCharByte(sel[i + 6])) return true;
            }
        }
        i += 1;
    }
    return false;
}

fn hasTopLevelSiblingCombinator(sel: []const u8): bool {
    if (std.mem.indexOfScalar(u8, sel, '+') == null && std.mem.indexOfScalar(u8, sel, '~') == null) return false;
    let i: usize = 0;
    let in_bracket: i32 = 0;
    let quote: u8 = 0;
    while (i < sel.len) {
        const ch = sel[i];
        if (quote != 0) {
            if (ch == '\\' && i + 1 < sel.len) { i += 2; continue; }
            if (ch == quote) quote = 0;
            i += 1;
            continue;
        }
        if (ch == '\\' && i + 1 < sel.len) { i += 2; continue; }
        if (ch == '"' || ch == '\'') { quote = ch; i += 1; continue; }
        if (ch == '[') { in_bracket += 1; i += 1; continue; }
        if (ch == ']') { if (in_bracket > 0) in_bracket -= 1; i += 1; continue; }
        if (in_bracket == 0) {
            if (i + 5 <= sel.len && eqlIgnoreCaseAscii(sel[i .. i + 5], ":has(")) {
                i += 5;
                let depth: i32 = 1;
                let hq: u8 = 0;
                while (i < sel.len && depth > 0) {
                    const hc = sel[i];
                    if (hq != 0) {
                        if (hc == '\\' && i + 1 < sel.len) { i += 2; continue; }
                        if (hc == hq) hq = 0;
                    } else {
                        if (hc == '\\' && i + 1 < sel.len) { i += 2; continue; }
                        if (hc == '"' || hc == '\'') hq = hc;
                        else if (hc == '(') depth += 1;
                        else if (hc == ')') depth -= 1;
                    }
                    i += 1;
                }
                continue;
            }
            if (ch == '+' || ch == '~') return true;
        }
        i += 1;
    }
    return false;
}

fn findInSubtreeWalkJs(
    ctx: *JSContext,
    node: JSValue,
    predicate: JSValue,
    single: bool,
    pierce_shadow: bool,
    out_arr: JSValue,
    out_idx: *u32,
): JSValue {
    if (node.tag != JS_TAG_OBJECT) return jsNull();
    let kids = jsGetProp(ctx, node, "_children");
    let has_kids_arr = kids.tag == JS_TAG_OBJECT && jsGetPropInt(ctx, kids, "length", 0) > 0;
    if (!has_kids_arr) {
        JS_FreeValue(ctx, kids);
        if (jsGetPropInt(ctx, node, "nodeType", 0) == 9 && !jsGetPropBool(ctx, node, "_isJsDocument")) {
            const de = jsGetProp(ctx, node, "documentElement");
            if (de.tag == JS_TAG_OBJECT) {
                if (jsGetPropInt(ctx, de, "nodeType", 0) == 1) {
                    let argv: [1]JSValue = [de];
                    const pr = unsafe { JS_Call(ctx, predicate, jsUndefined(), 1, @ptrCast(&argv[0])) };
                    const matched = !jsIsException(pr) && JS_ToBool(ctx, pr) > 0;
                    if (jsIsException(pr)) { const ex = JS_GetException(ctx); JS_FreeValue(ctx, ex); }
                    JS_FreeValue(ctx, pr);
                    if (matched) {
                        if (single) return de;
                        * = JS_SetPropertyUint32(ctx, out_arr, out_idx.*, JS_DupValue(ctx, de));
                        out_idx.* += 1;
                    }
                }
                const sub = findInSubtreeWalkJs(ctx, de, predicate, single, pierce_shadow, out_arr, out_idx);
                JS_FreeValue(ctx, de);
                if (single && sub.tag == JS_TAG_OBJECT) return sub;
                JS_FreeValue(ctx, sub);
            } else {
                JS_FreeValue(ctx, de);
            }
        } else {
            let c = jsGetProp(ctx, node, "firstChild");
            if (c.tag == JS_TAG_OBJECT) {
                while (c.tag == JS_TAG_OBJECT) {
                    if (jsGetPropInt(ctx, c, "nodeType", 0) == 1) {
                        let argv: [1]JSValue = [c];
                        const pr = unsafe { JS_Call(ctx, predicate, jsUndefined(), 1, @ptrCast(&argv[0])) };
                        const matched = !jsIsException(pr) && JS_ToBool(ctx, pr) > 0;
                        if (jsIsException(pr)) { const ex = JS_GetException(ctx); JS_FreeValue(ctx, ex); }
                        JS_FreeValue(ctx, pr);
                        if (matched) {
                            if (single) return c;
                            * = JS_SetPropertyUint32(ctx, out_arr, out_idx.*, JS_DupValue(ctx, c));
                            out_idx.* += 1;
                        }
                    }
                    const sub = findInSubtreeWalkJs(ctx, c, predicate, single, pierce_shadow, out_arr, out_idx);
                    if (single && sub.tag == JS_TAG_OBJECT) {
                        JS_FreeValue(ctx, c);
                        return sub;
                    }
                    JS_FreeValue(ctx, sub);
                    const nx = jsGetProp(ctx, c, "nextSibling");
                    JS_FreeValue(ctx, c);
                    c = nx;
                }
                JS_FreeValue(ctx, c);
            } else {
                JS_FreeValue(ctx, c);
                const cn = jsGetProp(ctx, node, "childNodes");
                defer JS_FreeValue(ctx, cn);
                if (cn.tag == JS_TAG_OBJECT) {
                    const clen = jsGetPropInt(ctx, cn, "length", 0);
                    let ci: i32 = 0;
                    while (ci < clen) : (ci += 1) {
                        const child = JS_GetPropertyUint32(ctx, cn, @as(u32, @intCast(ci)));
                        if (child.tag == JS_TAG_OBJECT) {
                            if (jsGetPropInt(ctx, child, "nodeType", 0) == 1) {
                                let argv: [1]JSValue = [child];
                                const pr = unsafe { JS_Call(ctx, predicate, jsUndefined(), 1, @ptrCast(&argv[0])) };
                                const matched = !jsIsException(pr) && JS_ToBool(ctx, pr) > 0;
                                if (jsIsException(pr)) { const ex = JS_GetException(ctx); JS_FreeValue(ctx, ex); }
                                JS_FreeValue(ctx, pr);
                                if (matched) {
                                    if (single) return child;
                                    * = JS_SetPropertyUint32(ctx, out_arr, out_idx.*, JS_DupValue(ctx, child));
                                    out_idx.* += 1;
                                }
                            }
                            const sub = findInSubtreeWalkJs(ctx, child, predicate, single, pierce_shadow, out_arr, out_idx);
                            JS_FreeValue(ctx, child);
                            if (single && sub.tag == JS_TAG_OBJECT) return sub;
                            JS_FreeValue(ctx, sub);
                        } else {
                            JS_FreeValue(ctx, child);
                        }
                    }
                }
            }
        }
    } else {
        defer JS_FreeValue(ctx, kids);
        const klen = jsGetPropInt(ctx, kids, "length", 0);
        let ki: i32 = 0;
        while (ki < klen) : (ki += 1) {
            const child = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(ki)));
            if (child.tag == JS_TAG_OBJECT) {
                if (jsGetPropInt(ctx, child, "nodeType", 0) == 1) {
                    let argv: [1]JSValue = [child];
                    const pr = unsafe { JS_Call(ctx, predicate, jsUndefined(), 1, @ptrCast(&argv[0])) };
                    const matched = !jsIsException(pr) && JS_ToBool(ctx, pr) > 0;
                    if (jsIsException(pr)) { const ex = JS_GetException(ctx); JS_FreeValue(ctx, ex); }
                    JS_FreeValue(ctx, pr);
                    if (matched) {
                        if (single) return child;
                        * = JS_SetPropertyUint32(ctx, out_arr, out_idx.*, JS_DupValue(ctx, child));
                        out_idx.* += 1;
                    }
                }
                const sub = findInSubtreeWalkJs(ctx, child, predicate, single, pierce_shadow, out_arr, out_idx);
                JS_FreeValue(ctx, child);
                if (single && sub.tag == JS_TAG_OBJECT) return sub;
                JS_FreeValue(ctx, sub);
            } else {
                JS_FreeValue(ctx, child);
            }
        }
    }

    if (pierce_shadow) {
        const sr = jsGetProp(ctx, node, "shadowRoot");
        defer JS_FreeValue(ctx, sr);
        if (sr.tag == JS_TAG_OBJECT) {
            const sub = findInSubtreeWalkJs(ctx, sr, predicate, single, pierce_shadow, out_arr, out_idx);
            if (single && sub.tag == JS_TAG_OBJECT) return sub;
            JS_FreeValue(ctx, sub);
        }
    }
    return jsNull();
}

fn findInSubtreeForSelector(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    node: JSValue,
    eff: []const u8,
    scope_el: JSValue,
    single: bool,
    out_arr: JSValue,
    out_idx: *u32,
): JSValue {
    if (node.tag != JS_TAG_OBJECT) return jsNull();
    let kids = jsGetProp(ctx, node, "_children");
    let has_kids_arr = kids.tag == JS_TAG_OBJECT && jsGetPropInt(ctx, kids, "length", 0) > 0;
    if (!has_kids_arr) {
        JS_FreeValue(ctx, kids);
        if (jsGetPropInt(ctx, node, "nodeType", 0) == 9 && !jsGetPropBool(ctx, node, "_isJsDocument")) {
            const de = jsGetProp(ctx, node, "documentElement");
            if (de.tag == JS_TAG_OBJECT) {
                if (jsGetPropInt(ctx, de, "nodeType", 0) == 1) {
                    const up = upgradeIfPresent(ctx, de);
                    if (matchesElementSelectorInternal(ctx, alloc, up, eff, scope_el, true, jsUndefined())) {
                        if (single) { JS_FreeValue(ctx, de); return up; }
                        * = JS_SetPropertyUint32(ctx, out_arr, out_idx.*, up);
                        out_idx.* += 1;
                    } else {
                        JS_FreeValue(ctx, up);
                    }
                }
                const sub = findInSubtreeForSelector(ctx, alloc, de, eff, scope_el, single, out_arr, out_idx);
                JS_FreeValue(ctx, de);
                if (single && sub.tag == JS_TAG_OBJECT) return sub;
                JS_FreeValue(ctx, sub);
            } else {
                JS_FreeValue(ctx, de);
            }
        } else {
            let c = jsGetProp(ctx, node, "firstChild");
            if (c.tag == JS_TAG_OBJECT) {
                while (c.tag == JS_TAG_OBJECT) {
                    if (jsGetPropInt(ctx, c, "nodeType", 0) == 1) {
                        const up = upgradeIfPresent(ctx, c);
                        if (matchesElementSelectorInternal(ctx, alloc, up, eff, scope_el, true, jsUndefined())) {
                            if (single) { JS_FreeValue(ctx, c); return up; }
                            * = JS_SetPropertyUint32(ctx, out_arr, out_idx.*, up);
                            out_idx.* += 1;
                        } else {
                            JS_FreeValue(ctx, up);
                        }
                    }
                    const sub = findInSubtreeForSelector(ctx, alloc, c, eff, scope_el, single, out_arr, out_idx);
                    if (single && sub.tag == JS_TAG_OBJECT) {
                        JS_FreeValue(ctx, c);
                        return sub;
                    }
                    JS_FreeValue(ctx, sub);
                    const nx = jsGetProp(ctx, c, "nextSibling");
                    JS_FreeValue(ctx, c);
                    c = nx;
                }
                JS_FreeValue(ctx, c);
            } else {
                JS_FreeValue(ctx, c);
                const cn = jsGetProp(ctx, node, "childNodes");
                defer JS_FreeValue(ctx, cn);
                if (cn.tag == JS_TAG_OBJECT) {
                    const clen = jsGetPropInt(ctx, cn, "length", 0);
                    let ci: i32 = 0;
                    while (ci < clen) : (ci += 1) {
                        const child = JS_GetPropertyUint32(ctx, cn, @as(u32, @intCast(ci)));
                        if (child.tag == JS_TAG_OBJECT) {
                            if (jsGetPropInt(ctx, child, "nodeType", 0) == 1) {
                                const up = upgradeIfPresent(ctx, child);
                                if (matchesElementSelectorInternal(ctx, alloc, up, eff, scope_el, true, jsUndefined())) {
                                    if (single) { JS_FreeValue(ctx, child); return up; }
                                    * = JS_SetPropertyUint32(ctx, out_arr, out_idx.*, up);
                                    out_idx.* += 1;
                                } else {
                                    JS_FreeValue(ctx, up);
                                }
                            }
                            const sub = findInSubtreeForSelector(ctx, alloc, child, eff, scope_el, single, out_arr, out_idx);
                            JS_FreeValue(ctx, child);
                            if (single && sub.tag == JS_TAG_OBJECT) return sub;
                            JS_FreeValue(ctx, sub);
                        } else {
                            JS_FreeValue(ctx, child);
                        }
                    }
                }
            }
        }
    } else {
        defer JS_FreeValue(ctx, kids);
        const klen = jsGetPropInt(ctx, kids, "length", 0);
        let ki: i32 = 0;
        while (ki < klen) : (ki += 1) {
            const child = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(ki)));
            if (child.tag == JS_TAG_OBJECT) {
                if (jsGetPropInt(ctx, child, "nodeType", 0) == 1) {
                    const up = upgradeIfPresent(ctx, child);
                    if (matchesElementSelectorInternal(ctx, alloc, up, eff, scope_el, true, jsUndefined())) {
                        if (single) { JS_FreeValue(ctx, child); return up; }
                        * = JS_SetPropertyUint32(ctx, out_arr, out_idx.*, up);
                        out_idx.* += 1;
                    } else {
                        JS_FreeValue(ctx, up);
                    }
                }
                const sub = findInSubtreeForSelector(ctx, alloc, child, eff, scope_el, single, out_arr, out_idx);
                JS_FreeValue(ctx, child);
                if (single && sub.tag == JS_TAG_OBJECT) return sub;
                JS_FreeValue(ctx, sub);
            } else {
                JS_FreeValue(ctx, child);
            }
        }
    }
    return jsNull();
}

fn upgradeIfPresent(ctx: *JSContext, el: JSValue): JSValue {
    if (jsIsNull(el) || jsIsUndefined(el)) return JS_DupValue(ctx, el);
    if (jsHasGlobalFn(ctx, "upgradeElement")) {
        const up = jsCallGlobal1(ctx, "upgradeElement", el);
        if (up.tag == JS_TAG_OBJECT) return up;
        JS_FreeValue(ctx, up);
    }
    return JS_DupValue(ctx, el);
}

fn newNodeListFromArray(ctx: *JSContext, arr: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const make_fn = jsGetProp(ctx, g, "__capsurf_makeLiveNodeList");
    defer JS_FreeValue(ctx, make_fn);
    if (JS_IsFunction(ctx, make_fn)) {
        let argv: [1]JSValue = [arr];
        const nl = unsafe { JS_Call(ctx, make_fn, g, 1, @ptrCast(&argv[0])) };
        if (!jsIsException(nl)) {
            JS_FreeValue(ctx, arr);
            return nl;
        }
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        JS_FreeValue(ctx, nl);
    }
    return arr;
}

// Need JS_CallConstructor imported from qjs_engine.cp
import { JS_CallConstructor } from "../qjs_engine.cp";

fn needsNativeFallbackOverride(ctx: *JSContext, this_val: JSValue, eff: []const u8): bool {
    let has_colon = false;
    let has_hash = false;
    for (c of eff) {
        if (c == '&' || c == '|' || c == '\\' || c == 0 || c >= 0x80) return true;
        if (c == ':') has_colon = true;
        if (c == '#') has_hash = true;
    }
    if (!has_colon && !has_hash) return false;
    if (has_colon) {
        if (std.mem.indexOf(u8, eff, ":checked") != null ||
            std.mem.indexOf(u8, eff, ":valid") != null ||
            std.mem.indexOf(u8, eff, ":invalid") != null ||
            std.mem.indexOf(u8, eff, ":scope") != null ||
            std.mem.indexOf(u8, eff, ":has(") != null ||
            std.mem.indexOf(u8, eff, ":dir(") != null ||
            std.mem.indexOf(u8, eff, ":link") != null ||
            std.mem.indexOf(u8, eff, ":any-link") != null ||
            std.mem.indexOf(u8, eff, ":visited") != null ||
            std.mem.indexOf(u8, eff, ":target") != null)
        {
            return true;
        }
        // Check /:is(|:where(/i
        let k: usize = 0;
        while (k < eff.len) : (k += 1) {
            if (eff[k] == ':') {
                if (k + 4 <= eff.len && eqlIgnoreCaseAscii(eff[k .. k + 4], ":is(")) return true;
                if (k + 7 <= eff.len && eqlIgnoreCaseAscii(eff[k .. k + 7], ":where(")) return true;
            }
        }
    }
    const nt = jsGetPropInt(ctx, this_val, "nodeType", 0);
    if (has_hash) {
        let doc_for_id = if (nt == 9) JS_DupValue(ctx, this_val) else jsGetProp(ctx, this_val, "ownerDocument");
        defer JS_FreeValue(ctx, doc_for_id);
        if (doc_for_id.tag == JS_TAG_OBJECT && jsGetPropBool(ctx, doc_for_id, "_capsurfIdDirty")) {
            return true;
        }
    }
    if (!has_colon) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const g_doc = jsGetProp(ctx, g, "document");
    defer JS_FreeValue(ctx, g_doc);
    if (jsSameNode(ctx, this_val, g_doc) || nt == 11) {
        const pats: [7][]const u8 = [ ":first-child", ":last-child", ":only-child", ":first-of-type", ":last-of-type", ":only-of-type", ":nth-" ];
        for (p of pats) {
            let pk: usize = 0;
            while (pk + p.len <= eff.len) : (pk += 1) {
                if (eqlIgnoreCaseAscii(eff[pk .. pk + p.len], p)) return true;
            }
        }
    }
    return false;
}

// ============================================================================
// QuickJS Native Entrypoints
// ============================================================================

@c fn qjs_splitTopLevelSelectorList(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const alloc = std.heap.c_allocator;
    const str = jsToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse return jsNull();
    defer selFreeBytes(alloc, str);
    let res = splitTopLevelSelectorList(alloc, str) orelse return jsNull();
    const arr = JS_NewArray(ctx);
    let idx: u32 = 0;
    for (item of res.items) {
        * = JS_SetPropertyUint32(ctx, arr, idx, jsNewString(ctx, item));
        idx += 1;
    }
    return arr;
}

@c fn qjs_validateQuotedCssString(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    const alloc = std.heap.c_allocator;
    const s = jsToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse return jsBool(false);
    defer selFreeBytes(alloc, s);
    return jsBool(validateQuotedCssString(s));
}

@c fn qjs_isValidUnquotedAttrIdent(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    const alloc = std.heap.c_allocator;
    const s = jsToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse return jsBool(false);
    defer selFreeBytes(alloc, s);
    return jsBool(isValidUnquotedAttrIdent(s));
}

@c fn qjs_unescapeCssStringOrIdent(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const arg0 = unsafe { argv[0] };
    const alloc = std.heap.c_allocator;
    const raw = jsToSliceAlloc(ctx, arg0, alloc) orelse return JS_DupValue(ctx, arg0);
    defer selFreeBytes(alloc, raw);
    if (raw.len == 0) return JS_DupValue(ctx, arg0);
    const is_quoted = argc >= 2 && JS_ToBool(ctx, unsafe { argv[1] }) > 0;
    const out = unescapeCssStringOrIdent(alloc, raw, is_quoted);
    defer selFreeBytes(alloc, out);
    return jsNewString(ctx, out);
}

@c fn qjs_consumeSelectorIdent(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsInt(-1);
    const alloc = std.heap.c_allocator;
    const s = jsToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse return jsInt(-1);
    defer selFreeBytes(alloc, s);
    let pos: i32 = 0;
    * = JS_ToInt32(ctx, &pos, unsafe { argv[1] });
    if (pos < 0) return jsInt(-1);
    return jsInt(@as(i32, @intCast(consumeSelectorIdent(s, @as(usize, @intCast(pos))))));
}

@c fn qjs_canonicalizeComplexSelector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const alloc = std.heap.c_allocator;
    const raw = jsToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse return jsNull();
    defer selFreeBytes(alloc, raw);
    const in_has = argc >= 2 && JS_ToBool(ctx, unsafe { argv[1] }) > 0;
    const in_func = argc >= 3 && JS_ToBool(ctx, unsafe { argv[2] }) > 0;
    const in_part = argc >= 4 && JS_ToBool(ctx, unsafe { argv[3] }) > 0;
    const ns_opts = if (argc >= 5) unsafe { argv[4] } else jsUndefined();
    const res = canonicalizeComplexSelector(ctx, alloc, raw, in_has, in_func, in_part, ns_opts) orelse return jsNull();
    defer selFreeBytes(alloc, res);
    return jsNewString(ctx, res);
}

@c fn qjs_stripSelectorComments(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const alloc = std.heap.c_allocator;
    const str = jsToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse return jsNull();
    defer selFreeBytes(alloc, str);
    const res = stripSelectorComments(alloc, str) orelse return jsNull();
    defer if (res.ptr != str.ptr) selFreeBytes(alloc, res);
    return jsNewString(ctx, res);
}

@c fn qjs_preprocessCssInput(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const arg0 = unsafe { argv[0] };
    const alloc = std.heap.c_allocator;
    const str = jsToSliceAlloc(ctx, arg0, alloc) orelse return JS_DupValue(ctx, arg0);
    defer selFreeBytes(alloc, str);
    if (str.len == 0) return JS_DupValue(ctx, arg0);
    const res = preprocessCssInput(alloc, str);
    defer selFreeBytes(alloc, res);
    return jsNewString(ctx, res);
}

@c fn qjs_canonicalizeSelectorList(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const alloc = std.heap.c_allocator;
    const sel = jsToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse return jsNull();
    defer selFreeBytes(alloc, sel);
    const in_has = argc >= 2 && JS_ToBool(ctx, unsafe { argv[1] }) > 0;
    const in_func = argc >= 3 && JS_ToBool(ctx, unsafe { argv[2] }) > 0;
    const ns_opts = if (argc >= 4) unsafe { argv[3] } else jsUndefined();
    const res = canonicalizeSelectorList(ctx, alloc, sel, in_has, in_func, ns_opts) orelse return jsNull();
    defer selFreeBytes(alloc, res);
    return jsNewString(ctx, res);
}

@c fn qjs_validateSelector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.c_allocator;
    const sel = if (argc >= 1) (jsToDomStringAlloc(ctx, unsafe { argv[0] }, alloc) orelse return jsException()) else dupSlice(alloc, "undefined");
    defer selFreeBytes(alloc, sel);
    const res = canonicalizeSelectorList(ctx, alloc, sel, false, false, jsUndefined()) orelse {
        return webidlThrowDOMException(ctx, "The provided selector is invalid.", "SyntaxError");
    };
    defer selFreeBytes(alloc, res);
    return jsNewString(ctx, res);
}

@c fn qjs_hasTopLevelPseudoElement(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    const alloc = std.heap.c_allocator;
    const sel = jsToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse return jsBool(false);
    defer selFreeBytes(alloc, sel);
    return jsBool(hasTopLevelPseudoElement(sel));
}

@c fn qjs_stripPseudoElementSelectors(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "");
    const alloc = std.heap.c_allocator;
    const sel = jsToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse return jsNewString(ctx, "");
    defer selFreeBytes(alloc, sel);
    const res = stripPseudoElementSelectors(alloc, sel);
    defer selFreeBytes(alloc, res);
    return jsNewString(ctx, res);
}

@c fn qjs_wrappedQuerySelector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (argc == 0) return webidlThrowTypeError(ctx, "querySelector: 1 argument required");
    const arg0 = unsafe { argv[0] };
    let raw_len: usize = 0;
    const raw_ptr = JS_ToCStringLen2(ctx, &raw_len, arg0, 0);
    if (raw_ptr == null) return jsException();
    defer JS_FreeCString(ctx, raw_ptr);
    const raw_sel = unsafe { raw_ptr.?[0..raw_len] };
    const s = trimCssWs(raw_sel);

    const is_simple_single = isSimpleSingleAsciiSelector(s);
    if (is_simple_single && s[0] != '#') {
        const orig_fn = unsafe { func_data[0] };
        if (JS_IsFunction(ctx, orig_fn)) {
            const reuse_arg = arg0.tag == JS_TAG_STRING && s.len == raw_sel.len;
            let call_args: [1]JSValue = [if (reuse_arg) arg0 else jsNewString(ctx, s)];
            defer if (!reuse_arg) JS_FreeValue(ctx, call_args[0]);
            const res = unsafe { JS_Call(ctx, orig_fn, this_val, 1, @ptrCast(&call_args[0])) };
            if (jsIsException(res)) return res;
            if (jsIsNull(res) || jsIsUndefined(res)) {
                JS_FreeValue(ctx, res);
                return jsNull();
            }
            const up = upgradeIfPresent(ctx, res);
            JS_FreeValue(ctx, res);
            return up;
        }
        return jsNull();
    }

    const alloc = std.heap.c_allocator;
    let eff: []const u8 = s;
    let eff_owned: ([]u8)? = null;
    defer if (own_eff := eff_owned) selFreeBytes(alloc, own_eff);
    if (!is_simple_single && !isSimpleAsciiSelector(s, true)) {
        const canon = canonicalizeSelectorList(ctx, alloc, s, false, false, jsUndefined()) orelse {
            return webidlThrowDOMException(ctx, "The provided selector is invalid.", "SyntaxError");
        };
        defer selFreeBytes(alloc, canon);
        const stripped = stripPseudoElementSelectors(alloc, canon);
        eff_owned = stripped;
        eff = stripped;
    }
    if (eff.len == 0) return jsNull();

    if (needsNativeFallbackOverride(ctx, this_val, eff)) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const doc = jsGetProp(ctx, g, "document");
        defer JS_FreeValue(ctx, doc);
        let scope_el = if (jsSameNode(ctx, this_val, doc)) jsGetProp(ctx, doc, "documentElement") else JS_DupValue(ctx, this_val);
        if (scope_el.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, scope_el);
            scope_el = JS_DupValue(ctx, this_val);
        }
        defer JS_FreeValue(ctx, scope_el);
        let dummy_idx: u32 = 0;
        let found = jsNull();
        if (jsGetPropInt(ctx, this_val, "nodeType", 0) == 1 && hasTopLevelScope(eff)) {
            const up_self = upgradeIfPresent(ctx, this_val);
            if (matchesElementSelectorInternal(ctx, alloc, up_self, eff, scope_el, true, jsUndefined())) {
                found = up_self;
            } else {
                JS_FreeValue(ctx, up_self);
            }
        }
        if (found.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, found);
            found = findInSubtreeForSelector(ctx, alloc, this_val, eff, scope_el, true, jsUndefined(), &dummy_idx);
        }
        if (found.tag != JS_TAG_OBJECT && jsGetPropInt(ctx, this_val, "nodeType", 0) == 1 && hasTopLevelScope(eff) && hasTopLevelSiblingCombinator(eff)) {
            let sib = jsGetProp(ctx, this_val, "nextElementSibling");
            while (sib.tag == JS_TAG_OBJECT) {
                const up_sib = upgradeIfPresent(ctx, sib);
                if (matchesElementSelectorInternal(ctx, alloc, up_sib, eff, scope_el, true, jsUndefined())) {
                    JS_FreeValue(ctx, sib);
                    found = up_sib;
                    break;
                }
                JS_FreeValue(ctx, up_sib);
                const sub = findInSubtreeForSelector(ctx, alloc, sib, eff, scope_el, true, jsUndefined(), &dummy_idx);
                if (sub.tag == JS_TAG_OBJECT) {
                    JS_FreeValue(ctx, sib);
                    found = sub;
                    break;
                }
                JS_FreeValue(ctx, sub);
                const nx = jsGetProp(ctx, sib, "nextElementSibling");
                JS_FreeValue(ctx, sib);
                sib = nx;
            }
            if (sib.tag == JS_TAG_OBJECT && found.tag != JS_TAG_OBJECT) JS_FreeValue(ctx, sib);
        }
        if (found.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, found);
            return jsNull();
        }
        const up_res = upgradeIfPresent(ctx, found);
        JS_FreeValue(ctx, found);
        return up_res;
    }

    const orig_fn = unsafe { func_data[0] };
    if (JS_IsFunction(ctx, orig_fn)) {
        const reuse_arg = eff_owned == null && arg0.tag == JS_TAG_STRING && eff.len == raw_sel.len;
        let call_args: [1]JSValue = [if (reuse_arg) arg0 else jsNewString(ctx, eff)];
        defer if (!reuse_arg) JS_FreeValue(ctx, call_args[0]);
        const res = unsafe { JS_Call(ctx, orig_fn, this_val, 1, @ptrCast(&call_args[0])) };
        if (jsIsException(res)) return res;
        if (jsIsNull(res) || jsIsUndefined(res)) {
            JS_FreeValue(ctx, res);
            return jsNull();
        }
        const up = upgradeIfPresent(ctx, res);
        JS_FreeValue(ctx, res);
        return up;
    }
    return jsNull();
}

@c fn qjs_wrappedQuerySelectorAll(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (argc == 0) return webidlThrowTypeError(ctx, "querySelectorAll: 1 argument required");
    const arg0 = unsafe { argv[0] };
    let raw_len: usize = 0;
    const raw_ptr = JS_ToCStringLen2(ctx, &raw_len, arg0, 0);
    if (raw_ptr == null) return jsException();
    defer JS_FreeCString(ctx, raw_ptr);
    const raw_sel = unsafe { raw_ptr.?[0..raw_len] };
    const s = trimCssWs(raw_sel);

    const is_simple_single = isSimpleSingleAsciiSelector(s);
    if (is_simple_single && s[0] != '#') {
        const orig_fn = unsafe { func_data[0] };
        const list = JS_NewArray(ctx);
        if (JS_IsFunction(ctx, orig_fn)) {
            const reuse_arg = arg0.tag == JS_TAG_STRING && s.len == raw_sel.len;
            let call_args: [1]JSValue = [if (reuse_arg) arg0 else jsNewString(ctx, s)];
            defer if (!reuse_arg) JS_FreeValue(ctx, call_args[0]);
            const raw = unsafe { JS_Call(ctx, orig_fn, this_val, 1, @ptrCast(&call_args[0])) };
            if (jsIsException(raw)) {
                JS_FreeValue(ctx, list);
                return raw;
            }
            defer JS_FreeValue(ctx, raw);
            if (raw.tag == JS_TAG_OBJECT) {
                const rlen = jsGetPropInt(ctx, raw, "length", 0);
                let ri: i32 = 0;
                while (ri < rlen) : (ri += 1) {
                    const item = JS_GetPropertyUint32(ctx, raw, @as(u32, @intCast(ri)));
                    const up = upgradeIfPresent(ctx, item);
                    JS_FreeValue(ctx, item);
                    * = JS_SetPropertyUint32(ctx, list, @as(u32, @intCast(ri)), up);
                }
            }
        }
        const nl = newNodeListFromArray(ctx, list);
        if (!jsIsException(nl)) webidlBindReceiverRealmProto(ctx, nl, this_val, "NodeList");
        return nl;
    }

    const alloc = std.heap.c_allocator;
    let eff: []const u8 = s;
    let eff_owned: ([]u8)? = null;
    defer if (own_eff := eff_owned) selFreeBytes(alloc, own_eff);
    if (!is_simple_single && !isSimpleAsciiSelector(s, true)) {
        const canon = canonicalizeSelectorList(ctx, alloc, s, false, false, jsUndefined()) orelse {
            return webidlThrowDOMException(ctx, "The provided selector is invalid.", "SyntaxError");
        };
        defer selFreeBytes(alloc, canon);
        const stripped = stripPseudoElementSelectors(alloc, canon);
        eff_owned = stripped;
        eff = stripped;
    }
    if (eff.len == 0) {
        const nl = newNodeListFromArray(ctx, JS_NewArray(ctx));
        if (!jsIsException(nl)) webidlBindReceiverRealmProto(ctx, nl, this_val, "NodeList");
        return nl;
    }

    if (needsNativeFallbackOverride(ctx, this_val, eff)) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const doc = jsGetProp(ctx, g, "document");
        defer JS_FreeValue(ctx, doc);
        let scope_el = if (jsSameNode(ctx, this_val, doc)) jsGetProp(ctx, doc, "documentElement") else JS_DupValue(ctx, this_val);
        if (scope_el.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, scope_el);
            scope_el = JS_DupValue(ctx, this_val);
        }
        defer JS_FreeValue(ctx, scope_el);

        const out_arr = JS_NewArray(ctx);
        let out_idx: u32 = 0;
        const is_el_scope = jsGetPropInt(ctx, this_val, "nodeType", 0) == 1 && hasTopLevelScope(eff);
        if (is_el_scope) {
            const up_self = upgradeIfPresent(ctx, this_val);
            if (matchesElementSelectorInternal(ctx, alloc, up_self, eff, scope_el, true, jsUndefined())) {
                * = JS_SetPropertyUint32(ctx, out_arr, out_idx, up_self);
                out_idx += 1;
            } else {
                JS_FreeValue(ctx, up_self);
            }
        }
        const dummy = findInSubtreeForSelector(ctx, alloc, this_val, eff, scope_el, false, out_arr, &out_idx);
        JS_FreeValue(ctx, dummy);
        if (is_el_scope && hasTopLevelSiblingCombinator(eff)) {
            let sib = jsGetProp(ctx, this_val, "nextElementSibling");
            while (sib.tag == JS_TAG_OBJECT) {
                const up_sib = upgradeIfPresent(ctx, sib);
                if (matchesElementSelectorInternal(ctx, alloc, up_sib, eff, scope_el, true, jsUndefined())) {
                    * = JS_SetPropertyUint32(ctx, out_arr, out_idx, up_sib);
                    out_idx += 1;
                } else {
                    JS_FreeValue(ctx, up_sib);
                }
                const sub_d = findInSubtreeForSelector(ctx, alloc, sib, eff, scope_el, false, out_arr, &out_idx);
                JS_FreeValue(ctx, sub_d);
                const nx = jsGetProp(ctx, sib, "nextElementSibling");
                JS_FreeValue(ctx, sib);
                sib = nx;
            }
            JS_FreeValue(ctx, sib);
        }
        const nl = newNodeListFromArray(ctx, out_arr);
        if (!jsIsException(nl)) webidlBindReceiverRealmProto(ctx, nl, this_val, "NodeList");
        return nl;
    }

    const orig_fn = unsafe { func_data[0] };
    const list = JS_NewArray(ctx);
    if (JS_IsFunction(ctx, orig_fn)) {
        const reuse_arg = eff_owned == null && arg0.tag == JS_TAG_STRING && eff.len == raw_sel.len;
        let call_args: [1]JSValue = [if (reuse_arg) arg0 else jsNewString(ctx, eff)];
        defer if (!reuse_arg) JS_FreeValue(ctx, call_args[0]);
        const raw = unsafe { JS_Call(ctx, orig_fn, this_val, 1, @ptrCast(&call_args[0])) };
        if (jsIsException(raw)) {
            JS_FreeValue(ctx, list);
            return raw;
        }
        defer JS_FreeValue(ctx, raw);
        if (raw.tag == JS_TAG_OBJECT) {
            const rlen = jsGetPropInt(ctx, raw, "length", 0);
            let ri: i32 = 0;
            while (ri < rlen) : (ri += 1) {
                const item = JS_GetPropertyUint32(ctx, raw, @as(u32, @intCast(ri)));
                const up = upgradeIfPresent(ctx, item);
                JS_FreeValue(ctx, item);
                * = JS_SetPropertyUint32(ctx, list, @as(u32, @intCast(ri)), up);
            }
        }
    }
    const nl_out = newNodeListFromArray(ctx, list);
    if (!jsIsException(nl_out)) webidlBindReceiverRealmProto(ctx, nl_out, this_val, "NodeList");
    return nl_out;
}

@c fn qjs_wrapQuerySelector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    let data: [1]JSValue = [if (argc >= 1) unsafe { argv[0] } else jsUndefined()];
    return unsafe { JS_NewCFunctionData2(ctx, qjs_wrappedQuerySelector, "querySelector", 1, 0, 1, @ptrCast(&data[0])) };
}

@c fn qjs_wrapQuerySelectorAll(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    let data: [1]JSValue = [if (argc >= 1) unsafe { argv[0] } else jsUndefined()];
    return unsafe { JS_NewCFunctionData2(ctx, qjs_wrappedQuerySelectorAll, "querySelectorAll", 1, 0, 1, @ptrCast(&data[0])) };
}

@c fn qjs_getElementValidityState(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "none");
    const alloc = std.heap.c_allocator;
    const st = getElementValidityState(ctx, unsafe { argv[0] }, alloc, 0);
    return switch (st) {
        .none => jsNewString(ctx, "none"),
        .valid => jsNewString(ctx, "valid"),
        .invalid => jsNewString(ctx, "invalid"),
    };
}

@c fn qjs_matchesCompoundSelector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsBool(false);
    const alloc = std.heap.c_allocator;
    const comp = jsToSliceAlloc(ctx, unsafe { argv[1] }, alloc) orelse return jsBool(false);
    defer selFreeBytes(alloc, comp);
    const sr = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    const nsm = if (argc >= 4) unsafe { argv[3] } else jsUndefined();
    return jsBool(matchesCompoundSelector(ctx, alloc, unsafe { argv[0] }, comp, sr, nsm));
}

@c fn qjs_consumeCssEscape(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsInt(-1);
    const alloc = std.heap.c_allocator;
    const s = jsToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse return jsInt(-1);
    defer selFreeBytes(alloc, s);
    let idx: i32 = 0;
    * = JS_ToInt32(ctx, &idx, unsafe { argv[1] });
    if (idx < 0) return jsInt(-1);
    return jsInt(@as(i32, @intCast(consumeCssEscape(s, @as(usize, @intCast(idx))))));
}

@c fn qjs_unescapeCssIdent(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const arg0 = unsafe { argv[0] };
    const alloc = std.heap.c_allocator;
    const raw = jsToSliceAlloc(ctx, arg0, alloc) orelse return JS_DupValue(ctx, arg0);
    defer selFreeBytes(alloc, raw);
    if (raw.len == 0) return JS_DupValue(ctx, arg0);
    const out = unescapeCssIdent(alloc, raw);
    defer selFreeBytes(alloc, out);
    return jsNewString(ctx, out);
}

@c fn qjs_scanIdentWithEscapes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsInt(0);
    const alloc = std.heap.c_allocator;
    const s = jsToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse return jsInt(0);
    defer selFreeBytes(alloc, s);
    let idx: i32 = 0;
    * = JS_ToInt32(ctx, &idx, unsafe { argv[1] });
    if (idx < 0) return jsInt(0);
    return jsInt(@as(i32, @intCast(scanIdentWithEscapes(s, @as(usize, @intCast(idx))))));
}

@c fn qjs_splitComplexSelector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const arr = JS_NewArray(ctx);
    if (argc < 1) return arr;
    const alloc = std.heap.c_allocator;
    const sel = jsToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse return arr;
    defer selFreeBytes(alloc, sel);
    let parts = splitComplexSelector(alloc, sel);
    defer freeSplitComplexParts(alloc, &parts);
    let idx: u32 = 0;
    for (p of parts.items) {
        * = JS_SetPropertyUint32(ctx, arr, idx, jsNewString(ctx, p));
        idx += 1;
    }
    return arr;
}

@c fn qjs_matchesComplexParts(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsBool(false);
    const parts_val = unsafe { argv[1] };
    if (parts_val.tag != JS_TAG_OBJECT) return jsBool(false);
    const plen = jsGetPropInt(ctx, parts_val, "length", 0);
    if (plen <= 0) return jsBool(false);
    const alloc = std.heap.c_allocator;
    let parts = ManagedVec<[]const u8>.init(alloc);
    defer {
        for (p of parts.items) selFreeBytes(alloc, p);
        parts.deinit();
    }
    let pi: i32 = 0;
    while (pi < plen) : (pi += 1) {
        const pv = JS_GetPropertyUint32(ctx, parts_val, @as(u32, @intCast(pi)));
        defer JS_FreeValue(ctx, pv);
        const ps = jsToSliceAlloc(ctx, pv, alloc) orelse dupSlice(alloc, "");
        parts.push(ps) catch {};
    }
    const sr = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    const ha = if (argc >= 4) unsafe { argv[3] } else jsUndefined();
    const nsm = if (argc >= 5) unsafe { argv[4] } else jsUndefined();
    return jsBool(matchesComplexPartsSlice(ctx, alloc, unsafe { argv[0] }, parts.items, sr, ha, nsm));
}

@c fn qjs_matchesComplexSelector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsBool(false);
    const alloc = std.heap.c_allocator;
    const sel = jsToSliceAlloc(ctx, unsafe { argv[1] }, alloc) orelse return jsBool(false);
    defer selFreeBytes(alloc, sel);
    const sr = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    const nsm = if (argc >= 4) unsafe { argv[3] } else jsUndefined();
    return jsBool(matchesComplexSelector(ctx, alloc, unsafe { argv[0] }, sel, sr, nsm));
}

@c fn qjs_matchesNthChild(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsBool(false);
    const alloc = std.heap.c_allocator;
    const expr = jsToSliceAlloc(ctx, unsafe { argv[1] }, alloc) orelse dupSlice(alloc, "");
    defer selFreeBytes(alloc, expr);
    const from_last = argc >= 3 && JS_ToBool(ctx, unsafe { argv[2] }) > 0;
    const of_type = argc >= 4 && JS_ToBool(ctx, unsafe { argv[3] }) > 0;
    const sr = if (argc >= 5) unsafe { argv[4] } else jsUndefined();
    const nsm = if (argc >= 6) unsafe { argv[5] } else jsUndefined();
    return jsBool(matchesNthChild(ctx, alloc, unsafe { argv[0] }, expr, from_last, of_type, sr, nsm));
}

@c fn qjs_splitSelectorList(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const arr = JS_NewArray(ctx);
    if (argc < 1) return arr;
    const alloc = std.heap.c_allocator;
    const sel = jsToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse return arr;
    defer selFreeBytes(alloc, sel);
    let list = splitSelectorList(alloc, sel);
    defer list.deinit();
    let idx: u32 = 0;
    for (item of list.items) {
        * = JS_SetPropertyUint32(ctx, arr, idx, jsNewString(ctx, item));
        idx += 1;
    }
    return arr;
}

@c fn qjs_matchesElementSelector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsBool(false);
    const alloc = std.heap.c_allocator;
    const sel = jsToDomStringAlloc(ctx, unsafe { argv[1] }, alloc) orelse return jsBool(false);
    defer selFreeBytes(alloc, sel);
    const sr = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    const no_nf = argc >= 4 && JS_ToBool(ctx, unsafe { argv[3] }) > 0;
    const nsm = if (argc >= 5) unsafe { argv[4] } else jsUndefined();
    return jsBool(matchesElementSelectorInternal(ctx, alloc, unsafe { argv[0] }, sel, sr, no_nf, nsm));
}

@c fn qjs_findInSubtree(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNull();
    const root = unsafe { argv[0] };
    const pred = unsafe { argv[1] };
    const single = argc >= 3 && JS_ToBool(ctx, unsafe { argv[2] }) > 0;
    const pierce = argc >= 4 && JS_ToBool(ctx, unsafe { argv[3] }) > 0;
    const out_arr = if (single) jsUndefined() else JS_NewArray(ctx);
    let out_idx: u32 = 0;
    const r = findInSubtreeWalkJs(ctx, root, pred, single, pierce, out_arr, &out_idx);
    if (single) return r;
    JS_FreeValue(ctx, r);
    return out_arr;
}

@c fn qjs_hasTopLevelScope(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    const alloc = std.heap.c_allocator;
    const sel = jsToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse return jsBool(false);
    defer selFreeBytes(alloc, sel);
    return jsBool(hasTopLevelScope(sel));
}

@c fn qjs_hasTopLevelSiblingCombinator(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    const alloc = std.heap.c_allocator;
    const sel = jsToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse return jsBool(false);
    defer selFreeBytes(alloc, sel);
    return jsBool(hasTopLevelSiblingCombinator(sel));
}

@c fn qjs_findInScope(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsNull();
    const root = unsafe { argv[0] };
    const alloc = std.heap.c_allocator;
    const eff = jsToSliceAlloc(ctx, unsafe { argv[1] }, alloc) orelse dupSlice(alloc, "");
    defer selFreeBytes(alloc, eff);
    const pred = unsafe { argv[2] };
    const single = argc >= 4 && JS_ToBool(ctx, unsafe { argv[3] }) > 0;

    if (root.tag != JS_TAG_OBJECT || jsGetPropInt(ctx, root, "nodeType", 0) != 1 || !hasTopLevelScope(eff)) {
        const out_arr = if (single) jsUndefined() else JS_NewArray(ctx);
        let out_idx: u32 = 0;
        const r = findInSubtreeWalkJs(ctx, root, pred, single, false, out_arr, &out_idx);
        if (single) return r;
        JS_FreeValue(ctx, r);
        return out_arr;
    }

    const out_arr = if (single) jsUndefined() else JS_NewArray(ctx);
    let out_idx: u32 = 0;
    {
        let argv_p: [1]JSValue = [root];
        const pr = unsafe { JS_Call(ctx, pred, jsUndefined(), 1, @ptrCast(&argv_p[0])) };
        const matched = !jsIsException(pr) && JS_ToBool(ctx, pr) > 0;
        if (jsIsException(pr)) { const ex = JS_GetException(ctx); JS_FreeValue(ctx, ex); }
        JS_FreeValue(ctx, pr);
        if (matched) {
            if (single) return JS_DupValue(ctx, root);
            * = JS_SetPropertyUint32(ctx, out_arr, out_idx, JS_DupValue(ctx, root));
            out_idx += 1;
        }
    }
    const sub = findInSubtreeWalkJs(ctx, root, pred, single, false, out_arr, &out_idx);
    if (single && sub.tag == JS_TAG_OBJECT) return sub;
    JS_FreeValue(ctx, sub);

    if (hasTopLevelSiblingCombinator(eff)) {
        let sib = jsGetProp(ctx, root, "nextElementSibling");
        while (sib.tag == JS_TAG_OBJECT) {
            let argv_s: [1]JSValue = [sib];
            const pr = unsafe { JS_Call(ctx, pred, jsUndefined(), 1, @ptrCast(&argv_s[0])) };
            const matched = !jsIsException(pr) && JS_ToBool(ctx, pr) > 0;
            if (jsIsException(pr)) { const ex = JS_GetException(ctx); JS_FreeValue(ctx, ex); }
            JS_FreeValue(ctx, pr);
            if (matched) {
                if (single) return sib;
                * = JS_SetPropertyUint32(ctx, out_arr, out_idx, JS_DupValue(ctx, sib));
                out_idx += 1;
            }
            const sib_sub = findInSubtreeWalkJs(ctx, sib, pred, single, false, out_arr, &out_idx);
            if (single && sib_sub.tag == JS_TAG_OBJECT) {
                JS_FreeValue(ctx, sib);
                return sib_sub;
            }
            JS_FreeValue(ctx, sib_sub);
            const nx = jsGetProp(ctx, sib, "nextElementSibling");
            JS_FreeValue(ctx, sib);
            sib = nx;
        }
        JS_FreeValue(ctx, sib);
    }

    if (single) return jsNull();
    return out_arr;
}

@c fn qjs_dfGetElementById(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    const target_id = if (argc >= 1) (jsToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse dupSlice(alloc, "")) else dupSlice(alloc, "");
    defer selFreeBytes(alloc, target_id);
    if (target_id.len == 0) return jsNull();
    // Search subtree for element with matching id
    const found = findInSubtreeById(ctx, alloc, this_val, target_id);
    if (found.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, found);
        return jsNull();
    }
    const up = upgradeIfPresent(ctx, found);
    JS_FreeValue(ctx, found);
    return up;
}

fn findInSubtreeById(ctx: *JSContext, alloc: std.mem.Allocator, node: JSValue, target_id: []const u8): JSValue {
    if (node.tag != JS_TAG_OBJECT) return jsNull();
    let c = jsGetProp(ctx, node, "firstChild");
    while (c.tag == JS_TAG_OBJECT) {
        if (jsGetPropInt(ctx, c, "nodeType", 0) == 1) {
            let matched = false;
            if (id_prop := jsGetPropStrAlloc(ctx, c, "id", alloc)) {
                matched = std.mem.eql(u8, id_prop, target_id);
                selFreeBytes(alloc, id_prop);
            }
            if (!matched) {
                if (id_attr := jsGetAttr(ctx, c, "id", alloc)) {
                    matched = std.mem.eql(u8, id_attr, target_id);
                    selFreeBytes(alloc, id_attr);
                }
            }
            if (matched) return c;
        }
        const sub = findInSubtreeById(ctx, alloc, c, target_id);
        if (sub.tag == JS_TAG_OBJECT) {
            JS_FreeValue(ctx, c);
            return sub;
        }
        JS_FreeValue(ctx, sub);
        const nx = jsGetProp(ctx, c, "nextSibling");
        JS_FreeValue(ctx, c);
        c = nx;
    }
    JS_FreeValue(ctx, c);
    return jsNull();
}

@c fn qjs_dfQuerySelector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { qjs_wrappedQuerySelector(ctx, this_val, argc, argv, 0, @ptrCast(&dummy[0])) };
}

@c fn qjs_dfQuerySelectorAll(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { qjs_wrappedQuerySelectorAll(ctx, this_val, argc, argv, 0, @ptrCast(&dummy[0])) };
}

pub fn registerSelectorHelpers(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    * = rt;
    defineMethod(ctx, global_obj, "__capsurf_canonicalizeSelector", qjs_canonicalizeSelectorList, 4);
    defineMethod(ctx, global_obj, "__capsurf_matchesElementSelector", qjs_matchesElementSelector, 5);
    defineMethod(ctx, global_obj, "splitTopLevelSelectorList", qjs_splitTopLevelSelectorList, 1);
    defineMethod(ctx, global_obj, "validateQuotedCssString", qjs_validateQuotedCssString, 1);
    defineMethod(ctx, global_obj, "isValidUnquotedAttrIdent", qjs_isValidUnquotedAttrIdent, 1);
    defineMethod(ctx, global_obj, "unescapeCssStringOrIdent", qjs_unescapeCssStringOrIdent, 2);
    defineMethod(ctx, global_obj, "consumeSelectorIdent", qjs_consumeSelectorIdent, 2);
    defineMethod(ctx, global_obj, "canonicalizeComplexSelector", qjs_canonicalizeComplexSelector, 5);
    defineMethod(ctx, global_obj, "stripSelectorComments", qjs_stripSelectorComments, 1);
    defineMethod(ctx, global_obj, "preprocessCssInput", qjs_preprocessCssInput, 1);
    defineMethod(ctx, global_obj, "canonicalizeSelectorList", qjs_canonicalizeSelectorList, 4);
    defineMethod(ctx, global_obj, "validateSelector", qjs_validateSelector, 1);
    defineMethod(ctx, global_obj, "hasTopLevelPseudoElement", qjs_hasTopLevelPseudoElement, 1);
    defineMethod(ctx, global_obj, "stripPseudoElementSelectors", qjs_stripPseudoElementSelectors, 1);
    defineMethod(ctx, global_obj, "wrapQuerySelector", qjs_wrapQuerySelector, 1);
    defineMethod(ctx, global_obj, "wrapQuerySelectorAll", qjs_wrapQuerySelectorAll, 1);
    defineMethod(ctx, global_obj, "getElementValidityState", qjs_getElementValidityState, 1);
    defineMethod(ctx, global_obj, "matchesCompoundSelector", qjs_matchesCompoundSelector, 4);
    defineMethod(ctx, global_obj, "consumeCssEscape", qjs_consumeCssEscape, 2);
    defineMethod(ctx, global_obj, "unescapeCssIdent", qjs_unescapeCssIdent, 1);
    defineMethod(ctx, global_obj, "scanIdentWithEscapes", qjs_scanIdentWithEscapes, 2);
    defineMethod(ctx, global_obj, "splitComplexSelector", qjs_splitComplexSelector, 1);
    defineMethod(ctx, global_obj, "matchesComplexParts", qjs_matchesComplexParts, 5);
    defineMethod(ctx, global_obj, "matchesComplexSelector", qjs_matchesComplexSelector, 4);
    defineMethod(ctx, global_obj, "matchesNthChild", qjs_matchesNthChild, 6);
    defineMethod(ctx, global_obj, "splitSelectorList", qjs_splitSelectorList, 1);
    defineMethod(ctx, global_obj, "matchesElementSelector", qjs_matchesElementSelector, 5);
    defineMethod(ctx, global_obj, "findInSubtree", qjs_findInSubtree, 4);
    defineMethod(ctx, global_obj, "hasTopLevelScope", qjs_hasTopLevelScope, 1);
    defineMethod(ctx, global_obj, "hasTopLevelSiblingCombinator", qjs_hasTopLevelSiblingCombinator, 1);
    defineMethod(ctx, global_obj, "findInScope", qjs_findInScope, 4);

    // Patch DocumentFragment.prototype if already present on global_obj
    const df_ctor = jsGetProp(ctx, global_obj, "DocumentFragment");
    defer JS_FreeValue(ctx, df_ctor);
    if (df_ctor.tag == JS_TAG_OBJECT) {
        const df_proto = jsGetProp(ctx, df_ctor, "prototype");
        defer JS_FreeValue(ctx, df_proto);
        if (df_proto.tag == JS_TAG_OBJECT) {
            defineMethod(ctx, df_proto, "getElementById", qjs_dfGetElementById, 1);
            defineMethod(ctx, df_proto, "querySelector", qjs_dfQuerySelector, 1);
            defineMethod(ctx, df_proto, "querySelectorAll", qjs_dfQuerySelectorAll, 1);
        }
    }
}
