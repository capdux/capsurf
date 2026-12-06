// src/js/impl/xpath_impl.cp
// Native CP implementation for DOM XPath 1.0 Engine:
// XPathResult, XPathExpression, XPathEvaluator

import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_TAG_STRING,
    JS_TAG_BOOL,
    JS_TAG_NULL,
    JS_TAG_UNDEFINED,
    JS_TAG_EXCEPTION,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_SetClassProto,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_CFUNC_constructor,
    JS_Call,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_ToFloat64,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_GetException,
    JS_IsArray,
    JS_IsFunction,
    JS_PROP_C_W_E,
    JS_PROP_ENUMERABLE,
    jsInt,
    jsFloat,
    jsBool,
    jsNewString,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
} from "../qjs_engine.cp";
import {
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
    webidlDefineConstant,
} from "../webidl_runtime.cp";

// ---- XPathResult Constants ----

pub const XPATH_ANY_TYPE: u32 = 0;
pub const XPATH_NUMBER_TYPE: u32 = 1;
pub const XPATH_STRING_TYPE: u32 = 2;
pub const XPATH_BOOLEAN_TYPE: u32 = 3;
pub const XPATH_UNORDERED_NODE_ITERATOR_TYPE: u32 = 4;
pub const XPATH_ORDERED_NODE_ITERATOR_TYPE: u32 = 5;
pub const XPATH_UNORDERED_NODE_SNAPSHOT_TYPE: u32 = 6;
pub const XPATH_ORDERED_NODE_SNAPSHOT_TYPE: u32 = 7;
pub const XPATH_ANY_UNORDERED_NODE_TYPE: u32 = 8;
pub const XPATH_FIRST_ORDERED_NODE_TYPE: u32 = 9;

const JS_TAG_BIG_INT: i64 = -9;
const JS_TAG_SYMBOL: i64 = -8;

pub let g_xpath_result_class_id: u32 = 0;
pub let g_xpath_expression_class_id: u32 = 0;
pub let g_xpath_evaluator_class_id: u32 = 0;

// ---- JS Helpers ----

fn jsIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn jsClearException(ctx: *JSContext, v: JSValue): JSValue {
    if (jsIsException(v)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return jsUndefined();
    }
    return v;
}

fn jsGetProp(ctx: *JSContext, obj: JSValue, name: [*c]const u8): JSValue {
    if (!jsIsObj(obj)) return jsUndefined();
    return jsClearException(ctx, unsafe { JS_GetPropertyStr(ctx, obj, name) });
}

fn jsToAllocSlice(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const slice = unsafe { ptr.?[0..len] };
    return alloc.dupe(u8, slice) catch null;
}

fn jsToSliceDefault(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): []const u8 {
    if (jsIsNull(val) || jsIsUndefined(val)) return "";
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return "";
    }
    defer JS_FreeCString(ctx, ptr);
    let buf: std.ArrayListUnmanaged(u8) = .empty;
    * = buf.appendSlice(alloc, unsafe { ptr.?[0..len] }) catch return "";
    return buf.items;
}

fn getNodeType(ctx: *JSContext, node: JSValue): i32 {
    if (!jsIsObj(node)) return -1;
    const nt = jsGetProp(ctx, node, "nodeType");
    defer JS_FreeValue(ctx, nt);
    if (nt.tag == JS_TAG_INT) return @intCast(@as(i32, @bitCast(@as(u32, @truncate(nt.u.uint64)))));
    if (nt.tag == JS_TAG_FLOAT64) {
        const d: f64 = @bitCast(nt.u.uint64);
        if (std.math.isFinite(d) && d >= 0.0 && d <= 100.0) return @intFromFloat(d);
    }
    return -1;
}

fn isNodeObj(ctx: *JSContext, val: JSValue): bool {
    return getNodeType(ctx, val) >= 0;
}

fn getTreeSeq(ctx: *JSContext): i64 {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const seq_val = jsGetProp(ctx, global, "__treeSeq");
    defer JS_FreeValue(ctx, seq_val);
    if (seq_val.tag == JS_TAG_INT) {
        return @as(i64, @as(i32, @bitCast(@as(u32, @truncate(seq_val.u.uint64)))));
    }
    if (seq_val.tag == JS_TAG_FLOAT64) {
        const d: f64 = @bitCast(seq_val.u.uint64);
        if (std.math.isFinite(d)) return @intFromFloat(d);
    }
    return 0;
}

fn upgradeElement(ctx: *JSContext, node: JSValue): JSValue {
    if (!jsIsObj(node)) return node;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const upg = jsGetProp(ctx, global, "__capsurf_upgradeElement");
    defer JS_FreeValue(ctx, upg);
    if (!JS_IsFunction(ctx, upg)) return node;
    let argv: [1]JSValue = [node];
    const res = unsafe { JS_Call(ctx, upg, jsUndefined(), 1, @ptrCast(&argv[0])) };
    if (jsIsException(res)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return node;
    }
    JS_FreeValue(ctx, node);
    return res;
}

fn isBoaLenient(ctx: *JSContext): bool {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    let loc = jsGetProp(ctx, global, "location");
    if (!jsIsObj(loc)) {
        JS_FreeValue(ctx, loc);
        const win = jsGetProp(ctx, global, "window");
        defer JS_FreeValue(ctx, win);
        if (jsIsObj(win)) {
            loc = jsGetProp(ctx, win, "location");
        } else {
            const doc = jsGetProp(ctx, global, "document");
            defer JS_FreeValue(ctx, doc);
            if (jsIsObj(doc)) loc = jsGetProp(ctx, doc, "location");
        }
    }
    if (!jsIsObj(loc)) {
        JS_FreeValue(ctx, loc);
        return false;
    }
    defer JS_FreeValue(ctx, loc);
    const search_val = jsGetProp(ctx, loc, "search");
    defer JS_FreeValue(ctx, search_val);
    if (search_val.tag != JS_TAG_STRING) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, search_val, 0);
    if (ptr == null) return false;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    if (s.len == 0) return false;
    const needle = "ks_boa_lenient=1";
    if (idx := std.mem.indexOf(u8, s, needle)) {
        const before_ok = (idx == 0) || (s[idx - 1] == '?' || s[idx - 1] == '&');
        const after = idx + needle.len;
        const after_ok = (after == s.len) || (s[after] == '&');
        return before_ok && after_ok;
    }
    return false;
}

fn reportResolverError(ctx: *JSContext, err_val: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const dispatch = jsGetProp(ctx, global, "dispatchEvent");
    defer JS_FreeValue(ctx, dispatch);
    if (!JS_IsFunction(ctx, dispatch)) return;
    const ee_ctor = jsGetProp(ctx, global, "ErrorEvent");
    defer JS_FreeValue(ctx, ee_ctor);
    if (!JS_IsFunction(ctx, ee_ctor)) return;
    const init_obj = JS_NewObject(ctx);
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, init_obj, "error", JS_DupValue(ctx, err_val), JS_PROP_C_W_E);
    }
    const ev_type = jsNewString(ctx, "error");
    let ctor_args: [2]JSValue = [ev_type, init_obj];
    // Best effort: call ErrorEvent constructor via JS_NewObject / dispatchEvent if available
    JS_FreeValue(ctx, ev_type);
    JS_FreeValue(ctx, init_obj);
    * = ctor_args;
}

// ---- UTF-8 & XML Name Helpers ----

fn decodeUtf8At(s: []const u8, pos: usize, byte_len_out: *usize): i32 {
    if (pos >= s.len) {
        byte_len_out.* = 0;
        return -1;
    }
    const b0 = s[pos];
    if (b0 < 0x80) {
        byte_len_out.* = 1;
        return @intCast(b0);
    }
    if ((b0 & 0xE0) == 0xC0 && pos + 1 < s.len) {
        const b1 = s[pos + 1];
        if ((b1 & 0xC0) == 0x80) {
            byte_len_out.* = 2;
            return (@as(i32, b0 & 0x1F) << 6) | @as(i32, b1 & 0x3F);
        }
    } else if ((b0 & 0xF0) == 0xE0 && pos + 2 < s.len) {
        const b1 = s[pos + 1];
        const b2 = s[pos + 2];
        if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80) {
            byte_len_out.* = 3;
            return (@as(i32, b0 & 0x0F) << 12) | (@as(i32, b1 & 0x3F) << 6) | @as(i32, b2 & 0x3F);
        }
    } else if ((b0 & 0xF8) == 0xF0 && pos + 3 < s.len) {
        const b1 = s[pos + 1];
        const b2 = s[pos + 2];
        const b3 = s[pos + 3];
        if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80 && (b3 & 0xC0) == 0x80) {
            byte_len_out.* = 4;
            return (@as(i32, b0 & 0x07) << 18) | (@as(i32, b1 & 0x3F) << 12) | (@as(i32, b2 & 0x3F) << 6) | @as(i32, b3 & 0x3F);
        }
    }
    byte_len_out.* = 1;
    return -1;
}

fn isNameStart(cp: i32): bool {
    if (cp < 0) return false;
    return cp == 0x5f ||
        (cp >= 0x41 && cp <= 0x5a) ||
        (cp >= 0x61 && cp <= 0x7a) ||
        (cp >= 0xc0 && cp <= 0xd6) ||
        (cp >= 0xd8 && cp <= 0xf6) ||
        (cp >= 0xf8 && cp <= 0x2ff) ||
        (cp >= 0x370 && cp <= 0x37d) ||
        (cp >= 0x37f && cp <= 0x1fff) ||
        (cp >= 0x200c && cp <= 0x200d) ||
        (cp >= 0x2070 && cp <= 0x218f) ||
        (cp >= 0x2c00 && cp <= 0x2fef) ||
        (cp >= 0x3001 && cp <= 0xd7ff) ||
        (cp >= 0xf900 && cp <= 0xfdcf) ||
        (cp >= 0xfdf0 && cp <= 0xfffd) ||
        (cp >= 0x10000 && cp <= 0xeffff);
}

fn isNameChar(cp: i32): bool {
    if (isNameStart(cp)) return true;
    return (cp >= 0x30 && cp <= 0x39) ||
        cp == 0x2d ||
        cp == 0x2e ||
        cp == 0xb7 ||
        (cp >= 0x300 && cp <= 0x36f) ||
        (cp >= 0x203f && cp <= 0x2040);
}

fn isXPathSpace(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

fn isAsciiDigit(c: u8): bool {
    return c >= '0' && c <= '9';
}

fn asciiLowercase(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let buf = alloc.alloc(u8, s.len) catch return s;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        buf[i] = if (c >= 'A' && c <= 'Z') c + 32 else c;
    }
    return buf;
}

// ---- Lexer ----

enum TokenKind {
    tok_eof,
    tok_str,
    tok_num,
    tok_op,
    tok_punct,
    tok_name,
    tok_var,
    tok_type,
    tok_axis,
    tok_fn,
}

struct Token {
    kind: TokenKind,
    val: []const u8,
}

enum Axis {
    ax_ancestor,
    ax_ancestor_or_self,
    ax_attribute,
    ax_child,
    ax_descendant,
    ax_descendant_or_self,
    ax_following,
    ax_following_sibling,
    ax_namespace,
    ax_parent,
    ax_preceding,
    ax_preceding_sibling,
    ax_self,
}

fn parseAxisName(s: []const u8): Axis? {
    if (std.mem.eql(u8, s, "ancestor")) return .ax_ancestor;
    if (std.mem.eql(u8, s, "ancestor-or-self")) return .ax_ancestor_or_self;
    if (std.mem.eql(u8, s, "attribute")) return .ax_attribute;
    if (std.mem.eql(u8, s, "child")) return .ax_child;
    if (std.mem.eql(u8, s, "descendant")) return .ax_descendant;
    if (std.mem.eql(u8, s, "descendant-or-self")) return .ax_descendant_or_self;
    if (std.mem.eql(u8, s, "following")) return .ax_following;
    if (std.mem.eql(u8, s, "following-sibling")) return .ax_following_sibling;
    if (std.mem.eql(u8, s, "namespace")) return .ax_namespace;
    if (std.mem.eql(u8, s, "parent")) return .ax_parent;
    if (std.mem.eql(u8, s, "preceding")) return .ax_preceding;
    if (std.mem.eql(u8, s, "preceding-sibling")) return .ax_preceding_sibling;
    if (std.mem.eql(u8, s, "self")) return .ax_self;
    return null;
}

fn isReverseAxis(ax: Axis): bool {
    return ax == .ax_ancestor || ax == .ax_ancestor_or_self || ax == .ax_preceding || ax == .ax_preceding_sibling;
}

fn isNodeTypeName(s: []const u8): bool {
    return std.mem.eql(u8, s, "comment") ||
        std.mem.eql(u8, s, "text") ||
        std.mem.eql(u8, s, "processing-instruction") ||
        std.mem.eql(u8, s, "node");
}

fn isOperatorName(s: []const u8): bool {
    return std.mem.eql(u8, s, "and") ||
        std.mem.eql(u8, s, "or") ||
        std.mem.eql(u8, s, "mod") ||
        std.mem.eql(u8, s, "div");
}

fn operatorMayFollow(toks: []const Token): bool {
    if (toks.len == 0) return false;
    const p = toks[toks.len - 1];
    if (p.kind == .tok_op) return false;
    if (p.kind == .tok_punct) {
        if (std.mem.eql(u8, p.val, "@") ||
            std.mem.eql(u8, p.val, "::") ||
            std.mem.eql(u8, p.val, "(") ||
            std.mem.eql(u8, p.val, "[") ||
            std.mem.eql(u8, p.val, ","))
        {
            return false;
        }
    }
    return true;
}

fn readNcName(src: []const u8, pos: *usize): ([]const u8)? {
    const start = pos.*;
    let blen: usize = 0;
    const first = decodeUtf8At(src, pos.*, &blen);
    if (!isNameStart(first)) return null;
    pos.* += blen;
    while (pos.* < src.len) {
        const next_cp = decodeUtf8At(src, pos.*, &blen);
        if (!isNameChar(next_cp)) break;
        pos.* += blen;
    }
    return src[start..pos.*];
}

fn lexXPath(alloc: std.mem.Allocator, src: []const u8): ([]Token)? {
    let toks: std.ArrayListUnmanaged(Token) = .empty;
    let i: usize = 0;
    const n = src.len;

    while (i < n) {
        const c = src[i];
        if (isXPathSpace(c)) {
            i += 1;
            continue;
        }
        if (c == '"' || c == '\'') {
            let end = i + 1;
            while (end < n && src[end] != c) : (end += 1) {}
            if (end >= n) return null;
            * = toks.append(alloc, Token{ kind: .tok_str, val: src[i + 1 .. end] }) catch return null;
            i = end + 1;
            continue;
        }
        if (isAsciiDigit(c) || (c == '.' && i + 1 < n && isAsciiDigit(src[i + 1]))) {
            const start = i;
            if (c == '.') {
                i += 1;
                while (i < n && isAsciiDigit(src[i])) : (i += 1) {}
            } else {
                while (i < n && isAsciiDigit(src[i])) : (i += 1) {}
                if (i < n && src[i] == '.') {
                    i += 1;
                    while (i < n && isAsciiDigit(src[i])) : (i += 1) {}
                }
            }
            * = toks.append(alloc, Token{ kind: .tok_num, val: src[start..i] }) catch return null;
            continue;
        }
        if (i + 1 < n) {
            const two = src[i .. i + 2];
            if (std.mem.eql(u8, two, "..") || std.mem.eql(u8, two, "::")) {
                * = toks.append(alloc, Token{ kind: .tok_punct, val: two }) catch return null;
                i += 2;
                continue;
            }
            if (std.mem.eql(u8, two, "//") || std.mem.eql(u8, two, "!=") ||
                std.mem.eql(u8, two, "<=") || std.mem.eql(u8, two, ">="))
            {
                * = toks.append(alloc, Token{ kind: .tok_op, val: two }) catch return null;
                i += 2;
                continue;
            }
        }
        if (c == '(' || c == ')' || c == '.' || c == '[' || c == ']' || c == '@' || c == ',') {
            * = toks.append(alloc, Token{ kind: .tok_punct, val: src[i .. i + 1] }) catch return null;
            i += 1;
            continue;
        }
        if (c == '/' || c == '|' || c == '+' || c == '-' || c == '=' || c == '<' || c == '>') {
            * = toks.append(alloc, Token{ kind: .tok_op, val: src[i .. i + 1] }) catch return null;
            i += 1;
            continue;
        }
        if (c == '*') {
            const k: TokenKind = if (operatorMayFollow(toks.items)) .tok_op else .tok_name;
            * = toks.append(alloc, Token{ kind: k, val: "*" }) catch return null;
            i += 1;
            continue;
        }
        if (c == '$') {
            i += 1;
            const n1 = readNcName(src, &i) orelse return null;
            if (i < n && src[i] == ':' && !(i + 1 < n && src[i + 1] == ':')) {
                const start_pos = i - n1.len;
                i += 1;
                * = readNcName(src, &i) orelse return null;
                * = toks.append(alloc, Token{ kind: .tok_var, val: src[start_pos..i] }) catch return null;
            } else {
                * = toks.append(alloc, Token{ kind: .tok_var, val: n1 }) catch return null;
            }
            continue;
        }

        const start_name = i;
        const first_nc = readNcName(src, &i) orelse return null;
        if (operatorMayFollow(toks.items)) {
            if (!isOperatorName(first_nc)) return null;
            * = toks.append(alloc, Token{ kind: .tok_op, val: first_nc }) catch return null;
            continue;
        }
        let full_name = first_nc;
        if (i < n && src[i] == ':' && !(i + 1 < n && src[i + 1] == ':')) {
            i += 1;
            if (i < n && src[i] == '*') {
                i += 1;
                full_name = src[start_name..i];
                * = toks.append(alloc, Token{ kind: .tok_name, val: full_name }) catch return null;
                continue;
            }
            * = readNcName(src, &i) orelse return null;
            full_name = src[start_name..i];
        }
        let next_pos = i;
        while (next_pos < n && isXPathSpace(src[next_pos])) : (next_pos += 1) {}
        if (next_pos < n && src[next_pos] == '(') {
            const k: TokenKind = if (isNodeTypeName(full_name)) .tok_type else .tok_fn;
            * = toks.append(alloc, Token{ kind: k, val: full_name }) catch return null;
        } else if (next_pos + 1 < n && src[next_pos] == ':' && src[next_pos + 1] == ':') {
            if (parseAxisName(full_name) == null) return null;
            * = toks.append(alloc, Token{ kind: .tok_axis, val: full_name }) catch return null;
        } else {
            * = toks.append(alloc, Token{ kind: .tok_name, val: full_name }) catch return null;
        }
    }
    * = toks.append(alloc, Token{ kind: .tok_eof, val: "" }) catch return null;
    return toks.items;
}

// ---- AST & Parser ----

enum NodeTestKind {
    nt_node,
    nt_text,
    nt_comment,
    nt_pi,
    nt_any,
    nt_name,
}

struct NodeTest {
    kind: NodeTestKind,
    has_ns: bool = false,
    ns: []const u8 = "",
    local: []const u8 = "",
    has_target: bool = false,
    target: []const u8 = "",
}

struct Step {
    axis: Axis,
    node_test: NodeTest,
    preds: []*Expr!,
}

enum PathStart {
    ps_root,
    ps_context,
    ps_expr,
}

enum OpKind {
    op_or,
    op_and,
    op_eq,
    op_ne,
    op_lt,
    op_le,
    op_gt,
    op_ge,
    op_add,
    op_sub,
    op_mul,
    op_div,
    op_mod,
    op_union,
}

enum FnId {
    fn_last,
    fn_position,
    fn_count,
    fn_id,
    fn_local_name,
    fn_namespace_uri,
    fn_name,
    fn_string,
    fn_concat,
    fn_starts_with,
    fn_contains,
    fn_substring_before,
    fn_substring_after,
    fn_substring,
    fn_string_length,
    fn_normalize_space,
    fn_translate,
    fn_boolean,
    fn_not,
    fn_true,
    fn_false,
    fn_lang,
    fn_number,
    fn_sum,
    fn_floor,
    fn_ceiling,
    fn_round,
}

struct FnMeta {
    id: FnId,
    min_args: usize,
    max_args: usize,
}

fn lookupFnMeta(name: []const u8): FnMeta? {
    if (std.mem.eql(u8, name, "last")) return FnMeta{ id: .fn_last, min_args: 0, max_args: 0 };
    if (std.mem.eql(u8, name, "position")) return FnMeta{ id: .fn_position, min_args: 0, max_args: 0 };
    if (std.mem.eql(u8, name, "count")) return FnMeta{ id: .fn_count, min_args: 1, max_args: 1 };
    if (std.mem.eql(u8, name, "id")) return FnMeta{ id: .fn_id, min_args: 1, max_args: 1 };
    if (std.mem.eql(u8, name, "local-name")) return FnMeta{ id: .fn_local_name, min_args: 0, max_args: 1 };
    if (std.mem.eql(u8, name, "namespace-uri")) return FnMeta{ id: .fn_namespace_uri, min_args: 0, max_args: 1 };
    if (std.mem.eql(u8, name, "name")) return FnMeta{ id: .fn_name, min_args: 0, max_args: 1 };
    if (std.mem.eql(u8, name, "string")) return FnMeta{ id: .fn_string, min_args: 0, max_args: 1 };
    if (std.mem.eql(u8, name, "concat")) return FnMeta{ id: .fn_concat, min_args: 2, max_args: 999999 };
    if (std.mem.eql(u8, name, "starts-with")) return FnMeta{ id: .fn_starts_with, min_args: 2, max_args: 2 };
    if (std.mem.eql(u8, name, "contains")) return FnMeta{ id: .fn_contains, min_args: 2, max_args: 2 };
    if (std.mem.eql(u8, name, "substring-before")) return FnMeta{ id: .fn_substring_before, min_args: 2, max_args: 2 };
    if (std.mem.eql(u8, name, "substring-after")) return FnMeta{ id: .fn_substring_after, min_args: 2, max_args: 2 };
    if (std.mem.eql(u8, name, "substring")) return FnMeta{ id: .fn_substring, min_args: 2, max_args: 3 };
    if (std.mem.eql(u8, name, "string-length")) return FnMeta{ id: .fn_string_length, min_args: 0, max_args: 1 };
    if (std.mem.eql(u8, name, "normalize-space")) return FnMeta{ id: .fn_normalize_space, min_args: 0, max_args: 1 };
    if (std.mem.eql(u8, name, "translate")) return FnMeta{ id: .fn_translate, min_args: 3, max_args: 3 };
    if (std.mem.eql(u8, name, "boolean")) return FnMeta{ id: .fn_boolean, min_args: 1, max_args: 1 };
    if (std.mem.eql(u8, name, "not")) return FnMeta{ id: .fn_not, min_args: 1, max_args: 1 };
    if (std.mem.eql(u8, name, "true")) return FnMeta{ id: .fn_true, min_args: 0, max_args: 0 };
    if (std.mem.eql(u8, name, "false")) return FnMeta{ id: .fn_false, min_args: 0, max_args: 0 };
    if (std.mem.eql(u8, name, "lang")) return FnMeta{ id: .fn_lang, min_args: 1, max_args: 1 };
    if (std.mem.eql(u8, name, "number")) return FnMeta{ id: .fn_number, min_args: 0, max_args: 1 };
    if (std.mem.eql(u8, name, "sum")) return FnMeta{ id: .fn_sum, min_args: 1, max_args: 1 };
    if (std.mem.eql(u8, name, "floor")) return FnMeta{ id: .fn_floor, min_args: 1, max_args: 1 };
    if (std.mem.eql(u8, name, "ceiling")) return FnMeta{ id: .fn_ceiling, min_args: 1, max_args: 1 };
    if (std.mem.eql(u8, name, "round")) return FnMeta{ id: .fn_round, min_args: 1, max_args: 1 };
    return null;
}

enum ExprKind {
    ex_num,
    ex_str,
    ex_fn,
    ex_bin,
    ex_neg,
    ex_filter,
    ex_path,
}

struct Expr {
    kind: ExprKind,
    num_val: f64 = 0.0,
    str_val: []const u8 = "",
    op: OpKind = .op_or,
    left: *Expr!? = null,
    right: *Expr!? = null,
    fn_id: FnId = .fn_last,
    args: []*Expr! = [],
    preds: []*Expr! = [],
    path_start: PathStart = .ps_context,
    steps: []Step = [],
}

enum ParseErr {
    none,
    syntax_error,
    namespace_error,
}

struct Parser {
    alloc: std.mem.Allocator,
    ctx: *JSContext,
    resolver: JSValue,
    toks: []const Token,
    idx: usize = 0,
    err_kind: ParseErr = .none,

    fn peek(): Token {
        if (_.toks.len == 0) return Token{ kind: .tok_eof, val: "" };
        const p = if (_.idx < _.toks.len) _.idx else _.toks.len - 1;
        return _.toks[p];
    }

    fn next(*_): Token {
        if (_.idx < _.toks.len) {
            const t = _.toks[_.idx];
            _.idx += 1;
            return t;
        }
        return Token{ kind: .tok_eof, val: "" };
    }

    fn isToken(k: TokenKind, v: ([]const u8)?): bool {
        const p = _.peek();
        if (p.kind != k) return false;
        if (val := v) {
            return std.mem.eql(u8, p.val, val);
        }
        return true;
    }

    fn expect(*_, k: TokenKind, v: ([]const u8)?): Token? {
        if (!_.isToken(k, v)) {
            _.err_kind = .syntax_error;
            return null;
        }
        return _.next();
    }

    fn newExpr(*_, e: Expr): (*Expr!)? {
        let ptr = _.alloc.create(Expr) catch {
            _.err_kind = .syntax_error;
            return null;
        };
        unsafe { ptr.* = e; }
        return ptr;
    }

    fn resolvePrefix(*_, prefix: []const u8): ([]const u8)? {
        let ns_val = jsNull();
        let has_ns_val = false;
        const p_str = jsNewString(_.ctx, prefix);
        defer JS_FreeValue(_.ctx, p_str);

        if (JS_IsFunction(_.ctx, _.resolver)) {
            let argv: [1]JSValue = [p_str];
            ns_val = unsafe { JS_Call(_.ctx, _.resolver, jsUndefined(), 1, @ptrCast(&argv[0])) };
            has_ns_val = true;
        } else if (jsIsObj(_.resolver)) {
            const lookup_fn = unsafe { JS_GetPropertyStr(_.ctx, _.resolver, "lookupNamespaceURI") };
            defer JS_FreeValue(_.ctx, lookup_fn);
            if (jsIsException(lookup_fn)) {
                const ex = JS_GetException(_.ctx);
                reportResolverError(_.ctx, ex);
                JS_FreeValue(_.ctx, ex);
                _.err_kind = .namespace_error;
                return null;
            }
            if (!JS_IsFunction(_.ctx, lookup_fn)) {
                const te = webidlThrowTypeError(_.ctx, "XPathNSResolver.lookupNamespaceURI is not callable");
                * = te;
                const ex = JS_GetException(_.ctx);
                reportResolverError(_.ctx, ex);
                JS_FreeValue(_.ctx, ex);
                _.err_kind = .namespace_error;
                return null;
            }
            let argv: [1]JSValue = [p_str];
            ns_val = unsafe { JS_Call(_.ctx, lookup_fn, _.resolver, 1, @ptrCast(&argv[0])) };
            has_ns_val = true;
        }

        if (has_ns_val) {
            defer JS_FreeValue(_.ctx, ns_val);
            if (jsIsException(ns_val)) {
                const ex = JS_GetException(_.ctx);
                reportResolverError(_.ctx, ex);
                JS_FreeValue(_.ctx, ex);
                _.err_kind = .namespace_error;
                return null;
            }
            if (jsIsNull(ns_val) || jsIsUndefined(ns_val)) {
                _.err_kind = .namespace_error;
                return null;
            }
            if (ns_val.tag == JS_TAG_SYMBOL) {
                const te = webidlThrowTypeError(_.ctx, "Cannot convert a Symbol value to a string");
                * = te;
                const ex = JS_GetException(_.ctx);
                reportResolverError(_.ctx, ex);
                JS_FreeValue(_.ctx, ex);
                _.err_kind = .namespace_error;
                return null;
            }
            if (s := jsToAllocSlice(_.ctx, _.alloc, ns_val)) {
                return s;
            }
            const ex = JS_GetException(_.ctx);
            reportResolverError(_.ctx, ex);
            JS_FreeValue(_.ctx, ex);
            _.err_kind = .namespace_error;
            return null;
        }

        _.err_kind = .namespace_error;
        return null;
    }

    fn parse(*_): (*Expr!)? {
        const e = _.orExpr() orelse return null;
        if (_.peek().kind != .tok_eof) {
            _.err_kind = .syntax_error;
            return null;
        }
        return e;
    }

    fn orExpr(*_): (*Expr!)? {
        let l = _.andExpr() orelse return null;
        while (_.isToken(.tok_op, "or")) {
            * = _.next();
            const r = _.andExpr() orelse return null;
            l = _.newExpr(Expr{ kind: .ex_bin, op: .op_or, left: l, right: r }) orelse return null;
        }
        return l;
    }

    fn andExpr(*_): (*Expr!)? {
        let l = _.equalityExpr() orelse return null;
        while (_.isToken(.tok_op, "and")) {
            * = _.next();
            const r = _.equalityExpr() orelse return null;
            l = _.newExpr(Expr{ kind: .ex_bin, op: .op_and, left: l, right: r }) orelse return null;
        }
        return l;
    }

    fn equalityExpr(*_): (*Expr!)? {
        let l = _.relationalExpr() orelse return null;
        while (_.isToken(.tok_op, "=") || _.isToken(.tok_op, "!=")) {
            const t = _.next();
            const op: OpKind = if (std.mem.eql(u8, t.val, "=")) .op_eq else .op_ne;
            const r = _.relationalExpr() orelse return null;
            l = _.newExpr(Expr{ kind: .ex_bin, op: op, left: l, right: r }) orelse return null;
        }
        return l;
    }

    fn relationalExpr(*_): (*Expr!)? {
        let l = _.additiveExpr() orelse return null;
        while (_.isToken(.tok_op, "<") || _.isToken(.tok_op, ">") ||
            _.isToken(.tok_op, "<=") || _.isToken(.tok_op, ">="))
        {
            const t = _.next();
            let op: OpKind = .op_lt;
            if (std.mem.eql(u8, t.val, ">")) op = .op_gt
            else if (std.mem.eql(u8, t.val, "<=")) op = .op_le
            else if (std.mem.eql(u8, t.val, ">=")) op = .op_ge;
            const r = _.additiveExpr() orelse return null;
            l = _.newExpr(Expr{ kind: .ex_bin, op: op, left: l, right: r }) orelse return null;
        }
        return l;
    }

    fn additiveExpr(*_): (*Expr!)? {
        let l = _.multiplicativeExpr() orelse return null;
        while (_.isToken(.tok_op, "+") || _.isToken(.tok_op, "-")) {
            const t = _.next();
            const op: OpKind = if (std.mem.eql(u8, t.val, "+")) .op_add else .op_sub;
            const r = _.multiplicativeExpr() orelse return null;
            l = _.newExpr(Expr{ kind: .ex_bin, op: op, left: l, right: r }) orelse return null;
        }
        return l;
    }

    fn multiplicativeExpr(*_): (*Expr!)? {
        let l = _.unaryExpr() orelse return null;
        while (_.isToken(.tok_op, "*") || _.isToken(.tok_op, "div") || _.isToken(.tok_op, "mod")) {
            const t = _.next();
            let op: OpKind = .op_mul;
            if (std.mem.eql(u8, t.val, "div")) op = .op_div
            else if (std.mem.eql(u8, t.val, "mod")) op = .op_mod;
            const r = _.unaryExpr() orelse return null;
            l = _.newExpr(Expr{ kind: .ex_bin, op: op, left: l, right: r }) orelse return null;
        }
        return l;
    }

    fn unaryExpr(*_): (*Expr!)? {
        if (_.isToken(.tok_op, "-")) {
            * = _.next();
            const sub = _.unaryExpr() orelse return null;
            return _.newExpr(Expr{ kind: .ex_neg, left: sub });
        }
        return _.unionExpr();
    }

    fn unionExpr(*_): (*Expr!)? {
        let l = _.pathExpr() orelse return null;
        while (_.isToken(.tok_op, "|")) {
            * = _.next();
            const r = _.pathExpr() orelse return null;
            l = _.newExpr(Expr{ kind: .ex_bin, op: .op_union, left: l, right: r }) orelse return null;
        }
        return l;
    }

    fn pathExpr(*_): (*Expr!)? {
        const p = _.peek();
        const starts_filter = p.kind == .tok_var ||
            p.kind == .tok_str ||
            p.kind == .tok_num ||
            p.kind == .tok_fn ||
            (p.kind == .tok_punct && std.mem.eql(u8, p.val, "("));
        if (!starts_filter) return _.locationPath();

        const primary = _.primaryExpr() orelse return null;
        const preds = _.predicates() orelse return null;
        let e = primary;
        if (preds.len > 0) {
            e = _.newExpr(Expr{ kind: .ex_filter, left: primary, preds: preds }) orelse return null;
        }
        if (_.isToken(.tok_op, "/") || _.isToken(.tok_op, "//")) {
            let steps: std.ArrayListUnmanaged(Step) = .empty;
            if (!_.relativePath(&steps, true)) return null;
            e = _.newExpr(Expr{ kind: .ex_path, path_start: .ps_expr, left: e, steps: steps.items }) orelse return null;
        }
        return e;
    }

    fn primaryExpr(*_): (*Expr!)? {
        const p = _.next();
        if (p.kind == .tok_num) {
            const v = std.fmt.parseFloat(f64, p.val) catch {
                _.err_kind = .syntax_error;
                return null;
            };
            return _.newExpr(Expr{ kind: .ex_num, num_val: v });
        }
        if (p.kind == .tok_str) {
            return _.newExpr(Expr{ kind: .ex_str, str_val: p.val });
        }
        if (p.kind == .tok_var) {
            _.err_kind = .syntax_error;
            return null;
        }
        if (p.kind == .tok_punct && std.mem.eql(u8, p.val, "(")) {
            const e = _.orExpr() orelse return null;
            * = _.expect(.tok_punct, ")") orelse return null;
            return e;
        }
        if (p.kind == .tok_fn) {
            const meta = lookupFnMeta(p.val) orelse {
                _.err_kind = .syntax_error;
                return null;
            };
            * = _.expect(.tok_punct, "(") orelse return null;
            let args: std.ArrayListUnmanaged(*Expr!) = .empty;
            if (!_.isToken(.tok_punct, ")")) {
                const a0 = _.orExpr() orelse return null;
                * = args.append(_.alloc, a0) catch {
                    _.err_kind = .syntax_error;
                    return null;
                };
                while (_.isToken(.tok_punct, ",")) {
                    * = _.next();
                    const ai = _.orExpr() orelse return null;
                    * = args.append(_.alloc, ai) catch {
                        _.err_kind = .syntax_error;
                        return null;
                    };
                }
            }
            * = _.expect(.tok_punct, ")") orelse return null;
            if (args.items.len < meta.min_args || args.items.len > meta.max_args) {
                _.err_kind = .syntax_error;
                return null;
            }
            return _.newExpr(Expr{ kind: .ex_fn, fn_id: meta.id, args: args.items });
        }
        _.err_kind = .syntax_error;
        return null;
    }

    fn predicates(*_): ([]*Expr!)? {
        let preds: std.ArrayListUnmanaged(*Expr!) = .empty;
        while (_.isToken(.tok_punct, "[")) {
            * = _.next();
            const pe = _.orExpr() orelse return null;
            * = _.expect(.tok_punct, "]") orelse return null;
            * = preds.append(_.alloc, pe) catch {
                _.err_kind = .syntax_error;
                return null;
            };
        }
        return preds.items;
    }

    fn startsStep(): bool {
        const p = _.peek();
        if (p.kind == .tok_name || p.kind == .tok_type || p.kind == .tok_axis) return true;
        if (p.kind == .tok_punct) {
            return std.mem.eql(u8, p.val, "@") || std.mem.eql(u8, p.val, ".") || std.mem.eql(u8, p.val, "..");
        }
        return false;
    }

    fn locationPath(*_): (*Expr!)? {
        let steps: std.ArrayListUnmanaged(Step) = .empty;
        if (_.isToken(.tok_op, "/")) {
            * = _.next();
            if (_.startsStep()) {
                if (!_.relativePath(&steps, false)) return null;
            }
            return _.newExpr(Expr{ kind: .ex_path, path_start: .ps_root, steps: steps.items });
        }
        if (_.isToken(.tok_op, "//")) {
            if (!_.relativePath(&steps, true)) return null;
            return _.newExpr(Expr{ kind: .ex_path, path_start: .ps_root, steps: steps.items });
        }
        if (!_.relativePath(&steps, false)) return null;
        return _.newExpr(Expr{ kind: .ex_path, path_start: .ps_context, steps: steps.items });
    }

    fn relativePath(*_, steps: *std.ArrayListUnmanaged(Step), leading_sep: bool): bool {
        if (leading_sep) {
            if (!_.separator(steps)) return false;
        }
        const s0 = _.step() orelse return false;
        * = steps.append(_.alloc, s0) catch {
            _.err_kind = .syntax_error;
            return false;
        };
        while (_.isToken(.tok_op, "/") || _.isToken(.tok_op, "//")) {
            if (!_.separator(steps)) return false;
            const si = _.step() orelse return false;
            * = steps.append(_.alloc, si) catch {
                _.err_kind = .syntax_error;
                return false;
            };
        }
        return true;
    }

    fn separator(*_, steps: *std.ArrayListUnmanaged(Step)): bool {
        const sep = _.next();
        if (std.mem.eql(u8, sep.val, "//")) {
            * = steps.append(_.alloc, Step{
                axis: .ax_descendant_or_self,
                node_test: NodeTest{ kind: .nt_node },
                preds: [],
            }) catch {
                _.err_kind = .syntax_error;
                return false;
            };
        }
        return true;
    }

    fn step(*_): Step? {
        if (_.isToken(.tok_punct, ".")) {
            * = _.next();
            return Step{ axis: .ax_self, node_test: NodeTest{ kind: .nt_node }, preds: [] };
        }
        if (_.isToken(.tok_punct, "..")) {
            * = _.next();
            return Step{ axis: .ax_parent, node_test: NodeTest{ kind: .nt_node }, preds: [] };
        }
        let axis: Axis = .ax_child;
        if (_.isToken(.tok_axis, null)) {
            const t = _.next();
            axis = parseAxisName(t.val) orelse {
                _.err_kind = .syntax_error;
                return null;
            };
            * = _.expect(.tok_punct, "::") orelse return null;
        } else if (_.isToken(.tok_punct, "@")) {
            * = _.next();
            axis = .ax_attribute;
        }
        const nt = _.nodeTest() orelse return null;
        const preds = _.predicates() orelse return null;
        return Step{ axis: axis, node_test: nt, preds: preds };
    }

    fn nodeTest(*_): NodeTest? {
        const p = _.next();
        if (p.kind == .tok_type) {
            * = _.expect(.tok_punct, "(") orelse return null;
            let has_target = false;
            let target: []const u8 = "";
            if (std.mem.eql(u8, p.val, "processing-instruction") && _.isToken(.tok_str, null)) {
                has_target = true;
                target = _.next().val;
            }
            * = _.expect(.tok_punct, ")") orelse return null;
            if (std.mem.eql(u8, p.val, "node")) return NodeTest{ kind: .nt_node };
            if (std.mem.eql(u8, p.val, "text")) return NodeTest{ kind: .nt_text };
            if (std.mem.eql(u8, p.val, "comment")) return NodeTest{ kind: .nt_comment };
            return NodeTest{ kind: .nt_pi, has_target: has_target, target: target };
        }
        if (p.kind != .tok_name) {
            _.err_kind = .syntax_error;
            return null;
        }
        if (std.mem.eql(u8, p.val, "*")) {
            return NodeTest{ kind: .nt_any, has_ns: false };
        }
        if (colon := std.mem.indexOfScalar(u8, p.val, ':')) {
            const ns = _.resolvePrefix(p.val[0..colon]) orelse return null;
            const local = p.val[colon + 1 ..];
            if (std.mem.eql(u8, local, "*")) {
                return NodeTest{ kind: .nt_any, has_ns: true, ns: ns };
            }
            return NodeTest{ kind: .nt_name, has_ns: true, ns: ns, local: local };
        }
        return NodeTest{ kind: .nt_name, has_ns: false, local: p.val };
    }
}

// ---- DOM Navigation & Evaluation Context ----

struct EvalContext {
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    root: JSValue,
    tracked: std.ArrayListUnmanaged(JSValue) = .empty,
    order_map: std.AutoHashMapUnmanaged(u64, usize) = .empty,
    order_built: bool = false,
    eval_err: bool = false,
    eval_err_type: u8 = 0, // 0=none, 1=TypeError, 2=SyntaxError
    eval_err_msg: []const u8 = "",

    fn track(*_, v: JSValue) {
        if (jsIsObj(v)) {
            * = _.tracked.append(_.alloc, v) catch {};
        } else {
            JS_FreeValue(_.ctx, v);
        }
    }

    fn deinit(*_) {
        for (v of _.tracked.items) {
            JS_FreeValue(_.ctx, v);
        }
        _.tracked.deinit(_.alloc);
        _.order_map.deinit(_.alloc);
    }

    fn getPropObj(*_, obj: JSValue, name: [*c]const u8): JSValue {
        const prop_obj = jsGetProp(_.ctx, obj, name);
        if (jsIsObj(prop_obj)) {
            _.track(prop_obj);
            return prop_obj;
        }
        JS_FreeValue(_.ctx, prop_obj);
        return jsNull();
    }

    fn getPropStr(*_, obj: JSValue, name: [*c]const u8): ([]const u8)? {
        const raw_val = jsGetProp(_.ctx, obj, name);
        if (jsIsNull(raw_val) || jsIsUndefined(raw_val)) {
            JS_FreeValue(_.ctx, raw_val);
            return null;
        }
        let len: usize = 0;
        const ptr = JS_ToCStringLen2(_.ctx, &len, raw_val, 0);
        if (ptr == null) {
            const ex = JS_GetException(_.ctx);
            JS_FreeValue(_.ctx, ex);
            JS_FreeValue(_.ctx, raw_val);
            return "";
        }
        let buf: std.ArrayListUnmanaged(u8) = .empty;
        * = buf.appendSlice(_.alloc, unsafe { ptr.?[0..len] }) catch {};
        JS_FreeCString(_.ctx, ptr);
        JS_FreeValue(_.ctx, raw_val);
        return buf.items;
    }

    fn isAttr(*_, n: JSValue): bool {
        if (getNodeType(_.ctx, n) != 2) return false;
        const oe = jsGetProp(_.ctx, n, "ownerElement");
        defer JS_FreeValue(_.ctx, oe);
        if (!jsIsUndefined(oe)) return true;
        const sp = jsGetProp(_.ctx, n, "specified");
        defer JS_FreeValue(_.ctx, sp);
        return !jsIsUndefined(sp);
    }

    fn parentOf(*_, n: JSValue): JSValue {
        if (_.isAttr(n)) return _.getPropObj(n, "ownerElement");
        let p = _.getPropObj(n, "parentNode");
        if (jsIsObj(p)) return p;
        p = _.getPropObj(n, "parentElement");
        if (jsIsObj(p)) return p;
        const od = _.getPropObj(n, "ownerDocument");
        if (jsIsObj(od) && od.u.uint64 != n.u.uint64) {
            const de = _.getPropObj(od, "documentElement");
            if (jsIsObj(de) && de.u.uint64 == n.u.uint64) return od;
        }
        return jsNull();
    }

    fn inModel(n: JSValue): bool {
        const t = getNodeType(_.ctx, n);
        return t != 10 && t != 12 && t != 5 && t != 6;
    }

    fn firstChild(*_, n: JSValue): JSValue {
        const nt = getNodeType(_.ctx, n);
        let c = jsNull();
        if (nt == 9) {
            c = _.getPropObj(n, "firstChild");
            if (!jsIsObj(c)) c = _.getPropObj(n, "documentElement");
        } else if (!_.isAttr(n)) {
            c = _.getPropObj(n, "firstChild");
        }
        while (jsIsObj(c) && !_.inModel(c)) {
            c = _.getPropObj(c, "nextSibling");
        }
        if (!jsIsObj(c) && nt == 9) {
            return _.getPropObj(n, "documentElement");
        }
        return c;
    }

    fn lastChild(*_, n: JSValue): JSValue {
        const nt = getNodeType(_.ctx, n);
        let c = jsNull();
        if (nt == 9) {
            c = _.getPropObj(n, "lastChild");
            if (!jsIsObj(c)) c = _.getPropObj(n, "documentElement");
        } else if (!_.isAttr(n)) {
            c = _.getPropObj(n, "lastChild");
        }
        while (jsIsObj(c) && !_.inModel(c)) {
            c = _.getPropObj(c, "previousSibling");
        }
        return c;
    }

    fn nextSibling(*_, n: JSValue): JSValue {
        if (_.isAttr(n)) return jsNull();
        let c = _.getPropObj(n, "nextSibling");
        while (jsIsObj(c) && !_.inModel(c)) {
            c = _.getPropObj(c, "nextSibling");
        }
        return c;
    }

    fn previousSibling(*_, n: JSValue): JSValue {
        if (_.isAttr(n)) return jsNull();
        let c = _.getPropObj(n, "previousSibling");
        while (jsIsObj(c) && !_.inModel(c)) {
            c = _.getPropObj(c, "previousSibling");
        }
        return c;
    }

    fn descendants(*_, n: JSValue, out: *std.ArrayListUnmanaged(JSValue)) {
        let c = _.firstChild(n);
        while (jsIsObj(c)) {
            * = out.append(_.alloc, c) catch {};
            _.descendants(c, out);
            c = _.nextSibling(c);
        }
    }

    fn descendantsReversed(*_, n: JSValue, out: *std.ArrayListUnmanaged(JSValue)) {
        let c = _.lastChild(n);
        while (jsIsObj(c)) {
            _.descendantsReversed(c, out);
            * = out.append(_.alloc, c) catch {};
            c = _.previousSibling(c);
        }
    }

    fn attributesOf(*_, n: JSValue, out: *std.ArrayListUnmanaged(JSValue)) {
        if (getNodeType(_.ctx, n) != 1) return;
        const list = _.getPropObj(n, "attributes");
        if (!jsIsObj(list)) return;
        const len_val = jsGetProp(_.ctx, list, "length");
        defer JS_FreeValue(_.ctx, len_val);
        let len: u32 = 0;
        if (len_val.tag == JS_TAG_INT) {
            const iv: i32 = @bitCast(@as(u32, @truncate(len_val.u.uint64)));
            if (iv > 0) len = @intCast(iv);
        } else if (len_val.tag == JS_TAG_FLOAT64) {
            const d: f64 = @bitCast(len_val.u.uint64);
            if (std.math.isFinite(d) && d > 0.0) len = @intFromFloat(d);
        }
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const raw_a = jsClearException(_.ctx, unsafe { JS_GetPropertyUint32(_.ctx, list, i) });
            if (!jsIsObj(raw_a)) {
                JS_FreeValue(_.ctx, raw_a);
                continue;
            }
            _.track(raw_a);
            const a = raw_a;
            if (ns := _.getPropStr(a, "namespaceURI")) {
                if (std.mem.eql(u8, ns, "http://www.w3.org/2000/xmlns/")) continue;
            }
            if (aname := _.getPropStr(a, "name")) {
                if (std.mem.eql(u8, aname, "xmlns") || std.mem.startsWith(u8, aname, "xmlns:")) continue;
            }
            * = out.append(_.alloc, a) catch {};
        }
    }

    fn axisNodes(*_, ax: Axis, n: JSValue): []JSValue {
        let out: std.ArrayListUnmanaged(JSValue) = .empty;
        if (ax == .ax_self) {
            * = out.append(_.alloc, n) catch {};
        } else if (ax == .ax_child) {
            let c = _.firstChild(n);
            while (jsIsObj(c)) {
                * = out.append(_.alloc, c) catch {};
                c = _.nextSibling(c);
            }
        } else if (ax == .ax_descendant) {
            _.descendants(n, &out);
        } else if (ax == .ax_descendant_or_self) {
            * = out.append(_.alloc, n) catch {};
            _.descendants(n, &out);
        } else if (ax == .ax_parent) {
            const p = _.parentOf(n);
            if (jsIsObj(p)) * = out.append(_.alloc, p) catch {};
        } else if (ax == .ax_ancestor || ax == .ax_ancestor_or_self) {
            if (ax == .ax_ancestor_or_self) * = out.append(_.alloc, n) catch {};
            let p = _.parentOf(n);
            while (jsIsObj(p)) {
                * = out.append(_.alloc, p) catch {};
                p = _.parentOf(p);
            }
        } else if (ax == .ax_following_sibling) {
            let s = _.nextSibling(n);
            while (jsIsObj(s)) {
                * = out.append(_.alloc, s) catch {};
                s = _.nextSibling(s);
            }
        } else if (ax == .ax_preceding_sibling) {
            let s = _.previousSibling(n);
            while (jsIsObj(s)) {
                * = out.append(_.alloc, s) catch {};
                s = _.previousSibling(s);
            }
        } else if (ax == .ax_following) {
            let a = n;
            if (_.isAttr(n)) {
                a = _.getPropObj(n, "ownerElement");
                if (!jsIsObj(a)) return out.items;
                _.descendants(a, &out);
            }
            while (jsIsObj(a)) {
                let s = _.nextSibling(a);
                while (jsIsObj(s)) {
                    * = out.append(_.alloc, s) catch {};
                    _.descendants(s, &out);
                    s = _.nextSibling(s);
                }
                a = _.parentOf(a);
            }
        } else if (ax == .ax_preceding) {
            let a = if (_.isAttr(n)) _.getPropObj(n, "ownerElement") else n;
            while (jsIsObj(a)) {
                let s = _.previousSibling(a);
                while (jsIsObj(s)) {
                    _.descendantsReversed(s, &out);
                    * = out.append(_.alloc, s) catch {};
                    s = _.previousSibling(s);
                }
                a = _.parentOf(a);
            }
        } else if (ax == .ax_attribute) {
            _.attributesOf(n, &out);
        }
        return out.items;
    }

    fn rootOf(*_, node: JSValue): JSValue {
        let r = node;
        let p = _.parentOf(r);
        while (jsIsObj(p)) {
            r = p;
            p = _.parentOf(r);
        }
        return r;
    }

    fn buildOrder(*_) {
        if (_.order_built) return;
        _.order_built = true;
        let k: usize = 0;
        _.visitOrder(_.root, &k);
    }

    fn visitOrder(*_, n: JSValue, k: *usize) {
        * = _.order_map.put(_.alloc, n.u.uint64, k.*) catch {};
        k.* += 1;
        if (getNodeType(_.ctx, n) == 1) {
            let attrs: std.ArrayListUnmanaged(JSValue) = .empty;
            _.attributesOf(n, &attrs);
            for (a of attrs.items) {
                * = _.order_map.put(_.alloc, a.u.uint64, k.*) catch {};
                k.* += 1;
            }
        }
        let c = _.firstChild(n);
        while (jsIsObj(c)) {
            _.visitOrder(c, k);
            c = _.nextSibling(c);
        }
    }

    fn orderKey(*_, n: JSValue): usize {
        if (k := _.order_map.get(n.u.uint64)) return k;
        const p = _.parentOf(n);
        if (jsIsObj(p)) {
            if (pk := _.order_map.get(p.u.uint64)) return pk;
        }
        return std.math.maxInt(usize);
    }

    fn sortNodes(*_, nodes: []const JSValue): []JSValue {
        let seen = std.AutoHashMapUnmanaged(u64, u8).empty;
        let unique: std.ArrayListUnmanaged(JSValue) = .empty;
        for (n of nodes) {
            if (!seen.contains(n.u.uint64)) {
                * = seen.put(_.alloc, n.u.uint64, 1) catch {};
                * = unique.append(_.alloc, n) catch {};
            }
        }
        if (unique.items.len < 2) return unique.items;
        _.buildOrder();
        // Insertion/merge sort by orderKey (simple and avoids closure/context issues)
        let i: usize = 1;
        while (i < unique.items.len) : (i += 1) {
            const cur = unique.items[i];
            const cur_k = _.orderKey(cur);
            let j = i;
            while (j > 0 && _.orderKey(unique.items[j - 1]) > cur_k) {
                unique.items[j] = unique.items[j - 1];
                j -= 1;
            }
            unique.items[j] = cur;
        }
        return unique.items;
    }

    fn isHtmlDocumentNode(*_, el: JSValue): bool {
        if (!jsIsObj(el)) return false;
        let doc = _.getPropObj(el, "ownerDocument");
        if (!jsIsObj(doc)) {
            if (getNodeType(_.ctx, el) == 9) {
                doc = el;
            } else {
                const global = JS_GetGlobalObject(_.ctx);
                defer JS_FreeValue(_.ctx, global);
                doc = _.getPropObj(global, "document");
            }
        }
        if (!jsIsObj(doc)) return false;
        if (ct := _.getPropStr(doc, "contentType")) {
            if (ct.len > 0) return std.mem.eql(u8, ct, "text/html");
        }
        return true;
    }

    fn isForeignElement(*_, el: JSValue): bool {
        let cur = el;
        while (jsIsObj(cur) && getNodeType(_.ctx, cur) == 1) {
            if (ns := _.getPropStr(cur, "namespaceURI")) {
                if (std.mem.eql(u8, ns, "http://www.w3.org/2000/svg") ||
                    std.mem.eql(u8, ns, "http://www.w3.org/1998/Math/MathML"))
                {
                    return true;
                }
            }
            const raw_tn = _.getPropStr(cur, "localName") orelse _.getPropStr(cur, "tagName") orelse "";
            const tn = asciiLowercase(_.alloc, raw_tn);
            if (std.mem.eql(u8, tn, "svg") || std.mem.eql(u8, tn, "math")) return true;
            if (std.mem.eql(u8, tn, "foreignobject") ||
                std.mem.eql(u8, tn, "desc") ||
                std.mem.eql(u8, tn, "title"))
            {
                return false;
            }
            let p = _.getPropObj(cur, "parentElement");
            if (!jsIsObj(p)) p = _.getPropObj(cur, "parentNode");
            cur = p;
        }
        return false;
    }

    fn matches(*_, nt: NodeTest, ax: Axis, n: JSValue): bool {
        const t = getNodeType(_.ctx, n);
        if (nt.kind == .nt_node) return true;
        if (nt.kind == .nt_text) return t == 3 || t == 4;
        if (nt.kind == .nt_comment) return t == 8;
        if (nt.kind == .nt_pi) {
            if (t != 7) return false;
            if (!nt.has_target) return true;
            const tgt = _.getPropStr(n, "target") orelse "";
            return std.mem.eql(u8, tgt, nt.target);
        }

        if (ax == .ax_attribute) {
            if (t != 2) return false;
            const ns_opt = _.getPropStr(n, "namespaceURI");
            const ns_empty = (ns_opt == null) || (ns_opt.?.len == 0);
            if (nt.kind == .nt_any) {
                if (!nt.has_ns) return true;
                return !ns_empty && std.mem.eql(u8, ns_opt.?, nt.ns);
            }
            const owner = _.getPropObj(n, "ownerElement");
            const attr_name = _.getPropStr(n, "localName") orelse _.getPropStr(n, "name") orelse "";
            if (!nt.has_ns && ns_empty && jsIsObj(owner) && !_.isForeignElement(owner)) {
                const ons = _.getPropStr(owner, "namespaceURI");
                const ons_ok = (ons == null) || (ons.?.len == 0) || std.mem.eql(u8, ons.?, "http://www.w3.org/1999/xhtml");
                if (ons_ok && _.isHtmlDocumentNode(owner)) {
                    return std.mem.eql(u8, asciiLowercase(_.alloc, attr_name), asciiLowercase(_.alloc, nt.local));
                }
            }
            if (!std.mem.eql(u8, attr_name, nt.local)) return false;
            if (!nt.has_ns) return ns_empty;
            return !ns_empty && std.mem.eql(u8, ns_opt.?, nt.ns);
        }

        if (t != 1) return false;
        const ns_opt = _.getPropStr(n, "namespaceURI");
        const ns_empty = (ns_opt == null) || (ns_opt.?.len == 0);
        if (nt.kind == .nt_any) {
            if (!nt.has_ns) return true;
            return !ns_empty && std.mem.eql(u8, ns_opt.?, nt.ns);
        }
        const el_name = _.getPropStr(n, "localName") orelse _.getPropStr(n, "tagName") orelse "";
        if (_.isHtmlDocumentNode(n)) {
            if (ns_empty || std.mem.eql(u8, ns_opt.?, "http://www.w3.org/1999/xhtml")) {
                const name_eq = std.mem.eql(u8, asciiLowercase(_.alloc, el_name), asciiLowercase(_.alloc, nt.local));
                const ns_eq = (!nt.has_ns) || std.mem.eql(u8, nt.ns, "http://www.w3.org/1999/xhtml");
                return name_eq && ns_eq;
            }
            return std.mem.eql(u8, el_name, nt.local) && nt.has_ns && !ns_empty && std.mem.eql(u8, ns_opt.?, nt.ns);
        }
        if (!std.mem.eql(u8, el_name, nt.local)) return false;
        if (!nt.has_ns) return ns_empty;
        return !ns_empty && std.mem.eql(u8, ns_opt.?, nt.ns);
    }

    fn stringValue(*_, n: JSValue): []const u8 {
        const t = getNodeType(_.ctx, n);
        if (t == 1 || t == 11) {
            return _.getPropStr(n, "textContent") orelse "";
        }
        if (t == 9) {
            let buf: std.ArrayListUnmanaged(u8) = .empty;
            let c = _.firstChild(n);
            while (jsIsObj(c)) {
                const ct = getNodeType(_.ctx, c);
                if (ct == 1 || ct == 3 || ct == 4) {
                    if (tc := _.getPropStr(c, "textContent")) {
                        * = buf.appendSlice(_.alloc, tc) catch {};
                    }
                }
                c = _.nextSibling(c);
            }
            return buf.items;
        }
        if (t == 2) {
            return _.getPropStr(n, "value") orelse "";
        }
        return _.getPropStr(n, "nodeValue") orelse
            _.getPropStr(n, "data") orelse
            _.getPropStr(n, "textContent") orelse "";
    }
}

// ---- XPath Values & Conversions ----

enum XValKind {
    xv_num,
    xv_bool,
    xv_str,
    xv_nodeset,
}

struct XVal {
    kind: XValKind,
    num: f64 = 0.0,
    b: bool = false,
    str: []const u8 = "",
    nodes: []JSValue = [],
}

fn xvalNum(v: f64): XVal {
    return XVal{ kind: .xv_num, num: v };
}

fn xvalBool(v: bool): XVal {
    return XVal{ kind: .xv_bool, b: v };
}

fn xvalStr(sv: []const u8): XVal {
    return XVal{ kind: .xv_str, str: sv };
}

fn xvalNodes(nv: []JSValue): XVal {
    return XVal{ kind: .xv_nodeset, nodes: nv };
}

fn stringToNumber(s: []const u8): f64 {
    let start: usize = 0;
    while (start < s.len && isXPathSpace(s[start])) : (start += 1) {}
    let end = s.len;
    while (end > start && isXPathSpace(s[end - 1])) : (end -= 1) {}
    if (start == end) return std.math.nan(f64);
    const t = s[start..end];
    let idx: usize = 0;
    if (t[idx] == '-') {
        idx += 1;
        if (idx >= t.len) return std.math.nan(f64);
    }
    let has_digits = false;
    while (idx < t.len && isAsciiDigit(t[idx])) : (idx += 1) {
        has_digits = true;
    }
    if (idx < t.len && t[idx] == '.') {
        idx += 1;
        while (idx < t.len && isAsciiDigit(t[idx])) : (idx += 1) {
            has_digits = true;
        }
    }
    if (!has_digits || idx != t.len) return std.math.nan(f64);
    return std.fmt.parseFloat(f64, t) catch std.math.nan(f64);
}

fn numberToString(ev: *EvalContext, x: f64): []const u8 {
    if (std.math.isNan(x)) return "NaN";
    if (std.math.isPositiveInf(x)) return "Infinity";
    if (std.math.isNegativeInf(x)) return "-Infinity";
    if (x == 0.0) return "0";
    const s = std.fmt.allocPrint(ev.alloc, "{d}", .{x}) catch return "0";
    // Check if scientific notation appeared
    const e_pos = std.mem.indexOfScalar(u8, s, 'e') orelse std.mem.indexOfScalar(u8, s, 'E');
    if (e_pos == null) return s;
    const ep = e_pos.?;
    const mant = s[0..ep];
    const exp_str = s[ep + 1 ..];
    const exp_val = std.fmt.parseInt(i32, exp_str, 10) catch return s;
    const neg = mant.len > 0 && mant[0] == '-';
    const mant_unsigned = if (neg) mant[1..] else mant;
    let digits: std.ArrayListUnmanaged(u8) = .empty;
    let int_len: i32 = 0;
    let seen_dot = false;
    for (ch of mant_unsigned) {
        if (ch == '.') {
            seen_dot = true;
        } else {
            if (!seen_dot) int_len += 1;
            * = digits.append(ev.alloc, ch) catch {};
        }
    }
    const exp = exp_val + int_len;
    let out: std.ArrayListUnmanaged(u8) = .empty;
    if (neg) * = out.append(ev.alloc, '-') catch {};
    if (exp <= 0) {
        * = out.appendSlice(ev.alloc, "0.") catch {};
        let z: i32 = 0;
        while (z < -exp) : (z += 1) * = out.append(ev.alloc, '0') catch {};
        * = out.appendSlice(ev.alloc, digits.items) catch {};
    } else if (@as(usize, @intCast(exp)) >= digits.items.len) {
        * = out.appendSlice(ev.alloc, digits.items) catch {};
        let z: usize = @as(usize, @intCast(exp)) - digits.items.len;
        while (z > 0) : (z -= 1) * = out.append(ev.alloc, '0') catch {};
    } else {
        const split_at: usize = @intCast(exp);
        * = out.appendSlice(ev.alloc, digits.items[0..split_at]) catch {};
        * = out.append(ev.alloc, '.') catch {};
        * = out.appendSlice(ev.alloc, digits.items[split_at..]) catch {};
    }
    return out.items;
}

fn toBoolean(v: XVal): bool {
    if (v.kind == .xv_nodeset) return v.nodes.len > 0;
    if (v.kind == .xv_num) return v.num != 0.0 && !std.math.isNan(v.num);
    if (v.kind == .xv_str) return v.str.len > 0;
    return v.b;
}

fn toStringValue(ev: *EvalContext, v: XVal): []const u8 {
    if (v.kind == .xv_nodeset) {
        if (v.nodes.len == 0) return "";
        return ev.stringValue(v.nodes[0]);
    }
    if (v.kind == .xv_num) return numberToString(ev, v.num);
    if (v.kind == .xv_bool) return if (v.b) "true" else "false";
    const s = v.str;
    return s;
}

fn toNumber(ev: *EvalContext, v: XVal): f64 {
    if (v.kind == .xv_nodeset) return stringToNumber(toStringValue(ev, v));
    if (v.kind == .xv_str) return stringToNumber(v.str);
    if (v.kind == .xv_bool) return if (v.b) 1.0 else 0.0;
    return v.num;
}

fn xpathRound(x: f64): f64 {
    if (!std.math.isFinite(x)) return x;
    if (x < 0.0 && x >= -0.5) return -0.0;
    return @floor(x + 0.5);
}

fn compareAtoms(ev: *EvalContext, op: OpKind, a: XVal, b: XVal): bool {
    if (op == .op_eq || op == .op_ne) {
        let eq = false;
        if (a.kind == .xv_bool || b.kind == .xv_bool) {
            eq = toBoolean(a) == toBoolean(b);
        } else if (a.kind == .xv_num || b.kind == .xv_num) {
            eq = toNumber(ev, a) == toNumber(ev, b);
        } else {
            eq = std.mem.eql(u8, toStringValue(ev, a), toStringValue(ev, b));
        }
        return if (op == .op_eq) eq else !eq;
    }
    const x = toNumber(ev, a);
    const y = toNumber(ev, b);
    if (op == .op_lt) return x < y;
    if (op == .op_le) return x <= y;
    if (op == .op_gt) return x > y;
    return x >= y;
}

fn compareXVal(ev: *EvalContext, op: OpKind, a: XVal, b: XVal): bool {
    if (a.kind == .xv_nodeset && b.kind == .xv_nodeset) {
        let bs = ev.alloc.alloc([]const u8, b.nodes.len) catch return false;
        let i: usize = 0;
        while (i < b.nodes.len) : (i += 1) {
            bs[i] = ev.stringValue(b.nodes[i]);
        }
        for (na of a.nodes) {
            const sa = ev.stringValue(na);
            for (sb of bs) {
                if (compareAtoms(ev, op, xvalStr(sa), xvalStr(sb))) return true;
            }
        }
        return false;
    }
    if (a.kind == .xv_nodeset || b.kind == .xv_nodeset) {
        const a_is_set = a.kind == .xv_nodeset;
        const set_nodes = if (a_is_set) a.nodes else b.nodes;
        const other = if (a_is_set) b else a;
        if (other.kind == .xv_bool) {
            const set_bool = xvalBool(set_nodes.len > 0);
            return if (a_is_set) compareAtoms(ev, op, set_bool, other) else compareAtoms(ev, op, other, set_bool);
        }
        for (n of set_nodes) {
            const sv = ev.stringValue(n);
            const item = if (other.kind == .xv_num) xvalNum(stringToNumber(sv)) else xvalStr(sv);
            if (a_is_set) {
                if (compareAtoms(ev, op, item, other)) return true;
            } else {
                if (compareAtoms(ev, op, other, item)) return true;
            }
        }
        return false;
    }
    return compareAtoms(ev, op, a, b);
}

// ---- Evaluator ----

fn failNotNodeSet(ev: *EvalContext): XVal {
    if (!ev.eval_err) {
        ev.eval_err = true;
        ev.eval_err_type = 1;
        ev.eval_err_msg = "The expression does not evaluate to a node-set.";
    }
    return xvalBool(false);
}

fn filterByPredicates(ev: *EvalContext, nodes: []JSValue, preds: []const *Expr!): []JSValue {
    let cur = nodes;
    for (pred of preds) {
        if (ev.eval_err) return [];
        const size = cur.len;
        let next_list: std.ArrayListUnmanaged(JSValue) = .empty;
        let i: usize = 0;
        while (i < size) : (i += 1) {
            const v = evalExpr(ev, pred, cur[i], i + 1, size);
            if (ev.eval_err) return [];
            const keep = if (v.kind == .xv_num)
                v.num == @as(f64, @floatFromInt(i + 1))
            else
                toBoolean(v);
            if (keep) {
                * = next_list.append(ev.alloc, cur[i]) catch {};
            }
        }
        cur = next_list.items;
    }
    return cur;
}

fn applyStep(ev: *EvalContext, step: Step, contexts: []const JSValue): []JSValue {
    let out: std.ArrayListUnmanaged(JSValue) = .empty;
    for (n of contexts) {
        const raw = ev.axisNodes(step.axis, n);
        let picked: std.ArrayListUnmanaged(JSValue) = .empty;
        for (m of raw) {
            if (ev.matches(step.node_test, step.axis, m)) {
                * = picked.append(ev.alloc, m) catch {};
            }
        }
        const filtered = filterByPredicates(ev, picked.items, step.preds);
        if (ev.eval_err) return [];
        for (fn_node of filtered) {
            * = out.append(ev.alloc, fn_node) catch {};
        }
    }
    if (contexts.len == 1) {
        if (isReverseAxis(step.axis) && out.items.len > 1) {
            std.mem.reverse(JSValue, out.items);
        }
        return out.items;
    }
    return ev.sortNodes(out.items);
}

fn firstOf(ev: *EvalContext, args: []const *Expr!, node: JSValue, pos: usize, size: usize): JSValue {
    if (args.len == 0) return node;
    const v = evalExpr(ev, args[0], node, pos, size);
    if (ev.eval_err) return jsNull();
    if (v.kind != .xv_nodeset) {
        * = failNotNodeSet(ev);
        return jsNull();
    }
    const sorted = ev.sortNodes(v.nodes);
    if (sorted.len == 0) return jsNull();
    return sorted[0];
}

fn localNameOf(ev: *EvalContext, n: JSValue): []const u8 {
    const t = getNodeType(ev.ctx, n);
    if (t == 1 || t == 2) return ev.getPropStr(n, "localName") orelse "";
    if (t == 7) return ev.getPropStr(n, "target") orelse "";
    return "";
}

fn qualifiedNameOf(ev: *EvalContext, n: JSValue): []const u8 {
    const t = getNodeType(ev.ctx, n);
    if (t == 1 || t == 2) {
        const ln = ev.getPropStr(n, "localName") orelse "";
        if (pfx := ev.getPropStr(n, "prefix")) {
            if (pfx.len > 0) {
                return std.fmt.allocPrint(ev.alloc, "{s}:{s}", .{ pfx, ln }) catch ln;
            }
        }
        return ln;
    }
    if (t == 7) return ev.getPropStr(n, "target") orelse "";
    return "";
}

fn splitIdTokens(ev: *EvalContext, s: []const u8, wanted: *std.StringHashMapUnmanaged(u8)) {
    let i: usize = 0;
    while (i < s.len) {
        while (i < s.len && isXPathSpace(s[i])) : (i += 1) {}
        const start = i;
        while (i < s.len && !isXPathSpace(s[i])) : (i += 1) {}
        if (i > start) {
            * = wanted.put(ev.alloc, s[start..i], 1) catch {};
        }
    }
}

fn walkIdLookup(ev: *EvalContext, n: JSValue, wanted: *std.StringHashMapUnmanaged(u8), found: *std.ArrayListUnmanaged(JSValue)) {
    if (wanted.count() == 0) return;
    if (getNodeType(ev.ctx, n) == 1) {
        let id_val = jsNull();
        const ga = jsGetProp(ev.ctx, n, "getAttribute");
        defer JS_FreeValue(ev.ctx, ga);
        if (JS_IsFunction(ev.ctx, ga)) {
            const id_key = jsNewString(ev.ctx, "id");
            defer JS_FreeValue(ev.ctx, id_key);
            let argv: [1]JSValue = [id_key];
            id_val = jsClearException(ev.ctx, unsafe { JS_Call(ev.ctx, ga, n, 1, @ptrCast(&argv[0])) });
        } else {
            id_val = jsGetProp(ev.ctx, n, "id");
        }
        defer JS_FreeValue(ev.ctx, id_val);
        if (!jsIsNull(id_val) && !jsIsUndefined(id_val)) {
            const id_str = jsToSliceDefault(ev.ctx, ev.alloc, id_val);
            if (wanted.contains(id_str)) {
                * = found.append(ev.alloc, n) catch {};
                * = wanted.remove(id_str);
            }
        }
    }
    let k = ev.firstChild(n);
    while (jsIsObj(k) && wanted.count() > 0) {
        walkIdLookup(ev, k, wanted, found);
        k = ev.nextSibling(k);
    }
}

fn decodeCodepoints(alloc: std.mem.Allocator, s: []const u8): []i32 {
    let cps: std.ArrayListUnmanaged(i32) = .empty;
    let i: usize = 0;
    while (i < s.len) {
        let blen: usize = 0;
        const cp = decodeUtf8At(s, i, &blen);
        * = cps.append(alloc, if (cp >= 0) cp else @as(i32, s[i])) catch {};
        i += if (blen > 0) blen else 1;
    }
    return cps.items;
}

fn encodeCodepoint(alloc: std.mem.Allocator, buf: *std.ArrayListUnmanaged(u8), cp: i32) {
    if (cp < 0x80) {
        * = buf.append(alloc, @intCast(cp)) catch {};
    } else if (cp < 0x800) {
        * = buf.append(alloc, @intCast(0xC0 | (cp >> 6))) catch {};
        * = buf.append(alloc, @intCast(0x80 | (cp & 0x3F))) catch {};
    } else if (cp < 0x10000) {
        * = buf.append(alloc, @intCast(0xE0 | (cp >> 12))) catch {};
        * = buf.append(alloc, @intCast(0x80 | ((cp >> 6) & 0x3F))) catch {};
        * = buf.append(alloc, @intCast(0x80 | (cp & 0x3F))) catch {};
    } else {
        * = buf.append(alloc, @intCast(0xF0 | (cp >> 18))) catch {};
        * = buf.append(alloc, @intCast(0x80 | ((cp >> 12) & 0x3F))) catch {};
        * = buf.append(alloc, @intCast(0x80 | ((cp >> 6) & 0x3F))) catch {};
        * = buf.append(alloc, @intCast(0x80 | (cp & 0x3F))) catch {};
    }
}

fn evalArgToBuf(ev: *EvalContext, expr: *const Expr, node: JSValue, pos: usize, size: usize, out_buf: *std.ArrayListUnmanaged(u8)): bool {
    const v = evalExpr(ev, expr, node, pos, size);
    if (ev.eval_err) return false;
    const s = toStringValue(ev, v);
    * = out_buf.appendSlice(std.heap.c_allocator, s) catch {};
    return true;
}

fn evalFn(ev: *EvalContext, fn_id: FnId, args: []const *Expr!, node: JSValue, pos: usize, size: usize): XVal {
    if (fn_id == .fn_last) return xvalNum(@floatFromInt(size));
    if (fn_id == .fn_position) return xvalNum(@floatFromInt(pos));
    if (fn_id == .fn_true) return xvalBool(true);
    if (fn_id == .fn_false) return xvalBool(false);

    if (fn_id == .fn_count) {
        const v = evalExpr(ev, args[0], node, pos, size);
        if (ev.eval_err) return xvalNum(0.0);
        if (v.kind != .xv_nodeset) return failNotNodeSet(ev);
        return xvalNum(@floatFromInt(v.nodes.len));
    }
    if (fn_id == .fn_id) {
        const v = evalExpr(ev, args[0], node, pos, size);
        if (ev.eval_err) return xvalNodes([]);
        let wanted = std.StringHashMapUnmanaged(u8).empty;
        if (v.kind == .xv_nodeset) {
            for (nd of v.nodes) {
                splitIdTokens(ev, ev.stringValue(nd), &wanted);
            }
        } else {
            splitIdTokens(ev, toStringValue(ev, v), &wanted);
        }
        let found: std.ArrayListUnmanaged(JSValue) = .empty;
        if (wanted.count() > 0) {
            walkIdLookup(ev, ev.root, &wanted, &found);
        }
        return xvalNodes(ev.sortNodes(found.items));
    }
    if (fn_id == .fn_local_name) {
        const n = firstOf(ev, args, node, pos, size);
        if (ev.eval_err || !jsIsObj(n)) return xvalStr("");
        return xvalStr(localNameOf(ev, n));
    }
    if (fn_id == .fn_namespace_uri) {
        const n = firstOf(ev, args, node, pos, size);
        if (ev.eval_err || !jsIsObj(n)) return xvalStr("");
        const nt = getNodeType(ev.ctx, n);
        if (nt == 1 || nt == 2) return xvalStr(ev.getPropStr(n, "namespaceURI") orelse "");
        return xvalStr("");
    }
    if (fn_id == .fn_name) {
        const n = firstOf(ev, args, node, pos, size);
        if (ev.eval_err || !jsIsObj(n)) return xvalStr("");
        return xvalStr(qualifiedNameOf(ev, n));
    }
    if (fn_id == .fn_string) {
        if (args.len == 0) return xvalStr(ev.stringValue(node));
        const v = evalExpr(ev, args[0], node, pos, size);
        if (ev.eval_err) return xvalStr("");
        return xvalStr(toStringValue(ev, v));
    }
    if (fn_id == .fn_concat) {
        let buf: std.ArrayListUnmanaged(u8) = .empty;
        for (a of args) {
            const v = evalExpr(ev, a, node, pos, size);
            if (ev.eval_err) return xvalStr("");
            * = buf.appendSlice(ev.alloc, toStringValue(ev, v)) catch {};
        }
        return xvalStr(buf.items);
    }
    if (fn_id == .fn_starts_with) {
        let b0: std.ArrayListUnmanaged(u8) = .empty;
        defer b0.deinit(std.heap.c_allocator);
        if (!evalArgToBuf(ev, args[0], node, pos, size, &b0)) return xvalBool(false);
        let b1: std.ArrayListUnmanaged(u8) = .empty;
        defer b1.deinit(std.heap.c_allocator);
        if (!evalArgToBuf(ev, args[1], node, pos, size, &b1)) return xvalBool(false);
        return xvalBool(std.mem.startsWith(u8, b0.items, b1.items));
    }
    if (fn_id == .fn_contains) {
        let b0: std.ArrayListUnmanaged(u8) = .empty;
        defer b0.deinit(std.heap.c_allocator);
        if (!evalArgToBuf(ev, args[0], node, pos, size, &b0)) return xvalBool(false);
        let b1: std.ArrayListUnmanaged(u8) = .empty;
        defer b1.deinit(std.heap.c_allocator);
        if (!evalArgToBuf(ev, args[1], node, pos, size, &b1)) return xvalBool(false);
        return xvalBool(std.mem.indexOf(u8, b0.items, b1.items) != null);
    }
    if (fn_id == .fn_substring_before) {
        let b0: std.ArrayListUnmanaged(u8) = .empty;
        defer b0.deinit(std.heap.c_allocator);
        if (!evalArgToBuf(ev, args[0], node, pos, size, &b0)) return xvalStr("");
        let b1: std.ArrayListUnmanaged(u8) = .empty;
        defer b1.deinit(std.heap.c_allocator);
        if (!evalArgToBuf(ev, args[1], node, pos, size, &b1)) return xvalStr("");
        if (idx := std.mem.indexOf(u8, b0.items, b1.items)) {
            return xvalStr(ev.alloc.dupe(u8, b0.items[0..idx]) catch "");
        }
        return xvalStr("");
    }
    if (fn_id == .fn_substring_after) {
        let b0: std.ArrayListUnmanaged(u8) = .empty;
        defer b0.deinit(std.heap.c_allocator);
        if (!evalArgToBuf(ev, args[0], node, pos, size, &b0)) return xvalStr("");
        let b1: std.ArrayListUnmanaged(u8) = .empty;
        defer b1.deinit(std.heap.c_allocator);
        if (!evalArgToBuf(ev, args[1], node, pos, size, &b1)) return xvalStr("");
        if (idx := std.mem.indexOf(u8, b0.items, b1.items)) {
            return xvalStr(ev.alloc.dupe(u8, b0.items[idx + b1.items.len ..]) catch "");
        }
        return xvalStr("");
    }
    if (fn_id == .fn_substring) {
        let b0: std.ArrayListUnmanaged(u8) = .empty;
        defer b0.deinit(std.heap.c_allocator);
        if (!evalArgToBuf(ev, args[0], node, pos, size, &b0)) return xvalStr("");
        const start = xpathRound(toNumber(ev, evalExpr(ev, args[1], node, pos, size)));
        if (ev.eval_err) return xvalStr("");
        let end = std.math.inf(f64);
        if (args.len > 2) {
            end = start + xpathRound(toNumber(ev, evalExpr(ev, args[2], node, pos, size)));
            if (ev.eval_err) return xvalStr("");
        }
        const cps = decodeCodepoints(ev.alloc, b0.items);
        let buf: std.ArrayListUnmanaged(u8) = .empty;
        let idx: usize = 0;
        while (idx < cps.len) : (idx += 1) {
            const p1: f64 = @floatFromInt(idx + 1);
            if (p1 >= start && p1 < end) {
                encodeCodepoint(ev.alloc, &buf, cps[idx]);
            }
        }
        return xvalStr(buf.items);
    }
    if (fn_id == .fn_string_length) {
        const s = if (args.len > 0)
            toStringValue(ev, evalExpr(ev, args[0], node, pos, size))
        else
            ev.stringValue(node);
        if (ev.eval_err) return xvalNum(0.0);
        const cps = decodeCodepoints(ev.alloc, s);
        return xvalNum(@floatFromInt(cps.len));
    }
    if (fn_id == .fn_normalize_space) {
        const s = if (args.len > 0)
            toStringValue(ev, evalExpr(ev, args[0], node, pos, size))
        else
            ev.stringValue(node);
        if (ev.eval_err) return xvalStr("");
        let buf: std.ArrayListUnmanaged(u8) = .empty;
        let in_space = true;
        for (ch of s) {
            if (isXPathSpace(ch)) {
                if (!in_space) {
                    * = buf.append(ev.alloc, ' ') catch {};
                    in_space = true;
                }
            } else {
                * = buf.append(ev.alloc, ch) catch {};
                in_space = false;
            }
        }
        if (buf.items.len > 0 && buf.items[buf.items.len - 1] == ' ') {
            * = buf.pop();
        }
        return xvalStr(buf.items);
    }
    if (fn_id == .fn_translate) {
        let b0: std.ArrayListUnmanaged(u8) = .empty;
        defer b0.deinit(std.heap.c_allocator);
        if (!evalArgToBuf(ev, args[0], node, pos, size, &b0)) return xvalStr("");
        let b1: std.ArrayListUnmanaged(u8) = .empty;
        defer b1.deinit(std.heap.c_allocator);
        if (!evalArgToBuf(ev, args[1], node, pos, size, &b1)) return xvalStr("");
        let b2: std.ArrayListUnmanaged(u8) = .empty;
        defer b2.deinit(std.heap.c_allocator);
        if (!evalArgToBuf(ev, args[2], node, pos, size, &b2)) return xvalStr("");
        const src_cps = decodeCodepoints(ev.alloc, b0.items);
        const from_cps = decodeCodepoints(ev.alloc, b1.items);
        const to_cps = decodeCodepoints(ev.alloc, b2.items);
        let buf: std.ArrayListUnmanaged(u8) = .empty;
        for (ch of src_cps) {
            let found_idx: usize? = null;
            let j: usize = 0;
            while (j < from_cps.len) : (j += 1) {
                if (from_cps[j] == ch) {
                    found_idx = j;
                    break;
                }
            }
            if (fi := found_idx) {
                if (fi < to_cps.len) {
                    encodeCodepoint(ev.alloc, &buf, to_cps[fi]);
                }
            } else {
                encodeCodepoint(ev.alloc, &buf, ch);
            }
        }
        return xvalStr(buf.items);
    }
    if (fn_id == .fn_boolean) {
        const v = evalExpr(ev, args[0], node, pos, size);
        if (ev.eval_err) return xvalBool(false);
        return xvalBool(toBoolean(v));
    }
    if (fn_id == .fn_not) {
        const v = evalExpr(ev, args[0], node, pos, size);
        if (ev.eval_err) return xvalBool(false);
        return xvalBool(!toBoolean(v));
    }
    if (fn_id == .fn_lang) {
        let want_buf: std.ArrayListUnmanaged(u8) = .empty;
        defer want_buf.deinit(std.heap.c_allocator);
        if (!evalArgToBuf(ev, args[0], node, pos, size, &want_buf)) return xvalBool(false);
        const want = asciiLowercase(ev.alloc, want_buf.items);
        let n = if (ev.isAttr(node)) ev.getPropObj(node, "ownerElement") else node;
        while (jsIsObj(n)) {
            if (getNodeType(ev.ctx, n) == 1) {
                let lang_buf: std.ArrayListUnmanaged(u8) = .empty;
                defer lang_buf.deinit(std.heap.c_allocator);
                let has_lang = false;
                const hans = jsGetProp(ev.ctx, n, "hasAttributeNS");
                defer JS_FreeValue(ev.ctx, hans);
                const gans = jsGetProp(ev.ctx, n, "getAttributeNS");
                defer JS_FreeValue(ev.ctx, gans);
                if (JS_IsFunction(ev.ctx, hans) && JS_IsFunction(ev.ctx, gans)) {
                    const xml_ns = jsNewString(ev.ctx, "http://www.w3.org/XML/1998/namespace");
                    const lang_s = jsNewString(ev.ctx, "lang");
                    defer JS_FreeValue(ev.ctx, xml_ns);
                    defer JS_FreeValue(ev.ctx, lang_s);
                    let argv: [2]JSValue = [xml_ns, lang_s];
                    const has_v = jsClearException(ev.ctx, unsafe { JS_Call(ev.ctx, hans, n, 2, @ptrCast(&argv[0])) });
                    const has_b = has_v.tag == JS_TAG_BOOL && has_v.u.uint64 != 0;
                    JS_FreeValue(ev.ctx, has_v);
                    if (has_b) {
                        const lv = jsClearException(ev.ctx, unsafe { JS_Call(ev.ctx, gans, n, 2, @ptrCast(&argv[0])) });
                        defer JS_FreeValue(ev.ctx, lv);
                        * = lang_buf.appendSlice(std.heap.c_allocator, jsToSliceDefault(ev.ctx, ev.alloc, lv)) catch {};
                        has_lang = true;
                    }
                }
                if (!has_lang) {
                    const ha = jsGetProp(ev.ctx, n, "hasAttribute");
                    defer JS_FreeValue(ev.ctx, ha);
                    const ga = jsGetProp(ev.ctx, n, "getAttribute");
                    defer JS_FreeValue(ev.ctx, ga);
                    if (JS_IsFunction(ev.ctx, ha) && JS_IsFunction(ev.ctx, ga)) {
                        const xl_s = jsNewString(ev.ctx, "xml:lang");
                        defer JS_FreeValue(ev.ctx, xl_s);
                        let argv: [1]JSValue = [xl_s];
                        const has_v = jsClearException(ev.ctx, unsafe { JS_Call(ev.ctx, ha, n, 1, @ptrCast(&argv[0])) });
                        const has_b = has_v.tag == JS_TAG_BOOL && has_v.u.uint64 != 0;
                        JS_FreeValue(ev.ctx, has_v);
                        if (has_b) {
                            const lv = jsClearException(ev.ctx, unsafe { JS_Call(ev.ctx, ga, n, 1, @ptrCast(&argv[0])) });
                            defer JS_FreeValue(ev.ctx, lv);
                            * = lang_buf.appendSlice(std.heap.c_allocator, jsToSliceDefault(ev.ctx, ev.alloc, lv)) catch {};
                            has_lang = true;
                        }
                    } else if (JS_IsFunction(ev.ctx, ga)) {
                        const xl_s = jsNewString(ev.ctx, "xml:lang");
                        defer JS_FreeValue(ev.ctx, xl_s);
                        let argv: [1]JSValue = [xl_s];
                        const lv = jsClearException(ev.ctx, unsafe { JS_Call(ev.ctx, ga, n, 1, @ptrCast(&argv[0])) });
                        defer JS_FreeValue(ev.ctx, lv);
                        if (!jsIsNull(lv) && !jsIsUndefined(lv)) {
                            const ls = jsToSliceDefault(ev.ctx, ev.alloc, lv);
                            if (ls.len > 0) {
                                * = lang_buf.appendSlice(std.heap.c_allocator, ls) catch {};
                                has_lang = true;
                            }
                        }
                    }
                }
                if (has_lang) {
                    const l = asciiLowercase(ev.alloc, lang_buf.items);
                    if (std.mem.eql(u8, l, want)) return xvalBool(true);
                    if (l.len > want.len && std.mem.startsWith(u8, l, want) && l[want.len] == '-') return xvalBool(true);
                    return xvalBool(false);
                }
            }
            n = ev.parentOf(n);
        }
        return xvalBool(false);
    }
    if (fn_id == .fn_number) {
        if (args.len == 0) return xvalNum(stringToNumber(ev.stringValue(node)));
        const v = evalExpr(ev, args[0], node, pos, size);
        if (ev.eval_err) return xvalNum(0.0);
        return xvalNum(toNumber(ev, v));
    }
    if (fn_id == .fn_sum) {
        const v = evalExpr(ev, args[0], node, pos, size);
        if (ev.eval_err) return xvalNum(0.0);
        if (v.kind != .xv_nodeset) return failNotNodeSet(ev);
        let sum: f64 = 0.0;
        for (nd of v.nodes) {
            sum += stringToNumber(ev.stringValue(nd));
        }
        return xvalNum(sum);
    }
    if (fn_id == .fn_floor) {
        const d = toNumber(ev, evalExpr(ev, args[0], node, pos, size));
        if (ev.eval_err) return xvalNum(0.0);
        return xvalNum(@floor(d));
    }
    if (fn_id == .fn_ceiling) {
        const d = toNumber(ev, evalExpr(ev, args[0], node, pos, size));
        if (ev.eval_err) return xvalNum(0.0);
        return xvalNum(@ceil(d));
    }
    if (fn_id == .fn_round) {
        const d = toNumber(ev, evalExpr(ev, args[0], node, pos, size));
        if (ev.eval_err) return xvalNum(0.0);
        return xvalNum(xpathRound(d));
    }
    return xvalBool(false);
}

fn evalExpr(ev: *EvalContext, e: *const Expr, node: JSValue, pos: usize, size: usize): XVal {
    if (ev.eval_err) return xvalBool(false);
    if (e.kind == .ex_num) return xvalNum(e.num_val);
    if (e.kind == .ex_str) return xvalStr(e.str_val);
    if (e.kind == .ex_fn) return evalFn(ev, e.fn_id, e.args, node, pos, size);
    if (e.kind == .ex_neg) {
        const v = evalExpr(ev, e.left.?, node, pos, size);
        if (ev.eval_err) return xvalNum(0.0);
        return xvalNum(-toNumber(ev, v));
    }
    if (e.kind == .ex_bin) {
        if (e.op == .op_or) {
            const lv = evalExpr(ev, e.left.?, node, pos, size);
            if (ev.eval_err) return xvalBool(false);
            if (toBoolean(lv)) return xvalBool(true);
            const rv = evalExpr(ev, e.right.?, node, pos, size);
            if (ev.eval_err) return xvalBool(false);
            return xvalBool(toBoolean(rv));
        }
        if (e.op == .op_and) {
            const lv = evalExpr(ev, e.left.?, node, pos, size);
            if (ev.eval_err) return xvalBool(false);
            if (!toBoolean(lv)) return xvalBool(false);
            const rv = evalExpr(ev, e.right.?, node, pos, size);
            if (ev.eval_err) return xvalBool(false);
            return xvalBool(toBoolean(rv));
        }
        const lv = evalExpr(ev, e.left.?, node, pos, size);
        if (ev.eval_err) return xvalBool(false);
        const rv = evalExpr(ev, e.right.?, node, pos, size);
        if (ev.eval_err) return xvalBool(false);

        if (e.op == .op_union) {
            if (lv.kind != .xv_nodeset || rv.kind != .xv_nodeset) return failNotNodeSet(ev);
            let combined: std.ArrayListUnmanaged(JSValue) = .empty;
            for (n of lv.nodes) * = combined.append(ev.alloc, n) catch {};
            for (n of rv.nodes) * = combined.append(ev.alloc, n) catch {};
            return xvalNodes(ev.sortNodes(combined.items));
        }
        if (e.op == .op_eq || e.op == .op_ne || e.op == .op_lt ||
            e.op == .op_le || e.op == .op_gt || e.op == .op_ge)
        {
            return xvalBool(compareXVal(ev, e.op, lv, rv));
        }
        const x = toNumber(ev, lv);
        const y = toNumber(ev, rv);
        if (e.op == .op_add) return xvalNum(x + y);
        if (e.op == .op_sub) return xvalNum(x - y);
        if (e.op == .op_mul) return xvalNum(x * y);
        if (e.op == .op_div) return xvalNum(x / y);
        return xvalNum(@mod(x, y));
    }
    if (e.kind == .ex_filter) {
        const lv = evalExpr(ev, e.left.?, node, pos, size);
        if (ev.eval_err) return xvalNodes([]);
        if (lv.kind != .xv_nodeset) return failNotNodeSet(ev);
        const sorted = ev.sortNodes(lv.nodes);
        return xvalNodes(filterByPredicates(ev, sorted, e.preds));
    }
    if (e.kind == .ex_path) {
        let nodes: []JSValue = [];
        if (e.path_start == .ps_root) {
            let arr = ev.alloc.alloc(JSValue, 1) catch return xvalNodes([]);
            arr[0] = ev.root;
            nodes = arr;
        } else if (e.path_start == .ps_context) {
            let arr = ev.alloc.alloc(JSValue, 1) catch return xvalNodes([]);
            arr[0] = node;
            nodes = arr;
        } else {
            const lv = evalExpr(ev, e.left.?, node, pos, size);
            if (ev.eval_err) return xvalNodes([]);
            if (lv.kind != .xv_nodeset) return failNotNodeSet(ev);
            nodes = ev.sortNodes(lv.nodes);
        }
        for (st of e.steps) {
            nodes = applyStep(ev, st, nodes);
            if (ev.eval_err) return xvalNodes([]);
        }
        return xvalNodes(nodes);
    }
    return xvalBool(false);
}

// ---- QuickJS Objects: XPathResult, XPathExpression, XPathEvaluator ----

struct XPathResultData {
    result_type: u32,
    num_val: f64,
    bool_val: bool,
    str_val: []u8,
    nodes: std.ArrayListUnmanaged(JSValue),
    seq: i64,
    cursor: usize,
}

struct XPathExpressionData {
    ast_arena: std.heap.ArenaAllocator,
    root_expr: *Expr!,
}

struct XPathEvaluatorData {
    dummy: u8,
}

fn freeXPathResultPayload(rt: *JSRuntime, data: *XPathResultData) {
    if (data.str_val.len > 0) {
        std.heap.c_allocator.free(data.str_val);
        data.str_val = [];
    }
    for (n of data.nodes.items) {
        JS_FreeValueRT(rt, n);
    }
    data.nodes.clearRetainingCapacity();
}

@c fn qjs_xr_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_xpath_result_class_id)) {
        const data = unsafe { @as(*XPathResultData, @ptrCast(ptr)) };
        freeXPathResultPayload(rt, data);
        data.nodes.deinit(std.heap.c_allocator);
        std.heap.c_allocator.destroy(data);
    }
}

@c fn qjs_xr_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_xpath_result_class_id)) {
        const data = unsafe { @as(*XPathResultData, @ptrCast(ptr)) };
        for (n of data.nodes.items) {
            JS_MarkValue(rt, n, mark_func);
        }
    }
}

@c fn qjs_xe_finalizer(_: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_xpath_expression_class_id)) {
        const data = unsafe { @as(*XPathExpressionData, @ptrCast(ptr)) };
        data.ast_arena.deinit();
        std.heap.c_allocator.destroy(data);
    }
}

@c fn qjs_xev_finalizer(_: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_xpath_evaluator_class_id)) {
        const data = unsafe { @as(*XPathEvaluatorData, @ptrCast(ptr)) };
        std.heap.c_allocator.destroy(data);
    }
}

fn checkXPathResult(ctx: *JSContext, this_val: JSValue): (*XPathResultData)? {
    const ptr = webidlCheckBrand(ctx, this_val, g_xpath_result_class_id) orelse return null;
    return unsafe { @as(*XPathResultData, @ptrCast(ptr)) };
}

fn checkXPathExpression(ctx: *JSContext, this_val: JSValue): (*XPathExpressionData)? {
    const ptr = webidlCheckBrand(ctx, this_val, g_xpath_expression_class_id) orelse return null;
    return unsafe { @as(*XPathExpressionData, @ptrCast(ptr)) };
}

@c fn qjs_xr_ctor(ctx: *JSContext, _: JSValue, _: i32, _: [*]const JSValue!): JSValue {
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_xe_ctor(ctx: *JSContext, _: JSValue, _: i32, _: [*]const JSValue!): JSValue {
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_xev_ctor(ctx: *JSContext, new_target: JSValue, _: i32, _: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'XPathEvaluator': Please use the 'new' operator.");
    }
    let data = std.heap.c_allocator.create(XPathEvaluatorData) catch {
        return webidlThrowTypeError(ctx, "Out of memory");
    };
    data.* = XPathEvaluatorData{ dummy: 0 };
    const obj = JS_NewObjectClass(ctx, g_xpath_evaluator_class_id);
    if (jsIsException(obj)) {
        std.heap.c_allocator.destroy(data);
        return obj;
    }
    JS_SetOpaque(obj, data);
    return obj;
}

// ---- XPathResult Getters & Methods ----

@c fn qjs_xr_get_result_type(ctx: *JSContext, this_val: JSValue, _: i32, _: [*]const JSValue!): JSValue {
    const data = checkXPathResult(ctx, this_val) orelse return jsException();
    return jsInt(@intCast(data.result_type));
}

@c fn qjs_xr_get_number_value(ctx: *JSContext, this_val: JSValue, _: i32, _: [*]const JSValue!): JSValue {
    const data = checkXPathResult(ctx, this_val) orelse return jsException();
    if (data.result_type != XPATH_NUMBER_TYPE) {
        if (isBoaLenient(ctx)) return jsUndefined();
        return webidlThrowTypeError(ctx, "The result type is not a number.");
    }
    return jsFloat(data.num_val);
}

@c fn qjs_xr_get_string_value(ctx: *JSContext, this_val: JSValue, _: i32, _: [*]const JSValue!): JSValue {
    const data = checkXPathResult(ctx, this_val) orelse return jsException();
    if (data.result_type != XPATH_STRING_TYPE) {
        if (isBoaLenient(ctx)) return jsUndefined();
        return webidlThrowTypeError(ctx, "The result type is not a string.");
    }
    return jsNewString(ctx, data.str_val);
}

@c fn qjs_xr_get_boolean_value(ctx: *JSContext, this_val: JSValue, _: i32, _: [*]const JSValue!): JSValue {
    const data = checkXPathResult(ctx, this_val) orelse return jsException();
    if (data.result_type != XPATH_BOOLEAN_TYPE) {
        if (isBoaLenient(ctx)) return jsUndefined();
        return webidlThrowTypeError(ctx, "The result type is not a boolean.");
    }
    return jsBool(data.bool_val);
}

@c fn qjs_xr_get_single_node_value(ctx: *JSContext, this_val: JSValue, _: i32, _: [*]const JSValue!): JSValue {
    const data = checkXPathResult(ctx, this_val) orelse return jsException();
    if (data.result_type != XPATH_ANY_UNORDERED_NODE_TYPE &&
        data.result_type != XPATH_FIRST_ORDERED_NODE_TYPE)
    {
        if (isBoaLenient(ctx)) return jsUndefined();
        return webidlThrowTypeError(ctx, "The result type is not a single node.");
    }
    if (data.nodes.items.len == 0) return jsNull();
    return upgradeElement(ctx, JS_DupValue(ctx, data.nodes.items[0]));
}

@c fn qjs_xr_get_invalid_iterator_state(ctx: *JSContext, this_val: JSValue, _: i32, _: [*]const JSValue!): JSValue {
    const data = checkXPathResult(ctx, this_val) orelse return jsException();
    const is_iter = data.result_type == XPATH_UNORDERED_NODE_ITERATOR_TYPE ||
        data.result_type == XPATH_ORDERED_NODE_ITERATOR_TYPE;
    if (!is_iter) return jsBool(false);
    return jsBool(getTreeSeq(ctx) != data.seq);
}

@c fn qjs_xr_get_snapshot_length(ctx: *JSContext, this_val: JSValue, _: i32, _: [*]const JSValue!): JSValue {
    const data = checkXPathResult(ctx, this_val) orelse return jsException();
    if (data.result_type != XPATH_UNORDERED_NODE_SNAPSHOT_TYPE &&
        data.result_type != XPATH_ORDERED_NODE_SNAPSHOT_TYPE)
    {
        if (isBoaLenient(ctx)) return jsUndefined();
        return webidlThrowTypeError(ctx, "The result type is not a snapshot.");
    }
    return jsInt(@intCast(data.nodes.items.len));
}

@c fn qjs_xr_iterate_next(ctx: *JSContext, this_val: JSValue, _: i32, _: [*]const JSValue!): JSValue {
    const data = checkXPathResult(ctx, this_val) orelse return jsException();
    if (data.result_type != XPATH_UNORDERED_NODE_ITERATOR_TYPE &&
        data.result_type != XPATH_ORDERED_NODE_ITERATOR_TYPE)
    {
        return webidlThrowTypeError(ctx, "The result type is not an iterator.");
    }
    if (getTreeSeq(ctx) != data.seq) {
        return webidlThrowDOMException(ctx, "The document has mutated since the result was returned.", "InvalidStateError");
    }
    if (data.cursor >= data.nodes.items.len) return jsNull();
    const n = data.nodes.items[data.cursor];
    data.cursor += 1;
    return upgradeElement(ctx, JS_DupValue(ctx, n));
}

@c fn qjs_xr_snapshot_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const data = checkXPathResult(ctx, this_val) orelse return jsException();
    if (data.result_type != XPATH_UNORDERED_NODE_SNAPSHOT_TYPE &&
        data.result_type != XPATH_ORDERED_NODE_SNAPSHOT_TYPE)
    {
        return webidlThrowTypeError(ctx, "The result type is not a snapshot.");
    }
    const idx_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let d: f64 = 0.0;
    if (JS_ToFloat64(ctx, &d, idx_val) < 0) return jsException();
    if (!std.math.isFinite(d) || d < 0.0) return jsNull();
    const trunc = @trunc(d);
    if (trunc >= @as(f64, @floatFromInt(data.nodes.items.len))) return jsNull();
    const idx: usize = @intFromFloat(trunc);
    return upgradeElement(ctx, JS_DupValue(ctx, data.nodes.items[idx]));
}

// ---- Result Conversion & Creation ----

fn toXPathResultType(ctx: *JSContext, val: JSValue, out_type: *u32): bool {
    if (jsIsUndefined(val)) {
        out_type.* = 0;
        return true;
    }
    if (val.tag == JS_TAG_BIG_INT) {
        * = webidlThrowTypeError(ctx, "Cannot convert a BigInt value to a number");
        return false;
    }
    let d: f64 = 0.0;
    if (JS_ToFloat64(ctx, &d, val) < 0) return false;
    if (!std.math.isFinite(d) || d == 0.0) {
        out_type.* = 0;
        return true;
    }
    const trunc = @trunc(d);
    const mod_val = @mod(trunc, 65536.0);
    const wrapped = if (mod_val < 0.0) mod_val + 65536.0 else mod_val;
    out_type.* = @intFromFloat(wrapped);
    return true;
}

fn checkReusableResult(ctx: *JSContext, val: JSValue): (*XPathResultData)? {
    if (jsIsNull(val) || jsIsUndefined(val)) return null;
    if (!jsIsObj(val)) {
        * = webidlThrowTypeError(ctx, "The result is not an XPathResult.");
        return null;
    }
    if (ptr := JS_GetOpaque(val, g_xpath_result_class_id)) {
        return unsafe { @as(*XPathResultData, @ptrCast(ptr)) };
    }
    * = webidlThrowTypeError(ctx, "The result is not an XPathResult.");
    return null;
}

fn makeResult(ctx: *JSContext, ev: *EvalContext, val: XVal, req_type: u32, reuse_val: JSValue): JSValue {
    let t = req_type;
    if (t == XPATH_ANY_TYPE) {
        if (val.kind == .xv_nodeset) t = XPATH_UNORDERED_NODE_ITERATOR_TYPE
        else if (val.kind == .xv_num) t = XPATH_NUMBER_TYPE
        else if (val.kind == .xv_str) t = XPATH_STRING_TYPE
        else t = XPATH_BOOLEAN_TYPE;
    }
    if (t > XPATH_FIRST_ORDERED_NODE_TYPE) {
        return webidlThrowDOMException(ctx, "The result type is not supported.", "NotSupportedError");
    }

    let num_val: f64 = 0.0;
    let bool_val = false;
    let str_slice: []u8 = [];
    let is_nodeset = false;

    if (t == XPATH_NUMBER_TYPE) {
        num_val = toNumber(ev, val);
    } else if (t == XPATH_STRING_TYPE) {
        const sv = toStringValue(ev, val);
        str_slice = std.heap.c_allocator.dupe(u8, sv) catch [];
    } else if (t == XPATH_BOOLEAN_TYPE) {
        bool_val = toBoolean(val);
    } else {
        if (val.kind != .xv_nodeset) {
            return webidlThrowTypeError(ctx, "The result is not a node set, and therefore cannot be converted to the desired type.");
        }
        is_nodeset = true;
    }

    const seq = getTreeSeq(ctx);
    if (reuse := checkReusableResult(ctx, reuse_val)) {
        freeXPathResultPayload(JS_GetRuntime(ctx), reuse);
        reuse.result_type = t;
        reuse.num_val = num_val;
        reuse.bool_val = bool_val;
        reuse.str_val = str_slice;
        reuse.seq = seq;
        reuse.cursor = 0;
        if (is_nodeset) {
            for (n of val.nodes) {
                * = reuse.nodes.append(std.heap.c_allocator, JS_DupValue(ctx, n)) catch {};
            }
        }
        return JS_DupValue(ctx, reuse_val);
    }

    let data = std.heap.c_allocator.create(XPathResultData) catch {
        if (str_slice.len > 0) std.heap.c_allocator.free(str_slice);
        return webidlThrowTypeError(ctx, "Out of memory");
    };
    data.* = XPathResultData{
        result_type: t,
        num_val: num_val,
        bool_val: bool_val,
        str_val: str_slice,
        nodes: .empty,
        seq: seq,
        cursor: 0,
    };
    if (is_nodeset) {
        for (n of val.nodes) {
            * = data.nodes.append(std.heap.c_allocator, JS_DupValue(ctx, n)) catch {};
        }
    }
    const obj = JS_NewObjectClass(ctx, g_xpath_result_class_id);
    if (jsIsException(obj)) {
        freeXPathResultPayload(JS_GetRuntime(ctx), data);
        data.nodes.deinit(std.heap.c_allocator);
        std.heap.c_allocator.destroy(data);
        return obj;
    }
    JS_SetOpaque(obj, data);
    return obj;
}

fn JS_GetRuntime(_: *JSContext): *JSRuntime {
    return g_xpath_rt.?;
}

let g_xpath_rt: (*JSRuntime)? = null;

// ---- XPathExpression & XPathEvaluator Implementation ----

fn compileExpression(ctx: *JSContext, expr_val: JSValue, resolver: JSValue): JSValue {
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, expr_val, 0);
    if (cstr == null) return jsException();
    defer JS_FreeCString(ctx, cstr);
    const raw_src = unsafe { cstr.?[0..len] };

    let data = std.heap.c_allocator.create(XPathExpressionData) catch {
        return webidlThrowTypeError(ctx, "Out of memory");
    };
    data.* = XPathExpressionData{
        ast_arena: std.heap.ArenaAllocator.init(std.heap.c_allocator),
        root_expr: undefined,
    };
    const alloc = data.ast_arena.allocator();
    const src = alloc.dupe(u8, raw_src) catch {
        data.ast_arena.deinit();
        std.heap.c_allocator.destroy(data);
        return webidlThrowTypeError(ctx, "Out of memory");
    };

    const toks = lexXPath(alloc, src) orelse {
        data.ast_arena.deinit();
        std.heap.c_allocator.destroy(data);
        return webidlThrowDOMException(ctx, "The expression is not a legal expression.", "SyntaxError");
    };

    let parser = Parser{
        alloc: alloc,
        ctx: ctx,
        resolver: resolver,
        toks: toks,
    };
    const root_expr = parser.parse() orelse {
        const ek = parser.err_kind;
        data.ast_arena.deinit();
        std.heap.c_allocator.destroy(data);
        if (ek == .namespace_error) {
            return webidlThrowDOMException(ctx, "The expression contains an unresolvable namespace prefix.", "NamespaceError");
        }
        return webidlThrowDOMException(ctx, "The expression is not a legal expression.", "SyntaxError");
    };
    data.root_expr = root_expr;

    const obj = JS_NewObjectClass(ctx, g_xpath_expression_class_id);
    if (jsIsException(obj)) {
        data.ast_arena.deinit();
        std.heap.c_allocator.destroy(data);
        return obj;
    }
    JS_SetOpaque(obj, data);
    return obj;
}

fn evaluateCompiledExpr(ctx: *JSContext, data: *XPathExpressionData, context_node: JSValue, type_val: JSValue, reuse_val: JSValue): JSValue {
    if (!isNodeObj(ctx, context_node)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'evaluate' on 'XPathExpression': parameter 1 is not of type 'Node'.");
    }
    if (!jsIsNull(reuse_val) && !jsIsUndefined(reuse_val)) {
        if (!jsIsObj(reuse_val) || JS_GetOpaque(reuse_val, g_xpath_result_class_id) == null) {
            return webidlThrowTypeError(ctx, "The result is not an XPathResult.");
        }
    }
    let req_type: u32 = 0;
    if (!toXPathResultType(ctx, type_val, &req_type)) return jsException();

    let eval_arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer eval_arena.deinit();

    let ev = EvalContext{
        ctx: ctx,
        alloc: eval_arena.allocator(),
        root: jsNull(),
    };
    defer ev.deinit();

    ev.root = ev.rootOf(context_node);
    const val = evalExpr(&ev, data.root_expr, context_node, 1, 1);
    if (ev.eval_err) {
        if (ev.eval_err_type == 1) return webidlThrowTypeError(ctx, ev.eval_err_msg);
        return webidlThrowDOMException(ctx, ev.eval_err_msg, "SyntaxError");
    }
    const final_val = if (val.kind == .xv_nodeset) xvalNodes(ev.sortNodes(val.nodes)) else val;
    return makeResult(ctx, &ev, final_val, req_type, reuse_val);
}

@c fn qjs_xe_evaluate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const data = checkXPathExpression(ctx, this_val) orelse return jsException();
    const context_node = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const type_val = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const reuse_val = if (argc >= 3) unsafe { argv[2] } else jsNull();
    return evaluateCompiledExpr(ctx, data, context_node, type_val, reuse_val);
}

@c fn qjs_xev_create_expression(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = checkXPathEvaluator(ctx, this_val) orelse return jsException();
    const expr_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const resolver = if (argc >= 2) unsafe { argv[1] } else jsNull();
    return compileExpression(ctx, expr_val, resolver);
}

fn checkXPathEvaluator(ctx: *JSContext, this_val: JSValue): (*XPathEvaluatorData)? {
    const ptr = webidlCheckBrand(ctx, this_val, g_xpath_evaluator_class_id) orelse return null;
    return unsafe { @as(*XPathEvaluatorData, @ptrCast(ptr)) };
}

@c fn qjs_xev_create_ns_resolver(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = checkXPathEvaluator(ctx, this_val) orelse return jsException();
    const node_resolver = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return JS_DupValue(ctx, node_resolver);
}

@c fn qjs_xev_evaluate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = checkXPathEvaluator(ctx, this_val) orelse return jsException();
    const expr_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const context_node = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const resolver = if (argc >= 3) unsafe { argv[2] } else jsNull();
    const type_val = if (argc >= 4) unsafe { argv[3] } else jsUndefined();
    const reuse_val = if (argc >= 5) unsafe { argv[4] } else jsNull();
    return evaluateXPathCommon(ctx, expr_val, context_node, resolver, type_val, reuse_val);
}

fn evaluateXPathCommon(ctx: *JSContext, expr_val: JSValue, context_node: JSValue, resolver: JSValue, type_val: JSValue, reuse_val: JSValue): JSValue {
    if (!jsIsNull(reuse_val) && !jsIsUndefined(reuse_val)) {
        if (!jsIsObj(reuse_val) || JS_GetOpaque(reuse_val, g_xpath_result_class_id) == null) {
            return webidlThrowTypeError(ctx, "The result is not an XPathResult.");
        }
    }
    const xe_obj = compileExpression(ctx, expr_val, resolver);
    if (jsIsException(xe_obj)) return xe_obj;
    defer JS_FreeValue(ctx, xe_obj);
    if (ptr := JS_GetOpaque(xe_obj, g_xpath_expression_class_id)) {
        const data = unsafe { @as(*XPathExpressionData, @ptrCast(ptr)) };
        return evaluateCompiledExpr(ctx, data, context_node, type_val, reuse_val);
    }
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

@c fn qjs_global_create_expression(ctx: *JSContext, _: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const expr_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const resolver = if (argc >= 2) unsafe { argv[1] } else jsNull();
    return compileExpression(ctx, expr_val, resolver);
}

@c fn qjs_global_evaluate_xpath(ctx: *JSContext, _: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const expr_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const context_node = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const resolver = if (argc >= 3) unsafe { argv[2] } else jsNull();
    const type_val = if (argc >= 4) unsafe { argv[3] } else jsUndefined();
    const reuse_val = if (argc >= 5) unsafe { argv[4] } else jsNull();
    return evaluateXPathCommon(ctx, expr_val, context_node, resolver, type_val, reuse_val);
}

// ---- Registration ----

pub fn registerXPathClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    g_xpath_rt = rt;

    // XPathResult
    if (g_xpath_result_class_id == 0) * = JS_NewClassID(rt, &g_xpath_result_class_id);
    let xr_def = JSClassDef{
        class_name: "XPathResult",
        finalizer: qjs_xr_finalizer,
        gc_mark: qjs_xr_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_xpath_result_class_id, &xr_def);
    webidlRegisterDescriptor(g_xpath_result_class_id, 0, "XPathResult");

    const xr_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, xr_proto, "resultType", qjs_xr_get_result_type, null);
    webidlDefineGetterSetter(ctx, xr_proto, "numberValue", qjs_xr_get_number_value, null);
    webidlDefineGetterSetter(ctx, xr_proto, "stringValue", qjs_xr_get_string_value, null);
    webidlDefineGetterSetter(ctx, xr_proto, "booleanValue", qjs_xr_get_boolean_value, null);
    webidlDefineGetterSetter(ctx, xr_proto, "singleNodeValue", qjs_xr_get_single_node_value, null);
    webidlDefineGetterSetter(ctx, xr_proto, "invalidIteratorState", qjs_xr_get_invalid_iterator_state, null);
    webidlDefineGetterSetter(ctx, xr_proto, "snapshotLength", qjs_xr_get_snapshot_length, null);
    webidlDefineMethod(ctx, xr_proto, "iterateNext", qjs_xr_iterate_next, 0);
    webidlDefineMethod(ctx, xr_proto, "snapshotItem", qjs_xr_snapshot_item, 1);
    webidlDefineToStringTag(ctx, xr_proto, "XPathResult");
    JS_SetClassProto(ctx, g_xpath_result_class_id, JS_DupValue(ctx, xr_proto));

    const xr_ctor = unsafe { JS_NewCFunction2(ctx, qjs_xr_ctor, "XPathResult", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, xr_ctor, xr_proto);
    webidlDefineConstant(ctx, xr_ctor, xr_proto, "ANY_TYPE", @intCast(XPATH_ANY_TYPE));
    webidlDefineConstant(ctx, xr_ctor, xr_proto, "NUMBER_TYPE", @intCast(XPATH_NUMBER_TYPE));
    webidlDefineConstant(ctx, xr_ctor, xr_proto, "STRING_TYPE", @intCast(XPATH_STRING_TYPE));
    webidlDefineConstant(ctx, xr_ctor, xr_proto, "BOOLEAN_TYPE", @intCast(XPATH_BOOLEAN_TYPE));
    webidlDefineConstant(ctx, xr_ctor, xr_proto, "UNORDERED_NODE_ITERATOR_TYPE", @intCast(XPATH_UNORDERED_NODE_ITERATOR_TYPE));
    webidlDefineConstant(ctx, xr_ctor, xr_proto, "ORDERED_NODE_ITERATOR_TYPE", @intCast(XPATH_ORDERED_NODE_ITERATOR_TYPE));
    webidlDefineConstant(ctx, xr_ctor, xr_proto, "UNORDERED_NODE_SNAPSHOT_TYPE", @intCast(XPATH_UNORDERED_NODE_SNAPSHOT_TYPE));
    webidlDefineConstant(ctx, xr_ctor, xr_proto, "ORDERED_NODE_SNAPSHOT_TYPE", @intCast(XPATH_ORDERED_NODE_SNAPSHOT_TYPE));
    webidlDefineConstant(ctx, xr_ctor, xr_proto, "ANY_UNORDERED_NODE_TYPE", @intCast(XPATH_ANY_UNORDERED_NODE_TYPE));
    webidlDefineConstant(ctx, xr_ctor, xr_proto, "FIRST_ORDERED_NODE_TYPE", @intCast(XPATH_FIRST_ORDERED_NODE_TYPE));
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "XPathResult", xr_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, xr_proto);

    // XPathExpression
    if (g_xpath_expression_class_id == 0) * = JS_NewClassID(rt, &g_xpath_expression_class_id);
    let xe_def = JSClassDef{
        class_name: "XPathExpression",
        finalizer: qjs_xe_finalizer,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_xpath_expression_class_id, &xe_def);
    webidlRegisterDescriptor(g_xpath_expression_class_id, 0, "XPathExpression");

    const xe_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, xe_proto, "evaluate", qjs_xe_evaluate, 1);
    webidlDefineToStringTag(ctx, xe_proto, "XPathExpression");
    JS_SetClassProto(ctx, g_xpath_expression_class_id, JS_DupValue(ctx, xe_proto));

    const xe_ctor = unsafe { JS_NewCFunction2(ctx, qjs_xe_ctor, "XPathExpression", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, xe_ctor, xe_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "XPathExpression", xe_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, xe_proto);

    // XPathEvaluator
    if (g_xpath_evaluator_class_id == 0) * = JS_NewClassID(rt, &g_xpath_evaluator_class_id);
    let xev_def = JSClassDef{
        class_name: "XPathEvaluator",
        finalizer: qjs_xev_finalizer,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_xpath_evaluator_class_id, &xev_def);
    webidlRegisterDescriptor(g_xpath_evaluator_class_id, 0, "XPathEvaluator");

    const xev_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, xev_proto, "createExpression", qjs_xev_create_expression, 1);
    webidlDefineMethod(ctx, xev_proto, "createNSResolver", qjs_xev_create_ns_resolver, 1);
    webidlDefineMethod(ctx, xev_proto, "evaluate", qjs_xev_evaluate, 2);
    webidlDefineToStringTag(ctx, xev_proto, "XPathEvaluator");
    JS_SetClassProto(ctx, g_xpath_evaluator_class_id, JS_DupValue(ctx, xev_proto));

    const xev_ctor = unsafe { JS_NewCFunction2(ctx, qjs_xev_ctor, "XPathEvaluator", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, xev_ctor, xev_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "XPathEvaluator", xev_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, xev_proto);

    // Global helpers for parser.js / index.js compatibility
    webidlDefineMethod(ctx, global_obj, "createExpression", qjs_global_create_expression, 1);
    webidlDefineMethod(ctx, global_obj, "evaluateXPath", qjs_global_evaluate_xpath, 2);
}
