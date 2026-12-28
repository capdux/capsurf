// src/js/impl/html_shim_parser_impl.cp
// Native CP implementation for lightweight HTML/XML shim parser classes:
// ParsedText, ParsedComment, ParsedDocumentType, ParsedFragment,
// ParsedElement, ParsedDocument, parseHTML, parseHTMLFragment.

import { OwnedBytes, ManagedVec } from "cap:col";

import {
    JSRuntime,
    JSContext,
    JSValue,
    JSPropertyDescriptor,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_BOOL,
    JS_TAG_NULL,
    JS_TAG_UNDEFINED,
    JS_NewObject,
    JS_NewArray,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetProperty,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    JS_DupValue,
    JS_IsArray,
    JS_IsFunction,
    JS_NewAtom,
    JS_FreeAtom,
    JS_ValueToAtom,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_WRITABLE,
    JS_PROP_C_W_E,
    jsInt,
    jsBool,
    jsUndefined,
    jsNull,
    jsException,
    JS_GetException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
    jsNewString,
    jsToBool,
} from "../qjs_engine.cp";
import {
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
} from "../webidl_runtime.cp";

@c {
    "quickjs.h",
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
    fn JS_HasProperty(ctx: *JSContext, this_obj: JSValue, prop: u32): i32;
    fn JS_GetOwnProperty(ctx: *JSContext, desc: *JSPropertyDescriptor, obj: JSValue, prop: u32): i32;
}

const NODE_ELEMENT: i32 = 1;
const NODE_TEXT: i32 = 3;
const NODE_CDATA_SECTION: i32 = 4;
const NODE_PROCESSING_INSTRUCTION: i32 = 7;
const NODE_COMMENT: i32 = 8;
const NODE_DOCUMENT: i32 = 9;
const NODE_DOCUMENT_TYPE: i32 = 10;
const NODE_DOCUMENT_FRAGMENT: i32 = 11;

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
    entries: ManagedVec<NsEntry>,
}

struct AttrPair {
    name: []u8,
    val: []u8,
}

// ============================================================================
// Low-level JSValue & String Helpers
// ============================================================================

fn jsIsObject(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn jsIsString(v: JSValue): bool {
    return v.tag == JS_TAG_STRING;
}

fn jsIsNumber(v: JSValue): bool {
    return v.tag == JS_TAG_INT || v.tag == 8;
}

fn jsValToOwnedSlice(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): ([]u8)! {
    let len: usize = 0;
    const ptr_opt = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr_opt == null) return error.OutOfMemory;
    const ptr = ptr_opt.?;
    defer JS_FreeCString(ctx, ptr);
    const out = try unsafe { alloc.alloc(u8, len) };
    if (len > 0) {
        unsafe {
            @memcpy(out, ptr[0..len]);
        }
    }
    return out;
}

fn getGlobalProp(ctx: *JSContext, name: [*c]const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    return JS_GetPropertyStr(ctx, g, name);
}

fn callMethod0(ctx: *JSContext, obj: JSValue, name: [*c]const u8): JSValue {
    const fn_val = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_Call(ctx, fn_val, obj, 0, unsafe { @ptrCast(&dummy[0]) });
}

fn callMethod1(ctx: *JSContext, obj: JSValue, name: [*c]const u8, a0: JSValue): JSValue {
    const fn_val = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [1]JSValue = [a0];
    return JS_Call(ctx, fn_val, obj, 1, unsafe { @ptrCast(&args[0]) });
}

fn callMethod2(ctx: *JSContext, obj: JSValue, name: [*c]const u8, a0: JSValue, a1: JSValue): JSValue {
    const fn_val = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [2]JSValue = [a0, a1];
    return JS_Call(ctx, fn_val, obj, 2, unsafe { @ptrCast(&args[0]) });
}

fn callMethod3(ctx: *JSContext, obj: JSValue, name: [*c]const u8, a0: JSValue, a1: JSValue, a2: JSValue): JSValue {
    const fn_val = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [3]JSValue = [a0, a1, a2];
    return JS_Call(ctx, fn_val, obj, 3, unsafe { @ptrCast(&args[0]) });
}

fn getNodeTypeInt(ctx: *JSContext, node: JSValue): i32 {
    if (!jsIsObject(node)) return 0;
    const nt = JS_GetPropertyStr(ctx, node, "nodeType");
    defer JS_FreeValue(ctx, nt);
    if (nt.tag == JS_TAG_INT) {
        return @as(i32, @truncate(@as(i64, @bitCast(nt.u.uint64))));
    }
    return 0;
}

fn jsSameValue(a: JSValue, b: JSValue): bool {
    return a.tag == b.tag && a.u.uint64 == b.u.uint64;
}

fn jsArrayLen(ctx: *JSContext, arr: JSValue): u32 {
    if (!jsIsObject(arr)) return 0;
    const len_v = JS_GetPropertyStr(ctx, arr, "length");
    defer JS_FreeValue(ctx, len_v);
    if (len_v.tag == JS_TAG_INT) {
        const iv: i32 = @truncate(@as(i64, @bitCast(len_v.u.uint64)));
        if (iv >= 0) return @intCast(iv);
    }
    return 0;
}

fn jsArrayIndexOf(ctx: *JSContext, arr: JSValue, target: JSValue): i32 {
    const len = jsArrayLen(ctx, arr);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, arr, i);
        const eq = jsSameValue(item, target);
        JS_FreeValue(ctx, item);
        if (eq) return @intCast(i);
    }
    return -1;
}

fn jsArrayPush(ctx: *JSContext, arr: JSValue, item: JSValue) {
    const push_fn = JS_GetPropertyStr(ctx, arr, "push");
    defer JS_FreeValue(ctx, push_fn);
    if (JS_IsFunction(ctx, push_fn)) {
        let args: [1]JSValue = [item];
        const res = JS_Call(ctx, push_fn, arr, 1, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, res);
    } else {
        const len = jsArrayLen(ctx, arr);
        * = JS_SetPropertyUint32(ctx, arr, len, JS_DupValue(ctx, item));
    }
}

fn jsArraySpliceRemove(ctx: *JSContext, arr: JSValue, idx: u32) {
    const splice_fn = JS_GetPropertyStr(ctx, arr, "splice");
    defer JS_FreeValue(ctx, splice_fn);
    if (JS_IsFunction(ctx, splice_fn)) {
        let args: [2]JSValue = [jsInt(@intCast(idx)), jsInt(1)];
        const res = JS_Call(ctx, splice_fn, arr, 2, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, res);
    }
}

fn jsArraySpliceInsert(ctx: *JSContext, arr: JSValue, idx: u32, item: JSValue) {
    const splice_fn = JS_GetPropertyStr(ctx, arr, "splice");
    defer JS_FreeValue(ctx, splice_fn);
    if (JS_IsFunction(ctx, splice_fn)) {
        let args: [3]JSValue = [jsInt(@intCast(idx)), jsInt(0), item];
        const res = JS_Call(ctx, splice_fn, arr, 3, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, res);
    }
}

fn newJsMap(ctx: *JSContext): JSValue {
    const map_ctor = getGlobalProp(ctx, "Map");
    defer JS_FreeValue(ctx, map_ctor);
    if (JS_IsFunction(ctx, map_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const m = JS_CallConstructor(ctx, map_ctor, 0, unsafe { @ptrCast(&dummy[0]) });
        if (!jsIsException(m)) return m;
        JS_FreeValue(ctx, m);
    }
    return JS_NewObject(ctx);
}

fn newJsNodeList(ctx: *JSContext, arr: JSValue): JSValue {
    const make_fn = getGlobalProp(ctx, "__capsurf_makeLiveNodeList");
    defer JS_FreeValue(ctx, make_fn);
    if (JS_IsFunction(ctx, make_fn)) {
        let args: [1]JSValue = [arr];
        const nl = JS_Call(ctx, make_fn, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
        if (!jsIsException(nl)) return nl;
        JS_FreeValue(ctx, nl);
    }
    return JS_DupValue(ctx, arr);
}

fn newEmptyNodeList(ctx: *JSContext): JSValue {
    const arr = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, arr);
    return newJsNodeList(ctx, arr);
}

fn registerParsedNodeHelper(ctx: *JSContext, node: JSValue) {
    if (!jsIsObject(node)) return;
    const reg = getGlobalProp(ctx, "__parsedNodeRegistry");
    defer JS_FreeValue(ctx, reg);
    if (jsIsObject(reg)) {
        const res = callMethod1(ctx, reg, "add", node);
        JS_FreeValue(ctx, res);
    }
}

fn newProtoInstance(ctx: *JSContext, new_target: JSValue, global_ctor_name: [*c]const u8): JSValue {
    let proto = jsUndefined();
    if (jsIsObject(new_target) || JS_IsFunction(ctx, new_target)) {
        proto = JS_GetPropertyStr(ctx, new_target, "prototype");
    }
    if (!jsIsObject(proto)) {
        JS_FreeValue(ctx, proto);
        const ctor = getGlobalProp(ctx, global_ctor_name);
        defer JS_FreeValue(ctx, ctor);
        proto = JS_GetPropertyStr(ctx, ctor, "prototype");
    }
    const obj = JS_NewObject(ctx);
    if (!jsIsException(obj) && jsIsObject(proto)) {
        * = JS_SetPrototype(ctx, obj, proto);
    }
    JS_FreeValue(ctx, proto);
    return obj;
}

fn isHtmlDocContext(ctx: *JSContext, node: JSValue): bool {
    const ns = JS_GetPropertyStr(ctx, node, "namespaceURI");
    defer JS_FreeValue(ctx, ns);
    const alloc = std.heap.c_allocator;
    if (jsIsString(ns)) {
        const ns_s = jsValToOwnedSlice(ctx, alloc, ns) catch return false;
        defer unsafe { alloc.free(ns_s); }
        if (!std.mem.eql(u8, ns_s, "http://www.w3.org/1999/xhtml")) {
            return false;
        }
    } else if (jsIsNull(ns)) {
        return false;
    }
    const owner = JS_GetPropertyStr(ctx, node, "ownerDocument");
    defer JS_FreeValue(ctx, owner);
    if (jsIsNull(owner) || jsIsUndefined(owner) || !jsIsObject(owner)) return true;
    const ct = JS_GetPropertyStr(ctx, owner, "contentType");
    defer JS_FreeValue(ctx, ct);
    if (!jsIsString(ct)) return true;
    const s = jsValToOwnedSlice(ctx, alloc, ct) catch return true;
    defer unsafe { alloc.free(s); }
    return std.mem.eql(u8, s, "text/html");
}

fn getDocContentTypeIsHtml(ctx: *JSContext, doc: JSValue): bool {
    const ct = JS_GetPropertyStr(ctx, doc, "contentType");
    defer JS_FreeValue(ctx, ct);
    if (!jsIsString(ct)) return true;
    const alloc = std.heap.c_allocator;
    const s = jsValToOwnedSlice(ctx, alloc, ct) catch return true;
    defer unsafe { alloc.free(s); }
    return std.mem.eql(u8, s, "text/html");
}

fn getGlobalUnescape(ctx: *JSContext, alloc: std.mem.Allocator, s: []const u8): ([]u8)! {
    const fn_val = getGlobalProp(ctx, "__capsurf_unescapeEntities");
    defer JS_FreeValue(ctx, fn_val);
    if (JS_IsFunction(ctx, fn_val)) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const js_s = jsNewString(ctx, s);
        defer JS_FreeValue(ctx, js_s);
        let args: [1]JSValue = [js_s];
        const res = JS_Call(ctx, fn_val, g, 1, unsafe { @ptrCast(&args[0]) });
        defer JS_FreeValue(ctx, res);
        if (!jsIsException(res)) {
            return jsValToOwnedSlice(ctx, alloc, res);
        }
    }
    const out = try unsafe { alloc.alloc(u8, s.len) };
    @memcpy(out, s);
    return out;
}

// ============================================================================
// Pure CP String, Doctype & Selector Helpers
// ============================================================================

fn asciiLowerChar(c: u8): u8 {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

fn asciiUpperChar(c: u8): u8 {
    if (c >= 'a' && c <= 'z') return c - 32;
    return c;
}

fn toLowerAlloc(alloc: std.mem.Allocator, s: []const u8): ([]u8)! {
    let out = try unsafe { alloc.alloc(u8, s.len) };
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = asciiLowerChar(s[i]);
    }
    return out;
}

fn toUpperAlloc(alloc: std.mem.Allocator, s: []const u8): ([]u8)! {
    let out = try unsafe { alloc.alloc(u8, s.len) };
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = asciiUpperChar(s[i]);
    }
    return out;
}

fn eqlIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (asciiLowerChar(a[i]) != asciiLowerChar(b[i])) return false;
    }
    return true;
}

fn camelToDashAlloc(alloc: std.mem.Allocator, s: []const u8): ([]u8)! {
    let out = OwnedBytes.init(alloc);
    errdefer out.deinit();
    for (c of s) {
        if (c >= 'A' && c <= 'Z') {
            try out.appendByte('-');
            try out.appendByte(c + 32);
        } else {
            try out.appendByte(c);
        }
    }
    return out.toOwnedSlice();
}

fn dashToCamelAlloc(alloc: std.mem.Allocator, s: []const u8): ([]u8)! {
    let out = OwnedBytes.init(alloc);
    errdefer out.deinit();
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '-' && i + 1 < s.len && s[i + 1] >= 'a' && s[i + 1] <= 'z') {
            try out.appendByte(s[i + 1] - 32);
            i += 1;
        } else {
            try out.appendByte(s[i]);
        }
    }
    return out.toOwnedSlice();
}

fn isSupportedMimeType(mime_lower: []const u8): bool {
    if (std.mem.eql(u8, mime_lower, "text/html")) return true;
    if (std.mem.eql(u8, mime_lower, "text/xml")) return true;
    if (std.mem.eql(u8, mime_lower, "application/xml")) return true;
    if (std.mem.eql(u8, mime_lower, "application/xhtml+xml")) return true;
    if (std.mem.eql(u8, mime_lower, "image/svg+xml")) return true;
    return false;
}

fn isWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0C;
}

fn isIdentChar(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
}

fn isAttrNameChar(c: u8): bool {
    return isIdentChar(c) || c == ':';
}

fn isDoctypeLimitedQuirks(trimmed: []const u8): bool {
    if (trimmed.len < 20) return false;
    if (!eqlIgnoreCase(trimmed[0..9], "<!doctype")) return false;
    let i: usize = 9;
    if (i >= trimmed.len || !isWs(trimmed[i])) return false;
    while (i < trimmed.len && isWs(trimmed[i])) : (i += 1) {}
    if (i + 4 > trimmed.len || !eqlIgnoreCase(trimmed[i .. i + 4], "html")) return false;
    i += 4;
    if (i >= trimmed.len || !isWs(trimmed[i])) return false;
    while (i < trimmed.len && isWs(trimmed[i])) : (i += 1) {}
    if (i + 6 > trimmed.len || !eqlIgnoreCase(trimmed[i .. i + 6], "public")) return false;
    i += 6;
    if (i >= trimmed.len || !isWs(trimmed[i])) return false;
    let next_i: usize = i;
    const pub_id_opt = parseQuotedToken(trimmed, i, &next_i);
    if (pub_id_opt == null) return false;
    const pub_id = pub_id_opt.?;
    if ((pub_id.len >= 32 && eqlIgnoreCase(pub_id[0..32], "-//w3c//dtd xhtml 1.0 frameset//")) ||
        (pub_id.len >= 36 && eqlIgnoreCase(pub_id[0..36], "-//w3c//dtd xhtml 1.0 transitional//")))
    {
        return true;
    }
    if ((pub_id.len >= 32 && eqlIgnoreCase(pub_id[0..32], "-//w3c//dtd html 4.01 frameset//")) ||
        (pub_id.len >= 36 && eqlIgnoreCase(pub_id[0..36], "-//w3c//dtd html 4.01 transitional//")))
    {
        // With a system identifier -> limited-quirks mode (CSS1Compat).
        let sys_next: usize = next_i;
        if (parseQuotedToken(trimmed, next_i, &sys_next) != null) return true;
    }
    return false;
}

fn isDoctypeHtmlStrict(trimmed: []const u8): bool {
    if (trimmed.len < 15) return false;
    if (!eqlIgnoreCase(trimmed[0..9], "<!doctype")) return false;
    let i: usize = 9;
    if (i >= trimmed.len || !isWs(trimmed[i])) return false;
    while (i < trimmed.len && isWs(trimmed[i])) : (i += 1) {}
    if (i + 4 > trimmed.len) return false;
    if (!eqlIgnoreCase(trimmed[i .. i + 4], "html")) return false;
    i += 4;
    while (i < trimmed.len && isWs(trimmed[i])) : (i += 1) {}
    if (i < trimmed.len && trimmed[i] == '>') return true;
    return isDoctypeLimitedQuirks(trimmed);
}

fn parseQuotedToken(s: []const u8, idx_in: usize, out_next: *usize): ([]const u8)? {
    let i = idx_in;
    while (i < s.len && isWs(s[i])) : (i += 1) {}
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

fn parseLeadingDoctype(alloc: std.mem.Allocator, source: []const u8, is_html: bool): (DoctypeInfo?)! {
    if (source.len < 10) return null;
    if (!eqlIgnoreCase(source[0..9], "<!doctype")) return null;
    const close_idx_opt = std.mem.indexOfScalarPos(u8, source, 9, '>');
    if (close_idx_opt == null) return null;
    const close_idx = close_idx_opt.?;

    let pos: usize = 9;
    let name_slice: []const u8 = "";
    if (pos < close_idx && isWs(source[pos])) {
        while (pos < close_idx && isWs(source[pos])) : (pos += 1) {}
        const name_start = pos;
        while (pos < close_idx && !isWs(source[pos])) : (pos += 1) {}
        name_slice = source[name_start..pos];
    }

    const rest = source[pos..close_idx];
    let rpos: usize = 0;
    while (rpos < rest.len && isWs(rest[rpos])) : (rpos += 1) {}

    let pub_slice: []const u8 = "";
    let sys_slice: []const u8 = "";
    if (rpos + 6 <= rest.len && eqlIgnoreCase(rest[rpos .. rpos + 6], "public")) {
        rpos += 6;
        let next_pos: usize = rpos;
        if (q1 := parseQuotedToken(rest, rpos, &next_pos)) {
            pub_slice = q1;
            rpos = next_pos;
            if (q2 := parseQuotedToken(rest, rpos, &next_pos)) {
                sys_slice = q2;
            }
        }
    } else if (rpos + 6 <= rest.len && eqlIgnoreCase(rest[rpos .. rpos + 6], "system")) {
        rpos += 6;
        let next_pos: usize = rpos;
        if (q1 := parseQuotedToken(rest, rpos, &next_pos)) {
            sys_slice = q1;
        }
    }

    const name_out = if (is_html) try toLowerAlloc(alloc, name_slice) else try unsafe { alloc.dupe(u8, name_slice) };
    errdefer unsafe { alloc.free(name_out); }
    const pub_out = try unsafe { alloc.dupe(u8, pub_slice) };
    errdefer unsafe { alloc.free(pub_out); }
    const sys_out = try unsafe { alloc.dupe(u8, sys_slice) };
    return DoctypeInfo {
        name: name_out,
        public_id: pub_out,
        system_id: sys_out,
    };
}

fn getElAttrOwned(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, name: []const u8): ([]u8)? {
    const js_name = jsNewString(ctx, name);
    defer JS_FreeValue(ctx, js_name);
    const res = callMethod1(ctx, el, "getAttribute", js_name);
    defer JS_FreeValue(ctx, res);
    if (jsIsNull(res) || jsIsUndefined(res)) return null;
    return jsValToOwnedSlice(ctx, alloc, res) catch null;
}

fn hasElAttr(ctx: *JSContext, el: JSValue, name: []const u8): bool {
    const js_name = jsNewString(ctx, name);
    defer JS_FreeValue(ctx, js_name);
    const res = callMethod1(ctx, el, "hasAttribute", js_name);
    defer JS_FreeValue(ctx, res);
    return jsToBool(ctx, res);
}

fn matchesSimpleSelector(ctx: *JSContext, el: JSValue, raw_s: []const u8): bool {
    if (getNodeTypeInt(ctx, el) != NODE_ELEMENT) return false;
    const s = std.mem.trim(u8, raw_s, " \t\n\r");
    if (s.len == 0) return true;
    if (std.mem.eql(u8, s, "*")) return true;

    const alloc = std.heap.c_allocator;
    let rest = s;
    if (isIdentChar(rest[0])) {
        let tlen: usize = 0;
        while (tlen < rest.len && isIdentChar(rest[tlen])) : (tlen += 1) {}
        const tag = rest[0..tlen];
        rest = rest[tlen..];

        const loc_v = JS_GetPropertyStr(ctx, el, "localName");
        let el_tag_v = jsUndefined();
        if (!jsIsNull(loc_v) && !jsIsUndefined(loc_v) && jsToBool(ctx, loc_v)) {
            el_tag_v = loc_v;
        } else {
            JS_FreeValue(ctx, loc_v);
            el_tag_v = JS_GetPropertyStr(ctx, el, "tagName");
        }
        defer JS_FreeValue(ctx, el_tag_v);
        if (!jsIsString(el_tag_v)) return false;
        const el_tag = jsValToOwnedSlice(ctx, alloc, el_tag_v) catch return false;
        defer unsafe { alloc.free(el_tag); }
        if (!eqlIgnoreCase(el_tag, tag)) return false;
    }

    while (rest.len > 0) {
        if (rest[0] == '#') {
            if (rest.len < 2 || !isIdentChar(rest[1])) return false;
            let ilen: usize = 1;
            while (ilen < rest.len && isIdentChar(rest[ilen])) : (ilen += 1) {}
            const id = rest[1..ilen];
            let matched = false;
            if (attr_id := getElAttrOwned(ctx, alloc, el, "id")) {
                if (std.mem.eql(u8, attr_id, id)) matched = true;
                unsafe { alloc.free(attr_id); }
            }
            if (!matched) {
                const prop_id = JS_GetPropertyStr(ctx, el, "id");
                defer JS_FreeValue(ctx, prop_id);
                if (jsIsString(prop_id)) {
                    const pid = jsValToOwnedSlice(ctx, alloc, prop_id) catch "";
                    if (pid.len > 0) {
                        if (std.mem.eql(u8, pid, id)) matched = true;
                        unsafe { alloc.free(pid); }
                    }
                }
            }
            if (!matched) return false;
            rest = rest[ilen..];
        } else if (rest[0] == '.') {
            if (rest.len < 2 || !isIdentChar(rest[1])) return false;
            let clen: usize = 1;
            while (clen < rest.len && isIdentChar(rest[clen])) : (clen += 1) {}
            const cls = rest[1..clen];
            let cls_str_opt = getElAttrOwned(ctx, alloc, el, "class");
            if (cls_str_opt == null) {
                const cn_v = JS_GetPropertyStr(ctx, el, "className");
                defer JS_FreeValue(ctx, cn_v);
                if (jsIsString(cn_v)) {
                    cls_str_opt = jsValToOwnedSlice(ctx, alloc, cn_v) catch null;
                }
            }
            if (cls_str_opt == null) return false;
            const cls_str = cls_str_opt.?;
            defer unsafe { alloc.free(cls_str); }
            let found = false;
            let ci: usize = 0;
            while (ci < cls_str.len) {
                while (ci < cls_str.len && isWs(cls_str[ci])) : (ci += 1) {}
                const ws_start = ci;
                while (ci < cls_str.len && !isWs(cls_str[ci])) : (ci += 1) {}
                if (ci > ws_start && std.mem.eql(u8, cls_str[ws_start..ci], cls)) {
                    found = true;
                    break;
                }
            }
            if (!found) return false;
            rest = rest[clen..];
        } else if (rest[0] == '[') {
            const close_opt = std.mem.indexOfScalarPos(u8, rest, 1, ']');
            if (close_opt == null) return false;
            const close_idx = close_opt.?;
            const inside = rest[1..close_idx];
            if (inside.len == 0 || !isAttrNameChar(inside[0])) return false;
            let alen: usize = 0;
            while (alen < inside.len && isAttrNameChar(inside[alen])) : (alen += 1) {}
            const attr_name = inside[0..alen];
            if (!hasElAttr(ctx, el, attr_name)) return false;

            const rem = inside[alen..];
            if (rem.len > 0) {
                let op: []const u8 = "";
                let vstart: usize = 0;
                if (rem[0] == '=') {
                    op = "=";
                    vstart = 1;
                } else if (rem.len >= 2 && rem[1] == '=' && (rem[0] == '*' || rem[0] == '^' || rem[0] == '$')) {
                    op = rem[0..2];
                    vstart = 2;
                } else {
                    return false;
                }
                let val_part = rem[vstart..];
                if (val_part.len >= 2 && ((val_part[0] == '"' && val_part[val_part.len - 1] == '"') || (val_part[0] == '\'' && val_part[val_part.len - 1] == '\''))) {
                    val_part = val_part[1 .. val_part.len - 1];
                }
                const actual_opt = getElAttrOwned(ctx, alloc, el, attr_name);
                const actual = if (actual_opt != null) actual_opt.? else (unsafe { alloc.dupe(u8, "") } catch return false);
                defer unsafe { alloc.free(actual); }

                if (std.mem.eql(u8, op, "=")) {
                    if (!std.mem.eql(u8, actual, val_part)) return false;
                } else if (std.mem.eql(u8, op, "*=")) {
                    if (std.mem.indexOf(u8, actual, val_part) == null) return false;
                } else if (std.mem.eql(u8, op, "^=")) {
                    if (!std.mem.startsWith(u8, actual, val_part)) return false;
                } else if (std.mem.eql(u8, op, "$=")) {
                    if (!std.mem.endsWith(u8, actual, val_part)) return false;
                }
            }
            rest = rest[close_idx + 1 ..];
        } else {
            break;
        }
    }
    return true;
}

fn tokenizeSelectorCombinators(alloc: std.mem.Allocator, s: []const u8): ManagedVec<[]const u8>! {
    let tokens = ManagedVec<[]const u8>.init(alloc);
    errdefer tokens.deinit();
    let i: usize = 0;
    while (i < s.len) {
        while (i < s.len && isWs(s[i])) : (i += 1) {}
        if (i >= s.len) break;
        if (s[i] == '>' || s[i] == '+' || s[i] == '~') {
            try tokens.push(s[i .. i + 1]);
            i += 1;
            continue;
        }
        const start = i;
        let in_bracket: i32 = 0;
        let in_quote: u8 = 0;
        while (i < s.len) : (i += 1) {
            const c = s[i];
            if (in_quote != 0) {
                if (c == in_quote) in_quote = 0;
                continue;
            }
            if (c == '"' || c == '\'') {
                in_quote = c;
            } else if (c == '[') {
                in_bracket += 1;
            } else if (c == ']' && in_bracket > 0) {
                in_bracket -= 1;
            } else if (in_bracket == 0 && (isWs(c) || c == '>' || c == '+' || c == '~')) {
                break;
            }
        }
        if (i > start) {
            try tokens.push(s[start..i]);
        }
    }
    return tokens;
}

fn matchesSelectorSingle(ctx: *JSContext, el: JSValue, raw_s: []const u8): bool {
    const s = std.mem.trim(u8, raw_s, " \t\n\r");
    if (std.mem.eql(u8, s, "*")) return true;

    const alloc = std.heap.c_allocator;
    let tokens = tokenizeSelectorCombinators(alloc, s) catch return false;
    defer tokens.deinit();

    if (tokens.items.len <= 1) {
        return matchesSimpleSelector(ctx, el, s);
    }

    if (!matchesSimpleSelector(ctx, el, tokens.items[tokens.items.len - 1])) return false;

    let curr = JS_DupValue(ctx, el);
    defer JS_FreeValue(ctx, curr);

    let idx: isize = @as(isize, @intCast(tokens.items.len)) - 2;
    while (idx >= 0) {
        const uidx: usize = @intCast(idx);
        const tok = tokens.items[uidx];
        if (std.mem.eql(u8, tok, ">")) {
            idx -= 1;
            if (idx < 0) return false;
            const next_curr = JS_GetPropertyStr(ctx, curr, "parentNode");
            JS_FreeValue(ctx, curr);
            curr = next_curr;
            const pidx: usize = @intCast(idx);
            if (getNodeTypeInt(ctx, curr) != NODE_ELEMENT || !matchesSimpleSelector(ctx, curr, tokens.items[pidx])) {
                return false;
            }
            idx -= 1;
        } else if (std.mem.eql(u8, tok, "+")) {
            idx -= 1;
            if (idx < 0) return false;
            const next_curr = JS_GetPropertyStr(ctx, curr, "previousElementSibling");
            JS_FreeValue(ctx, curr);
            curr = next_curr;
            const pidx: usize = @intCast(idx);
            if (getNodeTypeInt(ctx, curr) != NODE_ELEMENT || !matchesSimpleSelector(ctx, curr, tokens.items[pidx])) {
                return false;
            }
            idx -= 1;
        } else if (std.mem.eql(u8, tok, "~")) {
            idx -= 1;
            if (idx < 0) return false;
            const pidx: usize = @intCast(idx);
            let sib = JS_GetPropertyStr(ctx, curr, "previousElementSibling");
            let matched = false;
            while (jsIsObject(sib)) {
                if (getNodeTypeInt(ctx, sib) == NODE_ELEMENT && matchesSimpleSelector(ctx, sib, tokens.items[pidx])) {
                    JS_FreeValue(ctx, curr);
                    curr = sib;
                    matched = true;
                    break;
                }
                const prev = JS_GetPropertyStr(ctx, sib, "previousElementSibling");
                JS_FreeValue(ctx, sib);
                sib = prev;
            }
            if (!matched) {
                JS_FreeValue(ctx, sib);
                return false;
            }
            idx -= 1;
        } else {
            let anc = JS_GetPropertyStr(ctx, curr, "parentNode");
            let matched = false;
            while (jsIsObject(anc)) {
                if (getNodeTypeInt(ctx, anc) == NODE_ELEMENT && matchesSimpleSelector(ctx, anc, tok)) {
                    JS_FreeValue(ctx, curr);
                    curr = anc;
                    matched = true;
                    break;
                }
                const p = JS_GetPropertyStr(ctx, anc, "parentNode");
                JS_FreeValue(ctx, anc);
                anc = p;
            }
            if (!matched) {
                JS_FreeValue(ctx, anc);
                return false;
            }
            idx -= 1;
        }
    }
    return true;
}

fn matchesSelectorStr(ctx: *JSContext, el: JSValue, sel: []const u8): bool {
    if (getNodeTypeInt(ctx, el) != NODE_ELEMENT) return false;
    const s = std.mem.trim(u8, sel, " \t\n\r");
    if (std.mem.eql(u8, s, "*")) return true;

    if (std.mem.indexOfScalar(u8, s, ',') != null) {
        let it = std.mem.splitScalar(u8, s, ',');
        while (part := it.next()) {
            if (matchesSelectorSingle(ctx, el, part)) return true;
        }
        return false;
    }
    return matchesSelectorSingle(ctx, el, s);
}

fn validateAndStripSelector(ctx: *JSContext, sel_val: JSValue, is_match: bool): JSValue {
    let cur = JS_DupValue(ctx, sel_val);
    const val_fn = getGlobalProp(ctx, "validateSelector");
    defer JS_FreeValue(ctx, val_fn);
    if (JS_IsFunction(ctx, val_fn)) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        let args: [1]JSValue = [cur];
        const next = JS_Call(ctx, val_fn, g, 1, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, cur);
        if (jsIsException(next)) return next;
        cur = next;
    }

    const strip_fn = getGlobalProp(ctx, "stripPseudoElementSelectors");
    defer JS_FreeValue(ctx, strip_fn);
    if (JS_IsFunction(ctx, strip_fn)) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        let args: [1]JSValue = [cur];
        const next = JS_Call(ctx, strip_fn, g, 1, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, cur);
        if (jsIsException(next)) return next;
        cur = next;
    }
    * = is_match;
    return cur;
}

fn checkElementMatchesSelector(ctx: *JSContext, el: JSValue, eff_val: JSValue, scope_el: JSValue): bool {
    const matcher_fn = getGlobalProp(ctx, "matchesElementSelector");
    defer JS_FreeValue(ctx, matcher_fn);
    if (JS_IsFunction(ctx, matcher_fn)) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        let args: [4]JSValue = [el, eff_val, scope_el, jsBool(true)];
        const res = JS_Call(ctx, matcher_fn, g, 4, unsafe { @ptrCast(&args[0]) });
        defer JS_FreeValue(ctx, res);
        return jsToBool(ctx, res);
    }
    const alloc = std.heap.c_allocator;
    const sel_s = jsValToOwnedSlice(ctx, alloc, eff_val) catch return false;
    defer unsafe { alloc.free(sel_s); }
    return matchesSelectorStr(ctx, el, sel_s);
}

fn getScopeElForNode(ctx: *JSContext, node: JSValue): JSValue {
    const matcher_fn = getGlobalProp(ctx, "matchesElementSelector");
    const has_matcher = JS_IsFunction(ctx, matcher_fn);
    JS_FreeValue(ctx, matcher_fn);
    if (!has_matcher) return jsNull();

    const get_root = JS_GetPropertyStr(ctx, node, "getRootNode");
    let root = jsNull();
    if (JS_IsFunction(ctx, get_root)) {
        JS_FreeValue(ctx, root);
        root = callMethod0(ctx, node, "getRootNode");
    } else {
        JS_FreeValue(ctx, root);
        root = JS_GetPropertyStr(ctx, node, "ownerDocument");
    }
    JS_FreeValue(ctx, get_root);
    if (getNodeTypeInt(ctx, root) == NODE_DOCUMENT) {
        const de = JS_GetPropertyStr(ctx, root, "documentElement");
        JS_FreeValue(ctx, root);
        return de;
    }
    return root;
}

// ============================================================================
// Subtree Adoption, Text Collection, Normalization & Doc Special Refs
// ============================================================================

fn collectParsedTextAlloc(ctx: *JSContext, alloc: std.mem.Allocator, out: *OwnedBytes, node: JSValue): ! {
    const nt = getNodeTypeInt(ctx, node);
    if (nt == NODE_TEXT || nt == NODE_CDATA_SECTION) {
        const data_v = JS_GetPropertyStr(ctx, node, "data");
        defer JS_FreeValue(ctx, data_v);
        if (!jsIsUndefined(data_v) && !jsIsNull(data_v)) {
            const s = try jsValToOwnedSlice(ctx, alloc, data_v);
            defer unsafe { alloc.free(s); }
            try out.appendSlice(s);
        }
        return;
    }
    if (nt == NODE_ELEMENT || nt == NODE_DOCUMENT_FRAGMENT || nt == NODE_DOCUMENT) {
        const kids = JS_GetPropertyStr(ctx, node, "_children");
        defer JS_FreeValue(ctx, kids);
        const len = jsArrayLen(ctx, kids);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, kids, i);
            defer JS_FreeValue(ctx, k);
            try collectParsedTextAlloc(ctx, alloc, out, k);
        }
    }
}

fn adoptParsedSubtree(ctx: *JSContext, node: JSValue, old_doc: JSValue, new_doc: JSValue) {
    if (!jsIsObject(node)) return;
    * = JS_DefinePropertyValueStr(ctx, node, "ownerDocument", JS_DupValue(ctx, new_doc), JS_PROP_C_W_E);

    if (getNodeTypeInt(ctx, node) == NODE_DOCUMENT_FRAGMENT) {
        const host = JS_GetPropertyStr(ctx, node, "host");
        const has_host = jsToBool(ctx, host);
        JS_FreeValue(ctx, host);
        if (has_host) {
            let eff_old = JS_DupValue(ctx, old_doc);
            if (jsIsObject(old_doc)) {
                const hd = JS_GetPropertyStr(ctx, old_doc, "_hostDoc");
                if (jsToBool(ctx, hd)) {
                    JS_FreeValue(ctx, eff_old);
                    eff_old = hd;
                } else {
                    JS_FreeValue(ctx, hd);
                }
            }
            let eff_new = JS_DupValue(ctx, new_doc);
            if (jsIsObject(new_doc)) {
                const hd = JS_GetPropertyStr(ctx, new_doc, "_hostDoc");
                if (jsToBool(ctx, hd)) {
                    JS_FreeValue(ctx, eff_new);
                    eff_new = hd;
                } else {
                    JS_FreeValue(ctx, hd);
                }
            }
            const diff = jsToBool(ctx, eff_old) && jsToBool(ctx, eff_new) && !jsSameValue(eff_old, eff_new);
            JS_FreeValue(ctx, eff_old);
            JS_FreeValue(ctx, eff_new);
            if (diff) {
                const sheets = JS_GetPropertyStr(ctx, node, "adoptedStyleSheets");
                if (JS_IsArray(sheets)) {
                    * = JS_SetPropertyStr(ctx, sheets, "length", jsInt(0));
                }
                JS_FreeValue(ctx, sheets);
            }
        }
    }

    const sr = JS_GetPropertyStr(ctx, node, "_shadowRoot");
    if (jsIsObject(sr)) {
        adoptParsedSubtree(ctx, sr, old_doc, new_doc);
    }
    JS_FreeValue(ctx, sr);

    let kids = JS_GetPropertyStr(ctx, node, "childNodes");
    if (!jsToBool(ctx, kids) || jsArrayLen(ctx, kids) == 0) {
        const alt_kids = JS_GetPropertyStr(ctx, node, "_children");
        if (jsIsObject(alt_kids) && jsArrayLen(ctx, alt_kids) > 0) {
            JS_FreeValue(ctx, kids);
            kids = alt_kids;
        } else {
            JS_FreeValue(ctx, alt_kids);
        }
    }
    if (jsIsObject(kids)) {
        const len = jsArrayLen(ctx, kids);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, kids, i);
            adoptParsedSubtree(ctx, k, old_doc, new_doc);
            JS_FreeValue(ctx, k);
        }
    }
    JS_FreeValue(ctx, kids);
}

fn setSubtreeOwnerDocument(ctx: *JSContext, node: JSValue, doc: JSValue) {
    if (!jsIsObject(node)) return;
    * = JS_DefinePropertyValueStr(ctx, node, "ownerDocument", JS_DupValue(ctx, doc), JS_PROP_C_W_E);
    let kids = JS_GetPropertyStr(ctx, node, "_children");
    if (!jsToBool(ctx, kids)) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, node, "childNodes");
    }
    if (jsIsObject(kids)) {
        const len = jsArrayLen(ctx, kids);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, kids, i);
            setSubtreeOwnerDocument(ctx, k, doc);
            JS_FreeValue(ctx, k);
        }
    }
    JS_FreeValue(ctx, kids);
}

fn normalizeParsedChildren(ctx: *JSContext, node: JSValue) {
    if (!jsIsObject(node)) return;
    const kids = JS_GetPropertyStr(ctx, node, "_children");
    defer JS_FreeValue(ctx, kids);
    if (!JS_IsArray(kids)) return;

    let i: u32 = 0;
    while (i < jsArrayLen(ctx, kids)) {
        const ch = JS_GetPropertyUint32(ctx, kids, i);
        if (getNodeTypeInt(ctx, ch) == NODE_TEXT) {
            const d = JS_GetPropertyStr(ctx, ch, "data");
            const alloc = std.heap.c_allocator;
            const ds = jsValToOwnedSlice(ctx, alloc, d) catch "";
            const is_empty = ds.len == 0;
            if (ds.len > 0) unsafe { alloc.free(ds); }
            JS_FreeValue(ctx, d);
            if (is_empty) {
                * = JS_DefinePropertyValueStr(ctx, ch, "_parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                JS_FreeValue(ctx, ch);
                jsArraySpliceRemove(ctx, kids, i);
                continue;
            }
            while (i + 1 < jsArrayLen(ctx, kids)) {
                const next_ch = JS_GetPropertyUint32(ctx, kids, i + 1);
                if (getNodeTypeInt(ctx, next_ch) != NODE_TEXT) {
                    JS_FreeValue(ctx, next_ch);
                    break;
                }
                const d1 = JS_GetPropertyStr(ctx, ch, "data");
                const d2 = JS_GetPropertyStr(ctx, next_ch, "data");
                const s1 = jsValToOwnedSlice(ctx, alloc, d1) catch "";
                const s2 = jsValToOwnedSlice(ctx, alloc, d2) catch "";
                JS_FreeValue(ctx, d1);
                JS_FreeValue(ctx, d2);
                const merged = unsafe { alloc.alloc(u8, s1.len + s2.len) } catch null;
                if (m := merged) {
                    if (s1.len > 0) @memcpy(m[0..s1.len], s1);
                    if (s2.len > 0) @memcpy(m[s1.len..], s2);
                    * = JS_SetPropertyStr(ctx, ch, "data", jsNewString(ctx, m));
                    unsafe { alloc.free(m); }
                }
                if (s1.len > 0) unsafe { alloc.free(s1); }
                if (s2.len > 0) unsafe { alloc.free(s2); }
                * = JS_DefinePropertyValueStr(ctx, next_ch, "_parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                JS_FreeValue(ctx, next_ch);
                jsArraySpliceRemove(ctx, kids, i + 1);
            }
            JS_FreeValue(ctx, ch);
            i += 1;
        } else {
            if (jsIsObject(ch)) {
                const ch_kids = JS_GetPropertyStr(ctx, ch, "_children");
                if (JS_IsArray(ch_kids)) {
                    normalizeParsedChildren(ctx, ch);
                }
                JS_FreeValue(ctx, ch_kids);
            }
            JS_FreeValue(ctx, ch);
            i += 1;
        }
    }
}

fn syncParsedDocSpecialRefs(ctx: *JSContext, doc: JSValue) {
    const kids = JS_GetPropertyStr(ctx, doc, "_children");
    defer JS_FreeValue(ctx, kids);
    let doc_el = jsNull();
    let dt_node = jsNull();
    const len = jsArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const ch = JS_GetPropertyUint32(ctx, kids, i);
        const nt = getNodeTypeInt(ctx, ch);
        if (jsIsNull(doc_el) && nt == NODE_ELEMENT) {
            doc_el = JS_DupValue(ctx, ch);
        }
        if (jsIsNull(dt_node) && nt == NODE_DOCUMENT_TYPE) {
            dt_node = JS_DupValue(ctx, ch);
        }
        JS_FreeValue(ctx, ch);
    }
    * = JS_SetPropertyStr(ctx, doc, "documentElement", JS_DupValue(ctx, doc_el));
    * = JS_SetPropertyStr(ctx, doc, "_doctypeNode", JS_DupValue(ctx, dt_node));
    if (jsIsNull(dt_node)) {
        * = JS_SetPropertyStr(ctx, doc, "_doctypeInfo", jsNull());
    }
    JS_FreeValue(ctx, dt_node);

    if (jsIsObject(doc_el)) {
        let head_el = jsNull();
        let body_el = jsNull();
        let el_kids = JS_GetPropertyStr(ctx, doc_el, "_children");
        if (!jsToBool(ctx, el_kids)) {
            JS_FreeValue(ctx, el_kids);
            el_kids = JS_GetPropertyStr(ctx, doc_el, "childNodes");
        }
        const klen = jsArrayLen(ctx, el_kids);
        const alloc = std.heap.c_allocator;
        let j: u32 = 0;
        while (j < klen) : (j += 1) {
            const k = JS_GetPropertyUint32(ctx, el_kids, j);
            if (getNodeTypeInt(ctx, k) == NODE_ELEMENT) {
                let tv = JS_GetPropertyStr(ctx, k, "localName");
                if (!jsToBool(ctx, tv)) {
                    JS_FreeValue(ctx, tv);
                    tv = JS_GetPropertyStr(ctx, k, "tagName");
                }
                const ts = jsValToOwnedSlice(ctx, alloc, tv) catch "";
                JS_FreeValue(ctx, tv);
                if (ts.len > 0) {
                    if (jsIsNull(head_el) && eqlIgnoreCase(ts, "head")) {
                        head_el = JS_DupValue(ctx, k);
                    }
                    if (jsIsNull(body_el) && (eqlIgnoreCase(ts, "body") || eqlIgnoreCase(ts, "frameset"))) {
                        body_el = JS_DupValue(ctx, k);
                    }
                    unsafe { alloc.free(ts); }
                }
            }
            JS_FreeValue(ctx, k);
        }
        JS_FreeValue(ctx, el_kids);
        * = JS_SetPropertyStr(ctx, doc, "head", head_el);
        * = JS_SetPropertyStr(ctx, doc, "body", body_el);
    } else {
        * = JS_SetPropertyStr(ctx, doc, "head", jsNull());
        * = JS_SetPropertyStr(ctx, doc, "body", jsNull());
    }
    JS_FreeValue(ctx, doc_el);
}

// ============================================================================
// ParsedText & ParsedComment
// ============================================================================

@c fn qjs_parsed_text_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const obj = newProtoInstance(ctx, new_target, "ParsedText");
    if (jsIsException(obj)) return obj;

    let data_js = jsNewString(ctx, "");
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] })) {
        const alloc = std.heap.c_allocator;
        const s = jsValToOwnedSlice(ctx, alloc, unsafe { argv[0] }) catch return jsException();
        defer unsafe { alloc.free(s); }
        JS_FreeValue(ctx, data_js);
        data_js = jsNewString(ctx, s);
    }
    let owner_js = jsNull();
    if (argc >= 2 && jsToBool(ctx, unsafe { argv[1] })) {
        owner_js = JS_DupValue(ctx, unsafe { argv[1] });
    }

    * = JS_DefinePropertyValueStr(ctx, obj, "nodeType", jsInt(NODE_TEXT), JS_PROP_CONFIGURABLE);
    * = JS_DefinePropertyValueStr(ctx, obj, "nodeName", jsNewString(ctx, "#text"), JS_PROP_CONFIGURABLE);
    * = JS_SetPropertyStr(ctx, obj, "data", data_js);
    * = JS_DefinePropertyValueStr(ctx, obj, "ownerDocument", owner_js, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_DefinePropertyValueStr(ctx, obj, "_parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    registerParsedNodeHelper(ctx, obj);
    return obj;
}

@c fn qjs_parsed_comment_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const obj = newProtoInstance(ctx, new_target, "ParsedComment");
    if (jsIsException(obj)) return obj;

    let data_js = jsNewString(ctx, "");
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] })) {
        const alloc = std.heap.c_allocator;
        const s = jsValToOwnedSlice(ctx, alloc, unsafe { argv[0] }) catch return jsException();
        defer unsafe { alloc.free(s); }
        JS_FreeValue(ctx, data_js);
        data_js = jsNewString(ctx, s);
    }
    let owner_js = jsNull();
    if (argc >= 2 && jsToBool(ctx, unsafe { argv[1] })) {
        owner_js = JS_DupValue(ctx, unsafe { argv[1] });
    }

    * = JS_DefinePropertyValueStr(ctx, obj, "nodeType", jsInt(NODE_COMMENT), JS_PROP_CONFIGURABLE);
    * = JS_DefinePropertyValueStr(ctx, obj, "nodeName", jsNewString(ctx, "#comment"), JS_PROP_CONFIGURABLE);
    * = JS_SetPropertyStr(ctx, obj, "data", data_js);
    * = JS_DefinePropertyValueStr(ctx, obj, "ownerDocument", owner_js, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_DefinePropertyValueStr(ctx, obj, "_parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    registerParsedNodeHelper(ctx, obj);
    return obj;
}

@c fn qjs_parsed_node_is_equal_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const node_ctor = JS_GetPropertyStr(ctx, g, "Node");
    defer JS_FreeValue(ctx, node_ctor);
    const node_proto = JS_GetPropertyStr(ctx, node_ctor, "prototype");
    defer JS_FreeValue(ctx, node_proto);
    const eq_fn = JS_GetPropertyStr(ctx, node_proto, "isEqualNode");
    defer JS_FreeValue(ctx, eq_fn);
    if (!JS_IsFunction(ctx, eq_fn)) return jsBool(false);
    return unsafe { JS_Call(ctx, eq_fn, this_val, argc, argv) };
}

@c fn qjs_parsed_doctype_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const obj = newProtoInstance(ctx, new_target, "ParsedDocumentType");
    if (jsIsException(obj)) return obj;

    const name_v = if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] })) JS_DupValue(ctx, unsafe { argv[0] }) else jsNewString(ctx, "");
    const pub_v = if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] })) JS_DupValue(ctx, unsafe { argv[1] }) else jsNewString(ctx, "");
    const sys_v = if (argc >= 3 && !jsIsUndefined(unsafe { argv[2] })) JS_DupValue(ctx, unsafe { argv[2] }) else jsNewString(ctx, "");
    const owner_v = if (argc >= 4 && jsToBool(ctx, unsafe { argv[3] })) JS_DupValue(ctx, unsafe { argv[3] }) else jsNull();

    * = JS_DefinePropertyValueStr(ctx, obj, "nodeType", jsInt(NODE_DOCUMENT_TYPE), JS_PROP_CONFIGURABLE);
    * = JS_DefinePropertyValueStr(ctx, obj, "nodeName", JS_DupValue(ctx, name_v), JS_PROP_CONFIGURABLE);
    * = JS_SetPropertyStr(ctx, obj, "name", name_v);
    * = JS_SetPropertyStr(ctx, obj, "publicId", pub_v);
    * = JS_SetPropertyStr(ctx, obj, "systemId", sys_v);
    * = JS_DefinePropertyValueStr(ctx, obj, "ownerDocument", owner_v, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_DefinePropertyValueStr(ctx, obj, "_parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_SetPropertyStr(ctx, obj, "childNodes", newEmptyNodeList(ctx));
    registerParsedNodeHelper(ctx, obj);
    return obj;
}

@c fn qjs_char_data_get_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return JS_GetPropertyStr(ctx, this_val, "data");
}

@c fn qjs_char_data_set_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = jsValToOwnedSlice(ctx, alloc, val) catch return jsException();
    defer unsafe { alloc.free(s); }
    * = JS_SetPropertyStr(ctx, this_val, "data", jsNewString(ctx, s));
    return jsUndefined();
}

@c fn qjs_char_data_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const d = JS_GetPropertyStr(ctx, this_val, "data");
    defer JS_FreeValue(ctx, d);
    const len_v = JS_GetPropertyStr(ctx, d, "length");
    return len_v;
}

@c fn qjs_node_get_parent_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const p = JS_GetPropertyStr(ctx, this_val, "_parentNode");
    if (!jsIsUndefined(p)) return p;
    JS_FreeValue(ctx, p);
    return jsNull();
}

@c fn qjs_node_get_parent_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const p = JS_GetPropertyStr(ctx, this_val, "parentNode");
    if (getNodeTypeInt(ctx, p) == NODE_ELEMENT) return p;
    JS_FreeValue(ctx, p);
    return jsNull();
}

@c fn qjs_get_undefined(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

@c fn qjs_get_empty_nodelist(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return newEmptyNodeList(ctx);
}

@c fn qjs_get_false(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsBool(false);
}

// ============================================================================
// ParsedFragment
// ============================================================================

@c fn qjs_parsed_fragment_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const obj = newProtoInstance(ctx, new_target, "ParsedFragment");
    if (jsIsException(obj)) return obj;

    let owner_js = jsNull();
    if (argc >= 1 && jsToBool(ctx, unsafe { argv[0] })) {
        owner_js = JS_DupValue(ctx, unsafe { argv[0] });
    }
    * = JS_DefinePropertyValueStr(ctx, obj, "nodeType", jsInt(NODE_DOCUMENT_FRAGMENT), JS_PROP_CONFIGURABLE);
    * = JS_DefinePropertyValueStr(ctx, obj, "nodeName", jsNewString(ctx, "#document-fragment"), JS_PROP_CONFIGURABLE);
    * = JS_DefinePropertyValueStr(ctx, obj, "ownerDocument", owner_js, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_DefinePropertyValueStr(ctx, obj, "_parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_SetPropertyStr(ctx, obj, "_children", JS_NewArray(ctx));
    registerParsedNodeHelper(ctx, obj);
    return obj;
}

@c fn qjs_container_get_child_nodes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const kids = JS_GetPropertyStr(ctx, this_val, "_children");
    defer JS_FreeValue(ctx, kids);
    return newJsNodeList(ctx, kids);
}

@c fn qjs_container_get_children(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const kids = JS_GetPropertyStr(ctx, this_val, "_children");
    defer JS_FreeValue(ctx, kids);
    const out = JS_NewArray(ctx);
    const len = jsArrayLen(ctx, kids);
    let i: u32 = 0;
    let out_i: u32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, i);
        if (getNodeTypeInt(ctx, k) == NODE_ELEMENT) {
            * = JS_SetPropertyUint32(ctx, out, out_i, k);
            out_i += 1;
        } else {
            JS_FreeValue(ctx, k);
        }
    }
    return out;
}

@c fn qjs_container_get_first_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const kids = JS_GetPropertyStr(ctx, this_val, "_children");
    defer JS_FreeValue(ctx, kids);
    if (jsArrayLen(ctx, kids) > 0) return JS_GetPropertyUint32(ctx, kids, 0);
    return jsNull();
}

@c fn qjs_container_get_last_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const kids = JS_GetPropertyStr(ctx, this_val, "_children");
    defer JS_FreeValue(ctx, kids);
    const len = jsArrayLen(ctx, kids);
    if (len > 0) return JS_GetPropertyUint32(ctx, kids, len - 1);
    return jsNull();
}

@c fn qjs_parsed_fragment_append_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1 || !jsIsObject(unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Failed to execute 'appendChild' on 'Node': parameter 1 is not of type 'Node'.");
    }
    const child = unsafe { argv[0] };
    if (getNodeTypeInt(ctx, child) == NODE_DOCUMENT_FRAGMENT) {
        let fkids = JS_GetPropertyStr(ctx, child, "childNodes");
        if (!jsToBool(ctx, fkids)) {
            JS_FreeValue(ctx, fkids);
            fkids = JS_GetPropertyStr(ctx, child, "_children");
        }
        const len = jsArrayLen(ctx, fkids);
        const alloc = std.heap.c_allocator;
        let items = unsafe { alloc.alloc(JSValue, len) } catch {
            JS_FreeValue(ctx, fkids);
            return jsException();
        };
        defer unsafe { alloc.free(items); }
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            items[i] = JS_GetPropertyUint32(ctx, fkids, i);
        }
        JS_FreeValue(ctx, fkids);
        i = 0;
        while (i < len) : (i += 1) {
            const r = callMethod1(ctx, this_val, "appendChild", items[i]);
            JS_FreeValue(ctx, items[i]);
            if (jsIsException(r)) return r;
            JS_FreeValue(ctx, r);
        }
        const ck = JS_GetPropertyStr(ctx, child, "_children");
        if (JS_IsArray(ck)) * = JS_SetPropertyStr(ctx, ck, "length", jsInt(0));
        JS_FreeValue(ctx, ck);
        return JS_DupValue(ctx, child);
    }

    const old_parent = JS_GetPropertyStr(ctx, child, "parentNode");
    if (jsIsObject(old_parent)) {
        const rm_fn = JS_GetPropertyStr(ctx, old_parent, "removeChild");
        if (JS_IsFunction(ctx, rm_fn)) {
            let args: [1]JSValue = [child];
            const res = JS_Call(ctx, rm_fn, old_parent, 1, unsafe { @ptrCast(&args[0]) });
            JS_FreeValue(ctx, res);
        }
        JS_FreeValue(ctx, rm_fn);
    }
    JS_FreeValue(ctx, old_parent);

    * = JS_DefinePropertyValueStr(ctx, child, "_parentNode", JS_DupValue(ctx, this_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    const od = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    if (jsToBool(ctx, od)) {
        * = JS_DefinePropertyValueStr(ctx, child, "ownerDocument", od, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    } else {
        JS_FreeValue(ctx, od);
        if (getNodeTypeInt(ctx, this_val) == 9) {
            * = JS_DefinePropertyValueStr(ctx, child, "ownerDocument", JS_DupValue(ctx, this_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        } else {
            const g = JS_GetGlobalObject(ctx);
            const gdoc = JS_GetPropertyStr(ctx, g, "document");
            if (jsIsObject(gdoc)) {
                * = JS_DefinePropertyValueStr(ctx, child, "ownerDocument", gdoc, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            } else {
                JS_FreeValue(ctx, gdoc);
            }
            JS_FreeValue(ctx, g);
        }
    }
    const kids = JS_GetPropertyStr(ctx, this_val, "_children");
    jsArrayPush(ctx, kids, child);
    JS_FreeValue(ctx, kids);
    return JS_DupValue(ctx, child);
}

fn parsedIsNodeConnected(ctx: *JSContext, node: JSValue): bool {
    let curr = JS_DupValue(ctx, node);
    let depth: i32 = 0;
    while (jsIsObject(curr) && depth < 1024) : (depth += 1) {
        const nt = getNodeTypeInt(ctx, curr);
        if (nt == NODE_DOCUMENT) {
            JS_FreeValue(ctx, curr);
            return true;
        }
        if (nt == NODE_DOCUMENT_FRAGMENT) {
            const host = JS_GetPropertyStr(ctx, curr, "host");
            if (jsToBool(ctx, host)) {
                JS_FreeValue(ctx, curr);
                curr = host;
                continue;
            }
            JS_FreeValue(ctx, host);
        }
        let next_c = JS_GetPropertyStr(ctx, curr, "parentNode");
        if (!jsToBool(ctx, next_c)) {
            JS_FreeValue(ctx, next_c);
            next_c = JS_GetPropertyStr(ctx, curr, "parentElement");
        }
        JS_FreeValue(ctx, curr);
        curr = next_c;
    }
    JS_FreeValue(ctx, curr);
    return false;
}

fn parsedCallNotifyDisconnectedCE(ctx: *JSContext, node: JSValue) {
    const fn_v = getGlobalProp(ctx, "notifyDisconnectedCustomElements");
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let args: [1]JSValue = [node];
    const res = JS_Call(ctx, fn_v, g, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
    } else {
        JS_FreeValue(ctx, res);
    }
}

fn parsedGetGlobalInt(ctx: *JSContext, name: [*c]const u8): i32 {
    const v = getGlobalProp(ctx, name);
    defer JS_FreeValue(ctx, v);
    if (v.tag == JS_TAG_INT) {
        return @as(i32, @truncate(@as(i64, @bitCast(v.u.uint64))));
    }
    return 0;
}

fn parsedCallNotifyConnectedCE(ctx: *JSContext, node: JSValue) {
    const fn_v = getGlobalProp(ctx, "notifyConnectedCustomElements");
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let args: [1]JSValue = [node];
    const res = JS_Call(ctx, fn_v, g, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
    } else {
        JS_FreeValue(ctx, res);
    }
}

fn parsedCallAdoptSubtree(ctx: *JSContext, node: JSValue, old_doc: JSValue, new_doc: JSValue) {
    const fn_v = getGlobalProp(ctx, "adoptSubtreeOnInsert");
    defer JS_FreeValue(ctx, fn_v);
    if (JS_IsFunction(ctx, fn_v)) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        let args: [3]JSValue = [node, old_doc, new_doc];
        const res = JS_Call(ctx, fn_v, g, 3, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(res)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        } else {
            JS_FreeValue(ctx, res);
        }
        return;
    }
    adoptParsedSubtree(ctx, node, old_doc, new_doc);
}

@c fn qjs_parsed_element_remove_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1 || !jsIsObject(unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Failed to execute 'removeChild' on 'Node': parameter 1 is not of type 'Node'.");
    }
    const child = unsafe { argv[0] };
    const nt_v = JS_GetPropertyStr(ctx, child, "nodeType");
    const is_num = jsIsNumber(nt_v);
    JS_FreeValue(ctx, nt_v);
    if (!is_num) {
        return webidlThrowTypeError(ctx, "Failed to execute 'removeChild' on 'Node': parameter 1 is not of type 'Node'.");
    }
    const kids = JS_GetPropertyStr(ctx, this_val, "_children");
    defer JS_FreeValue(ctx, kids);
    let found = false;
    let idx: i32 = -1;
    if (jsIsObject(child)) {
        const p = JS_GetPropertyStr(ctx, child, "parentNode");
        const same_p = jsSameValue(p, this_val);
        JS_FreeValue(ctx, p);
        if (same_p) {
            idx = jsArrayIndexOf(ctx, kids, child);
            if (idx >= 0) found = true;
        }
    }
    if (!found) {
        return webidlThrowDOMException(ctx, "NotFoundError: Node was not found", "NotFoundError");
    }
    const was_connected = parsedIsNodeConnected(ctx, child);
    jsArraySpliceRemove(ctx, kids, @intCast(idx));
    * = JS_DefinePropertyValueStr(ctx, child, "_parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    if (was_connected) {
        parsedCallNotifyDisconnectedCE(ctx, child);
    }
    return JS_DupValue(ctx, child);
}

@c fn qjs_parsed_element_replace_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const new_child = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const old_child = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const ins = callMethod2(ctx, this_val, "insertBefore", new_child, old_child);
    if (jsIsException(ins)) return ins;
    JS_FreeValue(ctx, ins);
    return callMethod1(ctx, this_val, "removeChild", old_child);
}

// ============================================================================
// ParsedElement
// ============================================================================

@c fn qjs_parsed_element_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const obj = newProtoInstance(ctx, new_target, "ParsedElement");
    if (jsIsException(obj)) return obj;

    const alloc = std.heap.c_allocator;
    const raw_name = if (argc >= 1) (jsValToOwnedSlice(ctx, alloc, unsafe { argv[0] }) catch return jsException()) else (unsafe { alloc.dupe(u8, "undefined") } catch return jsException());
    defer unsafe { alloc.free(raw_name); }

    const owner_js = if (argc >= 2 && jsToBool(ctx, unsafe { argv[1] })) JS_DupValue(ctx, unsafe { argv[1] }) else jsNull();
    const is_html = getDocContentTypeIsHtml(ctx, owner_js);
    const has_ns_arg = argc >= 3 && !jsIsUndefined(unsafe { argv[2] });

    * = JS_DefinePropertyValueStr(ctx, obj, "nodeType", jsInt(NODE_ELEMENT), JS_PROP_CONFIGURABLE);

    if (is_html) {
        const loc = toLowerAlloc(alloc, raw_name) catch return jsException();
        defer unsafe { alloc.free(loc); }
        * = JS_SetPropertyStr(ctx, obj, "localName", jsNewString(ctx, loc));
        if (std.mem.eql(u8, loc, "input") || std.mem.eql(u8, loc, "textarea") ||
            std.mem.eql(u8, loc, "select") || std.mem.eql(u8, loc, "option") ||
            std.mem.eql(u8, loc, "button") || std.mem.eql(u8, loc, "output") ||
            std.mem.eql(u8, loc, "progress") || std.mem.eql(u8, loc, "meter") ||
            std.mem.eql(u8, loc, "li") || std.mem.eql(u8, loc, "data") ||
            std.mem.eql(u8, loc, "param"))
        {
            webidlDefineGetterSetter(ctx, obj, "value", qjs_parsed_element_get_value, qjs_parsed_element_set_value);
        }
        * = JS_SetPropertyStr(ctx, obj, "prefix", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "_qname", jsNewString(ctx, loc));
        const ns_js = if (has_ns_arg) JS_DupValue(ctx, unsafe { argv[2] }) else jsNewString(ctx, "http://www.w3.org/1999/xhtml");
        * = JS_SetPropertyStr(ctx, obj, "namespaceURI", ns_js);
        if (has_ns_arg) {
            * = JS_SetPropertyStr(ctx, obj, "_namespaceURI", JS_DupValue(ctx, unsafe { argv[2] }));
            * = JS_SetPropertyStr(ctx, obj, "_viaNS", jsBool(true));
        }
    } else {
        if (colon_idx := std.mem.indexOfScalar(u8, raw_name, ':')) {
            * = JS_SetPropertyStr(ctx, obj, "prefix", jsNewString(ctx, raw_name[0..colon_idx]));
            * = JS_SetPropertyStr(ctx, obj, "localName", jsNewString(ctx, raw_name[colon_idx + 1 ..]));
        } else {
            * = JS_SetPropertyStr(ctx, obj, "prefix", jsNull());
            * = JS_SetPropertyStr(ctx, obj, "localName", jsNewString(ctx, raw_name));
        }
        * = JS_SetPropertyStr(ctx, obj, "_qname", jsNewString(ctx, raw_name));
        let ns_js = jsNull();
        if (has_ns_arg && jsToBool(ctx, unsafe { argv[2] })) {
            ns_js = JS_DupValue(ctx, unsafe { argv[2] });
        } else if (!has_ns_arg && owner_js.tag == JS_TAG_OBJECT) {
            const ct_v = JS_GetPropertyStr(ctx, owner_js, "contentType");
            if (ct_v.tag == JS_TAG_STRING) {
                const ct_s = jsValToOwnedSlice(ctx, alloc, ct_v) catch "";
                if (ct_s.len > 0) {
                    if (std.mem.eql(u8, ct_s, "application/xhtml+xml")) {
                        ns_js = jsNewString(ctx, "http://www.w3.org/1999/xhtml");
                    }
                    unsafe { alloc.free(ct_s); }
                }
            }
            JS_FreeValue(ctx, ct_v);
        }
        * = JS_SetPropertyStr(ctx, obj, "namespaceURI", ns_js);
    }

    * = JS_DefinePropertyValueStr(ctx, obj, "ownerDocument", owner_js, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_DefinePropertyValueStr(ctx, obj, "_parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_SetPropertyStr(ctx, obj, "_attrs", newJsMap(ctx));
    * = JS_SetPropertyStr(ctx, obj, "_attrCases", newJsMap(ctx));
    * = JS_SetPropertyStr(ctx, obj, "_nsAttrs", newJsMap(ctx));
    * = JS_SetPropertyStr(ctx, obj, "_children", JS_NewArray(ctx));
    registerParsedNodeHelper(ctx, obj);
    return obj;
}

@c fn qjs_parsed_element_get_tag_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const alloc = std.heap.c_allocator;
    const qname_v = JS_GetPropertyStr(ctx, this_val, "_qname");
    let empty_q: [0]u8 = [];
    let qname: []u8 = empty_q[0..0];
    if (!jsIsUndefined(qname_v)) {
        qname = jsValToOwnedSlice(ctx, alloc, qname_v) catch return jsException();
        JS_FreeValue(ctx, qname_v);
    } else {
        JS_FreeValue(ctx, qname_v);
        const pfx_v = JS_GetPropertyStr(ctx, this_val, "prefix");
        const loc_v = JS_GetPropertyStr(ctx, this_val, "localName");
        defer JS_FreeValue(ctx, pfx_v);
        defer JS_FreeValue(ctx, loc_v);
        const loc_s = if (jsIsString(loc_v)) (jsValToOwnedSlice(ctx, alloc, loc_v) catch "") else "";
        if (jsToBool(ctx, pfx_v)) {
            const pfx_s = jsValToOwnedSlice(ctx, alloc, pfx_v) catch "";
            qname = std.fmt.allocPrint(alloc, "{s}:{s}", .{ pfx_s, loc_s }) catch return jsException();
            if (pfx_s.len > 0) unsafe { alloc.free(pfx_s); }
            if (loc_s.len > 0) unsafe { alloc.free(loc_s); }
        } else {
            qname = if (loc_s.len > 0) unsafe { @constCast(loc_s) } else (unsafe { alloc.dupe(u8, "") } catch return jsException());
        }
    }
    defer unsafe { alloc.free(qname); }

    const owner = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    defer JS_FreeValue(ctx, owner);
    let is_html = true;
    if (jsIsObject(owner)) {
        const ih = JS_GetPropertyStr(ctx, owner, "_isHtml");
        if (!jsIsUndefined(ih)) {
            is_html = jsToBool(ctx, ih);
        } else {
            is_html = getDocContentTypeIsHtml(ctx, owner);
        }
        JS_FreeValue(ctx, ih);
    }

    const ns_v = JS_GetPropertyStr(ctx, this_val, "namespaceURI");
    defer JS_FreeValue(ctx, ns_v);
    let is_xhtml = false;
    if (jsIsString(ns_v)) {
        const ns_s = jsValToOwnedSlice(ctx, alloc, ns_v) catch "";
        if (ns_s.len > 0) {
            is_xhtml = std.mem.eql(u8, ns_s, "http://www.w3.org/1999/xhtml");
            unsafe { alloc.free(ns_s); }
        }
    }

    if (is_html && is_xhtml) {
        const up = toUpperAlloc(alloc, qname) catch return jsException();
        defer unsafe { alloc.free(up); }
        return jsNewString(ctx, up);
    }
    return jsNewString(ctx, qname);
}

@c fn qjs_parsed_element_get_node_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return JS_GetPropertyStr(ctx, this_val, "tagName");
}

@c fn qjs_parsed_element_get_attribute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    const raw_name = if (argc >= 1) (jsValToOwnedSlice(ctx, alloc, unsafe { argv[0] }) catch return jsException()) else (unsafe { alloc.dupe(u8, "undefined") } catch return jsException());
    defer unsafe { alloc.free(raw_name); }
    const is_html = isHtmlDocContext(ctx, this_val);
    const k = if (is_html) (toLowerAlloc(alloc, raw_name) catch return jsException()) else (unsafe { alloc.dupe(u8, raw_name) } catch return jsException());
    defer unsafe { alloc.free(k); }

    const attrs = JS_GetPropertyStr(ctx, this_val, "_attrs");
    defer JS_FreeValue(ctx, attrs);
    const k_js = jsNewString(ctx, k);
    defer JS_FreeValue(ctx, k_js);
    const has_k = callMethod1(ctx, attrs, "has", k_js);
    const has_b = jsToBool(ctx, has_k);
    JS_FreeValue(ctx, has_k);
    if (has_b) {
        return callMethod1(ctx, attrs, "get", k_js);
    }
    return jsNull();
}

@c fn qjs_parsed_element_set_attribute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    const raw_name = if (argc >= 1) (jsValToOwnedSlice(ctx, alloc, unsafe { argv[0] }) catch return jsException()) else (unsafe { alloc.dupe(u8, "undefined") } catch return jsException());
    defer unsafe { alloc.free(raw_name); }
    const val_s = if (argc >= 2) (jsValToOwnedSlice(ctx, alloc, unsafe { argv[1] }) catch return jsException()) else (unsafe { alloc.dupe(u8, "undefined") } catch return jsException());
    defer unsafe { alloc.free(val_s); }

    const is_html = isHtmlDocContext(ctx, this_val);
    const k = if (is_html) (toLowerAlloc(alloc, raw_name) catch return jsException()) else (unsafe { alloc.dupe(u8, raw_name) } catch return jsException());
    defer unsafe { alloc.free(k); }

    const k_js = jsNewString(ctx, k);
    defer JS_FreeValue(ctx, k_js);
    const val_js = jsNewString(ctx, val_s);
    defer JS_FreeValue(ctx, val_js);

    const attrs = JS_GetPropertyStr(ctx, this_val, "_attrs");
    defer JS_FreeValue(ctx, attrs);
    const r1 = callMethod2(ctx, attrs, "set", k_js, val_js);
    JS_FreeValue(ctx, r1);

    const cases = JS_GetPropertyStr(ctx, this_val, "_attrCases");
    defer JS_FreeValue(ctx, cases);
    const has_c = callMethod1(ctx, cases, "has", k_js);
    const has_cb = jsToBool(ctx, has_c);
    JS_FreeValue(ctx, has_c);
    if (!has_cb) {
        const rn_js = jsNewString(ctx, raw_name);
        defer JS_FreeValue(ctx, rn_js);
        const r2 = callMethod2(ctx, cases, "set", k_js, rn_js);
        JS_FreeValue(ctx, r2);
    }
    return jsUndefined();
}

@c fn qjs_parsed_element_has_attribute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    const raw_name = if (argc >= 1) (jsValToOwnedSlice(ctx, alloc, unsafe { argv[0] }) catch return jsException()) else (unsafe { alloc.dupe(u8, "undefined") } catch return jsException());
    defer unsafe { alloc.free(raw_name); }
    const is_html = isHtmlDocContext(ctx, this_val);
    const k = if (is_html) (toLowerAlloc(alloc, raw_name) catch return jsException()) else (unsafe { alloc.dupe(u8, raw_name) } catch return jsException());
    defer unsafe { alloc.free(k); }

    const attrs = JS_GetPropertyStr(ctx, this_val, "_attrs");
    defer JS_FreeValue(ctx, attrs);
    const k_js = jsNewString(ctx, k);
    defer JS_FreeValue(ctx, k_js);
    const has_k = callMethod1(ctx, attrs, "has", k_js);
    const has_b = jsToBool(ctx, has_k);
    JS_FreeValue(ctx, has_k);
    return jsBool(has_b);
}

@c fn qjs_parsed_element_remove_attribute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    const raw_name = if (argc >= 1) (jsValToOwnedSlice(ctx, alloc, unsafe { argv[0] }) catch return jsException()) else (unsafe { alloc.dupe(u8, "undefined") } catch return jsException());
    defer unsafe { alloc.free(raw_name); }
    const is_html = isHtmlDocContext(ctx, this_val);
    const k = if (is_html) (toLowerAlloc(alloc, raw_name) catch return jsException()) else (unsafe { alloc.dupe(u8, raw_name) } catch return jsException());
    defer unsafe { alloc.free(k); }

    const k_js = jsNewString(ctx, k);
    defer JS_FreeValue(ctx, k_js);
    const attrs = JS_GetPropertyStr(ctx, this_val, "_attrs");
    defer JS_FreeValue(ctx, attrs);
    const r1 = callMethod1(ctx, attrs, "delete", k_js);
    JS_FreeValue(ctx, r1);
    const cases = JS_GetPropertyStr(ctx, this_val, "_attrCases");
    defer JS_FreeValue(ctx, cases);
    const r2 = callMethod1(ctx, cases, "delete", k_js);
    JS_FreeValue(ctx, r2);
    return jsUndefined();
}

fn normNsSlice(ctx: *JSContext, alloc: std.mem.Allocator, ns_val: JSValue): ([]u8)! {
    if (jsIsNull(ns_val) || jsIsUndefined(ns_val)) return unsafe { alloc.dupe(u8, "") };
    return jsValToOwnedSlice(ctx, alloc, ns_val);
}

@c fn qjs_parsed_element_set_attribute_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    const ns_v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const norm_ns = normNsSlice(ctx, alloc, ns_v) catch return jsException();
    defer unsafe { alloc.free(norm_ns); }

    const raw_name = if (argc >= 2) (jsValToOwnedSlice(ctx, alloc, unsafe { argv[1] }) catch return jsException()) else (unsafe { alloc.dupe(u8, "undefined") } catch return jsException());
    defer unsafe { alloc.free(raw_name); }
    const val_s = if (argc >= 3) (jsValToOwnedSlice(ctx, alloc, unsafe { argv[2] }) catch return jsException()) else (unsafe { alloc.dupe(u8, "undefined") } catch return jsException());
    defer unsafe { alloc.free(val_s); }

    const colon_idx = std.mem.indexOfScalar(u8, raw_name, ':');
    const local = if (ci := colon_idx) raw_name[ci + 1 ..] else raw_name;
    const key = std.fmt.allocPrint(alloc, "{s}\x00{s}", .{ norm_ns, local }) catch return jsException();
    defer unsafe { alloc.free(key); }

    let ns_attrs = JS_GetPropertyStr(ctx, this_val, "_nsAttrs");
    if (!jsToBool(ctx, ns_attrs)) {
        JS_FreeValue(ctx, ns_attrs);
        ns_attrs = newJsMap(ctx);
        * = JS_SetPropertyStr(ctx, this_val, "_nsAttrs", JS_DupValue(ctx, ns_attrs));
    }
    defer JS_FreeValue(ctx, ns_attrs);

    const entry = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, entry, "ns", if (norm_ns.len > 0) jsNewString(ctx, norm_ns) else jsNull());
    * = JS_SetPropertyStr(ctx, entry, "qname", jsNewString(ctx, raw_name));
    * = JS_SetPropertyStr(ctx, entry, "localName", jsNewString(ctx, local));
    * = JS_SetPropertyStr(ctx, entry, "value", jsNewString(ctx, val_s));
    const key_js = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, key_js);
    const r0 = callMethod2(ctx, ns_attrs, "set", key_js, entry);
    JS_FreeValue(ctx, r0);
    JS_FreeValue(ctx, entry);

    const rn_js = jsNewString(ctx, raw_name);
    defer JS_FreeValue(ctx, rn_js);
    const val_js = jsNewString(ctx, val_s);
    defer JS_FreeValue(ctx, val_js);

    const attrs = JS_GetPropertyStr(ctx, this_val, "_attrs");
    defer JS_FreeValue(ctx, attrs);
    const r1 = callMethod2(ctx, attrs, "set", rn_js, val_js);
    JS_FreeValue(ctx, r1);

    const cases = JS_GetPropertyStr(ctx, this_val, "_attrCases");
    defer JS_FreeValue(ctx, cases);
    const has_c = callMethod1(ctx, cases, "has", rn_js);
    const has_cb = jsToBool(ctx, has_c);
    JS_FreeValue(ctx, has_c);
    if (!has_cb) {
        const r2 = callMethod2(ctx, cases, "set", rn_js, rn_js);
        JS_FreeValue(ctx, r2);
    }
    return jsUndefined();
}

@c fn qjs_parsed_element_get_attribute_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    const ns_v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const norm_ns = normNsSlice(ctx, alloc, ns_v) catch return jsException();
    defer unsafe { alloc.free(norm_ns); }
    const local_s = if (argc >= 2) (jsValToOwnedSlice(ctx, alloc, unsafe { argv[1] }) catch return jsException()) else (unsafe { alloc.dupe(u8, "undefined") } catch return jsException());
    defer unsafe { alloc.free(local_s); }

    const key = std.fmt.allocPrint(alloc, "{s}\x00{s}", .{ norm_ns, local_s }) catch return jsException();
    defer unsafe { alloc.free(key); }
    const key_js = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, key_js);

    const ns_attrs = JS_GetPropertyStr(ctx, this_val, "_nsAttrs");
    defer JS_FreeValue(ctx, ns_attrs);
    if (jsIsObject(ns_attrs)) {
        const has_v = callMethod1(ctx, ns_attrs, "has", key_js);
        const has_b = jsToBool(ctx, has_v);
        JS_FreeValue(ctx, has_v);
        if (has_b) {
            const entry = callMethod1(ctx, ns_attrs, "get", key_js);
            defer JS_FreeValue(ctx, entry);
            return JS_GetPropertyStr(ctx, entry, "value");
        }
    }
    if (norm_ns.len == 0) {
        const loc_js = jsNewString(ctx, local_s);
        defer JS_FreeValue(ctx, loc_js);
        return callMethod1(ctx, this_val, "getAttribute", loc_js);
    }
    return jsNull();
}

@c fn qjs_parsed_element_has_attribute_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    const ns_v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const norm_ns = normNsSlice(ctx, alloc, ns_v) catch return jsException();
    defer unsafe { alloc.free(norm_ns); }
    const local_s = if (argc >= 2) (jsValToOwnedSlice(ctx, alloc, unsafe { argv[1] }) catch return jsException()) else (unsafe { alloc.dupe(u8, "undefined") } catch return jsException());
    defer unsafe { alloc.free(local_s); }

    const key = std.fmt.allocPrint(alloc, "{s}\x00{s}", .{ norm_ns, local_s }) catch return jsException();
    defer unsafe { alloc.free(key); }
    const key_js = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, key_js);

    const ns_attrs = JS_GetPropertyStr(ctx, this_val, "_nsAttrs");
    defer JS_FreeValue(ctx, ns_attrs);
    if (jsIsObject(ns_attrs)) {
        const has_v = callMethod1(ctx, ns_attrs, "has", key_js);
        const has_b = jsToBool(ctx, has_v);
        JS_FreeValue(ctx, has_v);
        if (has_b) return jsBool(true);
    }
    if (norm_ns.len == 0) {
        const loc_js = jsNewString(ctx, local_s);
        defer JS_FreeValue(ctx, loc_js);
        return callMethod1(ctx, this_val, "hasAttribute", loc_js);
    }
    return jsBool(false);
}

@c fn qjs_parsed_element_remove_attribute_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    const ns_v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const norm_ns = normNsSlice(ctx, alloc, ns_v) catch return jsException();
    defer unsafe { alloc.free(norm_ns); }
    const local_s = if (argc >= 2) (jsValToOwnedSlice(ctx, alloc, unsafe { argv[1] }) catch return jsException()) else (unsafe { alloc.dupe(u8, "undefined") } catch return jsException());
    defer unsafe { alloc.free(local_s); }

    const key = std.fmt.allocPrint(alloc, "{s}\x00{s}", .{ norm_ns, local_s }) catch return jsException();
    defer unsafe { alloc.free(key); }
    const key_js = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, key_js);

    const ns_attrs = JS_GetPropertyStr(ctx, this_val, "_nsAttrs");
    defer JS_FreeValue(ctx, ns_attrs);
    if (jsIsObject(ns_attrs)) {
        const has_v = callMethod1(ctx, ns_attrs, "has", key_js);
        const has_b = jsToBool(ctx, has_v);
        JS_FreeValue(ctx, has_v);
        if (has_b) {
            const entry = callMethod1(ctx, ns_attrs, "get", key_js);
            defer JS_FreeValue(ctx, entry);
            const qname = JS_GetPropertyStr(ctx, entry, "qname");
            defer JS_FreeValue(ctx, qname);
            const d1 = callMethod1(ctx, ns_attrs, "delete", key_js);
            JS_FreeValue(ctx, d1);
            const attrs = JS_GetPropertyStr(ctx, this_val, "_attrs");
            defer JS_FreeValue(ctx, attrs);
            const d2 = callMethod1(ctx, attrs, "delete", qname);
            JS_FreeValue(ctx, d2);
            const cases = JS_GetPropertyStr(ctx, this_val, "_attrCases");
            defer JS_FreeValue(ctx, cases);
            const d3 = callMethod1(ctx, cases, "delete", qname);
            JS_FreeValue(ctx, d3);
        }
    }
    return jsUndefined();
}

@c fn qjs_parsed_element_get_attribute_names(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const cases = JS_GetPropertyStr(ctx, this_val, "_attrCases");
    defer JS_FreeValue(ctx, cases);
    const vals = callMethod0(ctx, cases, "values");
    defer JS_FreeValue(ctx, vals);
    const arr_ctor = getGlobalProp(ctx, "Array");
    defer JS_FreeValue(ctx, arr_ctor);
    return callMethod1(ctx, arr_ctor, "from", vals);
}

@c fn qjs_parsed_element_get_attributes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const items = JS_NewArray(ctx);
    const by_name = newJsMap(ctx);
    defer JS_FreeValue(ctx, by_name);
    const map_obj = JS_NewObject(ctx);

    const attrs = JS_GetPropertyStr(ctx, this_val, "_attrs");
    defer JS_FreeValue(ctx, attrs);
    const cases = JS_GetPropertyStr(ctx, this_val, "_attrCases");
    defer JS_FreeValue(ctx, cases);
    const ns_attrs = JS_GetPropertyStr(ctx, this_val, "_nsAttrs");
    defer JS_FreeValue(ctx, ns_attrs);
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const attr_factory = JS_GetPropertyStr(ctx, global_obj, "__capsurf_createAttr");
    defer JS_FreeValue(ctx, attr_factory);
    const has_attr_factory = JS_IsFunction(ctx, attr_factory);
    const owner_doc = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    defer JS_FreeValue(ctx, owner_doc);

    const arr_ctor = getGlobalProp(ctx, "Array");
    defer JS_FreeValue(ctx, arr_ctor);
    const entries_iter = callMethod0(ctx, attrs, "entries");
    defer JS_FreeValue(ctx, entries_iter);
    const entries_arr = callMethod1(ctx, arr_ctor, "from", entries_iter);
    defer JS_FreeValue(ctx, entries_arr);

    let ns_arr = jsUndefined();
    let ns_len: u32 = 0;
    if (jsIsObject(ns_attrs)) {
        const ns_iter = callMethod0(ctx, ns_attrs, "values");
        defer JS_FreeValue(ctx, ns_iter);
        ns_arr = callMethod1(ctx, arr_ctor, "from", ns_iter);
        ns_len = jsArrayLen(ctx, ns_arr);
    }
    defer JS_FreeValue(ctx, ns_arr);

    const alloc = std.heap.c_allocator;
    const elen = jsArrayLen(ctx, entries_arr);
    let i: u32 = 0;
    while (i < elen) : (i += 1) {
        const pair = JS_GetPropertyUint32(ctx, entries_arr, i);
        const key_v = JS_GetPropertyUint32(ctx, pair, 0);
        const val_v = JS_GetPropertyUint32(ctx, pair, 1);
        JS_FreeValue(ctx, pair);

        let name_v = callMethod1(ctx, cases, "get", key_v);
        if (!jsToBool(ctx, name_v)) {
            JS_FreeValue(ctx, name_v);
            name_v = JS_DupValue(ctx, key_v);
        }
        const name_s = jsValToOwnedSlice(ctx, alloc, name_v) catch "";
        const key_s = jsValToOwnedSlice(ctx, alloc, key_v) catch "";

        let ns_uri = jsNull();
        let prefix = jsNull();
        let local_name = JS_DupValue(ctx, name_v);
        let found_ns = false;

        if (ns_len > 0 && name_s.len > 0) {
            let ni: u32 = 0;
            while (ni < ns_len) : (ni += 1) {
                const nentry = JS_GetPropertyUint32(ctx, ns_arr, ni);
                const eq_v = JS_GetPropertyStr(ctx, nentry, "qname");
                const eq_s = jsValToOwnedSlice(ctx, alloc, eq_v) catch "";
                JS_FreeValue(ctx, eq_v);
                const matches_q = eq_s.len > 0 && std.mem.eql(u8, eq_s, name_s);
                if (eq_s.len > 0) unsafe { alloc.free(eq_s); }
                if (matches_q) {
                    found_ns = true;
                    JS_FreeValue(ctx, ns_uri);
                    ns_uri = JS_GetPropertyStr(ctx, nentry, "ns");
                    if (!jsToBool(ctx, ns_uri)) {
                        JS_FreeValue(ctx, ns_uri);
                        ns_uri = jsNull();
                    }
                    JS_FreeValue(ctx, local_name);
                    local_name = JS_GetPropertyStr(ctx, nentry, "localName");
                    if (!jsToBool(ctx, local_name)) {
                        JS_FreeValue(ctx, local_name);
                        local_name = JS_DupValue(ctx, name_v);
                    }
                    JS_FreeValue(ctx, prefix);
                    if (ci := std.mem.indexOfScalar(u8, name_s, ':')) {
                        prefix = jsNewString(ctx, name_s[0..ci]);
                    } else {
                        prefix = jsNull();
                    }
                    JS_FreeValue(ctx, nentry);
                    break;
                }
                JS_FreeValue(ctx, nentry);
            }
        }
        * = found_ns;

        let attr_obj = jsUndefined();
        if (has_attr_factory) {
            let cargs: [6]JSValue = [name_v, val_v, this_val, ns_uri, local_name, prefix];
            attr_obj = JS_Call(ctx, attr_factory, jsUndefined(), 6, unsafe { @ptrCast(&cargs[0]) });
            * = JS_SetPropertyStr(ctx, attr_obj, "_ownerDocument", if (jsToBool(ctx, owner_doc)) JS_DupValue(ctx, owner_doc) else jsNull());
            if (!jsIsNull(ns_uri)) * = JS_SetPropertyStr(ctx, attr_obj, "_namespaceURI", JS_DupValue(ctx, ns_uri));
            if (!jsIsNull(prefix)) * = JS_SetPropertyStr(ctx, attr_obj, "_prefix", JS_DupValue(ctx, prefix));
            if (!jsSameValue(local_name, name_v)) * = JS_SetPropertyStr(ctx, attr_obj, "_localName", JS_DupValue(ctx, local_name));
        } else {
            attr_obj = JS_NewObject(ctx);
            * = JS_SetPropertyStr(ctx, attr_obj, "name", JS_DupValue(ctx, name_v));
            * = JS_SetPropertyStr(ctx, attr_obj, "value", JS_DupValue(ctx, val_v));
            * = JS_SetPropertyStr(ctx, attr_obj, "nodeName", JS_DupValue(ctx, name_v));
            * = JS_SetPropertyStr(ctx, attr_obj, "nodeValue", JS_DupValue(ctx, val_v));
            * = JS_SetPropertyStr(ctx, attr_obj, "namespaceURI", JS_DupValue(ctx, ns_uri));
            * = JS_SetPropertyStr(ctx, attr_obj, "prefix", JS_DupValue(ctx, prefix));
            * = JS_SetPropertyStr(ctx, attr_obj, "localName", JS_DupValue(ctx, local_name));
            * = JS_SetPropertyStr(ctx, attr_obj, "specified", jsBool(true));
            * = JS_SetPropertyStr(ctx, attr_obj, "ownerElement", JS_DupValue(ctx, this_val));
            * = JS_SetPropertyStr(ctx, attr_obj, "ownerDocument", if (jsToBool(ctx, owner_doc)) JS_DupValue(ctx, owner_doc) else jsNull());
        }

        JS_FreeValue(ctx, ns_uri);
        JS_FreeValue(ctx, prefix);
        JS_FreeValue(ctx, local_name);

        * = JS_SetPropertyUint32(ctx, map_obj, i, JS_DupValue(ctx, attr_obj));
        * = JS_SetPropertyUint32(ctx, items, i, JS_DupValue(ctx, attr_obj));

        const key_lower = toLowerAlloc(alloc, key_s) catch "";
        const kl_js = jsNewString(ctx, key_lower);
        const sr = callMethod2(ctx, by_name, "set", kl_js, attr_obj);
        JS_FreeValue(ctx, sr);
        JS_FreeValue(ctx, kl_js);
        if (key_lower.len > 0) unsafe { alloc.free(key_lower); }
        if (key_s.len > 0) unsafe { alloc.free(key_s); }
        if (name_s.len > 0) unsafe { alloc.free(name_s); }

        JS_FreeValue(ctx, attr_obj);
        JS_FreeValue(ctx, name_v);
        JS_FreeValue(ctx, key_v);
        JS_FreeValue(ctx, val_v);
    }

    * = JS_DefinePropertyValueStr(ctx, map_obj, "length", jsInt(@intCast(elen)), JS_PROP_CONFIGURABLE);

    let item_data: [1]JSValue = [items];
    const item_fn = JS_NewCFunctionData2(ctx, qjs_named_node_map_item, "item", 1, 0, 1, unsafe { @ptrCast(&item_data[0]) });
    * = JS_DefinePropertyValueStr(ctx, map_obj, "item", item_fn, JS_PROP_CONFIGURABLE);

    let gni_data: [1]JSValue = [by_name];
    const gni_fn = JS_NewCFunctionData2(ctx, qjs_named_node_map_get_named_item, "getNamedItem", 1, 0, 1, unsafe { @ptrCast(&gni_data[0]) });
    * = JS_DefinePropertyValueStr(ctx, map_obj, "getNamedItem", gni_fn, JS_PROP_CONFIGURABLE);

    const sym_ctor = getGlobalProp(ctx, "Symbol");
    const sym_iter = JS_GetPropertyStr(ctx, sym_ctor, "iterator");
    JS_FreeValue(ctx, sym_ctor);
    if (!jsIsUndefined(sym_iter)) {
        const atom = JS_ValueToAtom(ctx, sym_iter);
        const iter_fn = JS_NewCFunctionData2(ctx, qjs_named_node_map_iter, "iterator", 0, 0, 1, unsafe { @ptrCast(&item_data[0]) });
        * = JS_DefinePropertyValue(ctx, map_obj, atom, iter_fn, JS_PROP_CONFIGURABLE);
        JS_FreeAtom(ctx, atom);
    }
    JS_FreeValue(ctx, sym_iter);
    JS_FreeValue(ctx, items);
    return map_obj;
}

@c fn qjs_named_node_map_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    if (argc < 1) return jsNull();
    const items = unsafe { func_data[0] };
    const len = jsArrayLen(ctx, items);
    let idx_i32: i32 = 0;
    const arg = unsafe { argv[0] };
    if (arg.tag == JS_TAG_INT) {
        idx_i32 = @truncate(@as(i64, @bitCast(arg.u.uint64)));
    } else {
        const num_fn = getGlobalProp(ctx, "Number");
        defer JS_FreeValue(ctx, num_fn);
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        let args: [1]JSValue = [arg];
        const nv = JS_Call(ctx, num_fn, g, 1, unsafe { @ptrCast(&args[0]) });
        defer JS_FreeValue(ctx, nv);
        if (nv.tag == JS_TAG_INT) {
            idx_i32 = @truncate(@as(i64, @bitCast(nv.u.uint64)));
        } else {
            return jsNull();
        }
    }
    if (idx_i32 >= 0 && @as(u32, @intCast(idx_i32)) < len) {
        return JS_GetPropertyUint32(ctx, items, @intCast(idx_i32));
    }
    return jsNull();
}

@c fn qjs_named_node_map_get_named_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const by_name = unsafe { func_data[0] };
    const alloc = std.heap.c_allocator;
    const s = if (argc >= 1) (jsValToOwnedSlice(ctx, alloc, unsafe { argv[0] }) catch return jsNull()) else (unsafe { alloc.dupe(u8, "undefined") } catch return jsNull());
    defer unsafe { alloc.free(s); }
    const low = toLowerAlloc(alloc, s) catch return jsNull();
    defer unsafe { alloc.free(low); }
    const k_js = jsNewString(ctx, low);
    defer JS_FreeValue(ctx, k_js);
    const res = callMethod1(ctx, by_name, "get", k_js);
    if (jsIsUndefined(res)) {
        JS_FreeValue(ctx, res);
        return jsNull();
    }
    return res;
}

@c fn qjs_named_node_map_iter(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const items = unsafe { func_data[0] };
    const sym_ctor = getGlobalProp(ctx, "Symbol");
    const sym_iter = JS_GetPropertyStr(ctx, sym_ctor, "iterator");
    JS_FreeValue(ctx, sym_ctor);
    defer JS_FreeValue(ctx, sym_iter);
    const atom = JS_ValueToAtom(ctx, sym_iter);
    const iter_fn = JS_GetProperty(ctx, items, atom);
    JS_FreeAtom(ctx, atom);
    defer JS_FreeValue(ctx, iter_fn);
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_Call(ctx, iter_fn, items, 0, unsafe { @ptrCast(&dummy[0]) });
}

@c fn qjs_parsed_element_get_attribute_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const attrs = JS_GetPropertyStr(ctx, this_val, "attributes");
    defer JS_FreeValue(ctx, attrs);
    const name_v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return callMethod1(ctx, attrs, "getNamedItem", name_v);
}

@c fn qjs_parsed_element_get_node_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsNull();
}

@c fn qjs_noop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

@c fn qjs_parsed_element_get_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const k = jsNewString(ctx, "id");
    defer JS_FreeValue(ctx, k);
    const v = callMethod1(ctx, this_val, "getAttribute", k);
    if (jsToBool(ctx, v)) return v;
    JS_FreeValue(ctx, v);
    return jsNewString(ctx, "");
}

@c fn qjs_parsed_element_set_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const k = jsNewString(ctx, "id");
    defer JS_FreeValue(ctx, k);
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const r = callMethod2(ctx, this_val, "setAttribute", k, val);
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn qjs_parsed_element_get_class_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const k = jsNewString(ctx, "class");
    defer JS_FreeValue(ctx, k);
    const v = callMethod1(ctx, this_val, "getAttribute", k);
    if (jsToBool(ctx, v)) return v;
    JS_FreeValue(ctx, v);
    return jsNewString(ctx, "");
}

@c fn qjs_parsed_element_set_class_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const k = jsNewString(ctx, "class");
    defer JS_FreeValue(ctx, k);
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const r = callMethod2(ctx, this_val, "setAttribute", k, val);
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn qjs_class_list_contains(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const t = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return jsBool(jsArrayIndexOf(ctx, this_val, t) >= 0);
}

@c fn qjs_class_list_add(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (argc < 1) return jsUndefined();
    const t = unsafe { argv[0] };
    if (jsArrayIndexOf(ctx, this_val, t) < 0) {
        jsArrayPush(ctx, this_val, t);
        const sep = jsNewString(ctx, " ");
        defer JS_FreeValue(ctx, sep);
        const joined = callMethod1(ctx, this_val, "join", sep);
        * = JS_SetPropertyStr(ctx, unsafe { func_data[0] }, "className", joined);
    }
    return jsUndefined();
}

@c fn qjs_class_list_remove(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (argc < 1) return jsUndefined();
    const t = unsafe { argv[0] };
    const idx = jsArrayIndexOf(ctx, this_val, t);
    if (idx >= 0) {
        jsArraySpliceRemove(ctx, this_val, @intCast(idx));
        const sep = jsNewString(ctx, " ");
        defer JS_FreeValue(ctx, sep);
        const joined = callMethod1(ctx, this_val, "join", sep);
        * = JS_SetPropertyStr(ctx, unsafe { func_data[0] }, "className", joined);
    }
    return jsUndefined();
}

@c fn qjs_parsed_element_get_class_list(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const alloc = std.heap.c_allocator;
    const cn_v = JS_GetPropertyStr(ctx, this_val, "className");
    defer JS_FreeValue(ctx, cn_v);
    const cn_s = jsValToOwnedSlice(ctx, alloc, cn_v) catch return jsException();
    defer unsafe { alloc.free(cn_s); }

    const tokens = JS_NewArray(ctx);
    let i: usize = 0;
    let ti: u32 = 0;
    while (i < cn_s.len) {
        while (i < cn_s.len && isWs(cn_s[i])) : (i += 1) {}
        const start = i;
        while (i < cn_s.len && !isWs(cn_s[i])) : (i += 1) {}
        if (i > start) {
            * = JS_SetPropertyUint32(ctx, tokens, ti, jsNewString(ctx, cn_s[start..i]));
            ti += 1;
        }
    }

    webidlDefineMethod(ctx, tokens, "contains", qjs_class_list_contains, 1);
    let data: [1]JSValue = [this_val];
    const add_fn = JS_NewCFunctionData2(ctx, qjs_class_list_add, "add", 1, 0, 1, unsafe { @ptrCast(&data[0]) });
    * = JS_DefinePropertyValueStr(ctx, tokens, "add", add_fn, JS_PROP_C_W_E);
    const rm_fn = JS_NewCFunctionData2(ctx, qjs_class_list_remove, "remove", 1, 0, 1, unsafe { @ptrCast(&data[0]) });
    * = JS_DefinePropertyValueStr(ctx, tokens, "remove", rm_fn, JS_PROP_C_W_E);
    return tokens;
}

@c fn qjs_dataset_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    if (argc < 2 || !jsIsString(unsafe { argv[1] })) return jsUndefined();
    const el = unsafe { func_data[0] };
    const alloc = std.heap.c_allocator;
    const prop = jsValToOwnedSlice(ctx, alloc, unsafe { argv[1] }) catch return jsUndefined();
    defer unsafe { alloc.free(prop); }
    const dashed = camelToDashAlloc(alloc, prop) catch return jsException();
    defer unsafe { alloc.free(dashed); }
    const attr_name = std.fmt.allocPrint(alloc, "data-{s}", .{ dashed }) catch return jsException();
    defer unsafe { alloc.free(attr_name); }
    const an_js = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, an_js);
    const has = callMethod1(ctx, el, "hasAttribute", an_js);
    const has_b = jsToBool(ctx, has);
    JS_FreeValue(ctx, has);
    if (!has_b) return jsUndefined();
    return callMethod1(ctx, el, "getAttribute", an_js);
}

@c fn qjs_dataset_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    if (argc < 3 || !jsIsString(unsafe { argv[1] })) return jsBool(true);
    const el = unsafe { func_data[0] };
    const alloc = std.heap.c_allocator;
    const prop = jsValToOwnedSlice(ctx, alloc, unsafe { argv[1] }) catch return jsBool(true);
    defer unsafe { alloc.free(prop); }
    const dashed = camelToDashAlloc(alloc, prop) catch return jsException();
    defer unsafe { alloc.free(dashed); }
    const attr_name = std.fmt.allocPrint(alloc, "data-{s}", .{ dashed }) catch return jsException();
    defer unsafe { alloc.free(attr_name); }
    const val_s = jsValToOwnedSlice(ctx, alloc, unsafe { argv[2] }) catch return jsException();
    defer unsafe { alloc.free(val_s); }
    const an_js = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, an_js);
    const v_js = jsNewString(ctx, val_s);
    defer JS_FreeValue(ctx, v_js);
    const r = callMethod2(ctx, el, "setAttribute", an_js, v_js);
    JS_FreeValue(ctx, r);
    return jsBool(true);
}

@c fn qjs_dataset_has(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    if (argc < 2 || !jsIsString(unsafe { argv[1] })) return jsBool(false);
    const el = unsafe { func_data[0] };
    const alloc = std.heap.c_allocator;
    const prop = jsValToOwnedSlice(ctx, alloc, unsafe { argv[1] }) catch return jsBool(false);
    defer unsafe { alloc.free(prop); }
    const dashed = camelToDashAlloc(alloc, prop) catch return jsException();
    defer unsafe { alloc.free(dashed); }
    const attr_name = std.fmt.allocPrint(alloc, "data-{s}", .{ dashed }) catch return jsException();
    defer unsafe { alloc.free(attr_name); }
    const an_js = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, an_js);
    return callMethod1(ctx, el, "hasAttribute", an_js);
}

@c fn qjs_dataset_delete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    if (argc < 2 || !jsIsString(unsafe { argv[1] })) return jsBool(true);
    const el = unsafe { func_data[0] };
    const alloc = std.heap.c_allocator;
    const prop = jsValToOwnedSlice(ctx, alloc, unsafe { argv[1] }) catch return jsBool(true);
    defer unsafe { alloc.free(prop); }
    const dashed = camelToDashAlloc(alloc, prop) catch return jsException();
    defer unsafe { alloc.free(dashed); }
    const attr_name = std.fmt.allocPrint(alloc, "data-{s}", .{ dashed }) catch return jsException();
    defer unsafe { alloc.free(attr_name); }
    const an_js = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, an_js);
    const r = callMethod1(ctx, el, "removeAttribute", an_js);
    JS_FreeValue(ctx, r);
    return jsBool(true);
}

@c fn qjs_dataset_own_keys(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const el = unsafe { func_data[0] };
    const keys = JS_NewArray(ctx);
    const names = callMethod0(ctx, el, "getAttributeNames");
    defer JS_FreeValue(ctx, names);
    if (!JS_IsArray(names)) return keys;
    const alloc = std.heap.c_allocator;
    const len = jsArrayLen(ctx, names);
    let i: u32 = 0;
    let ki: u32 = 0;
    while (i < len) : (i += 1) {
        const nv = JS_GetPropertyUint32(ctx, names, i);
        const ns = jsValToOwnedSlice(ctx, alloc, nv) catch "";
        JS_FreeValue(ctx, nv);
        if (ns.len > 0) {
            if (std.mem.startsWith(u8, ns, "data-")) {
                const camel = dashToCamelAlloc(alloc, ns[5..]) catch "";
                if (camel.len > 0 || ns.len == 5) {
                    * = JS_SetPropertyUint32(ctx, keys, ki, jsNewString(ctx, camel));
                    ki += 1;
                    if (camel.len > 0) unsafe { alloc.free(camel); }
                }
            }
            unsafe { alloc.free(ns); }
        }
    }
    return keys;
}

@c fn qjs_dataset_get_own_prop_desc(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    if (argc < 2 || !jsIsString(unsafe { argv[1] })) return jsUndefined();
    const el = unsafe { func_data[0] };
    const alloc = std.heap.c_allocator;
    const prop = jsValToOwnedSlice(ctx, alloc, unsafe { argv[1] }) catch return jsUndefined();
    defer unsafe { alloc.free(prop); }
    const dashed = camelToDashAlloc(alloc, prop) catch return jsException();
    defer unsafe { alloc.free(dashed); }
    const attr_name = std.fmt.allocPrint(alloc, "data-{s}", .{ dashed }) catch return jsException();
    defer unsafe { alloc.free(attr_name); }
    const an_js = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, an_js);
    const has = callMethod1(ctx, el, "hasAttribute", an_js);
    const has_b = jsToBool(ctx, has);
    JS_FreeValue(ctx, has);
    if (!has_b) return jsUndefined();
    const val = callMethod1(ctx, el, "getAttribute", an_js);
    const desc = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, desc, "value", val);
    * = JS_SetPropertyStr(ctx, desc, "writable", jsBool(true));
    * = JS_SetPropertyStr(ctx, desc, "enumerable", jsBool(true));
    * = JS_SetPropertyStr(ctx, desc, "configurable", jsBool(true));
    return desc;
}

@c fn qjs_parsed_element_get_dataset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const obj_ctor = getGlobalProp(ctx, "Object");
    defer JS_FreeValue(ctx, obj_ctor);
    const target = callMethod1(ctx, obj_ctor, "create", jsNull());
    defer JS_FreeValue(ctx, target);

    const handler = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, handler);
    let data: [1]JSValue = [this_val];
    * = JS_SetPropertyStr(ctx, handler, "get", JS_NewCFunctionData2(ctx, qjs_dataset_get, "get", 2, 0, 1, unsafe { @ptrCast(&data[0]) }));
    * = JS_SetPropertyStr(ctx, handler, "set", JS_NewCFunctionData2(ctx, qjs_dataset_set, "set", 3, 0, 1, unsafe { @ptrCast(&data[0]) }));
    * = JS_SetPropertyStr(ctx, handler, "has", JS_NewCFunctionData2(ctx, qjs_dataset_has, "has", 2, 0, 1, unsafe { @ptrCast(&data[0]) }));
    * = JS_SetPropertyStr(ctx, handler, "deleteProperty", JS_NewCFunctionData2(ctx, qjs_dataset_delete, "deleteProperty", 2, 0, 1, unsafe { @ptrCast(&data[0]) }));
    * = JS_SetPropertyStr(ctx, handler, "ownKeys", JS_NewCFunctionData2(ctx, qjs_dataset_own_keys, "ownKeys", 1, 0, 1, unsafe { @ptrCast(&data[0]) }));
    * = JS_SetPropertyStr(ctx, handler, "getOwnPropertyDescriptor", JS_NewCFunctionData2(ctx, qjs_dataset_get_own_prop_desc, "getOwnPropertyDescriptor", 2, 0, 1, unsafe { @ptrCast(&data[0]) }));

    const proxy_ctor = getGlobalProp(ctx, "Proxy");
    defer JS_FreeValue(ctx, proxy_ctor);
    let pargs: [2]JSValue = [target, handler];
    return JS_CallConstructor(ctx, proxy_ctor, 2, unsafe { @ptrCast(&pargs[0]) });
}

@c fn qjs_parsed_element_get_text_content(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const alloc = std.heap.c_allocator;
    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    collectParsedTextAlloc(ctx, alloc, &out, this_val) catch return jsException();
    return jsNewString(ctx, out.items);
}

@c fn qjs_parsed_element_set_text_content(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const old_kids_raw = JS_GetPropertyStr(ctx, this_val, "_children");
    const old_len = if (JS_IsArray(old_kids_raw)) jsArrayLen(ctx, old_kids_raw) else 0;
    const removed_arr = JS_NewArray(ctx);
    let ri: u32 = 0;
    while (ri < old_len) : (ri += 1) {
        const ok = JS_GetPropertyUint32(ctx, old_kids_raw, ri);
        if (jsIsObject(ok)) {
            * = JS_DefinePropertyValueStr(ctx, ok, "_parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
        * = JS_SetPropertyUint32(ctx, removed_arr, ri, ok);
    }
    JS_FreeValue(ctx, old_kids_raw);

    const kids = JS_NewArray(ctx);
    const alloc = std.heap.c_allocator;
    const raw = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = jsValToOwnedSlice(ctx, alloc, raw) catch {
        JS_FreeValue(ctx, kids);
        JS_FreeValue(ctx, removed_arr);
        return jsException();
    };
    defer unsafe { alloc.free(s); }
    if (s.len > 0) {
        const val_js = jsNewString(ctx, s);
        defer JS_FreeValue(ctx, val_js);
        const owner = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
        defer JS_FreeValue(ctx, owner);
        let t = jsUndefined();
        if (jsIsObject(owner)) {
            t = callMethod1(ctx, owner, "createTextNode", val_js);
        } else {
            const pt_ctor = getGlobalProp(ctx, "ParsedText");
            defer JS_FreeValue(ctx, pt_ctor);
            let args: [2]JSValue = [val_js, jsNull()];
            t = JS_CallConstructor(ctx, pt_ctor, 2, unsafe { @ptrCast(&args[0]) });
        }
        if (!jsIsException(t)) {
            * = JS_DefinePropertyValueStr(ctx, t, "_parentNode", JS_DupValue(ctx, this_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            jsArrayPush(ctx, kids, t);
        }
        JS_FreeValue(ctx, t);
    }
    * = JS_SetPropertyStr(ctx, this_val, "_children", JS_DupValue(ctx, kids));

    const new_len = jsArrayLen(ctx, kids);
    if (old_len > 0 || new_len > 0) {
        const nm = getGlobalProp(ctx, "__capsurf_notifyMutation");
        const mr_factory = getGlobalProp(ctx, "__capsurf_createMutationRecord");
        const mr_set = getGlobalProp(ctx, "__capsurf_mrSetField");
        if (JS_IsFunction(ctx, nm) && JS_IsFunction(ctx, mr_factory)) {
            const kind = jsNewString(ctx, "childList");
            let cargs: [2]JSValue = [kind, this_val];
            const global = JS_GetGlobalObject(ctx);
            const rec = JS_Call(ctx, mr_factory, global, 2, unsafe { @ptrCast(&cargs[0]) });
            JS_FreeValue(ctx, kind);
            if (!jsIsException(rec)) {
                if (JS_IsFunction(ctx, mr_set)) {
                    const k_rn = jsNewString(ctx, "removedNodes");
                    let a1: [3]JSValue = [rec, k_rn, removed_arr];
                    const r1 = JS_Call(ctx, mr_set, global, 3, unsafe { @ptrCast(&a1[0]) });
                    JS_FreeValue(ctx, k_rn);
                    if (jsIsException(r1)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, r1);
                    const k_an = jsNewString(ctx, "addedNodes");
                    let a2: [3]JSValue = [rec, k_an, kids];
                    const r2 = JS_Call(ctx, mr_set, global, 3, unsafe { @ptrCast(&a2[0]) });
                    JS_FreeValue(ctx, k_an);
                    if (jsIsException(r2)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, r2);
                }
                let margs: [1]JSValue = [rec];
                const mres = JS_Call(ctx, nm, global, 1, unsafe { @ptrCast(&margs[0]) });
                if (jsIsException(mres)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, mres);
            } else {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
            JS_FreeValue(ctx, global);
            JS_FreeValue(ctx, rec);
        }
        JS_FreeValue(ctx, nm);
        JS_FreeValue(ctx, mr_set);
        JS_FreeValue(ctx, mr_factory);
    }
    JS_FreeValue(ctx, kids);
    JS_FreeValue(ctx, removed_arr);
    return jsUndefined();
}

@c fn qjs_parsed_element_get_inner_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return qjs_parsed_element_get_text_content(ctx, this_val, argc, argv);
}

@c fn qjs_parsed_element_set_inner_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    * = JS_SetPropertyStr(ctx, this_val, "textContent", JS_DupValue(ctx, val));
    return jsUndefined();
}

@c fn qjs_parsed_element_get_prev_sibling(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const p = JS_GetPropertyStr(ctx, this_val, "parentNode");
    defer JS_FreeValue(ctx, p);
    if (!jsIsObject(p)) return jsNull();
    const kids = JS_GetPropertyStr(ctx, p, "_children");
    defer JS_FreeValue(ctx, kids);
    if (!jsIsObject(kids)) return jsNull();
    const idx = jsArrayIndexOf(ctx, kids, this_val);
    if (idx > 0) return JS_GetPropertyUint32(ctx, kids, @intCast(idx - 1));
    return jsNull();
}

@c fn qjs_parsed_element_get_next_sibling(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const p = JS_GetPropertyStr(ctx, this_val, "parentNode");
    defer JS_FreeValue(ctx, p);
    if (!jsIsObject(p)) return jsNull();
    const kids = JS_GetPropertyStr(ctx, p, "_children");
    defer JS_FreeValue(ctx, kids);
    if (!jsIsObject(kids)) return jsNull();
    const idx = jsArrayIndexOf(ctx, kids, this_val);
    const len = jsArrayLen(ctx, kids);
    if (idx >= 0 && @as(u32, @intCast(idx)) + 1 < len) {
        return JS_GetPropertyUint32(ctx, kids, @intCast(idx + 1));
    }
    return jsNull();
}

@c fn qjs_parsed_element_append_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1 || !jsIsObject(unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Failed to execute 'appendChild' on 'Node': parameter 1 is not of type 'Node'.");
    }
    const child = unsafe { argv[0] };
    const ct = getNodeTypeInt(ctx, child);
    if (ct != 1 && ct != 3 && ct != 4 && ct != 7 && ct != 8 && ct != 11) {
        return webidlThrowDOMException(ctx, "Failed to execute 'appendChild' on 'Node': Nodes of this type cannot be inserted.", "HierarchyRequestError");
    }

    let anc = JS_DupValue(ctx, this_val);
    while (jsIsObject(anc)) {
        if (jsSameValue(anc, child)) {
            JS_FreeValue(ctx, anc);
            return webidlThrowDOMException(ctx, "Failed to execute 'appendChild' on 'Node': The new child element contains the parent.", "HierarchyRequestError");
        }
        const next_anc = JS_GetPropertyStr(ctx, anc, "parentNode");
        JS_FreeValue(ctx, anc);
        anc = next_anc;
    }
    JS_FreeValue(ctx, anc);

    if (ct == NODE_DOCUMENT_FRAGMENT) {
        let fkids = JS_GetPropertyStr(ctx, child, "childNodes");
        if (!jsToBool(ctx, fkids)) {
            JS_FreeValue(ctx, fkids);
            fkids = JS_GetPropertyStr(ctx, child, "_children");
        }
        const len = jsArrayLen(ctx, fkids);
        const alloc = std.heap.c_allocator;
        let items = unsafe { alloc.alloc(JSValue, len) } catch {
            JS_FreeValue(ctx, fkids);
            return jsException();
        };
        defer unsafe { alloc.free(items); }
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            items[i] = JS_GetPropertyUint32(ctx, fkids, i);
        }
        JS_FreeValue(ctx, fkids);
        i = 0;
        while (i < len) : (i += 1) {
            const r = callMethod1(ctx, this_val, "appendChild", items[i]);
            JS_FreeValue(ctx, items[i]);
            if (jsIsException(r)) return r;
            JS_FreeValue(ctx, r);
        }
        const ck = JS_GetPropertyStr(ctx, child, "_children");
        if (JS_IsArray(ck)) * = JS_SetPropertyStr(ctx, ck, "length", jsInt(0));
        JS_FreeValue(ctx, ck);
        return JS_DupValue(ctx, child);
    }

    const was_connected = parsedIsNodeConnected(ctx, child);
    const will_be_connected = parsedIsNodeConnected(ctx, this_val);

    const old_parent = JS_GetPropertyStr(ctx, child, "parentNode");
    if (jsIsObject(old_parent)) {
        const rm_fn = JS_GetPropertyStr(ctx, old_parent, "removeChild");
        if (JS_IsFunction(ctx, rm_fn)) {
            let args: [1]JSValue = [child];
            const res = JS_Call(ctx, rm_fn, old_parent, 1, unsafe { @ptrCast(&args[0]) });
            JS_FreeValue(ctx, res);
        }
        JS_FreeValue(ctx, rm_fn);
    }
    JS_FreeValue(ctx, old_parent);

    let old_doc = JS_GetPropertyStr(ctx, child, "ownerDocument");
    if (!jsToBool(ctx, old_doc)) {
        JS_FreeValue(ctx, old_doc);
        old_doc = jsNull();
    }
    let new_doc = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    if (!jsToBool(ctx, new_doc)) {
        JS_FreeValue(ctx, new_doc);
        new_doc = JS_DupValue(ctx, this_val);
    }

    const doc_changed = !jsSameValue(old_doc, new_doc);
    * = JS_DefinePropertyValueStr(ctx, child, "_parentNode", JS_DupValue(ctx, this_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    if (doc_changed) {
        parsedCallAdoptSubtree(ctx, child, old_doc, new_doc);
    } else {
        * = JS_DefinePropertyValueStr(ctx, child, "ownerDocument", JS_DupValue(ctx, new_doc), JS_PROP_C_W_E);
    }
    JS_FreeValue(ctx, old_doc);
    JS_FreeValue(ctx, new_doc);

    const kids = JS_GetPropertyStr(ctx, this_val, "_children");
    jsArrayPush(ctx, kids, child);
    JS_FreeValue(ctx, kids);
    if (will_be_connected && (!was_connected || doc_changed) && parsedGetGlobalInt(ctx, "__capsurf_deferPostInsertionDepth") <= 0) {
        parsedCallNotifyConnectedCE(ctx, child);
    }
    return JS_DupValue(ctx, child);
}

@c fn qjs_parsed_element_remove(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const p = JS_GetPropertyStr(ctx, this_val, "parentNode");
    defer JS_FreeValue(ctx, p);
    if (jsIsObject(p)) {
        const rm_fn = JS_GetPropertyStr(ctx, p, "removeChild");
        defer JS_FreeValue(ctx, rm_fn);
        if (JS_IsFunction(ctx, rm_fn)) {
            let args: [1]JSValue = [this_val];
            return JS_Call(ctx, rm_fn, p, 1, unsafe { @ptrCast(&args[0]) });
        }
    }
    return jsUndefined();
}

@c fn qjs_parsed_element_insert_before(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1 || !jsIsObject(unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Failed to execute 'insertBefore' on 'Node': parameter 1 is not of type 'Node'.");
    }
    const new_child = unsafe { argv[0] };
    const ref_child = if (argc >= 2) unsafe { argv[1] } else jsNull();
    if (jsIsNull(ref_child) || jsIsUndefined(ref_child)) {
        return callMethod1(ctx, this_val, "appendChild", new_child);
    }

    const kids = JS_GetPropertyStr(ctx, this_val, "_children");
    defer JS_FreeValue(ctx, kids);
    const idx = jsArrayIndexOf(ctx, kids, ref_child);
    if (idx == -1) {
        return webidlThrowDOMException(ctx, "NotFoundError: Node was not found", "NotFoundError");
    }

    if (getNodeTypeInt(ctx, new_child) == NODE_DOCUMENT_FRAGMENT) {
        let fkids = JS_GetPropertyStr(ctx, new_child, "childNodes");
        if (!jsToBool(ctx, fkids)) {
            JS_FreeValue(ctx, fkids);
            fkids = JS_GetPropertyStr(ctx, new_child, "_children");
        }
        const len = jsArrayLen(ctx, fkids);
        const alloc = std.heap.c_allocator;
        let items = unsafe { alloc.alloc(JSValue, len) } catch {
            JS_FreeValue(ctx, fkids);
            return jsException();
        };
        defer unsafe { alloc.free(items); }
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            items[i] = JS_GetPropertyUint32(ctx, fkids, i);
        }
        JS_FreeValue(ctx, fkids);
        i = 0;
        while (i < len) : (i += 1) {
            const r = callMethod2(ctx, this_val, "insertBefore", items[i], ref_child);
            JS_FreeValue(ctx, items[i]);
            if (jsIsException(r)) return r;
            JS_FreeValue(ctx, r);
        }
        const ck = JS_GetPropertyStr(ctx, new_child, "_children");
        if (JS_IsArray(ck)) * = JS_SetPropertyStr(ctx, ck, "length", jsInt(0));
        JS_FreeValue(ctx, ck);
        return JS_DupValue(ctx, new_child);
    }

    const was_connected = parsedIsNodeConnected(ctx, new_child);
    const will_be_connected = parsedIsNodeConnected(ctx, this_val);

    const old_parent = JS_GetPropertyStr(ctx, new_child, "parentNode");
    if (jsIsObject(old_parent)) {
        const rm_fn = JS_GetPropertyStr(ctx, old_parent, "removeChild");
        if (JS_IsFunction(ctx, rm_fn)) {
            let args: [1]JSValue = [new_child];
            const res = JS_Call(ctx, rm_fn, old_parent, 1, unsafe { @ptrCast(&args[0]) });
            JS_FreeValue(ctx, res);
        }
        JS_FreeValue(ctx, rm_fn);
    }
    JS_FreeValue(ctx, old_parent);

    let old_doc = JS_GetPropertyStr(ctx, new_child, "ownerDocument");
    if (!jsToBool(ctx, old_doc)) {
        JS_FreeValue(ctx, old_doc);
        old_doc = jsNull();
    }
    let new_doc = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    if (!jsToBool(ctx, new_doc)) {
        JS_FreeValue(ctx, new_doc);
        new_doc = JS_DupValue(ctx, this_val);
    }

    const doc_changed = !jsSameValue(old_doc, new_doc);
    * = JS_DefinePropertyValueStr(ctx, new_child, "_parentNode", JS_DupValue(ctx, this_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    if (doc_changed) {
        parsedCallAdoptSubtree(ctx, new_child, old_doc, new_doc);
    } else {
        * = JS_DefinePropertyValueStr(ctx, new_child, "ownerDocument", JS_DupValue(ctx, new_doc), JS_PROP_C_W_E);
    }
    JS_FreeValue(ctx, old_doc);
    JS_FreeValue(ctx, new_doc);

    const cur_idx = jsArrayIndexOf(ctx, kids, ref_child);
    const ins_idx: u32 = if (cur_idx >= 0) @as(u32, @intCast(cur_idx)) else jsArrayLen(ctx, kids);
    jsArraySpliceInsert(ctx, kids, ins_idx, new_child);
    if (will_be_connected && (!was_connected || doc_changed) && parsedGetGlobalInt(ctx, "__capsurf_deferPostInsertionDepth") <= 0) {
        parsedCallNotifyConnectedCE(ctx, new_child);
    }
    return JS_DupValue(ctx, new_child);
}

fn walkQuerySelector(ctx: *JSContext, node: JSValue, eff_val: JSValue, scope_el: JSValue): JSValue {
    let kids = JS_GetPropertyStr(ctx, node, "_children");
    if (!jsToBool(ctx, kids)) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, node, "childNodes");
    }
    defer JS_FreeValue(ctx, kids);
    const len = jsArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, i);
        if (getNodeTypeInt(ctx, k) == NODE_ELEMENT) {
            if (checkElementMatchesSelector(ctx, k, eff_val, scope_el)) {
                return k;
            }
            const found = walkQuerySelector(ctx, k, eff_val, scope_el);
            if (!jsIsNull(found)) {
                JS_FreeValue(ctx, k);
                return found;
            }
        }
        JS_FreeValue(ctx, k);
    }
    return jsNull();
}

fn walkQuerySelectorAll(ctx: *JSContext, node: JSValue, eff_val: JSValue, scope_el: JSValue, out_arr: JSValue) {
    let kids = JS_GetPropertyStr(ctx, node, "_children");
    if (!jsToBool(ctx, kids)) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, node, "childNodes");
    }
    defer JS_FreeValue(ctx, kids);
    const len = jsArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, i);
        if (getNodeTypeInt(ctx, k) == NODE_ELEMENT) {
            if (checkElementMatchesSelector(ctx, k, eff_val, scope_el)) {
                jsArrayPush(ctx, out_arr, k);
            }
            walkQuerySelectorAll(ctx, k, eff_val, scope_el, out_arr);
        }
        JS_FreeValue(ctx, k);
    }
}

@c fn qjs_parsed_element_query_selector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc == 0) return webidlThrowTypeError(ctx, "querySelector: 1 argument required");
    const eff = validateAndStripSelector(ctx, unsafe { argv[0] }, false);
    if (jsIsException(eff)) return eff;
    defer JS_FreeValue(ctx, eff);
    if (!jsToBool(ctx, eff)) return jsNull();
    const scope_el = getScopeElForNode(ctx, this_val);
    defer JS_FreeValue(ctx, scope_el);
    return walkQuerySelector(ctx, this_val, eff, scope_el);
}

@c fn qjs_parsed_element_query_selector_all(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc == 0) return webidlThrowTypeError(ctx, "querySelectorAll: 1 argument required");
    const eff = validateAndStripSelector(ctx, unsafe { argv[0] }, false);
    if (jsIsException(eff)) return eff;
    defer JS_FreeValue(ctx, eff);
    if (!jsToBool(ctx, eff)) return newEmptyNodeList(ctx);
    const scope_el = getScopeElForNode(ctx, this_val);
    defer JS_FreeValue(ctx, scope_el);
    const results = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, results);
    walkQuerySelectorAll(ctx, this_val, eff, scope_el, results);
    return newJsNodeList(ctx, results);
}

@c fn qjs_container_get_element_by_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    const id_s = if (argc >= 1) (jsValToOwnedSlice(ctx, alloc, unsafe { argv[0] }) catch return jsException()) else (unsafe { alloc.dupe(u8, "undefined") } catch return jsException());
    defer unsafe { alloc.free(id_s); }
    const sel_s = std.fmt.allocPrint(alloc, "#{s}", .{ id_s }) catch return jsException();
    defer unsafe { alloc.free(sel_s); }
    const sel_js = jsNewString(ctx, sel_s);
    defer JS_FreeValue(ctx, sel_js);
    return callMethod1(ctx, this_val, "querySelector", sel_js);
}

fn walkXmlTagName(ctx: *JSContext, node: JSValue, q: []const u8, is_star: bool, out_arr: JSValue) {
    const kids = JS_GetPropertyStr(ctx, node, "_children");
    defer JS_FreeValue(ctx, kids);
    const len = jsArrayLen(ctx, kids);
    const alloc = std.heap.c_allocator;
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const c = JS_GetPropertyUint32(ctx, kids, i);
        if (getNodeTypeInt(ctx, c) == NODE_ELEMENT) {
            if (is_star) {
                jsArrayPush(ctx, out_arr, c);
            } else {
                const tn_v = JS_GetPropertyStr(ctx, c, "tagName");
                const tn_s = jsValToOwnedSlice(ctx, alloc, tn_v) catch "";
                JS_FreeValue(ctx, tn_v);
                if (tn_s.len > 0) {
                    if (std.mem.eql(u8, tn_s, q)) jsArrayPush(ctx, out_arr, c);
                    unsafe { alloc.free(tn_s); }
                }
            }
            walkXmlTagName(ctx, c, q, is_star, out_arr);
        }
        JS_FreeValue(ctx, c);
    }
}

fn walkTagNameNS(ctx: *JSContext, node: JSValue, ns_is_star: bool, target_ns: ([]const u8)?, local_is_star: bool, target_local: []const u8, out_arr: JSValue) {
    const kids = JS_GetPropertyStr(ctx, node, "_children");
    defer JS_FreeValue(ctx, kids);
    const len = jsArrayLen(ctx, kids);
    const alloc = std.heap.c_allocator;
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const c = JS_GetPropertyUint32(ctx, kids, i);
        if (getNodeTypeInt(ctx, c) == NODE_ELEMENT) {
            let ns_ok = ns_is_star;
            if (!ns_ok) {
                const cns_v = JS_GetPropertyStr(ctx, c, "namespaceURI");
                defer JS_FreeValue(ctx, cns_v);
                if (target_ns == null) {
                    ns_ok = jsIsNull(cns_v) || jsIsUndefined(cns_v) || !jsToBool(ctx, cns_v);
                } else if (jsIsString(cns_v)) {
                    const cns_s = jsValToOwnedSlice(ctx, alloc, cns_v) catch "";
                    if (cns_s.len > 0) {
                        ns_ok = std.mem.eql(u8, cns_s, target_ns.?);
                        unsafe { alloc.free(cns_s); }
                    }
                }
            }
            if (ns_ok) {
                let loc_ok = local_is_star;
                if (!loc_ok) {
                    const cloc_v = JS_GetPropertyStr(ctx, c, "localName");
                    defer JS_FreeValue(ctx, cloc_v);
                    if (jsIsString(cloc_v)) {
                        const cloc_s = jsValToOwnedSlice(ctx, alloc, cloc_v) catch "";
                        if (cloc_s.len > 0) {
                            loc_ok = std.mem.eql(u8, cloc_s, target_local);
                            unsafe { alloc.free(cloc_s); }
                        }
                    }
                }
                if (loc_ok) jsArrayPush(ctx, out_arr, c);
            }
            walkTagNameNS(ctx, c, ns_is_star, target_ns, local_is_star, target_local, out_arr);
        }
        JS_FreeValue(ctx, c);
    }
}

@c fn qjs_parsed_element_get_elements_by_tag_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const tag_v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (isHtmlDocContext(ctx, this_val)) {
        return callMethod1(ctx, this_val, "querySelectorAll", tag_v);
    }
    const alloc = std.heap.c_allocator;
    const q = jsValToOwnedSlice(ctx, alloc, tag_v) catch return jsException();
    defer unsafe { alloc.free(q); }
    const results = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, results);
    walkXmlTagName(ctx, this_val, q, std.mem.eql(u8, q, "*"), results);
    return newJsNodeList(ctx, results);
}

@c fn qjs_container_get_elements_by_tag_name_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    const ns_v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    let target_ns: ([]u8)? = null;
    if (!jsIsNull(ns_v) && !jsIsUndefined(ns_v)) {
        const s = jsValToOwnedSlice(ctx, alloc, ns_v) catch return jsException();
        if (s.len == 0) {
            unsafe { alloc.free(s); }
        } else {
            target_ns = s;
        }
    }
    defer {
        if (tns := target_ns) unsafe { alloc.free(tns); }
    }
    const loc_s = if (argc >= 2) (jsValToOwnedSlice(ctx, alloc, unsafe { argv[1] }) catch return jsException()) else (unsafe { alloc.dupe(u8, "undefined") } catch return jsException());
    defer unsafe { alloc.free(loc_s); }

    const ns_is_star = if (tns := target_ns) std.mem.eql(u8, tns, "*") else false;
    const loc_is_star = std.mem.eql(u8, loc_s, "*");
    const results = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, results);
    walkTagNameNS(ctx, this_val, ns_is_star, target_ns, loc_is_star, loc_s, results);
    return newJsNodeList(ctx, results);
}

@c fn qjs_container_get_elements_by_class_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    const cls_s = if (argc >= 1) (jsValToOwnedSlice(ctx, alloc, unsafe { argv[0] }) catch return jsException()) else (unsafe { alloc.dupe(u8, "undefined") } catch return jsException());
    defer unsafe { alloc.free(cls_s); }
    const sel_s = std.fmt.allocPrint(alloc, ".{s}", .{ cls_s }) catch return jsException();
    defer unsafe { alloc.free(sel_s); }
    const sel_js = jsNewString(ctx, sel_s);
    defer JS_FreeValue(ctx, sel_js);
    return callMethod1(ctx, this_val, "querySelectorAll", sel_js);
}

@c fn qjs_parsed_element_get_outer_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const is_html = isHtmlDocContext(ctx, this_val);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    if (is_html) {
        return callMethod1(ctx, g, "__capsurf_serializeHtmlNode", this_val);
    }
    return callMethod3(ctx, g, "__capsurf_serializeXmlNode", this_val, jsNull(), jsBool(true));
}

@c fn qjs_parsed_element_get_inner_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const is_html = isHtmlDocContext(ctx, this_val);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const kids = JS_GetPropertyStr(ctx, this_val, "_children");
    defer JS_FreeValue(ctx, kids);
    const len = jsArrayLen(ctx, kids);
    const alloc = std.heap.c_allocator;
    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, i);
        const part = if (is_html) callMethod1(ctx, g, "__capsurf_serializeHtmlNode", k) else callMethod3(ctx, g, "__capsurf_serializeXmlNode", k, jsNull(), jsBool(true));
        JS_FreeValue(ctx, k);
        if (jsIsException(part)) return part;
        const ps = jsValToOwnedSlice(ctx, alloc, part) catch "";
        JS_FreeValue(ctx, part);
        if (ps.len > 0) {
            out.appendSlice(ps) catch {
                unsafe { alloc.free(ps); }
                return jsException();
            };
            unsafe { alloc.free(ps); }
        }
    }
    return jsNewString(ctx, out.items);
}

@c fn qjs_parsed_element_set_inner_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    const raw = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    // XML documents require well-formed fragment markup; throw SyntaxError before mutating children.
    if (!jsIsNull(raw)) {
        const od_chk = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
        let is_xml_doc_set = false;
        if (jsIsObject(od_chk)) {
            const ct_v = JS_GetPropertyStr(ctx, od_chk, "contentType");
            const ct_s = jsValToOwnedSlice(ctx, alloc, ct_v) catch "";
            if (ct_s.len > 0) {
                if (!std.mem.eql(u8, ct_s, "text/html")) is_xml_doc_set = true;
                unsafe { alloc.free(ct_s); }
            }
            JS_FreeValue(ctx, ct_v);
        }
        JS_FreeValue(ctx, od_chk);
        if (is_xml_doc_set) {
            const val_fn = JS_GetPropertyStr(ctx, g, "__capsurf_validateXmlFragment");
            defer JS_FreeValue(ctx, val_fn);
            if (JS_IsFunction(ctx, val_fn)) {
                let vargs: [1]JSValue = [raw];
                const vr = JS_Call(ctx, val_fn, g, 1, unsafe { @ptrCast(&vargs[0]) });
                if (jsIsException(vr)) return vr;
                const ok = jsToBool(ctx, vr);
                JS_FreeValue(ctx, vr);
                if (!ok) {
                    return webidlThrowDOMException(ctx, "The provided markup is not well-formed XML.", "SyntaxError");
                }
            }
        }
    }

    * = JS_SetPropertyStr(ctx, this_val, "_children", JS_NewArray(ctx));
    const ep_v = JS_GetPropertyStr(ctx, g, "__capsurf_domMutationEpoch");
    let ep: i32 = 0;
    if (ep_v.tag == JS_TAG_INT) ep = @truncate(@as(i64, @bitCast(ep_v.u.uint64)));
    JS_FreeValue(ctx, ep_v);
    * = JS_SetPropertyStr(ctx, g, "__capsurf_domMutationEpoch", jsInt(ep + 1));

    const str = jsValToOwnedSlice(ctx, alloc, raw) catch return jsException();
    defer unsafe { alloc.free(str); }

    // W3C HTML5 fragment parsing for <html> element (preserves <head>, <body>, <frameset>, trailing comments)
    let is_html_root_frag = false;
    const ln_v = JS_GetPropertyStr(ctx, this_val, "localName");
    if (!jsIsNull(ln_v) && !jsIsUndefined(ln_v)) {
        const ln_s = jsValToOwnedSlice(ctx, alloc, ln_v) catch "";
        if (ln_s.len > 0) {
            if (std.ascii.eqlIgnoreCase(ln_s, "html")) is_html_root_frag = true;
            unsafe { alloc.free(ln_s); }
        }
    }
    JS_FreeValue(ctx, ln_v);
    if (is_html_root_frag) {
        let ns_v = JS_GetPropertyStr(ctx, this_val, "_namespaceURI");
        if (jsIsNull(ns_v) || jsIsUndefined(ns_v)) {
            JS_FreeValue(ctx, ns_v);
            ns_v = JS_GetPropertyStr(ctx, this_val, "namespaceURI");
        }
        if (!jsIsNull(ns_v) && !jsIsUndefined(ns_v)) {
            const ns_s = jsValToOwnedSlice(ctx, alloc, ns_v) catch "";
            if (ns_s.len > 0) {
                if (!std.mem.eql(u8, ns_s, "http://www.w3.org/1999/xhtml")) is_html_root_frag = false;
                unsafe { alloc.free(ns_s); }
            }
        }
        JS_FreeValue(ctx, ns_v);
    }
    if (!is_html_root_frag && str.len == 0) return jsUndefined();
    if (is_html_root_frag) {
        const frag_fn = JS_GetPropertyStr(ctx, g, "__capsurf_parse_html_fragment");
        defer JS_FreeValue(ctx, frag_fn);
        if (JS_IsFunction(ctx, frag_fn)) {
            const html_js = jsNewString(ctx, str);
            defer JS_FreeValue(ctx, html_js);
            const tag_js = jsNewString(ctx, "html");
            defer JS_FreeValue(ctx, tag_js);
            let fargs: [3]JSValue = [html_js, tag_js, jsInt(3)];
            const frag_nodes = JS_Call(ctx, frag_fn, g, 3, unsafe { @ptrCast(&fargs[0]) });
            if (jsIsException(frag_nodes)) return frag_nodes;
            if (JS_IsArray(frag_nodes)) {
                defer JS_FreeValue(ctx, frag_nodes);
                const target_doc = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
                defer JS_FreeValue(ctx, target_doc);
                const has_target_doc = jsToBool(ctx, target_doc);
                if (has_target_doc) {
                    * = JS_SetPropertyStr(ctx, target_doc, "_capsurfIdDirty", jsBool(true));
                }
                const flen = jsArrayLen(ctx, frag_nodes);
                let fi: u32 = 0;
                while (fi < flen) : (fi += 1) {
                    const fn_node = JS_GetPropertyUint32(ctx, frag_nodes, fi);
                    const r = callMethod1(ctx, this_val, "appendChild", fn_node);
                    if (jsIsException(r)) {
                        JS_FreeValue(ctx, fn_node);
                        return r;
                    }
                    JS_FreeValue(ctx, r);
                    if (has_target_doc) setSubtreeOwnerDocument(ctx, fn_node, target_doc);
                    JS_FreeValue(ctx, fn_node);
                }
                return jsUndefined();
            }
            JS_FreeValue(ctx, frag_nodes);
        }
    }

    const str_js = jsNewString(ctx, str);
    defer JS_FreeValue(ctx, str_js);
    const mime_js = jsNewString(ctx, "text/html");
    defer JS_FreeValue(ctx, mime_js);
    const parsed = parseDocumentInternal(ctx, str_js, mime_js);
    if (jsIsException(parsed)) return parsed;
    defer JS_FreeValue(ctx, parsed);

    const head_el = JS_GetPropertyStr(ctx, parsed, "head");
    const body_el = JS_GetPropertyStr(ctx, parsed, "body");
    defer JS_FreeValue(ctx, head_el);
    defer JS_FreeValue(ctx, body_el);

    const head_kids = if (jsIsObject(head_el)) JS_GetPropertyStr(ctx, head_el, "_children") else JS_NewArray(ctx);
    const body_kids = if (jsIsObject(body_el)) JS_GetPropertyStr(ctx, body_el, "_children") else JS_NewArray(ctx);
    defer JS_FreeValue(ctx, head_kids);
    defer JS_FreeValue(ctx, body_kids);

    const hlen = jsArrayLen(ctx, head_kids);
    const blen = jsArrayLen(ctx, body_kids);
    const nodes = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, nodes);
    let ni: u32 = 0;

    if (hlen > 0 || blen > 0) {
        let i: u32 = 0;
        while (i < hlen) : (i += 1) {
            * = JS_SetPropertyUint32(ctx, nodes, ni, JS_GetPropertyUint32(ctx, head_kids, i));
            ni += 1;
        }
        i = 0;
        while (i < blen) : (i += 1) {
            * = JS_SetPropertyUint32(ctx, nodes, ni, JS_GetPropertyUint32(ctx, body_kids, i));
            ni += 1;
        }
    } else {
        const pkids = JS_GetPropertyStr(ctx, parsed, "_children");
        defer JS_FreeValue(ctx, pkids);
        const plen = jsArrayLen(ctx, pkids);
        let i: u32 = 0;
        while (i < plen) : (i += 1) {
            * = JS_SetPropertyUint32(ctx, nodes, ni, JS_GetPropertyUint32(ctx, pkids, i));
            ni += 1;
        }
    }

    const target_doc = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    defer JS_FreeValue(ctx, target_doc);
    const has_target_doc = jsToBool(ctx, target_doc);
    if (has_target_doc) {
        * = JS_SetPropertyStr(ctx, target_doc, "_capsurfIdDirty", jsBool(true));
    }
    let i: u32 = 0;
    while (i < ni) : (i += 1) {
        const n = JS_GetPropertyUint32(ctx, nodes, i);
        if (has_target_doc) setSubtreeOwnerDocument(ctx, n, target_doc);
        const r = callMethod1(ctx, this_val, "appendChild", n);
        if (jsIsException(r)) {
            JS_FreeValue(ctx, n);
            return r;
        }
        JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, n);
    }
    return jsUndefined();
}

@c fn qjs_parsed_element_lookup_namespace_uri(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    let p_opt: ([]u8)? = null;
    if (argc >= 1 && !jsIsNull(unsafe { argv[0] }) && !jsIsUndefined(unsafe { argv[0] })) {
        const s = jsValToOwnedSlice(ctx, alloc, unsafe { argv[0] }) catch return jsException();
        if (s.len == 0) {
            unsafe { alloc.free(s); }
        } else {
            p_opt = s;
        }
    }
    defer {
        if (p := p_opt) unsafe { alloc.free(p); }
    }
    if (p := p_opt) {
        if (std.mem.eql(u8, p, "xml")) return jsNewString(ctx, "http://www.w3.org/XML/1998/namespace");
        if (std.mem.eql(u8, p, "xmlns")) return jsNewString(ctx, "http://www.w3.org/2000/xmlns/");
    }

    let n = JS_DupValue(ctx, this_val);
    while (getNodeTypeInt(ctx, n) == NODE_ELEMENT) {
        if (p_opt == null) {
            if (hasElAttr(ctx, n, "xmlns")) {
                const v = getElAttrOwned(ctx, alloc, n, "xmlns");
                JS_FreeValue(ctx, n);
                if (vs := v) {
                    defer unsafe { alloc.free(vs); }
                    return if (vs.len > 0) jsNewString(ctx, vs) else jsNull();
                }
                return jsNull();
            }
        } else {
            const p = p_opt.?;
            const aname = std.fmt.allocPrint(alloc, "xmlns:{s}", .{ p }) catch return jsException();
            const has_a = hasElAttr(ctx, n, aname);
            if (has_a) {
                const v = getElAttrOwned(ctx, alloc, n, aname);
                unsafe { alloc.free(aname); }
                JS_FreeValue(ctx, n);
                if (vs := v) {
                    defer unsafe { alloc.free(vs); }
                    return if (vs.len > 0) jsNewString(ctx, vs) else jsNull();
                }
                return jsNull();
            }
            unsafe { alloc.free(aname); }

            const attrs = JS_GetPropertyStr(ctx, n, "attributes");
            if (jsIsObject(attrs)) {
                const alen = jsArrayLen(ctx, attrs);
                let i: u32 = 0;
                while (i < alen) : (i += 1) {
                    const a = JS_GetPropertyUint32(ctx, attrs, i);
                    const ap = JS_GetPropertyStr(ctx, a, "prefix");
                    const al = JS_GetPropertyStr(ctx, a, "localName");
                    const ap_s = jsValToOwnedSlice(ctx, alloc, ap) catch "";
                    const al_s = jsValToOwnedSlice(ctx, alloc, al) catch "";
                    JS_FreeValue(ctx, ap);
                    JS_FreeValue(ctx, al);
                    const hit = std.mem.eql(u8, ap_s, "xmlns") && std.mem.eql(u8, al_s, p);
                    if (ap_s.len > 0) unsafe { alloc.free(ap_s); }
                    if (al_s.len > 0) unsafe { alloc.free(al_s); }
                    if (hit) {
                        const av = JS_GetPropertyStr(ctx, a, "value");
                        JS_FreeValue(ctx, a);
                        JS_FreeValue(ctx, attrs);
                        JS_FreeValue(ctx, n);
                        if (jsToBool(ctx, av)) return av;
                        JS_FreeValue(ctx, av);
                        return jsNull();
                    }
                    JS_FreeValue(ctx, a);
                }
            }
            JS_FreeValue(ctx, attrs);
        }
        let next_n = JS_GetPropertyStr(ctx, n, "parentElement");
        if (!jsToBool(ctx, next_n)) {
            JS_FreeValue(ctx, next_n);
            next_n = JS_GetPropertyStr(ctx, n, "parentNode");
        }
        JS_FreeValue(ctx, n);
        n = next_n;
    }
    JS_FreeValue(ctx, n);
    return jsNull();
}

@c fn qjs_delegate_event_target_method(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = func_data;
    const et_ctor = getGlobalProp(ctx, "EventTarget");
    defer JS_FreeValue(ctx, et_ctor);
    if (JS_IsFunction(ctx, et_ctor)) {
        const et_proto = JS_GetPropertyStr(ctx, et_ctor, "prototype");
        defer JS_FreeValue(ctx, et_proto);
        const mname: []const u8 = if (magic == 0) "addEventListener" else if (magic == 1) "removeEventListener" else "dispatchEvent";
        const mfn = JS_GetPropertyStr(ctx, et_proto, unsafe { @ptrCast(mname.ptr) });
        defer JS_FreeValue(ctx, mfn);
        if (JS_IsFunction(ctx, mfn)) {
            return JS_Call(ctx, mfn, this_val, argc, argv);
        }
    }
    if (magic == 2) return jsBool(true);
    return jsUndefined();
}

@c fn qjs_parsed_element_attach_internals(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const html_ctor = getGlobalProp(ctx, "HTMLElement");
    defer JS_FreeValue(ctx, html_ctor);
    if (JS_IsFunction(ctx, html_ctor)) {
        const proto = JS_GetPropertyStr(ctx, html_ctor, "prototype");
        defer JS_FreeValue(ctx, proto);
        const fn_v = JS_GetPropertyStr(ctx, proto, "attachInternals");
        defer JS_FreeValue(ctx, fn_v);
        if (JS_IsFunction(ctx, fn_v)) {
            return JS_Call(ctx, fn_v, this_val, argc, argv);
        }
    }
    return webidlThrowDOMException(ctx, "Failed to execute 'attachInternals' on 'HTMLElement': The target element is not a custom element.", "NotSupportedError");
}

@c fn qjs_parsed_element_get_is_connected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let curr = JS_DupValue(ctx, this_val);
    while (jsIsObject(curr)) {
        const nt = getNodeTypeInt(ctx, curr);
        if (nt == NODE_DOCUMENT) {
            JS_FreeValue(ctx, curr);
            return jsBool(true);
        }
        if (nt == NODE_DOCUMENT_FRAGMENT) {
            const host = JS_GetPropertyStr(ctx, curr, "host");
            if (jsToBool(ctx, host)) {
                JS_FreeValue(ctx, curr);
                curr = host;
                continue;
            }
            JS_FreeValue(ctx, host);
        }
        let next_c = JS_GetPropertyStr(ctx, curr, "parentNode");
        if (!jsToBool(ctx, next_c)) {
            JS_FreeValue(ctx, next_c);
            next_c = JS_GetPropertyStr(ctx, curr, "parentElement");
        }
        JS_FreeValue(ctx, curr);
        curr = next_c;
    }
    JS_FreeValue(ctx, curr);
    return jsBool(false);
}

@c fn qjs_parsed_element_get_bounding_client_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const el_ctor = getGlobalProp(ctx, "Element");
    defer JS_FreeValue(ctx, el_ctor);
    if (JS_IsFunction(ctx, el_ctor)) {
        const proto = JS_GetPropertyStr(ctx, el_ctor, "prototype");
        defer JS_FreeValue(ctx, proto);
        const fn_v = JS_GetPropertyStr(ctx, proto, "getBoundingClientRect");
        defer JS_FreeValue(ctx, fn_v);
        if (JS_IsFunction(ctx, fn_v)) {
            return JS_Call(ctx, fn_v, this_val, argc, argv);
        }
    }
    const r = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, r, "x", jsInt(0));
    * = JS_SetPropertyStr(ctx, r, "y", jsInt(0));
    * = JS_SetPropertyStr(ctx, r, "left", jsInt(0));
    * = JS_SetPropertyStr(ctx, r, "top", jsInt(0));
    * = JS_SetPropertyStr(ctx, r, "right", jsInt(0));
    * = JS_SetPropertyStr(ctx, r, "bottom", jsInt(0));
    * = JS_SetPropertyStr(ctx, r, "width", jsInt(0));
    * = JS_SetPropertyStr(ctx, r, "height", jsInt(0));
    return r;
}

@c fn qjs_parsed_element_get_client_rects(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const el_ctor = getGlobalProp(ctx, "Element");
    defer JS_FreeValue(ctx, el_ctor);
    if (JS_IsFunction(ctx, el_ctor)) {
        const proto = JS_GetPropertyStr(ctx, el_ctor, "prototype");
        defer JS_FreeValue(ctx, proto);
        const fn_v = JS_GetPropertyStr(ctx, proto, "getClientRects");
        defer JS_FreeValue(ctx, fn_v);
        if (JS_IsFunction(ctx, fn_v)) {
            return JS_Call(ctx, fn_v, this_val, argc, argv);
        }
    }
    const arr = JS_NewArray(ctx);
    const rect = callMethod0(ctx, this_val, "getBoundingClientRect");
    * = JS_SetPropertyUint32(ctx, arr, 0, rect);
    return arr;
}

@c fn qjs_parsed_element_check_visibility(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const el_ctor = getGlobalProp(ctx, "Element");
    defer JS_FreeValue(ctx, el_ctor);
    if (JS_IsFunction(ctx, el_ctor)) {
        const proto = JS_GetPropertyStr(ctx, el_ctor, "prototype");
        defer JS_FreeValue(ctx, proto);
        const fn_v = JS_GetPropertyStr(ctx, proto, "checkVisibility");
        defer JS_FreeValue(ctx, fn_v);
        if (JS_IsFunction(ctx, fn_v)) {
            return JS_Call(ctx, fn_v, this_val, argc, argv);
        }
    }
    const ic = JS_GetPropertyStr(ctx, this_val, "isConnected");
    defer JS_FreeValue(ctx, ic);
    return jsBool(jsToBool(ctx, ic));
}

@c fn qjs_parsed_element_matches(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc == 0) return webidlThrowTypeError(ctx, "Failed to execute 'matches' on 'Element': 1 argument required, but only 0 present.");
    const eff = validateAndStripSelector(ctx, unsafe { argv[0] }, true);
    if (jsIsException(eff)) return eff;
    defer JS_FreeValue(ctx, eff);
    if (!jsToBool(ctx, eff)) return jsBool(false);
    const scope_el = getScopeElForNode(ctx, this_val);
    defer JS_FreeValue(ctx, scope_el);
    return jsBool(checkElementMatchesSelector(ctx, this_val, eff, scope_el));
}

@c fn qjs_parsed_element_webkit_matches_selector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc == 0) return webidlThrowTypeError(ctx, "Failed to execute 'webkitMatchesSelector' on 'Element': 1 argument required, but only 0 present.");
    return callMethod1(ctx, this_val, "matches", unsafe { argv[0] });
}

fn hasScopePseudo(s: []const u8): bool {
    let i: usize = 0;
    while (i + 6 <= s.len) : (i += 1) {
        if (eqlIgnoreCase(s[i .. i + 6], ":scope")) {
            if (i + 6 == s.len) return true;
            const nc = s[i + 6];
            if (!isIdentChar(nc) && nc < 0x80) return true;
        }
    }
    return false;
}

@c fn qjs_parsed_element_closest(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc == 0) return webidlThrowTypeError(ctx, "Failed to execute 'closest' on 'Element': 1 argument required, but only 0 present.");
    const eff = validateAndStripSelector(ctx, unsafe { argv[0] }, false);
    if (jsIsException(eff)) return eff;
    defer JS_FreeValue(ctx, eff);
    if (!jsToBool(ctx, eff)) return jsNull();

    const alloc = std.heap.c_allocator;
    const raw_s = jsValToOwnedSlice(ctx, alloc, eff) catch return jsNull();
    defer unsafe { alloc.free(raw_s); }
    const s = std.mem.trim(u8, raw_s, " \t\n\r");

    const matcher_fn = getGlobalProp(ctx, "matchesElementSelector");
    const has_matcher = JS_IsFunction(ctx, matcher_fn);
    JS_FreeValue(ctx, matcher_fn);
    const use_scope = has_matcher && hasScopePseudo(s);

    let curr = JS_DupValue(ctx, this_val);
    while (getNodeTypeInt(ctx, curr) == NODE_ELEMENT) {
        if (use_scope) {
            if (checkElementMatchesSelector(ctx, curr, eff, this_val)) return curr;
        } else {
            const m = callMethod1(ctx, curr, "matches", eff);
            const mb = jsToBool(ctx, m);
            JS_FreeValue(ctx, m);
            if (mb) return curr;
        }
        let next_c = JS_GetPropertyStr(ctx, curr, "parentElement");
        if (!jsToBool(ctx, next_c)) {
            JS_FreeValue(ctx, next_c);
            next_c = JS_GetPropertyStr(ctx, curr, "parentNode");
        }
        JS_FreeValue(ctx, curr);
        curr = next_c;
    }
    JS_FreeValue(ctx, curr);
    return jsNull();
}

@c fn qjs_parsed_element_clone_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const deep = if (argc >= 1) jsToBool(ctx, unsafe { argv[0] }) else false;
    const doc = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    defer JS_FreeValue(ctx, doc);
    const has_doc = jsIsObject(doc);

    let qname = JS_GetPropertyStr(ctx, this_val, "_qname");
    if (jsIsUndefined(qname)) {
        JS_FreeValue(ctx, qname);
        const pfx = JS_GetPropertyStr(ctx, this_val, "prefix");
        const loc = JS_GetPropertyStr(ctx, this_val, "localName");
        if (jsToBool(ctx, pfx)) {
            const alloc = std.heap.c_allocator;
            const ps = jsValToOwnedSlice(ctx, alloc, pfx) catch "";
            const ls = jsValToOwnedSlice(ctx, alloc, loc) catch "";
            const joined = std.fmt.allocPrint(alloc, "{s}:{s}", .{ ps, ls }) catch "";
            qname = jsNewString(ctx, joined);
            if (ps.len > 0) unsafe { alloc.free(ps); }
            if (ls.len > 0) unsafe { alloc.free(ls); }
            if (joined.len > 0) unsafe { alloc.free(joined); }
        } else if (jsToBool(ctx, loc)) {
            qname = JS_DupValue(ctx, loc);
        } else {
            qname = JS_GetPropertyStr(ctx, this_val, "tagName");
        }
        JS_FreeValue(ctx, pfx);
        JS_FreeValue(ctx, loc);
    }
    defer JS_FreeValue(ctx, qname);

    const ns = JS_GetPropertyStr(ctx, this_val, "namespaceURI");
    defer JS_FreeValue(ctx, ns);
    const pe_ctor = getGlobalProp(ctx, "ParsedElement");
    defer JS_FreeValue(ctx, pe_ctor);
    let cargs: [3]JSValue = [qname, if (has_doc) doc else jsNull(), ns];
    const clone = JS_CallConstructor(ctx, pe_ctor, 3, unsafe { @ptrCast(&cargs[0]) });
    if (jsIsException(clone)) return clone;

    const attr_names = callMethod0(ctx, this_val, "getAttributeNames");
    defer JS_FreeValue(ctx, attr_names);
    const alen = jsArrayLen(ctx, attr_names);
    let i: u32 = 0;
    while (i < alen) : (i += 1) {
        const an = JS_GetPropertyUint32(ctx, attr_names, i);
        const av = callMethod1(ctx, this_val, "getAttribute", an);
        const sr = callMethod2(ctx, clone, "setAttribute", an, av);
        JS_FreeValue(ctx, sr);
        JS_FreeValue(ctx, av);
        JS_FreeValue(ctx, an);
    }

    if (deep) {
        const kids = JS_GetPropertyStr(ctx, this_val, "_children");
        defer JS_FreeValue(ctx, kids);
        const klen = jsArrayLen(ctx, kids);
        let j: u32 = 0;
        while (j < klen) : (j += 1) {
            const child = JS_GetPropertyUint32(ctx, kids, j);
            if (jsIsObject(child)) {
                const cn_fn = JS_GetPropertyStr(ctx, child, "cloneNode");
                if (JS_IsFunction(ctx, cn_fn)) {
                    let args: [1]JSValue = [jsBool(true)];
                    const cloned_child = JS_Call(ctx, cn_fn, child, 1, unsafe { @ptrCast(&args[0]) });
                    const ar = callMethod1(ctx, clone, "appendChild", cloned_child);
                    JS_FreeValue(ctx, ar);
                    JS_FreeValue(ctx, cloned_child);
                } else {
                    const cnt = getNodeTypeInt(ctx, child);
                    if (cnt == NODE_TEXT || cnt == NODE_COMMENT) {
                        let txt = JS_GetPropertyStr(ctx, child, "textContent");
                        if (!jsToBool(ctx, txt)) {
                            JS_FreeValue(ctx, txt);
                            txt = JS_GetPropertyStr(ctx, child, "nodeValue");
                        }
                        if (!jsToBool(ctx, txt)) {
                            JS_FreeValue(ctx, txt);
                            txt = jsNewString(ctx, "");
                        }
                        const method_name: []const u8 = if (cnt == NODE_TEXT) "createTextNode" else "createComment";
                        let node_c = jsUndefined();
                        if (has_doc) {
                            const cf = JS_GetPropertyStr(ctx, doc, unsafe { @ptrCast(method_name.ptr) });
                            if (JS_IsFunction(ctx, cf)) {
                                let args: [1]JSValue = [txt];
                                node_c = JS_Call(ctx, cf, doc, 1, unsafe { @ptrCast(&args[0]) });
                            }
                            JS_FreeValue(ctx, cf);
                        }
                        if (jsIsUndefined(node_c)) {
                            node_c = JS_NewObject(ctx);
                            * = JS_SetPropertyStr(ctx, node_c, "nodeType", jsInt(cnt));
                            * = JS_SetPropertyStr(ctx, node_c, "nodeName", jsNewString(ctx, if (cnt == NODE_TEXT) "#text" else "#comment"));
                            * = JS_SetPropertyStr(ctx, node_c, "textContent", JS_DupValue(ctx, txt));
                            * = JS_SetPropertyStr(ctx, node_c, "nodeValue", JS_DupValue(ctx, txt));
                            * = JS_SetPropertyStr(ctx, node_c, "ownerDocument", if (has_doc) JS_DupValue(ctx, doc) else jsNull());
                            * = JS_DefinePropertyValueStr(ctx, node_c, "_parentNode", JS_DupValue(ctx, clone), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                        }
                        const ar = callMethod1(ctx, clone, "appendChild", node_c);
                        JS_FreeValue(ctx, ar);
                        JS_FreeValue(ctx, node_c);
                        JS_FreeValue(ctx, txt);
                    }
                }
                JS_FreeValue(ctx, cn_fn);
            }
            JS_FreeValue(ctx, child);
        }
    }
    return clone;
}

@c fn qjs_parsed_element_get_to_string_tag(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let tv = JS_GetPropertyStr(ctx, this_val, "localName");
    if (!jsToBool(ctx, tv)) {
        JS_FreeValue(ctx, tv);
        tv = JS_GetPropertyStr(ctx, this_val, "tagName");
    }
    defer JS_FreeValue(ctx, tv);
    const alloc = std.heap.c_allocator;
    const raw_t = if (jsIsString(tv)) (jsValToOwnedSlice(ctx, alloc, tv) catch "") else "";
    if (raw_t.len == 0) return jsNewString(ctx, "HTMLElement");
    defer unsafe { alloc.free(raw_t); }
    const t = toLowerAlloc(alloc, raw_t) catch return jsNewString(ctx, "HTMLElement");
    defer unsafe { alloc.free(t); }

    if (std.mem.eql(u8, t, "div")) return jsNewString(ctx, "HTMLDivElement");
    if (std.mem.eql(u8, t, "span")) return jsNewString(ctx, "HTMLSpanElement");
    if (std.mem.eql(u8, t, "p")) return jsNewString(ctx, "HTMLParagraphElement");
    if (std.mem.eql(u8, t, "a")) return jsNewString(ctx, "HTMLAnchorElement");
    if (std.mem.eql(u8, t, "img")) return jsNewString(ctx, "HTMLImageElement");
    if (std.mem.eql(u8, t, "input")) return jsNewString(ctx, "HTMLInputElement");
    if (std.mem.eql(u8, t, "button")) return jsNewString(ctx, "HTMLButtonElement");
    if (std.mem.eql(u8, t, "form")) return jsNewString(ctx, "HTMLFormElement");
    if (std.mem.eql(u8, t, "select")) return jsNewString(ctx, "HTMLSelectElement");
    if (std.mem.eql(u8, t, "option")) return jsNewString(ctx, "HTMLOptionElement");
    if (std.mem.eql(u8, t, "textarea")) return jsNewString(ctx, "HTMLTextAreaElement");
    if (std.mem.eql(u8, t, "label")) return jsNewString(ctx, "HTMLLabelElement");
    if (std.mem.eql(u8, t, "iframe")) return jsNewString(ctx, "HTMLIFrameElement");
    if (std.mem.eql(u8, t, "script")) return jsNewString(ctx, "HTMLScriptElement");
    if (std.mem.eql(u8, t, "style")) return jsNewString(ctx, "HTMLStyleElement");
    if (std.mem.eql(u8, t, "link")) return jsNewString(ctx, "HTMLLinkElement");
    if (std.mem.eql(u8, t, "meta")) return jsNewString(ctx, "HTMLMetaElement");
    if (std.mem.eql(u8, t, "title")) return jsNewString(ctx, "HTMLTitleElement");
    if (std.mem.eql(u8, t, "head")) return jsNewString(ctx, "HTMLHeadElement");
    if (std.mem.eql(u8, t, "body")) return jsNewString(ctx, "HTMLBodyElement");
    if (std.mem.eql(u8, t, "html")) return jsNewString(ctx, "HTMLHtmlElement");
    if (std.mem.eql(u8, t, "canvas")) return jsNewString(ctx, "HTMLCanvasElement");
    if (std.mem.eql(u8, t, "template")) return jsNewString(ctx, "HTMLTemplateElement");
    if (std.mem.eql(u8, t, "table")) return jsNewString(ctx, "HTMLTableElement");
    if (std.mem.eql(u8, t, "tr")) return jsNewString(ctx, "HTMLTableRowElement");
    if (std.mem.eql(u8, t, "td") || std.mem.eql(u8, t, "th")) return jsNewString(ctx, "HTMLTableCellElement");
    if (std.mem.eql(u8, t, "thead") || std.mem.eql(u8, t, "tbody") || std.mem.eql(u8, t, "tfoot")) return jsNewString(ctx, "HTMLTableSectionElement");
    if (std.mem.eql(u8, t, "caption")) return jsNewString(ctx, "HTMLTableCaptionElement");
    if (std.mem.eql(u8, t, "col") || std.mem.eql(u8, t, "colgroup")) return jsNewString(ctx, "HTMLTableColElement");
    if (std.mem.eql(u8, t, "ul")) return jsNewString(ctx, "HTMLUListElement");
    if (std.mem.eql(u8, t, "ol")) return jsNewString(ctx, "HTMLOListElement");
    if (std.mem.eql(u8, t, "dl")) return jsNewString(ctx, "HTMLDListElement");
    if (std.mem.eql(u8, t, "li")) return jsNewString(ctx, "HTMLLIElement");
    if (std.mem.eql(u8, t, "br")) return jsNewString(ctx, "HTMLBRElement");
    if (std.mem.eql(u8, t, "hr")) return jsNewString(ctx, "HTMLHRElement");
    if (std.mem.eql(u8, t, "pre") || std.mem.eql(u8, t, "listing") || std.mem.eql(u8, t, "xmp")) return jsNewString(ctx, "HTMLPreElement");
    if (std.mem.eql(u8, t, "data")) return jsNewString(ctx, "HTMLDataElement");
    if (std.mem.eql(u8, t, "del") || std.mem.eql(u8, t, "ins")) return jsNewString(ctx, "HTMLModElement");
    if (std.mem.eql(u8, t, "dir")) return jsNewString(ctx, "HTMLDirectoryElement");
    if (std.mem.eql(u8, t, "font")) return jsNewString(ctx, "HTMLFontElement");
    if (std.mem.eql(u8, t, "map")) return jsNewString(ctx, "HTMLMapElement");
    if (std.mem.eql(u8, t, "object")) return jsNewString(ctx, "HTMLObjectElement");
    if (std.mem.eql(u8, t, "time")) return jsNewString(ctx, "HTMLTimeElement");
    if (std.mem.eql(u8, t, "picture")) return jsNewString(ctx, "HTMLPictureElement");
    if (std.mem.eql(u8, t, "source")) return jsNewString(ctx, "HTMLSourceElement");
    if (std.mem.eql(u8, t, "track")) return jsNewString(ctx, "HTMLTrackElement");
    if (std.mem.eql(u8, t, "video")) return jsNewString(ctx, "HTMLVideoElement");
    if (std.mem.eql(u8, t, "audio")) return jsNewString(ctx, "HTMLAudioElement");
    if (std.mem.eql(u8, t, "embed")) return jsNewString(ctx, "HTMLEmbedElement");
    if (std.mem.eql(u8, t, "slot")) return jsNewString(ctx, "HTMLSlotElement");
    if (std.mem.eql(u8, t, "details")) return jsNewString(ctx, "HTMLDetailsElement");
    if (std.mem.eql(u8, t, "dialog")) return jsNewString(ctx, "HTMLDialogElement");
    if (std.mem.eql(u8, t, "datalist")) return jsNewString(ctx, "HTMLDataListElement");
    if (std.mem.eql(u8, t, "fieldset")) return jsNewString(ctx, "HTMLFieldSetElement");
    if (std.mem.eql(u8, t, "legend")) return jsNewString(ctx, "HTMLLegendElement");
    if (std.mem.eql(u8, t, "optgroup")) return jsNewString(ctx, "HTMLOptGroupElement");
    if (std.mem.eql(u8, t, "base")) return jsNewString(ctx, "HTMLBaseElement");
    if (std.mem.eql(u8, t, "area")) return jsNewString(ctx, "HTMLAreaElement");
    if (std.mem.eql(u8, t, "blockquote") || std.mem.eql(u8, t, "q")) return jsNewString(ctx, "HTMLQuoteElement");
    if (std.mem.eql(u8, t, "output")) return jsNewString(ctx, "HTMLOutputElement");
    if (std.mem.eql(u8, t, "progress")) return jsNewString(ctx, "HTMLProgressElement");
    if (std.mem.eql(u8, t, "meter")) return jsNewString(ctx, "HTMLMeterElement");
    if (std.mem.eql(u8, t, "geolocation")) return jsNewString(ctx, "HTMLGeolocationElement");
    if (std.mem.eql(u8, t, "usermedia")) return jsNewString(ctx, "HTMLUserMediaElement");
    if (std.mem.eql(u8, t, "marquee")) return jsNewString(ctx, "HTMLMarqueeElement");
    if (std.mem.eql(u8, t, "param")) return jsNewString(ctx, "HTMLParamElement");
    if (std.mem.eql(u8, t, "frameset")) return jsNewString(ctx, "HTMLFrameSetElement");
    if (std.mem.eql(u8, t, "frame")) return jsNewString(ctx, "HTMLFrameElement");
    if (std.mem.eql(u8, t, "menu")) return jsNewString(ctx, "HTMLMenuElement");
    if (t.len == 2 && t[0] == 'h' && t[1] >= '1' && t[1] <= '6') return jsNewString(ctx, "HTMLHeadingElement");
    return jsNewString(ctx, "HTMLElement");
}

@c fn qjs_parsed_element_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const alloc = std.heap.c_allocator;
    const loc_v = JS_GetPropertyStr(ctx, this_val, "localName");
    defer JS_FreeValue(ctx, loc_v);
    const loc = if (jsIsString(loc_v)) (jsValToOwnedSlice(ctx, alloc, loc_v) catch "") else "";
    defer {
        if (loc.len > 0) unsafe { alloc.free(loc); }
    }

    if (std.mem.eql(u8, loc, "input")) {
        const hi_ctor = getGlobalProp(ctx, "HTMLInputElement");
        defer JS_FreeValue(ctx, hi_ctor);
        if (JS_IsFunction(ctx, hi_ctor)) {
            const proto = JS_GetPropertyStr(ctx, hi_ctor, "prototype");
            defer JS_FreeValue(ctx, proto);
            const obj_ctor = getGlobalProp(ctx, "Object");
            defer JS_FreeValue(ctx, obj_ctor);
            const k_type = jsNewString(ctx, "type");
            defer JS_FreeValue(ctx, k_type);
            const desc = callMethod2(ctx, obj_ctor, "getOwnPropertyDescriptor", proto, k_type);
            defer JS_FreeValue(ctx, desc);
            if (jsIsObject(desc)) {
                const g = JS_GetPropertyStr(ctx, desc, "get");
                defer JS_FreeValue(ctx, g);
                if (JS_IsFunction(ctx, g)) {
                    let dummy: [1]JSValue = [jsUndefined()];
                    return JS_Call(ctx, g, this_val, 0, unsafe { @ptrCast(&dummy[0]) });
                }
            }
        }
        const av = getElAttrOwned(ctx, alloc, this_val, "type");
        if (s := av) {
            defer unsafe { alloc.free(s); }
            const low = toLowerAlloc(alloc, s) catch return jsException();
            defer unsafe { alloc.free(low); }
            return jsNewString(ctx, low);
        }
        return jsNewString(ctx, "text");
    }
    if (std.mem.eql(u8, loc, "button")) {
        const av = getElAttrOwned(ctx, alloc, this_val, "type");
        if (s := av) {
            defer unsafe { alloc.free(s); }
            const low = toLowerAlloc(alloc, s) catch return jsException();
            defer unsafe { alloc.free(low); }
            return jsNewString(ctx, low);
        }
        return jsNewString(ctx, "submit");
    }
    if (std.mem.eql(u8, loc, "select")) {
        return jsNewString(ctx, if (hasElAttr(ctx, this_val, "multiple")) "select-multiple" else "select-one");
    }
    if (std.mem.eql(u8, loc, "textarea")) return jsNewString(ctx, "textarea");

    const k_type = jsNewString(ctx, "type");
    defer JS_FreeValue(ctx, k_type);
    return callMethod1(ctx, this_val, "getAttribute", k_type);
}

@c fn qjs_parsed_element_set_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const k_type = jsNewString(ctx, "type");
    defer JS_FreeValue(ctx, k_type);
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const r = callMethod2(ctx, this_val, "setAttribute", k_type, val);
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn qjs_parsed_element_get_str_attr(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    const name: []const u8 = if (magic == 0) "action" else if (magic == 1) "method" else "target";
    const k = jsNewString(ctx, name);
    defer JS_FreeValue(ctx, k);
    const v = callMethod1(ctx, this_val, "getAttribute", k);
    if (jsIsNull(v) || jsIsUndefined(v)) {
        JS_FreeValue(ctx, v);
        return jsNewString(ctx, "");
    }
    return v;
}

@c fn qjs_parsed_element_set_str_attr(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = func_data;
    const name: []const u8 = if (magic == 0) "action" else if (magic == 1) "method" else "target";
    const k = jsNewString(ctx, name);
    defer JS_FreeValue(ctx, k);
    const val = if (argc >= 1) unsafe { argv[0] } else jsNewString(ctx, "");
    const r = callMethod2(ctx, this_val, "setAttribute", k, val);
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn qjs_parsed_element_get_form(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let cur = JS_GetPropertyStr(ctx, this_val, "parentNode");
    let guard: usize = 0;
    while (cur.tag == JS_TAG_OBJECT && guard < 128) : (guard += 1) {
        const tag_v = JS_GetPropertyStr(ctx, cur, "tagName");
        if (tag_v.tag == JS_TAG_STRING) {
            const alloc = std.heap.c_allocator;
            if (ts := jsValToOwnedSlice(ctx, alloc, tag_v) catch null) {
                const is_form = eqlIgnoreCase(ts, "FORM");
                unsafe { alloc.free(ts); }
                if (is_form) {
                    JS_FreeValue(ctx, tag_v);
                    return cur;
                }
            }
        }
        JS_FreeValue(ctx, tag_v);
        const next = JS_GetPropertyStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}

@c fn qjs_parsed_element_submit(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const sf = JS_GetPropertyStr(ctx, g, "__capsurf_submitForm");
    defer JS_FreeValue(ctx, sf);
    if (JS_IsFunction(ctx, sf)) {
        const sub = if (argc >= 1) unsafe { argv[0] } else jsNull();
        let args: [2]JSValue = [this_val, sub];
        const r = JS_Call(ctx, sf, g, 2, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn qjs_parsed_element_get_bool_attr(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    const name: []const u8 = if (magic == 0) "disabled" else "multiple";
    return jsBool(hasElAttr(ctx, this_val, name));
}

@c fn qjs_parsed_element_set_bool_attr(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = func_data;
    const name: []const u8 = if (magic == 0) "disabled" else "multiple";
    const k = jsNewString(ctx, name);
    defer JS_FreeValue(ctx, k);
    const v = if (argc >= 1) jsToBool(ctx, unsafe { argv[0] }) else false;
    if (v) {
        const empty = jsNewString(ctx, "");
        defer JS_FreeValue(ctx, empty);
        const r = callMethod2(ctx, this_val, "setAttribute", k, empty);
        JS_FreeValue(ctx, r);
    } else {
        const r = callMethod1(ctx, this_val, "removeAttribute", k);
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn qjs_parsed_element_get_checked(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const c = JS_GetPropertyStr(ctx, this_val, "_checked");
    defer JS_FreeValue(ctx, c);
    if (!jsIsUndefined(c)) return jsBool(jsToBool(ctx, c));
    return jsBool(hasElAttr(ctx, this_val, "checked"));
}

@c fn qjs_parsed_element_set_checked(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const v = if (argc >= 1) jsToBool(ctx, unsafe { argv[0] }) else false;
    * = JS_SetPropertyStr(ctx, this_val, "_checked", jsBool(v));
    return jsUndefined();
}

@c fn qjs_parsed_element_get_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const v = JS_GetPropertyStr(ctx, this_val, "_value");
    if (!jsIsUndefined(v)) return v;
    JS_FreeValue(ctx, v);
    const k = jsNewString(ctx, "value");
    defer JS_FreeValue(ctx, k);
    const a = callMethod1(ctx, this_val, "getAttribute", k);
    if (jsToBool(ctx, a)) return a;
    JS_FreeValue(ctx, a);
    return jsNewString(ctx, "");
}

@c fn qjs_parsed_element_set_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    const raw = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = jsValToOwnedSlice(ctx, alloc, raw) catch return jsException();
    defer unsafe { alloc.free(s); }
    * = JS_SetPropertyStr(ctx, this_val, "_value", jsNewString(ctx, s));
    return jsUndefined();
}

@c fn qjs_parsed_element_get_files(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const loc = JS_GetPropertyStr(ctx, this_val, "localName");
    defer JS_FreeValue(ctx, loc);
    const alloc = std.heap.c_allocator;
    const ls = if (jsIsString(loc)) (jsValToOwnedSlice(ctx, alloc, loc) catch "") else "";
    defer {
        if (ls.len > 0) unsafe { alloc.free(ls); }
    }
    if (!std.mem.eql(u8, ls, "input")) return jsUndefined();
    const f = JS_GetPropertyStr(ctx, this_val, "_files");
    if (jsToBool(ctx, f)) return f;
    JS_FreeValue(ctx, f);
    return JS_NewArray(ctx);
}

@c fn qjs_parsed_element_set_files(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const val = if (argc >= 1) JS_DupValue(ctx, unsafe { argv[0] }) else jsUndefined();
    * = JS_SetPropertyStr(ctx, this_val, "_files", val);
    return jsUndefined();
}

@c fn qjs_delegate_html_element_method(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = func_data;
    if (magic == 0) {
        const tag_v = JS_GetPropertyStr(ctx, this_val, "tagName");
        if (jsIsException(tag_v)) return tag_v;
        let is_anchor = false;
        if (jsIsString(tag_v)) {
            let tlen: usize = 0;
            if (tptr := JS_ToCStringLen2(ctx, &tlen, tag_v, 0)) {
                defer JS_FreeCString(ctx, tptr);
                if (tlen == 1) {
                    const ch = unsafe { tptr[0] };
                    is_anchor = (ch == 'A' || ch == 'a');
                }
            }
        }
        JS_FreeValue(ctx, tag_v);
        if (is_anchor) {
            const g = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, g);
            if (jsIsObject(g)) {
                const a_ctor = JS_GetPropertyStr(ctx, g, "HTMLAnchorElement");
                defer JS_FreeValue(ctx, a_ctor);
                if (jsIsException(a_ctor)) return a_ctor;
                if (JS_IsFunction(ctx, a_ctor)) {
                    const a_proto = JS_GetPropertyStr(ctx, a_ctor, "prototype");
                    defer JS_FreeValue(ctx, a_proto);
                    if (jsIsException(a_proto)) return a_proto;
                    if (jsIsObject(a_proto)) {
                        const a_click = JS_GetPropertyStr(ctx, a_proto, "click");
                        defer JS_FreeValue(ctx, a_click);
                        if (jsIsException(a_click)) return a_click;
                        if (JS_IsFunction(ctx, a_click)) {
                            const self_click = JS_GetPropertyStr(ctx, this_val, "click");
                            defer JS_FreeValue(ctx, self_click);
                            if (jsIsException(self_click)) return self_click;
                            if (!jsSameValue(a_click, self_click)) {
                                return JS_Call(ctx, a_click, this_val, argc, argv);
                            }
                        }
                    }
                }
            }
        }
    }
    const html_ctor = getGlobalProp(ctx, "HTMLElement");
    defer JS_FreeValue(ctx, html_ctor);
    if (JS_IsFunction(ctx, html_ctor)) {
        const proto = JS_GetPropertyStr(ctx, html_ctor, "prototype");
        defer JS_FreeValue(ctx, proto);
        const mname: []const u8 = if (magic == 0) "click" else if (magic == 1) "focus" else "blur";
        const mfn = JS_GetPropertyStr(ctx, proto, unsafe { @ptrCast(mname.ptr) });
        defer JS_FreeValue(ctx, mfn);
        if (JS_IsFunction(ctx, mfn)) {
            return JS_Call(ctx, mfn, this_val, argc, argv);
        }
    }
    return jsUndefined();
}

@c fn qjs_parsed_element_get_root_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let cur = JS_DupValue(ctx, this_val);
    while (jsIsObject(cur)) {
        const p = JS_GetPropertyStr(ctx, cur, "parentNode");
        if (!jsToBool(ctx, p)) {
            JS_FreeValue(ctx, p);
            break;
        }
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    return cur;
}

@c fn qjs_parsed_element_contains(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsBool(false);
    let cur = JS_DupValue(ctx, unsafe { argv[0] });
    while (jsIsObject(cur)) {
        if (jsSameValue(cur, this_val)) {
            JS_FreeValue(ctx, cur);
            return jsBool(true);
        }
        const p = JS_GetPropertyStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return jsBool(false);
}

@c fn qjs_parsed_element_get_sheet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const alloc = std.heap.c_allocator;
    let tv = JS_GetPropertyStr(ctx, this_val, "localName");
    if (!jsToBool(ctx, tv)) {
        JS_FreeValue(ctx, tv);
        tv = JS_GetPropertyStr(ctx, this_val, "tagName");
    }
    defer JS_FreeValue(ctx, tv);
    const raw_t = if (jsIsString(tv)) (jsValToOwnedSlice(ctx, alloc, tv) catch "") else "";
    if (raw_t.len == 0) return jsUndefined();
    defer unsafe { alloc.free(raw_t); }
    const tag = toLowerAlloc(alloc, raw_t) catch return jsUndefined();
    defer unsafe { alloc.free(tag); }

    if (std.mem.eql(u8, tag, "style")) {
        const ic = JS_GetPropertyStr(ctx, this_val, "isConnected");
        const is_conn = jsToBool(ctx, ic);
        JS_FreeValue(ctx, ic);
        if (!is_conn) {
            * = JS_SetPropertyStr(ctx, this_val, "_sheet", jsNull());
            return jsNull();
        }
        if (rt_s := getElAttrOwned(ctx, alloc, this_val, "type")) {
            defer unsafe { alloc.free(rt_s); }
            const trimmed = std.mem.trim(u8, rt_s, " \t\n\r");
            if (trimmed.len > 0 && !eqlIgnoreCase(trimmed, "text/css")) {
                * = JS_SetPropertyStr(ctx, this_val, "_sheet", jsNull());
                return jsNull();
            }
        }
        let s = JS_GetPropertyStr(ctx, this_val, "_sheet");
        if (!jsToBool(ctx, s)) {
            JS_FreeValue(ctx, s);
            const g = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, g);
            const fn_v = JS_GetPropertyStr(ctx, g, "getOrCreateStyleSheet");
            defer JS_FreeValue(ctx, fn_v);
            if (JS_IsFunction(ctx, fn_v)) {
                let args: [1]JSValue = [this_val];
                s = JS_Call(ctx, fn_v, g, 1, unsafe { @ptrCast(&args[0]) });
                * = JS_SetPropertyStr(ctx, this_val, "_sheet", JS_DupValue(ctx, s));
            } else {
                s = jsNull();
            }
        }
        if (jsToBool(ctx, s)) return s;
        JS_FreeValue(ctx, s);
        return jsNull();
    }

    if (std.mem.eql(u8, tag, "link")) {
        const ic = JS_GetPropertyStr(ctx, this_val, "isConnected");
        const is_conn = jsToBool(ctx, ic);
        JS_FreeValue(ctx, ic);
        let has_stylesheet = false;
        if (rel_s := getElAttrOwned(ctx, alloc, this_val, "rel")) {
            defer unsafe { alloc.free(rel_s); }
            let it = std.mem.tokenizeAny(u8, rel_s, " \t\n\r");
            while (tok := it.next()) {
                if (eqlIgnoreCase(tok, "stylesheet")) {
                    has_stylesheet = true;
                    break;
                }
            }
        }
        if (!is_conn || !has_stylesheet) {
            * = JS_SetPropertyStr(ctx, this_val, "_sheet", jsNull());
            return jsNull();
        }
        let s = JS_GetPropertyStr(ctx, this_val, "_sheet");
        if (!jsToBool(ctx, s)) {
            JS_FreeValue(ctx, s);
            const g = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, g);
            const fn_v = JS_GetPropertyStr(ctx, g, "getOrCreateStyleSheet");
            defer JS_FreeValue(ctx, fn_v);
            if (JS_IsFunction(ctx, fn_v)) {
                let args: [1]JSValue = [this_val];
                s = JS_Call(ctx, fn_v, g, 1, unsafe { @ptrCast(&args[0]) });
                * = JS_SetPropertyStr(ctx, this_val, "_sheet", JS_DupValue(ctx, s));
            } else {
                s = jsNull();
            }
        }
        if (jsToBool(ctx, s)) return s;
        JS_FreeValue(ctx, s);
        return jsNull();
    }

    return jsUndefined();
}

@c fn qjs_parsed_node_normalize(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    normalizeParsedChildren(ctx, this_val);
    return jsUndefined();
}

// ============================================================================
// ParsedDocument
// ============================================================================

@c fn qjs_parsed_document_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const obj = newProtoInstance(ctx, new_target, "ParsedDocument");
    if (jsIsException(obj)) return obj;

    const ct = if (argc >= 1 && jsToBool(ctx, unsafe { argv[0] })) JS_DupValue(ctx, unsafe { argv[0] }) else jsNewString(ctx, "text/html");
    const cm = if (argc >= 2 && jsToBool(ctx, unsafe { argv[1] })) JS_DupValue(ctx, unsafe { argv[1] }) else jsNewString(ctx, "CSS1Compat");

    * = JS_DefinePropertyValueStr(ctx, obj, "nodeType", jsInt(NODE_DOCUMENT), JS_PROP_CONFIGURABLE);
    * = JS_DefinePropertyValueStr(ctx, obj, "nodeName", jsNewString(ctx, "#document"), JS_PROP_CONFIGURABLE);
    * = JS_SetPropertyStr(ctx, obj, "_isJsDocument", jsBool(true));
    * = JS_SetPropertyStr(ctx, obj, "_contentType", JS_DupValue(ctx, ct));
    * = JS_DefinePropertyValueStr(ctx, obj, "contentType", ct, JS_PROP_C_W_E);
    * = JS_SetPropertyStr(ctx, obj, "compatMode", cm);
    * = JS_SetPropertyStr(ctx, obj, "characterSet", jsNewString(ctx, "UTF-8"));
    * = JS_SetPropertyStr(ctx, obj, "charset", jsNewString(ctx, "UTF-8"));
    * = JS_SetPropertyStr(ctx, obj, "inputEncoding", jsNewString(ctx, "UTF-8"));
    * = JS_SetPropertyStr(ctx, obj, "referrer", jsNewString(ctx, ""));
    * = JS_SetPropertyStr(ctx, obj, "_url", jsNewString(ctx, ""));
    * = JS_SetPropertyStr(ctx, obj, "_documentURI", jsNewString(ctx, ""));
    * = JS_SetPropertyStr(ctx, obj, "baseURI", jsNewString(ctx, ""));
    * = JS_DefinePropertyValueStr(ctx, obj, "readyState", jsNewString(ctx, "complete"), JS_PROP_C_W_E);
    * = JS_SetPropertyStr(ctx, obj, "defaultView", jsNull());
    * = JS_SetPropertyStr(ctx, obj, "location", jsNull());
    * = JS_DefinePropertyValueStr(ctx, obj, "ownerDocument", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_DefinePropertyValueStr(ctx, obj, "_parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_SetPropertyStr(ctx, obj, "_children", JS_NewArray(ctx));
    * = JS_SetPropertyStr(ctx, obj, "documentElement", jsNull());
    * = JS_SetPropertyStr(ctx, obj, "head", jsNull());
    * = JS_SetPropertyStr(ctx, obj, "body", jsNull());
    * = JS_SetPropertyStr(ctx, obj, "_title", jsNewString(ctx, ""));
    * = JS_SetPropertyStr(ctx, obj, "_doctypeInfo", jsNull());
    * = JS_SetPropertyStr(ctx, obj, "_doctypeNode", jsNull());
    registerParsedNodeHelper(ctx, obj);
    return obj;
}

@c fn qjs_parsed_document_get_to_string_tag(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return jsNewString(ctx, if (getDocContentTypeIsHtml(ctx, this_val)) "HTMLDocument" else "XMLDocument");
}

@c fn qjs_parsed_document_get_is_connected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsBool(true);
}

@c fn qjs_parsed_document_get_title(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const qs_fn = JS_GetPropertyStr(ctx, this_val, "querySelector");
    defer JS_FreeValue(ctx, qs_fn);
    if (JS_IsFunction(ctx, qs_fn)) {
        const t_js = jsNewString(ctx, "title");
        defer JS_FreeValue(ctx, t_js);
        const title_el = callMethod1(ctx, this_val, "querySelector", t_js);
        defer JS_FreeValue(ctx, title_el);
        if (jsIsObject(title_el)) {
            const tc = JS_GetPropertyStr(ctx, title_el, "textContent");
            if (jsToBool(ctx, tc)) return tc;
            JS_FreeValue(ctx, tc);
            return jsNewString(ctx, "");
        }
    }
    return JS_GetPropertyStr(ctx, this_val, "_title");
}

@c fn qjs_parsed_document_set_title(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    const raw = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = jsValToOwnedSlice(ctx, alloc, raw) catch return jsException();
    defer unsafe { alloc.free(s); }
    const s_js = jsNewString(ctx, s);
    * = JS_SetPropertyStr(ctx, this_val, "_title", JS_DupValue(ctx, s_js));
    defer JS_FreeValue(ctx, s_js);

    const qs_fn = JS_GetPropertyStr(ctx, this_val, "querySelector");
    defer JS_FreeValue(ctx, qs_fn);
    if (JS_IsFunction(ctx, qs_fn)) {
        const t_js = jsNewString(ctx, "title");
        defer JS_FreeValue(ctx, t_js);
        const title_el = callMethod1(ctx, this_val, "querySelector", t_js);
        defer JS_FreeValue(ctx, title_el);
        if (jsIsObject(title_el)) {
            * = JS_SetPropertyStr(ctx, title_el, "textContent", JS_DupValue(ctx, s_js));
        }
    }
    return jsUndefined();
}

@c fn qjs_parsed_document_get_stylesheets(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_v = JS_GetPropertyStr(ctx, g, "getOrCreateStyleSheetList");
    defer JS_FreeValue(ctx, fn_v);
    if (JS_IsFunction(ctx, fn_v)) {
        let args: [1]JSValue = [this_val];
        return JS_Call(ctx, fn_v, g, 1, unsafe { @ptrCast(&args[0]) });
    }
    return JS_NewArray(ctx);
}

@c fn qjs_parsed_document_get_doctype(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const info = JS_GetPropertyStr(ctx, this_val, "_doctypeInfo");
    defer JS_FreeValue(ctx, info);
    if (!jsIsObject(info)) return jsNull();
    let dnode = JS_GetPropertyStr(ctx, this_val, "_doctypeNode");
    if (!jsToBool(ctx, dnode)) {
        JS_FreeValue(ctx, dnode);
        const dt_ctor = getGlobalProp(ctx, "ParsedDocumentType");
        defer JS_FreeValue(ctx, dt_ctor);
        const n = JS_GetPropertyStr(ctx, info, "name");
        const p = JS_GetPropertyStr(ctx, info, "publicId");
        const s = JS_GetPropertyStr(ctx, info, "systemId");
        let args: [4]JSValue = [n, p, s, this_val];
        dnode = JS_CallConstructor(ctx, dt_ctor, 4, unsafe { @ptrCast(&args[0]) });
        * = JS_DefinePropertyValueStr(ctx, dnode, "_parentNode", JS_DupValue(ctx, this_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        JS_FreeValue(ctx, n);
        JS_FreeValue(ctx, p);
        JS_FreeValue(ctx, s);
        * = JS_SetPropertyStr(ctx, this_val, "_doctypeNode", JS_DupValue(ctx, dnode));
    }
    return dnode;
}

@c fn qjs_parsed_document_element_from_point(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const sr_ctor = getGlobalProp(ctx, "ShadowRoot");
    defer JS_FreeValue(ctx, sr_ctor);
    if (JS_IsFunction(ctx, sr_ctor)) {
        const proto = JS_GetPropertyStr(ctx, sr_ctor, "prototype");
        defer JS_FreeValue(ctx, proto);
        const fn_v = JS_GetPropertyStr(ctx, proto, "elementFromPoint");
        defer JS_FreeValue(ctx, fn_v);
        if (JS_IsFunction(ctx, fn_v)) {
            return JS_Call(ctx, fn_v, this_val, argc, argv);
        }
    }
    const b = JS_GetPropertyStr(ctx, this_val, "body");
    if (jsToBool(ctx, b)) return b;
    JS_FreeValue(ctx, b);
    const de = JS_GetPropertyStr(ctx, this_val, "documentElement");
    if (jsToBool(ctx, de)) return de;
    JS_FreeValue(ctx, de);
    return jsNull();
}

@c fn qjs_parsed_document_elements_from_point(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const out = JS_NewArray(ctx);
    const x = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const y = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    let cur = callMethod2(ctx, this_val, "elementFromPoint", x, y);
    while (getNodeTypeInt(ctx, cur) == NODE_ELEMENT) {
        jsArrayPush(ctx, out, cur);
        let next_c = JS_GetPropertyStr(ctx, cur, "parentElement");
        if (!jsToBool(ctx, next_c)) {
            JS_FreeValue(ctx, next_c);
            next_c = JS_GetPropertyStr(ctx, cur, "parentNode");
        }
        JS_FreeValue(ctx, cur);
        cur = next_c;
    }
    JS_FreeValue(ctx, cur);
    return out;
}

@c fn qjs_iframe_get_content_window(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ic = JS_GetPropertyStr(ctx, this_val, "isConnected");
    const is_conn = jsToBool(ctx, ic);
    JS_FreeValue(ctx, ic);
    if (!is_conn) return jsNull();
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_v = JS_GetPropertyStr(ctx, g, "__capsurf_getOrCreateIframeWindow");
    defer JS_FreeValue(ctx, fn_v);
    if (JS_IsFunction(ctx, fn_v)) {
        let args: [1]JSValue = [this_val];
        return JS_Call(ctx, fn_v, g, 1, unsafe { @ptrCast(&args[0]) });
    }
    return jsNull();
}

@c fn qjs_iframe_get_content_document(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const win = JS_GetPropertyStr(ctx, this_val, "contentWindow");
    defer JS_FreeValue(ctx, win);
    if (jsIsObject(win)) {
        const doc = JS_GetPropertyStr(ctx, win, "document");
        if (jsToBool(ctx, doc)) return doc;
        JS_FreeValue(ctx, doc);
    }
    const cd = JS_GetPropertyStr(ctx, this_val, "_contentDocument");
    if (jsToBool(ctx, cd)) return cd;
    JS_FreeValue(ctx, cd);
    return jsNull();
}

@c fn qjs_parsed_document_create_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const pe_ctor = getGlobalProp(ctx, "ParsedElement");
    defer JS_FreeValue(ctx, pe_ctor);
    const tag_v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let args: [2]JSValue = [tag_v, this_val];
    const el = JS_CallConstructor(ctx, pe_ctor, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(el)) return el;

    const alloc = std.heap.c_allocator;
    const raw_t = jsValToOwnedSlice(ctx, alloc, tag_v) catch "";
    if (raw_t.len > 0) {
        defer unsafe { alloc.free(raw_t); }
        if (eqlIgnoreCase(raw_t, "iframe") || eqlIgnoreCase(raw_t, "frame")) {
            webidlDefineGetterSetter(ctx, el, "contentWindow", qjs_iframe_get_content_window, null);
            webidlDefineGetterSetter(ctx, el, "contentDocument", qjs_iframe_get_content_document, null);
        }
    }
    return el;
}

@c fn qjs_parsed_document_create_element_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ns_v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const qname_v = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const pe_ctor = getGlobalProp(ctx, "ParsedElement");
    defer JS_FreeValue(ctx, pe_ctor);
    let ns_arg = jsNull();
    if (jsToBool(ctx, ns_v)) {
        const alloc = std.heap.c_allocator;
        const s = jsValToOwnedSlice(ctx, alloc, ns_v) catch return jsException();
        ns_arg = jsNewString(ctx, s);
        unsafe { alloc.free(s); }
    }
    defer JS_FreeValue(ctx, ns_arg);
    let args: [3]JSValue = [qname_v, this_val, ns_arg];
    return JS_CallConstructor(ctx, pe_ctor, 3, unsafe { @ptrCast(&args[0]) });
}

@c fn qjs_parsed_document_create_text_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const pt_ctor = getGlobalProp(ctx, "ParsedText");
    defer JS_FreeValue(ctx, pt_ctor);
    const alloc = std.heap.c_allocator;
    const raw = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = jsValToOwnedSlice(ctx, alloc, raw) catch return jsException();
    defer unsafe { alloc.free(s); }
    const s_js = jsNewString(ctx, s);
    defer JS_FreeValue(ctx, s_js);
    let args: [2]JSValue = [s_js, this_val];
    return JS_CallConstructor(ctx, pt_ctor, 2, unsafe { @ptrCast(&args[0]) });
}

@c fn qjs_parsed_document_create_comment(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const pc_ctor = getGlobalProp(ctx, "ParsedComment");
    defer JS_FreeValue(ctx, pc_ctor);
    const alloc = std.heap.c_allocator;
    const raw = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = jsValToOwnedSlice(ctx, alloc, raw) catch return jsException();
    defer unsafe { alloc.free(s); }
    const s_js = jsNewString(ctx, s);
    defer JS_FreeValue(ctx, s_js);
    let args: [2]JSValue = [s_js, this_val];
    return JS_CallConstructor(ctx, pc_ctor, 2, unsafe { @ptrCast(&args[0]) });
}

@c fn qjs_parsed_document_create_cdata_section(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc == 0) return webidlThrowTypeError(ctx, "Failed to execute 'createCDATASection': 1 argument required.");
    const alloc = std.heap.c_allocator;
    const s = jsValToOwnedSlice(ctx, alloc, unsafe { argv[0] }) catch return jsException();
    defer unsafe { alloc.free(s); }
    if (std.mem.indexOf(u8, s, "]]>") != null) {
        return webidlThrowDOMException(ctx, "String contains ']]>'", "InvalidCharacterError");
    }
    if (getDocContentTypeIsHtml(ctx, this_val)) {
        return webidlThrowDOMException(ctx, "Operation is not supported for HTML documents.", "NotSupportedError");
    }
    const s_js = jsNewString(ctx, s);
    defer JS_FreeValue(ctx, s_js);
    const cd_factory = getGlobalProp(ctx, "__capsurf_createCDATASection");
    defer JS_FreeValue(ctx, cd_factory);
    if (JS_IsFunction(ctx, cd_factory)) {
        let args: [1]JSValue = [s_js];
        const node = JS_Call(ctx, cd_factory, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(node)) return node;
        * = JS_DefinePropertyValueStr(ctx, node, "ownerDocument", JS_DupValue(ctx, this_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, node, "_parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        registerParsedNodeHelper(ctx, node);
        return node;
    }
    const pt_ctor = getGlobalProp(ctx, "ParsedText");
    defer JS_FreeValue(ctx, pt_ctor);
    let args: [2]JSValue = [s_js, this_val];
    const node = JS_CallConstructor(ctx, pt_ctor, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(node)) return node;
    * = JS_DefinePropertyValueStr(ctx, node, "nodeType", jsInt(NODE_CDATA_SECTION), JS_PROP_CONFIGURABLE);
    * = JS_DefinePropertyValueStr(ctx, node, "nodeName", jsNewString(ctx, "#cdata-section"), JS_PROP_CONFIGURABLE);
    return node;
}

fn isValidXmlName(s: []const u8): bool {
    if (s.len == 0) return false;
    const c0 = s[0];
    if (!((c0 >= 'A' && c0 <= 'Z') || (c0 >= 'a' && c0 <= 'z') || c0 == '_' || c0 == ':' || c0 >= 0xC0)) return false;
    let i: usize = 1;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == ':' || c == '-' || c >= 0xC0)) return false;
    }
    return true;
}

@c fn qjs_parsed_document_create_pi(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 2) return webidlThrowTypeError(ctx, "Failed to execute 'createProcessingInstruction': 2 arguments required.");
    const alloc = std.heap.c_allocator;
    const t = jsValToOwnedSlice(ctx, alloc, unsafe { argv[0] }) catch return jsException();
    defer unsafe { alloc.free(t); }
    const d = jsValToOwnedSlice(ctx, alloc, unsafe { argv[1] }) catch return jsException();
    defer unsafe { alloc.free(d); }
    if (!isValidXmlName(t)) {
        return webidlThrowDOMException(ctx, "The string contains invalid characters.", "InvalidCharacterError");
    }
    if (std.mem.indexOf(u8, d, "?>") != null) {
        return webidlThrowDOMException(ctx, "String contains '?>'", "InvalidCharacterError");
    }
    const t_js = jsNewString(ctx, t);
    defer JS_FreeValue(ctx, t_js);
    const d_js = jsNewString(ctx, d);
    defer JS_FreeValue(ctx, d_js);

    const pi_factory = getGlobalProp(ctx, "__capsurf_createProcessingInstruction");
    defer JS_FreeValue(ctx, pi_factory);
    if (JS_IsFunction(ctx, pi_factory)) {
        let args: [2]JSValue = [t_js, d_js];
        const node = JS_Call(ctx, pi_factory, jsUndefined(), 2, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(node)) return node;
        * = JS_DefinePropertyValueStr(ctx, node, "ownerDocument", JS_DupValue(ctx, this_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, node, "_parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        registerParsedNodeHelper(ctx, node);
        return node;
    }
    const pt_ctor = getGlobalProp(ctx, "ParsedText");
    defer JS_FreeValue(ctx, pt_ctor);
    let args: [2]JSValue = [d_js, this_val];
    const node = JS_CallConstructor(ctx, pt_ctor, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(node)) return node;
    * = JS_DefinePropertyValueStr(ctx, node, "nodeType", jsInt(NODE_PROCESSING_INSTRUCTION), JS_PROP_CONFIGURABLE);
    * = JS_DefinePropertyValueStr(ctx, node, "nodeName", JS_DupValue(ctx, t_js), JS_PROP_CONFIGURABLE);
    * = JS_SetPropertyStr(ctx, node, "target", JS_DupValue(ctx, t_js));
    return node;
}

@c fn qjs_parsed_document_create_fragment(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const pf_ctor = getGlobalProp(ctx, "ParsedFragment");
    defer JS_FreeValue(ctx, pf_ctor);
    let args: [1]JSValue = [this_val];
    return JS_CallConstructor(ctx, pf_ctor, 1, unsafe { @ptrCast(&args[0]) });
}

@c fn qjs_parsed_document_query_selector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc == 0) return webidlThrowTypeError(ctx, "querySelector: 1 argument required");
    const eff = validateAndStripSelector(ctx, unsafe { argv[0] }, false);
    if (jsIsException(eff)) return eff;
    defer JS_FreeValue(ctx, eff);
    if (!jsToBool(ctx, eff)) return jsNull();
    const alloc = std.heap.c_allocator;
    const eff_s = jsValToOwnedSlice(ctx, alloc, eff) catch return jsException();
    defer unsafe { alloc.free(eff_s); }

    const kids = JS_GetPropertyStr(ctx, this_val, "_children");
    defer JS_FreeValue(ctx, kids);
    const len = jsArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const root = JS_GetPropertyUint32(ctx, kids, i);
        if (getNodeTypeInt(ctx, root) == NODE_ELEMENT) {
            if (matchesSelectorStr(ctx, root, eff_s)) return root;
            const found = callMethod1(ctx, root, "querySelector", eff);
            if (!jsIsNull(found) && !jsIsUndefined(found)) {
                JS_FreeValue(ctx, root);
                return found;
            }
            JS_FreeValue(ctx, found);
        }
        JS_FreeValue(ctx, root);
    }
    return jsNull();
}

@c fn qjs_parsed_document_query_selector_all(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc == 0) return webidlThrowTypeError(ctx, "querySelectorAll: 1 argument required");
    const eff = validateAndStripSelector(ctx, unsafe { argv[0] }, false);
    if (jsIsException(eff)) return eff;
    defer JS_FreeValue(ctx, eff);
    if (!jsToBool(ctx, eff)) return newEmptyNodeList(ctx);
    const alloc = std.heap.c_allocator;
    const eff_s = jsValToOwnedSlice(ctx, alloc, eff) catch return jsException();
    defer unsafe { alloc.free(eff_s); }

    const list = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, list);
    const kids = JS_GetPropertyStr(ctx, this_val, "_children");
    defer JS_FreeValue(ctx, kids);
    const len = jsArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const root = JS_GetPropertyUint32(ctx, kids, i);
        if (getNodeTypeInt(ctx, root) == NODE_ELEMENT) {
            if (matchesSelectorStr(ctx, root, eff_s)) {
                jsArrayPush(ctx, list, root);
            }
            const sub = callMethod1(ctx, root, "querySelectorAll", eff);
            const slen = jsArrayLen(ctx, sub);
            let j: u32 = 0;
            while (j < slen) : (j += 1) {
                const item = JS_GetPropertyUint32(ctx, sub, j);
                jsArrayPush(ctx, list, item);
                JS_FreeValue(ctx, item);
            }
            JS_FreeValue(ctx, sub);
        }
        JS_FreeValue(ctx, root);
    }
    return newJsNodeList(ctx, list);
}

@c fn qjs_parsed_document_get_elements_by_tag_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const tag_v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (getDocContentTypeIsHtml(ctx, this_val)) {
        return callMethod1(ctx, this_val, "querySelectorAll", tag_v);
    }
    const alloc = std.heap.c_allocator;
    const q = jsValToOwnedSlice(ctx, alloc, tag_v) catch return jsException();
    defer unsafe { alloc.free(q); }
    const results = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, results);
    walkXmlTagName(ctx, this_val, q, std.mem.eql(u8, q, "*"), results);
    return newJsNodeList(ctx, results);
}

@c fn qjs_parsed_document_create_ns_resolver(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'createNSResolver' on 'Document': 1 argument required, but only 0 present.");
    return JS_DupValue(ctx, unsafe { argv[0] });
}

@c fn qjs_parsed_document_evaluate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 2) return webidlThrowTypeError(ctx, "Failed to execute 'evaluate' on 'Document': 2 arguments required.");
    const eval_fn = getGlobalProp(ctx, "evaluateXPath");
    defer JS_FreeValue(ctx, eval_fn);
    if (JS_IsFunction(ctx, eval_fn)) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const a0 = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
        const a1 = if (argc >= 2 && jsToBool(ctx, unsafe { argv[1] })) unsafe { argv[1] } else this_val;
        const a2 = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
        const a3 = if (argc >= 4) unsafe { argv[3] } else jsUndefined();
        const a4 = if (argc >= 5) unsafe { argv[4] } else jsUndefined();
        let args: [5]JSValue = [a0, a1, a2, a3, a4];
        return JS_Call(ctx, eval_fn, g, 5, unsafe { @ptrCast(&args[0]) });
    }
    return webidlThrowTypeError(ctx, "evaluateXPath is not available");
}

@c fn qjs_parsed_document_create_expression(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'createExpression' on 'Document': 1 argument required, but only 0 present.");
    const ce_fn = getGlobalProp(ctx, "createExpression");
    defer JS_FreeValue(ctx, ce_fn);
    if (JS_IsFunction(ctx, ce_fn)) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const a0 = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
        const a1 = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
        let args: [2]JSValue = [a0, a1];
        return JS_Call(ctx, ce_fn, g, 2, unsafe { @ptrCast(&args[0]) });
    }
    return webidlThrowTypeError(ctx, "createExpression is not available");
}

@c fn qjs_parsed_document_lookup_namespace_uri(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const de = JS_GetPropertyStr(ctx, this_val, "documentElement");
    defer JS_FreeValue(ctx, de);
    if (jsIsObject(de)) {
        const pfx = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
        return callMethod1(ctx, de, "lookupNamespaceURI", pfx);
    }
    return jsNull();
}

@c fn qjs_parsed_document_get_implementation(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let impl_v = JS_GetPropertyStr(ctx, this_val, "_implementation");
    if (!jsToBool(ctx, impl_v)) {
        JS_FreeValue(ctx, impl_v);
        impl_v = jsNull();
        const doc_ctor = getGlobalProp(ctx, "Document");
        defer JS_FreeValue(ctx, doc_ctor);
        let used_desc = false;
        if (JS_IsFunction(ctx, doc_ctor)) {
            const dp = JS_GetPropertyStr(ctx, doc_ctor, "prototype");
            defer JS_FreeValue(ctx, dp);
            const obj_ctor = getGlobalProp(ctx, "Object");
            defer JS_FreeValue(ctx, obj_ctor);
            const k = jsNewString(ctx, "implementation");
            defer JS_FreeValue(ctx, k);
            const desc = callMethod2(ctx, obj_ctor, "getOwnPropertyDescriptor", dp, k);
            defer JS_FreeValue(ctx, desc);
            if (jsIsObject(desc)) {
                const g = JS_GetPropertyStr(ctx, desc, "get");
                defer JS_FreeValue(ctx, g);
                if (JS_IsFunction(ctx, g)) {
                    let dummy: [1]JSValue = [jsUndefined()];
                    impl_v = JS_Call(ctx, g, this_val, 0, unsafe { @ptrCast(&dummy[0]) });
                    * = JS_SetPropertyStr(ctx, this_val, "_implementation", JS_DupValue(ctx, impl_v));
                    used_desc = true;
                }
            }
        }
        if (!used_desc) {
            const ref_doc = getGlobalProp(ctx, "document");
            defer JS_FreeValue(ctx, ref_doc);
            if (jsIsObject(ref_doc) && !jsSameValue(ref_doc, this_val)) {
                const ri = JS_GetPropertyStr(ctx, ref_doc, "implementation");
                if (jsToBool(ctx, ri)) {
                    impl_v = ri;
                    * = JS_SetPropertyStr(ctx, this_val, "_implementation", JS_DupValue(ctx, impl_v));
                } else {
                    JS_FreeValue(ctx, ri);
                }
            }
        }
    }
    if (jsToBool(ctx, impl_v)) return impl_v;
    JS_FreeValue(ctx, impl_v);
    return jsNull();
}

@c fn qjs_parsed_document_has_child_nodes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const kids = JS_GetPropertyStr(ctx, this_val, "_children");
    defer JS_FreeValue(ctx, kids);
    return jsBool(jsArrayLen(ctx, kids) > 0);
}

@c fn qjs_parsed_document_contains(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1 || !jsIsObject(unsafe { argv[0] })) return jsBool(false);
    let cur = JS_DupValue(ctx, unsafe { argv[0] });
    while (jsIsObject(cur)) {
        if (jsSameValue(cur, this_val)) {
            JS_FreeValue(ctx, cur);
            return jsBool(true);
        }
        const p = JS_GetPropertyStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return jsBool(false);
}

@c fn qjs_parsed_document_append_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'appendChild' on 'Node': 1 argument required, but only 0 present.");
    }
    const child = unsafe { argv[0] };
    return callMethod2(ctx, this_val, "insertBefore", child, jsNull());
}

@c fn qjs_parsed_document_insert_before(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 2) {
        if (argc <= 0) {
            return webidlThrowTypeError(ctx, "Failed to execute 'insertBefore' on 'Node': 2 arguments required, but only 0 present.");
        }
        return webidlThrowTypeError(ctx, "Failed to execute 'insertBefore' on 'Node': 2 arguments required, but only 1 present.");
    }
    if (!jsIsObject(unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Failed to execute 'insertBefore' on 'Node': parameter 1 is not of type 'Node'.");
    }
    const new_child = unsafe { argv[0] };
    const nt_v = JS_GetPropertyStr(ctx, new_child, "nodeType");
    const is_num = jsIsNumber(nt_v);
    JS_FreeValue(ctx, nt_v);
    if (!is_num) {
        return webidlThrowTypeError(ctx, "Failed to execute 'insertBefore' on 'Node': parameter 1 is not of type 'Node'.");
    }

    const ref_child = if (argc >= 2) unsafe { argv[1] } else jsNull();
    if (!jsIsNull(ref_child) && !jsIsUndefined(ref_child)) {
        const rp = JS_GetPropertyStr(ctx, ref_child, "parentNode");
        const same = jsSameValue(rp, this_val);
        JS_FreeValue(ctx, rp);
        if (!same) {
            return webidlThrowDOMException(ctx, "The node before which the new node is to be inserted is not a child of this node.", "NotFoundError");
        }
    }

    if (getNodeTypeInt(ctx, new_child) == NODE_DOCUMENT_FRAGMENT) {
        const fkids = JS_GetPropertyStr(ctx, new_child, "_children");
        const len = jsArrayLen(ctx, fkids);
        const alloc = std.heap.c_allocator;
        let items = unsafe { alloc.alloc(JSValue, len) } catch {
            JS_FreeValue(ctx, fkids);
            return jsException();
        };
        defer unsafe { alloc.free(items); }
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            items[i] = JS_GetPropertyUint32(ctx, fkids, i);
        }
        JS_FreeValue(ctx, fkids);
        i = 0;
        while (i < len) : (i += 1) {
            const r = callMethod2(ctx, this_val, "insertBefore", items[i], ref_child);
            JS_FreeValue(ctx, items[i]);
            if (jsIsException(r)) return r;
            JS_FreeValue(ctx, r);
        }
        return JS_DupValue(ctx, new_child);
    }

    const old_parent = JS_GetPropertyStr(ctx, new_child, "parentNode");
    if (jsIsObject(old_parent)) {
        const rm_fn = JS_GetPropertyStr(ctx, old_parent, "removeChild");
        if (JS_IsFunction(ctx, rm_fn)) {
            let args: [1]JSValue = [new_child];
            const res = JS_Call(ctx, rm_fn, old_parent, 1, unsafe { @ptrCast(&args[0]) });
            JS_FreeValue(ctx, res);
        }
        JS_FreeValue(ctx, rm_fn);
    }
    JS_FreeValue(ctx, old_parent);

    setSubtreeOwnerDocument(ctx, new_child, this_val);
    * = JS_DefinePropertyValueStr(ctx, new_child, "_parentNode", JS_DupValue(ctx, this_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);

    const kids = JS_GetPropertyStr(ctx, this_val, "_children");
    defer JS_FreeValue(ctx, kids);
    if (jsIsNull(ref_child) || jsIsUndefined(ref_child)) {
        jsArrayPush(ctx, kids, new_child);
    } else {
        const idx = jsArrayIndexOf(ctx, kids, ref_child);
        if (idx == -1) {
            jsArrayPush(ctx, kids, new_child);
        } else {
            jsArraySpliceInsert(ctx, kids, @intCast(idx), new_child);
        }
    }
    syncParsedDocSpecialRefs(ctx, this_val);
    return JS_DupValue(ctx, new_child);
}

@c fn qjs_parsed_document_remove_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'removeChild' on 'Node': 1 argument required, but only 0 present.");
    }
    if (!jsIsObject(unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Failed to execute 'removeChild' on 'Node': parameter 1 is not of type 'Node'.");
    }
    const child = unsafe { argv[0] };
    const nt_v = JS_GetPropertyStr(ctx, child, "nodeType");
    const is_num = jsIsNumber(nt_v);
    JS_FreeValue(ctx, nt_v);
    if (!is_num) {
        return webidlThrowTypeError(ctx, "Failed to execute 'removeChild' on 'Node': parameter 1 is not of type 'Node'.");
    }

    const kids = JS_GetPropertyStr(ctx, this_val, "_children");
    defer JS_FreeValue(ctx, kids);
    const idx = jsArrayIndexOf(ctx, kids, child);
    if (idx == -1) {
        return webidlThrowDOMException(ctx, "The node to be removed is not a child of this node.", "NotFoundError");
    }
    jsArraySpliceRemove(ctx, kids, @intCast(idx));
    * = JS_DefinePropertyValueStr(ctx, child, "_parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    syncParsedDocSpecialRefs(ctx, this_val);
    return JS_DupValue(ctx, child);
}

fn psIsNamedWinTag(tag: []const u8): bool {
    return eqlIgnoreCase(tag, "embed") ||
        eqlIgnoreCase(tag, "form") ||
        eqlIgnoreCase(tag, "iframe") ||
        eqlIgnoreCase(tag, "img") ||
        eqlIgnoreCase(tag, "object");
}

fn psGetElAttrStrVal(ctx: *JSContext, el: JSValue, attr_name: []const u8): JSValue {
    const ga = JS_GetPropertyStr(ctx, el, "getAttribute");
    defer JS_FreeValue(ctx, ga);
    if (JS_IsFunction(ctx, ga)) {
        const key = jsNewString(ctx, attr_name);
        let args: [1]JSValue = [key];
        const res = JS_Call(ctx, ga, el, 1, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, key);
        if (jsIsException(res)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
            return jsUndefined();
        }
        if (res.tag == JS_TAG_STRING) return res;
        JS_FreeValue(ctx, res);
    }
    return jsUndefined();
}

fn psApplyWinNamedProp(ctx: *JSContext, win: JSValue, el: JSValue, key_val: JSValue, is_remove: bool) {
    if (key_val.tag != JS_TAG_STRING) return;
    let klen: usize = 0;
    const kptr = JS_ToCStringLen2(ctx, &klen, key_val, 0);
    if (kptr == null) return;
    JS_FreeCString(ctx, kptr);
    if (klen == 0) return;
    const atom = JS_ValueToAtom(ctx, key_val);
    defer JS_FreeAtom(ctx, atom);
    if (is_remove) {
        let desc: JSPropertyDescriptor = undefined;
        if (JS_GetOwnProperty(ctx, &desc, win, atom) > 0) {
            const is_getter = (desc.flags & @as(i32, 1 << 4)) != 0;
            const is_cfg = (desc.flags & JS_PROP_CONFIGURABLE) != 0;
            if (!is_getter && is_cfg && desc.value.tag == el.tag && desc.value.u.uint64 == el.u.uint64) {
                * = JS_DeleteProperty(ctx, win, atom, 0);
            }
            JS_FreeValue(ctx, desc.value);
            JS_FreeValue(ctx, desc.getter);
            JS_FreeValue(ctx, desc.setter);
        }
    } else {
        if (JS_HasProperty(ctx, win, atom) == 0) {
            * = JS_DefinePropertyValue(ctx, win, atom, JS_DupValue(ctx, el), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE | JS_PROP_WRITABLE);
        }
    }
}

fn psSyncWinNamedPropsSubtree(ctx: *JSContext, win: JSValue, node: JSValue, is_remove: bool, depth: i32) {
    if (depth > 64 || !jsIsObject(node)) return;
    if (getNodeTypeInt(ctx, node) == NODE_ELEMENT) {
        const id_val = psGetElAttrStrVal(ctx, node, "id");
        psApplyWinNamedProp(ctx, win, node, id_val, is_remove);
        JS_FreeValue(ctx, id_val);

        let tv = JS_GetPropertyStr(ctx, node, "localName");
        if (tv.tag != JS_TAG_STRING) {
            JS_FreeValue(ctx, tv);
            tv = JS_GetPropertyStr(ctx, node, "tagName");
        }
        if (tv.tag == JS_TAG_STRING) {
            let tlen: usize = 0;
            const tptr = JS_ToCStringLen2(ctx, &tlen, tv, 0);
            if (tptr != null) {
                const tslice = unsafe { tptr.?[0..tlen] };
                if (psIsNamedWinTag(tslice)) {
                    const name_val = psGetElAttrStrVal(ctx, node, "name");
                    psApplyWinNamedProp(ctx, win, node, name_val, is_remove);
                    JS_FreeValue(ctx, name_val);
                }
                JS_FreeCString(ctx, tptr);
            }
        }
        JS_FreeValue(ctx, tv);
    }
    let kids = JS_GetPropertyStr(ctx, node, "childNodes");
    if (!jsIsObject(kids)) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, node, "_children");
    }
    if (jsIsObject(kids)) {
        const klen = jsArrayLen(ctx, kids);
        let i: u32 = 0;
        while (i < klen) : (i += 1) {
            const ch = JS_GetPropertyUint32(ctx, kids, i);
            psSyncWinNamedPropsSubtree(ctx, win, ch, is_remove, depth + 1);
            JS_FreeValue(ctx, ch);
        }
    }
    JS_FreeValue(ctx, kids);
}

fn psSyncWinNamedPropsForReplace(ctx: *JSContext, doc: JSValue, old_child: JSValue, new_child: JSValue) {
    const win = JS_GetPropertyStr(ctx, doc, "defaultView");
    defer JS_FreeValue(ctx, win);
    if (!jsIsObject(win)) return;
    psSyncWinNamedPropsSubtree(ctx, win, old_child, true, 0);
    psSyncWinNamedPropsSubtree(ctx, win, new_child, false, 0);
}

@c fn qjs_parsed_document_replace_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 2) {
        if (argc <= 0) {
            return webidlThrowTypeError(ctx, "Failed to execute 'replaceChild' on 'Node': 2 arguments required, but only 0 present.");
        }
        return webidlThrowTypeError(ctx, "Failed to execute 'replaceChild' on 'Node': 2 arguments required, but only 1 present.");
    }
    const new_child = unsafe { argv[0] };
    const old_child = unsafe { argv[1] };
    const kids = JS_GetPropertyStr(ctx, this_val, "_children");
    defer JS_FreeValue(ctx, kids);
    if (!jsIsObject(old_child) || jsArrayIndexOf(ctx, kids, old_child) == -1) {
        return webidlThrowDOMException(ctx, "The node to be replaced is not a child of this node.", "NotFoundError");
    }
    const ins = callMethod2(ctx, this_val, "insertBefore", new_child, old_child);
    if (jsIsException(ins)) return ins;
    JS_FreeValue(ctx, ins);
    const rm = callMethod1(ctx, this_val, "removeChild", old_child);
    if (!jsIsException(rm)) {
        psSyncWinNamedPropsForReplace(ctx, this_val, old_child, new_child);
    }
    return rm;
}

@c fn qjs_parsed_document_create_range(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const doc_ctor = getGlobalProp(ctx, "Document");
    defer JS_FreeValue(ctx, doc_ctor);
    if (JS_IsFunction(ctx, doc_ctor)) {
        const dp = JS_GetPropertyStr(ctx, doc_ctor, "prototype");
        defer JS_FreeValue(ctx, dp);
        const fn_v = JS_GetPropertyStr(ctx, dp, "createRange");
        defer JS_FreeValue(ctx, fn_v);
        if (JS_IsFunction(ctx, fn_v)) {
            let dummy: [1]JSValue = [jsUndefined()];
            return JS_Call(ctx, fn_v, this_val, 0, unsafe { @ptrCast(&dummy[0]) });
        }
    }
    const range_ctor = getGlobalProp(ctx, "Range");
    defer JS_FreeValue(ctx, range_ctor);
    if (JS_IsFunction(ctx, range_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        return JS_CallConstructor(ctx, range_ctor, 0, unsafe { @ptrCast(&dummy[0]) });
    }
    return jsNull();
}

@c fn qjs_parsed_document_import_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const node = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const deep = if (argc >= 2) unsafe { argv[1] } else jsBool(false);
    const doc_ctor = getGlobalProp(ctx, "Document");
    defer JS_FreeValue(ctx, doc_ctor);
    if (JS_IsFunction(ctx, doc_ctor)) {
        const dp = JS_GetPropertyStr(ctx, doc_ctor, "prototype");
        defer JS_FreeValue(ctx, dp);
        const fn_v = JS_GetPropertyStr(ctx, dp, "importNode");
        defer JS_FreeValue(ctx, fn_v);
        if (JS_IsFunction(ctx, fn_v)) {
            let args: [2]JSValue = [node, deep];
            return JS_Call(ctx, fn_v, this_val, 2, unsafe { @ptrCast(&args[0]) });
        }
    }
    if (jsIsObject(node)) {
        const cn = JS_GetPropertyStr(ctx, node, "cloneNode");
        defer JS_FreeValue(ctx, cn);
        if (JS_IsFunction(ctx, cn)) {
            let args: [1]JSValue = [jsBool(jsToBool(ctx, deep))];
            return JS_Call(ctx, cn, node, 1, unsafe { @ptrCast(&args[0]) });
        }
    }
    return JS_DupValue(ctx, node);
}

@c fn qjs_parsed_document_adopt_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const node = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const doc_ctor = getGlobalProp(ctx, "Document");
    defer JS_FreeValue(ctx, doc_ctor);
    if (JS_IsFunction(ctx, doc_ctor)) {
        const dp = JS_GetPropertyStr(ctx, doc_ctor, "prototype");
        defer JS_FreeValue(ctx, dp);
        const fn_v = JS_GetPropertyStr(ctx, dp, "adoptNode");
        defer JS_FreeValue(ctx, fn_v);
        if (JS_IsFunction(ctx, fn_v)) {
            let args: [1]JSValue = [node];
            return JS_Call(ctx, fn_v, this_val, 1, unsafe { @ptrCast(&args[0]) });
        }
    }
    if (jsIsObject(node)) {
        const p = JS_GetPropertyStr(ctx, node, "parentNode");
        if (jsIsObject(p)) {
            const rm = JS_GetPropertyStr(ctx, p, "removeChild");
            if (JS_IsFunction(ctx, rm)) {
                let args: [1]JSValue = [node];
                const r = JS_Call(ctx, rm, p, 1, unsafe { @ptrCast(&args[0]) });
                JS_FreeValue(ctx, r);
            }
            JS_FreeValue(ctx, rm);
        }
        JS_FreeValue(ctx, p);
    }
    return JS_DupValue(ctx, node);
}

@c fn qjs_parsed_document_create_traversal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = func_data;
    const mname: []const u8 = if (magic == 0) "createNodeIterator" else "createTreeWalker";
    const doc_ctor = getGlobalProp(ctx, "Document");
    defer JS_FreeValue(ctx, doc_ctor);
    if (JS_IsFunction(ctx, doc_ctor)) {
        const dp = JS_GetPropertyStr(ctx, doc_ctor, "prototype");
        defer JS_FreeValue(ctx, dp);
        const fn_v = JS_GetPropertyStr(ctx, dp, unsafe { @ptrCast(mname.ptr) });
        defer JS_FreeValue(ctx, fn_v);
        if (JS_IsFunction(ctx, fn_v)) {
            return JS_Call(ctx, fn_v, this_val, argc, argv);
        }
    }
    return jsNull();
}

// ============================================================================
// Document Parser (parseDocument, parseHTML, parseHTMLFragment)
// ============================================================================

fn normalizeCrLfAlloc(alloc: std.mem.Allocator, s: []const u8): ([]u8)! {
    let out = OwnedBytes.init(alloc);
    errdefer out.deinit();
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '\r') {
            try out.appendByte('\n');
            if (i + 1 < s.len && s[i + 1] == '\n') i += 1;
        } else {
            try out.appendByte(s[i]);
        }
    }
    return out.toOwnedSlice();
}

fn freeNsScope(alloc: std.mem.Allocator, sc: *NsScope) {
    for (e of sc.entries.items) {
        unsafe { alloc.free(e.prefix); }
        unsafe { alloc.free(e.uri); }
    }
    sc.entries.deinit();
}

fn cloneNsScope(alloc: std.mem.Allocator, src: NsScope): NsScope! {
    let out = NsScope { entries: ManagedVec<NsEntry>.init(alloc) };
    errdefer freeNsScope(alloc, &out);
    for (e of src.entries.items) {
        try out.entries.push(NsEntry {
            prefix: try unsafe { alloc.dupe(u8, e.prefix) },
            uri: try unsafe { alloc.dupe(u8, e.uri) },
            is_null: e.is_null,
        });
    }
    return out;
}

fn setNsScope(alloc: std.mem.Allocator, sc: *NsScope, prefix: []const u8, uri: []const u8, is_null: bool): ! {
    for (*e of sc.entries.items) {
        if (std.mem.eql(u8, e.prefix, prefix)) {
            unsafe { alloc.free(e.uri); }
            e.uri = try unsafe { alloc.dupe(u8, uri) };
            e.is_null = is_null;
            return;
        }
    }
    try sc.entries.push(NsEntry {
        prefix: try unsafe { alloc.dupe(u8, prefix) },
        uri: try unsafe { alloc.dupe(u8, uri) },
        is_null: is_null,
    });
}

fn lookupNsScope(sc: NsScope, prefix: []const u8): ([]const u8)? {
    for (e of sc.entries.items) {
        if (std.mem.eql(u8, e.prefix, prefix)) {
            if (e.is_null) return null;
            return e.uri;
        }
    }
    return null;
}

fn parseDocumentInternal(ctx: *JSContext, str_val: JSValue, mime_val: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    const raw_mime = if (jsIsUndefined(mime_val)) (unsafe { alloc.dupe(u8, "") } catch return jsException()) else (jsValToOwnedSlice(ctx, alloc, mime_val) catch return jsException());
    defer unsafe { alloc.free(raw_mime); }
    const mime_lower = toLowerAlloc(alloc, raw_mime) catch return jsException();
    defer unsafe { alloc.free(mime_lower); }

    if (!isSupportedMimeType(mime_lower)) {
        const msg = std.fmt.allocPrint(alloc, "Failed to execute 'parseFromString' on 'DOMParser': The provided value '{s}' is not a valid enum value of type SupportedType.", .{ raw_mime }) catch return jsException();
        defer unsafe { alloc.free(msg); }
        return webidlThrowTypeError(ctx, msg);
    }

    const raw_str = if (jsIsNull(str_val) || jsIsUndefined(str_val)) (unsafe { alloc.dupe(u8, "") } catch return jsException()) else (jsValToOwnedSlice(ctx, alloc, str_val) catch return jsException());
    defer unsafe { alloc.free(raw_str); }
    const input = normalizeCrLfAlloc(alloc, raw_str) catch return jsException();
    defer unsafe { alloc.free(input); }

    const is_html = std.mem.eql(u8, mime_lower, "text/html");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    if (is_html) {
        const native_fn = JS_GetPropertyStr(ctx, g, "__capsurf_parse_html_doc");
        defer JS_FreeValue(ctx, native_fn);
        if (JS_IsFunction(ctx, native_fn)) {
            let base_href = jsNewString(ctx, "");
            const loc = JS_GetPropertyStr(ctx, g, "location");
            defer JS_FreeValue(ctx, loc);
            if (jsIsObject(loc)) {
                const hv = JS_GetPropertyStr(ctx, loc, "href");
                if (jsToBool(ctx, hv)) {
                    JS_FreeValue(ctx, base_href);
                    base_href = hv;
                } else {
                    JS_FreeValue(ctx, hv);
                }
            }
            defer JS_FreeValue(ctx, base_href);
            const in_js = jsNewString(ctx, input);
            defer JS_FreeValue(ctx, in_js);
            let args: [2]JSValue = [in_js, base_href];
            const ndoc = JS_Call(ctx, native_fn, g, 2, unsafe { @ptrCast(&args[0]) });
            if (jsIsException(ndoc)) return ndoc;
            if (jsToBool(ctx, ndoc)) return ndoc;
            JS_FreeValue(ctx, ndoc);
        }
    }

    let no_bom: []const u8 = input;
    if (no_bom.len >= 3 && no_bom[0] == 0xEF && no_bom[1] == 0xBB && no_bom[2] == 0xBF) {
        no_bom = no_bom[3..];
    }
    const trimmed = std.mem.trim(u8, no_bom, " \t\n\r");
    const compat_mode: []const u8 = if (is_html) (if (isDoctypeHtmlStrict(trimmed)) "CSS1Compat" else "BackCompat") else "CSS1Compat";

    const doc_ctor = getGlobalProp(ctx, "ParsedDocument");
    defer JS_FreeValue(ctx, doc_ctor);
    const mime_js = jsNewString(ctx, mime_lower);
    defer JS_FreeValue(ctx, mime_js);
    const compat_js = jsNewString(ctx, compat_mode);
    defer JS_FreeValue(ctx, compat_js);
    let cargs: [2]JSValue = [mime_js, compat_js];
    const doc = JS_CallConstructor(ctx, doc_ctor, 2, unsafe { @ptrCast(&cargs[0]) });
    if (jsIsException(doc)) return doc;

    const dt_opt = parseLeadingDoctype(alloc, trimmed, is_html) catch null;
    if (dt := dt_opt) {
        const dt_obj = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, dt_obj, "name", jsNewString(ctx, dt.name));
        * = JS_SetPropertyStr(ctx, dt_obj, "publicId", jsNewString(ctx, dt.public_id));
        * = JS_SetPropertyStr(ctx, dt_obj, "systemId", jsNewString(ctx, dt.system_id));
        * = JS_SetPropertyStr(ctx, doc, "_doctypeInfo", dt_obj);
        unsafe { alloc.free(dt.name); }
        unsafe { alloc.free(dt.public_id); }
        unsafe { alloc.free(dt.system_id); }
    } else {
        * = JS_SetPropertyStr(ctx, doc, "_doctypeInfo", jsNull());
    }

    let stack = ManagedVec<JSValue>.init(alloc);
    defer {
        for (sv of stack.items) JS_FreeValue(ctx, sv);
        stack.deinit();
    }
    let ns_stack = ManagedVec<NsScope>.init(alloc);
    defer {
        let si: usize = 0;
        while (si < ns_stack.items.len) : (si += 1) freeNsScope(alloc, &ns_stack.items[si]);
        ns_stack.deinit();
    }

    stack.push(JS_DupValue(ctx, doc)) catch return jsException();
    let root_ns = NsScope { entries: ManagedVec<NsEntry>.init(alloc) };
    setNsScope(alloc, &root_ns, "", "", true) catch return jsException();
    setNsScope(alloc, &root_ns, "xml", "http://www.w3.org/XML/1998/namespace", false) catch return jsException();
    setNsScope(alloc, &root_ns, "xmlns", "http://www.w3.org/2000/xmlns/", false) catch return jsException();
    ns_stack.push(root_ns) catch return jsException();
    root_ns.entries.buf = root_ns.entries.buf[0..0];
    root_ns.entries.len = 0;
    root_ns.entries.items = root_ns.entries.buf[0..0];

    let pos: usize = 0;
    let last_index: usize = 0;
    while (pos < input.len) {
        const lt_opt = std.mem.indexOfScalarPos(u8, input, pos, '<');
        if (lt_opt == null) break;
        const lt = lt_opt.?;

        if (lt + 4 <= input.len && std.mem.eql(u8, input[lt .. lt + 4], "<!--")) {
            const end_opt = std.mem.indexOfPos(u8, input, lt + 4, "-->");
            if (end_opt == null) {
                pos = lt + 1;
                continue;
            }
            const end_idx = end_opt.?;
            if (lt > last_index && stack.items.len > 1) {
                const txt = getGlobalUnescape(ctx, alloc, input[last_index..lt]) catch return jsException();
                defer unsafe { alloc.free(txt); }
                if (txt.len > 0) {
                    const t_js = jsNewString(ctx, txt);
                    defer JS_FreeValue(ctx, t_js);
                    const tnode = callMethod1(ctx, doc, "createTextNode", t_js);
                    const ar = callMethod1(ctx, stack.items[stack.items.len - 1], "appendChild", tnode);
                    JS_FreeValue(ctx, ar);
                    JS_FreeValue(ctx, tnode);
                }
            }
            const c_js = jsNewString(ctx, input[lt + 4 .. end_idx]);
            defer JS_FreeValue(ctx, c_js);
            const cnode = callMethod1(ctx, doc, "createComment", c_js);
            if (stack.items.len == 1) {
                * = JS_DefinePropertyValueStr(ctx, cnode, "_parentNode", JS_DupValue(ctx, doc), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                const dkids = JS_GetPropertyStr(ctx, doc, "_children");
                jsArrayPush(ctx, dkids, cnode);
                JS_FreeValue(ctx, dkids);
            } else {
                const ar = callMethod1(ctx, stack.items[stack.items.len - 1], "appendChild", cnode);
                JS_FreeValue(ctx, ar);
            }
            JS_FreeValue(ctx, cnode);
            last_index = end_idx + 3;
            pos = last_index;
            continue;
        }

        if (lt + 9 <= input.len && std.mem.eql(u8, input[lt .. lt + 9], "<![CDATA[")) {
            const end_opt = std.mem.indexOfPos(u8, input, lt + 9, "]]>");
            if (end_opt == null) {
                pos = lt + 1;
                continue;
            }
            const end_idx = end_opt.?;
            if (lt > last_index && stack.items.len > 1) {
                const txt = getGlobalUnescape(ctx, alloc, input[last_index..lt]) catch return jsException();
                defer unsafe { alloc.free(txt); }
                if (txt.len > 0) {
                    const t_js = jsNewString(ctx, txt);
                    defer JS_FreeValue(ctx, t_js);
                    const tnode = callMethod1(ctx, doc, "createTextNode", t_js);
                    const ar = callMethod1(ctx, stack.items[stack.items.len - 1], "appendChild", tnode);
                    JS_FreeValue(ctx, ar);
                    JS_FreeValue(ctx, tnode);
                }
            }
            if (stack.items.len > 1) {
                const cd_js = jsNewString(ctx, input[lt + 9 .. end_idx]);
                defer JS_FreeValue(ctx, cd_js);
                const cdata_node = callMethod1(ctx, doc, "createCDATASection", cd_js);
                if (!jsIsException(cdata_node)) {
                    const ar = callMethod1(ctx, stack.items[stack.items.len - 1], "appendChild", cdata_node);
                    JS_FreeValue(ctx, ar);
                }
                JS_FreeValue(ctx, cdata_node);
            }
            last_index = end_idx + 3;
            pos = last_index;
            continue;
        }

        if (lt + 9 <= input.len && eqlIgnoreCase(input[lt .. lt + 9], "<!doctype")) {
            const end_opt = std.mem.indexOfScalarPos(u8, input, lt + 9, '>');
            if (end_opt == null) {
                pos = lt + 1;
                continue;
            }
            if (lt > last_index && stack.items.len > 1) {
                const txt = getGlobalUnescape(ctx, alloc, input[last_index..lt]) catch return jsException();
                defer unsafe { alloc.free(txt); }
                if (txt.len > 0) {
                    const t_js = jsNewString(ctx, txt);
                    defer JS_FreeValue(ctx, t_js);
                    const tnode = callMethod1(ctx, doc, "createTextNode", t_js);
                    const ar = callMethod1(ctx, stack.items[stack.items.len - 1], "appendChild", tnode);
                    JS_FreeValue(ctx, ar);
                    JS_FreeValue(ctx, tnode);
                }
            }
            last_index = end_opt.? + 1;
            pos = last_index;
            continue;
        }

        if (lt + 2 <= input.len && std.mem.eql(u8, input[lt .. lt + 2], "<?")) {
            const end_opt = std.mem.indexOfPos(u8, input, lt + 2, "?>");
            if (end_opt == null) {
                pos = lt + 1;
                continue;
            }
            const end_idx = end_opt.?;
            if (lt > last_index && stack.items.len > 1) {
                const txt = getGlobalUnescape(ctx, alloc, input[last_index..lt]) catch return jsException();
                defer unsafe { alloc.free(txt); }
                if (txt.len > 0) {
                    const t_js = jsNewString(ctx, txt);
                    defer JS_FreeValue(ctx, t_js);
                    const tnode = callMethod1(ctx, doc, "createTextNode", t_js);
                    const ar = callMethod1(ctx, stack.items[stack.items.len - 1], "appendChild", tnode);
                    JS_FreeValue(ctx, ar);
                    JS_FreeValue(ctx, tnode);
                }
            }
            const raw_pi = input[lt + 2 .. end_idx];
            let sp: usize = 0;
            while (sp < raw_pi.len && !isWs(raw_pi[sp])) : (sp += 1) {}
            const pi_target = raw_pi[0..sp];
            let dstart = sp;
            while (dstart < raw_pi.len && isWs(raw_pi[dstart])) : (dstart += 1) {}
            const pi_data = raw_pi[dstart..];
            if (!eqlIgnoreCase(pi_target, "xml")) {
                const pt_js = jsNewString(ctx, pi_target);
                const pd_js = jsNewString(ctx, pi_data);
                defer JS_FreeValue(ctx, pt_js);
                defer JS_FreeValue(ctx, pd_js);
                const pi_factory = getGlobalProp(ctx, "__capsurf_createProcessingInstruction");
                defer JS_FreeValue(ctx, pi_factory);
                let pi_node = jsUndefined();
                if (JS_IsFunction(ctx, pi_factory)) {
                    let pargs: [2]JSValue = [pt_js, pd_js];
                    pi_node = JS_Call(ctx, pi_factory, jsUndefined(), 2, unsafe { @ptrCast(&pargs[0]) });
                } else {
                    pi_node = JS_NewObject(ctx);
                    * = JS_SetPropertyStr(ctx, pi_node, "nodeType", jsInt(NODE_PROCESSING_INSTRUCTION));
                    * = JS_SetPropertyStr(ctx, pi_node, "nodeName", JS_DupValue(ctx, pt_js));
                    * = JS_SetPropertyStr(ctx, pi_node, "target", JS_DupValue(ctx, pt_js));
                    * = JS_SetPropertyStr(ctx, pi_node, "data", JS_DupValue(ctx, pd_js));
                    * = JS_SetPropertyStr(ctx, pi_node, "textContent", JS_DupValue(ctx, pd_js));
                }
                * = JS_DefinePropertyValueStr(ctx, pi_node, "ownerDocument", JS_DupValue(ctx, doc), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                if (stack.items.len == 1) {
                    * = JS_DefinePropertyValueStr(ctx, pi_node, "_parentNode", JS_DupValue(ctx, doc), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                    const dkids = JS_GetPropertyStr(ctx, doc, "_children");
                    jsArrayPush(ctx, dkids, pi_node);
                    JS_FreeValue(ctx, dkids);
                } else {
                    const ar = callMethod1(ctx, stack.items[stack.items.len - 1], "appendChild", pi_node);
                    JS_FreeValue(ctx, ar);
                }
                JS_FreeValue(ctx, pi_node);
            }
            last_index = end_idx + 2;
            pos = last_index;
            continue;
        }

        if (lt + 2 < input.len && input[lt + 1] == '/' && isAttrNameChar(input[lt + 2])) {
            let p = lt + 2;
            while (p < input.len && isAttrNameChar(input[p])) : (p += 1) {}
            const end_tag = input[lt + 2 .. p];
            while (p < input.len && isWs(input[p])) : (p += 1) {}
            if (p < input.len && input[p] == '>') {
                if (lt > last_index && stack.items.len > 1) {
                    const txt = getGlobalUnescape(ctx, alloc, input[last_index..lt]) catch return jsException();
                    defer unsafe { alloc.free(txt); }
                    if (txt.len > 0) {
                        const t_js = jsNewString(ctx, txt);
                        defer JS_FreeValue(ctx, t_js);
                        const tnode = callMethod1(ctx, doc, "createTextNode", t_js);
                        const ar = callMethod1(ctx, stack.items[stack.items.len - 1], "appendChild", tnode);
                        JS_FreeValue(ctx, ar);
                        JS_FreeValue(ctx, tnode);
                    }
                }
                let si: usize = stack.items.len - 1;
                while (si > 0) : (si -= 1) {
                    const tn_v = JS_GetPropertyStr(ctx, stack.items[si], "tagName");
                    const ln_v = JS_GetPropertyStr(ctx, stack.items[si], "localName");
                    const tn_s = jsValToOwnedSlice(ctx, alloc, tn_v) catch "";
                    const ln_s = jsValToOwnedSlice(ctx, alloc, ln_v) catch "";
                    JS_FreeValue(ctx, tn_v);
                    JS_FreeValue(ctx, ln_v);
                    const hit = std.mem.eql(u8, tn_s, end_tag) || eqlIgnoreCase(ln_s, end_tag);
                    if (tn_s.len > 0) unsafe { alloc.free(tn_s); }
                    if (ln_s.len > 0) unsafe { alloc.free(ln_s); }
                    if (hit) {
                        while (stack.items.len > si) {
                            const popped = stack.pop().?;
                            JS_FreeValue(ctx, popped);
                            let psc = ns_stack.pop().?;
                            freeNsScope(alloc, &psc);
                        }
                        break;
                    }
                }
                last_index = p + 1;
                pos = last_index;
                continue;
            }
        }

        if (lt + 1 < input.len && isAttrNameChar(input[lt + 1])) {
            let p = lt + 1;
            while (p < input.len && isAttrNameChar(input[p])) : (p += 1) {}
            const tag_name = input[lt + 1 .. p];
            const attr_start = p;
            let in_q: u8 = 0;
            let gt_opt: usize? = null;
            while (p < input.len) : (p += 1) {
                const c = input[p];
                if (in_q != 0) {
                    if (c == in_q) in_q = 0;
                } else if (c == '"' || c == '\'') {
                    in_q = c;
                } else if (c == '>') {
                    gt_opt = p;
                    break;
                }
            }
            if (gt_idx := gt_opt) {
                let attr_end = gt_idx;
                let self_closing = false;
                if (attr_end > attr_start && input[attr_end - 1] == '/') {
                    self_closing = true;
                    attr_end -= 1;
                }
                if (lt > last_index && stack.items.len > 1) {
                    const txt = getGlobalUnescape(ctx, alloc, input[last_index..lt]) catch return jsException();
                    defer unsafe { alloc.free(txt); }
                    if (txt.len > 0) {
                        const t_js = jsNewString(ctx, txt);
                        defer JS_FreeValue(ctx, t_js);
                        const tnode = callMethod1(ctx, doc, "createTextNode", t_js);
                        const ar = callMethod1(ctx, stack.items[stack.items.len - 1], "appendChild", tnode);
                        JS_FreeValue(ctx, ar);
                        JS_FreeValue(ctx, tnode);
                    }
                }
                last_index = gt_idx + 1;
                pos = last_index;

                let scope = cloneNsScope(alloc, ns_stack.items[ns_stack.items.len - 1]) catch return jsException();
                let ns_decls = ManagedVec<AttrPair>.init(alloc);
                let other_attrs = ManagedVec<AttrPair>.init(alloc);
                defer {
                    for (ap of ns_decls.items) {
                        unsafe { alloc.free(ap.name); }
                        unsafe { alloc.free(ap.val); }
                    }
                    ns_decls.deinit();
                    for (ap of other_attrs.items) {
                        unsafe { alloc.free(ap.name); }
                        unsafe { alloc.free(ap.val); }
                    }
                    other_attrs.deinit();
                }

                const attr_str = input[attr_start..attr_end];
                let ai: usize = 0;
                while (ai < attr_str.len) {
                    while (ai < attr_str.len && isWs(attr_str[ai])) : (ai += 1) {}
                    if (ai >= attr_str.len) break;
                    if (!isAttrNameChar(attr_str[ai])) {
                        ai += 1;
                        continue;
                    }
                    const an_start = ai;
                    while (ai < attr_str.len && isAttrNameChar(attr_str[ai])) : (ai += 1) {}
                    const aname = attr_str[an_start..ai];
                    let raw_aval: []const u8 = "";
                    let scan = ai;
                    while (scan < attr_str.len && isWs(attr_str[scan])) : (scan += 1) {}
                    if (scan < attr_str.len && attr_str[scan] == '=') {
                        scan += 1;
                        while (scan < attr_str.len && isWs(attr_str[scan])) : (scan += 1) {}
                        if (scan < attr_str.len && (attr_str[scan] == '"' || attr_str[scan] == '\'')) {
                            const qc = attr_str[scan];
                            scan += 1;
                            const vs = scan;
                            while (scan < attr_str.len && attr_str[scan] != qc) : (scan += 1) {}
                            raw_aval = attr_str[vs..scan];
                            if (scan < attr_str.len) scan += 1;
                        } else {
                            const vs = scan;
                            while (scan < attr_str.len && !isWs(attr_str[scan]) && attr_str[scan] != '>') : (scan += 1) {}
                            raw_aval = attr_str[vs..scan];
                        }
                        ai = scan;
                    }
                    const aval = getGlobalUnescape(ctx, alloc, raw_aval) catch return jsException();
                    if (std.mem.eql(u8, aname, "xmlns")) {
                        setNsScope(alloc, &scope, "", aval, aval.len == 0) catch return jsException();
                        ns_decls.push(AttrPair { name: unsafe { alloc.dupe(u8, aname) } catch return jsException(), val: aval }) catch return jsException();
                    } else if (std.mem.startsWith(u8, aname, "xmlns:")) {
                        setNsScope(alloc, &scope, aname[6..], aval, aval.len == 0) catch return jsException();
                        ns_decls.push(AttrPair { name: unsafe { alloc.dupe(u8, aname) } catch return jsException(), val: aval }) catch return jsException();
                    } else {
                        other_attrs.push(AttrPair { name: unsafe { alloc.dupe(u8, aname) } catch return jsException(), val: aval }) catch return jsException();
                    }
                }

                const el_prefix: []const u8 = if (ci := std.mem.indexOfScalar(u8, tag_name, ':')) tag_name[0..ci] else "";
                const el_ns = lookupNsScope(scope, el_prefix);
                const el_ns_js = if (ens := el_ns) jsNewString(ctx, ens) else jsNull();
                const tag_js = jsNewString(ctx, tag_name);
                const el = callMethod2(ctx, doc, "createElementNS", el_ns_js, tag_js);
                JS_FreeValue(ctx, el_ns_js);
                JS_FreeValue(ctx, tag_js);
                if (jsIsException(el)) {
                    freeNsScope(alloc, &scope);
                    return el;
                }

                const xmlns_ns_js = jsNewString(ctx, "http://www.w3.org/2000/xmlns/");
                defer JS_FreeValue(ctx, xmlns_ns_js);
                for (ap of ns_decls.items) {
                    const n_js = jsNewString(ctx, ap.name);
                    const v_js = jsNewString(ctx, ap.val);
                    const r = callMethod3(ctx, el, "setAttributeNS", xmlns_ns_js, n_js, v_js);
                    JS_FreeValue(ctx, r);
                    JS_FreeValue(ctx, n_js);
                    JS_FreeValue(ctx, v_js);
                }
                for (ap of other_attrs.items) {
                    const n_js = jsNewString(ctx, ap.name);
                    const v_js = jsNewString(ctx, ap.val);
                    if (aci := std.mem.indexOfScalar(u8, ap.name, ':')) {
                        const apfx = ap.name[0..aci];
                        const ans = lookupNsScope(scope, apfx);
                        const ans_js = if (s := ans) jsNewString(ctx, s) else jsNull();
                        const r = callMethod3(ctx, el, "setAttributeNS", ans_js, n_js, v_js);
                        JS_FreeValue(ctx, r);
                        JS_FreeValue(ctx, ans_js);
                    } else {
                        const r = callMethod2(ctx, el, "setAttribute", n_js, v_js);
                        JS_FreeValue(ctx, r);
                    }
                    JS_FreeValue(ctx, n_js);
                    JS_FreeValue(ctx, v_js);
                }

                if (stack.items.len == 1) {
                    * = JS_DefinePropertyValueStr(ctx, el, "_parentNode", JS_DupValue(ctx, doc), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                    const dkids = JS_GetPropertyStr(ctx, doc, "_children");
                    jsArrayPush(ctx, dkids, el);
                    JS_FreeValue(ctx, dkids);
                    * = JS_SetPropertyStr(ctx, doc, "documentElement", JS_DupValue(ctx, el));
                } else {
                    const ar = callMethod1(ctx, stack.items[stack.items.len - 1], "appendChild", el);
                    JS_FreeValue(ctx, ar);
                }

                if (!self_closing) {
                    stack.push(el) catch return jsException();
                    ns_stack.push(scope) catch return jsException();
                    scope.entries.buf = scope.entries.buf[0..0];
                    scope.entries.len = 0;
                    scope.entries.items = scope.entries.buf[0..0];
                } else {
                    JS_FreeValue(ctx, el);
                    freeNsScope(alloc, &scope);
                }
                continue;
            }
        }

        pos = lt + 1;
    }

    if (last_index < input.len && stack.items.len > 1) {
        const txt = getGlobalUnescape(ctx, alloc, input[last_index..]) catch return jsException();
        defer unsafe { alloc.free(txt); }
        if (txt.len > 0) {
            const t_js = jsNewString(ctx, txt);
            defer JS_FreeValue(ctx, t_js);
            const tnode = callMethod1(ctx, doc, "createTextNode", t_js);
            const ar = callMethod1(ctx, stack.items[stack.items.len - 1], "appendChild", tnode);
            JS_FreeValue(ctx, ar);
            JS_FreeValue(ctx, tnode);
        }
    }

    if (!is_html) {
        const de = JS_GetPropertyStr(ctx, doc, "documentElement");
        const has_de = jsToBool(ctx, de);
        JS_FreeValue(ctx, de);
        if (!has_de) {
            const pe_s = jsNewString(ctx, "parsererror");
            defer JS_FreeValue(ctx, pe_s);
            const err_el = callMethod1(ctx, doc, "createElement", pe_s);
            * = JS_SetPropertyStr(ctx, err_el, "textContent", jsNewString(ctx, "Document is empty"));
            * = JS_DefinePropertyValueStr(ctx, err_el, "_parentNode", JS_DupValue(ctx, doc), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            const dkids = JS_GetPropertyStr(ctx, doc, "_children");
            jsArrayPush(ctx, dkids, err_el);
            JS_FreeValue(ctx, dkids);
            * = JS_SetPropertyStr(ctx, doc, "documentElement", err_el);
        }
    }

    return doc;
}

@c fn qjs_capsurf_parse_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const html_v = if (argc >= 1) unsafe { argv[0] } else jsNewString(ctx, "");
    const mime_v = jsNewString(ctx, "text/html");
    defer JS_FreeValue(ctx, mime_v);
    return parseDocumentInternal(ctx, html_v, mime_v);
}

@c fn qjs_capsurf_parse_html_fragment(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const html_v = if (argc >= 1) unsafe { argv[0] } else jsNewString(ctx, "");
    const owner_v = if (argc >= 2 && jsIsObject(unsafe { argv[1] })) unsafe { argv[1] } else jsNull();

    const mime_v = jsNewString(ctx, "text/html");
    defer JS_FreeValue(ctx, mime_v);
    const parsed = parseDocumentInternal(ctx, html_v, mime_v);
    if (jsIsException(parsed)) return parsed;
    defer JS_FreeValue(ctx, parsed);

    const pf_ctor = getGlobalProp(ctx, "ParsedFragment");
    defer JS_FreeValue(ctx, pf_ctor);
    let fargs: [1]JSValue = [owner_v];
    const frag = JS_CallConstructor(ctx, pf_ctor, 1, unsafe { @ptrCast(&fargs[0]) });
    if (jsIsException(frag)) return frag;

    const head_el = JS_GetPropertyStr(ctx, parsed, "head");
    const body_el = JS_GetPropertyStr(ctx, parsed, "body");
    defer JS_FreeValue(ctx, head_el);
    defer JS_FreeValue(ctx, body_el);

    const head_kids = if (jsIsObject(head_el)) JS_GetPropertyStr(ctx, head_el, "_children") else JS_NewArray(ctx);
    const body_kids = if (jsIsObject(body_el)) JS_GetPropertyStr(ctx, body_el, "_children") else JS_NewArray(ctx);
    defer JS_FreeValue(ctx, head_kids);
    defer JS_FreeValue(ctx, body_kids);

    const hlen = jsArrayLen(ctx, head_kids);
    const blen = jsArrayLen(ctx, body_kids);
    if (hlen > 0 || blen > 0) {
        let i: u32 = 0;
        while (i < hlen) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, head_kids, i);
            const r = callMethod1(ctx, frag, "appendChild", k);
            JS_FreeValue(ctx, r);
            if (!jsIsNull(owner_v)) setSubtreeOwnerDocument(ctx, k, owner_v);
            JS_FreeValue(ctx, k);
        }
        i = 0;
        while (i < blen) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, body_kids, i);
            const r = callMethod1(ctx, frag, "appendChild", k);
            JS_FreeValue(ctx, r);
            if (!jsIsNull(owner_v)) setSubtreeOwnerDocument(ctx, k, owner_v);
            JS_FreeValue(ctx, k);
        }
    } else {
        const pkids = JS_GetPropertyStr(ctx, parsed, "_children");
        defer JS_FreeValue(ctx, pkids);
        const plen = jsArrayLen(ctx, pkids);
        let i: u32 = 0;
        while (i < plen) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, pkids, i);
            const r = callMethod1(ctx, frag, "appendChild", k);
            JS_FreeValue(ctx, r);
            if (!jsIsNull(owner_v)) setSubtreeOwnerDocument(ctx, k, owner_v);
            JS_FreeValue(ctx, k);
        }
    }
    return frag;
}

// ============================================================================
// Registration Entrypoint
// ============================================================================

fn defineDynamicToStringTag(ctx: *JSContext, proto: JSValue, getter: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue)) {
    const sym_ctor = getGlobalProp(ctx, "Symbol");
    defer JS_FreeValue(ctx, sym_ctor);
    const sym_tag = JS_GetPropertyStr(ctx, sym_ctor, "toStringTag");
    defer JS_FreeValue(ctx, sym_tag);
    if (jsIsUndefined(sym_tag)) return;
    const atom = JS_ValueToAtom(ctx, sym_tag);
    defer JS_FreeAtom(ctx, atom);
    const g_fn = JS_NewCFunction2(ctx, getter, "toStringTag", 0, JS_CFUNC_generic, 0);
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g_fn, jsUndefined(), JS_PROP_CONFIGURABLE);
}

fn defineMagicGetterSetter(
    ctx: *JSContext,
    proto: JSValue,
    name: [*c]const u8,
    magic: i32,
    getter: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue),
    setter: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue),
) {
    const atom = JS_NewAtom(ctx, name);
    defer JS_FreeAtom(ctx, atom);
    let dummy: [1]JSValue = [jsUndefined()];
    const g_fn = JS_NewCFunctionData2(ctx, getter, name, 0, magic, 0, unsafe { @ptrCast(&dummy[0]) });
    const s_fn = JS_NewCFunctionData2(ctx, setter, name, 1, magic, 0, unsafe { @ptrCast(&dummy[0]) });
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g_fn, s_fn, JS_PROP_C_W_E);
}

fn defineMagicMethod(
    ctx: *JSContext,
    proto: JSValue,
    name: [*c]const u8,
    length: i32,
    magic: i32,
    func: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue),
) {
    let dummy: [1]JSValue = [jsUndefined()];
    const fn_v = JS_NewCFunctionData2(ctx, func, name, length, magic, 0, unsafe { @ptrCast(&dummy[0]) });
    * = JS_DefinePropertyValueStr(ctx, proto, name, fn_v, JS_PROP_C_W_E);
}

pub fn registerHtmlShimParser(ctx: *JSContext, global: JSValue) {
    // 1. ParsedText
    const pt_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, pt_proto, "textContent", qjs_char_data_get_data, qjs_char_data_set_data);
    webidlDefineGetterSetter(ctx, pt_proto, "nodeValue", qjs_char_data_get_data, qjs_char_data_set_data);
    webidlDefineGetterSetter(ctx, pt_proto, "length", qjs_char_data_get_length, null);
    webidlDefineGetterSetter(ctx, pt_proto, "parentNode", qjs_node_get_parent_node, null);
    webidlDefineGetterSetter(ctx, pt_proto, "parentElement", qjs_node_get_parent_element, null);
    webidlDefineGetterSetter(ctx, pt_proto, "tagName", qjs_get_undefined, null);
    webidlDefineGetterSetter(ctx, pt_proto, "childNodes", qjs_get_empty_nodelist, null);
    webidlDefineMethod(ctx, pt_proto, "hasChildNodes", qjs_get_false, 0);
    webidlDefineMethod(ctx, pt_proto, "remove", qjs_parsed_element_remove, 0);
    webidlDefineMethod(ctx, pt_proto, "removeChild", qjs_parsed_element_remove_child, 1);
    const pt_ctor = JS_NewCFunction2(ctx, qjs_parsed_text_ctor, "ParsedText", 2, JS_CFUNC_constructor, 0);
    * = JS_SetConstructor(ctx, pt_ctor, pt_proto);
    JS_FreeValue(ctx, pt_proto);
    * = JS_DefinePropertyValueStr(ctx, global, "ParsedText", pt_ctor, JS_PROP_C_W_E);

    // 2. ParsedComment
    const pc_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, pc_proto, "textContent", qjs_char_data_get_data, qjs_char_data_set_data);
    webidlDefineGetterSetter(ctx, pc_proto, "nodeValue", qjs_char_data_get_data, qjs_char_data_set_data);
    webidlDefineGetterSetter(ctx, pc_proto, "length", qjs_char_data_get_length, null);
    webidlDefineGetterSetter(ctx, pc_proto, "parentNode", qjs_node_get_parent_node, null);
    webidlDefineGetterSetter(ctx, pc_proto, "parentElement", qjs_node_get_parent_element, null);
    webidlDefineGetterSetter(ctx, pc_proto, "childNodes", qjs_get_empty_nodelist, null);
    webidlDefineMethod(ctx, pc_proto, "hasChildNodes", qjs_get_false, 0);
    webidlDefineMethod(ctx, pc_proto, "remove", qjs_parsed_element_remove, 0);
    webidlDefineMethod(ctx, pc_proto, "removeChild", qjs_parsed_element_remove_child, 1);
    const pc_ctor = JS_NewCFunction2(ctx, qjs_parsed_comment_ctor, "ParsedComment", 2, JS_CFUNC_constructor, 0);
    * = JS_SetConstructor(ctx, pc_ctor, pc_proto);
    JS_FreeValue(ctx, pc_proto);
    * = JS_DefinePropertyValueStr(ctx, global, "ParsedComment", pc_ctor, JS_PROP_C_W_E);

    // 3. ParsedDocumentType
    const pdt_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, pdt_proto, "isEqualNode", qjs_parsed_node_is_equal_node, 1);
    const pdt_ctor = JS_NewCFunction2(ctx, qjs_parsed_doctype_ctor, "ParsedDocumentType", 4, JS_CFUNC_constructor, 0);
    * = JS_SetConstructor(ctx, pdt_ctor, pdt_proto);
    JS_FreeValue(ctx, pdt_proto);
    * = JS_DefinePropertyValueStr(ctx, global, "ParsedDocumentType", pdt_ctor, JS_PROP_C_W_E);

    // 4. ParsedFragment
    const pf_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, pf_proto, "hasChildNodes", qjs_parsed_document_has_child_nodes, 0);
    webidlDefineMethod(ctx, pf_proto, "appendChild", qjs_parsed_fragment_append_child, 1);
    webidlDefineMethod(ctx, pf_proto, "removeChild", qjs_parsed_element_remove_child, 1);
    webidlDefineMethod(ctx, pf_proto, "replaceChild", qjs_parsed_element_replace_child, 2);
    webidlDefineMethod(ctx, pf_proto, "insertBefore", qjs_parsed_element_insert_before, 2);
    webidlDefineGetterSetter(ctx, pf_proto, "childNodes", qjs_container_get_child_nodes, null);
    webidlDefineGetterSetter(ctx, pf_proto, "children", qjs_container_get_children, null);
    webidlDefineGetterSetter(ctx, pf_proto, "firstChild", qjs_container_get_first_child, null);
    webidlDefineGetterSetter(ctx, pf_proto, "lastChild", qjs_container_get_last_child, null);
    const pf_ctor = JS_NewCFunction2(ctx, qjs_parsed_fragment_ctor, "ParsedFragment", 1, JS_CFUNC_constructor, 0);
    * = JS_SetConstructor(ctx, pf_ctor, pf_proto);
    JS_FreeValue(ctx, pf_proto);
    * = JS_DefinePropertyValueStr(ctx, global, "ParsedFragment", pf_ctor, JS_PROP_C_W_E);

    // 5. ParsedElement
    const pe_proto = JS_NewObject(ctx);
    const el_ctor_for_pe = JS_GetPropertyStr(ctx, global, "Element");
    if (jsIsObject(el_ctor_for_pe) || JS_IsFunction(ctx, el_ctor_for_pe)) {
        const el_proto_for_pe = JS_GetPropertyStr(ctx, el_ctor_for_pe, "prototype");
        if (jsIsObject(el_proto_for_pe)) {
            * = JS_SetPrototype(ctx, pe_proto, el_proto_for_pe);
        }
        JS_FreeValue(ctx, el_proto_for_pe);
    }
    JS_FreeValue(ctx, el_ctor_for_pe);
    webidlDefineGetterSetter(ctx, pe_proto, "tagName", qjs_parsed_element_get_tag_name, null);
    webidlDefineGetterSetter(ctx, pe_proto, "nodeName", qjs_parsed_element_get_node_name, null);
    webidlDefineGetterSetter(ctx, pe_proto, "attributes", qjs_parsed_element_get_attributes, null);
    webidlDefineGetterSetter(ctx, pe_proto, "nodeValue", qjs_parsed_element_get_node_value, qjs_noop);
    webidlDefineGetterSetter(ctx, pe_proto, "id", qjs_parsed_element_get_id, qjs_parsed_element_set_id);
    webidlDefineGetterSetter(ctx, pe_proto, "className", qjs_parsed_element_get_class_name, qjs_parsed_element_set_class_name);
    webidlDefineGetterSetter(ctx, pe_proto, "classList", qjs_parsed_element_get_class_list, null);
    webidlDefineGetterSetter(ctx, pe_proto, "dataset", qjs_parsed_element_get_dataset, null);
    webidlDefineGetterSetter(ctx, pe_proto, "textContent", qjs_parsed_element_get_text_content, qjs_parsed_element_set_text_content);
    webidlDefineGetterSetter(ctx, pe_proto, "innerText", qjs_parsed_element_get_inner_text, qjs_parsed_element_set_inner_text);
    webidlDefineGetterSetter(ctx, pe_proto, "childNodes", qjs_container_get_child_nodes, null);
    webidlDefineGetterSetter(ctx, pe_proto, "children", qjs_container_get_children, null);
    webidlDefineGetterSetter(ctx, pe_proto, "firstChild", qjs_container_get_first_child, null);
    webidlDefineGetterSetter(ctx, pe_proto, "lastChild", qjs_container_get_last_child, null);
    webidlDefineGetterSetter(ctx, pe_proto, "previousSibling", qjs_parsed_element_get_prev_sibling, null);
    webidlDefineGetterSetter(ctx, pe_proto, "nextSibling", qjs_parsed_element_get_next_sibling, null);
    webidlDefineGetterSetter(ctx, pe_proto, "parentNode", qjs_node_get_parent_node, null);
    webidlDefineGetterSetter(ctx, pe_proto, "parentElement", qjs_node_get_parent_element, null);
    webidlDefineGetterSetter(ctx, pe_proto, "outerHTML", qjs_parsed_element_get_outer_html, null);
    webidlDefineGetterSetter(ctx, pe_proto, "innerHTML", qjs_parsed_element_get_inner_html, qjs_parsed_element_set_inner_html);
    webidlDefineGetterSetter(ctx, pe_proto, "isConnected", qjs_parsed_element_get_is_connected, null);
    webidlDefineGetterSetter(ctx, pe_proto, "sheet", qjs_parsed_element_get_sheet, null);
    webidlDefineGetterSetter(ctx, pe_proto, "type", qjs_parsed_element_get_type, qjs_parsed_element_set_type);
    defineMagicGetterSetter(ctx, pe_proto, "action", 0, qjs_parsed_element_get_str_attr, qjs_parsed_element_set_str_attr);
    defineMagicGetterSetter(ctx, pe_proto, "method", 1, qjs_parsed_element_get_str_attr, qjs_parsed_element_set_str_attr);
    defineMagicGetterSetter(ctx, pe_proto, "target", 2, qjs_parsed_element_get_str_attr, qjs_parsed_element_set_str_attr);
    webidlDefineGetterSetter(ctx, pe_proto, "form", qjs_parsed_element_get_form, null);
    defineMagicGetterSetter(ctx, pe_proto, "disabled", 0, qjs_parsed_element_get_bool_attr, qjs_parsed_element_set_bool_attr);
    defineMagicGetterSetter(ctx, pe_proto, "multiple", 1, qjs_parsed_element_get_bool_attr, qjs_parsed_element_set_bool_attr);
    webidlDefineGetterSetter(ctx, pe_proto, "checked", qjs_parsed_element_get_checked, qjs_parsed_element_set_checked);
    webidlDefineGetterSetter(ctx, pe_proto, "files", qjs_parsed_element_get_files, qjs_parsed_element_set_files);
    defineDynamicToStringTag(ctx, pe_proto, qjs_parsed_element_get_to_string_tag);

    webidlDefineMethod(ctx, pe_proto, "getAttribute", qjs_parsed_element_get_attribute, 1);
    webidlDefineMethod(ctx, pe_proto, "setAttribute", qjs_parsed_element_set_attribute, 2);
    webidlDefineMethod(ctx, pe_proto, "hasAttribute", qjs_parsed_element_has_attribute, 1);
    webidlDefineMethod(ctx, pe_proto, "removeAttribute", qjs_parsed_element_remove_attribute, 1);
    webidlDefineMethod(ctx, pe_proto, "setAttributeNS", qjs_parsed_element_set_attribute_ns, 3);
    webidlDefineMethod(ctx, pe_proto, "getAttributeNS", qjs_parsed_element_get_attribute_ns, 2);
    webidlDefineMethod(ctx, pe_proto, "hasAttributeNS", qjs_parsed_element_has_attribute_ns, 2);
    webidlDefineMethod(ctx, pe_proto, "removeAttributeNS", qjs_parsed_element_remove_attribute_ns, 2);
    webidlDefineMethod(ctx, pe_proto, "getAttributeNames", qjs_parsed_element_get_attribute_names, 0);
    webidlDefineMethod(ctx, pe_proto, "getAttributeNode", qjs_parsed_element_get_attribute_node, 1);
    webidlDefineMethod(ctx, pe_proto, "lookupNamespaceURI", qjs_parsed_element_lookup_namespace_uri, 1);
    webidlDefineMethod(ctx, pe_proto, "hasChildNodes", qjs_parsed_document_has_child_nodes, 0);
    webidlDefineMethod(ctx, pe_proto, "appendChild", qjs_parsed_element_append_child, 1);
    webidlDefineMethod(ctx, pe_proto, "removeChild", qjs_parsed_element_remove_child, 1);
    webidlDefineMethod(ctx, pe_proto, "remove", qjs_parsed_element_remove, 0);
    webidlDefineMethod(ctx, pe_proto, "replaceChild", qjs_parsed_element_replace_child, 2);
    webidlDefineMethod(ctx, pe_proto, "insertBefore", qjs_parsed_element_insert_before, 2);
    webidlDefineMethod(ctx, pe_proto, "querySelector", qjs_parsed_element_query_selector, 1);
    webidlDefineMethod(ctx, pe_proto, "querySelectorAll", qjs_parsed_element_query_selector_all, 1);
    webidlDefineMethod(ctx, pe_proto, "getElementById", qjs_container_get_element_by_id, 1);
    webidlDefineMethod(ctx, pe_proto, "getElementsByTagName", qjs_parsed_element_get_elements_by_tag_name, 1);
    webidlDefineMethod(ctx, pe_proto, "getElementsByTagNameNS", qjs_container_get_elements_by_tag_name_ns, 2);
    webidlDefineMethod(ctx, pe_proto, "getElementsByClassName", qjs_container_get_elements_by_class_name, 1);
    defineMagicMethod(ctx, pe_proto, "addEventListener", 3, 0, qjs_delegate_event_target_method);
    defineMagicMethod(ctx, pe_proto, "removeEventListener", 3, 1, qjs_delegate_event_target_method);
    defineMagicMethod(ctx, pe_proto, "dispatchEvent", 1, 2, qjs_delegate_event_target_method);
    webidlDefineMethod(ctx, pe_proto, "attachInternals", qjs_parsed_element_attach_internals, 0);
    webidlDefineMethod(ctx, pe_proto, "getBoundingClientRect", qjs_parsed_element_get_bounding_client_rect, 0);
    webidlDefineMethod(ctx, pe_proto, "getClientRects", qjs_parsed_element_get_client_rects, 0);
    webidlDefineMethod(ctx, pe_proto, "checkVisibility", qjs_parsed_element_check_visibility, 1);
    webidlDefineMethod(ctx, pe_proto, "matches", qjs_parsed_element_matches, 1);
    webidlDefineMethod(ctx, pe_proto, "webkitMatchesSelector", qjs_parsed_element_webkit_matches_selector, 1);
    webidlDefineMethod(ctx, pe_proto, "closest", qjs_parsed_element_closest, 1);
    webidlDefineMethod(ctx, pe_proto, "cloneNode", qjs_parsed_element_clone_node, 1);
    webidlDefineMethod(ctx, pe_proto, "normalize", qjs_parsed_node_normalize, 0);
    defineMagicMethod(ctx, pe_proto, "click", 0, 0, qjs_delegate_html_element_method);
    defineMagicMethod(ctx, pe_proto, "focus", 0, 1, qjs_delegate_html_element_method);
    defineMagicMethod(ctx, pe_proto, "blur", 0, 2, qjs_delegate_html_element_method);
    webidlDefineMethod(ctx, pe_proto, "submit", qjs_parsed_element_submit, 0);
    webidlDefineMethod(ctx, pe_proto, "requestSubmit", qjs_parsed_element_submit, 0);
    webidlDefineMethod(ctx, pe_proto, "getRootNode", qjs_parsed_element_get_root_node, 0);
    webidlDefineMethod(ctx, pe_proto, "contains", qjs_parsed_element_contains, 1);
    webidlDefineMethod(ctx, pe_proto, "scrollIntoView", qjs_noop, 0);
    webidlDefineMethod(ctx, pe_proto, "scrollIntoViewIfNeeded", qjs_noop, 0);

    const pe_ctor = JS_NewCFunction2(ctx, qjs_parsed_element_ctor, "ParsedElement", 3, JS_CFUNC_constructor, 0);
    * = JS_SetConstructor(ctx, pe_ctor, pe_proto);
    JS_FreeValue(ctx, pe_proto);
    * = JS_DefinePropertyValueStr(ctx, global, "ParsedElement", pe_ctor, JS_PROP_C_W_E);

    // 6. ParsedDocument
    const pd_proto = JS_NewObject(ctx);
    const doc_ctor_for_pd = JS_GetPropertyStr(ctx, global, "Document");
    if (jsIsObject(doc_ctor_for_pd) || JS_IsFunction(ctx, doc_ctor_for_pd)) {
        const doc_proto_for_pd = JS_GetPropertyStr(ctx, doc_ctor_for_pd, "prototype");
        if (jsIsObject(doc_proto_for_pd)) {
            * = JS_SetPrototype(ctx, pd_proto, doc_proto_for_pd);
        }
        JS_FreeValue(ctx, doc_proto_for_pd);
    }
    JS_FreeValue(ctx, doc_ctor_for_pd);
    defineDynamicToStringTag(ctx, pd_proto, qjs_parsed_document_get_to_string_tag);
    webidlDefineGetterSetter(ctx, pd_proto, "isConnected", qjs_parsed_document_get_is_connected, null);
    webidlDefineGetterSetter(ctx, pd_proto, "title", qjs_parsed_document_get_title, qjs_parsed_document_set_title);
    webidlDefineGetterSetter(ctx, pd_proto, "styleSheets", qjs_parsed_document_get_stylesheets, null);
    webidlDefineGetterSetter(ctx, pd_proto, "doctype", qjs_parsed_document_get_doctype, null);
    webidlDefineGetterSetter(ctx, pd_proto, "childNodes", qjs_container_get_child_nodes, null);
    webidlDefineGetterSetter(ctx, pd_proto, "children", qjs_container_get_children, null);
    webidlDefineGetterSetter(ctx, pd_proto, "firstChild", qjs_container_get_first_child, null);
    webidlDefineGetterSetter(ctx, pd_proto, "lastChild", qjs_container_get_last_child, null);
    webidlDefineGetterSetter(ctx, pd_proto, "implementation", qjs_parsed_document_get_implementation, null);

    const define_adopted = JS_GetPropertyStr(ctx, global, "__capsurf_defineAdoptedStyleSheets");
    if (JS_IsFunction(ctx, define_adopted)) {
        let args: [1]JSValue = [pd_proto];
        const r = JS_Call(ctx, define_adopted, global, 1, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, define_adopted);

    webidlDefineMethod(ctx, pd_proto, "elementFromPoint", qjs_parsed_document_element_from_point, 2);
    webidlDefineMethod(ctx, pd_proto, "elementsFromPoint", qjs_parsed_document_elements_from_point, 2);
    webidlDefineMethod(ctx, pd_proto, "createElement", qjs_parsed_document_create_element, 1);
    webidlDefineMethod(ctx, pd_proto, "createElementNS", qjs_parsed_document_create_element_ns, 2);
    webidlDefineMethod(ctx, pd_proto, "createTextNode", qjs_parsed_document_create_text_node, 1);
    webidlDefineMethod(ctx, pd_proto, "createComment", qjs_parsed_document_create_comment, 1);
    webidlDefineMethod(ctx, pd_proto, "createCDATASection", qjs_parsed_document_create_cdata_section, 1);
    webidlDefineMethod(ctx, pd_proto, "createProcessingInstruction", qjs_parsed_document_create_pi, 2);
    webidlDefineMethod(ctx, pd_proto, "createDocumentFragment", qjs_parsed_document_create_fragment, 0);
    webidlDefineMethod(ctx, pd_proto, "normalize", qjs_parsed_node_normalize, 0);
    webidlDefineMethod(ctx, pd_proto, "querySelector", qjs_parsed_document_query_selector, 1);
    webidlDefineMethod(ctx, pd_proto, "querySelectorAll", qjs_parsed_document_query_selector_all, 1);
    webidlDefineMethod(ctx, pd_proto, "getElementById", qjs_container_get_element_by_id, 1);
    webidlDefineMethod(ctx, pd_proto, "getElementsByTagName", qjs_parsed_document_get_elements_by_tag_name, 1);
    webidlDefineMethod(ctx, pd_proto, "getElementsByTagNameNS", qjs_container_get_elements_by_tag_name_ns, 2);
    webidlDefineMethod(ctx, pd_proto, "getElementsByClassName", qjs_container_get_elements_by_class_name, 1);
    webidlDefineMethod(ctx, pd_proto, "createNSResolver", qjs_parsed_document_create_ns_resolver, 1);
    webidlDefineMethod(ctx, pd_proto, "evaluate", qjs_parsed_document_evaluate, 2);
    webidlDefineMethod(ctx, pd_proto, "createExpression", qjs_parsed_document_create_expression, 1);
    webidlDefineMethod(ctx, pd_proto, "lookupNamespaceURI", qjs_parsed_document_lookup_namespace_uri, 1);
    defineMagicMethod(ctx, pd_proto, "addEventListener", 2, 0, qjs_delegate_event_target_method);
    defineMagicMethod(ctx, pd_proto, "removeEventListener", 2, 1, qjs_delegate_event_target_method);
    defineMagicMethod(ctx, pd_proto, "dispatchEvent", 1, 2, qjs_delegate_event_target_method);
    webidlDefineMethod(ctx, pd_proto, "hasChildNodes", qjs_parsed_document_has_child_nodes, 0);
    webidlDefineMethod(ctx, pd_proto, "contains", qjs_parsed_document_contains, 1);
    webidlDefineMethod(ctx, pd_proto, "appendChild", qjs_parsed_document_append_child, 1);
    webidlDefineMethod(ctx, pd_proto, "insertBefore", qjs_parsed_document_insert_before, 2);
    webidlDefineMethod(ctx, pd_proto, "removeChild", qjs_parsed_document_remove_child, 1);
    webidlDefineMethod(ctx, pd_proto, "replaceChild", qjs_parsed_document_replace_child, 2);
    webidlDefineMethod(ctx, pd_proto, "createRange", qjs_parsed_document_create_range, 0);
    webidlDefineMethod(ctx, pd_proto, "importNode", qjs_parsed_document_import_node, 1);
    webidlDefineMethod(ctx, pd_proto, "adoptNode", qjs_parsed_document_adopt_node, 1);
    defineMagicMethod(ctx, pd_proto, "createNodeIterator", 1, 0, qjs_parsed_document_create_traversal);
    defineMagicMethod(ctx, pd_proto, "createTreeWalker", 1, 1, qjs_parsed_document_create_traversal);

    webidlDefineMethod(ctx, pd_proto, "isEqualNode", qjs_parsed_node_is_equal_node, 1);
    const pd_ctor = JS_NewCFunction2(ctx, qjs_parsed_document_ctor, "ParsedDocument", 2, JS_CFUNC_constructor, 0);
    * = JS_SetConstructor(ctx, pd_ctor, pd_proto);
    JS_FreeValue(ctx, pd_proto);
    * = JS_DefinePropertyValueStr(ctx, global, "ParsedDocument", pd_ctor, JS_PROP_C_W_E);

    // 7. parseHTML / parseHTMLFragment
    webidlDefineMethod(ctx, global, "__capsurf_parseHTML", qjs_capsurf_parse_html, 1);
    webidlDefineMethod(ctx, global, "__capsurf_parseHTMLFragment", qjs_capsurf_parse_html_fragment, 2);
    webidlDefineMethod(ctx, global, "parseHTML", qjs_capsurf_parse_html, 1);
    webidlDefineMethod(ctx, global, "parseHTMLFragment", qjs_capsurf_parse_html_fragment, 2);
}
