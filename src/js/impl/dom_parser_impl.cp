// src/js/impl/dom_parser_impl.cp
// Native CP implementation for DOMParser, XMLSerializer, HTML/XML serialization,
// entity unescaping, and XML/SVG document parsing.

import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_BOOL,
    JS_TAG_NULL,
    JS_TAG_UNDEFINED,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_SetClassProto,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_IsArray,
    JS_IsFunction,
    JS_PROP_C_W_E,
    jsInt,
    jsBool,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
    jsNewString,
    jsToBool,
} from "../qjs_engine.cp";
import {
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlRequireArgc,
    webidlDefineMethod,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

pub let g_domparser_class_id: u32 = 0;
pub let g_xmlserializer_class_id: u32 = 0;

struct DomParserData {
    dummy: u8,
}

struct XmlSerializerData {
    dummy: u8,
}

struct DoctypeInfo {
    name: []u8,
    public_id: []u8,
    system_id: []u8,
}

struct NsEntry {
    prefix: []u8,
    uri: []u8,
    is_null: bool,
}

struct NsScope {
    entries: std.ArrayListUnmanaged(NsEntry),
}

struct ParsedAttr {
    name: []const u8,
    val: []u8,
}

struct XmlEntityDef {
    name: []u8,
    val: []u8,
}

fn isXmlNameStart(c: u8): bool {
    return isAsciiAlpha(c) || c == '_' || c >= 0x80;
}

fn isValidXmlQName(name: []const u8): bool {
    if (name.len == 0) return false;
    if (!isXmlNameStart(name[0])) return false;
    let seen_colon = false;
    let i: usize = 0;
    while (i < name.len) : (i += 1) {
        const c = name[i];
        if (c == ':') {
            if (seen_colon) return false;
            if (i + 1 >= name.len) return false;
            if (!isXmlNameStart(name[i + 1])) return false;
            seen_colon = true;
        } else if (!isXmlNameChar(c)) {
            return false;
        }
    }
    return true;
}

fn isValidXmlCharBytes(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) {
        const b = s[i];
        if (b < 0x80) {
            if (b < 0x20 && b != 0x09 && b != 0x0A && b != 0x0D) return false;
            i += 1;
        } else if (b >= 0xC2 && b <= 0xDF && i + 1 < s.len) {
            i += 2;
        } else if (b >= 0xE0 && b <= 0xEF && i + 2 < s.len) {
            const b1 = s[i + 1];
            const b2 = s[i + 2];
            // Reject U+FFFE (EF BF BE) and U+FFFF (EF BF BF)
            if (b == 0xEF && b1 == 0xBF && (b2 == 0xBE || b2 == 0xBF)) return false;
            i += 3;
        } else if (b >= 0xF0 && b <= 0xF4 && i + 3 < s.len) {
            i += 4;
        } else {
            i += 1;
        }
    }
    return true;
}

fn nsScopeFindPrefixForUri(scope: *const NsScope, uri: []const u8): ([]const u8)? {
    let i = scope.entries.items.len;
    while (i > 0) {
        i -= 1;
        const e = scope.entries.items[i];
        if (!e.is_null && e.prefix.len > 0 && std.mem.eql(u8, e.uri, uri)) {
            return e.prefix;
        }
    }
    return null;
}

fn nsScopeAddPrefixMapping(alloc: std.mem.Allocator, scope: *NsScope, prefix: []const u8, uri: []const u8): !void {
    try scope.entries.append(alloc, NsEntry {
        prefix: try alloc.dupe(u8, prefix),
        uri: try alloc.dupe(u8, uri),
        is_null: false,
    });
}

fn jsIsObject(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn jsIsString(v: JSValue): bool {
    return v.tag == JS_TAG_STRING;
}

fn isSupportedMimeType(mime_lower: []const u8): bool {
    if (std.mem.eql(u8, mime_lower, "text/html")) return true;
    if (std.mem.eql(u8, mime_lower, "text/xml")) return true;
    if (std.mem.eql(u8, mime_lower, "application/xml")) return true;
    if (std.mem.eql(u8, mime_lower, "application/xhtml+xml")) return true;
    if (std.mem.eql(u8, mime_lower, "image/svg+xml")) return true;
    return false;
}

fn isHtmlVoidTag(tag_lower: []const u8): bool {
    if (std.mem.eql(u8, tag_lower, "area")) return true;
    if (std.mem.eql(u8, tag_lower, "base")) return true;
    if (std.mem.eql(u8, tag_lower, "br")) return true;
    if (std.mem.eql(u8, tag_lower, "col")) return true;
    if (std.mem.eql(u8, tag_lower, "embed")) return true;
    if (std.mem.eql(u8, tag_lower, "frame")) return true;
    if (std.mem.eql(u8, tag_lower, "hr")) return true;
    if (std.mem.eql(u8, tag_lower, "img")) return true;
    if (std.mem.eql(u8, tag_lower, "input")) return true;
    if (std.mem.eql(u8, tag_lower, "link")) return true;
    if (std.mem.eql(u8, tag_lower, "meta")) return true;
    if (std.mem.eql(u8, tag_lower, "param")) return true;
    if (std.mem.eql(u8, tag_lower, "source")) return true;
    if (std.mem.eql(u8, tag_lower, "track")) return true;
    if (std.mem.eql(u8, tag_lower, "wbr")) return true;
    return false;
}

fn isHtmlRawTextTag(tag_lower: []const u8): bool {
    if (std.mem.eql(u8, tag_lower, "script")) return true;
    if (std.mem.eql(u8, tag_lower, "style")) return true;
    if (std.mem.eql(u8, tag_lower, "xmp")) return true;
    if (std.mem.eql(u8, tag_lower, "iframe")) return true;
    if (std.mem.eql(u8, tag_lower, "noembed")) return true;
    if (std.mem.eql(u8, tag_lower, "noframes")) return true;
    if (std.mem.eql(u8, tag_lower, "plaintext")) return true;
    if (std.mem.eql(u8, tag_lower, "noscript")) return true;
    return false;
}

fn isAsciiAlpha(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

fn isAsciiDigit(c: u8): bool {
    return c >= '0' && c <= '9';
}

fn isAsciiAlnum(c: u8): bool {
    return isAsciiAlpha(c) || isAsciiDigit(c);
}

fn isAsciiHex(c: u8): bool {
    return isAsciiDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

fn isAsciiWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0C || c == 0x0B;
}

fn isXmlNameChar(c: u8): bool {
    return isAsciiAlnum(c) || c == '_' || c == ':' || c == '-';
}

fn asciiToLower(c: u8): u8 {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

fn eqlIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (asciiToLower(a[i]) != asciiToLower(b[i])) return false;
    }
    return true;
}

fn toLowerAlloc(alloc: std.mem.Allocator, s: []const u8): ![]u8 {
    let out = try alloc.alloc(u8, s.len);
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = asciiToLower(s[i]);
    }
    return out;
}

fn jsValToOwnedSlice(ctx: *const JSContext, alloc: std.mem.Allocator, val: JSValue): ![]u8 {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return error.JsStringError;
    defer JS_FreeCString(ctx, ptr);
    const src = unsafe { ptr.?[0..len] };
    const copy = try alloc.alloc(u8, src.len);
    std.mem.copyForwards(u8, copy, src);
    return copy;
}

fn getPropInt(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, fallback: i32): i32 {
    const v = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, v);
    if (v.tag == JS_TAG_INT) {
        return @as(i32, @bitCast(@as(u32, @truncate(v.u.uint64))));
    }
    return fallback;
}

fn getPropOwnedStr(ctx: *JSContext, alloc: std.mem.Allocator, obj: JSValue, name: [*:0]const u8): ([]u8)? {
    const v = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return null;
    return jsValToOwnedSlice(ctx, alloc, v) catch return null;
}

fn hasOwnProp(ctx: *JSContext, obj: JSValue, prop_name: []const u8): bool {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const obj_ctor = JS_GetPropertyStr(ctx, global, "Object");
    defer JS_FreeValue(ctx, obj_ctor);
    if (!jsIsObject(obj_ctor)) return false;
    const has_own_fn = JS_GetPropertyStr(ctx, obj_ctor, "hasOwn");
    defer JS_FreeValue(ctx, has_own_fn);
    if (!JS_IsFunction(ctx, has_own_fn)) return false;
    const pname = jsNewString(ctx, prop_name);
    defer JS_FreeValue(ctx, pname);
    let args: [2]JSValue = [obj, pname];
    const res = JS_Call(ctx, has_own_fn, obj_ctor, 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) return false;
    return jsToBool(ctx, res);
}

fn appendUtf8FromCodeUnit(out: *std.ArrayListUnmanaged(u8), alloc: std.mem.Allocator, code_u16: u16): !void {
    const cp: u32 = @as(u32, code_u16);
    if (cp <= 0x7F) {
        try out.append(alloc, @as(u8, @truncate(cp)));
    } else if (cp <= 0x7FF) {
        try out.append(alloc, @as(u8, @truncate(0xC0 | (cp >> 6))));
        try out.append(alloc, @as(u8, @truncate(0x80 | (cp & 0x3F))));
    } else {
        try out.append(alloc, @as(u8, @truncate(0xE0 | (cp >> 12))));
        try out.append(alloc, @as(u8, @truncate(0x80 | ((cp >> 6) & 0x3F))));
        try out.append(alloc, @as(u8, @truncate(0x80 | (cp & 0x3F))));
    }
}

fn unescapeEntitiesAlloc(alloc: std.mem.Allocator, input: []const u8): ![]u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    errdefer out.deinit(alloc);

    let i: usize = 0;
    while (i < input.len) {
        if (input[i] != '&') {
            try out.append(alloc, input[i]);
            i += 1;
            continue;
        }
        // Check &([a-zA-Z0-9]+|#[0-9]+|#x[0-9a-fA-F]+);
        let j = i + 1;
        let matched = false;
        let semi: usize = 0;
        if (j < input.len && input[j] == '#') {
            j += 1;
            if (j < input.len && (input[j] == 'x' || input[j] == 'X')) {
                j += 1;
                const hex_start = j;
                while (j < input.len && isAsciiHex(input[j])) : (j += 1) {}
                if (j > hex_start && j < input.len && input[j] == ';') {
                    matched = true;
                    semi = j;
                }
            } else {
                const dec_start = j;
                while (j < input.len && isAsciiDigit(input[j])) : (j += 1) {}
                if (j > dec_start && j < input.len && input[j] == ';') {
                    matched = true;
                    semi = j;
                }
            }
        } else {
            const name_start = j;
            while (j < input.len && isAsciiAlnum(input[j])) : (j += 1) {}
            if (j > name_start && j < input.len && input[j] == ';') {
                matched = true;
                semi = j;
            }
        }

        if (!matched) {
            try out.append(alloc, '&');
            i += 1;
            continue;
        }

        const ent = input[i + 1 .. semi];
        if (std.mem.eql(u8, ent, "amp")) {
            try out.append(alloc, '&');
        } else if (std.mem.eql(u8, ent, "lt")) {
            try out.append(alloc, '<');
        } else if (std.mem.eql(u8, ent, "gt")) {
            try out.append(alloc, '>');
        } else if (std.mem.eql(u8, ent, "quot")) {
            try out.append(alloc, '"');
        } else if (std.mem.eql(u8, ent, "apos")) {
            try out.append(alloc, '\'');
        } else if (ent.len >= 3 && ent[0] == '#' && (ent[1] == 'x' || ent[1] == 'X')) {
            let val: u32 = 0;
            let k: usize = 2;
            while (k < ent.len) : (k += 1) {
                const ch = ent[k];
                const d: u32 = if (ch >= '0' && ch <= '9')
                    @as(u32, ch - '0')
                else if (ch >= 'a' && ch <= 'f')
                    @as(u32, ch - 'a' + 10)
                else
                    @as(u32, ch - 'A' + 10);
                val = (val *% 16) +% d;
            }
            try appendUtf8FromCodeUnit(&out, alloc, @as(u16, @truncate(val)));
        } else if (ent.len >= 2 && ent[0] == '#') {
            let val: u32 = 0;
            let k: usize = 1;
            while (k < ent.len) : (k += 1) {
                val = (val *% 10) +% @as(u32, ent[k] - '0');
            }
            try appendUtf8FromCodeUnit(&out, alloc, @as(u16, @truncate(val)));
        } else {
            try out.appendSlice(alloc, input[i .. semi + 1]);
        }
        i = semi + 1;
    }

    return out.toOwnedSlice(alloc);
}

fn appendEscapedHtmlText(out: *std.ArrayListUnmanaged(u8), alloc: std.mem.Allocator, s: []const u8): !void {
    let i: usize = 0;
    while (i < s.len) {
        const b = s[i];
        if (b == '&') {
            try out.appendSlice(alloc, "&amp;");
            i += 1;
        } else if (b == '<') {
            try out.appendSlice(alloc, "&lt;");
            i += 1;
        } else if (b == '>') {
            try out.appendSlice(alloc, "&gt;");
            i += 1;
        } else if (b == 0xC2 && i + 1 < s.len && s[i + 1] == 0xA0) {
            try out.appendSlice(alloc, "&nbsp;");
            i += 2;
        } else {
            try out.append(alloc, b);
            i += 1;
        }
    }
}

fn appendEscapedHtmlAttr(out: *std.ArrayListUnmanaged(u8), alloc: std.mem.Allocator, s: []const u8): !void {
    let i: usize = 0;
    while (i < s.len) {
        const b = s[i];
        if (b == '&') {
            try out.appendSlice(alloc, "&amp;");
            i += 1;
        } else if (b == '"') {
            try out.appendSlice(alloc, "&quot;");
            i += 1;
        } else if (b == 0xC2 && i + 1 < s.len && s[i + 1] == 0xA0) {
            try out.appendSlice(alloc, "&nbsp;");
            i += 2;
        } else {
            try out.append(alloc, b);
            i += 1;
        }
    }
}

fn appendEscapedXmlText(out: *std.ArrayListUnmanaged(u8), alloc: std.mem.Allocator, s: []const u8): !void {
    for (b of s) {
        if (b == '&') {
            try out.appendSlice(alloc, "&amp;");
        } else if (b == '<') {
            try out.appendSlice(alloc, "&lt;");
        } else if (b == '>') {
            try out.appendSlice(alloc, "&gt;");
        } else {
            try out.append(alloc, b);
        }
    }
}

fn appendEscapedXmlAttr(out: *std.ArrayListUnmanaged(u8), alloc: std.mem.Allocator, s: []const u8): !void {
    for (b of s) {
        if (b == '&') {
            try out.appendSlice(alloc, "&amp;");
        } else if (b == '"') {
            try out.appendSlice(alloc, "&quot;");
        } else if (b == '<') {
            try out.appendSlice(alloc, "&lt;");
        } else if (b == '>') {
            try out.appendSlice(alloc, "&gt;");
        } else if (b == '\t') {
            try out.appendSlice(alloc, "&#9;");
        } else if (b == '\n') {
            try out.appendSlice(alloc, "&#10;");
        } else if (b == '\r') {
            try out.appendSlice(alloc, "&#13;");
        } else {
            try out.append(alloc, b);
        }
    }
}

fn appendEscapedXmlNs(out: *std.ArrayListUnmanaged(u8), alloc: std.mem.Allocator, s: []const u8): !void {
    for (b of s) {
        if (b == '&') {
            try out.appendSlice(alloc, "&amp;");
        } else if (b == '"') {
            try out.appendSlice(alloc, "&quot;");
        } else if (b == '<') {
            try out.appendSlice(alloc, "&lt;");
        } else if (b == '>') {
            try out.appendSlice(alloc, "&gt;");
        } else {
            try out.append(alloc, b);
        }
    }
}

fn getNodeDataOrTextContent(ctx: *JSContext, alloc: std.mem.Allocator, node: JSValue): ![]u8 {
    const data_val = JS_GetPropertyStr(ctx, node, "data");
    defer JS_FreeValue(ctx, data_val);
    if (!jsIsUndefined(data_val)) {
        return jsValToOwnedSlice(ctx, alloc, data_val);
    }
    const tc_val = JS_GetPropertyStr(ctx, node, "textContent");
    defer JS_FreeValue(ctx, tc_val);
    if (!jsIsUndefined(tc_val) && !jsIsNull(tc_val)) {
        return jsValToOwnedSlice(ctx, alloc, tc_val);
    }
    return alloc.alloc(u8, 0);
}

fn serializeXmlDoctypeToBuf(ctx: *JSContext, alloc: std.mem.Allocator, dt: JSValue, out: *std.ArrayListUnmanaged(u8)): !void {
    if (!jsIsObject(dt)) return;
    const name_val = JS_GetPropertyStr(ctx, dt, "name");
    defer JS_FreeValue(ctx, name_val);
    if (jsIsUndefined(name_val) || jsIsNull(name_val)) return;
    const name_s = jsValToOwnedSlice(ctx, alloc, name_val) catch return;
    defer alloc.free(name_s);
    if (name_s.len == 0) return;

    try out.appendSlice(alloc, "<!DOCTYPE ");
    try out.appendSlice(alloc, name_s);

    const pub_val = JS_GetPropertyStr(ctx, dt, "publicId");
    defer JS_FreeValue(ctx, pub_val);
    const pub_truthy = !jsIsUndefined(pub_val) && !jsIsNull(pub_val) && jsToBool(ctx, pub_val);
    const sys_val = JS_GetPropertyStr(ctx, dt, "systemId");
    defer JS_FreeValue(ctx, sys_val);

    if (pub_truthy) {
        const pub_s = jsValToOwnedSlice(ctx, alloc, pub_val) catch return;
        defer alloc.free(pub_s);
        try out.appendSlice(alloc, " PUBLIC \"");
        try out.appendSlice(alloc, pub_s);
        try out.append(alloc, '"');
        if (!jsIsUndefined(sys_val) && !jsIsNull(sys_val) && jsToBool(ctx, sys_val)) {
            const sys_s = jsValToOwnedSlice(ctx, alloc, sys_val) catch return;
            defer alloc.free(sys_s);
            try out.appendSlice(alloc, " \"");
            try out.appendSlice(alloc, sys_s);
            try out.append(alloc, '"');
        }
    } else if (!jsIsUndefined(sys_val) && !jsIsNull(sys_val) && jsToBool(ctx, sys_val)) {
        const sys_s = jsValToOwnedSlice(ctx, alloc, sys_val) catch return;
        defer alloc.free(sys_s);
        try out.appendSlice(alloc, " SYSTEM \"");
        try out.appendSlice(alloc, sys_s);
        try out.append(alloc, '"');
    }
    try out.append(alloc, '>');
}

fn getChildListForNode(ctx: *JSContext, node: JSValue, check_underscore: bool): JSValue {
    const cn = JS_GetPropertyStr(ctx, node, "childNodes");
    if (jsIsObject(cn) && jsToBool(ctx, cn)) return cn;
    JS_FreeValue(ctx, cn);
    if (check_underscore) {
        const ch = JS_GetPropertyStr(ctx, node, "_children");
        if (jsIsObject(ch) && jsToBool(ctx, ch)) return ch;
        JS_FreeValue(ctx, ch);
    }
    return JS_NewArray(ctx);
}

fn getArrayLength(ctx: *JSContext, arr: JSValue): u32 {
    if (!jsIsObject(arr)) return 0;
    const len_val = JS_GetPropertyStr(ctx, arr, "length");
    defer JS_FreeValue(ctx, len_val);
    if (len_val.tag == JS_TAG_INT) {
        const n = @as(i32, @bitCast(@as(u32, @truncate(len_val.u.uint64))));
        if (n > 0) return @as(u32, @intCast(n));
    }
    return 0;
}

fn serializeHtmlAttrs(ctx: *JSContext, alloc: std.mem.Allocator, node: JSValue, out: *std.ArrayListUnmanaged(u8)): !void {
    const attrs_map = JS_GetPropertyStr(ctx, node, "_attrs");
    defer JS_FreeValue(ctx, attrs_map);
    if (jsIsObject(attrs_map)) {
        const entries_fn = JS_GetPropertyStr(ctx, attrs_map, "entries");
        defer JS_FreeValue(ctx, entries_fn);
        if (JS_IsFunction(ctx, entries_fn)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const iter = JS_Call(ctx, entries_fn, attrs_map, 0, unsafe { @ptrCast(&dummy[0]) });
            defer JS_FreeValue(ctx, iter);
            if (jsIsObject(iter)) {
                const next_fn = JS_GetPropertyStr(ctx, iter, "next");
                defer JS_FreeValue(ctx, next_fn);
                const attr_cases = JS_GetPropertyStr(ctx, node, "_attrCases");
                defer JS_FreeValue(ctx, attr_cases);
                const cases_get_fn = if (jsIsObject(attr_cases)) JS_GetPropertyStr(ctx, attr_cases, "get") else jsUndefined();
                defer JS_FreeValue(ctx, cases_get_fn);

                while (JS_IsFunction(ctx, next_fn)) {
                    const step = JS_Call(ctx, next_fn, iter, 0, unsafe { @ptrCast(&dummy[0]) });
                    defer JS_FreeValue(ctx, step);
                    if (!jsIsObject(step)) break;
                    const done_val = JS_GetPropertyStr(ctx, step, "done");
                    defer JS_FreeValue(ctx, done_val);
                    if (jsToBool(ctx, done_val)) break;

                    const pair = JS_GetPropertyStr(ctx, step, "value");
                    defer JS_FreeValue(ctx, pair);
                    if (!jsIsObject(pair)) continue;

                    const key_val = JS_GetPropertyUint32(ctx, pair, 0);
                    defer JS_FreeValue(ctx, key_val);
                    const val_val = JS_GetPropertyUint32(ctx, pair, 1);
                    defer JS_FreeValue(ctx, val_val);

                    let orig_name_val = jsUndefined();
                    if (JS_IsFunction(ctx, cases_get_fn)) {
                        let get_args: [1]JSValue = [key_val];
                        orig_name_val = JS_Call(ctx, cases_get_fn, attr_cases, 1, unsafe { @ptrCast(&get_args[0]) });
                    }
                    defer JS_FreeValue(ctx, orig_name_val);

                    const name_src = if (!jsIsUndefined(orig_name_val) && !jsIsNull(orig_name_val) && jsToBool(ctx, orig_name_val)) orig_name_val else key_val;
                    const name_s = jsValToOwnedSlice(ctx, alloc, name_src) catch continue;
                    defer alloc.free(name_s);
                    const val_s = jsValToOwnedSlice(ctx, alloc, val_val) catch continue;
                    defer alloc.free(val_s);

                    try out.append(alloc, ' ');
                    try out.appendSlice(alloc, name_s);
                    try out.appendSlice(alloc, "=\"");
                    try appendEscapedHtmlAttr(out, alloc, val_s);
                    try out.append(alloc, '"');
                }
                return;
            }
        }
    }

    const attrs = JS_GetPropertyStr(ctx, node, "attributes");
    defer JS_FreeValue(ctx, attrs);
    if (!jsIsObject(attrs)) return;
    const len = getArrayLength(ctx, attrs);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const a = JS_GetPropertyUint32(ctx, attrs, i);
        defer JS_FreeValue(ctx, a);
        if (!jsIsObject(a)) continue;
        const aname = getPropOwnedStr(ctx, alloc, a, "name") ?? continue;
        defer alloc.free(aname);
        const aval_js = JS_GetPropertyStr(ctx, a, "value");
        defer JS_FreeValue(ctx, aval_js);
        const aval = if (!jsIsUndefined(aval_js) && !jsIsNull(aval_js))
            (jsValToOwnedSlice(ctx, alloc, aval_js) catch try alloc.alloc(u8, 0))
        else
            try alloc.alloc(u8, 0);
        defer alloc.free(aval);

        try out.append(alloc, ' ');
        try out.appendSlice(alloc, aname);
        try out.appendSlice(alloc, "=\"");
        try appendEscapedHtmlAttr(out, alloc, aval);
        try out.append(alloc, '"');
    }
}

fn serializeHtmlNodeToBuf(ctx: *JSContext, alloc: std.mem.Allocator, node: JSValue, out: *std.ArrayListUnmanaged(u8)): !void {
    if (!jsIsObject(node)) return;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    if (nt == 3 || nt == 4) {
        const txt = try getNodeDataOrTextContent(ctx, alloc, node);
        defer alloc.free(txt);
        try appendEscapedHtmlText(out, alloc, txt);
        return;
    }
    if (nt == 8) {
        const txt = try getNodeDataOrTextContent(ctx, alloc, node);
        defer alloc.free(txt);
        try out.appendSlice(alloc, "<!--");
        try out.appendSlice(alloc, txt);
        try out.appendSlice(alloc, "-->");
        return;
    }
    if (nt == 10) {
        try serializeXmlDoctypeToBuf(ctx, alloc, node, out);
        return;
    }
    if (nt == 11) {
        const cs = getChildListForNode(ctx, node, true);
        defer JS_FreeValue(ctx, cs);
        const len = getArrayLength(ctx, cs);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const c = JS_GetPropertyUint32(ctx, cs, i);
            defer JS_FreeValue(ctx, c);
            try serializeHtmlNodeToBuf(ctx, alloc, c, out);
        }
        return;
    }
    if (nt == 1) {
        let raw_tag = getPropOwnedStr(ctx, alloc, node, "localName");
        if (raw_tag == null) raw_tag = getPropOwnedStr(ctx, alloc, node, "tagName");
        let tag_s: []u8 = undefined;
        if (rt := raw_tag) {
            defer alloc.free(rt);
            tag_s = try toLowerAlloc(alloc, rt);
        } else {
            tag_s = try alloc.dupe(u8, "div");
        }
        defer alloc.free(tag_s);

        try out.append(alloc, '<');
        try out.appendSlice(alloc, tag_s);
        try serializeHtmlAttrs(ctx, alloc, node, out);
        try out.append(alloc, '>');

        if (isHtmlVoidTag(tag_s)) return;

        let raw_text = isHtmlRawTextTag(tag_s);
        if (raw_text && std.mem.eql(u8, tag_s, "noscript")) {
            const od = JS_GetPropertyStr(ctx, node, "ownerDocument");
            defer JS_FreeValue(ctx, od);
            if (!jsIsObject(od)) {
                raw_text = false;
            } else {
                const it_v = JS_GetPropertyStr(ctx, od, "_isInertTemplateDocument");
                const td_v = JS_GetPropertyStr(ctx, od, "_isTemplateDoc");
                const is_inert = jsToBool(ctx, it_v) || jsToBool(ctx, td_v);
                JS_FreeValue(ctx, it_v);
                JS_FreeValue(ctx, td_v);
                if (is_inert) {
                    raw_text = false;
                } else {
                    const dv = JS_GetPropertyStr(ctx, od, "defaultView");
                    defer JS_FreeValue(ctx, dv);
                    raw_text = !jsIsNull(dv) && !jsIsUndefined(dv);
                }
            }
        }
        let cs = jsUndefined();
        if (std.mem.eql(u8, tag_s, "template")) {
            const content_val = JS_GetPropertyStr(ctx, node, "content");
            defer JS_FreeValue(ctx, content_val);
            const node_ch = JS_GetPropertyStr(ctx, node, "_children");
            defer JS_FreeValue(ctx, node_ch);
            if (jsIsObject(content_val) && getArrayLength(ctx, node_ch) == 0) {
                cs = getChildListForNode(ctx, content_val, true);
            }
        }
        if (jsIsUndefined(cs)) {
            cs = getChildListForNode(ctx, node, true);
        }
        defer JS_FreeValue(ctx, cs);

        const len = getArrayLength(ctx, cs);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const c = JS_GetPropertyUint32(ctx, cs, i);
            defer JS_FreeValue(ctx, c);
            if (raw_text && jsIsObject(c) && getPropInt(ctx, c, "nodeType", 0) == 3) {
                const txt = try getNodeDataOrTextContent(ctx, alloc, c);
                defer alloc.free(txt);
                try out.appendSlice(alloc, txt);
            } else {
                try serializeHtmlNodeToBuf(ctx, alloc, c, out);
            }
        }
        try out.appendSlice(alloc, "</");
        try out.appendSlice(alloc, tag_s);
        try out.append(alloc, '>');
    }
}

fn serializeXmlAttrsEx(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    node: JSValue,
    parent_ns: ([]const u8)?,
    scope: *NsScope,
    gen_idx: *u32,
    out: *std.ArrayListUnmanaged(u8),
): !void {
    const attrs = JS_GetPropertyStr(ctx, node, "attributes");
    defer JS_FreeValue(ctx, attrs);
    if (!jsIsObject(attrs)) return;
    const len = getArrayLength(ctx, attrs);

    // First pass: record any xmlns:prefix declarations on this element into scope
    let has_empty_prefix_ns = false;
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const a = JS_GetPropertyUint32(ctx, attrs, i);
        defer JS_FreeValue(ctx, a);
        if (!jsIsObject(a)) continue;
        const aname = getPropOwnedStr(ctx, alloc, a, "name") ?? continue;
        defer alloc.free(aname);
        if (aname.len > 6 && std.mem.eql(u8, aname[0..6], "xmlns:")) {
            const aval_js = JS_GetPropertyStr(ctx, a, "value");
            defer JS_FreeValue(ctx, aval_js);
            const aval = if (!jsIsUndefined(aval_js) && !jsIsNull(aval_js))
                (jsValToOwnedSlice(ctx, alloc, aval_js) catch try alloc.alloc(u8, 0))
            else
                try alloc.alloc(u8, 0);
            defer alloc.free(aval);
            if (aval.len == 0) has_empty_prefix_ns = true;
            try nsScopeAddPrefixMapping(alloc, scope, aname[6..], aval);
        }
    }

    // Second pass: serialize attributes
    i = 0;
    while (i < len) : (i += 1) {
        const a = JS_GetPropertyUint32(ctx, attrs, i);
        defer JS_FreeValue(ctx, a);
        if (!jsIsObject(a)) continue;
        const aname = getPropOwnedStr(ctx, alloc, a, "name") ?? continue;
        defer alloc.free(aname);

        // Drop raw xmlns="..." attributes: default namespace is handled authoritatively
        // from element's own namespaceURI vs inherited default namespace, except when an
        // element with no inherited default namespace explicitly binds a prefix to "".
        if (std.mem.eql(u8, aname, "xmlns")) {
            if (has_empty_prefix_ns && parent_ns == null) {
                const aval_ns_js = JS_GetPropertyStr(ctx, a, "value");
                defer JS_FreeValue(ctx, aval_ns_js);
                const aval_ns = if (!jsIsUndefined(aval_ns_js) && !jsIsNull(aval_ns_js))
                    (jsValToOwnedSlice(ctx, alloc, aval_ns_js) catch try alloc.alloc(u8, 0))
                else
                    try alloc.alloc(u8, 0);
                defer alloc.free(aval_ns);
                if (aval_ns.len == 0) {
                    try out.appendSlice(alloc, " xmlns=\"\"");
                }
            }
            continue;
        }

        const aval_js = JS_GetPropertyStr(ctx, a, "value");
        defer JS_FreeValue(ctx, aval_js);
        const aval = if (!jsIsUndefined(aval_js) && !jsIsNull(aval_js))
            (jsValToOwnedSlice(ctx, alloc, aval_js) catch try alloc.alloc(u8, 0))
        else
            try alloc.alloc(u8, 0);
        defer alloc.free(aval);

        const ans_val = JS_GetPropertyStr(ctx, a, "namespaceURI");
        defer JS_FreeValue(ctx, ans_val);
        let ans_owned: ([]u8)? = null;
        defer if (ao := ans_owned) alloc.free(ao);
        if (!jsIsUndefined(ans_val) && !jsIsNull(ans_val)) {
            const s = jsValToOwnedSlice(ctx, alloc, ans_val) catch try alloc.alloc(u8, 0);
            if (s.len > 0) {
                ans_owned = s;
            } else {
                alloc.free(s);
            }
        }

        if (ans := ans_owned) {
            if (std.mem.eql(u8, ans, "http://www.w3.org/2000/xmlns/")) {
                try out.append(alloc, ' ');
                try out.appendSlice(alloc, aname);
                try out.appendSlice(alloc, "=\"");
                try appendEscapedXmlAttr(out, alloc, aval);
                try out.append(alloc, '"');
                continue;
            }
            const alocal_opt = getPropOwnedStr(ctx, alloc, a, "localName");
            defer if (al := alocal_opt) alloc.free(al);
            let alocal: []const u8 = aname;
            if (al := alocal_opt) {
                alocal = al;
            } else if (ci := std.mem.indexOfScalar(u8, aname, ':')) {
                alocal = aname[ci + 1 ..];
            }

            if (cand := nsScopeFindPrefixForUri(scope, ans)) {
                try out.append(alloc, ' ');
                try out.appendSlice(alloc, cand);
                try out.append(alloc, ':');
                try out.appendSlice(alloc, alocal);
                try out.appendSlice(alloc, "=\"");
                try appendEscapedXmlAttr(out, alloc, aval);
                try out.append(alloc, '"');
            } else {
                let chosen_p: ([]const u8)? = null;
                let aprefix_owned: ([]u8)? = null;
                defer if (ap := aprefix_owned) alloc.free(ap);
                if (std.mem.eql(u8, ans, "http://www.w3.org/1999/xlink")) {
                    aprefix_owned = getPropOwnedStr(ctx, alloc, a, "prefix");
                    if (ap := aprefix_owned) {
                        if (ap.len > 0 && nsScopeLookup(scope, ap) == null) {
                            chosen_p = ap;
                        }
                    } else if (ci := std.mem.indexOfScalar(u8, aname, ':')) {
                        const ap = aname[0..ci];
                        if (ap.len > 0 && nsScopeLookup(scope, ap) == null) {
                            chosen_p = ap;
                        }
                    }
                }
                if (cp := chosen_p) {
                    try nsScopeAddPrefixMapping(alloc, scope, cp, ans);
                    try out.appendSlice(alloc, " xmlns:");
                    try out.appendSlice(alloc, cp);
                    try out.appendSlice(alloc, "=\"");
                    try appendEscapedXmlNs(out, alloc, ans);
                    try out.append(alloc, '"');
                    try out.append(alloc, ' ');
                    try out.appendSlice(alloc, cp);
                    try out.append(alloc, ':');
                    try out.appendSlice(alloc, alocal);
                    try out.appendSlice(alloc, "=\"");
                    try appendEscapedXmlAttr(out, alloc, aval);
                    try out.append(alloc, '"');
                } else {
                    const idx_num = gen_idx.*;
                    gen_idx.* = idx_num + 1;
                    const gen_p = try std.fmt.allocPrint(alloc, "ns{d}", .{ idx_num });
                    defer alloc.free(gen_p);
                    try nsScopeAddPrefixMapping(alloc, scope, gen_p, ans);
                    try out.appendSlice(alloc, " xmlns:");
                    try out.appendSlice(alloc, gen_p);
                    try out.appendSlice(alloc, "=\"");
                    try appendEscapedXmlNs(out, alloc, ans);
                    try out.append(alloc, '"');
                    try out.append(alloc, ' ');
                    try out.appendSlice(alloc, gen_p);
                    try out.append(alloc, ':');
                    try out.appendSlice(alloc, alocal);
                    try out.appendSlice(alloc, "=\"");
                    try appendEscapedXmlAttr(out, alloc, aval);
                    try out.append(alloc, '"');
                }
            }
            continue;
        }

        try out.append(alloc, ' ');
        try out.appendSlice(alloc, aname);
        try out.appendSlice(alloc, "=\"");
        try appendEscapedXmlAttr(out, alloc, aval);
        try out.append(alloc, '"');
    }
}

fn optStrEql(a: ([]const u8)?, b: ([]const u8)?): bool {
    if (av := a) {
        if (bv := b) {
            return std.mem.eql(u8, av, bv);
        }
        return false;
    }
    return b == null;
}

fn serializeXmlNodeToBuf(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    node: JSValue,
    parent_ns: ([]const u8)?,
    out: *std.ArrayListUnmanaged(u8),
): !bool {
    let init_scope = try nsScopeInitDefault(alloc);
    defer nsScopeDeinit(alloc, &init_scope);
    let gen_idx: u32 = 1;
    return serializeXmlNodeToBufEx(ctx, alloc, node, parent_ns, &init_scope, &gen_idx, false, out);
}

fn serializeXmlNodeToBufEx(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    node: JSValue,
    parent_ns: ([]const u8)?,
    prefix_scope: *const NsScope,
    gen_idx: *u32,
    require_well_formed: bool,
    out: *std.ArrayListUnmanaged(u8),
): !bool {
    if (!jsIsObject(node)) {
        * = webidlThrowTypeError(ctx, "Failed to execute 'serializeToString' on 'XMLSerializer': parameter 1 is not of type 'Node'.");
        return false;
    }
    const nt = getPropInt(ctx, node, "nodeType", 0);
    if (nt == 9) {
        const cs = getChildListForNode(ctx, node, false);
        defer JS_FreeValue(ctx, cs);
        const has_override_dt = hasOwnProp(ctx, node, "_reopenDoctype");
        let body: std.ArrayListUnmanaged(u8) = .empty;
        defer body.deinit(alloc);
        let saw_doctype = false;
        const len = getArrayLength(ctx, cs);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const c = JS_GetPropertyUint32(ctx, cs, i);
            defer JS_FreeValue(ctx, c);
            if (jsIsObject(c) && getPropInt(ctx, c, "nodeType", 0) == 10) {
                if (has_override_dt) continue;
                saw_doctype = true;
            }
            const ok = try serializeXmlNodeToBufEx(ctx, alloc, c, null, prefix_scope, gen_idx, require_well_formed, &body);
            if (!ok) return false;
        }
        if (has_override_dt) {
            const ov = JS_GetPropertyStr(ctx, node, "_reopenDoctype");
            defer JS_FreeValue(ctx, ov);
            if (jsIsObject(ov)) {
                try serializeXmlDoctypeToBuf(ctx, alloc, ov, out);
            }
        } else if (!saw_doctype) {
            const dt = JS_GetPropertyStr(ctx, node, "doctype");
            defer JS_FreeValue(ctx, dt);
            if (jsIsObject(dt)) {
                try serializeXmlDoctypeToBuf(ctx, alloc, dt, out);
            }
        }
        try out.appendSlice(alloc, body.items);
        if (body.items.len == 0 && out.items.len == 0) {
            const doc_el = JS_GetPropertyStr(ctx, node, "documentElement");
            defer JS_FreeValue(ctx, doc_el);
            if (jsIsObject(doc_el)) {
                const ok = try serializeXmlNodeToBufEx(ctx, alloc, doc_el, null, prefix_scope, gen_idx, require_well_formed, out);
                if (!ok) return false;
            }
        }
        return true;
    }
    if (nt == 11) {
        const cs = getChildListForNode(ctx, node, false);
        defer JS_FreeValue(ctx, cs);
        const len = getArrayLength(ctx, cs);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const c = JS_GetPropertyUint32(ctx, cs, i);
            defer JS_FreeValue(ctx, c);
            const ok = try serializeXmlNodeToBufEx(ctx, alloc, c, null, prefix_scope, gen_idx, require_well_formed, out);
            if (!ok) return false;
        }
        return true;
    }
    if (nt == 10) {
        let owner_doc = JS_GetPropertyStr(ctx, node, "ownerDocument");
        if (!jsIsObject(owner_doc)) {
            JS_FreeValue(ctx, owner_doc);
            const global = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, global);
            owner_doc = JS_GetPropertyStr(ctx, global, "document");
        }
        defer JS_FreeValue(ctx, owner_doc);
        if (jsIsObject(owner_doc) && hasOwnProp(ctx, owner_doc, "_reopenDoctype")) {
            const ov = JS_GetPropertyStr(ctx, owner_doc, "_reopenDoctype");
            defer JS_FreeValue(ctx, ov);
            if (jsIsObject(ov)) {
                try serializeXmlDoctypeToBuf(ctx, alloc, ov, out);
            }
            return true;
        }
        try serializeXmlDoctypeToBuf(ctx, alloc, node, out);
        return true;
    }
    if (nt == 3) {
        const txt = try getNodeDataOrTextContent(ctx, alloc, node);
        defer alloc.free(txt);
        if (require_well_formed && !isValidXmlCharBytes(txt)) {
            * = webidlThrowDOMException(ctx, "The text node contains invalid XML characters.", "InvalidStateError");
            return false;
        }
        try appendEscapedXmlText(out, alloc, txt);
        return true;
    }
    if (nt == 4) {
        const txt = try getNodeDataOrTextContent(ctx, alloc, node);
        defer alloc.free(txt);
        if (require_well_formed && (!isValidXmlCharBytes(txt) || std.mem.indexOf(u8, txt, "]]>") != null)) {
            * = webidlThrowDOMException(ctx, "The CDATASection node contains invalid XML characters.", "InvalidStateError");
            return false;
        }
        try out.appendSlice(alloc, "<![CDATA[");
        try out.appendSlice(alloc, txt);
        try out.appendSlice(alloc, "]]>");
        return true;
    }
    if (nt == 8) {
        const txt = try getNodeDataOrTextContent(ctx, alloc, node);
        defer alloc.free(txt);
        if (require_well_formed && (!isValidXmlCharBytes(txt) || std.mem.indexOf(u8, txt, "--") != null || (txt.len > 0 && txt[txt.len - 1] == '-'))) {
            * = webidlThrowDOMException(ctx, "The comment node is not well-formed XML.", "InvalidStateError");
            return false;
        }
        try out.appendSlice(alloc, "<!--");
        try out.appendSlice(alloc, txt);
        try out.appendSlice(alloc, "-->");
        return true;
    }
    if (nt == 7) {
        const tgt = getPropOwnedStr(ctx, alloc, node, "target") ?? try alloc.alloc(u8, 0);
        defer alloc.free(tgt);
        const dat = getPropOwnedStr(ctx, alloc, node, "data") ?? try alloc.alloc(u8, 0);
        defer alloc.free(dat);
        try out.appendSlice(alloc, "<?");
        try out.appendSlice(alloc, tgt);
        try out.append(alloc, ' ');
        try out.appendSlice(alloc, dat);
        try out.appendSlice(alloc, "?>");
        return true;
    }
    if (nt == 1) {
        let ns_owned: ([]u8)? = null;
        defer if (ns_o := ns_owned) alloc.free(ns_o);

        const ns_val = JS_GetPropertyStr(ctx, node, "namespaceURI");
        defer JS_FreeValue(ctx, ns_val);
        const owner_doc = JS_GetPropertyStr(ctx, node, "ownerDocument");
        defer JS_FreeValue(ctx, owner_doc);
        let owner_ct: ([]u8)? = null;
        defer if (oct := owner_ct) alloc.free(oct);
        if (jsIsObject(owner_doc)) {
            owner_ct = getPropOwnedStr(ctx, alloc, owner_doc, "contentType");
        }

        if (!jsIsUndefined(ns_val)) {
            if (!jsIsNull(ns_val)) {
                const s = jsValToOwnedSlice(ctx, alloc, ns_val) catch try alloc.alloc(u8, 0);
                if (s.len > 0) {
                    ns_owned = s;
                } else {
                    alloc.free(s);
                }
            }
        } else if (jsIsObject(owner_doc)) {
            const is_html_doc = if (oct := owner_ct) (oct.len == 0 || std.mem.eql(u8, oct, "text/html")) else true;
            if (is_html_doc) {
                ns_owned = try alloc.dupe(u8, "http://www.w3.org/1999/xhtml");
            }
        }
        let ns_slice: ([]const u8)? = null;
        if (ns_o := ns_owned) {
            ns_slice = ns_o;
        }

        let raw_local = getPropOwnedStr(ctx, alloc, node, "localName");
        if (raw_local == null) raw_local = getPropOwnedStr(ctx, alloc, node, "tagName");
        if (raw_local == null) raw_local = try alloc.dupe(u8, "div");
        const rl = raw_local.?;
        defer alloc.free(rl);

        const is_xhtml_ns = if (ns_s := ns_slice) std.mem.eql(u8, ns_s, "http://www.w3.org/1999/xhtml") else false;
        const local_s = if (is_xhtml_ns) try toLowerAlloc(alloc, rl) else try alloc.dupe(u8, rl);
        defer alloc.free(local_s);

        if (require_well_formed && std.mem.indexOfScalar(u8, local_s, ':') != null) {
            * = webidlThrowDOMException(ctx, "The element local name contains ':'.", "InvalidStateError");
            return false;
        }

        let prefix_owned: ([]u8)? = getPropOwnedStr(ctx, alloc, node, "prefix");
        if (po := prefix_owned) {
            if (po.len == 0) {
                alloc.free(po);
                prefix_owned = null;
            }
        }
        defer if (po := prefix_owned) alloc.free(po);

        let local_scope = try nsScopeClone(alloc, prefix_scope);
        defer nsScopeDeinit(alloc, &local_scope);
        const scope_before_attrs = local_scope.entries.items.len;

        let attrs_buf: std.ArrayListUnmanaged(u8) = .empty;
        defer attrs_buf.deinit(alloc);
        try serializeXmlAttrsEx(ctx, alloc, node, parent_ns, &local_scope, gen_idx, &attrs_buf);

        let tag_buf: std.ArrayListUnmanaged(u8) = .empty;
        defer tag_buf.deinit(alloc);
        let ns_prefix_buf: std.ArrayListUnmanaged(u8) = .empty;
        defer ns_prefix_buf.deinit(alloc);
        let child_default_ns = parent_ns;

        if (po := prefix_owned) {
            if (ns_s := ns_slice) {
                if (optStrEql(ns_slice, parent_ns)) {
                    // Inherited default namespace matches element's namespace: drop prefix.
                    try tag_buf.appendSlice(alloc, local_s);
                } else {
                    // Check if this element itself declared xmlns:<po> with a different namespace URI.
                    let local_conflict = false;
                    let li: usize = scope_before_attrs;
                    while (li < local_scope.entries.items.len) : (li += 1) {
                        const le = local_scope.entries.items[li];
                        if (!le.is_null && std.mem.eql(u8, le.prefix, po) && !std.mem.eql(u8, le.uri, ns_s)) {
                            local_conflict = true;
                            break;
                        }
                    }
                    if (local_conflict) {
                        const idx_num = gen_idx.*;
                        gen_idx.* = idx_num + 1;
                        const gen_p = try std.fmt.allocPrint(alloc, "ns{d}", .{ idx_num });
                        defer alloc.free(gen_p);
                        try tag_buf.appendSlice(alloc, gen_p);
                        try tag_buf.append(alloc, ':');
                        try tag_buf.appendSlice(alloc, local_s);
                        try ns_prefix_buf.appendSlice(alloc, " xmlns:");
                        try ns_prefix_buf.appendSlice(alloc, gen_p);
                        try ns_prefix_buf.appendSlice(alloc, "=\"");
                        try appendEscapedXmlNs(&ns_prefix_buf, alloc, ns_s);
                        try ns_prefix_buf.append(alloc, '"');
                        try nsScopeAddPrefixMapping(alloc, &local_scope, gen_p, ns_s);
                    } else {
                        try tag_buf.appendSlice(alloc, po);
                        try tag_buf.append(alloc, ':');
                        try tag_buf.appendSlice(alloc, local_s);
                        const already_mapped = if (ex := nsScopeLookup(&local_scope, po)) std.mem.eql(u8, ex, ns_s) else false;
                        if (!already_mapped) {
                            try ns_prefix_buf.appendSlice(alloc, " xmlns:");
                            try ns_prefix_buf.appendSlice(alloc, po);
                            try ns_prefix_buf.appendSlice(alloc, "=\"");
                            try appendEscapedXmlNs(&ns_prefix_buf, alloc, ns_s);
                            try ns_prefix_buf.append(alloc, '"');
                            try nsScopeAddPrefixMapping(alloc, &local_scope, po, ns_s);
                        }
                    }
                }
            } else {
                try tag_buf.appendSlice(alloc, po);
                try tag_buf.append(alloc, ':');
                try tag_buf.appendSlice(alloc, local_s);
            }
        } else {
            if (ns_s := ns_slice) {
                if (std.mem.eql(u8, ns_s, "http://www.w3.org/XML/1998/namespace")) {
                    try tag_buf.appendSlice(alloc, "xml:");
                    try tag_buf.appendSlice(alloc, local_s);
                } else if (optStrEql(ns_slice, parent_ns)) {
                    try tag_buf.appendSlice(alloc, local_s);
                    child_default_ns = ns_slice;
                } else if (cand := nsScopeFindPrefixForUri(&local_scope, ns_s)) {
                    try tag_buf.appendSlice(alloc, cand);
                    try tag_buf.append(alloc, ':');
                    try tag_buf.appendSlice(alloc, local_s);
                    // Preserve explicit xmlns="..." attribute if it declares this element's own namespace
                    // and differs from the inherited default namespace (W3C DOM-Parsing issue #52).
                    const attrs_chk = JS_GetPropertyStr(ctx, node, "attributes");
                    defer JS_FreeValue(ctx, attrs_chk);
                    if (jsIsObject(attrs_chk)) {
                        const alen_chk = getArrayLength(ctx, attrs_chk);
                        let ai_chk: u32 = 0;
                        while (ai_chk < alen_chk) : (ai_chk += 1) {
                            const attr_chk = JS_GetPropertyUint32(ctx, attrs_chk, ai_chk);
                            defer JS_FreeValue(ctx, attr_chk);
                            if (!jsIsObject(attr_chk)) continue;
                            const an_chk = getPropOwnedStr(ctx, alloc, attr_chk, "name") ?? continue;
                            defer alloc.free(an_chk);
                            if (std.mem.eql(u8, an_chk, "xmlns")) {
                                const av_chk = getPropOwnedStr(ctx, alloc, attr_chk, "value") ?? continue;
                                defer alloc.free(av_chk);
                                if (std.mem.eql(u8, av_chk, ns_s)) {
                                    try ns_prefix_buf.appendSlice(alloc, " xmlns=\"");
                                    try appendEscapedXmlNs(&ns_prefix_buf, alloc, ns_s);
                                    try ns_prefix_buf.append(alloc, '"');
                                }
                                break;
                            }
                        }
                    }
                } else {
                    try tag_buf.appendSlice(alloc, local_s);
                    try ns_prefix_buf.appendSlice(alloc, " xmlns=\"");
                    try appendEscapedXmlNs(&ns_prefix_buf, alloc, ns_s);
                    try ns_prefix_buf.append(alloc, '"');
                    child_default_ns = ns_slice;
                }
            } else {
                try tag_buf.appendSlice(alloc, local_s);
                if (parent_ns != null) {
                    try ns_prefix_buf.appendSlice(alloc, " xmlns=\"\"");
                }
                child_default_ns = null;
            }
        }
        const tag_s = tag_buf.items;

        let cs = jsUndefined();
        if (std.mem.eql(u8, tag_s, "template")) {
            const content_val = JS_GetPropertyStr(ctx, node, "content");
            defer JS_FreeValue(ctx, content_val);
            const node_cn = JS_GetPropertyStr(ctx, node, "childNodes");
            defer JS_FreeValue(ctx, node_cn);
            if (jsIsObject(content_val) && getArrayLength(ctx, node_cn) == 0) {
                cs = getChildListForNode(ctx, content_val, false);
            }
        }
        if (jsIsUndefined(cs)) {
            cs = getChildListForNode(ctx, node, false);
        }
        defer JS_FreeValue(ctx, cs);

        let inner: std.ArrayListUnmanaged(u8) = .empty;
        defer inner.deinit(alloc);
        const len = getArrayLength(ctx, cs);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const c = JS_GetPropertyUint32(ctx, cs, i);
            defer JS_FreeValue(ctx, c);
            const ok = try serializeXmlNodeToBufEx(ctx, alloc, c, child_default_ns, &local_scope, gen_idx, require_well_formed, &inner);
            if (!ok) return false;
        }

        try out.append(alloc, '<');
        try out.appendSlice(alloc, tag_s);
        try out.appendSlice(alloc, ns_prefix_buf.items);
        try out.appendSlice(alloc, attrs_buf.items);

        if (inner.items.len == 0 && (!is_xhtml_ns || isHtmlVoidTag(local_s))) {
            if (is_xhtml_ns && isHtmlVoidTag(local_s)) {
                try out.appendSlice(alloc, " />");
            } else {
                try out.appendSlice(alloc, "/>");
            }
            return true;
        }

        try out.append(alloc, '>');
        try out.appendSlice(alloc, inner.items);
        try out.appendSlice(alloc, "</");
        try out.appendSlice(alloc, tag_s);
        try out.append(alloc, '>');
        return true;
    }

    const outer = JS_GetPropertyStr(ctx, node, "outerHTML");
    defer JS_FreeValue(ctx, outer);
    if (jsIsString(outer)) {
        const s = jsValToOwnedSlice(ctx, alloc, outer) catch return true;
        defer alloc.free(s);
        try out.appendSlice(alloc, s);
    }
    return true;
}

fn findDoctypeEnd(source: []const u8, start_after_kw: usize): usize? {
    let i = start_after_kw;
    let quote: u8 = 0;
    let bracket_depth: usize = 0;
    while (i < source.len) : (i += 1) {
        const c = source[i];
        if (quote != 0) {
            if (c == quote) quote = 0;
            continue;
        }
        if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '[') {
            bracket_depth += 1;
        } else if (c == ']' && bracket_depth > 0) {
            bracket_depth -= 1;
        } else if (c == '>' && bracket_depth == 0) {
            return i;
        }
    }
    return null;
}

fn isXmlDoctypeWellFormed(dt_body: []const u8): bool {
    let pos: usize = 0;
    while (pos < dt_body.len && isAsciiWs(dt_body[pos])) : (pos += 1) {}
    if (pos >= dt_body.len) return false;
    // Skip root name
    while (pos < dt_body.len && !isAsciiWs(dt_body[pos]) && dt_body[pos] != '[') : (pos += 1) {}
    while (pos < dt_body.len && isAsciiWs(dt_body[pos])) : (pos += 1) {}
    if (pos >= dt_body.len || dt_body[pos] == '[') return true;
    if (dt_body.len - pos >= 6 && std.mem.eql(u8, dt_body[pos .. pos + 6], "PUBLIC")) {
        pos += 6;
        if (pos >= dt_body.len || !isAsciiWs(dt_body[pos])) return false;
        while (pos < dt_body.len && isAsciiWs(dt_body[pos])) : (pos += 1) {}
        if (pos >= dt_body.len || (dt_body[pos] != '"' && dt_body[pos] != '\'')) return false;
        const q1 = dt_body[pos];
        pos += 1;
        while (pos < dt_body.len && dt_body[pos] != q1) : (pos += 1) {}
        if (pos >= dt_body.len) return false;
        pos += 1;
        // XML 1.0 ExternalID: 'PUBLIC' S PubidLiteral S SystemLiteral (SystemLiteral is REQUIRED!)
        if (pos >= dt_body.len || !isAsciiWs(dt_body[pos])) return false;
        while (pos < dt_body.len && isAsciiWs(dt_body[pos])) : (pos += 1) {}
        if (pos >= dt_body.len || (dt_body[pos] != '"' && dt_body[pos] != '\'')) return false;
        const q2 = dt_body[pos];
        pos += 1;
        while (pos < dt_body.len && dt_body[pos] != q2) : (pos += 1) {}
        if (pos >= dt_body.len) return false;
        return true;
    }
    return true;
}

fn extractInternalSubsetEntities(alloc: std.mem.Allocator, dt_body: []const u8, entities: *std.ArrayListUnmanaged(XmlEntityDef)): !void {
    const lb_opt = std.mem.indexOfScalar(u8, dt_body, '[');
    if (lb_opt == null) return;
    const rb_opt = std.mem.lastIndexOfScalar(u8, dt_body, ']');
    if (rb_opt == null || rb_opt.? <= lb_opt.?) return;
    const subset = dt_body[lb_opt.? + 1 .. rb_opt.?];
    let i: usize = 0;
    while (i + 8 < subset.len) {
        const pos_opt = std.mem.indexOfPos(u8, subset, i, "<!ENTITY");
        if (pos_opt == null) break;
        let p = pos_opt.? + 8;
        if (p >= subset.len || !isAsciiWs(subset[p])) {
            i = p;
            continue;
        }
        while (p < subset.len && isAsciiWs(subset[p])) : (p += 1) {}
        const nstart = p;
        while (p < subset.len && isXmlNameChar(subset[p])) : (p += 1) {}
        const ename = subset[nstart..p];
        while (p < subset.len && isAsciiWs(subset[p])) : (p += 1) {}
        if (ename.len > 0 && p < subset.len && (subset[p] == '"' || subset[p] == '\'')) {
            const q = subset[p];
            p += 1;
            const vstart = p;
            while (p < subset.len && subset[p] != q) : (p += 1) {}
            if (p < subset.len && subset[p] == q) {
                const eval = subset[vstart..p];
                p += 1;
                try entities.append(alloc, XmlEntityDef {
                    name: try alloc.dupe(u8, ename),
                    val: try alloc.dupe(u8, eval),
                });
            }
        }
        i = p;
    }
}

fn unescapeXmlEntitiesWithCustomAlloc(
    alloc: std.mem.Allocator,
    input: []const u8,
    custom_entities: []const XmlEntityDef,
): ![]u8 {
    if (custom_entities.len == 0 || std.mem.indexOfScalar(u8, input, '&') == null) {
        return unescapeEntitiesAlloc(alloc, input);
    }
    let expanded: std.ArrayListUnmanaged(u8) = .empty;
    defer expanded.deinit(alloc);
    let i: usize = 0;
    while (i < input.len) {
        if (input[i] == '&') {
            if (semi := std.mem.indexOfScalarPos(u8, input, i + 1, ';')) {
                const ename = input[i + 1 .. semi];
                let matched = false;
                for (ce of custom_entities) {
                    if (std.mem.eql(u8, ce.name, ename)) {
                        try expanded.appendSlice(alloc, ce.val);
                        i = semi + 1;
                        matched = true;
                        break;
                    }
                }
                if (matched) continue;
            }
        }
        try expanded.append(alloc, input[i]);
        i += 1;
    }
    return unescapeEntitiesAlloc(alloc, expanded.items);
}

fn parseLeadingDoctype(alloc: std.mem.Allocator, source: []const u8, is_html: bool): !DoctypeInfo? {
    if (source.len < 9 || !eqlIgnoreCase(source[0..9], "<!doctype")) return null;
    if (source.len > 9 && !isAsciiWs(source[9]) && source[9] != '>') return null;
    const gt_opt = findDoctypeEnd(source, 9);
    if (gt_opt == null) return null;
    const gt = gt_opt.?;

    let pos: usize = 9;
    let name_slice: []const u8 = "";
    if (pos < gt && isAsciiWs(source[pos])) {
        while (pos < gt && isAsciiWs(source[pos])) : (pos += 1) {}
        const nstart = pos;
        while (pos < gt && !isAsciiWs(source[pos]) && source[pos] != '[') : (pos += 1) {}
        name_slice = source[nstart..pos];
    }

    let rest = source[pos..gt];
    let rpos: usize = 0;
    while (rpos < rest.len && isAsciiWs(rest[rpos])) : (rpos += 1) {}

    let pub_id: []u8 = try alloc.alloc(u8, 0);
    errdefer alloc.free(pub_id);
    let sys_id: []u8 = try alloc.alloc(u8, 0);
    errdefer alloc.free(sys_id);

    let is_pub = false;
    let is_kw = false;
    if (rest.len - rpos >= 6 && eqlIgnoreCase(rest[rpos .. rpos + 6], "public")) {
        is_pub = true;
        is_kw = true;
        rpos += 6;
    } else if (rest.len - rpos >= 6 && eqlIgnoreCase(rest[rpos .. rpos + 6], "system")) {
        is_pub = false;
        is_kw = true;
        rpos += 6;
    }

    if (is_kw) {
        while (rpos < rest.len && isAsciiWs(rest[rpos])) : (rpos += 1) {}
        if (rpos < rest.len && (rest[rpos] == '"' || rest[rpos] == '\'')) {
            const q = rest[rpos];
            rpos += 1;
            const qstart = rpos;
            while (rpos < rest.len && rest[rpos] != q) : (rpos += 1) {}
            if (rpos < rest.len && rest[rpos] == q) {
                const first_val = rest[qstart..rpos];
                rpos += 1;
                if (is_pub) {
                    alloc.free(pub_id);
                    pub_id = try alloc.dupe(u8, first_val);
                    while (rpos < rest.len && isAsciiWs(rest[rpos])) : (rpos += 1) {}
                    if (rpos < rest.len && (rest[rpos] == '"' || rest[rpos] == '\'')) {
                        const q2 = rest[rpos];
                        rpos += 1;
                        const q2start = rpos;
                        while (rpos < rest.len && rest[rpos] != q2) : (rpos += 1) {}
                        if (rpos < rest.len && rest[rpos] == q2) {
                            alloc.free(sys_id);
                            sys_id = try alloc.dupe(u8, rest[q2start..rpos]);
                        }
                    }
                } else {
                    alloc.free(sys_id);
                    sys_id = try alloc.dupe(u8, first_val);
                }
            }
        }
    }

    const final_name = if (is_html) try toLowerAlloc(alloc, name_slice) else try alloc.dupe(u8, name_slice);
    return DoctypeInfo {
        name: final_name,
        public_id: pub_id,
        system_id: sys_id,
    };
}

fn dpParseQuotedToken(s: []const u8, idx_in: usize, out_next: *usize): ([]const u8)? {
    let i = idx_in;
    while (i < s.len && isAsciiWs(s[i])) : (i += 1) {}
    if (i >= s.len) return null;
    const q = s[i];
    if (q != '"' && q != '\'') return null;
    i += 1;
    const start = i;
    while (i < s.len && s[i] != q) : (i += 1) {}
    if (i >= s.len) return null;
    out_next.* = i + 1;
    return s[start..i];
}

fn isDoctypeLimitedQuirks(trimmed: []const u8): bool {
    if (trimmed.len < 20 || !eqlIgnoreCase(trimmed[0..9], "<!doctype")) return false;
    let p: usize = 9;
    if (p >= trimmed.len || !isAsciiWs(trimmed[p])) return false;
    while (p < trimmed.len && isAsciiWs(trimmed[p])) : (p += 1) {}
    if (trimmed.len - p < 4 || !eqlIgnoreCase(trimmed[p .. p + 4], "html")) return false;
    p += 4;
    if (p >= trimmed.len || !isAsciiWs(trimmed[p])) return false;
    while (p < trimmed.len && isAsciiWs(trimmed[p])) : (p += 1) {}
    if (trimmed.len - p < 6 || !eqlIgnoreCase(trimmed[p .. p + 6], "public")) return false;
    p += 6;
    if (p >= trimmed.len || !isAsciiWs(trimmed[p])) return false;
    let next_p: usize = p;
    const pub_id_opt = dpParseQuotedToken(trimmed, p, &next_p);
    if (pub_id_opt == null) return false;
    const pub_id = pub_id_opt.?;
    if (pub_id.len >= 32 && eqlIgnoreCase(pub_id[0..32], "-//w3c//dtd xhtml 1.0 frameset//")) return true;
    if (pub_id.len >= 36 && eqlIgnoreCase(pub_id[0..36], "-//w3c//dtd xhtml 1.0 transitional//")) return true;
    if ((pub_id.len >= 32 && eqlIgnoreCase(pub_id[0..32], "-//w3c//dtd html 4.01 frameset//")) ||
        (pub_id.len >= 36 && eqlIgnoreCase(pub_id[0..36], "-//w3c//dtd html 4.01 transitional//")))
    {
        let sys_next: usize = next_p;
        if (dpParseQuotedToken(trimmed, next_p, &sys_next) != null) return true;
    }
    return false;
}

fn isDoctypeHtmlStrict(trimmed: []const u8): bool {
    if (trimmed.len < 9 || !eqlIgnoreCase(trimmed[0..9], "<!doctype")) return false;
    let p: usize = 9;
    if (p >= trimmed.len || !isAsciiWs(trimmed[p])) return false;
    while (p < trimmed.len && isAsciiWs(trimmed[p])) : (p += 1) {}
    if (trimmed.len - p < 4 || !eqlIgnoreCase(trimmed[p .. p + 4], "html")) return false;
    p += 4;
    while (p < trimmed.len && isAsciiWs(trimmed[p])) : (p += 1) {}
    if (p < trimmed.len && trimmed[p] == '>') return true;
    return isDoctypeLimitedQuirks(trimmed);
}

fn nsScopeInitDefault(alloc: std.mem.Allocator): !NsScope {
    let scope = NsScope { entries: .empty };
    try scope.entries.append(alloc, NsEntry {
        prefix: try alloc.alloc(u8, 0),
        uri: try alloc.alloc(u8, 0),
        is_null: true,
    });
    try scope.entries.append(alloc, NsEntry {
        prefix: try alloc.dupe(u8, "xml"),
        uri: try alloc.dupe(u8, "http://www.w3.org/XML/1998/namespace"),
        is_null: false,
    });
    try scope.entries.append(alloc, NsEntry {
        prefix: try alloc.dupe(u8, "xmlns"),
        uri: try alloc.dupe(u8, "http://www.w3.org/2000/xmlns/"),
        is_null: false,
    });
    return scope;
}

fn nsScopeClone(alloc: std.mem.Allocator, src: *const NsScope): !NsScope {
    let scope = NsScope { entries: .empty };
    for (e of src.entries.items) {
        try scope.entries.append(alloc, NsEntry {
            prefix: try alloc.dupe(u8, e.prefix),
            uri: try alloc.dupe(u8, e.uri),
            is_null: e.is_null,
        });
    }
    return scope;
}

fn nsScopeDeinit(alloc: std.mem.Allocator, scope: *NsScope) {
    for (e of scope.entries.items) {
        alloc.free(e.prefix);
        alloc.free(e.uri);
    }
    scope.entries.deinit(alloc);
}

fn nsScopeSet(alloc: std.mem.Allocator, scope: *NsScope, prefix: []const u8, uri: []const u8, is_null: bool): !void {
    for (*e of scope.entries.items) {
        if (std.mem.eql(u8, e.prefix, prefix)) {
            alloc.free(e.uri);
            e.uri = if (is_null) try alloc.alloc(u8, 0) else try alloc.dupe(u8, uri);
            e.is_null = is_null;
            return;
        }
    }
    try scope.entries.append(alloc, NsEntry {
        prefix: try alloc.dupe(u8, prefix),
        uri: if (is_null) try alloc.alloc(u8, 0) else try alloc.dupe(u8, uri),
        is_null: is_null,
    });
}

fn nsScopeLookup(scope: *const NsScope, prefix: []const u8): ([]const u8)? {
    for (e of scope.entries.items) {
        if (std.mem.eql(u8, e.prefix, prefix)) {
            if (e.is_null) return null;
            return e.uri;
        }
    }
    return null;
}

fn appendXmlChild(ctx: *JSContext, doc: JSValue, stack: *std.ArrayListUnmanaged(JSValue), child: JSValue) {
    if (stack.items.len == 1) {
        * = JS_SetPropertyStr(ctx, child, "parentNode", JS_DupValue(ctx, doc));
        const ch = JS_GetPropertyStr(ctx, doc, "_children");
        defer JS_FreeValue(ctx, ch);
        if (jsIsObject(ch)) {
            const push_fn = JS_GetPropertyStr(ctx, ch, "push");
            defer JS_FreeValue(ctx, push_fn);
            if (JS_IsFunction(ctx, push_fn)) {
                let args: [1]JSValue = [child];
                const r = JS_Call(ctx, push_fn, ch, 1, unsafe { @ptrCast(&args[0]) });
                JS_FreeValue(ctx, r);
            }
        }
    } else {
        const parent = stack.items[stack.items.len - 1];
        const ap_fn = JS_GetPropertyStr(ctx, parent, "appendChild");
        defer JS_FreeValue(ctx, ap_fn);
        if (JS_IsFunction(ctx, ap_fn)) {
            let args: [1]JSValue = [child];
            const r = JS_Call(ctx, ap_fn, parent, 1, unsafe { @ptrCast(&args[0]) });
            JS_FreeValue(ctx, r);
        }
    }
}

fn callDocMethod1(ctx: *JSContext, doc: JSValue, method: [*:0]const u8, arg0: JSValue): JSValue {
    const fn_val = JS_GetPropertyStr(ctx, doc, method);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [1]JSValue = [arg0];
    return JS_Call(ctx, fn_val, doc, 1, unsafe { @ptrCast(&args[0]) });
}

fn callDocMethod2(ctx: *JSContext, doc: JSValue, method: [*:0]const u8, arg0: JSValue, arg1: JSValue): JSValue {
    const fn_val = JS_GetPropertyStr(ctx, doc, method);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [2]JSValue = [arg0, arg1];
    return JS_Call(ctx, fn_val, doc, 2, unsafe { @ptrCast(&args[0]) });
}

fn parseAttrsIntoListsStrict(
    alloc: std.mem.Allocator,
    attr_str: []const u8,
    strict_xml: bool,
    custom_entities: []const XmlEntityDef,
    scope: *NsScope,
    ns_decls: *std.ArrayListUnmanaged(ParsedAttr),
    other_attrs: *std.ArrayListUnmanaged(ParsedAttr),
): !bool {
    let i: usize = 0;
    while (i < attr_str.len) {
        while (i < attr_str.len && isAsciiWs(attr_str[i])) : (i += 1) {}
        if (i >= attr_str.len) break;
        const nstart = i;
        while (i < attr_str.len && isXmlNameChar(attr_str[i])) : (i += 1) {}
        if (i == nstart) {
            if (strict_xml) return false;
            i += 1;
            continue;
        }
        const name = attr_str[nstart..i];
        if (strict_xml && !isValidXmlQName(name)) return false;

        let raw_val: []const u8 = "";
        let k = i;
        while (k < attr_str.len && isAsciiWs(attr_str[k])) : (k += 1) {}
        if (k < attr_str.len && attr_str[k] == '=') {
            k += 1;
            while (k < attr_str.len && isAsciiWs(attr_str[k])) : (k += 1) {}
            if (k < attr_str.len && (attr_str[k] == '"' || attr_str[k] == '\'')) {
                const q = attr_str[k];
                k += 1;
                const vstart = k;
                while (k < attr_str.len && attr_str[k] != q) : (k += 1) {}
                if (strict_xml && (k >= attr_str.len || attr_str[k] != q)) return false;
                raw_val = attr_str[vstart..k];
                if (k < attr_str.len && attr_str[k] == q) k += 1;
            } else {
                if (strict_xml) return false;
                const vstart = k;
                while (k < attr_str.len && !isAsciiWs(attr_str[k]) && attr_str[k] != '>') : (k += 1) {}
                raw_val = attr_str[vstart..k];
            }
            i = k;
        } else {
            if (strict_xml) return false;
        }

        const unescaped = try unescapeXmlEntitiesWithCustomAlloc(alloc, raw_val, custom_entities);
        if (std.mem.eql(u8, name, "xmlns")) {
            try nsScopeSet(alloc, scope, "", unescaped, unescaped.len == 0);
            try ns_decls.append(alloc, ParsedAttr { name: name, val: unescaped });
        } else if (name.len >= 6 && std.mem.eql(u8, name[0..6], "xmlns:")) {
            const pfx = name[6..];
            if (strict_xml) {
                if (pfx.len == 0 || std.mem.eql(u8, pfx, "xmlns") || std.mem.eql(u8, pfx, "xml")) {
                    alloc.free(unescaped);
                    return false;
                }
            }
            try nsScopeSet(alloc, scope, pfx, unescaped, unescaped.len == 0);
            try ns_decls.append(alloc, ParsedAttr { name: name, val: unescaped });
        } else {
            try other_attrs.append(alloc, ParsedAttr { name: name, val: unescaped });
        }
    }
    return true;
}

fn normalizeCrLfAlloc(alloc: std.mem.Allocator, s: []const u8): ![]u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    errdefer out.deinit(alloc);
    let i: usize = 0;
    while (i < s.len) {
        if (s[i] == '\r') {
            try out.append(alloc, '\n');
            if (i + 1 < s.len && s[i + 1] == '\n') {
                i += 2;
            } else {
                i += 1;
            }
        } else if (s[i] == 0xED && i + 2 < s.len && s[i + 1] >= 0xA0 && s[i + 1] <= 0xBF && s[i + 2] >= 0x80 && s[i + 2] <= 0xBF) {
            // CESU-8 lone surrogate (QuickJS encodes lone UTF-16 surrogates as 3-byte ED A0..BF 80..BF).
            // Replace with UTF-8 U+FFFD (EF BF BD).
            try out.appendSlice(alloc, "\xEF\xBF\xBD");
            i += 3;
        } else {
            try out.append(alloc, s[i]);
            i += 1;
        }
    }
    return out.toOwnedSlice(alloc);
}

fn validateXmlFragmentWellFormed(alloc: std.mem.Allocator, input: []const u8): !bool {
    let tag_stack: std.ArrayListUnmanaged([]const u8) = .empty;
    defer tag_stack.deinit(alloc);
    let ns_stack: std.ArrayListUnmanaged(NsScope) = .empty;
    defer {
        let nsi: usize = 0;
        while (nsi < ns_stack.items.len) : (nsi += 1) nsScopeDeinit(alloc, &ns_stack.items[nsi]);
        ns_stack.deinit(alloc);
    }
    const init_ns = try nsScopeInitDefault(alloc);
    try ns_stack.append(alloc, init_ns);
    const empty_ents: [0]XmlEntityDef = [];

    let pos: usize = 0;
    while (pos < input.len) {
        const lt_opt = std.mem.indexOfScalarPos(u8, input, pos, '<');
        if (lt_opt == null) break;
        const lt = lt_opt.?;

        if (lt + 4 <= input.len && std.mem.eql(u8, input[lt .. lt + 4], "<!--")) {
            const end_pos = std.mem.indexOfPos(u8, input, lt + 4, "-->") ?? return false;
            const body = input[lt + 4 .. end_pos];
            if (std.mem.indexOf(u8, body, "--") != null) return false;
            pos = end_pos + 3;
        } else if (lt + 9 <= input.len && std.mem.eql(u8, input[lt .. lt + 9], "<![CDATA[")) {
            const end_pos = std.mem.indexOfPos(u8, input, lt + 9, "]]>") ?? return false;
            pos = end_pos + 3;
        } else if (lt + 2 <= input.len && std.mem.eql(u8, input[lt .. lt + 2], "<?")) {
            const end_pos = std.mem.indexOfPos(u8, input, lt + 2, "?>") ?? return false;
            pos = end_pos + 2;
        } else if (lt + 2 < input.len && input[lt + 1] == '/') {
            let p = lt + 2;
            while (p < input.len && isXmlNameChar(input[p])) : (p += 1) {}
            if (p == lt + 2) return false;
            const end_tag = input[lt + 2 .. p];
            let q = p;
            while (q < input.len && isAsciiWs(input[q])) : (q += 1) {}
            if (q >= input.len || input[q] != '>') return false;
            if (tag_stack.items.len == 0) return false;
            const top = tag_stack.items[tag_stack.items.len - 1];
            if (!std.mem.eql(u8, top, end_tag)) return false;
            tag_stack.items.len -= 1;
            nsScopeDeinit(alloc, &ns_stack.items[ns_stack.items.len - 1]);
            ns_stack.items.len -= 1;
            pos = q + 1;
        } else if (lt + 1 < input.len && isXmlNameStart(input[lt + 1])) {
            let p = lt + 1;
            while (p < input.len && isXmlNameChar(input[p])) : (p += 1) {}
            const tag_name = input[lt + 1 .. p];
            if (!isValidXmlQName(tag_name)) return false;
            if (p < input.len && !isAsciiWs(input[p]) && input[p] != '/' && input[p] != '>') return false;
            let q = p;
            let in_sq = false;
            let in_dq = false;
            while (q < input.len) : (q += 1) {
                const ch = input[q];
                if (in_dq) {
                    if (ch == '"') in_dq = false;
                } else if (in_sq) {
                    if (ch == '\'') in_sq = false;
                } else {
                    if (ch == '"') {
                        in_dq = true;
                    } else if (ch == '\'') {
                        in_sq = true;
                    } else if (ch == '>') {
                        break;
                    } else if (ch == '<') {
                        return false;
                    }
                }
            }
            if (q >= input.len || input[q] != '>') return false;
            let self_closing = false;
            let attr_end = q;
            if (q > p && input[q - 1] == '/') {
                self_closing = true;
                attr_end = q - 1;
            }
            let scope = try nsScopeClone(alloc, &ns_stack.items[ns_stack.items.len - 1]);
            let ns_decls: std.ArrayListUnmanaged(ParsedAttr) = .empty;
            let other_attrs: std.ArrayListUnmanaged(ParsedAttr) = .empty;
            defer {
                for (a of ns_decls.items) alloc.free(a.val);
                ns_decls.deinit(alloc);
                for (a of other_attrs.items) alloc.free(a.val);
                other_attrs.deinit(alloc);
            }
            const attrs_ok = try parseAttrsIntoListsStrict(alloc, input[p..attr_end], true, empty_ents[0..0], &scope, &ns_decls, &other_attrs);
            if (!attrs_ok) {
                nsScopeDeinit(alloc, &scope);
                return false;
            }
            if (!self_closing) {
                try tag_stack.append(alloc, tag_name);
                try ns_stack.append(alloc, scope);
            } else {
                nsScopeDeinit(alloc, &scope);
            }
            pos = q + 1;
        } else {
            return false;
        }
    }
    return tag_stack.items.len == 0;
}

fn parseDocumentNative(ctx: *JSContext, str_val: JSValue, mime_val: JSValue): JSValue {
    const alloc = std.heap.c_allocator;

    const mime_raw = jsValToOwnedSlice(ctx, alloc, mime_val) catch return jsException();
    defer alloc.free(mime_raw);
    const mime_lower = toLowerAlloc(alloc, mime_raw) catch return jsException();
    defer alloc.free(mime_lower);

    if (!isSupportedMimeType(mime_lower)) {
        const msg = std.fmt.allocPrint(
            alloc,
            "Failed to execute 'parseFromString' on 'DOMParser': The provided value '{s}' is not a valid enum value of type SupportedType.",
            .{ mime_raw },
        ) catch return webidlThrowTypeError(ctx, "Invalid SupportedType.");
        defer alloc.free(msg);
        return webidlThrowTypeError(ctx, msg);
    }

    let raw_input: []u8 = undefined;
    if (jsIsNull(str_val) || jsIsUndefined(str_val)) {
        raw_input = alloc.alloc(u8, 0) catch return jsException();
    } else {
        raw_input = jsValToOwnedSlice(ctx, alloc, str_val) catch return jsException();
    }
    defer alloc.free(raw_input);

    const input = normalizeCrLfAlloc(alloc, raw_input) catch return jsException();
    defer alloc.free(input);

    const is_html = std.mem.eql(u8, mime_lower, "text/html");
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    if (is_html) {
        const parse_fn = JS_GetPropertyStr(ctx, global, "__capsurf_parse_html_doc");
        defer JS_FreeValue(ctx, parse_fn);
        if (JS_IsFunction(ctx, parse_fn)) {
            let base_href_val = jsNewString(ctx, "");
            const loc = JS_GetPropertyStr(ctx, global, "location");
            defer JS_FreeValue(ctx, loc);
            if (jsIsObject(loc)) {
                const href_v = JS_GetPropertyStr(ctx, loc, "href");
                defer JS_FreeValue(ctx, href_v);
                if (!jsIsUndefined(href_v) && !jsIsNull(href_v) && jsToBool(ctx, href_v)) {
                    JS_FreeValue(ctx, base_href_val);
                    base_href_val = JS_DupValue(ctx, href_v);
                }
            }
            defer JS_FreeValue(ctx, base_href_val);
            const input_js = jsNewString(ctx, input);
            defer JS_FreeValue(ctx, input_js);
            let args: [2]JSValue = [input_js, base_href_val];
            const native_doc = JS_Call(ctx, parse_fn, global, 2, unsafe { @ptrCast(&args[0]) });
            if (jsIsException(native_doc)) return native_doc;
            if (!jsIsNull(native_doc) && !jsIsUndefined(native_doc) && jsToBool(ctx, native_doc)) {
                return native_doc;
            }
            JS_FreeValue(ctx, native_doc);
        }
    }

    let no_bom: []const u8 = input;
    if (no_bom.len >= 3 && no_bom[0] == 0xEF && no_bom[1] == 0xBB && no_bom[2] == 0xBF) {
        no_bom = no_bom[3..];
    }
    const trimmed = std.mem.trim(u8, no_bom, " \t\n\r");
    const compat_mode: []const u8 = if (is_html)
        (if (isDoctypeHtmlStrict(trimmed)) "CSS1Compat" else "BackCompat")
    else
        "CSS1Compat";

    const parsed_doc_ctor = JS_GetPropertyStr(ctx, global, "ParsedDocument");
    defer JS_FreeValue(ctx, parsed_doc_ctor);
    if (!JS_IsFunction(ctx, parsed_doc_ctor)) {
        return webidlThrowTypeError(ctx, "ParsedDocument constructor not available.");
    }
    const type_js = jsNewString(ctx, mime_lower);
    defer JS_FreeValue(ctx, type_js);
    const compat_js = jsNewString(ctx, compat_mode);
    defer JS_FreeValue(ctx, compat_js);
    let ctor_args: [2]JSValue = [type_js, compat_js];
    const doc = JS_CallConstructor(ctx, parsed_doc_ctor, 2, unsafe { @ptrCast(&ctor_args[0]) });
    if (jsIsException(doc)) return doc;

    const dt_opt = parseLeadingDoctype(alloc, trimmed, is_html) catch null;
    if (dt := dt_opt) {
        const dt_obj = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, dt_obj, "name", jsNewString(ctx, dt.name));
        * = JS_SetPropertyStr(ctx, dt_obj, "publicId", jsNewString(ctx, dt.public_id));
        * = JS_SetPropertyStr(ctx, dt_obj, "systemId", jsNewString(ctx, dt.system_id));
        * = JS_SetPropertyStr(ctx, doc, "_doctypeInfo", dt_obj);
        alloc.free(dt.name);
        alloc.free(dt.public_id);
        alloc.free(dt.system_id);
    } else {
        * = JS_SetPropertyStr(ctx, doc, "_doctypeInfo", jsNull());
    }

    let stack: std.ArrayListUnmanaged(JSValue) = .empty;
    defer {
        for (sv of stack.items) JS_FreeValue(ctx, sv);
        stack.deinit(alloc);
    }
    let ns_stack: std.ArrayListUnmanaged(NsScope) = .empty;
    defer {
        let nsi: usize = 0;
        while (nsi < ns_stack.items.len) : (nsi += 1) nsScopeDeinit(alloc, &ns_stack.items[nsi]);
        ns_stack.deinit(alloc);
    }

    stack.append(alloc, JS_DupValue(ctx, doc)) catch return doc;
    const init_ns = nsScopeInitDefault(alloc) catch return doc;
    ns_stack.append(alloc, init_ns) catch return doc;

    let custom_entities: std.ArrayListUnmanaged(XmlEntityDef) = .empty;
    defer {
        for (ce of custom_entities.items) {
            alloc.free(ce.name);
            alloc.free(ce.val);
        }
        custom_entities.deinit(alloc);
    }

    let xml_error = false;
    let pos: usize = 0;
    let last_index: usize = 0;
    while (pos < input.len) {
        const lt_opt = std.mem.indexOfScalarPos(u8, input, pos, '<');
        if (lt_opt == null) break;
        const lt = lt_opt.?;

        let tok_end: usize = 0;
        let tok_kind: u8 = 0;
        // 1=comment, 2=cdata, 3=doctype, 4=pi, 5=endtag, 6=starttag
        let c_start: usize = 0;
        let c_end: usize = 0;
        let tag_start: usize = 0;
        let tag_end: usize = 0;
        let attr_start: usize = 0;
        let attr_end: usize = 0;
        let self_closing = false;

        if (lt + 4 <= input.len && std.mem.eql(u8, input[lt .. lt + 4], "<!--")) {
            if (end_pos := std.mem.indexOfPos(u8, input, lt + 4, "-->")) {
                tok_kind = 1;
                c_start = lt + 4;
                c_end = end_pos;
                tok_end = end_pos + 3;
            }
        } else if (lt + 9 <= input.len && std.mem.eql(u8, input[lt .. lt + 9], "<![CDATA[")) {
            if (end_pos := std.mem.indexOfPos(u8, input, lt + 9, "]]>")) {
                tok_kind = 2;
                c_start = lt + 9;
                c_end = end_pos;
                tok_end = end_pos + 3;
            }
        } else if (lt + 9 <= input.len && eqlIgnoreCase(input[lt .. lt + 9], "<!doctype")) {
            if (gt_pos := findDoctypeEnd(input, lt + 9)) {
                const dt_body = input[lt + 9 .. gt_pos];
                if (!is_html) {
                    if (!isXmlDoctypeWellFormed(dt_body)) {
                        xml_error = true;
                        break;
                    }
                    extractInternalSubsetEntities(alloc, dt_body, &custom_entities) catch {};
                }
                tok_kind = 3;
                tok_end = gt_pos + 1;
            }
        } else if (lt + 2 <= input.len && std.mem.eql(u8, input[lt .. lt + 2], "<?")) {
            if (end_pos := std.mem.indexOfPos(u8, input, lt + 2, "?>")) {
                tok_kind = 4;
                c_start = lt + 2;
                c_end = end_pos;
                tok_end = end_pos + 2;
            }
        } else if (lt + 2 < input.len && input[lt + 1] == '/') {
            let p = lt + 2;
            while (p < input.len && isXmlNameChar(input[p])) : (p += 1) {}
            if (p > lt + 2) {
                let q = p;
                while (q < input.len && isAsciiWs(input[q])) : (q += 1) {}
                if (q < input.len && input[q] == '>') {
                    tok_kind = 5;
                    tag_start = lt + 2;
                    tag_end = p;
                    tok_end = q + 1;
                }
            }
        } else if (lt + 1 < input.len && (if (is_html) isXmlNameChar(input[lt + 1]) else isXmlNameStart(input[lt + 1]))) {
            let p = lt + 1;
            while (p < input.len && isXmlNameChar(input[p])) : (p += 1) {}
            tag_start = lt + 1;
            tag_end = p;
            attr_start = p;
            let q = p;
            let in_sq = false;
            let in_dq = false;
            let nested_lt = false;
            while (q < input.len) : (q += 1) {
                const ch = input[q];
                if (in_dq) {
                    if (ch == '"') in_dq = false;
                } else if (in_sq) {
                    if (ch == '\'') in_sq = false;
                } else {
                    if (ch == '"') {
                        in_dq = true;
                    } else if (ch == '\'') {
                        in_sq = true;
                    } else if (ch == '>') {
                        break;
                    } else if (!is_html && ch == '<') {
                        nested_lt = true;
                        break;
                    }
                }
            }
            if (!nested_lt && q < input.len && input[q] == '>') {
                if (q > attr_start && input[q - 1] == '/') {
                    self_closing = true;
                    attr_end = q - 1;
                } else {
                    attr_end = q;
                }
                tok_kind = 6;
                tok_end = q + 1;
            }
        }

        if (tok_kind == 0) {
            if (!is_html) {
                xml_error = true;
                break;
            }
            pos = lt + 1;
            continue;
        }

        if (lt > last_index && stack.items.len > 1) {
            const text = unescapeXmlEntitiesWithCustomAlloc(alloc, input[last_index..lt], custom_entities.items) catch "";
            defer if (text.len > 0) alloc.free(text);
            if (text.len > 0) {
                const t_js = jsNewString(ctx, text);
                defer JS_FreeValue(ctx, t_js);
                const t_node = callDocMethod1(ctx, doc, "createTextNode", t_js);
                appendXmlChild(ctx, doc, &stack, t_node);
                JS_FreeValue(ctx, t_node);
            }
        }
        last_index = tok_end;
        pos = tok_end;

        if (tok_kind == 1) {
            const c_js = jsNewString(ctx, input[c_start..c_end]);
            defer JS_FreeValue(ctx, c_js);
            const c_node = callDocMethod1(ctx, doc, "createComment", c_js);
            appendXmlChild(ctx, doc, &stack, c_node);
            JS_FreeValue(ctx, c_node);
        } else if (tok_kind == 2) {
            if (stack.items.len > 1) {
                const cdata_js = jsNewString(ctx, input[c_start..c_end]);
                defer JS_FreeValue(ctx, cdata_js);
                const create_fn = JS_GetPropertyStr(ctx, doc, "createCDATASection");
                defer JS_FreeValue(ctx, create_fn);
                let cdata_node = jsUndefined();
                if (JS_IsFunction(ctx, create_fn)) {
                    let args: [1]JSValue = [cdata_js];
                    cdata_node = JS_Call(ctx, create_fn, doc, 1, unsafe { @ptrCast(&args[0]) });
                } else {
                    cdata_node = JS_NewObject(ctx);
                    * = JS_SetPropertyStr(ctx, cdata_node, "nodeType", jsInt(4));
                    * = JS_SetPropertyStr(ctx, cdata_node, "nodeName", jsNewString(ctx, "#cdata-section"));
                    * = JS_SetPropertyStr(ctx, cdata_node, "data", JS_DupValue(ctx, cdata_js));
                    * = JS_SetPropertyStr(ctx, cdata_node, "textContent", JS_DupValue(ctx, cdata_js));
                    * = JS_SetPropertyStr(ctx, cdata_node, "ownerDocument", JS_DupValue(ctx, doc));
                }
                appendXmlChild(ctx, doc, &stack, cdata_node);
                JS_FreeValue(ctx, cdata_node);
            }
        } else if (tok_kind == 4) {
            const raw_pi = input[c_start..c_end];
            let sp_opt: usize? = null;
            let k: usize = 0;
            while (k < raw_pi.len) : (k += 1) {
                if (isAsciiWs(raw_pi[k])) {
                    sp_opt = k;
                    break;
                }
            }
            const pi_target = if (sp := sp_opt) raw_pi[0..sp] else raw_pi;
            let pi_data: []const u8 = if (sp := sp_opt) raw_pi[sp + 1 ..] else "";
            pi_data = std.mem.trimStart(u8, pi_data, " \t\n\r");
            if (!eqlIgnoreCase(pi_target, "xml")) {
                const pi_ctor = JS_GetPropertyStr(ctx, global, "ProcessingInstruction");
                defer JS_FreeValue(ctx, pi_ctor);
                const tgt_js = jsNewString(ctx, pi_target);
                defer JS_FreeValue(ctx, tgt_js);
                const dat_js = jsNewString(ctx, pi_data);
                defer JS_FreeValue(ctx, dat_js);
                let pi_node = jsUndefined();
                if (JS_IsFunction(ctx, pi_ctor)) {
                    let args: [2]JSValue = [tgt_js, dat_js];
                    pi_node = JS_CallConstructor(ctx, pi_ctor, 2, unsafe { @ptrCast(&args[0]) });
                } else {
                    pi_node = JS_NewObject(ctx);
                    * = JS_SetPropertyStr(ctx, pi_node, "nodeType", jsInt(7));
                    * = JS_SetPropertyStr(ctx, pi_node, "nodeName", JS_DupValue(ctx, tgt_js));
                    * = JS_SetPropertyStr(ctx, pi_node, "target", JS_DupValue(ctx, tgt_js));
                    * = JS_SetPropertyStr(ctx, pi_node, "data", JS_DupValue(ctx, dat_js));
                    * = JS_SetPropertyStr(ctx, pi_node, "textContent", JS_DupValue(ctx, dat_js));
                }
                * = JS_SetPropertyStr(ctx, pi_node, "ownerDocument", JS_DupValue(ctx, doc));
                appendXmlChild(ctx, doc, &stack, pi_node);
                JS_FreeValue(ctx, pi_node);
            }
        } else if (tok_kind == 5) {
            const end_tag = input[tag_start..tag_end];
            if (!is_html) {
                if (stack.items.len <= 1) {
                    xml_error = true;
                    break;
                }
                const top_el = stack.items[stack.items.len - 1];
                const t_s = getPropOwnedStr(ctx, alloc, top_el, "tagName");
                defer if (ts := t_s) alloc.free(ts);
                const exact_match = if (ts := t_s) std.mem.eql(u8, ts, end_tag) else false;
                if (!exact_match) {
                    xml_error = true;
                    break;
                }
                const pop_i = stack.items.len - 1;
                JS_FreeValue(ctx, stack.items[pop_i]);
                nsScopeDeinit(alloc, &ns_stack.items[pop_i]);
                stack.shrinkRetainingCapacity(pop_i);
                ns_stack.shrinkRetainingCapacity(pop_i);
            } else {
                let idx = stack.items.len - 1;
                while (idx > 0) : (idx -= 1) {
                    const s_el = stack.items[idx];
                    const t_s = getPropOwnedStr(ctx, alloc, s_el, "tagName");
                    defer if (ts := t_s) alloc.free(ts);
                    const l_s = getPropOwnedStr(ctx, alloc, s_el, "localName");
                    defer if (ls := l_s) alloc.free(ls);
                    const match_tag = if (ts := t_s) std.mem.eql(u8, ts, end_tag) else false;
                    const match_loc = if (ls := l_s) eqlIgnoreCase(ls, end_tag) else false;
                    if (match_tag || match_loc) {
                        let pop_i = stack.items.len - 1;
                        while (pop_i >= idx) : (pop_i -= 1) {
                            JS_FreeValue(ctx, stack.items[pop_i]);
                            nsScopeDeinit(alloc, &ns_stack.items[pop_i]);
                        }
                        stack.shrinkRetainingCapacity(idx);
                        ns_stack.shrinkRetainingCapacity(idx);
                        break;
                    }
                }
            }
        } else if (tok_kind == 6) {
            const tag_name = input[tag_start..tag_end];
            const attr_str = input[attr_start..attr_end];
            if (!is_html && !isValidXmlQName(tag_name)) {
                xml_error = true;
                break;
            }
            let scope = nsScopeClone(alloc, &ns_stack.items[ns_stack.items.len - 1]) catch break;
            let ns_decls: std.ArrayListUnmanaged(ParsedAttr) = .empty;
            let other_attrs: std.ArrayListUnmanaged(ParsedAttr) = .empty;
            defer {
                for (a of ns_decls.items) alloc.free(a.val);
                ns_decls.deinit(alloc);
                for (a of other_attrs.items) alloc.free(a.val);
                other_attrs.deinit(alloc);
            }
            const attrs_ok = parseAttrsIntoListsStrict(alloc, attr_str, !is_html, custom_entities.items, &scope, &ns_decls, &other_attrs) catch false;
            if (!attrs_ok) {
                nsScopeDeinit(alloc, &scope);
                xml_error = true;
                break;
            }

            const colon_opt = std.mem.indexOfScalar(u8, tag_name, ':');
            const el_prefix: []const u8 = if (ci := colon_opt) tag_name[0..ci] else "";
            const el_ns = nsScopeLookup(&scope, el_prefix);
            if (!is_html && el_prefix.len > 0 && el_ns == null) {
                nsScopeDeinit(alloc, &scope);
                xml_error = true;
                break;
            }
            if (!is_html) {
                let bad_attr_ns = false;
                for (a of other_attrs.items) {
                    if (ac := std.mem.indexOfScalar(u8, a.name, ':')) {
                        if (nsScopeLookup(&scope, a.name[0..ac]) == null) {
                            bad_attr_ns = true;
                            break;
                        }
                    }
                }
                if (bad_attr_ns) {
                    nsScopeDeinit(alloc, &scope);
                    xml_error = true;
                    break;
                }
            }
            const ns_js = if (ens := el_ns) jsNewString(ctx, ens) else jsNull();
            defer JS_FreeValue(ctx, ns_js);
            const tag_js = jsNewString(ctx, tag_name);
            defer JS_FreeValue(ctx, tag_js);
            const el = callDocMethod2(ctx, doc, "createElementNS", ns_js, tag_js);

            if (jsIsObject(el)) {
                const set_ns_fn = JS_GetPropertyStr(ctx, el, "setAttributeNS");
                defer JS_FreeValue(ctx, set_ns_fn);
                const set_fn = JS_GetPropertyStr(ctx, el, "setAttribute");
                defer JS_FreeValue(ctx, set_fn);
                const xmlns_ns_js = jsNewString(ctx, "http://www.w3.org/2000/xmlns/");
                defer JS_FreeValue(ctx, xmlns_ns_js);

                for (d of ns_decls.items) {
                    if (JS_IsFunction(ctx, set_ns_fn)) {
                        const k_js = jsNewString(ctx, d.name);
                        const v_js = jsNewString(ctx, d.val);
                        let args: [3]JSValue = [xmlns_ns_js, k_js, v_js];
                        const r = JS_Call(ctx, set_ns_fn, el, 3, unsafe { @ptrCast(&args[0]) });
                        JS_FreeValue(ctx, r);
                        JS_FreeValue(ctx, k_js);
                        JS_FreeValue(ctx, v_js);
                    }
                }
                for (a of other_attrs.items) {
                    const a_colon = std.mem.indexOfScalar(u8, a.name, ':');
                    if (ac := a_colon) {
                        if (JS_IsFunction(ctx, set_ns_fn)) {
                            const ans = nsScopeLookup(&scope, a.name[0..ac]);
                            const ans_js = if (ans_s := ans) jsNewString(ctx, ans_s) else jsNull();
                            const k_js = jsNewString(ctx, a.name);
                            const v_js = jsNewString(ctx, a.val);
                            let args: [3]JSValue = [ans_js, k_js, v_js];
                            const r = JS_Call(ctx, set_ns_fn, el, 3, unsafe { @ptrCast(&args[0]) });
                            JS_FreeValue(ctx, r);
                            JS_FreeValue(ctx, ans_js);
                            JS_FreeValue(ctx, k_js);
                            JS_FreeValue(ctx, v_js);
                        }
                    } else if (JS_IsFunction(ctx, set_fn)) {
                        const k_js = jsNewString(ctx, a.name);
                        const v_js = jsNewString(ctx, a.val);
                        let args: [2]JSValue = [k_js, v_js];
                        const r = JS_Call(ctx, set_fn, el, 2, unsafe { @ptrCast(&args[0]) });
                        JS_FreeValue(ctx, r);
                        JS_FreeValue(ctx, k_js);
                        JS_FreeValue(ctx, v_js);
                    }
                }
            }

            if (stack.items.len == 1) {
                appendXmlChild(ctx, doc, &stack, el);
                * = JS_SetPropertyStr(ctx, doc, "documentElement", JS_DupValue(ctx, el));
            } else {
                appendXmlChild(ctx, doc, &stack, el);
            }

            if (!self_closing) {
                stack.append(alloc, el) catch JS_FreeValue(ctx, el);
                ns_stack.append(alloc, scope) catch nsScopeDeinit(alloc, &scope);
            } else {
                JS_FreeValue(ctx, el);
                nsScopeDeinit(alloc, &scope);
            }
        }
    }

    if (last_index < input.len && stack.items.len > 1) {
        const text = unescapeEntitiesAlloc(alloc, input[last_index..]) catch "";
        defer if (text.len > 0) alloc.free(text);
        if (text.len > 0) {
            const t_js = jsNewString(ctx, text);
            defer JS_FreeValue(ctx, t_js);
            const t_node = callDocMethod1(ctx, doc, "createTextNode", t_js);
            appendXmlChild(ctx, doc, &stack, t_node);
            JS_FreeValue(ctx, t_node);
        }
    }

    if (!is_html) {
        const doc_el = JS_GetPropertyStr(ctx, doc, "documentElement");
        const has_doc_el = !jsIsNull(doc_el) && !jsIsUndefined(doc_el) && jsToBool(ctx, doc_el);
        JS_FreeValue(ctx, doc_el);
        if (xml_error || stack.items.len != 1 || !has_doc_el) {
            * = JS_SetPropertyStr(ctx, doc, "_children", JS_NewArray(ctx));
            const err_ns = jsNewString(ctx, "http://www.mozilla.org/newlayout/xml/parsererror.xml");
            defer JS_FreeValue(ctx, err_ns);
            const err_tag = jsNewString(ctx, "parsererror");
            defer JS_FreeValue(ctx, err_tag);
            const err_el = callDocMethod2(ctx, doc, "createElementNS", err_ns, err_tag);
            if (jsIsObject(err_el)) {
                * = JS_SetPropertyStr(ctx, err_el, "textContent", jsNewString(ctx, "XML Parsing Error"));
                * = JS_SetPropertyStr(ctx, err_el, "parentNode", JS_DupValue(ctx, doc));
                const ch = JS_GetPropertyStr(ctx, doc, "_children");
                defer JS_FreeValue(ctx, ch);
                if (jsIsObject(ch)) {
                    const push_fn = JS_GetPropertyStr(ctx, ch, "push");
                    defer JS_FreeValue(ctx, push_fn);
                    if (JS_IsFunction(ctx, push_fn)) {
                        let args: [1]JSValue = [err_el];
                        const r = JS_Call(ctx, push_fn, ch, 1, unsafe { @ptrCast(&args[0]) });
                        JS_FreeValue(ctx, r);
                    }
                }
                * = JS_SetPropertyStr(ctx, doc, "documentElement", err_el);
            } else {
                JS_FreeValue(ctx, err_el);
            }
        }
    }

    if (jsIsObject(doc)) {
        const root_el = JS_GetPropertyStr(ctx, doc, "documentElement");
        if (jsIsObject(root_el)) {
            const cpn = JS_GetPropertyStr(ctx, root_el, "_parentNode");
            if (jsIsUndefined(cpn)) {
                * = JS_DefinePropertyValueStr(ctx, root_el, "_parentNode", JS_DupValue(ctx, doc), 3);
            }
            JS_FreeValue(ctx, cpn);
        }
        JS_FreeValue(ctx, root_el);
    }

    return doc;
}

@c fn qjs_domparser_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_domparser_class_id)) {
        const data = unsafe { @as(*DomParserData, @ptrCast(ptr)) };
        std.heap.c_allocator.destroy(data);
    }
}

@c fn qjs_xmlserializer_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_xmlserializer_class_id)) {
        const data = unsafe { @as(*XmlSerializerData, @ptrCast(ptr)) };
        std.heap.c_allocator.destroy(data);
    }
}

@c fn qjs_domparser_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'DOMParser': Please use the 'new' operator.");
    }
    const alloc = std.heap.c_allocator;
    let data = alloc.create(DomParserData) catch return jsException();
    data.* = DomParserData { dummy: 0 };
    const obj = JS_NewObjectClass(ctx, g_domparser_class_id);
    if (jsIsException(obj)) {
        alloc.destroy(data);
        return obj;
    }
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

@c fn qjs_xmlserializer_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'XMLSerializer': Please use the 'new' operator.");
    }
    const alloc = std.heap.c_allocator;
    let data = alloc.create(XmlSerializerData) catch return jsException();
    data.* = XmlSerializerData { dummy: 0 };
    const obj = JS_NewObjectClass(ctx, g_xmlserializer_class_id);
    if (jsIsException(obj)) {
        alloc.destroy(data);
        return obj;
    }
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

fn getRealmHrefIfNotBlank(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8): ([]u8)? {
    if (!jsIsObject(obj)) return null;
    const val = JS_GetPropertyStr(ctx, obj, prop);
    defer JS_FreeValue(ctx, val);
    if (jsIsUndefined(val) || jsIsNull(val) || !jsToBool(ctx, val)) return null;
    const alloc = std.heap.c_allocator;
    const s = jsValToOwnedSlice(ctx, alloc, val) catch return null;
    if (std.mem.eql(u8, s, "about:blank")) {
        alloc.free(s);
        return null;
    }
    return s;
}

@c fn qjs_domparser_parse_from_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_domparser_class_id) == null) return jsException();
    if (!webidlRequireArgc(ctx, argc, 2, "DOMParser", "parseFromString")) return jsException();

    const doc = parseDocumentNative(ctx, unsafe { argv[0] }, unsafe { argv[1] });
    if (jsIsException(doc)) return doc;

    const alloc = std.heap.c_allocator;
    let realm_url: ([]u8)? = null;
    defer if (ru := realm_url) alloc.free(ru);

    const realm_doc = JS_GetPropertyStr(ctx, this_val, "_realmDocument");
    defer JS_FreeValue(ctx, realm_doc);
    if (jsIsObject(realm_doc)) {
        realm_url = getRealmHrefIfNotBlank(ctx, realm_doc, "URL");
    }
    const realm_win = JS_GetPropertyStr(ctx, this_val, "_realmWindow");
    defer JS_FreeValue(ctx, realm_win);
    if (realm_url == null && jsIsObject(realm_win)) {
        const rw_doc = JS_GetPropertyStr(ctx, realm_win, "document");
        defer JS_FreeValue(ctx, rw_doc);
        realm_url = getRealmHrefIfNotBlank(ctx, rw_doc, "URL");
        if (realm_url == null) {
            const rw_loc = JS_GetPropertyStr(ctx, realm_win, "location");
            defer JS_FreeValue(ctx, rw_loc);
            realm_url = getRealmHrefIfNotBlank(ctx, rw_loc, "href");
        }
    }
    if (realm_url == null) {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const g_doc = JS_GetPropertyStr(ctx, global, "document");
        defer JS_FreeValue(ctx, g_doc);
        realm_url = getRealmHrefIfNotBlank(ctx, g_doc, "URL");
        if (realm_url == null) {
            const g_loc = JS_GetPropertyStr(ctx, global, "location");
            defer JS_FreeValue(ctx, g_loc);
            realm_url = getRealmHrefIfNotBlank(ctx, g_loc, "href");
        }
    }

    if (ru := realm_url) {
        if (jsIsObject(doc)) {
            * = JS_SetPropertyStr(ctx, doc, "URL", jsNewString(ctx, ru));
            * = JS_SetPropertyStr(ctx, doc, "documentURI", jsNewString(ctx, ru));
            * = JS_SetPropertyStr(ctx, doc, "baseURI", jsNewString(ctx, ru));
        }
    }

    if (jsIsObject(doc)) {
        const root_el = JS_GetPropertyStr(ctx, doc, "documentElement");
        if (jsIsObject(root_el)) {
            const cpn = JS_GetPropertyStr(ctx, root_el, "_parentNode");
            if (jsIsUndefined(cpn)) {
                * = JS_DefinePropertyValueStr(ctx, root_el, "_parentNode", JS_DupValue(ctx, doc), 3);
            }
            JS_FreeValue(ctx, cpn);
        }
        JS_FreeValue(ctx, root_el);
    }

    return doc;
}

@c fn qjs_xmlserializer_serialize_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_xmlserializer_class_id) == null) return jsException();
    const root = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    let out: std.ArrayListUnmanaged(u8) = .empty;
    defer out.deinit(alloc);
    const ok = serializeXmlNodeToBuf(ctx, alloc, root, null, &out) catch return jsException();
    if (!ok) return jsException();
    return jsNewString(ctx, out.items);
}

@c fn qjs_capsurf_serialize_html_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "");
    const alloc = std.heap.c_allocator;
    let out: std.ArrayListUnmanaged(u8) = .empty;
    defer out.deinit(alloc);
    serializeHtmlNodeToBuf(ctx, alloc, unsafe { argv[0] }, &out) catch return jsException();
    return jsNewString(ctx, out.items);
}

@c fn qjs_capsurf_serialize_xml_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "");
    const alloc = std.heap.c_allocator;
    let parent_ns: ([]u8)? = null;
    defer if (pns := parent_ns) alloc.free(pns);
    if (argc >= 2) {
        const pns_val = unsafe { argv[1] };
        if (!jsIsUndefined(pns_val) && !jsIsNull(pns_val)) {
            parent_ns = jsValToOwnedSlice(ctx, alloc, pns_val) catch null;
        }
    }
    let pns_slice: ([]const u8)? = null;
    if (pns := parent_ns) {
        pns_slice = pns;
    }
    let require_wf = false;
    if (argc >= 3) {
        require_wf = jsToBool(ctx, unsafe { argv[2] });
    }
    let out: std.ArrayListUnmanaged(u8) = .empty;
    defer out.deinit(alloc);
    let init_scope = nsScopeInitDefault(alloc) catch return jsException();
    defer nsScopeDeinit(alloc, &init_scope);
    let gen_idx: u32 = 1;
    const ok = serializeXmlNodeToBufEx(ctx, alloc, unsafe { argv[0] }, pns_slice, &init_scope, &gen_idx, require_wf, &out) catch return jsException();
    if (!ok) return jsException();
    return jsNewString(ctx, out.items);
}

@c fn qjs_capsurf_validate_xml_fragment(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(true);
    const alloc = std.heap.c_allocator;
    const raw = jsValToOwnedSlice(ctx, alloc, unsafe { argv[0] }) catch return jsBool(false);
    defer alloc.free(raw);
    const ok = validateXmlFragmentWellFormed(alloc, raw) catch false;
    return jsBool(ok);
}

@c fn qjs_capsurf_unescape_entities(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "");
    const alloc = std.heap.c_allocator;
    const s = jsValToOwnedSlice(ctx, alloc, unsafe { argv[0] }) catch return jsException();
    defer alloc.free(s);
    const out = unescapeEntitiesAlloc(alloc, s) catch return jsException();
    defer alloc.free(out);
    return jsNewString(ctx, out);
}

pub fn registerDomParserAndSerializer(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    if (g_domparser_class_id == 0) {
        * = JS_NewClassID(rt, &g_domparser_class_id);
    }
    let dp_def = JSClassDef {
        class_name: "DOMParser",
        finalizer: qjs_domparser_finalizer,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_domparser_class_id, &dp_def);
    webidlRegisterDescriptor(g_domparser_class_id, 0, "DOMParser");

    const dp_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, dp_proto, "parseFromString", qjs_domparser_parse_from_string, 2);
    webidlDefineToStringTag(ctx, dp_proto, "DOMParser");
    JS_SetClassProto(ctx, g_domparser_class_id, dp_proto);
    const dp_ctor = JS_NewCFunction2(ctx, qjs_domparser_ctor, "DOMParser", 0, JS_CFUNC_constructor, 0);
    JS_SetConstructor(ctx, dp_ctor, dp_proto);
    * = JS_DefinePropertyValueStr(ctx, global_obj, "DOMParser", dp_ctor, JS_PROP_C_W_E);

    if (g_xmlserializer_class_id == 0) {
        * = JS_NewClassID(rt, &g_xmlserializer_class_id);
    }
    let xs_def = JSClassDef {
        class_name: "XMLSerializer",
        finalizer: qjs_xmlserializer_finalizer,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_xmlserializer_class_id, &xs_def);
    webidlRegisterDescriptor(g_xmlserializer_class_id, 0, "XMLSerializer");

    const xs_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, xs_proto, "serializeToString", qjs_xmlserializer_serialize_to_string, 1);
    webidlDefineToStringTag(ctx, xs_proto, "XMLSerializer");
    JS_SetClassProto(ctx, g_xmlserializer_class_id, xs_proto);
    const xs_ctor = JS_NewCFunction2(ctx, qjs_xmlserializer_ctor, "XMLSerializer", 0, JS_CFUNC_constructor, 0);
    JS_SetConstructor(ctx, xs_ctor, xs_proto);
    * = JS_DefinePropertyValueStr(ctx, global_obj, "XMLSerializer", xs_ctor, JS_PROP_C_W_E);

    webidlDefineMethod(ctx, global_obj, "__capsurf_serializeHtmlNode", qjs_capsurf_serialize_html_node, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_serializeXmlNode", qjs_capsurf_serialize_xml_node, 3);
    webidlDefineMethod(ctx, global_obj, "__capsurf_validateXmlFragment", qjs_capsurf_validate_xml_fragment, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_unescapeEntities", qjs_capsurf_unescape_entities, 1);
}
