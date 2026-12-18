// src/js/impl/url_impl.cp
// Native CP implementation for WHATWG URL & URLSearchParams

import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_IsArray,
    JS_IsFunction,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetProperty,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_NewAtom,
    JS_FreeAtom,
    JS_ValueToAtom,
    JS_NewCFunction2,
    JS_CFUNC_constructor,
    JS_Call,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_ToFloat64,
    JS_ToBool,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_GetException,
    JS_PROP_CONFIGURABLE,
    JS_PROP_C_W_E,
    jsInt,
    jsBool,
    jsNewString,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
} from "../qjs_engine.cp";
@c {
    "quickjs.h",
    fn JS_GetPrototype(ctx: *JSContext, val: JSValue): JSValue;
}
import {
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

pub let g_url_class_id: u32 = 0;
pub let g_url_search_params_class_id: u32 = 0;
pub let g_url_sp_iter_class_id: u32 = 0;

struct ParsedURL {
    protocol: []u8,
    username: []u8,
    password: []u8,
    host: []u8,
    hostname: []u8,
    port: []u8,
    pathname: []u8,
    search: []u8,
    hash: []u8,
    origin: []u8,
    href: []u8,
    has_host: bool = false,
    opaque_path: bool = false,
}

fn freeSlice(alloc: std.mem.Allocator, s: []u8) {
    if (s.len > 0) alloc.free(s);
}

fn dupSlice(alloc: std.mem.Allocator, s: []const u8): []u8 {
    if (s.len == 0) {
        let empty: [0]u8 = [];
        return empty[0..0];
    }
    const buf = alloc.alloc(u8, s.len) catch {
        let empty: [0]u8 = [];
        return empty[0..0];
    };
    @memcpy(buf, s);
    return buf;
}

fn listToOwned(alloc: std.mem.Allocator, list: *std.ArrayListUnmanaged(u8)): []u8 {
    return list.toOwnedSlice(alloc) catch {
        let empty: [0]u8 = [];
        return empty[0..0];
    };
}

fn freeParsedURL(alloc: std.mem.Allocator, p: *ParsedURL) {
    freeSlice(alloc, p.protocol);
    freeSlice(alloc, p.username);
    freeSlice(alloc, p.password);
    freeSlice(alloc, p.host);
    freeSlice(alloc, p.hostname);
    freeSlice(alloc, p.port);
    freeSlice(alloc, p.pathname);
    freeSlice(alloc, p.search);
    freeSlice(alloc, p.hash);
    freeSlice(alloc, p.origin);
    freeSlice(alloc, p.href);
}

struct URLData {
    parsed: ParsedURL,
    search_params_obj: JSValue,
}

struct SearchParamEntry {
    name: []u8,
    value: []u8,
}

struct URLSearchParamsData {
    entries: std.ArrayListUnmanaged(SearchParamEntry) = .empty,
    url_obj: JSValue,
}

struct SearchParamsIterData {
    kind: u8,
    idx: usize,
    sp_obj: JSValue,
}

struct HostPortResult {
    hostname: []u8,
    port: []u8,
    host: []u8,
}

struct AuthorityResult {
    username: []u8,
    password: []u8,
    hostname: []u8,
    port: []u8,
    host: []u8,
}

// ---------------------------------------------------------------------------
// UTF-8 / USVString / Hex Helpers
// ---------------------------------------------------------------------------

fn hexUpperChar(n: u8): u8 {
    if (n < 10) return '0' + n;
    return 'A' + (n - 10);
}

fn parseHexDigit(ch: u8): i32 {
    if (ch >= '0' && ch <= '9') return (ch - '0') as i32;
    if (ch >= 'a' && ch <= 'f') return (ch - 'a' + 10) as i32;
    if (ch >= 'A' && ch <= 'F') return (ch - 'A' + 10) as i32;
    return -1;
}

fn appendPercentEncodedByte(alloc: std.mem.Allocator, out: *std.ArrayListUnmanaged(u8), b: u8) {
    out.append(alloc, '%') catch {};
    out.append(alloc, hexUpperChar((b >> 4) & 0x0F)) catch {};
    out.append(alloc, hexUpperChar(b & 0x0F)) catch {};
}

fn sanitizeUsvBytes(alloc: std.mem.Allocator, input: []const u8): []u8 {
    let out = std.ArrayListUnmanaged(u8).empty;
    let i: usize = 0;
    while (i < input.len) {
        const b0 = input[i];
        if (b0 < 0x80) {
            out.append(alloc, b0) catch {};
            i += 1;
            continue;
        }
        // Check CESU-8 lone surrogate: ED [A0..BF] [80..BF]
        if (b0 == 0xED && i + 2 < input.len && input[i + 1] >= 0xA0 && input[i + 1] <= 0xBF && input[i + 2] >= 0x80 && input[i + 2] <= 0xBF) {
            // U+FFFD in UTF-8: EF BF BD
            out.appendSlice(alloc, "\xEF\xBF\xBD") catch {};
            i += 3;
            continue;
        }
        const seq_len = std.unicode.utf8ByteSequenceLength(b0) catch {
            out.appendSlice(alloc, "\xEF\xBF\xBD") catch {};
            i += 1;
            continue;
        };
        if (i + seq_len > input.len) {
            out.appendSlice(alloc, "\xEF\xBF\xBD") catch {};
            i += 1;
            continue;
        }
        const cp = std.unicode.utf8Decode(input[i .. i + seq_len]) catch {
            out.appendSlice(alloc, "\xEF\xBF\xBD") catch {};
            i += 1;
            continue;
        };
        if (cp >= 0xD800 && cp <= 0xDFFF) {
            out.appendSlice(alloc, "\xEF\xBF\xBD") catch {};
        } else {
            out.appendSlice(alloc, input[i .. i + seq_len]) catch {};
        }
        i += seq_len;
    }
    return out.toOwnedSlice(alloc) catch {
        out.deinit(alloc);
        return dupSlice(alloc, "");
    };
}

fn jsValToUsvSlice(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): ([]u8)? {
    let slen: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &slen, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const raw = unsafe { ptr.?[0..slen] };
    return sanitizeUsvBytes(alloc, raw);
}

fn compareUtf16Order(a: []const u8, b: []const u8): i32 {
    let ia: usize = 0;
    let ib: usize = 0;
    let a_surr: u16 = 0;
    let b_surr: u16 = 0;
    while (true) {
        let ua: u32 = 0;
        let has_a = false;
        if (a_surr != 0) {
            ua = a_surr as u32;
            a_surr = 0;
            has_a = true;
        } else if (ia < a.len) {
            const sl = std.unicode.utf8ByteSequenceLength(a[ia]) catch 1;
            if (ia + sl <= a.len) {
                const cp = std.unicode.utf8Decode(a[ia .. ia + sl]) catch 0xFFFD;
                ia += sl;
                if (cp > 0xFFFF) {
                    const adj = (cp - 0x10000) as u32;
                    ua = @as(u32, 0xD800) + (adj >> 10);
                    a_surr = (@as(u32, 0xDC00) + (adj & 0x3FF)) as u16;
                } else {
                    ua = cp as u32;
                }
            } else {
                ua = a[ia] as u32;
                ia += 1;
            }
            has_a = true;
        }

        let ub: u32 = 0;
        let has_b = false;
        if (b_surr != 0) {
            ub = b_surr as u32;
            b_surr = 0;
            has_b = true;
        } else if (ib < b.len) {
            const sl = std.unicode.utf8ByteSequenceLength(b[ib]) catch 1;
            if (ib + sl <= b.len) {
                const cp = std.unicode.utf8Decode(b[ib .. ib + sl]) catch 0xFFFD;
                ib += sl;
                if (cp > 0xFFFF) {
                    const adj = (cp - 0x10000) as u32;
                    ub = @as(u32, 0xD800) + (adj >> 10);
                    b_surr = (@as(u32, 0xDC00) + (adj & 0x3FF)) as u16;
                } else {
                    ub = cp as u32;
                }
            } else {
                ub = b[ib] as u32;
                ib += 1;
            }
            has_b = true;
        }

        if (!has_a && !has_b) return 0;
        if (!has_a) return -1;
        if (!has_b) return 1;
        if (ua < ub) return -1;
        if (ua > ub) return 1;
    }
}

// ---------------------------------------------------------------------------
// WHATWG URL Helpers: Path, Punycode, IPv4, IPv6, Authority, Percent-Encoding
// ---------------------------------------------------------------------------

fn isSpecialProtocol(protocol: []const u8): bool {
    return std.mem.eql(u8, protocol, "http:") ||
        std.mem.eql(u8, protocol, "https:") ||
        std.mem.eql(u8, protocol, "ws:") ||
        std.mem.eql(u8, protocol, "wss:") ||
        std.mem.eql(u8, protocol, "ftp:") ||
        std.mem.eql(u8, protocol, "file:");
}

fn stripDefaultPort(protocol: []const u8, port: []const u8): []const u8 {
    if ((std.mem.eql(u8, protocol, "http:") || std.mem.eql(u8, protocol, "ws:")) && std.mem.eql(u8, port, "80")) {
        return "";
    }
    if ((std.mem.eql(u8, protocol, "https:") || std.mem.eql(u8, protocol, "wss:")) && std.mem.eql(u8, port, "443")) {
        return "";
    }
    if (std.mem.eql(u8, protocol, "ftp:") && std.mem.eql(u8, port, "21")) {
        return "";
    }
    return port;
}

fn hasForbiddenHostChar(s: []const u8): bool {
    for (ch of s) {
        if (ch == 0 || ch == '\t' || ch == '\n' || ch == '\r' || ch == ' ' ||
            ch == '#' || ch == '/' || ch == ':' || ch == '<' || ch == '>' ||
            ch == '?' || ch == '@' || ch == '[' || ch == '\\' || ch == ']' ||
            ch == '^' || ch == '|') {
            return true;
        }
    }
    return false;
}

fn hasForbiddenDomainChar(s: []const u8): bool {
    for (ch of s) {
        if (ch <= 0x20 || ch == 0x7F || ch == '%' ||
            ch == '#' || ch == '/' || ch == ':' || ch == '<' || ch == '>' ||
            ch == '?' || ch == '@' || ch == '[' || ch == '\\' || ch == ']' ||
            ch == '^' || ch == '|') {
            return true;
        }
    }
    return false;
}

fn isWindowsDriveLetter(s: []const u8): bool {
    if (s.len != 2) return false;
    const c0 = s[0];
    const is_alpha = (c0 >= 'a' && c0 <= 'z') || (c0 >= 'A' && c0 <= 'Z');
    return is_alpha && (s[1] == ':' || s[1] == '|');
}

fn stripAsciiTabsAndNewlines(alloc: std.mem.Allocator, raw: []const u8): []u8 {
    let out = std.ArrayListUnmanaged(u8).empty;
    for (ch of raw) {
        if (ch == '\t' || ch == '\n' || ch == '\r') continue;
        out.append(alloc, ch) catch {};
    }
    return listToOwned(alloc, &out);
}

fn isSingleDotSeg(seg: []const u8): bool {
    return std.mem.eql(u8, seg, ".") || std.ascii.eqlIgnoreCase(seg, "%2e");
}

fn isDoubleDotSeg(seg: []const u8): bool {
    return std.mem.eql(u8, seg, "..") ||
        std.ascii.eqlIgnoreCase(seg, ".%2e") ||
        std.ascii.eqlIgnoreCase(seg, "%2e.") ||
        std.ascii.eqlIgnoreCase(seg, "%2e%2e");
}

fn hasWhitespaceChar(s: []const u8): bool {
    for (ch of s) {
        if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == 0x0B || ch == 0x0C) {
            return true;
        }
    }
    return false;
}

fn hasNonAscii(s: []const u8): bool {
    for (ch of s) {
        if (ch >= 0x80) return true;
    }
    return false;
}

fn resolveRelativePath(alloc: std.mem.Allocator, p: []const u8): []u8 {
    return resolveRelativePathMode(alloc, p, false);
}

fn resolveRelativePathMode(alloc: std.mem.Allocator, p: []const u8, is_file: bool): []u8 {
    let segs = std.ArrayListUnmanaged([]const u8).empty;
    defer segs.deinit(alloc);

    let start: usize = 0;
    let i: usize = 0;
    while (i <= p.len) : (i += 1) {
        if (i == p.len || p[i] == '/') {
            const seg = p[start..i];
            const is_last = (i == p.len);
            if (isSingleDotSeg(seg)) {
                if (is_last) segs.append(alloc, "") catch {};
            } else if (isDoubleDotSeg(seg)) {
                if (segs.items.len > 1 && !(is_file && segs.items.len == 2 && isWindowsDriveLetter(segs.items[1]))) {
                    * = segs.pop();
                }
                if (is_last) segs.append(alloc, "") catch {};
            } else {
                segs.append(alloc, seg) catch {};
            }
            start = i + 1;
        }
    }

    let out = std.ArrayListUnmanaged(u8).empty;
    let seg_idx: usize = 0;
    for (seg of segs.items) {
        if (seg_idx > 0) out.append(alloc, '/') catch {};
        if (is_file && seg_idx == 1 && isWindowsDriveLetter(seg) && seg[1] == '|') {
            out.append(alloc, seg[0]) catch {};
            out.append(alloc, ':') catch {};
        } else {
            out.appendSlice(alloc, seg) catch {};
        }
        seg_idx += 1;
    }
    if (out.items.len == 0 || out.items[0] != '/') {
        out.insert(alloc, 0, '/') catch {};
    }
    return out.toOwnedSlice(alloc) catch {
        out.deinit(alloc);
        return dupSlice(alloc, "/");
    };
}

fn punycodeAdapt(delta_in: u32, num_points: u32, first_time: bool): u32 {
    const base: u32 = 36;
    const t_min: u32 = 1;
    const t_max: u32 = 26;
    const skew: u32 = 38;
    const damp: u32 = 700;
    let d: u32 = if (first_time) delta_in / damp else delta_in >> 1;
    d += d / num_points;
    let k: u32 = 0;
    while (d > ((base - t_min) * t_max) >> 1) {
        d /= (base - t_min);
        k += base;
    }
    return k + (((base - t_min + 1) * d) / (d + skew));
}

fn punycodeEncodeDigit(d: u32): u8 {
    if (d < 26) return ('a' as u32 + d) as u8;
    return ('0' as u32 + (d - 26)) as u8;
}

fn punycodeEncodeLabel(alloc: std.mem.Allocator, input: []const u8): []u8 {
    const base: u32 = 36;
    const t_min: u32 = 1;
    const t_max: u32 = 26;
    const initial_bias: u32 = 72;
    const initial_n: u32 = 128;

    let cps = std.ArrayListUnmanaged(u32).empty;
    defer cps.deinit(alloc);

    let i: usize = 0;
    while (i < input.len) {
        const sl = std.unicode.utf8ByteSequenceLength(input[i]) catch 1;
        if (i + sl <= input.len) {
            const cp = std.unicode.utf8Decode(input[i .. i + sl]) catch 0xFFFD;
            cps.append(alloc, cp as u32) catch {};
            i += sl;
        } else {
            cps.append(alloc, input[i] as u32) catch {};
            i += 1;
        }
    }

    let out = std.ArrayListUnmanaged(u8).empty;
    out.appendSlice(alloc, "xn--") catch {};

    let basic_count: u32 = 0;
    for (cp of cps.items) {
        if (cp < 0x80) {
            out.append(alloc, cp as u8) catch {};
            basic_count += 1;
        }
    }
    if (basic_count == cps.items.len as u32) {
        out.deinit(alloc);
        return dupSlice(alloc, input);
    }
    if (basic_count > 0) {
        out.append(alloc, '-') catch {};
    }

    let n: u32 = initial_n;
    let delta: u32 = 0;
    let bias: u32 = initial_bias;
    let handled: u32 = basic_count;

    while (handled < cps.items.len as u32) {
        let m: u32 = 0x7FFFFFFF;
        for (cp of cps.items) {
            if (cp >= n && cp < m) m = cp;
        }
        delta += (m - n) * (handled + 1);
        n = m;
        for (c of cps.items) {
            if (c < n) delta += 1;
            if (c == n) {
                let q = delta;
                let k: u32 = base;
                while (true) : (k += base) {
                    const t: u32 = if (k <= bias) t_min else if (k >= bias + t_max) t_max else k - bias;
                    if (q < t) break;
                    out.append(alloc, punycodeEncodeDigit(t + ((q - t) % (base - t)))) catch {};
                    q = (q - t) / (base - t);
                }
                out.append(alloc, punycodeEncodeDigit(q)) catch {};
                bias = punycodeAdapt(delta, handled + 1, handled == basic_count);
                delta = 0;
                handled += 1;
            }
        }
        delta += 1;
        n += 1;
    }

    return out.toOwnedSlice(alloc) catch {
        out.deinit(alloc);
        return dupSlice(alloc, input);
    };
}

fn toAsciiLowercase(alloc: std.mem.Allocator, s: []const u8): []u8 {
    let out = alloc.alloc(u8, s.len) catch return dupSlice(alloc, s);
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = std.ascii.toLower(s[i]);
    }
    return out;
}

fn percentDecodeBytes(alloc: std.mem.Allocator, input: []const u8): []u8 {
    let out = std.ArrayListUnmanaged(u8).empty;
    let i: usize = 0;
    while (i < input.len) {
        if (input[i] == '%' && i + 2 < input.len) {
            const hi = parseHexDigit(input[i + 1]);
            const lo = parseHexDigit(input[i + 2]);
            if (hi >= 0 && lo >= 0) {
                const byte = @as(u8, @intCast((hi << 4) | lo));
                out.append(alloc, byte) catch {};
                i += 3;
                continue;
            }
        }
        out.append(alloc, input[i]) catch {};
        i += 1;
    }
    return listToOwned(alloc, &out);
}

fn isMathAlphaCn(cp: u32): bool {
    return cp == 0x1D455 || cp == 0x1D49D || cp == 0x1D4A0 || cp == 0x1D4A1 ||
        cp == 0x1D4A3 || cp == 0x1D4A4 || cp == 0x1D4A7 || cp == 0x1D4A8 ||
        cp == 0x1D4AD || cp == 0x1D4BA || cp == 0x1D4BC || cp == 0x1D4C4 ||
        cp == 0x1D506 || cp == 0x1D50B || cp == 0x1D50C || cp == 0x1D515 ||
        cp == 0x1D51D || cp == 0x1D53A || cp == 0x1D53F || cp == 0x1D545 ||
        (cp >= 0x1D547 && cp <= 0x1D549) || cp == 0x1D551;
}

fn uts46MapCodePoint(cp: u32): u32 {
    if (cp >= 0x00C0 && cp <= 0x00D6) return cp + 0x20;
    if (cp >= 0x00D8 && cp <= 0x00DE) return cp + 0x20;
    if (cp == 0x1E9E) return 0x00DF;
    if (cp >= 0x0100 && cp <= 0x012E && (cp & 1) == 0) return cp + 1;
    if (cp >= 0x0132 && cp <= 0x0136 && (cp & 1) == 0) return cp + 1;
    if (cp >= 0x0139 && cp <= 0x0147 && (cp & 1) == 1) return cp + 1;
    if (cp >= 0x014A && cp <= 0x0176 && (cp & 1) == 0) return cp + 1;
    if (cp == 0x0178) return 0x00FF;
    if (cp >= 0x0179 && cp <= 0x017D && (cp & 1) == 1) return cp + 1;
    if (cp == 0x017F) return 's';
    if (cp == 0x02E3) return 'x';
    if (cp == 0x0386) return 0x03AC;
    if (cp >= 0x0388 && cp <= 0x038A) return cp + 0x25;
    if (cp == 0x038C) return 0x03CC;
    if (cp >= 0x038E && cp <= 0x038F) return cp + 0x3F;
    if (cp >= 0x0391 && cp <= 0x03A1) return cp + 0x20;
    if (cp >= 0x03A3 && cp <= 0x03AB) return cp + 0x20;
    if (cp >= 0x0400 && cp <= 0x040F) return cp + 0x50;
    if (cp >= 0x0410 && cp <= 0x042F) return cp + 0x20;
    if (cp == 0x04C0) return 0x04CF;
    if (cp >= 0x10A0 && cp <= 0x10C5) return cp + 0x1C60;
    if (cp == 0x10C7) return 0x2D27;
    if (cp == 0x10CD) return 0x2D2D;
    if (cp >= 0x1E00 && cp <= 0x1E95 && (cp & 1) == 0) return cp + 1;
    if (cp >= 0x1EA0 && cp <= 0x1EFF && (cp & 1) == 0) return cp + 1;
    if (cp >= 0x2080 && cp <= 0x2089) return '0' + (cp - 0x2080);
    if (cp == 0x2115) return 'n';
    if (cp == 0x212C) return 'b';
    if (cp == 0x2132) return 0x214E;
    if (cp == 0x2183) return 0x2184;
    if (cp == 0x2F86) return 0x820C;
    if (cp == 0xF951) return 0x964B;
    if (cp == 0xF9F8) return 0x7B20;
    if (cp == 0xFE63) return '-';
    if (cp == 0xFFA0) return 0x1160;
    if (cp >= 0x1D400 && cp <= 0x1D6A3 && !isMathAlphaCn(cp)) return 'a' + ((cp - 0x1D400) % 26);
    if (cp >= 0x1D7CE && cp <= 0x1D7FF) return '0' + ((cp - 0x1D7CE) % 10);
    if (cp >= 0x1E900 && cp <= 0x1E921) return cp + 0x22;
    if (cp == 0x2F868) return 0x36FC;
    if (cp == 0x2F874) return 0x5F53;
    if (cp == 0x2F91F) return 0x243AB;
    if (cp == 0x2F95F) return 0x7AEE;
    if (cp == 0x2F9BF) return 0x45D7;
    return 0;
}

fn uts46MapDomain(alloc: std.mem.Allocator, input: []const u8): []u8 {
    let out = std.ArrayListUnmanaged(u8).empty;
    let i: usize = 0;
    while (i < input.len) {
        const b = input[i];
        if (b < 0x80) {
            out.append(alloc, std.ascii.toLower(b)) catch {};
            i += 1;
            continue;
        }
        const seq_len = std.unicode.utf8ByteSequenceLength(b) catch {
            out.appendSlice(alloc, "\xEF\xBF\xBD") catch {};
            i += 1;
            continue;
        };
        if (i + seq_len > input.len) {
            out.appendSlice(alloc, "\xEF\xBF\xBD") catch {};
            i += 1;
            continue;
        }
        const cp = std.unicode.utf8Decode(input[i .. i + seq_len]) catch {
            out.appendSlice(alloc, "\xEF\xBF\xBD") catch {};
            i += 1;
            continue;
        };
        if (cp == 0x00AD || cp == 0x034F || cp == 0x115F || cp == 0x1160 ||
            cp == 0x17B4 || cp == 0x17B5 || (cp >= 0x180B && cp <= 0x180E) || cp == 0x200B ||
            (cp >= 0x2060 && cp <= 0x2064) || (cp >= 0x206A && cp <= 0x206F) ||
            (cp >= 0xFE00 && cp <= 0xFE0F) || cp == 0xFEFF || cp == 0xFFA0 ||
            (cp >= 0x1D173 && cp <= 0x1D17A) || (cp >= 0xE0100 && cp <= 0xE01EF)) {
            // UTS46 ignored code points
        } else if (cp == 0x3002 || cp == 0xFF0E || cp == 0xFF61) {
            out.append(alloc, '.') catch {};
        } else if (cp == 0x0130) {
            out.appendSlice(alloc, "i\xCC\x87") catch {};
        } else if (cp == 0x09DC) {
            out.appendSlice(alloc, "\xE0\xA6\xA1\xE0\xA6\xBC") catch {};
        } else if (cp >= 0xFF01 && cp <= 0xFF5E) {
            const ascii_ch = @as(u8, @intCast(cp - 0xFEE0));
            out.append(alloc, std.ascii.toLower(ascii_ch)) catch {};
        } else if (cp >= 0x2474 && cp <= 0x2487) {
            const num = cp - 0x2473;
            out.append(alloc, '(') catch {};
            if (num >= 10) {
                out.append(alloc, @as(u8, @intCast('0' + (num / 10)))) catch {};
            }
            out.append(alloc, @as(u8, @intCast('0' + (num % 10)))) catch {};
            out.append(alloc, ')') catch {};
        } else if (cp == 0x332A) {
            out.appendSlice(alloc, "ハイツ") catch {};
        } else if (cp == 0xFB00) {
            out.appendSlice(alloc, "ff") catch {};
        } else if (cp == 0xFB01) {
            out.appendSlice(alloc, "fi") catch {};
        } else if (cp == 0xFB02) {
            out.appendSlice(alloc, "fl") catch {};
        } else if (cp == 0xFB03) {
            out.appendSlice(alloc, "ffi") catch {};
        } else if (cp == 0xFB04) {
            out.appendSlice(alloc, "ffl") catch {};
        } else if (cp == 0xFB05 || cp == 0xFB06) {
            out.appendSlice(alloc, "st") catch {};
        } else if (cp >= 0x1161 && cp <= 0x1175 && out.items.len >= 3) {
            const b0 = out.items[out.items.len - 3];
            const b1 = out.items[out.items.len - 2];
            const b2 = out.items[out.items.len - 1];
            let pb1: [3]u8 = [b0, b1, b2];
            const prev_cp = std.unicode.utf8Decode(pb1[0..]) catch 0;
            if (prev_cp >= 0x1100 && prev_cp <= 0x1112) {
                * = out.pop();
                * = out.pop();
                * = out.pop();
                const l_idx = @as(u32, prev_cp) - 0x1100;
                const v_idx = @as(u32, cp) - 0x1161;
                const s_cp = 0xAC00 + (l_idx * 21 + v_idx) * 28;
                let ubuf: [4]u8 = [0, 0, 0, 0];
                const ulen = std.unicode.utf8Encode(@as(u21, @intCast(s_cp)), &ubuf) catch 0;
                if (ulen > 0) out.appendSlice(alloc, ubuf[0..ulen]) catch {};
            } else {
                out.appendSlice(alloc, input[i .. i + seq_len]) catch {};
            }
        } else if (cp >= 0x11A8 && cp <= 0x11C2 && out.items.len >= 3) {
            const b0 = out.items[out.items.len - 3];
            const b1 = out.items[out.items.len - 2];
            const b2 = out.items[out.items.len - 1];
            let pb1: [3]u8 = [b0, b1, b2];
            const prev_cp = std.unicode.utf8Decode(pb1[0..]) catch 0;
            if (prev_cp >= 0xAC00 && prev_cp <= 0xD7A3 && ((@as(u32, prev_cp) - 0xAC00) % 28) == 0) {
                * = out.pop();
                * = out.pop();
                * = out.pop();
                const t_idx = (@as(u32, cp) - 0x11A8) + 1;
                const s_cp = @as(u32, prev_cp) + t_idx;
                let ubuf: [4]u8 = [0, 0, 0, 0];
                const ulen = std.unicode.utf8Encode(@as(u21, @intCast(s_cp)), &ubuf) catch 0;
                if (ulen > 0) out.appendSlice(alloc, ubuf[0..ulen]) catch {};
            } else {
                out.appendSlice(alloc, input[i .. i + seq_len]) catch {};
            }
        } else if ((cp == 0x0654 || cp == 0x0655) && out.items.len >= 2) {
            const b0 = out.items[out.items.len - 2];
            const b1 = out.items[out.items.len - 1];
            let pb3: [2]u8 = [b0, b1];
            const prev_cp = std.unicode.utf8Decode(pb3[0..]) catch 0;
            let composed: u32 = 0;
            if (cp == 0x0654) {
                if (prev_cp == 0x0627) composed = 0x0623
                else if (prev_cp == 0x0648) composed = 0x0624
                else if (prev_cp == 0x064A) composed = 0x0626;
            } else if (cp == 0x0655 && prev_cp == 0x0627) {
                composed = 0x0625;
            }
            if (composed != 0) {
                * = out.pop();
                * = out.pop();
                let ubuf: [4]u8 = [0, 0, 0, 0];
                const ulen = std.unicode.utf8Encode(@as(u21, @intCast(composed)), &ubuf) catch 0;
                if (ulen > 0) out.appendSlice(alloc, ubuf[0..ulen]) catch {};
            } else {
                out.appendSlice(alloc, input[i .. i + seq_len]) catch {};
            }
        } else if (cp == 0x0338 && out.items.len > 0) {
            const prev = out.items[out.items.len - 1];
            let composed: u32 = 0;
            if (prev == '=') composed = 0x2260
            else if (prev == '<') composed = 0x226E
            else if (prev == '>') composed = 0x226F;
            if (composed != 0) {
                * = out.pop();
                let ubuf: [4]u8 = [0, 0, 0, 0];
                const ulen = std.unicode.utf8Encode(@as(u21, @intCast(composed)), &ubuf) catch 0;
                if (ulen > 0) out.appendSlice(alloc, ubuf[0..ulen]) catch {};
            } else {
                out.appendSlice(alloc, input[i .. i + seq_len]) catch {};
            }
        } else if (cp == 0x0301 && out.items.len >= 2 && (out.items[out.items.len - 2] == 0xCE || out.items[out.items.len - 2] == 0xCF)) {
            const b0 = out.items[out.items.len - 2];
            const b1 = out.items[out.items.len - 1];
            let composed: u32 = 0;
            if (b0 == 0xCE) {
                if (b1 == 0xB1) composed = 0x03AC
                else if (b1 == 0xB5) composed = 0x03AD
                else if (b1 == 0xB7) composed = 0x03AE
                else if (b1 == 0xB9) composed = 0x03AF
                else if (b1 == 0xBF) composed = 0x03CC;
            } else if (b0 == 0xCF) {
                if (b1 == 0x85) composed = 0x03CD
                else if (b1 == 0x89) composed = 0x03CE;
            }
            if (composed != 0) {
                * = out.pop();
                * = out.pop();
                let ubuf: [4]u8 = [0, 0, 0, 0];
                const ulen = std.unicode.utf8Encode(@as(u21, @intCast(composed)), &ubuf) catch 0;
                if (ulen > 0) out.appendSlice(alloc, ubuf[0..ulen]) catch {};
            } else {
                out.appendSlice(alloc, input[i .. i + seq_len]) catch {};
            }
        } else if (((cp >= 0x0300 && cp <= 0x0327) || cp == 0x0341) && out.items.len > 0) {
            const eff_cp: u32 = if (cp == 0x0341) 0x0301 else cp as u32;
            const prev = out.items[out.items.len - 1];
            let composed: u32 = 0;
            if (prev == 'a') {
                if (eff_cp == 0x0300) composed = 0x00E0
                else if (eff_cp == 0x0301) composed = 0x00E1
                else if (eff_cp == 0x0302) composed = 0x00E2
                else if (eff_cp == 0x0303) composed = 0x00E3
                else if (eff_cp == 0x0308) composed = 0x00E4
                else if (eff_cp == 0x030A) composed = 0x00E5;
            } else if (prev == 'c' && eff_cp == 0x0327) {
                composed = 0x00E7;
            } else if (prev == 'e') {
                if (eff_cp == 0x0300) composed = 0x00E8
                else if (eff_cp == 0x0301) composed = 0x00E9
                else if (eff_cp == 0x0302) composed = 0x00EA
                else if (eff_cp == 0x0308) composed = 0x00EB;
            } else if (prev == 'i') {
                if (eff_cp == 0x0300) composed = 0x00EC
                else if (eff_cp == 0x0301) composed = 0x00ED
                else if (eff_cp == 0x0302) composed = 0x00EE
                else if (eff_cp == 0x0308) composed = 0x00EF;
            } else if (prev == 'k' && eff_cp == 0x0301) {
                composed = 0x1E31;
            } else if (prev == 'n' && eff_cp == 0x0303) {
                composed = 0x00F1;
            } else if (prev == 'o') {
                if (eff_cp == 0x0300) composed = 0x00F2
                else if (eff_cp == 0x0301) composed = 0x00F3
                else if (eff_cp == 0x0302) composed = 0x00F4
                else if (eff_cp == 0x0303) composed = 0x00F5
                else if (eff_cp == 0x0308) composed = 0x00F6;
            } else if (prev == 's') {
                if (eff_cp == 0x0301) composed = 0x015B
                else if (eff_cp == 0x0302) composed = 0x015D
                else if (eff_cp == 0x030C) composed = 0x0161
                else if (eff_cp == 0x0327) composed = 0x015F;
            } else if (prev == 'u') {
                if (eff_cp == 0x0300) composed = 0x00F9
                else if (eff_cp == 0x0301) composed = 0x00FA
                else if (eff_cp == 0x0302) composed = 0x00FB
                else if (eff_cp == 0x0308) composed = 0x00FC;
            } else if (prev == 'y') {
                if (eff_cp == 0x0301) composed = 0x00FD
                else if (eff_cp == 0x0307) composed = 0x1E8F
                else if (eff_cp == 0x0308) composed = 0x00FF;
            }
            if (composed != 0) {
                * = out.pop();
                let ubuf: [4]u8 = [0, 0, 0, 0];
                const ulen = std.unicode.utf8Encode(@as(u21, @intCast(composed)), &ubuf) catch 0;
                if (ulen > 0) out.appendSlice(alloc, ubuf[0..ulen]) catch {};
            } else {
                out.appendSlice(alloc, input[i .. i + seq_len]) catch {};
            }
        } else {
            const mapped_cp = uts46MapCodePoint(cp as u32);
            if (mapped_cp != 0) {
                let ubuf: [4]u8 = [0, 0, 0, 0];
                const ulen = std.unicode.utf8Encode(@as(u21, @intCast(mapped_cp)), &ubuf) catch 0;
                if (ulen > 0) out.appendSlice(alloc, ubuf[0..ulen]) catch {};
            } else {
                out.appendSlice(alloc, input[i .. i + seq_len]) catch {};
            }
        }
        i += seq_len;
    }
    return listToOwned(alloc, &out);
}

fn punycodeDecodeDigit(ch: u8): i32 {
    if (ch >= 'a' && ch <= 'z') return @as(i32, ch - 'a');
    if (ch >= 'A' && ch <= 'Z') return @as(i32, ch - 'A');
    if (ch >= '0' && ch <= '9') return @as(i32, ch - '0') + 26;
    return -1;
}

fn isDisallowedIdnaCp(cp: u32): bool {
    if (cp <= 0x20 || cp == 0x7F || (cp >= 0x80 && cp <= 0xA0)) return true;
    if ((cp >= 0x0600 && cp <= 0x0605) || cp == 0x061C || cp == 0x070F || cp == 0x07FC) return true;
    if (cp == 0x0378 || cp == 0x05BE || cp == 0x06DD || cp == 0x1680) return true;
    if (cp == 0x115F || cp == 0x1160 || cp == 0x17B4 || cp == 0x17B5 || cp == 0x17FF || cp == 0x2DBF || cp == 0x3164 || cp == 0xA87D || cp == 0xFFA0) return true;
    if ((cp >= 0x2000 && cp <= 0x200B) || (cp >= 0x2025 && cp <= 0x2026) || (cp >= 0x2028 && cp <= 0x202F) || cp == 0x205F) return true;
    if ((cp >= 0x2066 && cp <= 0x2069) || cp == 0x2A74 || cp == 0x3000) return true;
    if ((cp >= 0x2488 && cp <= 0x249B) || (cp >= 0x2FF0 && cp <= 0x2FFB) || (cp >= 0x1F100 && cp <= 0x1F10A)) return true;
    if (cp >= 0xD800 && cp <= 0xDFFF) return true;
    if (cp >= 0xE000 && cp <= 0xF8FF) return true;
    if (cp >= 0xFE10 && cp <= 0xFE19) return true;
    if (cp > 0x10FFFF) return true;
    if (cp >= 0xFDD0 && cp <= 0xFDEF) return true;
    if ((cp >= 0xFFF9 && cp <= 0xFFFD) || (cp & 0xFFFF) >= 0xFFFE) return true;
    if (cp >= 0x32C00 && cp <= 0x10FFFF) return true;
    if (isMathAlphaCn(cp)) return true;
    if (cp == 0x10BC0 || cp == 0x10D67 || cp == 0x10E06 || cp == 0x10E09 || cp == 0x10E11 ||
        cp == 0x110BD || cp == 0x110CD || cp == 0x114DD || (cp >= 0x13430 && cp <= 0x1343F) ||
        cp == 0x13461 || cp == 0x1358F || cp == 0x1613F || cp == 0x19BB0 || cp == 0x1A76C ||
        cp == 0x1ABAD || cp == 0x1B5FB || cp == 0x1B99D || (cp >= 0x1BCA0 && cp <= 0x1BCA3) ||
        cp == 0x1C65A || cp == 0x1CD7D || (cp >= 0x1D173 && cp <= 0x1D17A) ||
        cp == 0x1E387 || cp == 0x1E9CF || cp == 0x1EB29 || cp == 0x1EB33 || cp == 0x1EB64 ||
        cp == 0x1ED46 || cp == 0x1EDCF || cp == 0x32A67) return true;
    if (cp == 0xE0001 || (cp >= 0xE0020 && cp <= 0xE007F)) return true;
    if (cp < 0x80) {
        const ch = @as(u8, @intCast(cp));
        if (ch == '#' || ch == '%' || ch == '/' || ch == ':' || ch == '<' || ch == '>' ||
            ch == '?' || ch == '@' || ch == '[' || ch == '\\' || ch == ']' || ch == '^' ||
            ch == '|' || ch == '.') {
            return true;
        }
    }
    return false;
}

fn punycodeValidateAsciiLabel(alloc: std.mem.Allocator, label: []const u8): bool {
    if (label.len == 4) return true;
    if (label.len < 4) return false;
    const payload = label[4..];
    let basic_end: usize = 0;
    let has_delim = false;
    let idx: usize = 0;
    while (idx < payload.len) : (idx += 1) {
        if (payload[idx] == '-') {
            basic_end = idx;
            has_delim = true;
        }
    }

    let out = std.ArrayListUnmanaged(u32).empty;
    defer out.deinit(alloc);

    if (has_delim) {
        let j: usize = 0;
        while (j < basic_end) : (j += 1) {
            const ch = payload[j];
            if (ch >= 0x80) return false;
            out.append(alloc, ch as u32) catch return false;
        }
    }

    let pos: usize = if (has_delim) basic_end + 1 else 0;
    if (pos >= payload.len) return false;

    const base: u32 = 36;
    const t_min: u32 = 1;
    const t_max: u32 = 26;
    let n: u32 = 128;
    let i_pos: u32 = 0;
    let bias: u32 = 72;
    let has_non_ascii = false;

    while (pos < payload.len) {
        const old_i = i_pos;
        let w: u32 = 1;
        let k: u32 = base;
        while (true) : (k += base) {
            if (pos >= payload.len) return false;
            const digit_i = punycodeDecodeDigit(payload[pos]);
            pos += 1;
            if (digit_i < 0) return false;
            const digit = @as(u32, @intCast(digit_i));
            if (digit > (0x7FFFFFFF - i_pos) / w) return false;
            i_pos += digit * w;
            const t: u32 = if (k <= bias) t_min else if (k >= bias + t_max) t_max else k - bias;
            if (digit < t) break;
            if (w > 0x7FFFFFFF / (base - t)) return false;
            w *= (base - t);
        }
        const out_len_plus_1 = @as(u32, @intCast(out.items.len)) + 1;
        bias = punycodeAdapt(i_pos - old_i, out_len_plus_1, old_i == 0);
        if (i_pos / out_len_plus_1 > 0x10FFFF - n) return false;
        n += i_pos / out_len_plus_1;
        i_pos = i_pos % out_len_plus_1;
        if (isDisallowedIdnaCp(n)) return false;
        if (n >= 0x80) has_non_ascii = true;
        out.insert(alloc, @as(usize, @intCast(i_pos)), n) catch return false;
        i_pos += 1;
    }

    if (!has_non_ascii) return false;
    if (out.items.len > 0 && isCombiningMarkCp(out.items[0])) return false;
    for (cp of out.items) {
        if (isDisallowedIdnaCp(cp)) return false;
    }
    if (!checkIdnaContextJ(out.items) || !checkIdnaBidiLabel(out.items)) return false;
    return true;
}

fn isIdnaVirama(cp: u32): bool {
    return cp == 0x094D || cp == 0x09CD || cp == 0x0A4D || cp == 0x0ACD ||
        cp == 0x0B4D || cp == 0x0BCD || cp == 0x0C4D || cp == 0x0CCD ||
        cp == 0x0D3B || cp == 0x0D3C || cp == 0x0D4D || cp == 0x0DCA ||
        cp == 0x0E3A || cp == 0x0EBA || cp == 0x0F84 || cp == 0x1039 ||
        cp == 0x103A || cp == 0x1714 || cp == 0x1734 || cp == 0x17D2 ||
        cp == 0x1A60 || cp == 0x1B44 || cp == 0x1BAA || cp == 0x1BAB ||
        cp == 0x1BF2 || cp == 0x1BF3 || cp == 0x2D7F || cp == 0xA806 ||
        cp == 0xA82C || cp == 0xA8C4 || cp == 0xA953 || cp == 0xA9C0 ||
        cp == 0xAAF6 || cp == 0xABED || cp == 0x10A3F || cp == 0x11046 ||
        cp == 0x1107F || cp == 0x110B9 || cp == 0x11133 || cp == 0x11134 ||
        cp == 0x111C0 || cp == 0x11235 || cp == 0x112EA || cp == 0x1134D ||
        cp == 0x11442 || cp == 0x114C2 || cp == 0x115BF || cp == 0x1163F ||
        cp == 0x116B6 || cp == 0x1172B || cp == 0x11839 || cp == 0x1193D ||
        cp == 0x1193E || cp == 0x119E0 || cp == 0x11A34 || cp == 0x11A47 ||
        cp == 0x11A99 || cp == 0x11C3F || cp == 0x11D44 || cp == 0x11D45 ||
        cp == 0x11D97;
}

// Joining_Type: 0=Non_Joining, 1=Transparent, 2=Right_Joining, 3=Left_Joining, 4=Dual_Joining
fn idnaJoiningType(cp: u32): u8 {
    if ((cp >= 0x0610 && cp <= 0x061A) || (cp >= 0x064B && cp <= 0x065F) ||
        cp == 0x0670 || (cp >= 0x06D6 && cp <= 0x06DC) || (cp >= 0x06DF && cp <= 0x06E4) ||
        (cp >= 0x06E7 && cp <= 0x06E8) || (cp >= 0x06EA && cp <= 0x06ED)) return 1;
    if ((cp >= 0x0622 && cp <= 0x0625) || cp == 0x0627 || cp == 0x0629 ||
        (cp >= 0x062F && cp <= 0x0632) || cp == 0x0648 ||
        (cp >= 0x0671 && cp <= 0x0673) || (cp >= 0x0675 && cp <= 0x0677) ||
        (cp >= 0x0688 && cp <= 0x0699) || cp == 0x06C0 ||
        (cp >= 0x06C3 && cp <= 0x06CB) || cp == 0x06CD || cp == 0x06CF ||
        (cp >= 0x06D2 && cp <= 0x06D3) || cp == 0x06D5 ||
        (cp >= 0x06EE && cp <= 0x06EF)) return 2;
    if (cp == 0x0621) return 0;
    if ((cp >= 0x0620 && cp <= 0x064A) || (cp >= 0x066E && cp <= 0x066F) ||
        (cp >= 0x0678 && cp <= 0x0687) || (cp >= 0x069A && cp <= 0x06BF) ||
        (cp >= 0x06C1 && cp <= 0x06C2) || cp == 0x06CC || cp == 0x06CE ||
        (cp >= 0x06D0 && cp <= 0x06D1) || (cp >= 0x06FA && cp <= 0x06FC) ||
        cp == 0x06FF) return 4;
    return 0;
}

fn checkIdnaContextJ(cps: []const u32): bool {
    let idx: usize = 0;
    while (idx < cps.len) : (idx += 1) {
        const cp = cps[idx];
        if (cp == 0x200D) {
            if (idx == 0 || !isIdnaVirama(cps[idx - 1])) return false;
        } else if (cp == 0x200C) {
            if (idx > 0 && isIdnaVirama(cps[idx - 1])) continue;
            let has_left = false;
            let li: usize = idx;
            while (li > 0) {
                li -= 1;
                const jt = idnaJoiningType(cps[li]);
                if (jt == 1) continue;
                if (jt == 3 || jt == 4) has_left = true;
                break;
            }
            if (!has_left) return false;
            let has_right = false;
            let ri: usize = idx + 1;
            while (ri < cps.len) : (ri += 1) {
                const jt = idnaJoiningType(cps[ri]);
                if (jt == 1) continue;
                if (jt == 2 || jt == 4) has_right = true;
                break;
            }
            if (!has_right) return false;
        }
    }
    return true;
}

fn isCombiningMarkCp(cp: u32): bool {
    return (cp >= 0x0300 && cp <= 0x036F) || (cp >= 0x0483 && cp <= 0x0489) ||
        (cp >= 0x0591 && cp <= 0x05BD) || cp == 0x05BF || cp == 0x05C1 || cp == 0x05C2 ||
        cp == 0x05C4 || cp == 0x05C5 || cp == 0x05C7 ||
        (cp >= 0x0610 && cp <= 0x061A) || (cp >= 0x064B && cp <= 0x065F) || cp == 0x0670 ||
        (cp >= 0x06D6 && cp <= 0x06DC) || (cp >= 0x06DF && cp <= 0x06E4) ||
        cp == 0x06E7 || cp == 0x06E8 || (cp >= 0x06EA && cp <= 0x06ED) ||
        cp == 0x0711 || (cp >= 0x0730 && cp <= 0x074A) || (cp >= 0x07A6 && cp <= 0x07B0) ||
        (cp >= 0x07EB && cp <= 0x07F3) || (cp >= 0x0900 && cp <= 0x0903) ||
        (cp >= 0x093A && cp <= 0x093C) || (cp >= 0x093E && cp <= 0x094F) ||
        (cp >= 0x0951 && cp <= 0x0957) || cp == 0x0962 || cp == 0x0963 ||
        (cp >= 0x0981 && cp <= 0x0983) || cp == 0x09BC || (cp >= 0x09BE && cp <= 0x09C4) ||
        cp == 0x09C7 || cp == 0x09C8 || (cp >= 0x09CB && cp <= 0x09CD) ||
        (cp >= 0x0A01 && cp <= 0x0A03) || (cp >= 0x0A3E && cp <= 0x0A42) ||
        cp == 0x0A47 || cp == 0x0A48 || (cp >= 0x0A4B && cp <= 0x0A4D) ||
        (cp >= 0x0A81 && cp <= 0x0A83) || (cp >= 0x0ABE && cp <= 0x0AC5) ||
        (cp >= 0x0AC7 && cp <= 0x0AC9) || (cp >= 0x0ACB && cp <= 0x0ACD) ||
        (cp >= 0x0B01 && cp <= 0x0B03) || (cp >= 0x0B3E && cp <= 0x0B44) ||
        (cp >= 0x0B4B && cp <= 0x0B4D) || (cp >= 0x0BBE && cp <= 0x0BC2) ||
        (cp >= 0x0BCA && cp <= 0x0BCD) || (cp >= 0x0C00 && cp <= 0x0C04) ||
        (cp >= 0x0C3E && cp <= 0x0C44) || (cp >= 0x0C4A && cp <= 0x0C4D) ||
        (cp >= 0x0C81 && cp <= 0x0C83) || (cp >= 0x0CBE && cp <= 0x0CC4) ||
        (cp >= 0x0CCA && cp <= 0x0CCD) || (cp >= 0x0D00 && cp <= 0x0D03) ||
        (cp >= 0x0D3E && cp <= 0x0D44) || (cp >= 0x0D4A && cp <= 0x0D4D) ||
        (cp >= 0x0DCF && cp <= 0x0DD4) || (cp >= 0x0DD8 && cp <= 0x0DDF) ||
        cp == 0x0E31 || (cp >= 0x0E34 && cp <= 0x0E3A) || (cp >= 0x0E47 && cp <= 0x0E4E) ||
        cp == 0x0EB1 || (cp >= 0x0EB4 && cp <= 0x0EBC) || (cp >= 0x0EC8 && cp <= 0x0ECD) ||
        (cp >= 0x0F71 && cp <= 0x0F84) || (cp >= 0x0F86 && cp <= 0x0F87) ||
        (cp >= 0x0F8D && cp <= 0x0F97) || (cp >= 0x0F99 && cp <= 0x0FBC) ||
        (cp >= 0x102B && cp <= 0x103E) || (cp >= 0x17B4 && cp <= 0x17D3) ||
        (cp >= 0x1AB0 && cp <= 0x1ACE) || (cp >= 0x1DC0 && cp <= 0x1DFF) ||
        (cp >= 0x20D0 && cp <= 0x20F0) || (cp >= 0x2DE0 && cp <= 0x2DFF) ||
        cp == 0x302A || cp == 0x3099 || cp == 0x309A ||
        (cp >= 0xFE20 && cp <= 0xFE2F) ||
        (cp >= 0x08D3 && cp <= 0x08FF) || cp == 0x0C00 || cp == 0x0DD6 ||
        cp == 0x0E34 || cp == 0x0ECA || cp == 0x0ECB || (cp >= 0x0F71 && cp <= 0x0FBC) ||
        cp == 0x1082 || cp == 0x135F || cp == 0x1714 || cp == 0x1734 ||
        cp == 0x1886 || cp == 0x1A5A || cp == 0x1A76 || cp == 0x1A7F ||
        cp == 0x1B44 || (cp >= 0x1BAA && cp <= 0x1BAC) || (cp >= 0x1BF1 && cp <= 0x1BF3) ||
        cp == 0x1C32 || cp == 0x1CDC || cp == 0xA67D || cp == 0xA806 ||
        cp == 0xA8EA || cp == 0xA92C || cp == 0xA953 || cp == 0xA9B7 ||
        cp == 0xA9B9 || cp == 0xA9C0 || cp == 0xAA2C || cp == 0xAAF6 ||
        cp == 0xABE8 || cp == 0xABED || cp == 0x1037A || cp == 0x10A0E ||
        cp == 0x10A3A || cp == 0x10A3F || cp == 0x10AE5 ||
        cp == 0x11045 || cp == 0x11046 || cp == 0x11128 || cp == 0x11133 ||
        cp == 0x11134 || cp == 0x11180 || cp == 0x111C0 || cp == 0x11235 ||
        cp == 0x112E7 || cp == 0x1133C || cp == 0x11368 || cp == 0x11442 ||
        cp == 0x11444 || cp == 0x114C2 || cp == 0x115BF || cp == 0x1163F ||
        cp == 0x11722 || cp == 0x11724 || cp == 0x11C33 || cp == 0x11C3A ||
        cp == 0x11C3F || cp == 0x11C98 || cp == 0x16B34 ||
        (cp >= 0x1DA00 && cp <= 0x1DA8B) || (cp >= 0x1DA9B && cp <= 0x1DAAF) ||
        cp == 0x1E008 || cp == 0x1E018 || cp == 0x1E028;
}

fn isRtlBidiCp(cp: u32): bool {
    if (cp >= 0x0590 && cp <= 0x08FF) {
        if ((cp >= 0x0591 && cp <= 0x05BD) || cp == 0x05BF || cp == 0x05C1 || cp == 0x05C2 ||
            cp == 0x05C4 || cp == 0x05C5 || cp == 0x05C7 ||
            (cp >= 0x0600 && cp <= 0x0605) || cp == 0x060C || (cp >= 0x0610 && cp <= 0x061A) ||
            (cp >= 0x064B && cp <= 0x065F) || (cp >= 0x0660 && cp <= 0x0669) ||
            cp == 0x066B || cp == 0x066C || cp == 0x0670 ||
            (cp >= 0x06D6 && cp <= 0x06E4) || cp == 0x06E7 || cp == 0x06E8 ||
            (cp >= 0x06EA && cp <= 0x06ED) || (cp >= 0x06F0 && cp <= 0x06F9) ||
            cp == 0x0711 || (cp >= 0x0730 && cp <= 0x074A) || (cp >= 0x07A6 && cp <= 0x07B0) ||
            (cp >= 0x07EB && cp <= 0x07F3) || cp == 0x07FD ||
            (cp >= 0x0816 && cp <= 0x0819) || (cp >= 0x081B && cp <= 0x0823) ||
            (cp >= 0x0825 && cp <= 0x082D) || (cp >= 0x0859 && cp <= 0x085B) ||
            (cp >= 0x0897 && cp <= 0x089F) || (cp >= 0x08CA && cp <= 0x08E1) ||
            (cp >= 0x08E3 && cp <= 0x08FF)) {
            return false;
        }
        return true;
    }
    return (cp >= 0xFB1D && cp <= 0xFDFF) ||
        (cp >= 0xFE70 && cp <= 0xFEFF) || (cp >= 0x10800 && cp <= 0x10FFF) ||
        (cp >= 0x1E800 && cp <= 0x1EFFF);
}

fn isAsciiLetterCp(cp: u32): bool {
    return (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z');
}

fn checkIdnaBidiLabel(cps: []const u32): bool {
    let has_rtl = false;
    let has_ltr = false;
    for (cp of cps) {
        if (isRtlBidiCp(cp)) has_rtl = true
        else if (isAsciiLetterCp(cp)) has_ltr = true;
    }
    if (has_rtl && has_ltr) return false;
    return true;
}

fn domainToAscii(alloc: std.mem.Allocator, domain: []const u8): ([]u8)? {
    const mapped = uts46MapDomain(alloc, domain);
    defer alloc.free(mapped);
    const domain_has_non_ascii = hasNonAscii(domain) || hasNonAscii(mapped);

    let out = std.ArrayListUnmanaged(u8).empty;
    let start: usize = 0;
    let i: usize = 0;
    let first = true;
    while (i <= mapped.len) : (i += 1) {
        if (i == mapped.len || mapped[i] == '.') {
            if (!first) out.append(alloc, '.') catch {};
            first = false;
            const label = mapped[start..i];
            if (label.len > 0 && hasNonAscii(label)) {
                if (label.len >= 4 && std.mem.eql(u8, label[0..4], "xn--")) {
                    out.deinit(alloc);
                    return null;
                }
                let cps = std.ArrayListUnmanaged(u32).empty;
                defer cps.deinit(alloc);
                let li: usize = 0;
                while (li < label.len) {
                    const sl = std.unicode.utf8ByteSequenceLength(label[li]) catch {
                        out.deinit(alloc);
                        return null;
                    };
                    if (li + sl <= label.len) {
                        const cp = std.unicode.utf8Decode(label[li .. li + sl]) catch 0xFFFD;
                        if (isDisallowedIdnaCp(cp as u32)) {
                            out.deinit(alloc);
                            return null;
                        }
                        cps.append(alloc, cp as u32) catch {
                            out.deinit(alloc);
                            return null;
                        };
                        li += sl;
                    } else {
                        out.deinit(alloc);
                        return null;
                    }
                }
                if ((cps.items.len > 0 && isCombiningMarkCp(cps.items[0])) ||
                    !checkIdnaContextJ(cps.items) || !checkIdnaBidiLabel(cps.items)) {
                    out.deinit(alloc);
                    return null;
                }
                const enc = punycodeEncodeLabel(alloc, label);
                out.appendSlice(alloc, enc) catch {};
                alloc.free(enc);
            } else {
                if (domain_has_non_ascii && label.len >= 4 && std.mem.eql(u8, label[0..4], "xn--")) {
                    if (!punycodeValidateAsciiLabel(alloc, label)) {
                        out.deinit(alloc);
                        return null;
                    }
                }
                out.appendSlice(alloc, label) catch {};
            }
            start = i + 1;
        }
    }
    return out.toOwnedSlice(alloc) catch {
        out.deinit(alloc);
        return null;
    };
}

fn parseIPv4Number(input: []const u8): u64? {
    let radix: u64 = 10;
    let s = input;
    if (s.len >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        radix = 16;
        s = s[2..];
    } else if (s.len >= 2 && s[0] == '0') {
        radix = 8;
        s = s[1..];
    }
    if (s.len == 0) return 0;
    let val: u64 = 0;
    for (ch of s) {
        let d: u64 = 0;
        if (radix == 10) {
            if (ch < '0' || ch > '9') return null;
            d = (ch - '0') as u64;
        } else if (radix == 8) {
            if (ch < '0' || ch > '7') return null;
            d = (ch - '0') as u64;
        } else {
            const hd = parseHexDigit(ch);
            if (hd < 0) return null;
            d = hd as u64;
        }
        if (val > (0xFFFFFFFFFFFF / radix)) return null;
        val = val * radix + d;
    }
    return val;
}

fn endsInANumber(input: []const u8): bool {
    let s = input;
    if (s.len > 0 && s[s.len - 1] == '.') {
        if (s.len == 1) return false;
        s = s[0 .. s.len - 1];
    }
    let last = s;
    if (dot_idx := std.mem.lastIndexOfScalar(u8, s, '.')) {
        last = s[dot_idx + 1 ..];
    }
    if (last.len == 0) return false;
    let all_digits = true;
    for (ch of last) {
        if (ch < '0' || ch > '9') {
            all_digits = false;
            break;
        }
    }
    if (all_digits) return true;
    if (last.len >= 2 && last[0] == '0' && (last[1] == 'x' || last[1] == 'X')) {
        for (ch of last[2..]) {
            if (parseHexDigit(ch) < 0) return false;
        }
        return true;
    }
    return false;
}

fn parseIPv4(alloc: std.mem.Allocator, input: []const u8): ([]u8)? {
    let parts = std.ArrayListUnmanaged([]const u8).empty;
    defer parts.deinit(alloc);

    let start: usize = 0;
    let i: usize = 0;
    while (i <= input.len) : (i += 1) {
        if (i == input.len || input[i] == '.') {
            parts.append(alloc, input[start..i]) catch {};
            start = i + 1;
        }
    }
    if (parts.items.len > 1 && parts.items[parts.items.len - 1].len == 0) {
        * = parts.pop();
    }
    if (parts.items.len == 0 || parts.items.len > 4) return null;

    let nums: [4]u64 = [0; 4];
    let count: usize = 0;
    for (part of parts.items) {
        if (part.len == 0) return null;
        const n = parseIPv4Number(part) ?? return null;
        nums[count] = n;
        count += 1;
    }

    let j: usize = 0;
    while (j < count - 1) : (j += 1) {
        if (nums[j] > 255) return null;
    }
    let limit: u64 = 1;
    let k: usize = 0;
    while (k < 5 - count) : (k += 1) {
        limit *= 256;
    }
    if (nums[count - 1] >= limit) return null;

    let ipv4: u64 = nums[count - 1];
    j = 0;
    while (j < count - 1) : (j += 1) {
        let mul: u64 = 1;
        let m: usize = 0;
        while (m < 3 - j) : (m += 1) {
            mul *= 256;
        }
        ipv4 += nums[j] * mul;
    }

    const b0 = (ipv4 >> 24) & 0xFF;
    const b1 = (ipv4 >> 16) & 0xFF;
    const b2 = (ipv4 >> 8) & 0xFF;
    const b3 = ipv4 & 0xFF;
    let buf: [32]u8 = [0; 32];
    const formatted = std.fmt.bufPrint(&buf, "{d}.{d}.{d}.{d}", .{ b0, b1, b2, b3 }) catch return null;
    return dupSlice(alloc, formatted);
}

fn parseEmbeddedIPv4(v4_str: []const u8): ([2]u16)? {
    let segs: [4][]const u8 = [""; 4];
    let count: usize = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i <= v4_str.len) : (i += 1) {
        if (i == v4_str.len || v4_str[i] == '.') {
            if (count >= 4) return null;
            segs[count] = v4_str[start..i];
            count += 1;
            start = i + 1;
        }
    }
    if (count != 4) return null;
    let bytes: [4]u16 = [0; 4];
    let idx: usize = 0;
    while (idx < 4) : (idx += 1) {
        const s = segs[idx];
        if (s.len == 0) return null;
        if (s.len > 1 && s[0] == '0') return null;
        let val: u32 = 0;
        for (ch of s) {
            if (ch < '0' || ch > '9') return null;
            val = val * 10 + ((ch - '0') as u32);
            if (val > 255) return null;
        }
        bytes[idx] = val as u16;
    }
    let res: [2]u16 = [ (bytes[0] << 8) | bytes[1], (bytes[2] << 8) | bytes[3] ];
    return res;
}

fn parseHexGroupList(str: []const u8, out: *[8]u16, count: *usize): bool {
    count.* = 0;
    if (str.len == 0) return true;
    let start: usize = 0;
    let i: usize = 0;
    while (i <= str.len) : (i += 1) {
        if (i == str.len || str[i] == ':') {
            const seg = str[start..i];
            if (seg.len == 0 || seg.len > 4) return false;
            if (count.* >= 8) return false;
            let val: u16 = 0;
            for (ch of seg) {
                const hd = parseHexDigit(ch);
                if (hd < 0) return false;
                val = (val << 4) | (hd as u16);
            }
            out.*[count.*] = val;
            count.* += 1;
            start = i + 1;
        }
    }
    return true;
}

fn parseAndNormalizeIPv6(alloc: std.mem.Allocator, ipv6_inner: []const u8): ([]u8)? {
    if (ipv6_inner.len == 0) return null;
    let has_colon = false;
    let has_dot = false;
    for (ch of ipv6_inner) {
        if (ch == ':') has_colon = true
        else if (ch == '.') has_dot = true
        else if (parseHexDigit(ch) < 0) return null;
    }
    if (!has_colon) return null;
    if (ipv6_inner[0] == ':' && !std.mem.startsWith(u8, ipv6_inner, "::")) return null;
    if (ipv6_inner[ipv6_inner.len - 1] == ':' && !std.mem.endsWith(u8, ipv6_inner, "::")) return null;

    let has_compress = false;
    let left_str = ipv6_inner;
    let right_str: []const u8 = "";
    if (dc_idx := std.mem.indexOf(u8, ipv6_inner, "::")) {
        has_compress = true;
        left_str = ipv6_inner[0..dc_idx];
        right_str = ipv6_inner[dc_idx + 2 ..];
        if (std.mem.indexOf(u8, right_str, "::") != null) return null;
    }

    let has_ipv4 = false;
    let ipv4_groups: [2]u16 = [0; 2];
    if (has_dot) {
        if (has_compress) {
            if (std.mem.indexOfScalar(u8, left_str, '.') != null || right_str.len == 0) return null;
            if (last_colon := std.mem.lastIndexOfScalar(u8, right_str, ':')) {
                const v4_str = right_str[last_colon + 1 ..];
                right_str = right_str[0..last_colon];
                if (std.mem.indexOfScalar(u8, right_str, '.') != null) return null;
                ipv4_groups = parseEmbeddedIPv4(v4_str) ?? return null;
            } else {
                const v4_str = right_str;
                right_str = "";
                ipv4_groups = parseEmbeddedIPv4(v4_str) ?? return null;
            }
            has_ipv4 = true;
        } else {
            const last_colon = std.mem.lastIndexOfScalar(u8, left_str, ':') ?? return null;
            const v4_str = left_str[last_colon + 1 ..];
            left_str = left_str[0..last_colon];
            if (std.mem.indexOfScalar(u8, left_str, '.') != null) return null;
            ipv4_groups = parseEmbeddedIPv4(v4_str) ?? return null;
            has_ipv4 = true;
        }
    }

    let left_groups: [8]u16 = [0; 8];
    let left_count: usize = 0;
    if (!parseHexGroupList(left_str, &left_groups, &left_count)) return null;

    let right_groups: [8]u16 = [0; 8];
    let right_count: usize = 0;
    if (!parseHexGroupList(right_str, &right_groups, &right_count)) return null;

    const hex_count = left_count + right_count;
    const total_count = hex_count + (if (has_ipv4) @as(usize, 2) else @as(usize, 0));

    if (has_compress) {
        if (total_count > 7 || (has_ipv4 && hex_count > 5)) return null;
    } else {
        if (total_count != 8) return null;
    }

    const zeros_needed = 8 - total_count;
    let address: [8]u16 = [0; 8];
    let pos: usize = 0;
    let i: usize = 0;
    while (i < left_count) : (i += 1) {
        address[pos] = left_groups[i];
        pos += 1;
    }
    i = 0;
    while (i < zeros_needed) : (i += 1) {
        address[pos] = 0;
        pos += 1;
    }
    i = 0;
    while (i < right_count) : (i += 1) {
        address[pos] = right_groups[i];
        pos += 1;
    }
    if (has_ipv4) {
        address[pos] = ipv4_groups[0];
        address[pos + 1] = ipv4_groups[1];
    }

    let best_start: isize = -1;
    let best_len: usize = 0;
    let cur_start: isize = -1;
    let cur_len: usize = 0;
    i = 0;
    while (i < 8) : (i += 1) {
        if (address[i] == 0) {
            if (cur_start == -1) {
                cur_start = i as isize;
                cur_len = 1;
            } else {
                cur_len += 1;
            }
            if (cur_len > best_len) {
                best_start = cur_start;
                best_len = cur_len;
            }
        } else {
            cur_start = -1;
            cur_len = 0;
        }
    }

    let out = std.ArrayListUnmanaged(u8).empty;
    out.append(alloc, '[') catch {};
    let idx: usize = 0;
    while (idx < 8) {
        if (best_len > 1 && idx == (best_start as usize)) {
            out.appendSlice(alloc, "::") catch {};
            idx += best_len;
        } else {
            if (idx > 0 && !(best_len > 1 && idx == (best_start as usize) + best_len)) {
                out.append(alloc, ':') catch {};
            }
            let hex_buf: [8]u8 = [0; 8];
            const hs = std.fmt.bufPrint(&hex_buf, "{x}", .{address[idx]}) catch "";
            out.appendSlice(alloc, hs) catch {};
            idx += 1;
        }
    }
    out.append(alloc, ']') catch {};
    return out.toOwnedSlice(alloc) catch {
        out.deinit(alloc);
        return null;
    };
}

fn parsePortSlice(alloc: std.mem.Allocator, port_str: []const u8): ([]u8)? {
    if (port_str.len == 0) return dupSlice(alloc, "");
    let val: u32 = 0;
    for (ch of port_str) {
        if (ch < '0' || ch > '9') return null;
        val = val * 10 + ((ch - '0') as u32);
        if (val > 65535) return null;
    }
    let buf: [16]u8 = [0; 16];
    const ps = std.fmt.bufPrint(&buf, "{d}", .{val}) catch return null;
    return dupSlice(alloc, ps);
}

fn parseHostPort(alloc: std.mem.Allocator, auth_host: []const u8): (HostPortResult)? {
    return parseHostPortMode(alloc, auth_host, true);
}

fn parseHostPortMode(alloc: std.mem.Allocator, auth_host: []const u8, is_special: bool): (HostPortResult)? {
    let hostname: []u8 = dupSlice(alloc, "");
    let port: []u8 = dupSlice(alloc, "");
    if (std.mem.startsWith(u8, auth_host, "[")) {
        const close_bracket_opt = std.mem.indexOfScalar(u8, auth_host, ']');
        if (close_bracket_opt == null) {
            freeSlice(alloc, hostname);
            freeSlice(alloc, port);
            return null;
        }
        const close_bracket = close_bracket_opt.?;
        const ipv6_inner = auth_host[1..close_bracket];
        freeSlice(alloc, hostname);
        const v6_opt = parseAndNormalizeIPv6(alloc, ipv6_inner);
        if (v6_opt == null) {
            freeSlice(alloc, port);
            return null;
        }
        hostname = v6_opt.?;
        const after = auth_host[close_bracket + 1 ..];
        if (std.mem.startsWith(u8, after, ":")) {
            freeSlice(alloc, port);
            const p_opt = parsePortSlice(alloc, after[1..]);
            if (p_opt == null) {
                freeSlice(alloc, hostname);
                return null;
            }
            port = p_opt.?;
        } else if (after.len > 0) {
            freeSlice(alloc, hostname);
            freeSlice(alloc, port);
            return null;
        }
    } else {
        let raw_host = auth_host;
        if (colon_idx := std.mem.indexOfScalar(u8, auth_host, ':')) {
            if (colon_idx == 0) {
                freeSlice(alloc, hostname);
                freeSlice(alloc, port);
                return null;
            }
            raw_host = auth_host[0..colon_idx];
            const rest_port = auth_host[colon_idx + 1 ..];
            if (std.mem.indexOfScalar(u8, rest_port, ':') != null) {
                freeSlice(alloc, hostname);
                freeSlice(alloc, port);
                return null;
            }
            freeSlice(alloc, port);
            const p_opt = parsePortSlice(alloc, rest_port);
            if (p_opt == null) {
                freeSlice(alloc, hostname);
                return null;
            }
            port = p_opt.?;
        }
        if (is_special) {
            const dec_host = percentDecodeBytes(alloc, raw_host);
            defer alloc.free(dec_host);
            freeSlice(alloc, hostname);
            const ascii_opt = domainToAscii(alloc, dec_host);
            if (ascii_opt == null) {
                freeSlice(alloc, port);
                return null;
            }
            hostname = ascii_opt.?;
            if (hostname.len == 0 || hasForbiddenDomainChar(hostname)) {
                freeSlice(alloc, hostname);
                freeSlice(alloc, port);
                return null;
            }
            if (hostname.len > 0 && endsInANumber(hostname)) {
                const v4_opt = parseIPv4(alloc, hostname);
                if (v4_opt == null) {
                    freeSlice(alloc, hostname);
                    freeSlice(alloc, port);
                    return null;
                }
                freeSlice(alloc, hostname);
                hostname = v4_opt.?;
            }
        } else {
            if (hasForbiddenHostChar(raw_host)) {
                freeSlice(alloc, hostname);
                freeSlice(alloc, port);
                return null;
            }
            freeSlice(alloc, hostname);
            hostname = encodeComponentBytes(alloc, raw_host, 1);
        }
    }

    let host_out = std.ArrayListUnmanaged(u8).empty;
    host_out.appendSlice(alloc, hostname) catch {};
    if (port.len > 0) {
        host_out.append(alloc, ':') catch {};
        host_out.appendSlice(alloc, port) catch {};
    }
    const host = host_out.toOwnedSlice(alloc) catch {
        host_out.deinit(alloc);
        freeSlice(alloc, hostname);
        freeSlice(alloc, port);
        return null;
    };
    return HostPortResult{ hostname: hostname, port: port, host: host };
}

fn parseAuthority(alloc: std.mem.Allocator, auth_host_in: []const u8, protocol: []const u8, is_special: bool): (AuthorityResult)? {
    const is_file = std.mem.eql(u8, protocol, "file:");
    let username: []u8 = dupSlice(alloc, "");
    let password: []u8 = dupSlice(alloc, "");
    let auth_host = auth_host_in;
    if (!is_file) {
        if (at_idx := std.mem.lastIndexOfScalar(u8, auth_host_in, '@')) {
            const user_pass = auth_host_in[0..at_idx];
            auth_host = auth_host_in[at_idx + 1 ..];
            if (auth_host.len == 0) {
                freeSlice(alloc, username);
                freeSlice(alloc, password);
                return null;
            }
            if (colon_idx := std.mem.indexOfScalar(u8, user_pass, ':')) {
                freeSlice(alloc, username);
                freeSlice(alloc, password);
                username = encodeComponentBytes(alloc, user_pass[0..colon_idx], 5);
                password = encodeComponentBytes(alloc, user_pass[colon_idx + 1 ..], 5);
            } else {
                freeSlice(alloc, username);
                username = encodeComponentBytes(alloc, user_pass, 5);
            }
        }
    }
    if (auth_host.len == 0 && is_file) {
        return AuthorityResult{
            username: username,
            password: password,
            hostname: dupSlice(alloc, ""),
            port: dupSlice(alloc, ""),
            host: dupSlice(alloc, ""),
        };
    }
    if (is_file) {
        // file: URLs never allow ports; reject ':' outside IPv6 brackets
        if (!std.mem.startsWith(u8, auth_host, "[")) {
            if (std.mem.indexOfScalar(u8, auth_host, ':') != null) {
                freeSlice(alloc, username);
                freeSlice(alloc, password);
                return null;
            }
        } else {
            if (close_b := std.mem.indexOfScalar(u8, auth_host, ']')) {
                if (close_b + 1 < auth_host.len) {
                    freeSlice(alloc, username);
                    freeSlice(alloc, password);
                    return null;
                }
            }
        }
    }
    const hp_opt = parseHostPortMode(alloc, auth_host, is_special);
    if (hp_opt == null) {
        freeSlice(alloc, username);
        freeSlice(alloc, password);
        return null;
    }
    const hp = hp_opt.?;
    let hostname = hp.hostname;
    let port = hp.port;
    if (is_file) {
        freeSlice(alloc, port);
        port = dupSlice(alloc, "");
        if (std.ascii.eqlIgnoreCase(hostname, "localhost")) {
            freeSlice(alloc, hostname);
            hostname = dupSlice(alloc, "");
        }
    } else if (is_special && port.len > 0) {
        const stripped = stripDefaultPort(protocol, port);
        if (stripped.len == 0) {
            freeSlice(alloc, port);
            port = dupSlice(alloc, "");
        }
    }
    freeSlice(alloc, hp.host);
    let host_out = std.ArrayListUnmanaged(u8).empty;
    host_out.appendSlice(alloc, hostname) catch {};
    if (port.len > 0) {
        host_out.append(alloc, ':') catch {};
        host_out.appendSlice(alloc, port) catch {};
    }
    const host = host_out.toOwnedSlice(alloc) catch {
        host_out.deinit(alloc);
        freeSlice(alloc, username);
        freeSlice(alloc, password);
        freeSlice(alloc, hostname);
        freeSlice(alloc, port);
        return null;
    };
    return AuthorityResult{
        username: username,
        password: password,
        hostname: hostname,
        port: port,
        host: host,
    };
}

// ---------------------------------------------------------------------------
// Component Percent-Encoding
// ---------------------------------------------------------------------------

fn encodeComponentBytes(alloc: std.mem.Allocator, input: []const u8, mode: u8): []u8 {
    // mode:
    // 0 = special pathname / non-special pathname with host
    // 1 = non-special pathname without host (c0 + >=0x7F)
    // 2 = special search (after '?')
    // 3 = non-special search (after '?')
    // 4 = hash (after '#')
    // 5 = username / password
    // 6 = pathname setter (includes '#')
    let out = std.ArrayListUnmanaged(u8).empty;
    for (ch of input) {
        let should_encode = false;
        if (mode == 0) {
            should_encode = (ch <= 0x20 || ch == '"' || ch == '<' || ch == '>' || ch == '`' || ch == '?' || ch == '{' || ch == '}' || ch == '^' || ch >= 0x7F);
        } else if (mode == 1) {
            should_encode = (ch <= 0x1F || ch >= 0x7F);
        } else if (mode == 2) {
            should_encode = (ch <= 0x20 || ch == '"' || ch == '#' || ch == '<' || ch == '>' || ch == '\'' || ch >= 0x7F);
        } else if (mode == 3) {
            should_encode = (ch <= 0x20 || ch == '"' || ch == '<' || ch == '>' || ch == '#' || ch >= 0x7F);
        } else if (mode == 4) {
            should_encode = (ch <= 0x20 || ch == '"' || ch == '<' || ch == '>' || ch == '`' || ch >= 0x7F);
        } else if (mode == 5) {
            should_encode = (ch <= 0x20 || ch == '"' || ch == '<' || ch == '>' || ch == '`' || ch == '?' || ch == '{' || ch == '}' ||
                ch == '#' || ch == '/' || ch == ':' || ch == ';' || ch == '=' || ch == '@' || ch == '[' || ch == '\\' ||
                ch == ']' || ch == '^' || ch == '|' || ch >= 0x7F);
        } else {
            should_encode = (ch <= 0x20 || ch == '"' || ch == '<' || ch == '>' || ch == '`' || ch == '?' || ch == '#' || ch == '{' || ch == '}' || ch == '^' || ch >= 0x7F);
        }
        if (should_encode) {
            appendPercentEncodedByte(alloc, &out, ch);
        } else {
            out.append(alloc, ch) catch {};
        }
    }
    return out.toOwnedSlice(alloc) catch {
        out.deinit(alloc);
        return dupSlice(alloc, "");
    };
}

fn rebuildUrlHref(alloc: std.mem.Allocator, p: *const ParsedURL): []u8 {
    const is_special = isSpecialProtocol(p.protocol);
    let out = std.ArrayListUnmanaged(u8).empty;
    out.appendSlice(alloc, p.protocol) catch {};
    if (p.has_host || p.host.len > 0 || is_special) {
        out.appendSlice(alloc, "//") catch {};
        if (p.username.len > 0 || p.password.len > 0) {
            out.appendSlice(alloc, p.username) catch {};
            if (p.password.len > 0) {
                out.append(alloc, ':') catch {};
                out.appendSlice(alloc, p.password) catch {};
            }
            out.append(alloc, '@') catch {};
        }
        out.appendSlice(alloc, p.host) catch {};
    } else if (!p.opaque_path && std.mem.startsWith(u8, p.pathname, "//")) {
        out.appendSlice(alloc, "/.") catch {};
    }
    out.appendSlice(alloc, p.pathname) catch {};
    out.appendSlice(alloc, p.search) catch {};
    out.appendSlice(alloc, p.hash) catch {};
    return out.toOwnedSlice(alloc) catch {
        out.deinit(alloc);
        return dupSlice(alloc, "");
    };
}

fn rebuildUrlOrigin(alloc: std.mem.Allocator, p: *const ParsedURL): []u8 {
    const is_special = isSpecialProtocol(p.protocol);
    if (is_special && !std.mem.eql(u8, p.protocol, "file:") && p.host.len > 0) {
        let o_out = std.ArrayListUnmanaged(u8).empty;
        o_out.appendSlice(alloc, p.protocol) catch {};
        o_out.appendSlice(alloc, "//") catch {};
        o_out.appendSlice(alloc, p.host) catch {};
        return listToOwned(alloc, &o_out);
    } else if (std.mem.eql(u8, p.protocol, "blob:")) {
        if (inner_opt := parseUrlString(alloc, p.pathname, null)) {
            let inner = inner_opt;
            if (std.mem.eql(u8, inner.protocol, "http:") || std.mem.eql(u8, inner.protocol, "https:")) {
                const res = dupSlice(alloc, inner.origin);
                freeParsedURL(alloc, &inner);
                return res;
            }
            freeParsedURL(alloc, &inner);
        }
    }
    return dupSlice(alloc, "null");
}

fn parseSchemeEnd(s: []const u8): usize? {
    if (s.len == 0) return null;
    const c0 = s[0];
    if (!((c0 >= 'a' && c0 <= 'z') || (c0 >= 'A' && c0 <= 'Z'))) return null;
    let i: usize = 1;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (ch == ':') return i;
        const ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '+' || ch == '-' || ch == '.';
        if (!ok) return null;
    }
    return null;
}

fn trimAndStripUrlInput(alloc: std.mem.Allocator, raw: []const u8): []u8 {
    let start: usize = 0;
    let end: usize = raw.len;
    while (start < end && raw[start] <= 0x20) : (start += 1) {}
    while (end > start && raw[end - 1] <= 0x20) : (end -= 1) {}
    let out = std.ArrayListUnmanaged(u8).empty;
    let i: usize = start;
    while (i < end) : (i += 1) {
        const ch = raw[i];
        if (ch == '\t' || ch == '\n' || ch == '\r') continue;
        out.append(alloc, ch) catch {};
    }
    return out.toOwnedSlice(alloc) catch {
        out.deinit(alloc);
        return dupSlice(alloc, "");
    };
}

fn parseUrlString(alloc: std.mem.Allocator, input_raw: []const u8, base_opt: (*const ParsedURL)?): (ParsedURL)? {
    const in_str = trimAndStripUrlInput(alloc, input_raw);
    defer alloc.free(in_str);

    let protocol: []u8 = dupSlice(alloc, "");
    let rest: []const u8 = in_str;
    let has_scheme = false;

    if (colon_idx := parseSchemeEnd(in_str)) {
        has_scheme = true;
        const lower_scheme = toAsciiLowercase(alloc, in_str[0..colon_idx]);
        let p_out = std.ArrayListUnmanaged(u8).empty;
        p_out.appendSlice(alloc, lower_scheme) catch {};
        p_out.append(alloc, ':') catch {};
        alloc.free(lower_scheme);
        freeSlice(alloc, protocol);
        protocol = p_out.toOwnedSlice(alloc) catch {
            p_out.deinit(alloc);
            return null;
        };
        rest = in_str[colon_idx + 1 ..];
    } else if (base_p := base_opt) {
        freeSlice(alloc, protocol);
        protocol = dupSlice(alloc, base_p.protocol);
    } else {
        freeSlice(alloc, protocol);
        return null;
    }

    let username: []u8 = dupSlice(alloc, "");
    let password: []u8 = dupSlice(alloc, "");
    let host: []u8 = dupSlice(alloc, "");
    let hostname: []u8 = dupSlice(alloc, "");
    let port: []u8 = dupSlice(alloc, "");
    let pathname: []u8 = dupSlice(alloc, "");
    let search: []u8 = dupSlice(alloc, "");
    let hash: []u8 = dupSlice(alloc, "");
    let has_host = false;
    let opaque_path = false;

    if (hash_idx := std.mem.indexOfScalar(u8, rest, '#')) {
        freeSlice(alloc, hash);
        hash = dupSlice(alloc, rest[hash_idx..]);
        rest = rest[0..hash_idx];
    }

    if (search_idx := std.mem.indexOfScalar(u8, rest, '?')) {
        freeSlice(alloc, search);
        search = dupSlice(alloc, rest[search_idx..]);
        rest = rest[0..search_idx];
    }

    const is_special = isSpecialProtocol(protocol);

    if (is_special) {
        has_host = true;
        opaque_path = false;
        // Replace '\' with '/'
        let rest_norm = alloc.alloc(u8, rest.len) catch {
            freeSlice(alloc, protocol);
            freeSlice(alloc, username);
            freeSlice(alloc, password);
            freeSlice(alloc, host);
            freeSlice(alloc, hostname);
            freeSlice(alloc, port);
            freeSlice(alloc, pathname);
            freeSlice(alloc, search);
            freeSlice(alloc, hash);
            return null;
        };
        defer alloc.free(rest_norm);
        let ri: usize = 0;
        while (ri < rest.len) : (ri += 1) {
            rest_norm[ri] = if (rest[ri] == '\\') '/' else rest[ri];
        }
        const rslice: []const u8 = rest_norm;
        const is_file = std.mem.eql(u8, protocol, "file:");

        const same_scheme_rel = has_scheme && !std.mem.startsWith(u8, rslice, "//") &&
            base_opt != null && std.mem.eql(u8, protocol, base_opt.?.protocol);

        if (has_scheme && (std.mem.startsWith(u8, rslice, "//") || (!same_scheme_rel && !is_file))) {
            let sl_start: usize = 0;
            if (is_file) {
                sl_start = 2;
            } else {
                while (sl_start < rslice.len && rslice[sl_start] == '/') : (sl_start += 1) {}
            }
            const after_sl = rslice[sl_start..];
            let auth_host: []const u8 = after_sl;
            let raw_path: []const u8 = "/";
            if (sl_idx := std.mem.indexOfScalar(u8, after_sl, '/')) {
                auth_host = after_sl[0..sl_idx];
                raw_path = after_sl[sl_idx..];
            }
            if (is_file && isWindowsDriveLetter(auth_host)) {
                let tmp = std.ArrayListUnmanaged(u8).empty;
                tmp.append(alloc, '/') catch {};
                tmp.appendSlice(alloc, auth_host) catch {};
                if (raw_path.len > 1 || (raw_path.len == 1 && after_sl.len > auth_host.len)) {
                    tmp.appendSlice(alloc, raw_path) catch {};
                }
                const tmp_s = listToOwned(alloc, &tmp);
                freeSlice(alloc, pathname);
                pathname = resolveRelativePathMode(alloc, tmp_s, true);
                alloc.free(tmp_s);
            } else {
                const auth_opt = parseAuthority(alloc, auth_host, protocol, true);
                if (auth_opt == null) {
                    freeSlice(alloc, protocol);
                    freeSlice(alloc, username);
                    freeSlice(alloc, password);
                    freeSlice(alloc, host);
                    freeSlice(alloc, hostname);
                    freeSlice(alloc, port);
                    freeSlice(alloc, pathname);
                    freeSlice(alloc, search);
                    freeSlice(alloc, hash);
                    return null;
                }
                const auth = auth_opt.?;
                freeSlice(alloc, username); username = auth.username;
                freeSlice(alloc, password); password = auth.password;
                freeSlice(alloc, hostname); hostname = auth.hostname;
                freeSlice(alloc, port); port = auth.port;
                freeSlice(alloc, host); host = auth.host;
                if ((is_file && port.len > 0) || (!is_file && hostname.len == 0) || hasWhitespaceChar(hostname)) {
                    freeSlice(alloc, protocol);
                    freeSlice(alloc, username);
                    freeSlice(alloc, password);
                    freeSlice(alloc, host);
                    freeSlice(alloc, hostname);
                    freeSlice(alloc, port);
                    freeSlice(alloc, pathname);
                    freeSlice(alloc, search);
                    freeSlice(alloc, hash);
                    return null;
                }
                freeSlice(alloc, pathname);
                pathname = resolveRelativePathMode(alloc, if (raw_path.len > 0) raw_path else "/", is_file);
            }
        } else if ((!has_scheme && base_opt != null) || same_scheme_rel) {
            const bp = base_opt.?;
            freeSlice(alloc, host); host = dupSlice(alloc, bp.host);
            freeSlice(alloc, hostname); hostname = dupSlice(alloc, bp.hostname);
            freeSlice(alloc, port); port = dupSlice(alloc, bp.port);
            freeSlice(alloc, username); username = dupSlice(alloc, bp.username);
            freeSlice(alloc, password); password = dupSlice(alloc, bp.password);

            if (std.mem.startsWith(u8, rslice, "//")) {
                let sl_start: usize = 2;
                if (!is_file) {
                    while (sl_start < rslice.len && rslice[sl_start] == '/') : (sl_start += 1) {}
                }
                const after_sl = rslice[sl_start..];
                let auth_host: []const u8 = after_sl;
                let raw_path: []const u8 = "/";
                if (sl_idx := std.mem.indexOfScalar(u8, after_sl, '/')) {
                    auth_host = after_sl[0..sl_idx];
                    raw_path = after_sl[sl_idx..];
                }
                if (is_file && isWindowsDriveLetter(auth_host)) {
                    freeSlice(alloc, username); username = dupSlice(alloc, "");
                    freeSlice(alloc, password); password = dupSlice(alloc, "");
                    freeSlice(alloc, hostname); hostname = dupSlice(alloc, "");
                    freeSlice(alloc, port); port = dupSlice(alloc, "");
                    freeSlice(alloc, host); host = dupSlice(alloc, "");
                    let tmp = std.ArrayListUnmanaged(u8).empty;
                    tmp.append(alloc, '/') catch {};
                    tmp.appendSlice(alloc, auth_host) catch {};
                    if (raw_path.len > 1 || (raw_path.len == 1 && after_sl.len > auth_host.len)) {
                        tmp.appendSlice(alloc, raw_path) catch {};
                    }
                    const tmp_s = listToOwned(alloc, &tmp);
                    freeSlice(alloc, pathname);
                    pathname = resolveRelativePathMode(alloc, tmp_s, true);
                    alloc.free(tmp_s);
                } else {
                    const auth_opt = parseAuthority(alloc, auth_host, protocol, true);
                    if (auth_opt == null) {
                        freeSlice(alloc, protocol);
                        freeSlice(alloc, username);
                        freeSlice(alloc, password);
                        freeSlice(alloc, host);
                        freeSlice(alloc, hostname);
                        freeSlice(alloc, port);
                        freeSlice(alloc, pathname);
                        freeSlice(alloc, search);
                        freeSlice(alloc, hash);
                        return null;
                    }
                    const auth = auth_opt.?;
                    freeSlice(alloc, username); username = auth.username;
                    freeSlice(alloc, password); password = auth.password;
                    freeSlice(alloc, hostname); hostname = auth.hostname;
                    freeSlice(alloc, port); port = auth.port;
                    freeSlice(alloc, host); host = auth.host;
                    if ((!is_file && hostname.len == 0) || hasWhitespaceChar(hostname)) {
                        freeSlice(alloc, protocol);
                        freeSlice(alloc, username);
                        freeSlice(alloc, password);
                        freeSlice(alloc, host);
                        freeSlice(alloc, hostname);
                        freeSlice(alloc, port);
                        freeSlice(alloc, pathname);
                        freeSlice(alloc, search);
                        freeSlice(alloc, hash);
                        return null;
                    }
                    freeSlice(alloc, pathname);
                    pathname = resolveRelativePathMode(alloc, if (raw_path.len > 0) raw_path else "/", is_file);
                }
            } else if (std.mem.startsWith(u8, rslice, "/")) {
                const r_starts_drive = is_file && rslice.len >= 3 && isWindowsDriveLetter(rslice[1..3]) && (rslice.len == 3 || rslice[3] == '/');
                const bp_starts_drive = is_file && bp.pathname.len >= 3 && bp.pathname[0] == '/' && isWindowsDriveLetter(bp.pathname[1..3]) && (bp.pathname.len == 3 || bp.pathname[3] == '/');
                if (is_file && !r_starts_drive && bp_starts_drive) {
                    let combined = std.ArrayListUnmanaged(u8).empty;
                    combined.appendSlice(alloc, bp.pathname[0..3]) catch {};
                    combined.appendSlice(alloc, rslice) catch {};
                    const comb_slice = listToOwned(alloc, &combined);
                    freeSlice(alloc, pathname);
                    pathname = resolveRelativePathMode(alloc, comb_slice, true);
                    alloc.free(comb_slice);
                } else {
                    freeSlice(alloc, pathname);
                    pathname = resolveRelativePathMode(alloc, rslice, is_file);
                }
            } else if (rslice.len == 0 && search.len == 0) {
                freeSlice(alloc, pathname);
                pathname = dupSlice(alloc, bp.pathname);
                freeSlice(alloc, search);
                search = dupSlice(alloc, bp.search);
            } else if (rslice.len == 0 && search.len != 0) {
                freeSlice(alloc, pathname);
                pathname = dupSlice(alloc, bp.pathname);
            } else if (is_file && rslice.len >= 2 && isWindowsDriveLetter(rslice[0..2]) && (rslice.len == 2 || rslice[2] == '/')) {
                let combined = std.ArrayListUnmanaged(u8).empty;
                combined.append(alloc, '/') catch {};
                combined.appendSlice(alloc, rslice) catch {};
                const comb_slice = listToOwned(alloc, &combined);
                freeSlice(alloc, pathname);
                pathname = resolveRelativePathMode(alloc, comb_slice, true);
                alloc.free(comb_slice);
            } else {
                const base_path = if (bp.pathname.len > 0) bp.pathname else "/";
                let dir: []const u8 = "/";
                if (last_sl := std.mem.lastIndexOfScalar(u8, base_path, '/')) {
                    dir = base_path[0 .. last_sl + 1];
                }
                let combined = std.ArrayListUnmanaged(u8).empty;
                combined.appendSlice(alloc, dir) catch {};
                combined.appendSlice(alloc, rslice) catch {};
                const comb_slice = combined.toOwnedSlice(alloc) catch {
                    combined.deinit(alloc);
                    return null;
                };
                freeSlice(alloc, pathname);
                pathname = resolveRelativePathMode(alloc, comb_slice, is_file);
                alloc.free(comb_slice);
            }
        } else {
            if (rslice.len == 0) {
                freeSlice(alloc, pathname);
                pathname = resolveRelativePathMode(alloc, "/", is_file);
            } else if (rslice[0] == '/') {
                freeSlice(alloc, pathname);
                pathname = resolveRelativePathMode(alloc, rslice, is_file);
            } else {
                let tmp = std.ArrayListUnmanaged(u8).empty;
                tmp.append(alloc, '/') catch {};
                tmp.appendSlice(alloc, rslice) catch {};
                const tmp_s = tmp.toOwnedSlice(alloc) catch {
                    tmp.deinit(alloc);
                    return null;
                };
                freeSlice(alloc, pathname);
                pathname = resolveRelativePathMode(alloc, tmp_s, is_file);
                alloc.free(tmp_s);
            }
        }
    } else {
        if ((has_scheme || base_opt != null) && std.mem.startsWith(u8, rest, "//")) {
            has_host = true;
            opaque_path = false;
            const after_sl = rest[2..];
            let auth_host: []const u8 = after_sl;
            let raw_path: []const u8 = "";
            if (sl_idx := std.mem.indexOfScalar(u8, after_sl, '/')) {
                auth_host = after_sl[0..sl_idx];
                raw_path = after_sl[sl_idx..];
            }
            const auth_opt = parseAuthority(alloc, auth_host, protocol, false);
            if (auth_opt == null) {
                freeSlice(alloc, protocol);
                freeSlice(alloc, username);
                freeSlice(alloc, password);
                freeSlice(alloc, host);
                freeSlice(alloc, hostname);
                freeSlice(alloc, port);
                freeSlice(alloc, pathname);
                freeSlice(alloc, search);
                freeSlice(alloc, hash);
                return null;
            }
            const auth = auth_opt.?;
            freeSlice(alloc, username); username = auth.username;
            freeSlice(alloc, password); password = auth.password;
            freeSlice(alloc, hostname); hostname = auth.hostname;
            freeSlice(alloc, port); port = auth.port;
            freeSlice(alloc, host); host = auth.host;
            if (raw_path.len > 0) {
                freeSlice(alloc, pathname);
                pathname = resolveRelativePath(alloc, raw_path);
            }
        } else if (has_scheme) {
            has_host = false;
            if (std.mem.startsWith(u8, rest, "/")) {
                opaque_path = false;
                freeSlice(alloc, pathname);
                pathname = resolveRelativePath(alloc, rest);
            } else {
                opaque_path = true;
                freeSlice(alloc, pathname);
                pathname = dupSlice(alloc, rest);
            }
        } else if (base_p := base_opt) {
            has_host = base_p.has_host;
            opaque_path = base_p.opaque_path;
            freeSlice(alloc, host); host = dupSlice(alloc, base_p.host);
            freeSlice(alloc, hostname); hostname = dupSlice(alloc, base_p.hostname);
            freeSlice(alloc, port); port = dupSlice(alloc, base_p.port);
            freeSlice(alloc, username); username = dupSlice(alloc, base_p.username);
            freeSlice(alloc, password); password = dupSlice(alloc, base_p.password);
            if (base_p.opaque_path) {
                if (rest.len != 0 || search.len != 0 || hash.len == 0) {
                    freeSlice(alloc, protocol);
                    freeSlice(alloc, username);
                    freeSlice(alloc, password);
                    freeSlice(alloc, host);
                    freeSlice(alloc, hostname);
                    freeSlice(alloc, port);
                    freeSlice(alloc, pathname);
                    freeSlice(alloc, search);
                    freeSlice(alloc, hash);
                    return null;
                }
                freeSlice(alloc, pathname); pathname = dupSlice(alloc, base_p.pathname);
                freeSlice(alloc, search); search = dupSlice(alloc, base_p.search);
            } else if (rest.len == 0 && search.len == 0) {
                freeSlice(alloc, pathname); pathname = dupSlice(alloc, base_p.pathname);
                freeSlice(alloc, search); search = dupSlice(alloc, base_p.search);
            } else if (rest.len == 0 && search.len != 0) {
                freeSlice(alloc, pathname); pathname = dupSlice(alloc, base_p.pathname);
            } else if (std.mem.startsWith(u8, rest, "/")) {
                freeSlice(alloc, pathname); pathname = resolveRelativePath(alloc, rest);
            } else if (base_p.pathname.len > 0 && base_p.pathname[0] == '/') {
                let dir: []const u8 = "/";
                if (last_sl := std.mem.lastIndexOfScalar(u8, base_p.pathname, '/')) {
                    dir = base_p.pathname[0 .. last_sl + 1];
                }
                let combined = std.ArrayListUnmanaged(u8).empty;
                combined.appendSlice(alloc, dir) catch {};
                combined.appendSlice(alloc, rest) catch {};
                const comb_slice = combined.toOwnedSlice(alloc) catch {
                    combined.deinit(alloc);
                    return null;
                };
                freeSlice(alloc, pathname);
                pathname = resolveRelativePath(alloc, comb_slice);
                alloc.free(comb_slice);
            } else {
                if (!base_p.has_host && base_p.host.len == 0) {
                    freeSlice(alloc, protocol);
                    freeSlice(alloc, username);
                    freeSlice(alloc, password);
                    freeSlice(alloc, host);
                    freeSlice(alloc, hostname);
                    freeSlice(alloc, port);
                    freeSlice(alloc, pathname);
                    freeSlice(alloc, search);
                    freeSlice(alloc, hash);
                    return null;
                }
                let combined = std.ArrayListUnmanaged(u8).empty;
                combined.append(alloc, '/') catch {};
                combined.appendSlice(alloc, rest) catch {};
                const comb_slice = listToOwned(alloc, &combined);
                freeSlice(alloc, pathname);
                pathname = resolveRelativePath(alloc, comb_slice);
                alloc.free(comb_slice);
            }
        } else {
            has_host = false;
            opaque_path = !std.mem.startsWith(u8, rest, "/");
            freeSlice(alloc, pathname);
            pathname = dupSlice(alloc, rest);
        }
    }

    // Sanitize and percent-encode pathname, search, hash
    if (is_special) {
        const p_usv = sanitizeUsvBytes(alloc, if (pathname.len > 0) pathname else "/");
        const p_enc = encodeComponentBytes(alloc, p_usv, 0);
        alloc.free(p_usv);
        freeSlice(alloc, pathname);
        pathname = p_enc;
        if (search.len > 0) {
            const s_usv = sanitizeUsvBytes(alloc, search[1..]);
            const s_enc = encodeComponentBytes(alloc, s_usv, 2);
            alloc.free(s_usv);
            let s_out = std.ArrayListUnmanaged(u8).empty;
            s_out.append(alloc, '?') catch {};
            s_out.appendSlice(alloc, s_enc) catch {};
            alloc.free(s_enc);
            freeSlice(alloc, search);
            search = s_out.toOwnedSlice(alloc) catch {
                s_out.deinit(alloc);
                return null;
            };
        }
    } else {
        const p_mode: u8 = if (!opaque_path) 0 else 1;
        const p_usv = sanitizeUsvBytes(alloc, pathname);
        const p_enc = encodeComponentBytes(alloc, p_usv, p_mode);
        alloc.free(p_usv);
        freeSlice(alloc, pathname);
        pathname = p_enc;
        if (opaque_path && (search.len > 0 || hash.len > 0) && pathname.len > 0 && pathname[pathname.len - 1] == ' ') {
            let p_out = std.ArrayListUnmanaged(u8).empty;
            p_out.appendSlice(alloc, pathname[0 .. pathname.len - 1]) catch {};
            p_out.appendSlice(alloc, "%20") catch {};
            freeSlice(alloc, pathname);
            pathname = listToOwned(alloc, &p_out);
        }
        if (search.len > 0) {
            const s_usv = sanitizeUsvBytes(alloc, search[1..]);
            const s_enc = encodeComponentBytes(alloc, s_usv, 3);
            alloc.free(s_usv);
            let s_out = std.ArrayListUnmanaged(u8).empty;
            s_out.append(alloc, '?') catch {};
            s_out.appendSlice(alloc, s_enc) catch {};
            alloc.free(s_enc);
            freeSlice(alloc, search);
            search = s_out.toOwnedSlice(alloc) catch {
                s_out.deinit(alloc);
                return null;
            };
        }
    }

    if (hash.len > 0) {
        const h_usv = sanitizeUsvBytes(alloc, hash[1..]);
        const h_enc = encodeComponentBytes(alloc, h_usv, 4);
        alloc.free(h_usv);
        let h_out = std.ArrayListUnmanaged(u8).empty;
        h_out.append(alloc, '#') catch {};
        h_out.appendSlice(alloc, h_enc) catch {};
        alloc.free(h_enc);
        freeSlice(alloc, hash);
        hash = h_out.toOwnedSlice(alloc) catch {
            h_out.deinit(alloc);
            return null;
        };
    }

    let origin: []u8 = dupSlice(alloc, "null");
    if (is_special && !std.mem.eql(u8, protocol, "file:") && host.len > 0) {
        let o_out = std.ArrayListUnmanaged(u8).empty;
        o_out.appendSlice(alloc, protocol) catch {};
        o_out.appendSlice(alloc, "//") catch {};
        o_out.appendSlice(alloc, host) catch {};
        freeSlice(alloc, origin);
        origin = o_out.toOwnedSlice(alloc) catch {
            o_out.deinit(alloc);
            return null;
        };
    } else if (std.mem.eql(u8, protocol, "blob:")) {
        if (inner_opt := parseUrlString(alloc, pathname, null)) {
            let inner = inner_opt;
            if (std.mem.eql(u8, inner.protocol, "http:") || std.mem.eql(u8, inner.protocol, "https:")) {
                freeSlice(alloc, origin);
                origin = dupSlice(alloc, inner.origin);
            }
            freeParsedURL(alloc, &inner);
        }
    }

    let parsed = ParsedURL{
        protocol: protocol,
        username: username,
        password: password,
        host: host,
        hostname: hostname,
        port: port,
        pathname: pathname,
        search: search,
        hash: hash,
        origin: origin,
        href: dupSlice(alloc, ""),
        has_host: has_host,
        opaque_path: opaque_path,
    };
    freeSlice(alloc, parsed.href);
    parsed.href = rebuildUrlHref(alloc, &parsed);
    return parsed;
}

// ---------------------------------------------------------------------------
// Form-Urlencoded Encoding/Decoding for URLSearchParams
// ---------------------------------------------------------------------------

fn isFormUnencoded(ch: u8): bool {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
        ch == '-' || ch == '_' || ch == '.' || ch == '*';
}

fn encodeFormComponent(alloc: std.mem.Allocator, s: []const u8): []u8 {
    let out = std.ArrayListUnmanaged(u8).empty;
    for (ch of s) {
        if (ch == ' ') {
            out.append(alloc, '+') catch {};
        } else if (isFormUnencoded(ch)) {
            out.append(alloc, ch) catch {};
        } else {
            appendPercentEncodedByte(alloc, &out, ch);
        }
    }
    return out.toOwnedSlice(alloc) catch {
        out.deinit(alloc);
        return dupSlice(alloc, "");
    };
}

fn decodeFormComponent(alloc: std.mem.Allocator, s: []const u8): []u8 {
    let raw = std.ArrayListUnmanaged(u8).empty;
    defer raw.deinit(alloc);
    let i: usize = 0;
    while (i < s.len) {
        const ch = s[i];
        if (ch == '+') {
            raw.append(alloc, ' ') catch {};
            i += 1;
        } else if (ch == '%' && i + 2 < s.len) {
            const hi = parseHexDigit(s[i + 1]);
            const lo = parseHexDigit(s[i + 2]);
            if (hi >= 0 && lo >= 0) {
                raw.append(alloc, ((hi << 4) | lo) as u8) catch {};
                i += 3;
            } else {
                raw.append(alloc, ch) catch {};
                i += 1;
            }
        } else {
            raw.append(alloc, ch) catch {};
            i += 1;
        }
    }
    return sanitizeUsvBytes(alloc, raw.items);
}

fn clearSearchParamsEntries(alloc: std.mem.Allocator, entries: *std.ArrayListUnmanaged(SearchParamEntry)) {
    for (entry of entries.items) {
        freeSlice(alloc, entry.name);
        freeSlice(alloc, entry.value);
    }
    entries.clearRetainingCapacity();
}

fn parseSearchParamsString(alloc: std.mem.Allocator, init_str: []const u8, entries: *std.ArrayListUnmanaged(SearchParamEntry)) {
    clearSearchParamsEntries(alloc, entries);
    const s = if (std.mem.startsWith(u8, init_str, "?")) init_str[1..] else init_str;
    if (s.len == 0) return;

    let start: usize = 0;
    let i: usize = 0;
    while (i <= s.len) : (i += 1) {
        if (i == s.len || s[i] == '&') {
            const part = s[start..i];
            if (part.len > 0) {
                if (eq_idx := std.mem.indexOfScalar(u8, part, '=')) {
                    const k = decodeFormComponent(alloc, part[0..eq_idx]);
                    const v = decodeFormComponent(alloc, part[eq_idx + 1 ..]);
                    entries.append(alloc, SearchParamEntry{ name: k, value: v }) catch {};
                } else {
                    const k = decodeFormComponent(alloc, part);
                    const v = dupSlice(alloc, "");
                    entries.append(alloc, SearchParamEntry{ name: k, value: v }) catch {};
                }
            }
            start = i + 1;
        }
    }
}

fn serializeSearchParams(alloc: std.mem.Allocator, entries: []const SearchParamEntry): []u8 {
    let out = std.ArrayListUnmanaged(u8).empty;
    let idx: usize = 0;
    for (entry of entries) {
        if (idx > 0) out.append(alloc, '&') catch {};
        const ek = encodeFormComponent(alloc, entry.name);
        const ev = encodeFormComponent(alloc, entry.value);
        out.appendSlice(alloc, ek) catch {};
        out.append(alloc, '=') catch {};
        out.appendSlice(alloc, ev) catch {};
        alloc.free(ek);
        alloc.free(ev);
        idx += 1;
    }
    return out.toOwnedSlice(alloc) catch {
        out.deinit(alloc);
        return dupSlice(alloc, "");
    };
}

fn urlSyncToSearchParams(url_data: *URLData) {
    if (jsIsUndefined(url_data.search_params_obj)) return;
    if (sp_ptr := JS_GetOpaque(url_data.search_params_obj, g_url_search_params_class_id)) {
        const sp_data = unsafe { @as(*URLSearchParamsData, @ptrCast(sp_ptr)) };
        parseSearchParamsString(std.heap.c_allocator, url_data.parsed.search, &sp_data.entries);
    }
}

fn spSyncToUrl(sp_data: *URLSearchParamsData) {
    if (jsIsUndefined(sp_data.url_obj)) return;
    if (url_ptr := JS_GetOpaque(sp_data.url_obj, g_url_class_id)) {
        const url_data = unsafe { @as(*URLData, @ptrCast(url_ptr)) };
        const alloc = std.heap.c_allocator;
        const ser = serializeSearchParams(alloc, sp_data.entries.items);
        defer alloc.free(ser);
        freeSlice(alloc, url_data.parsed.search);
        if (ser.len > 0) {
            let s_out = std.ArrayListUnmanaged(u8).empty;
            s_out.append(alloc, '?') catch {};
            s_out.appendSlice(alloc, ser) catch {};
            url_data.parsed.search = listToOwned(alloc, &s_out);
        } else {
            url_data.parsed.search = dupSlice(alloc, "");
            if (!isSpecialProtocol(url_data.parsed.protocol) && url_data.parsed.host.len == 0 &&
                url_data.parsed.pathname.len > 0 && url_data.parsed.pathname[url_data.parsed.pathname.len - 1] == ' ') {
                let p_out = std.ArrayListUnmanaged(u8).empty;
                p_out.appendSlice(alloc, url_data.parsed.pathname[0 .. url_data.parsed.pathname.len - 1]) catch {};
                p_out.appendSlice(alloc, "%20") catch {};
                freeSlice(alloc, url_data.parsed.pathname);
                url_data.parsed.pathname = listToOwned(alloc, &p_out);
            }
        }
        freeSlice(alloc, url_data.parsed.href);
        url_data.parsed.href = rebuildUrlHref(alloc, &url_data.parsed);
    }
}

// ---------------------------------------------------------------------------
// URL QuickJS Class Implementation
// ---------------------------------------------------------------------------

@c fn qjs_url_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_url_class_id)) {
        const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
        if (!jsIsUndefined(data.search_params_obj)) {
            JS_FreeValueRT(rt, data.search_params_obj);
        }
        const alloc = std.heap.c_allocator;
        freeParsedURL(alloc, &data.parsed);
        alloc.destroy(data);
    }
}

@c fn qjs_url_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_url_class_id)) {
        const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
        if (!jsIsUndefined(data.search_params_obj)) {
            JS_MarkValue(rt, data.search_params_obj, mark_func);
        }
    }
}

fn parseUrlFromArgs(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): (ParsedURL)? {
    const alloc = std.heap.c_allocator;
    const url_s = jsValToUsvSlice(ctx, alloc, unsafe { argv[0] }) ?? return null;
    defer alloc.free(url_s);

    let has_base_parsed = false;
    let base_parsed_owned = ParsedURL{
        protocol: dupSlice(alloc, ""),
        username: dupSlice(alloc, ""),
        password: dupSlice(alloc, ""),
        host: dupSlice(alloc, ""),
        hostname: dupSlice(alloc, ""),
        port: dupSlice(alloc, ""),
        pathname: dupSlice(alloc, ""),
        search: dupSlice(alloc, ""),
        hash: dupSlice(alloc, ""),
        origin: dupSlice(alloc, ""),
        href: dupSlice(alloc, ""),
    };
    defer freeParsedURL(alloc, &base_parsed_owned);
    let base_ptr: (*const ParsedURL)? = null;

    if (argc >= 2) {
        const arg1 = unsafe { argv[1] };
        if (!jsIsUndefined(arg1)) {
            const base_s = jsValToUsvSlice(ctx, alloc, arg1) ?? return null;
            defer alloc.free(base_s);
            const bp_opt = parseUrlString(alloc, base_s, null);
            if (bp_opt == null) {
                * = webidlThrowTypeError(ctx, "Invalid base URL");
                return null;
            }
            freeParsedURL(alloc, &base_parsed_owned);
            base_parsed_owned = bp_opt.?;
            has_base_parsed = true;
            base_ptr = &base_parsed_owned;
        }
    }
    * = has_base_parsed;

    const parsed_opt = parseUrlString(alloc, url_s, base_ptr);
    if (parsed_opt == null) {
        * = webidlThrowTypeError(ctx, "Invalid URL");
        return null;
    }
    return parsed_opt.?;
}

@c fn qjs_url_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Constructor URL requires 'new'");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to construct 'URL': 1 argument required, but only 0 present.");
    }
    const parsed = parseUrlFromArgs(ctx, argc, argv) ?? return jsException();

    const alloc = std.heap.c_allocator;
    let data = alloc.create(URLData) catch {
        let p_mut = parsed;
        freeParsedURL(alloc, &p_mut);
        return jsException();
    };
    data.* = URLData{
        parsed: parsed,
        search_params_obj: jsUndefined(),
    };

    const obj = JS_NewObjectClass(ctx, g_url_class_id);
    if (jsIsException(obj)) {
        freeParsedURL(alloc, &data.parsed);
        alloc.destroy(data);
        return obj;
    }
    const nt_proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (!jsIsException(nt_proto) && nt_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

@c fn qjs_url_can_parse(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'canParse' on 'URL': 1 argument required, but only 0 present.");
    }
    const parsed_opt = parseUrlFromArgs(ctx, argc, argv);
    if (parsed_opt == null) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return jsBool(false);
    }
    let p = parsed_opt.?;
    freeParsedURL(std.heap.c_allocator, &p);
    return jsBool(true);
}

@c fn qjs_url_parse(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'parse' on 'URL': 1 argument required, but only 0 present.");
    }
    const parsed_opt = parseUrlFromArgs(ctx, argc, argv);
    if (parsed_opt == null) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return jsNull();
    }
    const parsed = parsed_opt.?;
    const alloc = std.heap.c_allocator;
    let data = alloc.create(URLData) catch {
        let p_mut = parsed;
        freeParsedURL(alloc, &p_mut);
        return jsNull();
    };
    data.* = URLData{
        parsed: parsed,
        search_params_obj: jsUndefined(),
    };
    const obj = JS_NewObjectClass(ctx, g_url_class_id);
    if (jsIsException(obj)) {
        freeParsedURL(alloc, &data.parsed);
        alloc.destroy(data);
        return jsNull();
    }
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

@c fn qjs_url_get_href(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.parsed.href);
}

@c fn qjs_url_set_href(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to set 'href' on 'URL': 1 argument required.");
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    const alloc = std.heap.c_allocator;
    const val_s = jsValToUsvSlice(ctx, alloc, unsafe { argv[0] }) ?? return jsException();
    defer alloc.free(val_s);
    const next = parseUrlString(alloc, val_s, null) ?? return webidlThrowTypeError(ctx, "Invalid URL");
    freeParsedURL(alloc, &data.parsed);
    data.parsed = next;
    urlSyncToSearchParams(data);
    return jsUndefined();
}

@c fn qjs_url_get_origin(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.parsed.origin);
}

@c fn qjs_url_get_protocol(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.parsed.protocol);
}

@c fn qjs_url_set_protocol(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    if (argc < 1) return jsUndefined();
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    const alloc = std.heap.c_allocator;
    const val_s = jsValToUsvSlice(ctx, alloc, unsafe { argv[0] }) ?? return jsException();
    defer alloc.free(val_s);

    const stripped = stripAsciiTabsAndNewlines(alloc, val_s);
    defer alloc.free(stripped);

    let scheme_raw: []const u8 = stripped;
    if (c_idx := std.mem.indexOfScalar(u8, stripped, ':')) {
        scheme_raw = stripped[0..c_idx];
    }
    if (scheme_raw.len == 0) return jsUndefined();
    let proto_buf = std.ArrayListUnmanaged(u8).empty;
    defer proto_buf.deinit(alloc);
    proto_buf.appendSlice(alloc, scheme_raw) catch {};
    proto_buf.append(alloc, ':') catch {};
    const end_opt = parseSchemeEnd(proto_buf.items);
    if (end_opt == null || end_opt.? != scheme_raw.len) return jsUndefined();

    const next_proto = toAsciiLowercase(alloc, proto_buf.items);
    const cur_special = isSpecialProtocol(data.parsed.protocol);
    const next_special = isSpecialProtocol(next_proto);
    if (cur_special != next_special) {
        alloc.free(next_proto);
        return jsUndefined();
    }
    const cur_is_file = std.mem.eql(u8, data.parsed.protocol, "file:");
    const next_is_file = std.mem.eql(u8, next_proto, "file:");
    if (next_is_file && (data.parsed.username.len > 0 || data.parsed.password.len > 0 || data.parsed.port.len > 0)) {
        alloc.free(next_proto);
        return jsUndefined();
    }
    if (cur_is_file && !next_is_file && data.parsed.hostname.len == 0) {
        alloc.free(next_proto);
        return jsUndefined();
    }

    freeSlice(alloc, data.parsed.protocol);
    data.parsed.protocol = next_proto;

    if (data.parsed.port.len > 0) {
        const s_port = stripDefaultPort(data.parsed.protocol, data.parsed.port);
        if (s_port.len == 0) {
            freeSlice(alloc, data.parsed.port);
            data.parsed.port = dupSlice(alloc, "");
            freeSlice(alloc, data.parsed.host);
            data.parsed.host = dupSlice(alloc, data.parsed.hostname);
        }
    }
    freeSlice(alloc, data.parsed.origin);
    data.parsed.origin = rebuildUrlOrigin(alloc, &data.parsed);
    freeSlice(alloc, data.parsed.href);
    data.parsed.href = rebuildUrlHref(alloc, &data.parsed);
    return jsUndefined();
}

fn buildAuthPrefix(alloc: std.mem.Allocator, username: []const u8, password: []const u8): []u8 {
    let out = std.ArrayListUnmanaged(u8).empty;
    if (username.len > 0 || password.len > 0) {
        out.appendSlice(alloc, username) catch {};
        if (password.len > 0) {
            out.append(alloc, ':') catch {};
            out.appendSlice(alloc, password) catch {};
        }
        out.append(alloc, '@') catch {};
    }
    return out.toOwnedSlice(alloc) catch {
        out.deinit(alloc);
        return dupSlice(alloc, "");
    };
}

fn reparseWithAuthorityAndHost(alloc: std.mem.Allocator, data: *URLData, auth: []const u8, new_host: []const u8) {
    let full = std.ArrayListUnmanaged(u8).empty;
    defer full.deinit(alloc);
    full.appendSlice(alloc, data.parsed.protocol) catch {};
    full.appendSlice(alloc, "//") catch {};
    full.appendSlice(alloc, auth) catch {};
    full.appendSlice(alloc, new_host) catch {};
    full.appendSlice(alloc, data.parsed.pathname) catch {};
    full.appendSlice(alloc, data.parsed.search) catch {};
    full.appendSlice(alloc, data.parsed.hash) catch {};
    if (next_opt := parseUrlString(alloc, full.items, null)) {
        freeParsedURL(alloc, &data.parsed);
        data.parsed = next_opt;
        urlSyncToSearchParams(data);
    }
}

@c fn qjs_url_get_host(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.parsed.host);
}

fn urlSetHostOrHostname(alloc: std.mem.Allocator, data: *URLData, raw_val: []const u8, allow_port: bool) {
    if (data.parsed.opaque_path) return;
    const is_special = isSpecialProtocol(data.parsed.protocol);
    const is_file = std.mem.eql(u8, data.parsed.protocol, "file:");

    const stripped = stripAsciiTabsAndNewlines(alloc, raw_val);
    defer alloc.free(stripped);

    // Truncate at first '/', '?', '#', or (if special) '\'
    let end_idx: usize = 0;
    while (end_idx < stripped.len) : (end_idx += 1) {
        const ch = stripped[end_idx];
        if (ch == '/' || ch == '?' || ch == '#' || (is_special && ch == '\\')) break;
    }
    const v = stripped[0..end_idx];

    if (v.len == 0) {
        if (is_special && !is_file) return;
        if (!is_file && (data.parsed.username.len > 0 || data.parsed.password.len > 0 || data.parsed.port.len > 0)) return;
        data.parsed.has_host = true;
        freeSlice(alloc, data.parsed.hostname); data.parsed.hostname = dupSlice(alloc, "");
        freeSlice(alloc, data.parsed.host); data.parsed.host = dupSlice(alloc, "");
        if (is_file) {
            freeSlice(alloc, data.parsed.port); data.parsed.port = dupSlice(alloc, "");
        }
        freeSlice(alloc, data.parsed.origin); data.parsed.origin = rebuildUrlOrigin(alloc, &data.parsed);
        freeSlice(alloc, data.parsed.href); data.parsed.href = rebuildUrlHref(alloc, &data.parsed);
        return;
    }

    let host_part: []const u8 = v;
    let has_port_delim = false;
    let port_part: []const u8 = "";

    if (std.mem.startsWith(u8, v, "[")) {
        const close_b = std.mem.indexOfScalar(u8, v, ']') ?? return;
        host_part = v[0 .. close_b + 1];
        const after = v[close_b + 1 ..];
        if (after.len > 0) {
            if (after[0] != ':') return;
            if (!allow_port || is_file) return;
            has_port_delim = true;
            port_part = after[1..];
        }
    } else if (c_idx := std.mem.indexOfScalar(u8, v, ':')) {
        if (!allow_port || is_file) return;
        host_part = v[0..c_idx];
        has_port_delim = true;
        port_part = v[c_idx + 1 ..];
    }

    if (host_part.len == 0) {
        if (is_special && !is_file) return;
        if (data.parsed.username.len > 0 || data.parsed.password.len > 0 || data.parsed.port.len > 0 || (has_port_delim && port_part.len > 0)) return;
    }

    const hp = parseHostPortMode(alloc, host_part, is_special) ?? return;
    let next_hostname = hp.hostname;
    freeSlice(alloc, hp.port);
    freeSlice(alloc, hp.host);

    if (is_file && std.ascii.eqlIgnoreCase(next_hostname, "localhost")) {
        freeSlice(alloc, next_hostname);
        next_hostname = dupSlice(alloc, "");
    }
    if (is_special && !is_file && next_hostname.len == 0) {
        freeSlice(alloc, next_hostname);
        return;
    }

    let next_port: []u8 = dupSlice(alloc, data.parsed.port);
    if (is_file) {
        freeSlice(alloc, next_port);
        next_port = dupSlice(alloc, "");
    } else if (has_port_delim && port_part.len > 0) {
        let pd_end: usize = 0;
        while (pd_end < port_part.len && port_part[pd_end] >= '0' && port_part[pd_end] <= '9') : (pd_end += 1) {}
        if (pd_end > 0) {
            let num: u32 = 0;
            let overflow = false;
            for (ch of port_part[0..pd_end]) {
                num = num * 10 + ((ch - '0') as u32);
                if (num > 65535) {
                    overflow = true;
                    break;
                }
            }
            if (!overflow) {
                let pbuf: [16]u8 = [0; 16];
                if (ps := std.fmt.bufPrint(&pbuf, "{d}", .{num}) catch null) {
                    const stripped_p = if (is_special) stripDefaultPort(data.parsed.protocol, ps) else ps;
                    freeSlice(alloc, next_port);
                    next_port = dupSlice(alloc, stripped_p);
                }
            }
        }
    }

    if (!is_special && next_hostname.len == 0 && (data.parsed.username.len > 0 || data.parsed.password.len > 0 || next_port.len > 0)) {
        freeSlice(alloc, next_hostname);
        freeSlice(alloc, next_port);
        return;
    }

    let host_out = std.ArrayListUnmanaged(u8).empty;
    host_out.appendSlice(alloc, next_hostname) catch {};
    if (next_port.len > 0) {
        host_out.append(alloc, ':') catch {};
        host_out.appendSlice(alloc, next_port) catch {};
    }
    const next_host = listToOwned(alloc, &host_out);

    data.parsed.has_host = true;
    freeSlice(alloc, data.parsed.hostname); data.parsed.hostname = next_hostname;
    freeSlice(alloc, data.parsed.port); data.parsed.port = next_port;
    freeSlice(alloc, data.parsed.host); data.parsed.host = next_host;
    freeSlice(alloc, data.parsed.origin); data.parsed.origin = rebuildUrlOrigin(alloc, &data.parsed);
    freeSlice(alloc, data.parsed.href); data.parsed.href = rebuildUrlHref(alloc, &data.parsed);
}

@c fn qjs_url_set_host(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    if (argc < 1) return jsUndefined();
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    const alloc = std.heap.c_allocator;
    const val_s = jsValToUsvSlice(ctx, alloc, unsafe { argv[0] }) ?? return jsException();
    defer alloc.free(val_s);
    urlSetHostOrHostname(alloc, data, val_s, true);
    return jsUndefined();
}

@c fn qjs_url_get_hostname(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.parsed.hostname);
}

@c fn qjs_url_set_hostname(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    if (argc < 1) return jsUndefined();
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    const alloc = std.heap.c_allocator;
    const val_s = jsValToUsvSlice(ctx, alloc, unsafe { argv[0] }) ?? return jsException();
    defer alloc.free(val_s);
    urlSetHostOrHostname(alloc, data, val_s, false);
    return jsUndefined();
}

@c fn qjs_url_get_port(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.parsed.port);
}

@c fn qjs_url_set_port(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    if (argc < 1) return jsUndefined();
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    if (!data.parsed.has_host || data.parsed.hostname.len == 0 || std.mem.eql(u8, data.parsed.protocol, "file:")) return jsUndefined();

    const alloc = std.heap.c_allocator;
    const val_s = jsValToUsvSlice(ctx, alloc, unsafe { argv[0] }) ?? return jsException();
    defer alloc.free(val_s);

    let new_port_buf: [16]u8 = [0; 16];
    let new_port: []const u8 = "";
    if (val_s.len > 0) {
        const stripped = stripAsciiTabsAndNewlines(alloc, val_s);
        defer alloc.free(stripped);
        if (stripped.len == 0) return jsUndefined();
        let end_digits: usize = 0;
        while (end_digits < stripped.len && stripped[end_digits] >= '0' && stripped[end_digits] <= '9') : (end_digits += 1) {}
        if (end_digits == 0) return jsUndefined();
        let num: u32 = 0;
        for (ch of stripped[0..end_digits]) {
            num = num * 10 + ((ch - '0') as u32);
            if (num > 65535) return jsUndefined();
        }
        const ps = std.fmt.bufPrint(&new_port_buf, "{d}", .{num}) catch return jsUndefined();
        new_port = if (isSpecialProtocol(data.parsed.protocol)) stripDefaultPort(data.parsed.protocol, ps) else ps;
    }

    freeSlice(alloc, data.parsed.port);
    data.parsed.port = dupSlice(alloc, new_port);
    let host_out = std.ArrayListUnmanaged(u8).empty;
    host_out.appendSlice(alloc, data.parsed.hostname) catch {};
    if (data.parsed.port.len > 0) {
        host_out.append(alloc, ':') catch {};
        host_out.appendSlice(alloc, data.parsed.port) catch {};
    }
    freeSlice(alloc, data.parsed.host);
    data.parsed.host = listToOwned(alloc, &host_out);
    freeSlice(alloc, data.parsed.origin);
    data.parsed.origin = rebuildUrlOrigin(alloc, &data.parsed);
    freeSlice(alloc, data.parsed.href);
    data.parsed.href = rebuildUrlHref(alloc, &data.parsed);
    return jsUndefined();
}

@c fn qjs_url_get_username(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.parsed.username);
}

@c fn qjs_url_set_username(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    if (argc < 1) return jsUndefined();
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    if (!data.parsed.has_host || data.parsed.hostname.len == 0 || std.mem.eql(u8, data.parsed.protocol, "file:")) return jsUndefined();

    const alloc = std.heap.c_allocator;
    const val_s = jsValToUsvSlice(ctx, alloc, unsafe { argv[0] }) ?? return jsException();
    defer alloc.free(val_s);
    const enc = encodeComponentBytes(alloc, val_s, 5);
    freeSlice(alloc, data.parsed.username);
    data.parsed.username = enc;
    freeSlice(alloc, data.parsed.href);
    data.parsed.href = rebuildUrlHref(alloc, &data.parsed);
    return jsUndefined();
}

@c fn qjs_url_get_password(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.parsed.password);
}

@c fn qjs_url_set_password(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    if (argc < 1) return jsUndefined();
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    if (!data.parsed.has_host || data.parsed.hostname.len == 0 || std.mem.eql(u8, data.parsed.protocol, "file:")) return jsUndefined();

    const alloc = std.heap.c_allocator;
    const val_s = jsValToUsvSlice(ctx, alloc, unsafe { argv[0] }) ?? return jsException();
    defer alloc.free(val_s);
    const enc = encodeComponentBytes(alloc, val_s, 5);
    freeSlice(alloc, data.parsed.password);
    data.parsed.password = enc;
    freeSlice(alloc, data.parsed.href);
    data.parsed.href = rebuildUrlHref(alloc, &data.parsed);
    return jsUndefined();
}

@c fn qjs_url_get_pathname(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.parsed.pathname);
}

@c fn qjs_url_set_pathname(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    if (argc < 1) return jsUndefined();
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    if (data.parsed.opaque_path) return jsUndefined();
    const is_special = isSpecialProtocol(data.parsed.protocol);

    const alloc = std.heap.c_allocator;
    const val_s = jsValToUsvSlice(ctx, alloc, unsafe { argv[0] }) ?? return jsException();
    defer alloc.free(val_s);
    const stripped = stripAsciiTabsAndNewlines(alloc, val_s);
    defer alloc.free(stripped);

    let normalized: []u8 = dupSlice(alloc, "");
    if (is_special) {
        let tmp = std.ArrayListUnmanaged(u8).empty;
        if (stripped.len == 0 || (stripped[0] != '/' && stripped[0] != '\\')) {
            tmp.append(alloc, '/') catch {};
        }
        for (ch of stripped) {
            tmp.append(alloc, if (ch == '\\') '/' else ch) catch {};
        }
        const tmp_s = tmp.toOwnedSlice(alloc) catch dupSlice(alloc, "/");
        freeSlice(alloc, normalized);
        normalized = resolveRelativePath(alloc, tmp_s);
        alloc.free(tmp_s);
    } else if (data.parsed.has_host && stripped.len == 0) {
        // Non-special URLs with a host can have their path erased to ""
    } else {
        let tmp = std.ArrayListUnmanaged(u8).empty;
        if (stripped.len == 0 || stripped[0] != '/') {
            tmp.append(alloc, '/') catch {};
        }
        tmp.appendSlice(alloc, stripped) catch {};
        const tmp_s = listToOwned(alloc, &tmp);
        freeSlice(alloc, normalized);
        normalized = resolveRelativePath(alloc, tmp_s);
        alloc.free(tmp_s);
    }
    defer alloc.free(normalized);

    const enc = encodeComponentBytes(alloc, normalized, 6);
    freeSlice(alloc, data.parsed.pathname);
    data.parsed.pathname = enc;
    freeSlice(alloc, data.parsed.href);
    data.parsed.href = rebuildUrlHref(alloc, &data.parsed);
    return jsUndefined();
}

@c fn qjs_url_get_search(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    if (data.parsed.search.len <= 1) return jsNewString(ctx, "");
    return jsNewString(ctx, data.parsed.search);
}

@c fn qjs_url_set_search(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    if (argc < 1) return jsUndefined();
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    const alloc = std.heap.c_allocator;
    const val_s = jsValToUsvSlice(ctx, alloc, unsafe { argv[0] }) ?? return jsException();
    defer alloc.free(val_s);

    freeSlice(alloc, data.parsed.search);
    if (val_s.len == 0) {
        data.parsed.search = dupSlice(alloc, "");
        if (data.parsed.opaque_path && data.parsed.pathname.len > 0 && data.parsed.pathname[data.parsed.pathname.len - 1] == ' ') {
            let p_out = std.ArrayListUnmanaged(u8).empty;
            p_out.appendSlice(alloc, data.parsed.pathname[0 .. data.parsed.pathname.len - 1]) catch {};
            p_out.appendSlice(alloc, "%20") catch {};
            freeSlice(alloc, data.parsed.pathname);
            data.parsed.pathname = listToOwned(alloc, &p_out);
        }
    } else {
        const stripped = stripAsciiTabsAndNewlines(alloc, val_s);
        defer alloc.free(stripped);
        const body = if (stripped.len > 0 && stripped[0] == '?') stripped[1..] else stripped;
        const mode: u8 = if (isSpecialProtocol(data.parsed.protocol)) 2 else 3;
        const enc = encodeComponentBytes(alloc, body, mode);
        defer alloc.free(enc);
        let s_out = std.ArrayListUnmanaged(u8).empty;
        s_out.append(alloc, '?') catch {};
        s_out.appendSlice(alloc, enc) catch {};
        data.parsed.search = listToOwned(alloc, &s_out);
    }
    freeSlice(alloc, data.parsed.href);
    data.parsed.href = rebuildUrlHref(alloc, &data.parsed);
    urlSyncToSearchParams(data);
    return jsUndefined();
}

@c fn qjs_url_get_hash(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    if (data.parsed.hash.len <= 1) return jsNewString(ctx, "");
    return jsNewString(ctx, data.parsed.hash);
}

@c fn qjs_url_set_hash(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    if (argc < 1) return jsUndefined();
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    const alloc = std.heap.c_allocator;
    const val_s = jsValToUsvSlice(ctx, alloc, unsafe { argv[0] }) ?? return jsException();
    defer alloc.free(val_s);

    freeSlice(alloc, data.parsed.hash);
    if (val_s.len == 0) {
        data.parsed.hash = dupSlice(alloc, "");
        if (data.parsed.opaque_path && data.parsed.pathname.len > 0 && data.parsed.pathname[data.parsed.pathname.len - 1] == ' ') {
            let p_out = std.ArrayListUnmanaged(u8).empty;
            p_out.appendSlice(alloc, data.parsed.pathname[0 .. data.parsed.pathname.len - 1]) catch {};
            p_out.appendSlice(alloc, "%20") catch {};
            freeSlice(alloc, data.parsed.pathname);
            data.parsed.pathname = listToOwned(alloc, &p_out);
        }
    } else {
        const stripped = stripAsciiTabsAndNewlines(alloc, val_s);
        defer alloc.free(stripped);
        const body = if (stripped.len > 0 && stripped[0] == '#') stripped[1..] else stripped;
        const enc = encodeComponentBytes(alloc, body, 4);
        defer alloc.free(enc);
        let h_out = std.ArrayListUnmanaged(u8).empty;
        h_out.append(alloc, '#') catch {};
        h_out.appendSlice(alloc, enc) catch {};
        data.parsed.hash = listToOwned(alloc, &h_out);
    }
    freeSlice(alloc, data.parsed.href);
    data.parsed.href = rebuildUrlHref(alloc, &data.parsed);
    return jsUndefined();
}

@c fn qjs_url_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.parsed.href);
}

@c fn qjs_url_get_search_params(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_url_class_id) ?? return jsException();
    const data = unsafe { @as(*URLData, @ptrCast(ptr)) };
    if (!jsIsUndefined(data.search_params_obj)) {
        return JS_DupValue(ctx, data.search_params_obj);
    }

    const alloc = std.heap.c_allocator;
    let sp_data = alloc.create(URLSearchParamsData) catch return jsException();
    sp_data.* = URLSearchParamsData{
        entries: .empty,
        url_obj: JS_DupValue(ctx, this_val),
    };
    parseSearchParamsString(alloc, data.parsed.search, &sp_data.entries);

    const sp_obj = JS_NewObjectClass(ctx, g_url_search_params_class_id);
    if (jsIsException(sp_obj)) {
        JS_FreeValue(ctx, sp_data.url_obj);
        clearSearchParamsEntries(alloc, &sp_data.entries);
        sp_data.entries.deinit(alloc);
        alloc.destroy(sp_data);
        return sp_obj;
    }
    * = JS_SetOpaque(sp_obj, unsafe { @ptrCast(sp_data) });
    data.search_params_obj = JS_DupValue(ctx, sp_obj);
    return sp_obj;
}

// ---------------------------------------------------------------------------
// URLSearchParams & Iterator QuickJS Implementation
// ---------------------------------------------------------------------------

@c fn qjs_sp_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_url_search_params_class_id)) {
        const data = unsafe { @as(*URLSearchParamsData, @ptrCast(ptr)) };
        if (!jsIsUndefined(data.url_obj)) {
            JS_FreeValueRT(rt, data.url_obj);
        }
        const alloc = std.heap.c_allocator;
        clearSearchParamsEntries(alloc, &data.entries);
        data.entries.deinit(alloc);
        alloc.destroy(data);
    }
}

@c fn qjs_sp_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_url_search_params_class_id)) {
        const data = unsafe { @as(*URLSearchParamsData, @ptrCast(ptr)) };
        if (!jsIsUndefined(data.url_obj)) {
            JS_MarkValue(rt, data.url_obj, mark_func);
        }
    }
}

fn getSymbolIteratorAtom(ctx: *JSContext): u32 {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Symbol") };
    defer JS_FreeValue(ctx, sym_ctor);
    if (jsIsUndefined(sym_ctor) || jsIsException(sym_ctor)) return 0;
    const iter_sym = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
    defer JS_FreeValue(ctx, iter_sym);
    if (jsIsUndefined(iter_sym) || jsIsException(iter_sym)) return 0;
    return JS_ValueToAtom(ctx, iter_sym);
}

@c fn qjs_sp_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Constructor URLSearchParams requires 'new'");
    }
    const alloc = std.heap.c_allocator;
    let data = alloc.create(URLSearchParamsData) catch return jsException();
    data.* = URLSearchParamsData{
        entries: .empty,
        url_obj: jsUndefined(),
    };

    let init_ok = true;
    if (argc >= 1) {
        const init_val = unsafe { argv[0] };
        if (!jsIsUndefined(init_val)) {
            if (init_val.tag == JS_TAG_STRING) {
                if (s := jsValToUsvSlice(ctx, alloc, init_val)) {
                    parseSearchParamsString(alloc, s, &data.entries);
                    alloc.free(s);
                } else {
                    init_ok = false;
                }
            } else if (JS_IsArray(init_val)) {
                const len_v = unsafe { JS_GetPropertyStr(ctx, init_val, "length") };
                let len_f: f64 = 0.0;
                * = JS_ToFloat64(ctx, &len_f, len_v);
                JS_FreeValue(ctx, len_v);
                const arr_len: u32 = if (len_f > 0.0) @as(u32, @intFromFloat(len_f)) else 0;
                let idx: u32 = 0;
                while (idx < arr_len) : (idx += 1) {
                    const pair = JS_GetPropertyUint32(ctx, init_val, idx);
                    if (jsIsException(pair)) {
                        init_ok = false;
                        break;
                    }
                    let pair_len: i32 = -1;
                    if (pair.tag == JS_TAG_OBJECT) {
                        const plen_v = unsafe { JS_GetPropertyStr(ctx, pair, "length") };
                        let plen_f: f64 = -1.0;
                        if (JS_ToFloat64(ctx, &plen_f, plen_v) == 0 && plen_f == 2.0) {
                            pair_len = 2;
                        }
                        JS_FreeValue(ctx, plen_v);
                    }
                    if (pair_len != 2) {
                        JS_FreeValue(ctx, pair);
                        * = webidlThrowTypeError(ctx, "Failed to construct 'URLSearchParams': Sequence initializer must only contain pair elements");
                        init_ok = false;
                        break;
                    }
                    const k_v = JS_GetPropertyUint32(ctx, pair, 0);
                    const v_v = JS_GetPropertyUint32(ctx, pair, 1);
                    JS_FreeValue(ctx, pair);
                    const ks = jsValToUsvSlice(ctx, alloc, k_v);
                    const vs = jsValToUsvSlice(ctx, alloc, v_v);
                    JS_FreeValue(ctx, k_v);
                    JS_FreeValue(ctx, v_v);
                    if (ks == null || vs == null) {
                        if (ks != null) alloc.free(ks.?);
                        if (vs != null) alloc.free(vs.?);
                        init_ok = false;
                        break;
                    }
                    data.entries.append(alloc, SearchParamEntry{ name: ks.?, value: vs.? }) catch {};
                }
            } else if (!jsIsNull(init_val) && init_val.tag == JS_TAG_OBJECT) {
                const global = JS_GetGlobalObject(ctx);
                const sym_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Symbol") };
                const iter_sym = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
                const reflect_obj = unsafe { JS_GetPropertyStr(ctx, global, "Reflect") };
                const reflect_get = unsafe { JS_GetPropertyStr(ctx, reflect_obj, "get") };
                let r_args: [2]JSValue = [init_val, iter_sym];
                const iter_prop = unsafe { JS_Call(ctx, reflect_get, reflect_obj, 2, @ptrCast(&r_args)) };
                JS_FreeValue(ctx, reflect_get);
                JS_FreeValue(ctx, reflect_obj);
                JS_FreeValue(ctx, iter_sym);
                JS_FreeValue(ctx, sym_ctor);

                if (jsIsException(iter_prop)) {
                    init_ok = false;
                    JS_FreeValue(ctx, global);
                } else if (JS_IsFunction(ctx, iter_prop)) {
                    const arr_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Array") };
                    const from_fn = unsafe { JS_GetPropertyStr(ctx, arr_ctor, "from") };
                    let empty_a: [1]JSValue = [jsUndefined()];
                    const iter = unsafe { JS_Call(ctx, iter_prop, init_val, 0, @ptrCast(&empty_a[0])) };
                    JS_FreeValue(ctx, iter_prop);
                    if (jsIsException(iter) || iter.tag != JS_TAG_OBJECT) {
                        if (!jsIsException(iter)) {
                            * = webidlThrowTypeError(ctx, "Failed to construct 'URLSearchParams': Iterator result is not an object");
                        }
                        JS_FreeValue(ctx, iter);
                        init_ok = false;
                    } else {
                        const next_fn = unsafe { JS_GetPropertyStr(ctx, iter, "next") };
                        if (jsIsException(next_fn) || !JS_IsFunction(ctx, next_fn)) {
                            if (!jsIsException(next_fn)) {
                                * = webidlThrowTypeError(ctx, "Failed to construct 'URLSearchParams': Iterator next is not a function");
                            }
                            JS_FreeValue(ctx, next_fn);
                            init_ok = false;
                        } else {
                            while (true) {
                                const step = unsafe { JS_Call(ctx, next_fn, iter, 0, @ptrCast(&empty_a[0])) };
                                if (jsIsException(step) || step.tag != JS_TAG_OBJECT) {
                                    if (!jsIsException(step)) {
                                        * = webidlThrowTypeError(ctx, "Iterator result is not an object");
                                    }
                                    JS_FreeValue(ctx, step);
                                    init_ok = false;
                                    break;
                                }
                                const done_v = unsafe { JS_GetPropertyStr(ctx, step, "done") };
                                if (jsIsException(done_v)) {
                                    JS_FreeValue(ctx, step);
                                    init_ok = false;
                                    break;
                                }
                                const is_done = JS_ToBool(ctx, done_v) > 0;
                                JS_FreeValue(ctx, done_v);
                                if (is_done) {
                                    JS_FreeValue(ctx, step);
                                    break;
                                }
                                const raw_pair = unsafe { JS_GetPropertyStr(ctx, step, "value") };
                                JS_FreeValue(ctx, step);
                                if (jsIsException(raw_pair)) {
                                    init_ok = false;
                                    break;
                                }
                                let p_args: [1]JSValue = [raw_pair];
                                const pair = unsafe { JS_Call(ctx, from_fn, arr_ctor, 1, @ptrCast(&p_args)) };
                                JS_FreeValue(ctx, raw_pair);
                                if (jsIsException(pair)) {
                                    init_ok = false;
                                    break;
                                }
                                const plen_v = unsafe { JS_GetPropertyStr(ctx, pair, "length") };
                                let plen_f: f64 = -1.0;
                                * = JS_ToFloat64(ctx, &plen_f, plen_v);
                                JS_FreeValue(ctx, plen_v);
                                if (plen_f != 2.0) {
                                    JS_FreeValue(ctx, pair);
                                    * = webidlThrowTypeError(ctx, "Failed to construct 'URLSearchParams': Sequence initializer must only contain pair elements");
                                    init_ok = false;
                                    break;
                                }
                                const k_v = JS_GetPropertyUint32(ctx, pair, 0);
                                const v_v = JS_GetPropertyUint32(ctx, pair, 1);
                                JS_FreeValue(ctx, pair);
                                const ks = jsValToUsvSlice(ctx, alloc, k_v);
                                const vs = jsValToUsvSlice(ctx, alloc, v_v);
                                JS_FreeValue(ctx, k_v);
                                JS_FreeValue(ctx, v_v);
                                if (ks == null || vs == null) {
                                    if (ks != null) alloc.free(ks.?);
                                    if (vs != null) alloc.free(vs.?);
                                    init_ok = false;
                                    break;
                                }
                                data.entries.append(alloc, SearchParamEntry{ name: ks.?, value: vs.? }) catch {};
                            }
                            JS_FreeValue(ctx, next_fn);
                        }
                        JS_FreeValue(ctx, iter);
                    }
                    JS_FreeValue(ctx, from_fn);
                    JS_FreeValue(ctx, arr_ctor);
                    JS_FreeValue(ctx, global);
                } else {
                    JS_FreeValue(ctx, iter_prop);
                    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
                    const keys_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "keys") };
                    let k_args: [1]JSValue = [init_val];
                    const keys_arr = unsafe { JS_Call(ctx, keys_fn, obj_ctor, 1, @ptrCast(&k_args)) };
                    JS_FreeValue(ctx, keys_fn);
                    JS_FreeValue(ctx, obj_ctor);
                    JS_FreeValue(ctx, global);
                    if (jsIsException(keys_arr)) {
                        init_ok = false;
                    } else {
                        const len_v = unsafe { JS_GetPropertyStr(ctx, keys_arr, "length") };
                        let len_f: f64 = 0.0;
                        * = JS_ToFloat64(ctx, &len_f, len_v);
                        JS_FreeValue(ctx, len_v);
                        const arr_len: u32 = if (len_f > 0.0) @as(u32, @intFromFloat(len_f)) else 0;
                        let idx: u32 = 0;
                        while (idx < arr_len) : (idx += 1) {
                            const key_v = JS_GetPropertyUint32(ctx, keys_arr, idx);
                            const key_atom = JS_ValueToAtom(ctx, key_v);
                            const prop_val = unsafe { JS_GetPropertyStr(ctx, init_val, "") };
                            JS_FreeValue(ctx, prop_val);
                            // Use Reflect.get for arbitrary key string
                            const g2 = JS_GetGlobalObject(ctx);
                            const r_obj = unsafe { JS_GetPropertyStr(ctx, g2, "Reflect") };
                            const r_get = unsafe { JS_GetPropertyStr(ctx, r_obj, "get") };
                            let rg_args: [2]JSValue = [init_val, key_v];
                            const val_v = unsafe { JS_Call(ctx, r_get, r_obj, 2, @ptrCast(&rg_args)) };
                            JS_FreeValue(ctx, r_get);
                            JS_FreeValue(ctx, r_obj);
                            JS_FreeValue(ctx, g2);
                            JS_FreeAtom(ctx, key_atom);

                            if (jsIsException(val_v)) {
                                JS_FreeValue(ctx, key_v);
                                init_ok = false;
                                break;
                            }
                            const ks = jsValToUsvSlice(ctx, alloc, key_v);
                            const vs = jsValToUsvSlice(ctx, alloc, val_v);
                            JS_FreeValue(ctx, key_v);
                            JS_FreeValue(ctx, val_v);
                            if (ks == null || vs == null) {
                                if (ks != null) alloc.free(ks.?);
                                if (vs != null) alloc.free(vs.?);
                                init_ok = false;
                                break;
                            }
                            let replaced = false;
                            for (*entry of data.entries.items) {
                                if (std.mem.eql(u8, entry.name, ks.?)) {
                                    freeSlice(alloc, entry.value);
                                    entry.value = vs.?;
                                    alloc.free(ks.?);
                                    replaced = true;
                                    break;
                                }
                            }
                            if (!replaced) {
                                data.entries.append(alloc, SearchParamEntry{ name: ks.?, value: vs.? }) catch {};
                            }
                        }
                        JS_FreeValue(ctx, keys_arr);
                    }
                }
            } else {
                if (s := jsValToUsvSlice(ctx, alloc, init_val)) {
                    parseSearchParamsString(alloc, s, &data.entries);
                    alloc.free(s);
                } else {
                    init_ok = false;
                }
            }
        }
    }

    if (!init_ok) {
        clearSearchParamsEntries(alloc, &data.entries);
        data.entries.deinit(alloc);
        alloc.destroy(data);
        return jsException();
    }

    const obj = JS_NewObjectClass(ctx, g_url_search_params_class_id);
    if (jsIsException(obj)) {
        clearSearchParamsEntries(alloc, &data.entries);
        data.entries.deinit(alloc);
        alloc.destroy(data);
        return obj;
    }
    const nt_proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (!jsIsException(nt_proto) && nt_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

@c fn qjs_sp_append(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_url_search_params_class_id) ?? return jsException();
    if (argc < 2) return webidlThrowTypeError(ctx, "Failed to execute 'append' on 'URLSearchParams': 2 arguments required.");
    const data = unsafe { @as(*URLSearchParamsData, @ptrCast(ptr)) };
    const alloc = std.heap.c_allocator;
    const ks = jsValToUsvSlice(ctx, alloc, unsafe { argv[0] }) ?? return jsException();
    const vs_opt = jsValToUsvSlice(ctx, alloc, unsafe { argv[1] });
    if (vs_opt == null) {
        alloc.free(ks);
        return jsException();
    }
    const vs = vs_opt.?;
    data.entries.append(alloc, SearchParamEntry{ name: ks, value: vs }) catch {};
    spSyncToUrl(data);
    return jsUndefined();
}

@c fn qjs_sp_delete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_url_search_params_class_id) ?? return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'delete' on 'URLSearchParams': 1 argument required.");
    const data = unsafe { @as(*URLSearchParamsData, @ptrCast(ptr)) };
    const alloc = std.heap.c_allocator;
    const ks = jsValToUsvSlice(ctx, alloc, unsafe { argv[0] }) ?? return jsException();
    defer alloc.free(ks);

    let has_val = false;
    let vs: []u8 = dupSlice(alloc, "");
    defer freeSlice(alloc, vs);
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] })) {
        has_val = true;
        freeSlice(alloc, vs);
        vs = jsValToUsvSlice(ctx, alloc, unsafe { argv[1] }) ?? return jsException();
    }

    let write_idx: usize = 0;
    let read_idx: usize = 0;
    while (read_idx < data.entries.items.len) : (read_idx += 1) {
        const entry = data.entries.items[read_idx];
        const match_key = std.mem.eql(u8, entry.name, ks);
        const match_val = !has_val || std.mem.eql(u8, entry.value, vs);
        if (match_key && match_val) {
            freeSlice(alloc, entry.name);
            freeSlice(alloc, entry.value);
        } else {
            data.entries.items[write_idx] = entry;
            write_idx += 1;
        }
    }
    data.entries.items.len = write_idx;
    spSyncToUrl(data);
    return jsUndefined();
}

@c fn qjs_sp_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_url_search_params_class_id) ?? return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'get' on 'URLSearchParams': 1 argument required.");
    const data = unsafe { @as(*URLSearchParamsData, @ptrCast(ptr)) };
    const alloc = std.heap.c_allocator;
    const ks = jsValToUsvSlice(ctx, alloc, unsafe { argv[0] }) ?? return jsException();
    defer alloc.free(ks);

    for (entry of data.entries.items) {
        if (std.mem.eql(u8, entry.name, ks)) {
            return jsNewString(ctx, entry.value);
        }
    }
    return jsNull();
}

@c fn qjs_sp_get_all(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_url_search_params_class_id) ?? return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'getAll' on 'URLSearchParams': 1 argument required.");
    const data = unsafe { @as(*URLSearchParamsData, @ptrCast(ptr)) };
    const alloc = std.heap.c_allocator;
    const ks = jsValToUsvSlice(ctx, alloc, unsafe { argv[0] }) ?? return jsException();
    defer alloc.free(ks);

    const arr = JS_NewArray(ctx);
    let out_idx: u32 = 0;
    for (entry of data.entries.items) {
        if (std.mem.eql(u8, entry.name, ks)) {
            * = JS_SetPropertyUint32(ctx, arr, out_idx, jsNewString(ctx, entry.value));
            out_idx += 1;
        }
    }
    return arr;
}

@c fn qjs_sp_has(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_url_search_params_class_id) ?? return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'has' on 'URLSearchParams': 1 argument required.");
    const data = unsafe { @as(*URLSearchParamsData, @ptrCast(ptr)) };
    const alloc = std.heap.c_allocator;
    const ks = jsValToUsvSlice(ctx, alloc, unsafe { argv[0] }) ?? return jsException();
    defer alloc.free(ks);

    let has_val = false;
    let vs: []u8 = dupSlice(alloc, "");
    defer freeSlice(alloc, vs);
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] })) {
        has_val = true;
        freeSlice(alloc, vs);
        vs = jsValToUsvSlice(ctx, alloc, unsafe { argv[1] }) ?? return jsException();
    }

    for (entry of data.entries.items) {
        if (std.mem.eql(u8, entry.name, ks) && (!has_val || std.mem.eql(u8, entry.value, vs))) {
            return jsBool(true);
        }
    }
    return jsBool(false);
}

@c fn qjs_sp_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_url_search_params_class_id) ?? return jsException();
    if (argc < 2) return webidlThrowTypeError(ctx, "Failed to execute 'set' on 'URLSearchParams': 2 arguments required.");
    const data = unsafe { @as(*URLSearchParamsData, @ptrCast(ptr)) };
    const alloc = std.heap.c_allocator;
    const ks = jsValToUsvSlice(ctx, alloc, unsafe { argv[0] }) ?? return jsException();
    const vs_opt = jsValToUsvSlice(ctx, alloc, unsafe { argv[1] });
    if (vs_opt == null) {
        alloc.free(ks);
        return jsException();
    }
    const vs = vs_opt.?;

    let found = false;
    let write_idx: usize = 0;
    let read_idx: usize = 0;
    while (read_idx < data.entries.items.len) : (read_idx += 1) {
        let entry = data.entries.items[read_idx];
        if (std.mem.eql(u8, entry.name, ks)) {
            if (!found) {
                freeSlice(alloc, entry.value);
                entry.value = vs;
                data.entries.items[write_idx] = entry;
                write_idx += 1;
                found = true;
            } else {
                freeSlice(alloc, entry.name);
                freeSlice(alloc, entry.value);
            }
        } else {
            data.entries.items[write_idx] = entry;
            write_idx += 1;
        }
    }
    data.entries.items.len = write_idx;
    if (!found) {
        data.entries.append(alloc, SearchParamEntry{ name: ks, value: vs }) catch {};
    } else {
        alloc.free(ks);
    }
    spSyncToUrl(data);
    return jsUndefined();
}

@c fn qjs_sp_sort(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_url_search_params_class_id) ?? return jsException();
    const data = unsafe { @as(*URLSearchParamsData, @ptrCast(ptr)) };
    // Stable insertion sort by UTF-16 code unit order
    let items = data.entries.items;
    let i: usize = 1;
    while (i < items.len) : (i += 1) {
        const key = items[i];
        let j: usize = i;
        while (j > 0 && compareUtf16Order(items[j - 1].name, key.name) > 0) : (j -= 1) {
            items[j] = items[j - 1];
        }
        items[j] = key;
    }
    spSyncToUrl(data);
    return jsUndefined();
}

@c fn qjs_sp_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_url_search_params_class_id) ?? return jsException();
    const data = unsafe { @as(*URLSearchParamsData, @ptrCast(ptr)) };
    const alloc = std.heap.c_allocator;
    const ser = serializeSearchParams(alloc, data.entries.items);
    defer alloc.free(ser);
    return jsNewString(ctx, ser);
}

@c fn qjs_sp_get_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_url_search_params_class_id) ?? return jsException();
    const data = unsafe { @as(*URLSearchParamsData, @ptrCast(ptr)) };
    return jsInt(data.entries.items.len as i32);
}

@c fn qjs_sp_for_each(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_url_search_params_class_id) ?? return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'forEach' on 'URLSearchParams': 1 argument required.");
    const cb = unsafe { argv[0] };
    if (!JS_IsFunction(ctx, cb)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'forEach' on 'URLSearchParams': parameter 1 is not of type 'Function'.");
    }
    const this_arg = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const data = unsafe { @as(*URLSearchParamsData, @ptrCast(ptr)) };

    let i: usize = 0;
    while (i < data.entries.items.len) : (i += 1) {
        const entry = data.entries.items[i];
        const v_val = jsNewString(ctx, entry.value);
        const k_val = jsNewString(ctx, entry.name);
        let c_args: [3]JSValue = [v_val, k_val, this_val];
        const res = unsafe { JS_Call(ctx, cb, this_arg, 3, @ptrCast(&c_args)) };
        JS_FreeValue(ctx, v_val);
        JS_FreeValue(ctx, k_val);
        if (jsIsException(res)) return jsException();
        JS_FreeValue(ctx, res);
    }
    return jsUndefined();
}

@c fn qjs_sp_iter_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_url_sp_iter_class_id)) {
        const data = unsafe { @as(*SearchParamsIterData, @ptrCast(ptr)) };
        if (!jsIsUndefined(data.sp_obj)) {
            JS_FreeValueRT(rt, data.sp_obj);
        }
        std.heap.c_allocator.destroy(data);
    }
}

@c fn qjs_sp_iter_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_url_sp_iter_class_id)) {
        const data = unsafe { @as(*SearchParamsIterData, @ptrCast(ptr)) };
        if (!jsIsUndefined(data.sp_obj)) {
            JS_MarkValue(rt, data.sp_obj, mark_func);
        }
    }
}

@c fn qjs_sp_iter_next(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_url_sp_iter_class_id) ?? return jsException();
    const iter_data = unsafe { @as(*SearchParamsIterData, @ptrCast(ptr)) };

    const res_obj = JS_NewObject(ctx);
    let done = true;
    let val = jsUndefined();

    if (sp_ptr := JS_GetOpaque(iter_data.sp_obj, g_url_search_params_class_id)) {
        const sp_data = unsafe { @as(*URLSearchParamsData, @ptrCast(sp_ptr)) };
        if (iter_data.idx < sp_data.entries.items.len) {
            const entry = sp_data.entries.items[iter_data.idx];
            iter_data.idx += 1;
            done = false;
            if (iter_data.kind == 0) {
                val = jsNewString(ctx, entry.name);
            } else if (iter_data.kind == 1) {
                val = jsNewString(ctx, entry.value);
            } else {
                const pair = JS_NewArray(ctx);
                * = JS_SetPropertyUint32(ctx, pair, 0, jsNewString(ctx, entry.name));
                * = JS_SetPropertyUint32(ctx, pair, 1, jsNewString(ctx, entry.value));
                val = pair;
            }
        }
    }

    unsafe {
        * = JS_SetPropertyStr(ctx, res_obj, "value", val);
        * = JS_SetPropertyStr(ctx, res_obj, "done", jsBool(done));
    }
    return res_obj;
}

@c fn qjs_sp_iter_self(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return JS_DupValue(ctx, this_val);
}

fn makeSpIterator(ctx: *JSContext, this_val: JSValue, kind: u8): JSValue {
    * = webidlCheckBrand(ctx, this_val, g_url_search_params_class_id) ?? return jsException();
    const alloc = std.heap.c_allocator;
    let iter_data = alloc.create(SearchParamsIterData) catch return jsException();
    iter_data.* = SearchParamsIterData{
        kind: kind,
        idx: 0,
        sp_obj: JS_DupValue(ctx, this_val),
    };
    const obj = JS_NewObjectClass(ctx, g_url_sp_iter_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, iter_data.sp_obj);
        alloc.destroy(iter_data);
        return obj;
    }
    * = JS_SetOpaque(obj, unsafe { @ptrCast(iter_data) });
    return obj;
}

@c fn qjs_sp_keys(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return makeSpIterator(ctx, this_val, 0);
}

@c fn qjs_sp_values(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return makeSpIterator(ctx, this_val, 1);
}

@c fn qjs_sp_entries(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return makeSpIterator(ctx, this_val, 2);
}

// ---------------------------------------------------------------------------
// Registration
// ---------------------------------------------------------------------------

pub fn registerURLClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // 1. URLSearchParamsIterator
    if (g_url_sp_iter_class_id == 0) * = JS_NewClassID(rt, &g_url_sp_iter_class_id);
    let iter_def = JSClassDef{
        class_name: "URLSearchParams Iterator",
        finalizer: qjs_sp_iter_finalizer,
        gc_mark: qjs_sp_iter_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_url_sp_iter_class_id, &iter_def);
    webidlRegisterDescriptor(g_url_sp_iter_class_id, 0, "URLSearchParams Iterator");
    const iter_proto = JS_NewObject(ctx);
    const iter_atom = getSymbolIteratorAtom(ctx);
    if (iter_atom != 0) {
        const arr_tmp = JS_NewArray(ctx);
        const arr_iter_fn = JS_GetProperty(ctx, arr_tmp, iter_atom);
        if (JS_IsFunction(ctx, arr_iter_fn)) {
            let no_args: [1]JSValue = [ jsUndefined() ];
            const arr_iter_obj = unsafe { JS_Call(ctx, arr_iter_fn, arr_tmp, 0, @ptrCast(&no_args[0])) };
            if (!jsIsException(arr_iter_obj) && arr_iter_obj.tag == JS_TAG_OBJECT) {
                const arr_iter_proto = JS_GetPrototype(ctx, arr_iter_obj);
                if (arr_iter_proto.tag == JS_TAG_OBJECT) {
                    const es_iter_proto = JS_GetPrototype(ctx, arr_iter_proto);
                    if (es_iter_proto.tag == JS_TAG_OBJECT) {
                        * = JS_SetPrototype(ctx, iter_proto, es_iter_proto);
                    }
                    JS_FreeValue(ctx, es_iter_proto);
                }
                JS_FreeValue(ctx, arr_iter_proto);
            }
            JS_FreeValue(ctx, arr_iter_obj);
        }
        JS_FreeValue(ctx, arr_iter_fn);
        JS_FreeValue(ctx, arr_tmp);
    }
    webidlDefineMethod(ctx, iter_proto, "next", qjs_sp_iter_next, 0);
    if (iter_atom != 0) {
        const self_fn = unsafe { JS_NewCFunction2(ctx, qjs_sp_iter_self, "[Symbol.iterator]", 0, 0, 0) };
        * = JS_DefinePropertyValue(ctx, iter_proto, iter_atom, self_fn, JS_PROP_C_W_E);
    }
    webidlDefineToStringTag(ctx, iter_proto, "URLSearchParams Iterator");
    JS_SetClassProto(ctx, g_url_sp_iter_class_id, iter_proto);

    // 2. URLSearchParams
    if (g_url_search_params_class_id == 0) * = JS_NewClassID(rt, &g_url_search_params_class_id);
    let sp_def = JSClassDef{
        class_name: "URLSearchParams",
        finalizer: qjs_sp_finalizer,
        gc_mark: qjs_sp_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_url_search_params_class_id, &sp_def);
    webidlRegisterDescriptor(g_url_search_params_class_id, 0, "URLSearchParams");
    const sp_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, sp_proto, "append", qjs_sp_append, 2);
    webidlDefineMethod(ctx, sp_proto, "delete", qjs_sp_delete, 1);
    webidlDefineMethod(ctx, sp_proto, "get", qjs_sp_get, 1);
    webidlDefineMethod(ctx, sp_proto, "getAll", qjs_sp_get_all, 1);
    webidlDefineMethod(ctx, sp_proto, "has", qjs_sp_has, 1);
    webidlDefineMethod(ctx, sp_proto, "set", qjs_sp_set, 2);
    webidlDefineMethod(ctx, sp_proto, "sort", qjs_sp_sort, 0);
    webidlDefineMethod(ctx, sp_proto, "toString", qjs_sp_to_string, 0);
    webidlDefineMethod(ctx, sp_proto, "keys", qjs_sp_keys, 0);
    webidlDefineMethod(ctx, sp_proto, "values", qjs_sp_values, 0);
    webidlDefineMethod(ctx, sp_proto, "entries", qjs_sp_entries, 0);
    webidlDefineMethod(ctx, sp_proto, "forEach", qjs_sp_for_each, 1);
    webidlDefineGetterSetter(ctx, sp_proto, "size", qjs_sp_get_size, null);
    if (iter_atom != 0) {
        const entries_fn = unsafe { JS_GetPropertyStr(ctx, sp_proto, "entries") };
        * = JS_DefinePropertyValue(ctx, sp_proto, iter_atom, entries_fn, JS_PROP_CONFIGURABLE | 2);
        JS_FreeAtom(ctx, iter_atom);
    }
    webidlDefineToStringTag(ctx, sp_proto, "URLSearchParams");
    JS_SetClassProto(ctx, g_url_search_params_class_id, JS_DupValue(ctx, sp_proto));
    const sp_ctor = unsafe { JS_NewCFunction2(ctx, qjs_sp_ctor, "URLSearchParams", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, sp_ctor, sp_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "URLSearchParams", sp_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, sp_proto);

    // 3. URL
    if (g_url_class_id == 0) * = JS_NewClassID(rt, &g_url_class_id);
    let url_def = JSClassDef{
        class_name: "URL",
        finalizer: qjs_url_finalizer,
        gc_mark: qjs_url_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_url_class_id, &url_def);
    webidlRegisterDescriptor(g_url_class_id, 0, "URL");
    const url_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, url_proto, "href", qjs_url_get_href, qjs_url_set_href);
    webidlDefineGetterSetter(ctx, url_proto, "origin", qjs_url_get_origin, null);
    webidlDefineGetterSetter(ctx, url_proto, "protocol", qjs_url_get_protocol, qjs_url_set_protocol);
    webidlDefineGetterSetter(ctx, url_proto, "username", qjs_url_get_username, qjs_url_set_username);
    webidlDefineGetterSetter(ctx, url_proto, "password", qjs_url_get_password, qjs_url_set_password);
    webidlDefineGetterSetter(ctx, url_proto, "host", qjs_url_get_host, qjs_url_set_host);
    webidlDefineGetterSetter(ctx, url_proto, "hostname", qjs_url_get_hostname, qjs_url_set_hostname);
    webidlDefineGetterSetter(ctx, url_proto, "port", qjs_url_get_port, qjs_url_set_port);
    webidlDefineGetterSetter(ctx, url_proto, "pathname", qjs_url_get_pathname, qjs_url_set_pathname);
    webidlDefineGetterSetter(ctx, url_proto, "search", qjs_url_get_search, qjs_url_set_search);
    webidlDefineGetterSetter(ctx, url_proto, "hash", qjs_url_get_hash, qjs_url_set_hash);
    webidlDefineGetterSetter(ctx, url_proto, "searchParams", qjs_url_get_search_params, null);
    webidlDefineMethod(ctx, url_proto, "toString", qjs_url_to_string, 0);
    webidlDefineMethod(ctx, url_proto, "toJSON", qjs_url_to_string, 0);
    webidlDefineToStringTag(ctx, url_proto, "URL");
    JS_SetClassProto(ctx, g_url_class_id, JS_DupValue(ctx, url_proto));
    const url_ctor = unsafe { JS_NewCFunction2(ctx, qjs_url_ctor, "URL", 1, JS_CFUNC_constructor, 0) };
    webidlDefineMethod(ctx, url_ctor, "canParse", qjs_url_can_parse, 1);
    webidlDefineMethod(ctx, url_ctor, "parse", qjs_url_parse, 1);
    * = JS_SetConstructor(ctx, url_ctor, url_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "URL", JS_DupValue(ctx, url_ctor), JS_PROP_C_W_E); }
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "webkitURL", url_ctor, JS_PROP_CONFIGURABLE | 2); }
    JS_FreeValue(ctx, url_proto);
}

pub fn urlExtractParts(
    alloc: std.mem.Allocator,
    input: []const u8,
    base: ([]const u8)?,
    out_href: (*std.ArrayListUnmanaged(u8))?,
    out_origin: (*std.ArrayListUnmanaged(u8))?,
    out_proto: (*std.ArrayListUnmanaged(u8))?,
    out_path: (*std.ArrayListUnmanaged(u8))?,
    out_search: (*std.ArrayListUnmanaged(u8))?,
    out_hash: (*std.ArrayListUnmanaged(u8))?,
): bool {
    let base_parsed_owned = ParsedURL{
        protocol: dupSlice(alloc, ""),
        username: dupSlice(alloc, ""),
        password: dupSlice(alloc, ""),
        host: dupSlice(alloc, ""),
        hostname: dupSlice(alloc, ""),
        port: dupSlice(alloc, ""),
        pathname: dupSlice(alloc, ""),
        search: dupSlice(alloc, ""),
        hash: dupSlice(alloc, ""),
        origin: dupSlice(alloc, ""),
        href: dupSlice(alloc, ""),
    };
    defer freeParsedURL(alloc, &base_parsed_owned);
    let base_ptr: (*const ParsedURL)? = null;

    if (b := base) {
        if (bp := parseUrlString(alloc, b, null)) {
            freeParsedURL(alloc, &base_parsed_owned);
            base_parsed_owned = bp;
            base_ptr = &base_parsed_owned;
        } else {
            return false;
        }
    }

    const parsed_opt = parseUrlString(alloc, input, base_ptr);
    if (parsed_opt == null) return false;
    let parsed = parsed_opt.?;
    defer freeParsedURL(alloc, &parsed);

    if (oh := out_href) {
        oh.clearRetainingCapacity();
        oh.appendSlice(alloc, parsed.href) catch return false;
    }
    if (oo := out_origin) {
        oo.clearRetainingCapacity();
        oo.appendSlice(alloc, parsed.origin) catch return false;
    }
    if (op := out_proto) {
        op.clearRetainingCapacity();
        op.appendSlice(alloc, parsed.protocol) catch return false;
    }
    if (opa := out_path) {
        opa.clearRetainingCapacity();
        opa.appendSlice(alloc, parsed.pathname) catch return false;
    }
    if (os := out_search) {
        os.clearRetainingCapacity();
        if (parsed.search.len > 1) {
            os.appendSlice(alloc, parsed.search) catch return false;
        }
    }
    if (oha := out_hash) {
        oha.clearRetainingCapacity();
        if (parsed.hash.len > 1) {
            oha.appendSlice(alloc, parsed.hash) catch return false;
        }
    }
    return true;
}
