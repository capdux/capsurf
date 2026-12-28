// src/js/impl/cssom_style_decl_impl.cp
// Native CP implementation for CSSStyleDeclaration and makeRuleStyleDeclaration
// Migrated from src/js/shim/cssom.js (L10826-11693)

import { OwnedBytes, ManagedVec } from "cap:col";

import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSClassExoticMethods,
    JSPropertyDescriptor,
    JSPropertyEnum,
    JSGCObjectHeader,
    JSValue,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_IsArray,
    JS_IsFunction,
    JS_SetPrototype,
    JS_SetClassProto,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_GetProperty,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_ValueToAtom,
    JS_FreeAtom,
    JS_NewAtom,
    JS_AtomToCStringLen,
    JS_NewCFunction2,
    JS_CFUNC_constructor,
    JS_CFUNC_generic,
    JS_Call,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_ToFloat64,
    js_malloc,
    JS_PROP_C_W_E,
    JS_PROP_WRITABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_CONFIGURABLE,
    JS_TAG_OBJECT,
    jsInt,
    jsBool,
    jsToBool,
    jsNewString,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
    defineMethod,
} from "../qjs_engine.cp";
import {
    webidlEnsureClassId,
    webidlRegisterDescriptor,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

// ============================================================================
// Class IDs
// ============================================================================

pub let g_css_style_decl_class_id: u32 = 0;
pub let g_rule_style_decl_class_id: u32 = 0;

fn JS_ToUint32(ctx: *JSContext, pres: *u32, val: JSValue): i32 {
    let f: f64 = 0.0;
    if (unsafe { JS_ToFloat64(ctx, &f, val) } != 0) return -1;
    if (!std.math.isFinite(f)) {
        pres.* = 0;
        return 0;
    }
    const iv: i64 = @intFromFloat(@trunc(f));
    pres.* = @truncate(@as(u64, @bitCast(iv)));
    return 0;
}

// ============================================================================
// Memory & String Helpers
// ============================================================================

fn dupSliceAlloc(s: []const u8): []u8 {
    const alloc = std.heap.c_allocator;
    if (s.len == 0) {
        let empty: [0]u8 = [];
        return empty[0..0];
    }
    const out = unsafe { alloc.alloc(u8, s.len) } catch {
        let empty: [0]u8 = [];
        return empty[0..0];
    };
    @memcpy(out, s);
    return out;
}

fn freeSliceAlloc(s: []u8) {
    if (s.len > 0) {
        unsafe { std.heap.c_allocator.free(s); }
    }
}

fn dupeZ(alloc: std.mem.Allocator, s: []const u8): ([:0]u8)? {
    const buf = unsafe { alloc.allocSentinel(u8, s.len, 0) } catch return null;
    @memcpy(buf, s);
    return buf;
}

fn trimAscii(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\n\r\x0c");
}

fn isWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0c';
}

fn jsValToAllocStr(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): ([]const u8)? {
    if (jsIsUndefined(val) || jsIsNull(val) || jsIsException(val)) return null;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return unsafe { alloc.dupe(u8, s) } catch null;
}

fn jsValToSliceHeap(ctx: *JSContext, val: JSValue): ([]u8)? {
    if (jsIsUndefined(val) || jsIsNull(val) || jsIsException(val)) return null;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return dupSliceAlloc(s);
}

fn callZeroArgFn(ctx: *JSContext, fn_val: JSValue, this_obj: JSValue): JSValue {
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_Call(ctx, fn_val, this_obj, 0, unsafe { @ptrCast(&dummy[0]) });
}

fn callGlobalBool1(ctx: *JSContext, global_obj: JSValue, fn_name: [*:0]const u8, a0: []const u8, default_val: bool): bool {
    const f = JS_GetPropertyStr(ctx, global_obj, fn_name);
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return default_val;
    let args: [1]JSValue = [jsNewString(ctx, a0)];
    defer JS_FreeValue(ctx, args[0]);
    const res = JS_Call(ctx, f, global_obj, 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) return default_val;
    return jsToBool(ctx, res);
}

fn callGlobalBool2(ctx: *JSContext, global_obj: JSValue, fn_name: [*:0]const u8, a0: []const u8, a1: []const u8, default_val: bool): bool {
    const f = JS_GetPropertyStr(ctx, global_obj, fn_name);
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return default_val;
    let args: [2]JSValue = [jsNewString(ctx, a0), jsNewString(ctx, a1)];
    defer {
        JS_FreeValue(ctx, args[0]);
        JS_FreeValue(ctx, args[1]);
    }
    const res = JS_Call(ctx, f, global_obj, 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) return default_val;
    return jsToBool(ctx, res);
}

fn callGlobalStr1(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, fn_name: [*:0]const u8, a0: []const u8): ([]const u8)? {
    const f = JS_GetPropertyStr(ctx, global_obj, fn_name);
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return null;
    let args: [1]JSValue = [jsNewString(ctx, a0)];
    defer JS_FreeValue(ctx, args[0]);
    const res = JS_Call(ctx, f, global_obj, 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(ctx, res);
    return jsValToAllocStr(ctx, alloc, res);
}

fn callGlobalStr2(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, fn_name: [*:0]const u8, a0: []const u8, a1: []const u8): ([]const u8)? {
    const f = JS_GetPropertyStr(ctx, global_obj, fn_name);
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return null;
    let args: [2]JSValue = [jsNewString(ctx, a0), jsNewString(ctx, a1)];
    defer {
        JS_FreeValue(ctx, args[0]);
        JS_FreeValue(ctx, args[1]);
    }
    const res = JS_Call(ctx, f, global_obj, 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(ctx, res);
    return jsValToAllocStr(ctx, alloc, res);
}

fn callGlobalStr2Out(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, fn_name: [*:0]const u8, a0: []const u8, a1: []const u8, out: *([]const u8)): bool {
    const f = JS_GetPropertyStr(ctx, global_obj, fn_name);
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return false;
    let args: [2]JSValue = [jsNewString(ctx, a0), jsNewString(ctx, a1)];
    defer {
        JS_FreeValue(ctx, args[0]);
        JS_FreeValue(ctx, args[1]);
    }
    const res = JS_Call(ctx, f, global_obj, 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(ctx, res);
    if (s := jsValToAllocStr(ctx, alloc, res)) {
        out.* = s;
        return true;
    }
    return false;
}

// ============================================================================
// CSS Property Name & Value Helpers
// ============================================================================

fn cssPropCamelToKebab(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    if (s.len == 0 || std.mem.startsWith(u8, s, "--")) return s;
    if (s[0] == '-') {
        return unsafe { std.ascii.allocLowerString(alloc, s) } catch s;
    }
    let prefix: []const u8 = "";
    let body: []const u8 = s;
    if (std.mem.startsWith(u8, s, "webkit") || std.mem.startsWith(u8, s, "Webkit")) {
        prefix = "-webkit-";
        body = s[6..];
    } else if (std.mem.startsWith(u8, s, "Moz")) {
        prefix = "-moz-";
        body = s[3..];
    }
    let out = OwnedBytes.init(alloc);
    out.appendSlice(prefix) catch return s;
    let i: usize = 0;
    while (i < body.len) : (i += 1) {
        const ch = body[i];
        if (i == 0) {
            out.appendByte(std.ascii.toLower(ch)) catch {};
        } else if (ch >= 'A' && ch <= 'Z') {
            out.appendByte('-') catch {};
            out.appendByte(std.ascii.toLower(ch)) catch {};
        } else {
            out.appendByte(ch) catch {};
        }
    }
    return out.toOwnedSlice() catch "";
}

fn isFontFaceDescriptor(alloc: std.mem.Allocator, prop: []const u8): bool {
    if (prop.len == 0 || !std.mem.eql(u8, prop, trimAscii(prop))) return false;
    const kebab = cssPropCamelToKebab(alloc, prop);
    const descs: [15][]const u8 = [
        "src", "font-family", "font-style", "font-weight", "font-stretch", "font-width",
        "font-display", "font-variant", "font-feature-settings", "font-variation-settings",
        "unicode-range", "size-adjust", "ascent-override", "descent-override", "line-gap-override",
    ];
    for (d of descs) {
        if (std.mem.eql(u8, kebab, d)) return true;
    }
    return false;
}

fn isCssPropertySupported(ctx: *JSContext, global_obj: JSValue, prop: []const u8): bool {
    if (prop.len == 0 || !std.mem.eql(u8, prop, trimAscii(prop))) return false;
    if (std.mem.startsWith(u8, prop, "--")) return prop.len > 2;
    const f = JS_GetPropertyStr(ctx, global_obj, "__capsurf_isCssPropertySupported");
    defer JS_FreeValue(ctx, f);
    if (JS_IsFunction(ctx, f)) {
        let args: [1]JSValue = [jsNewString(ctx, prop)];
        defer JS_FreeValue(ctx, args[0]);
        const res = JS_Call(ctx, f, global_obj, 1, unsafe { @ptrCast(&args[0]) });
        defer JS_FreeValue(ctx, res);
        if (!jsIsException(res)) return jsToBool(ctx, res);
    }
    return callGlobalBool1(ctx, global_obj, "__isCssPropertySupported", prop, true);
}

fn lookupLegacyAlias(key: []const u8): ([]const u8)? {
    if (std.mem.eql(u8, key, "-webkit-border-radius")) return "border-radius";
    if (std.mem.eql(u8, key, "-webkit-border-top-left-radius")) return "border-top-left-radius";
    if (std.mem.eql(u8, key, "-webkit-border-top-right-radius")) return "border-top-right-radius";
    if (std.mem.eql(u8, key, "-webkit-border-bottom-right-radius")) return "border-bottom-right-radius";
    if (std.mem.eql(u8, key, "-webkit-border-bottom-left-radius")) return "border-bottom-left-radius";
    if (std.mem.eql(u8, key, "-webkit-appearance")) return "appearance";
    if (std.mem.eql(u8, key, "-webkit-align-content")) return "align-content";
    if (std.mem.eql(u8, key, "-webkit-align-items")) return "align-items";
    if (std.mem.eql(u8, key, "-webkit-align-self")) return "align-self";
    if (std.mem.eql(u8, key, "-webkit-flex")) return "flex";
    if (std.mem.eql(u8, key, "-webkit-flex-basis")) return "flex-basis";
    if (std.mem.eql(u8, key, "-webkit-flex-direction")) return "flex-direction";
    if (std.mem.eql(u8, key, "-webkit-flex-flow")) return "flex-flow";
    if (std.mem.eql(u8, key, "-webkit-flex-grow")) return "flex-grow";
    if (std.mem.eql(u8, key, "-webkit-flex-shrink")) return "flex-shrink";
    if (std.mem.eql(u8, key, "-webkit-flex-wrap")) return "flex-wrap";
    if (std.mem.eql(u8, key, "-webkit-justify-content")) return "justify-content";
    if (std.mem.eql(u8, key, "-webkit-order")) return "order";
    if (std.mem.eql(u8, key, "-webkit-animation-delay")) return "animation-delay";
    if (std.mem.eql(u8, key, "-webkit-filter")) return "filter";
    return null;
}

fn isCssWideKeyword(s: []const u8): bool {
    return std.ascii.eqlIgnoreCase(s, "initial") ||
        std.ascii.eqlIgnoreCase(s, "inherit") ||
        std.ascii.eqlIgnoreCase(s, "unset") ||
        std.ascii.eqlIgnoreCase(s, "revert") ||
        std.ascii.eqlIgnoreCase(s, "revert-layer") ||
        std.ascii.eqlIgnoreCase(s, "revert-rule");
}

fn isCssWide5(s: []const u8): bool {
    return std.ascii.eqlIgnoreCase(s, "initial") ||
        std.ascii.eqlIgnoreCase(s, "inherit") ||
        std.ascii.eqlIgnoreCase(s, "unset") ||
        std.ascii.eqlIgnoreCase(s, "revert") ||
        std.ascii.eqlIgnoreCase(s, "revert-layer");
}

fn containsCallIgnoreCase(hay: []const u8, fn_prefix: []const u8): bool {
    if (hay.len < fn_prefix.len) return false;
    let i: usize = 0;
    while (i + fn_prefix.len <= hay.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(hay[i .. i + fn_prefix.len], fn_prefix)) {
            if (i == 0) return true;
            const prev = hay[i - 1];
            const is_ident = (prev >= 'a' && prev <= 'z') || (prev >= 'A' && prev <= 'Z') ||
                (prev >= '0' && prev <= '9') || prev == '_' || prev == '-';
            if (!is_ident) return true;
        }
    }
    return false;
}

fn isCssIdentChar(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '_' || c == '-' || c >= 0x80;
}

fn hasInvalidVarCall(hay: []const u8): bool {
    let i: usize = 0;
    let quote: u8 = 0;
    while (i < hay.len) : (i += 1) {
        const ch = hay[i];
        if (quote != 0) {
            if (ch == '\\' && i + 1 < hay.len) {
                i += 1;
                continue;
            }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            continue;
        }
        if (i + 4 <= hay.len && std.ascii.eqlIgnoreCase(hay[i .. i + 4], "var(")) {
            let valid_prev = true;
            if (i > 0) {
                if (isCssIdentChar(hay[i - 1])) valid_prev = false;
            }
            if (valid_prev) {
                let j = i + 4;
                while (j < hay.len && isWs(hay[j])) : (j += 1) {}
                if (j + 2 >= hay.len || hay[j] != '-' || hay[j + 1] != '-') return true;
                j += 2;
                let name_len: usize = 0;
                while (j < hay.len) {
                    const c = hay[j];
                    if (isWs(c) || c == ',' || c == ')') break;
                    if (c == '\\') {
                        if (j + 1 >= hay.len || hay[j + 1] == '\n' || hay[j + 1] == '\r') return true;
                        j += 2;
                        name_len += 1;
                        continue;
                    }
                    if (!isCssIdentChar(c)) return true;
                    j += 1;
                    name_len += 1;
                }
                if (name_len == 0) return true;
                while (j < hay.len && isWs(hay[j])) : (j += 1) {}
                if (j < hay.len && hay[j] != ',' && hay[j] != ')') return true;
            }
        }
    }
    return false;
}

fn splitTopLevelComma(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let out = ManagedVec<[]const u8>.init(alloc);
    let depth: i32 = 0;
    let quote: u8 = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (quote != 0) {
            if (c == '\\' && i + 1 < s.len) {
                i += 1;
                continue;
            }
            if (c == quote) quote = 0;
        } else {
            if (c == '"' || c == '\'') {
                quote = c;
            } else if (c == '(' || c == '[' || c == '{') {
                depth += 1;
            } else if (c == ')' || c == ']' || c == '}') {
                if (depth > 0) depth -= 1;
            } else if (c == ',' && depth == 0) {
                out.push(s[start..i]) catch {};
                start = i + 1;
            }
        }
    }
    out.push(s[start..]) catch {};
    return out.toOwnedSlice() catch [];
}

fn splitCssTokens(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let out = ManagedVec<[]const u8>.init(alloc);
    let depth: i32 = 0;
    let quote: u8 = 0;
    let start: usize? = null;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (quote != 0) {
            if (c == '\\' && i + 1 < s.len) {
                i += 1;
                continue;
            }
            if (c == quote) quote = 0;
        } else if (c == '"' || c == '\'') {
            if (start == null) start = i;
            quote = c;
        } else if (c == '(' || c == '[' || c == '{') {
            if (start == null) start = i;
            depth += 1;
        } else if (c == ')' || c == ']' || c == '}') {
            if (depth > 0) depth -= 1;
        } else if (isWs(c) && depth == 0) {
            if (st := start) {
                out.push(s[st..i]) catch {};
                start = null;
            }
        } else {
            if (start == null) start = i;
        }
    }
    if (st := start) {
        out.push(s[st..]) catch {};
    }
    return out.toOwnedSlice() catch [];
}

fn splitCssDeclarationsNativeFallback(alloc: std.mem.Allocator, block: []const u8): [][]const u8 {
    let parts = ManagedVec<[]const u8>.init(alloc);
    let depth: i32 = 0;
    let brace_depth: i32 = 0;
    let quote: u8 = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i < block.len) : (i += 1) {
        const c = block[i];
        if (quote != 0) {
            if (c == quote && (i == 0 || block[i - 1] != '\\')) quote = 0;
        } else if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '(' || c == '[') {
            depth += 1;
        } else if (c == ')' || c == ']') {
            if (depth > 0) depth -= 1;
        } else if (c == '{') {
            brace_depth += 1;
        } else if (c == '}') {
            if (brace_depth > 0) brace_depth -= 1;
        } else if (c == ';' && depth == 0 && brace_depth == 0) {
            parts.push(block[start..i]) catch {};
            start = i + 1;
        }
    }
    if (start < block.len) {
        parts.push(block[start..]) catch {};
    }
    return parts.toOwnedSlice() catch [];
}

fn getSplitCssDeclarations(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, text: []const u8, out: *ManagedVec<[]const u8>) {
    const f = JS_GetPropertyStr(ctx, global_obj, "__capsurf_splitCssDeclarations");
    defer JS_FreeValue(ctx, f);
    if (JS_IsFunction(ctx, f)) {
        let args: [1]JSValue = [jsNewString(ctx, text)];
        defer JS_FreeValue(ctx, args[0]);
        const res = JS_Call(ctx, f, global_obj, 1, unsafe { @ptrCast(&args[0]) });
        defer JS_FreeValue(ctx, res);
        if (JS_IsArray(res)) {
            const len_val = JS_GetPropertyStr(ctx, res, "length");
            defer JS_FreeValue(ctx, len_val);
            let arr_len: u32 = 0;
            * = JS_ToUint32(ctx, &arr_len, len_val);
            let i: u32 = 0;
            while (i < arr_len) : (i += 1) {
                const item = JS_GetPropertyUint32(ctx, res, i);
                defer JS_FreeValue(ctx, item);
                if (s := jsValToAllocStr(ctx, alloc, item)) {
                    out.push(s) catch {};
                }
            }
            return;
        }
    }
    const fallback = splitCssDeclarationsNativeFallback(alloc, text);
    for (item of fallback) {
        out.push(item) catch {};
    }
}

fn stripImportantSuffix(val: []const u8): struct { value: []const u8, important: bool } {
    const t = trimAscii(val);
    if (t.len < 10) return .{ value: t, important: false };
    // Check suffix matching !\s*important\s*$
    const imp_word = "important";
    if (t.len >= 10 && std.ascii.eqlIgnoreCase(t[t.len - 9 ..], imp_word)) {
        let j = t.len - 9;
        while (j > 0 && isWs(t[j - 1])) : (j -= 1) {}
        if (j > 0 && t[j - 1] == '!') {
            return .{ value: trimAscii(t[0 .. j - 1]), important: true };
        }
    }
    return .{ value: t, important: false };
}

fn isValidEnvCalls(s: []const u8): bool {
    let i: usize = 0;
    while (i + 4 <= s.len) {
        let found: usize? = null;
        let k = i;
        while (k + 4 <= s.len) : (k += 1) {
            if (std.ascii.eqlIgnoreCase(s[k .. k + 4], "env(")) {
                let ok_prev = true;
                if (k > 0) {
                    const prev = s[k - 1];
                    const is_ident = (prev >= 'a' && prev <= 'z') || (prev >= 'A' && prev <= 'Z') ||
                        (prev >= '0' && prev <= '9') || prev == '_' || prev == '-';
                    if (is_ident) ok_prev = false;
                }
                if (ok_prev) {
                    found = k;
                    break;
                }
            }
        }
        const open_idx = (found orelse break) + 3;
        let j = open_idx + 1;
        let stack_len: usize = 1;
        let stack: [64]u8 = undefined;
        stack[0] = '(';
        let comma_idx: usize? = null;
        let in_str: u8 = 0;
        while (j < s.len && stack_len > 0) {
            const ch = s[j];
            if (in_str != 0) {
                if (ch == '\\' && j + 1 < s.len) {
                    j += 2;
                    continue;
                }
                if (ch == in_str) in_str = 0;
                j += 1;
                continue;
            }
            if (ch == '/' && j + 1 < s.len && s[j + 1] == '*') {
                if (end_c := std.mem.indexOfPos(u8, s, j + 2, "*/")) {
                    j = end_c + 2;
                    continue;
                }
                return false;
            }
            if (ch == '"' || ch == '\'') {
                in_str = ch;
                j += 1;
                continue;
            }
            if (ch == '(' || ch == '[' || ch == '{') {
                if (stack_len >= stack.len) return false;
                stack[stack_len] = ch;
                stack_len += 1;
            } else if (ch == ')' || ch == ']' || ch == '}') {
                if (stack_len == 0) return false;
                const top = stack[stack_len - 1];
                stack_len -= 1;
                if ((ch == ')' && top != '(') || (ch == ']' && top != '[') || (ch == '}' && top != '{')) return false;
            } else if (ch == ',' && stack_len == 1 && comma_idx == null) {
                comma_idx = j;
            }
            j += 1;
        }
        if (stack_len > 0 || in_str != 0) return false;
        const end_first = comma_idx orelse (j - 1);
        const first_arg = trimAscii(s[open_idx + 1 .. end_first]);
        if (first_arg.len == 0) return false;
        // First token must be valid CSS ident (--* or -?[a-z_\\][a-z0-9_\\-]*), remaining tokens digits
        let it = std.mem.tokenizeAny(u8, first_arg, " \t\n\r\x0c");
        const t0 = it.next() orelse return false;
        if (std.mem.startsWith(u8, t0, "--")) {
            if (t0.len < 3) return false;
        } else {
            let p: usize = 0;
            if (t0[0] == '-') p = 1;
            if (p >= t0.len) return false;
            const c0 = t0[p];
            if (!((c0 >= 'a' && c0 <= 'z') || (c0 >= 'A' && c0 <= 'Z') || c0 == '_' || c0 == '\\')) return false;
        }
        while (tok := it.next()) {
            for (ch of tok) {
                if (ch < '0' || ch > '9') return false;
            }
        }
        i = j;
    }
    return true;
}

fn hasUnquotedBracesAndInvalidBlock(val: []const u8): bool {
    let has_brace = false;
    let quote: u8 = 0;
    let i: usize = 0;
    while (i < val.len) : (i += 1) {
        const c = val[i];
        if (quote != 0) {
            if (c == '\\' && i + 1 < val.len) {
                i += 1;
                continue;
            }
            if (c == quote) quote = 0;
        } else {
            if (c == '"' || c == '\'') quote = c;
            else if (c == '{' || c == '}') {
                has_brace = true;
                break;
            }
        }
    }
    if (!has_brace) return false;
    if (!containsCallIgnoreCase(val, "var(") && !containsCallIgnoreCase(val, "env(") &&
        !containsCallIgnoreCase(val, "attr(") &&
        !containsCallIgnoreCase(val, "random-item(") && !containsCallIgnoreCase(val, "random(") && !containsCallIgnoreCase(val, "ident(")) return true;
    const vt = trimAscii(val);
    if (vt.len < 2 || vt[0] != '{' || vt[vt.len - 1] != '}') return true;
    let bd: i32 = 0;
    let bq: u8 = 0;
    let bi: usize = 0;
    while (bi < vt.len) : (bi += 1) {
        const bc = vt[bi];
        if (bq != 0) {
            if (bc == '\\' && bi + 1 < vt.len) {
                bi += 1;
                continue;
            }
            if (bc == bq) bq = 0;
        } else {
            if (bc == '"' || bc == '\'') bq = bc;
            else if (bc == '{') bd += 1;
            else if (bc == '}') {
                bd -= 1;
                if ((bd == 0 && bi < vt.len - 1) || bd < 0) return true;
            }
        }
    }
    return bd != 0;
}

fn parseNumberAndUnit(s: []const u8): struct { ok: bool, neg_zero: bool, num: f64, unit: []const u8 } {
    const t = trimAscii(s);
    if (t.len == 0) return .{ ok: false, neg_zero: false, num: 0.0, unit: "" };
    let i: usize = 0;
    if (t[i] == '+' || t[i] == '-') i += 1;
    let has_digit = false;
    while (i < t.len && t[i] >= '0' && t[i] <= '9') : (i += 1) has_digit = true;
    if (i < t.len && t[i] == '.') {
        i += 1;
        let has_frac = false;
        while (i < t.len && t[i] >= '0' && t[i] <= '9') : (i += 1) {
            has_frac = true;
            has_digit = true;
        }
        if (!has_frac) return .{ ok: false, neg_zero: false, num: 0.0, unit: "" };
    }
    if (!has_digit) return .{ ok: false, neg_zero: false, num: 0.0, unit: "" };
    if (i < t.len && (t[i] == 'e' || t[i] == 'E')) {
        const exp_start = i;
        i += 1;
        if (i < t.len && (t[i] == '+' || t[i] == '-')) i += 1;
        let has_exp = false;
        while (i < t.len && t[i] >= '0' && t[i] <= '9') : (i += 1) has_exp = true;
        if (!has_exp) i = exp_start;
    }
    const num_str = t[0..i];
    const unit = t[i..];
    for (u of unit) {
        if (!((u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || u == '%')) {
            return .{ ok: false, neg_zero: false, num: 0.0, unit: "" };
        }
    }
    const n = std.fmt.parseFloat(f64, num_str) catch return .{ ok: false, neg_zero: false, num: 0.0, unit: "" };
    if (!std.math.isFinite(n)) return .{ ok: false, neg_zero: false, num: 0.0, unit: "" };
    return .{ ok: true, neg_zero: t[0] == '-', num: n, unit: unit };
}

struct CmMixItem {
    val_expr: []const u8,
    has_weight: bool,
    weight: f64,
}

struct CmNumUnit {
    ok: bool,
    num: f64,
    unit: []const u8,
}

fn cmTrim(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\n\r\x0c");
}

fn cmIsIdentCh(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
}

fn cmSplitComma(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let out = ManagedVec<[]const u8>.init(alloc);
    let depth: i32 = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '(') depth += 1
        else if (s[i] == ')' && depth > 0) depth -= 1
        else if (s[i] == ',' && depth == 0) {
            out.push(cmTrim(s[start..i])) catch {};
            start = i + 1;
        }
    }
    out.push(cmTrim(s[start..])) catch {};
    return out.toOwnedSlice() catch [];
}

fn cmParseSimpleNumUnit(alloc: std.mem.Allocator, raw: []const u8): CmNumUnit {
    const s = cmTrim(raw);
    if (s.len == 0) return CmNumUnit{ ok: false, num: 0.0, unit: "" };
    for (ch of s) {
        if (isWs(ch) || ch == '(' || ch == ')' || ch == '*' || ch == '/') {
            return CmNumUnit{ ok: false, num: 0.0, unit: "" };
        }
    }
    let idx: usize = 0;
    if (s[idx] == '+' || s[idx] == '-') idx += 1;
    let has_digit = false;
    while (idx < s.len && s[idx] >= '0' && s[idx] <= '9') : (idx += 1) { has_digit = true; }
    if (idx < s.len && s[idx] == '.') {
        idx += 1;
        while (idx < s.len && s[idx] >= '0' && s[idx] <= '9') : (idx += 1) { has_digit = true; }
    }
    if (idx < s.len && (s[idx] == 'e' || s[idx] == 'E') && idx + 1 < s.len) {
        let ep = idx + 1;
        if (s[ep] == '+' || s[ep] == '-') ep += 1;
        if (ep < s.len && s[ep] >= '0' && s[ep] <= '9') {
            while (ep < s.len && s[ep] >= '0' && s[ep] <= '9') : (ep += 1) {}
            idx = ep;
        }
    }
    if (!has_digit || idx == 0) return CmNumUnit{ ok: false, num: 0.0, unit: "" };
    const n = std.fmt.parseFloat(f64, s[0..idx]) catch return CmNumUnit{ ok: false, num: 0.0, unit: "" };
    if (!std.math.isFinite(n)) return CmNumUnit{ ok: false, num: 0.0, unit: "" };
    const raw_u = s[idx..];
    for (uc of raw_u) {
        if (!((uc >= 'a' && uc <= 'z') || (uc >= 'A' && uc <= 'Z') || uc == '%')) {
            return CmNumUnit{ ok: false, num: 0.0, unit: "" };
        }
    }
    const low_u = unsafe { std.ascii.allocLowerString(alloc, raw_u) } catch raw_u;
    return CmNumUnit{ ok: true, num: n, unit: low_u };
}

fn cmInferZeroUnit(s: []const u8): []const u8 {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] >= '0' && s[i] <= '9') {
            let j = i;
            while (j < s.len && ((s[j] >= '0' && s[j] <= '9') || s[j] == '.')) : (j += 1) {}
            if (j < s.len) {
                if (s[j] == '%') return "%";
                if ((s[j] >= 'a' && s[j] <= 'z') || (s[j] >= 'A' && s[j] <= 'Z')) return "px";
            }
            i = j;
        }
    }
    return "";
}

struct CmValWeight {
    val_expr: []const u8,
    weight_expr: ([]const u8)?,
}

fn cmSplitItemValWeight(item: []const u8): CmValWeight {
    let depth: i32 = 0;
    let last_split: usize? = null;
    let last_after: usize = 0;
    let i: usize = 0;
    while (i < item.len) : (i += 1) {
        const c = item[i];
        if (c == '(') { depth += 1; continue; }
        if (c == ')' && depth > 0) { depth -= 1; continue; }
        if (depth == 0 && isWs(c)) {
            let l = i;
            while (l > 0 && isWs(item[l - 1])) : (l -= 1) {}
            let r = i + 1;
            while (r < item.len && isWs(item[r])) : (r += 1) {}
            if (l > 0 && r < item.len) {
                const lc = item[l - 1];
                const rc = item[r];
                const left_op = (lc == '+' || lc == '-' || lc == '*' || lc == '/');
                const right_op = (rc == '+' || rc == '-' || rc == '*' || rc == '/');
                if (!left_op && !right_op) {
                    last_split = l;
                    last_after = r;
                }
            }
            i = if (r > i) r - 1 else i;
        }
    }
    if (sp := last_split) {
        return CmValWeight{ val_expr: cmTrim(item[0..sp]), weight_expr: cmTrim(item[last_after..]) };
    }
    return CmValWeight{ val_expr: item, weight_expr: null };
}

fn cmSimplifySingle(alloc: std.mem.Allocator, slice: []const u8, in_math_ctx: bool): []const u8 {
    if (slice.len < 10 || !std.ascii.eqlIgnoreCase(slice[0..9], "calc-mix(") || slice[slice.len - 1] != ')') return slice;
    const inner = cmTrim(slice[9 .. slice.len - 1]);
    if (inner.len == 0) return slice;
    const raw_items = cmSplitComma(alloc, inner);
    if (raw_items.len == 0) return slice;

    let items = ManagedVec<CmMixItem>.init(alloc);
    let all_w_ok = true;
    let sum_given: f64 = 0.0;
    let missing_cnt: usize = 0;

    for (ri of raw_items) {
        if (ri.len == 0) return slice;
        const parts = cmSplitItemValWeight(ri);
        if (w_raw := parts.weight_expr) {
            if (std.mem.indexOfScalar(u8, w_raw, '(') != null || !std.mem.endsWith(u8, w_raw, "%")) {
                all_w_ok = false;
                items.push(CmMixItem{ val_expr: parts.val_expr, has_weight: false, weight: 0.0 }) catch return slice;
            } else {
                const pv = std.fmt.parseFloat(f64, w_raw[0 .. w_raw.len - 1]) catch {
                    all_w_ok = false;
                    items.push(CmMixItem{ val_expr: parts.val_expr, has_weight: false, weight: 0.0 }) catch return slice;
                    continue;
                };
                if (!std.math.isFinite(pv)) {
                    all_w_ok = false;
                    items.push(CmMixItem{ val_expr: parts.val_expr, has_weight: false, weight: 0.0 }) catch return slice;
                } else {
                    sum_given += pv;
                    items.push(CmMixItem{ val_expr: parts.val_expr, has_weight: true, weight: pv }) catch return slice;
                }
            }
        } else {
            missing_cnt += 1;
            items.push(CmMixItem{ val_expr: parts.val_expr, has_weight: false, weight: 0.0 }) catch return slice;
        }
    }

    if (!all_w_ok) return slice;

    if (missing_cnt > 0) {
        const fill_w = if (sum_given >= 100.0) 0.0 else (100.0 - sum_given) / @as(f64, @floatFromInt(missing_cnt));
        for (*it of items.items) {
            if (!it.has_weight) it.weight = fill_w;
        }
    }

    let total_w: f64 = 0.0;
    for (it of items.items) total_w += it.weight;
    if (total_w == 0.0) {
        const zu = cmInferZeroUnit(items.items[0].val_expr);
        return if (in_math_ctx)
            (std.fmt.allocPrint(alloc, "0{s}", .{ zu }) catch slice)
        else
            (std.fmt.allocPrint(alloc, "calc(0{s})", .{ zu }) catch slice);
    }

    if (total_w > 100.0) {
        for (*it of items.items) it.weight = (it.weight * 100.0) / total_w;
    }

    let kept = ManagedVec<CmMixItem>.init(alloc);
    for (it of items.items) {
        if (it.weight > 0.0) kept.push(it) catch return slice;
    }
    if (kept.items.len == 0) return slice;

    let all_simple = true;
    let common_unit: []const u8 = "";
    let acc_val: f64 = 0.0;
    let idx: usize = 0;
    while (idx < kept.items.len) : (idx += 1) {
        const parsed = cmParseSimpleNumUnit(alloc, kept.items[idx].val_expr);
        if (!parsed.ok) {
            all_simple = false;
            break;
        }
        if (idx == 0) {
            common_unit = parsed.unit;
        } else if (!std.mem.eql(u8, common_unit, parsed.unit)) {
            all_simple = false;
            break;
        }
        acc_val += parsed.num * (kept.items[idx].weight / 100.0);
    }

    if (all_simple) {
        const v_str = std.fmt.allocPrint(alloc, "{d}{s}", .{ acc_val, common_unit }) catch return slice;
        return if (in_math_ctx) v_str else (std.fmt.allocPrint(alloc, "calc({s})", .{ v_str }) catch slice);
    }

    if (kept.items.len == 1 && @abs(kept.items[0].weight - 100.0) < 1.0e-9) {
        return if (in_math_ctx) kept.items[0].val_expr else (std.fmt.allocPrint(alloc, "calc({s})", .{ kept.items[0].val_expr }) catch slice);
    }

    let out = OwnedBytes.init(alloc);
    out.appendSlice("calc-mix(") catch return slice;
    let k: usize = 0;
    while (k < kept.items.len) : (k += 1) {
        if (k > 0) out.appendSlice(", ") catch return slice;
        const item_s = std.fmt.allocPrint(alloc, "{s} {d}%", .{ kept.items[k].val_expr, kept.items[k].weight }) catch return slice;
        out.appendSlice(item_s) catch return slice;
    }
    out.appendByte(')') catch return slice;
    return out.toOwnedSlice() catch "";
}

fn cmSimplifyAll(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    if (!containsCallIgnoreCase(raw, "calc-mix(")) return raw;
    let out = OwnedBytes.init(alloc);
    let depth: i32 = 0;
    let i: usize = 0;
    while (i < raw.len) {
        if (i + 9 <= raw.len && std.ascii.eqlIgnoreCase(raw[i .. i + 9], "calc-mix(") &&
            (i == 0 || !cmIsIdentCh(raw[i - 1]))) {
            let pd: i32 = 1;
            let j: usize = i + 9;
            while (j < raw.len && pd > 0) : (j += 1) {
                if (raw[j] == '(') pd += 1
                else if (raw[j] == ')') pd -= 1;
            }
            if (pd == 0) {
                const inner_simp = cmSimplifyAll(alloc, raw[i + 9 .. j - 1]);
                const rebuilt = std.fmt.allocPrint(alloc, "calc-mix({s})", .{ inner_simp }) catch raw[i..j];
                const simp = cmSimplifySingle(alloc, rebuilt, depth > 0);
                out.appendSlice(simp) catch return raw;
                i = j;
                continue;
            }
        }
        if (raw[i] == '(') depth += 1
        else if (raw[i] == ')' && depth > 0) depth -= 1;
        out.appendByte(raw[i]) catch return raw;
        i += 1;
    }
    return out.toOwnedSlice() catch "";
}

fn serializeCssValue(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, raw_val: []const u8): []const u8 {
    let out = raw_val;
    if (containsCallIgnoreCase(out, "calc-mix(")) {
        out = cmSimplifyAll(alloc, out);
    }
    if (containsCallIgnoreCase(raw_val, "url(")) {
        if (norm := callGlobalStr1(ctx, alloc, global_obj, "__capsurf_normalizeCssUrlCalls", raw_val)) {
            out = norm;
        }
    }
    const parsed = parseNumberAndUnit(out);
    if (parsed.ok) {
        const lower_unit = std.ascii.allocLowerString(alloc, parsed.unit) catch parsed.unit;
        if (parsed.num == 0.0) {
            const z_str: []const u8 = if (parsed.neg_zero) "-0" else "0";
            return std.fmt.allocPrint(alloc, "{s}{s}", .{ z_str, lower_unit }) catch out;
        }
        return std.fmt.allocPrint(alloc, "{d}{s}", .{ parsed.num, lower_unit }) catch out;
    }
    return out;
}

fn serializeCssValueOut(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, raw_val: []const u8, out: *([]const u8)) {
    out.* = serializeCssValue(ctx, alloc, global_obj, raw_val);
}

fn isValidPercentage(s: []const u8): bool {
    const t = trimAscii(s);
    if (t.len < 2 || t[t.len - 1] != '%') return false;
    if (t[0] == '-') return false;
    const parsed = parseNumberAndUnit(t);
    return parsed.ok && std.mem.eql(u8, parsed.unit, "%") && parsed.num >= 0.0;
}

fn isCssMathFnToken(tok: []const u8): bool {
    if (tok.len < 6 || tok[tok.len - 1] != ')') return false;
    return (tok.len > 5 && std.ascii.eqlIgnoreCase(tok[0..5], "calc(")) ||
        (tok.len > 4 && std.ascii.eqlIgnoreCase(tok[0..4], "min(")) ||
        (tok.len > 4 && std.ascii.eqlIgnoreCase(tok[0..4], "max(")) ||
        (tok.len > 6 && std.ascii.eqlIgnoreCase(tok[0..6], "clamp("));
}

fn isValidFontWeightNumToken(tok: []const u8): bool {
    if (isCssMathFnToken(tok)) return true;
    const p = parseNumberAndUnit(tok);
    return p.ok && p.unit.len == 0 && p.num >= 1.0 && p.num <= 1000.0;
}

fn isValidFontWidthPctToken(tok: []const u8): bool {
    if (isCssMathFnToken(tok)) return true;
    const p = parseNumberAndUnit(tok);
    return p.ok && std.mem.eql(u8, p.unit, "%") && p.num >= 0.0;
}

fn isValidFontStyleAngleToken(tok: []const u8): bool {
    if (isCssMathFnToken(tok)) return true;
    const p = parseNumberAndUnit(tok);
    if (!p.ok) return false;
    if (std.ascii.eqlIgnoreCase(p.unit, "deg")) return p.num >= -90.0 && p.num <= 90.0;
    if (std.ascii.eqlIgnoreCase(p.unit, "grad")) return p.num >= -100.0 && p.num <= 100.0;
    if (std.ascii.eqlIgnoreCase(p.unit, "rad")) {
        const half_pi = std.math.pi / 2.0;
        return p.num >= -half_pi && p.num <= half_pi;
    }
    if (std.ascii.eqlIgnoreCase(p.unit, "turn")) return p.num >= -0.25 && p.num <= 0.25;
    return false;
}

fn isValidFontFaceDescriptorNative(alloc: std.mem.Allocator, key: []const u8, val: []const u8): bool {
    const trimmed = trimAscii(val);
    if (trimmed.len == 0) return false;
    if (containsCallIgnoreCase(trimmed, "var(") ||
        containsCallIgnoreCase(trimmed, "env(") ||
        containsCallIgnoreCase(trimmed, "attr(") ||
        containsCallIgnoreCase(trimmed, "random(") ||
        containsCallIgnoreCase(trimmed, "random-item(") ||
        containsCallIgnoreCase(trimmed, "if(") ||
        containsCallIgnoreCase(trimmed, "toggle(") ||
        containsCallIgnoreCase(trimmed, "first-valid(")) {
        return false;
    }
    const toks = splitCssTokens(alloc, trimmed);
    if (toks.len == 0) return false;

    if (std.ascii.eqlIgnoreCase(key, "font-weight")) {
        if (toks.len == 1) {
            const t0 = toks[0];
            if (std.ascii.eqlIgnoreCase(t0, "auto") || std.ascii.eqlIgnoreCase(t0, "normal") || std.ascii.eqlIgnoreCase(t0, "bold")) {
                return true;
            }
            return isValidFontWeightNumToken(t0);
        }
        if (toks.len == 2) {
            return isValidFontWeightNumToken(toks[0]) && isValidFontWeightNumToken(toks[1]);
        }
        return false;
    }

    if (std.ascii.eqlIgnoreCase(key, "font-stretch") || std.ascii.eqlIgnoreCase(key, "font-width")) {
        if (toks.len == 1) {
            const t0 = toks[0];
            const kw_list: [10][]const u8 = [
                "auto", "normal",
                "ultra-condensed", "extra-condensed", "condensed", "semi-condensed",
                "semi-expanded", "expanded", "extra-expanded", "ultra-expanded",
            ];
            for (kw of kw_list) {
                if (std.ascii.eqlIgnoreCase(t0, kw)) return true;
            }
            return isValidFontWidthPctToken(t0);
        }
        if (toks.len == 2) {
            return isValidFontWidthPctToken(toks[0]) && isValidFontWidthPctToken(toks[1]);
        }
        return false;
    }

    if (std.ascii.eqlIgnoreCase(key, "font-style")) {
        if (toks.len == 1) {
            const t0 = toks[0];
            return std.ascii.eqlIgnoreCase(t0, "auto") ||
                std.ascii.eqlIgnoreCase(t0, "normal") ||
                std.ascii.eqlIgnoreCase(t0, "italic") ||
                std.ascii.eqlIgnoreCase(t0, "oblique");
        }
        if (toks.len == 2) {
            return std.ascii.eqlIgnoreCase(toks[0], "oblique") && isValidFontStyleAngleToken(toks[1]);
        }
        if (toks.len == 3) {
            return std.ascii.eqlIgnoreCase(toks[0], "oblique") &&
                isValidFontStyleAngleToken(toks[1]) &&
                isValidFontStyleAngleToken(toks[2]);
        }
        return false;
    }

    return true;
}

fn isValidFontFaceDescriptor(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, key: []const u8, val: []const u8): bool {
    if (!isValidFontFaceDescriptorNative(alloc, key, val)) return false;
    const f = JS_GetPropertyStr(ctx, global_obj, "__capsurf_isValidFontFaceDescriptor");
    defer JS_FreeValue(ctx, f);
    if (JS_IsFunction(ctx, f)) {
        let args: [2]JSValue = [jsNewString(ctx, key), jsNewString(ctx, val)];
        defer {
            JS_FreeValue(ctx, args[0]);
            JS_FreeValue(ctx, args[1]);
        }
        const res = JS_Call(ctx, f, global_obj, 2, unsafe { @ptrCast(&args[0]) });
        defer JS_FreeValue(ctx, res);
        if (!jsIsException(res)) return jsToBool(ctx, res);
    }
    return true;
}

fn canonicalizeFontFaceDescriptor(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, key: []const u8, val: []const u8): []const u8 {
    if (res := callGlobalStr2(ctx, alloc, global_obj, "__capsurf_canonicalizeFontFaceDescriptor", key, val)) {
        return res;
    }
    return trimAscii(val);
}

fn canonicalizePageSize(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, raw: []const u8): []const u8 {
    const s = std.ascii.allocLowerString(alloc, trimAscii(raw)) catch return "";
    if (s.len == 0) return "";
    const toks = splitCssTokens(alloc, s);
    if (toks.len == 0 || toks.len > 2) return "";
    const page_sizes: [10][]const u8 = [ "a3", "a4", "a5", "b4", "b5", "jis-b4", "jis-b5", "letter", "legal", "ledger" ];
    let is_ps0 = false;
    for (ps of page_sizes) {
        if (std.mem.eql(u8, toks[0], ps)) { is_ps0 = true; break; }
    }
    const is_or0 = std.mem.eql(u8, toks[0], "portrait") || std.mem.eql(u8, toks[0], "landscape");
    if (toks.len == 1) {
        if (std.mem.eql(u8, toks[0], "auto") || is_or0 || is_ps0) return toks[0];
        if (toks[0][0] != '-' && std.mem.indexOfScalar(u8, toks[0], '%') == null &&
            callGlobalBool2(ctx, global_obj, "__capsurf_isValidCssValue", "width", toks[0], false)) {
            if (std.mem.eql(u8, toks[0], "0") || std.mem.eql(u8, toks[0], "+0")) return "0px";
            return toks[0];
        }
        return "";
    }
    const a = toks[0];
    const b = toks[1];
    let is_ps1 = false;
    for (ps of page_sizes) {
        if (std.mem.eql(u8, b, ps)) { is_ps1 = true; break; }
    }
    const is_or1 = std.mem.eql(u8, b, "portrait") || std.mem.eql(u8, b, "landscape");
    if (is_ps0 && is_or1) {
        if (std.mem.eql(u8, b, "portrait")) return a;
        return std.fmt.allocPrint(alloc, "{s} landscape", .{a}) catch "";
    }
    if (is_or0 && is_ps1) {
        if (std.mem.eql(u8, a, "portrait")) return b;
        return std.fmt.allocPrint(alloc, "{s} landscape", .{b}) catch "";
    }
    const a_ok = a[0] != '-' && std.mem.indexOfScalar(u8, a, '%') == null && !std.mem.eql(u8, a, "auto") &&
        callGlobalBool2(ctx, global_obj, "__capsurf_isValidCssValue", "width", a, false);
    const b_ok = b[0] != '-' && std.mem.indexOfScalar(u8, b, '%') == null && !std.mem.eql(u8, b, "auto") &&
        callGlobalBool2(ctx, global_obj, "__capsurf_isValidCssValue", "width", b, false);
    if (a_ok && b_ok) {
        const na = if (std.mem.eql(u8, a, "0") || std.mem.eql(u8, a, "+0")) "0px" else a;
        const nb = if (std.mem.eql(u8, b, "0") || std.mem.eql(u8, b, "+0")) "0px" else b;
        return std.fmt.allocPrint(alloc, "{s} {s}", .{ na, nb }) catch "";
    }
    return "";
}

fn canonicalizePageSizeOut(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, raw: []const u8, out: *([]const u8)) {
    out.* = canonicalizePageSize(ctx, alloc, global_obj, raw);
}

const SH_BW: [4][]const u8 = [ "border-top-width", "border-right-width", "border-bottom-width", "border-left-width" ];
const SH_BS: [4][]const u8 = [ "border-top-style", "border-right-style", "border-bottom-style", "border-left-style" ];
const SH_BC: [4][]const u8 = [ "border-top-color", "border-right-color", "border-bottom-color", "border-left-color" ];
const SH_OV: [2][]const u8 = [ "overflow-x", "overflow-y" ];

fn getShorthandLonghands4(key: []const u8): ([]const []const u8)? {
    if (std.mem.eql(u8, key, "border-width")) return &SH_BW;
    if (std.mem.eql(u8, key, "border-style")) return &SH_BS;
    if (std.mem.eql(u8, key, "border-color")) return &SH_BC;
    if (std.mem.eql(u8, key, "overflow")) return &SH_OV;
    return null;
}

fn getExpandShorthandLonghands(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, key: []const u8): ([][]const u8)? {
    const sh_map = JS_GetPropertyStr(ctx, global_obj, "__capsurf_shorthandLonghands");
    defer JS_FreeValue(ctx, sh_map);
    if (jsIsUndefined(sh_map) || jsIsNull(sh_map)) return null;
    const key_z = dupeZ(alloc, key) ?? return null;
    const arr = JS_GetPropertyStr(ctx, sh_map, key_z.ptr);
    defer JS_FreeValue(ctx, arr);
    if (!JS_IsArray(arr)) return null;
    const len_val = JS_GetPropertyStr(ctx, arr, "length");
    defer JS_FreeValue(ctx, len_val);
    let arr_len: u32 = 0;
    * = JS_ToUint32(ctx, &arr_len, len_val);
    let out = ManagedVec<[]const u8>.init(alloc);
    let i: u32 = 0;
    while (i < arr_len) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, arr, i);
        defer JS_FreeValue(ctx, item);
        if (s := jsValToAllocStr(ctx, alloc, item)) {
            out.push(s) catch {};
        }
    }
    return out.toOwnedSlice() catch null;
}

fn getExpandShorthandLonghandsOut(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, key: []const u8, out: *ManagedVec<[]const u8>): bool {
    const sh_map = JS_GetPropertyStr(ctx, global_obj, "__capsurf_shorthandLonghands");
    defer JS_FreeValue(ctx, sh_map);
    if (jsIsUndefined(sh_map) || jsIsNull(sh_map)) return false;
    const key_z = dupeZ(alloc, key) ?? return false;
    const arr = JS_GetPropertyStr(ctx, sh_map, key_z.ptr);
    defer JS_FreeValue(ctx, arr);
    if (!JS_IsArray(arr)) return false;
    const len_val = JS_GetPropertyStr(ctx, arr, "length");
    defer JS_FreeValue(ctx, len_val);
    let arr_len: u32 = 0;
    * = JS_ToUint32(ctx, &arr_len, len_val);
    let i: u32 = 0;
    while (i < arr_len) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, arr, i);
        defer JS_FreeValue(ctx, item);
        if (s := jsValToAllocStr(ctx, alloc, item)) {
            out.push(s) catch {};
        }
    }
    return true;
}

const ShorthandPair = struct {
    lh: []const u8,
    lv: []const u8,
};

fn callExpandShorthand(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, key: []const u8, val: []const u8): ([]ShorthandPair)? {
    const f = JS_GetPropertyStr(ctx, global_obj, "__capsurf_expandShorthand");
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return null;
    let args: [2]JSValue = [jsNewString(ctx, key), jsNewString(ctx, val)];
    defer {
        JS_FreeValue(ctx, args[0]);
        JS_FreeValue(ctx, args[1]);
    }
    const res = JS_Call(ctx, f, global_obj, 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(ctx, res);
    if (!JS_IsArray(res)) return null;
    const len_val = JS_GetPropertyStr(ctx, res, "length");
    defer JS_FreeValue(ctx, len_val);
    let arr_len: u32 = 0;
    * = JS_ToUint32(ctx, &arr_len, len_val);
    let out = ManagedVec<ShorthandPair>.init(alloc);
    let i: u32 = 0;
    while (i < arr_len) : (i += 1) {
        const pair = JS_GetPropertyUint32(ctx, res, i);
        defer JS_FreeValue(ctx, pair);
        if (!JS_IsArray(pair)) continue;
        const p0 = JS_GetPropertyUint32(ctx, pair, 0);
        defer JS_FreeValue(ctx, p0);
        const p1 = JS_GetPropertyUint32(ctx, pair, 1);
        defer JS_FreeValue(ctx, p1);
        const lh = jsValToAllocStr(ctx, alloc, p0) ?? continue;
        const lv = jsValToAllocStr(ctx, alloc, p1) ?? "";
        out.push(ShorthandPair{ lh: lh, lv: lv }) catch {};
    }
    return out.toOwnedSlice() catch null;
}

fn callExpandShorthandOut(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, key: []const u8, val: []const u8, out: *ManagedVec<ShorthandPair>): bool {
    const f = JS_GetPropertyStr(ctx, global_obj, "__capsurf_expandShorthand");
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return false;
    let args: [2]JSValue = [jsNewString(ctx, key), jsNewString(ctx, val)];
    defer {
        JS_FreeValue(ctx, args[0]);
        JS_FreeValue(ctx, args[1]);
    }
    const res = JS_Call(ctx, f, global_obj, 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(ctx, res);
    if (!JS_IsArray(res)) return false;
    const len_val = JS_GetPropertyStr(ctx, res, "length");
    defer JS_FreeValue(ctx, len_val);
    let arr_len: u32 = 0;
    * = JS_ToUint32(ctx, &arr_len, len_val);
    let i: u32 = 0;
    while (i < arr_len) : (i += 1) {
        const pair = JS_GetPropertyUint32(ctx, res, i);
        defer JS_FreeValue(ctx, pair);
        if (!JS_IsArray(pair)) continue;
        const p0 = JS_GetPropertyUint32(ctx, pair, 0);
        defer JS_FreeValue(ctx, p0);
        const p1 = JS_GetPropertyUint32(ctx, pair, 1);
        defer JS_FreeValue(ctx, p1);
        const lh = jsValToAllocStr(ctx, alloc, p0) ?? continue;
        const lv = jsValToAllocStr(ctx, alloc, p1) ?? "";
        out.push(ShorthandPair{ lh: lh, lv: lv }) catch {};
    }
    return true;
}
// ============================================================================

struct CssStyleDeclData {
    css_text: []u8,
    length: u32,
    has_length: bool,
    parent_rule: JSValue,
    extra_props: JSValue,
}

fn freeCssStyleDeclData(rt: *JSRuntime, ptr: *!?) {
    if (p := ptr) {
        let data = unsafe { @as(*CssStyleDeclData, @ptrCast(p)) };
        freeSliceAlloc(data.css_text);
        JS_FreeValueRT(rt, data.parent_rule);
        JS_FreeValueRT(rt, data.extra_props);
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_css_style_decl_finalizer(rt: *JSRuntime, val: JSValue) {
    freeCssStyleDeclData(rt, JS_GetOpaque(val, g_css_style_decl_class_id));
}

@c fn qjs_css_style_decl_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (p := JS_GetOpaque(val, g_css_style_decl_class_id)) {
        const data = unsafe { @as(*CssStyleDeclData, @ptrCast(p)) };
        JS_MarkValue(rt, data.parent_rule, mark_func);
        JS_MarkValue(rt, data.extra_props, mark_func);
    }
}

@c fn qjs_css_style_decl_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    const obj = JS_NewObjectClass(ctx, g_css_style_decl_class_id);
    if (jsIsException(obj)) return obj;
    const alloc = std.heap.c_allocator;
    // QuickJS opaque state object; released in qjs_css_style_decl_finalizer.
    let data = unsafe { alloc.create(CssStyleDeclData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    let empty: [0]u8 = [];
    data.* = CssStyleDeclData{
        css_text: empty[0..0],
        length: 0,
        has_length: false,
        parent_rule: jsNull(),
        extra_props: JS_NewObject(ctx),
    };
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

@c fn qjs_css_style_decl_proto_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (JS_GetOpaque(this_val, g_rule_style_decl_class_id) != null) {
        return qjs_rule_decl_item(ctx, this_val, argc, argv);
    }
    return jsNewString(ctx, "");
}

@c fn qjs_css_style_decl_proto_get_prop_val(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (JS_GetOpaque(this_val, g_rule_style_decl_class_id) != null) {
        return qjs_rule_decl_get_property_value(ctx, this_val, argc, argv);
    }
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const wm = JS_GetPropertyStr(ctx, global_obj, "__capsurf_inlineStyleLookup");
    defer JS_FreeValue(ctx, wm);
    if (wm.tag == JS_TAG_OBJECT) {
        const get_fn = JS_GetPropertyStr(ctx, wm, "get");
        defer JS_FreeValue(ctx, get_fn);
        if (JS_IsFunction(ctx, get_fn)) {
            let get_args: [1]JSValue = [this_val];
            const lookup_fn = JS_Call(ctx, get_fn, wm, 1, unsafe { @ptrCast(&get_args[0]) });
            defer JS_FreeValue(ctx, lookup_fn);
            if (JS_IsFunction(ctx, lookup_fn)) {
                const prop_arg = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
                let fn_args: [1]JSValue = [prop_arg];
                return JS_Call(ctx, lookup_fn, this_val, 1, unsafe { @ptrCast(&fn_args[0]) });
            }
        }
    }
    return jsNewString(ctx, "");
}

@c fn qjs_css_style_decl_proto_get_prop_pri(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (JS_GetOpaque(this_val, g_rule_style_decl_class_id) != null) {
        return qjs_rule_decl_get_property_priority(ctx, this_val, argc, argv);
    }
    return jsNewString(ctx, "");
}

@c fn qjs_css_style_decl_proto_set_prop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (JS_GetOpaque(this_val, g_rule_style_decl_class_id) != null) {
        return qjs_rule_decl_set_property(ctx, this_val, argc, argv);
    }
    return jsUndefined();
}

@c fn qjs_css_style_decl_proto_remove_prop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (JS_GetOpaque(this_val, g_rule_style_decl_class_id) != null) {
        return qjs_rule_decl_remove_property(ctx, this_val, argc, argv);
    }
    return jsNewString(ctx, "");
}

@c fn qjs_css_style_decl_proto_get_css_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (JS_GetOpaque(this_val, g_rule_style_decl_class_id) != null) {
        return qjs_rule_decl_get_css_text(ctx, this_val, 0, unsafe { @ptrCast(&this_val) });
    }
    if (p := JS_GetOpaque(this_val, g_css_style_decl_class_id)) {
        const data = unsafe { @as(*const CssStyleDeclData, @ptrCast(p)) };
        return jsNewString(ctx, data.css_text);
    }
    const v = JS_GetPropertyStr(ctx, this_val, "_cssText");
    if (jsIsUndefined(v) || jsIsNull(v) || !jsToBool(ctx, v)) {
        JS_FreeValue(ctx, v);
        return jsNewString(ctx, "");
    }
    return v;
}

@c fn qjs_css_style_decl_proto_set_css_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (JS_GetOpaque(this_val, g_rule_style_decl_class_id) != null) {
        return qjs_rule_decl_set_css_text(ctx, this_val, argc, argv);
    }
    const arg0 = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (p := JS_GetOpaque(this_val, g_css_style_decl_class_id)) {
        const s = if (jsIsNull(arg0) || jsIsUndefined(arg0)) dupSliceAlloc("") else (jsValToSliceHeap(ctx, arg0) ?? dupSliceAlloc(""));
        let data = unsafe { @as(*CssStyleDeclData, @ptrCast(p)) };
        freeSliceAlloc(data.css_text);
        data.css_text = s;
        return jsUndefined();
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const sp_fn = JS_GetPropertyStr(ctx, global, "__capsurf_style_proxy_set_css_text");
    defer JS_FreeValue(ctx, sp_fn);
    if (JS_IsFunction(ctx, sp_fn)) {
        let sargs: [2]JSValue = [this_val, arg0];
        const sr = unsafe { JS_Call(ctx, sp_fn, global, 2, @ptrCast(&sargs[0])) };
        if (jsIsException(sr)) return sr;
        const handled = jsToBool(ctx, sr);
        JS_FreeValue(ctx, sr);
        if (handled) return jsUndefined();
    }
    const s = if (jsIsNull(arg0) || jsIsUndefined(arg0)) dupSliceAlloc("") else (jsValToSliceHeap(ctx, arg0) ?? dupSliceAlloc(""));
    * = JS_SetPropertyStr(ctx, this_val, "_cssText", jsNewString(ctx, s));
    freeSliceAlloc(s);
    return jsUndefined();
}

@c fn qjs_css_style_decl_proto_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (JS_GetOpaque(this_val, g_rule_style_decl_class_id) != null) {
        return qjs_rule_decl_get_length(ctx, this_val, 0, unsafe { @ptrCast(&this_val) });
    }
    if (p := JS_GetOpaque(this_val, g_css_style_decl_class_id)) {
        const data = unsafe { @as(*const CssStyleDeclData, @ptrCast(p)) };
        return jsInt(@as(i32, @intCast(data.length)));
    }
    const v = JS_GetPropertyStr(ctx, this_val, "_length");
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return jsInt(0);
    let n: u32 = 0;
    * = JS_ToUint32(ctx, &n, v);
    return jsInt(@as(i32, @intCast(n)));
}

@c fn qjs_css_style_decl_proto_set_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const arg0 = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let n: u32 = 0;
    * = JS_ToUint32(ctx, &n, arg0);
    if (p := JS_GetOpaque(this_val, g_css_style_decl_class_id)) {
        let data = unsafe { @as(*CssStyleDeclData, @ptrCast(p)) };
        data.length = n;
        data.has_length = true;
        return jsUndefined();
    }
    * = JS_SetPropertyStr(ctx, this_val, "_length", jsInt(@as(i32, @intCast(n))));
    return jsUndefined();
}

@c fn qjs_css_style_decl_proto_get_parent_rule(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (JS_GetOpaque(this_val, g_rule_style_decl_class_id) != null) {
        return qjs_rule_decl_get_parent_rule(ctx, this_val, 0, unsafe { @ptrCast(&this_val) });
    }
    if (p := JS_GetOpaque(this_val, g_css_style_decl_class_id)) {
        const data = unsafe { @as(*const CssStyleDeclData, @ptrCast(p)) };
        return JS_DupValue(ctx, data.parent_rule);
    }
    const v = JS_GetPropertyStr(ctx, this_val, "_parentRule");
    if (jsIsUndefined(v) || jsIsNull(v)) {
        JS_FreeValue(ctx, v);
        return jsNull();
    }
    return v;
}

@c fn qjs_css_style_decl_proto_set_parent_rule(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const arg0 = if (argc >= 1) unsafe { argv[0] } else jsNull();
    if (p := JS_GetOpaque(this_val, g_rule_style_decl_class_id)) {
        let data = unsafe { @as(*RuleStyleDeclData, @ptrCast(p)) };
        JS_FreeValue(ctx, data.parent_rule);
        data.parent_rule = JS_DupValue(ctx, arg0);
        return jsUndefined();
    }
    if (p := JS_GetOpaque(this_val, g_css_style_decl_class_id)) {
        let data = unsafe { @as(*CssStyleDeclData, @ptrCast(p)) };
        JS_FreeValue(ctx, data.parent_rule);
        data.parent_rule = JS_DupValue(ctx, arg0);
        return jsUndefined();
    }
    * = JS_SetPropertyStr(ctx, this_val, "_parentRule", JS_DupValue(ctx, arg0));
    return jsUndefined();
}

@c fn qjs_css_style_decl_has_instance(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    const inst = unsafe { argv[0] };
    if (inst.tag != JS_TAG_OBJECT || jsIsNull(inst)) return jsBool(false);
    if (JS_GetOpaque(inst, g_css_style_decl_class_id) != null) return jsBool(true);
    if (JS_GetOpaque(inst, g_rule_style_decl_class_id) != null) return jsBool(true);

    const flag = JS_GetPropertyStr(ctx, inst, "_isCSSStyleDeclaration");
    defer JS_FreeValue(ctx, flag);
    if (jsToBool(ctx, flag)) return jsBool(true);

    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const ctor = JS_GetPropertyStr(ctx, global_obj, "CSSStyleDeclaration");
    defer JS_FreeValue(ctx, ctor);
    if (ctor.tag == JS_TAG_OBJECT) {
        const proto = JS_GetPropertyStr(ctx, ctor, "prototype");
        defer JS_FreeValue(ctx, proto);
        const obj_ctor = JS_GetPropertyStr(ctx, global_obj, "Object");
        defer JS_FreeValue(ctx, obj_ctor);
        const obj_proto = JS_GetPropertyStr(ctx, obj_ctor, "prototype");
        defer JS_FreeValue(ctx, obj_proto);
        const is_proto_of = JS_GetPropertyStr(ctx, obj_proto, "isPrototypeOf");
        defer JS_FreeValue(ctx, is_proto_of);
        if (JS_IsFunction(ctx, is_proto_of) && proto.tag == JS_TAG_OBJECT) {
            let args: [1]JSValue = [inst];
            const res = JS_Call(ctx, is_proto_of, proto, 1, unsafe { @ptrCast(&args[0]) });
            defer JS_FreeValue(ctx, res);
            if (!jsIsException(res) && jsToBool(ctx, res)) return jsBool(true);
        }
    }
    return jsBool(false);
}

// ============================================================================
// RuleStyleDeclaration (makeRuleStyleDeclaration)
// ============================================================================

struct RuleDeclEntry {
    key: []u8,
    name: []u8,
    value: []u8,
    priority: []u8,
    seq: u64,
}

struct RuleStyleDeclData {
    entries: ManagedVec<RuleDeclEntry>,
    decl_seq: u64,
    context: []u8,
    on_mutate: JSValue,
    parent_rule: JSValue,
    extra_props: JSValue,
    proto_obj: JSValue,
    sym_iterator_atom: u32,
    sym_to_string_tag_atom: u32,
}

fn freeRuleDeclEntry(entry: RuleDeclEntry) {
    freeSliceAlloc(entry.key);
    freeSliceAlloc(entry.name);
    freeSliceAlloc(entry.value);
    freeSliceAlloc(entry.priority);
}

fn freeRuleStyleDeclData(rt: *JSRuntime, ptr: *!?) {
    if (p := ptr) {
        let data = unsafe { @as(*RuleStyleDeclData, @ptrCast(p)) };
        for (entry of data.entries.items) {
            freeRuleDeclEntry(entry);
        }
        data.entries.deinit();
        freeSliceAlloc(data.context);
        JS_FreeValueRT(rt, data.on_mutate);
        JS_FreeValueRT(rt, data.parent_rule);
        JS_FreeValueRT(rt, data.extra_props);
        JS_FreeValueRT(rt, data.proto_obj);
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_rule_decl_finalizer(rt: *JSRuntime, val: JSValue) {
    freeRuleStyleDeclData(rt, JS_GetOpaque(val, g_rule_style_decl_class_id));
}

@c fn qjs_rule_decl_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (p := JS_GetOpaque(val, g_rule_style_decl_class_id)) {
        const data = unsafe { @as(*RuleStyleDeclData, @ptrCast(p)) };
        JS_MarkValue(rt, data.on_mutate, mark_func);
        JS_MarkValue(rt, data.parent_rule, mark_func);
        JS_MarkValue(rt, data.extra_props, mark_func);
        JS_MarkValue(rt, data.proto_obj, mark_func);
    }
}

fn ruleDataFindIdx(data: *const RuleStyleDeclData, key: []const u8): usize? {
    let i: usize = 0;
    while (i < data.entries.items.len) : (i += 1) {
        if (std.mem.eql(u8, data.entries.items[i].key, key)) return i;
    }
    return null;
}

fn ruleDataGet(data: *const RuleStyleDeclData, key: []const u8): RuleDeclEntry? {
    if (idx := ruleDataFindIdx(data, key)) {
        return data.entries.items[idx];
    }
    return null;
}

fn ruleDataHas(data: *const RuleStyleDeclData, key: []const u8): bool {
    return ruleDataFindIdx(data, key) != null;
}

fn ruleDataSet(data: *RuleStyleDeclData, key: []const u8, name: []const u8, value: []const u8, priority: []const u8) {
    data.decl_seq += 1;
    const seq = data.decl_seq;
    if (idx := ruleDataFindIdx(data, key)) {
        freeSliceAlloc(data.entries.items[idx].name);
        freeSliceAlloc(data.entries.items[idx].value);
        freeSliceAlloc(data.entries.items[idx].priority);
        data.entries.items[idx].name = dupSliceAlloc(name);
        data.entries.items[idx].value = dupSliceAlloc(value);
        data.entries.items[idx].priority = dupSliceAlloc(priority);
        data.entries.items[idx].seq = seq;
        return;
    }
    data.entries.push(RuleDeclEntry{
        key: dupSliceAlloc(key),
        name: dupSliceAlloc(name),
        value: dupSliceAlloc(value),
        priority: dupSliceAlloc(priority),
        seq: seq,
    }) catch {};
}

fn ruleDataDelete(data: *RuleStyleDeclData, key: []const u8): bool {
    if (idx := ruleDataFindIdx(data, key)) {
        if (old := data.entries.orderedRemove(idx)) {
            freeRuleDeclEntry(old);
        }
        return true;
    }
    return false;
}

fn ruleDataClear(data: *RuleStyleDeclData) {
    for (entry of data.entries.items) {
        freeRuleDeclEntry(entry);
    }
    data.entries.clearRetainingCapacity();
}

fn ruleNotify(ctx: *JSContext, data: *const RuleStyleDeclData) {
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    if (global_obj.tag == JS_TAG_OBJECT) {
        if (!JS_IsFunction(ctx, data.on_mutate)) {
            const ce_val = JS_GetPropertyStr(ctx, global_obj, "__capsurf_cssom_epoch");
            defer JS_FreeValue(ctx, ce_val);
            let ce: f64 = 0.0;
            * = JS_ToFloat64(ctx, &ce, ce_val);
            if (!std.math.isFinite(ce)) ce = 0.0;
            * = JS_SetPropertyStr(ctx, global_obj, "__capsurf_cssom_epoch", jsInt(@as(i32, @intFromFloat(ce)) + 1));
        }
        const de_val = JS_GetPropertyStr(ctx, global_obj, "__capsurf_domMutationEpoch");
        defer JS_FreeValue(ctx, de_val);
        let de: f64 = 0.0;
        * = JS_ToFloat64(ctx, &de, de_val);
        if (!std.math.isFinite(de)) de = 0.0;
        * = JS_SetPropertyStr(ctx, global_obj, "__capsurf_domMutationEpoch", jsInt(@as(i32, @intFromFloat(de)) + 1));
    }
    if (JS_IsFunction(ctx, data.on_mutate)) {
        const res = callZeroArgFn(ctx, data.on_mutate, jsUndefined());
        JS_FreeValue(ctx, res);
    } else if (data.parent_rule.tag == JS_TAG_OBJECT && !jsIsNull(data.parent_rule) && global_obj.tag == JS_TAG_OBJECT) {
        const notify_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_notifyRuleMutate");
        if (JS_IsFunction(ctx, notify_fn)) {
            let n_args: [1]JSValue = [data.parent_rule];
            const n_res = JS_Call(ctx, notify_fn, jsUndefined(), 1, unsafe { @ptrCast(&n_args[0]) });
            JS_FreeValue(ctx, n_res);
        }
        JS_FreeValue(ctx, notify_fn);
    }
}

fn isFontFaceSrcValidFormat(f_arg_in: []const u8): bool {
    const f_arg = trimAscii(f_arg_in);
    if (f_arg.len == 0) return false;
    if (f_arg.len >= 2 && ((f_arg[0] == '"' && f_arg[f_arg.len - 1] == '"') || (f_arg[0] == '\'' && f_arg[f_arg.len - 1] == '\''))) {
        const q = f_arg[0];
        if (std.mem.indexOfScalarPos(u8, f_arg, 1, q) == f_arg.len - 1) return true;
    }
    const fmts: [7][]const u8 = [ "collection", "opentype", "truetype", "woff", "woff2", "embedded-opentype", "svg" ];
    for (fm of fmts) {
        if (std.ascii.eqlIgnoreCase(f_arg, fm)) return true;
    }
    return false;
}

fn isFontFaceSrcValidTech(t_item_in: []const u8): bool {
    const t = trimAscii(t_item_in);
    const techs: [11][]const u8 = [
        "features-opentype", "features-aat", "features-graphite",
        "color-colrv0", "color-colrv1", "color-svg", "color-sbix", "color-cbdt",
        "variations", "palettes", "incremental",
    ];
    for (tc of techs) {
        if (std.ascii.eqlIgnoreCase(t, tc)) return true;
    }
    return false;
}

fn canonicalizeFontFaceSrc(alloc: std.mem.Allocator, val: []const u8): ([]const u8)? {
    const comps = splitTopLevelComma(alloc, val);
    let kept = ManagedVec<[]const u8>.init(alloc);
    for (comp_raw of comps) {
        const comp = trimAscii(comp_raw);
        if (comp.len == 0) continue;
        const toks = splitCssTokens(alloc, comp);
        if (toks.len == 0) continue;
        if (toks[0].len >= 7 && std.ascii.eqlIgnoreCase(toks[0][0..6], "local(") && toks[0][toks[0].len - 1] == ')') {
            if (toks.len != 1) continue;
            const inner = trimAscii(toks[0][6 .. toks[0].len - 1]);
            if (inner.len == 0) continue;
            if ((inner[0] == '"' && inner[inner.len - 1] == '"') || (inner[0] == '\'' && inner[inner.len - 1] == '\'')) {
                kept.push(comp) catch {};
            } else {
                const name_toks = splitCssTokens(alloc, inner);
                if (name_toks.len == 0) continue;
                if (name_toks.len == 1 && (std.ascii.eqlIgnoreCase(name_toks[0], "default") || isCssWide5(name_toks[0]))) continue;
                let all_ok = true;
                for (nt of name_toks) {
                    const c0 = nt[0];
                    if (!((c0 >= 'a' && c0 <= 'z') || (c0 >= 'A' && c0 <= 'Z') || c0 == '_' || c0 == '-')) {
                        all_ok = false;
                        break;
                    }
                    for (ch of nt) {
                        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')) {
                            all_ok = false;
                            break;
                        }
                    }
                    if (!all_ok) break;
                }
                if (all_ok) {
                    const joined = std.mem.join(alloc, " ", name_toks) catch continue;
                    const item = std.fmt.allocPrint(alloc, "local({s})", .{joined}) catch continue;
                    kept.push(item) catch {};
                }
            }
            continue;
        }
        const is_url = toks[0].len >= 5 && (std.ascii.eqlIgnoreCase(toks[0][0..4], "url(") || std.ascii.eqlIgnoreCase(toks[0][0..4], "src(")) && toks[0][toks[0].len - 1] == ')';
        if (!is_url) continue;
        const paren_pos = std.mem.indexOfScalar(u8, toks[0], '(') orelse continue;
        const u_inner = trimAscii(toks[0][paren_pos + 1 .. toks[0].len - 1]);
        if (u_inner.len == 0) continue;
        let url_end: usize = 0;
        if (u_inner[0] == '"' || u_inner[0] == '\'') {
            const q = u_inner[0];
            let qi: usize = 1;
            let closed = false;
            while (qi < u_inner.len) {
                if (u_inner[qi] == '\\' && qi + 1 < u_inner.len) {
                    qi += 2;
                    continue;
                }
                if (u_inner[qi] == q) {
                    url_end = qi + 1;
                    closed = true;
                    break;
                }
                qi += 1;
            }
            if (!closed) continue;
        } else {
            let ui: usize = 0;
            let bad = false;
            while (ui < u_inner.len) : (ui += 1) {
                const ch = u_inner[ui];
                if (isWs(ch)) break;
                if (ch == '"' || ch == '\'' || ch == '(' || ch == ')') {
                    bad = true;
                    break;
                }
            }
            if (bad || ui == 0) continue;
            url_end = ui;
        }
        const u_rest = trimAscii(u_inner[url_end..]);
        if (u_rest.len > 0) {
            const mod_toks = splitCssTokens(alloc, u_rest);
            if (mod_toks.len == 0) continue;
            let seen_mods = ManagedVec<[]const u8>.init(alloc);
            let mods_ok = true;
            for (mt of mod_toks) {
                const mp_opt = std.mem.indexOfScalar(u8, mt, '(');
                if (mp_opt == null) {
                    mods_ok = false;
                    break;
                }
                const mp = mp_opt.?;
                if (mp == 0 || mt[mt.len - 1] != ')') {
                    mods_ok = false;
                    break;
                }
                const mod_name = mt[0..mp];
                const mn0 = mod_name[0];
                if (!((mn0 >= 'a' && mn0 <= 'z') || (mn0 >= 'A' && mn0 <= 'Z') || mn0 == '_' || mn0 == '-' || mn0 >= 0x80)) {
                    mods_ok = false;
                    break;
                }
                for (mc of mod_name) {
                    if (!((mc >= 'a' && mc <= 'z') || (mc >= 'A' && mc <= 'Z') || (mc >= '0' && mc <= '9') || mc == '_' || mc == '-' || mc >= 0x80)) {
                        mods_ok = false;
                        break;
                    }
                }
                if (!mods_ok) break;
                let pdepth: i32 = 0;
                let mquote: u8 = 0;
                let mi: usize = mp;
                while (mi < mt.len) : (mi += 1) {
                    const mc = mt[mi];
                    if (mquote != 0) {
                        if (mc == '\\' && mi + 1 < mt.len) {
                            mi += 1;
                            continue;
                        }
                        if (mc == mquote) mquote = 0;
                    } else if (mc == '"' || mc == '\'') {
                        mquote = mc;
                    } else if (mc == '(') {
                        pdepth += 1;
                    } else if (mc == ')') {
                        pdepth -= 1;
                        if (pdepth < 0 || (pdepth == 0 && mi + 1 < mt.len)) {
                            mods_ok = false;
                            break;
                        }
                    }
                }
                if (!mods_ok || pdepth != 0 || mquote != 0) {
                    mods_ok = false;
                    break;
                }
                const lname = std.ascii.allocLowerString(alloc, mod_name) catch {
                    mods_ok = false;
                    break;
                };
                let dup = false;
                for (prev_m of seen_mods.items) {
                    if (std.mem.eql(u8, prev_m, lname)) {
                        dup = true;
                        break;
                    }
                }
                if (dup) {
                    mods_ok = false;
                    break;
                }
                seen_mods.push(lname) catch {};
            }
            if (!mods_ok) continue;
        }
        let ok = true;
        let seen_fmt = false;
        let seen_tech = false;
        let norm_toks = ManagedVec<[]const u8>.init(alloc);
        norm_toks.push(toks[0]) catch {};
        let ti: usize = 1;
        while (ti < toks.len) : (ti += 1) {
            const tk = toks[ti];
            if (tk.len >= 8 && std.ascii.eqlIgnoreCase(tk[0..7], "format(") && tk[tk.len - 1] == ')' && !seen_fmt && !seen_tech) {
                seen_fmt = true;
                if (!isFontFaceSrcValidFormat(tk[7 .. tk.len - 1])) {
                    ok = false;
                    break;
                }
                norm_toks.push(tk) catch {};
            } else if (tk.len >= 6 && std.ascii.eqlIgnoreCase(tk[0..5], "tech(") && tk[tk.len - 1] == ')' && !seen_tech) {
                seen_tech = true;
                const t_items = splitTopLevelComma(alloc, tk[5 .. tk.len - 1]);
                if (t_items.len == 0) {
                    ok = false;
                    break;
                }
                let lower_items = ManagedVec<[]const u8>.init(alloc);
                for (x of t_items) {
                    if (!isFontFaceSrcValidTech(x)) {
                        ok = false;
                        break;
                    }
                    const lx = std.ascii.allocLowerString(alloc, trimAscii(x)) catch "";
                    lower_items.push(lx) catch {};
                }
                if (!ok) break;
                const tj = std.mem.join(alloc, ", ", lower_items.items) catch "";
                const t_str = std.fmt.allocPrint(alloc, "tech({s})", .{tj}) catch tk;
                norm_toks.push(t_str) catch {};
            } else {
                ok = false;
                break;
            }
        }
        if (ok) {
            const comp_out = std.mem.join(alloc, " ", norm_toks.items) catch continue;
            kept.push(comp_out) catch {};
        }
    }
    if (kept.items.len == 0) return null;
    return std.mem.join(alloc, ", ", kept.items) catch null;
}

fn ruleParseInitial(ctx: *JSContext, global_obj: JSValue, data: *RuleStyleDeclData, text: []const u8) {
    if (text.len == 0) return;
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    let decls = ManagedVec<[]const u8>.init(alloc);
    getSplitCssDeclarations(ctx, alloc, global_obj, text, &decls);
    for (d_raw of decls.items) {
        const d = trimAscii(d_raw);
        if (d.len == 0) continue;
        const colon = std.mem.indexOfScalar(u8, d, ':') orelse continue;
        if (colon == 0) continue;
        const raw_name = trimAscii(d[0..colon]);
        const stripped = stripImportantSuffix(d[colon + 1 ..]);
        const v0 = stripped.value;
        const priority: []const u8 = if (stripped.important) "important" else "";

        let lower_name = std.ascii.allocLowerString(alloc, raw_name) catch raw_name;
        if (std.mem.eql(u8, lower_name, "-webkit-appearance")) lower_name = "appearance";
        if (std.mem.eql(u8, data.context, "font-face")) {
            if (std.mem.startsWith(u8, raw_name, "--")) continue;
            if (!isFontFaceDescriptor(alloc, lower_name)) continue;
            if (containsCallIgnoreCase(v0, "var(")) continue;
            if (std.mem.eql(u8, lower_name, "font-width")) {
                lower_name = "font-stretch";
            }
        }
        if (std.mem.eql(u8, data.context, "keyframe")) {
            if (stripped.important || std.mem.eql(u8, lower_name, "animation") ||
                (std.mem.startsWith(u8, lower_name, "animation-") &&
                 !std.mem.eql(u8, lower_name, "animation-timing-function") &&
                 !std.mem.eql(u8, lower_name, "animation-composition"))) {
                continue;
            }
        }
        if (std.mem.eql(u8, data.context, "page") && std.mem.eql(u8, lower_name, "transform")) continue;
        const v1 = if (std.mem.eql(u8, data.context, "font-face") && std.mem.eql(u8, lower_name, "src"))
            (canonicalizeFontFaceSrc(alloc, v0) orelse continue)
        else
            v0;
        if (std.mem.eql(u8, data.context, "font-face") && std.mem.eql(u8, raw_name, "font-display")) {
            const vl = std.ascii.allocLowerString(alloc, v1) catch "";
            if (!std.mem.eql(u8, vl, "auto") && !std.mem.eql(u8, vl, "block") && !std.mem.eql(u8, vl, "swap") &&
                !std.mem.eql(u8, vl, "fallback") && !std.mem.eql(u8, vl, "optional")) {
                continue;
            }
        }
        if (std.mem.eql(u8, data.context, "font-face") && std.mem.eql(u8, lower_name, "size-adjust")) {
            if (!isValidPercentage(v1)) continue;
        }
        let v2 = v1;
        if (std.mem.eql(u8, data.context, "font-face") &&
            (std.mem.eql(u8, lower_name, "ascent-override") || std.mem.eql(u8, lower_name, "descent-override") || std.mem.eql(u8, lower_name, "line-gap-override"))) {
            const vt = std.ascii.allocLowerString(alloc, trimAscii(v1)) catch "";
            if (!std.mem.eql(u8, vt, "normal") && !isValidPercentage(vt)) continue;
            v2 = vt;
        }
        let v3 = v2;
        if (std.mem.eql(u8, data.context, "font-face") &&
            (std.mem.eql(u8, lower_name, "font-stretch") || std.mem.eql(u8, lower_name, "font-weight") || std.mem.eql(u8, lower_name, "font-style"))) {
            if (!isValidFontFaceDescriptor(ctx, alloc, global_obj, lower_name, v2)) continue;
            let ff_out: []const u8 = trimAscii(v2);
            * = callGlobalStr2Out(ctx, alloc, global_obj, "__capsurf_canonicalizeFontFaceDescriptor", lower_name, v2, &ff_out);
            v3 = ff_out;
        }
        let v4 = v3;
        if (std.mem.eql(u8, data.context, "page") && std.mem.eql(u8, lower_name, "size")) {
            let ps_out: []const u8 = "";
            canonicalizePageSizeOut(ctx, alloc, global_obj, v3, &ps_out);
            if (ps_out.len == 0) continue;
            v4 = ps_out;
        }
        let v5 = v4;
        if (std.mem.eql(u8, data.context, "page") && std.mem.eql(u8, lower_name, "page-orientation")) {
            const po = std.ascii.allocLowerString(alloc, trimAscii(v4)) catch "";
            if (!std.mem.eql(u8, po, "upright") && !std.mem.eql(u8, po, "rotate-left") && !std.mem.eql(u8, po, "rotate-right")) continue;
            v5 = po;
        }
        if (!std.mem.eql(u8, data.context, "page") && (std.mem.eql(u8, lower_name, "size") || std.mem.eql(u8, lower_name, "page-orientation"))) {
            continue;
        }
        const key = if (std.mem.startsWith(u8, raw_name, "--")) raw_name else lower_name;
        if (std.mem.eql(u8, key, "--")) continue;
        if (!std.mem.startsWith(u8, key, "--") && hasInvalidVarCall(v5)) continue;
        if (!std.mem.startsWith(u8, key, "--") && containsCallIgnoreCase(v5, "env(") && !isValidEnvCalls(v5)) continue;
        if (!std.mem.startsWith(u8, key, "--") && hasUnquotedBracesAndInvalidBlock(v5)) continue;
        if (std.mem.eql(u8, data.context, "style") && !std.mem.startsWith(u8, key, "--") &&
            !isCssWideKeyword(trimAscii(v5)) &&
            !containsCallIgnoreCase(v5, "var(") && !containsCallIgnoreCase(v5, "env(") &&
            !containsCallIgnoreCase(v5, "attr(") &&
            !containsCallIgnoreCase(v5, "random-item(") && !containsCallIgnoreCase(v5, "random(") && !containsCallIgnoreCase(v5, "ident(") &&
            !callGlobalBool2(ctx, global_obj, "__capsurf_isValidCssValue", key, v5, true)) {
            continue;
        }
        const should_expand = ((std.mem.eql(u8, data.context, "page") || std.mem.eql(u8, data.context, "margin")) &&
            (std.mem.eql(u8, key, "margin") || std.mem.eql(u8, key, "padding"))) ||
            (std.mem.eql(u8, data.context, "style") && std.mem.eql(u8, key, "columns"));
        if (should_expand) {
            let expanded = ManagedVec<ShorthandPair>.init(alloc);
            if (callExpandShorthandOut(ctx, alloc, global_obj, key, v5, &expanded)) {
                * = ruleDataDelete(data, key);
                for (pair of expanded.items) {
                    ruleDataSet(data, pair.lh, pair.lh, pair.lv, priority);
                }
                continue;
            }
        }
        let v6 = v5;
        if (std.mem.eql(u8, data.context, "style") && !std.mem.startsWith(u8, key, "--")) {
            const pre_v5 = if (containsCallIgnoreCase(v5, "calc-mix(")) cmSimplifyAll(alloc, v5) else v5;
            v6 = pre_v5;
            let norm_out: []const u8 = pre_v5;
            if (callGlobalStr2Out(ctx, alloc, global_obj, "__capsurf_normalizeCssValue", key, pre_v5, &norm_out)) {
                if (containsCallIgnoreCase(norm_out, "url(\"\"") || containsCallIgnoreCase(norm_out, "url(\"'")) {
                    if (unwrapped := callGlobalStr1(ctx, alloc, global_obj, "__capsurf_normalizeCssUrlCalls", norm_out)) {
                        norm_out = unwrapped;
                    }
                }
                v6 = norm_out;
            }
        }
        const entry_name = if (std.mem.eql(u8, key, "appearance")) "appearance" else raw_name;
        ruleDataSet(data, key, entry_name, v6, priority);
    }
}

fn ruleGetPropertyPriorityInternal(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, data: *const RuleStyleDeclData, prop: []const u8): []const u8 {
    const p = trimAscii(prop);
    let key = if (std.mem.startsWith(u8, p, "--")) p else (std.ascii.allocLowerString(alloc, p) catch p);
    if (alias := lookupLegacyAlias(key)) key = alias;
    if (entry := ruleDataGet(data, key)) return entry.priority;
    if (std.mem.eql(u8, key, "all")) {
        return "";
    }
    if (lhs := getExpandShorthandLonghands(ctx, alloc, global_obj, key)) {
        let pri: ([]const u8)? = null;
        for (lh of lhs) {
            const ep = if (e := ruleDataGet(data, lh)) e.priority else "";
            if (cur_pri := pri) {
                if (!std.mem.eql(u8, cur_pri, ep)) return "";
            } else {
                pri = ep;
            }
        }
        return pri orelse "";
    }
    return "";
}

fn ruleGetSideFromBoxShorthand(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, data: *const RuleStyleDeclData, shorthand: []const u8, side_idx: usize): ([]const u8)? {
    const entry = ruleDataGet(data, shorthand) orelse return null;
    const parts = splitCssTokens(alloc, trimAscii(entry.value));
    if (parts.len == 1) return serializeCssValue(ctx, alloc, global_obj, parts[0]);
    if (parts.len == 2) {
        if (side_idx == 0 || side_idx == 2) return serializeCssValue(ctx, alloc, global_obj, parts[0]);
        return serializeCssValue(ctx, alloc, global_obj, parts[1]);
    }
    if (parts.len == 3) {
        if (side_idx == 0) return serializeCssValue(ctx, alloc, global_obj, parts[0]);
        if (side_idx == 2) return serializeCssValue(ctx, alloc, global_obj, parts[2]);
        return serializeCssValue(ctx, alloc, global_obj, parts[1]);
    }
    if (parts.len == 4) {
        return serializeCssValue(ctx, alloc, global_obj, parts[side_idx]);
    }
    return null;
}

fn ruleGetPropertyValueInternal(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, data: *const RuleStyleDeclData, prop: []const u8): []const u8 {
    const p = trimAscii(prop);
    let key = if (std.mem.startsWith(u8, p, "--")) p else (std.ascii.allocLowerString(alloc, p) catch p);
    if (alias := lookupLegacyAlias(key)) key = alias;
    if (std.mem.eql(u8, data.context, "font-face") && std.mem.eql(u8, key, "font-width")) key = "font-stretch";
    if (std.mem.eql(u8, data.context, "margin") && std.mem.eql(u8, key, "size")) return "";
    if (entry := ruleDataGet(data, key)) {
        if (std.mem.startsWith(u8, key, "--")) return entry.value;
        return serializeCssValue(ctx, alloc, global_obj, entry.value);
    }
    if (std.mem.eql(u8, key, "margin-top")) {
        if (v := ruleGetSideFromBoxShorthand(ctx, alloc, global_obj, data, "margin", 0)) return v;
    } else if (std.mem.eql(u8, key, "margin-right")) {
        if (v := ruleGetSideFromBoxShorthand(ctx, alloc, global_obj, data, "margin", 1)) return v;
    } else if (std.mem.eql(u8, key, "margin-bottom")) {
        if (v := ruleGetSideFromBoxShorthand(ctx, alloc, global_obj, data, "margin", 2)) return v;
    } else if (std.mem.eql(u8, key, "margin-left")) {
        if (v := ruleGetSideFromBoxShorthand(ctx, alloc, global_obj, data, "margin", 3)) return v;
    } else if (std.mem.eql(u8, key, "padding-top")) {
        if (v := ruleGetSideFromBoxShorthand(ctx, alloc, global_obj, data, "padding", 0)) return v;
    } else if (std.mem.eql(u8, key, "padding-right")) {
        if (v := ruleGetSideFromBoxShorthand(ctx, alloc, global_obj, data, "padding", 1)) return v;
    } else if (std.mem.eql(u8, key, "padding-bottom")) {
        if (v := ruleGetSideFromBoxShorthand(ctx, alloc, global_obj, data, "padding", 2)) return v;
    } else if (std.mem.eql(u8, key, "padding-left")) {
        if (v := ruleGetSideFromBoxShorthand(ctx, alloc, global_obj, data, "padding", 3)) return v;
    }
    if (b_entry := ruleDataGet(data, "border")) {
        if (std.mem.startsWith(u8, key, "border-")) {
            const bv = std.ascii.allocLowerString(alloc, trimAscii(b_entry.value)) catch "";
            if (isCssWide5(bv)) return bv;
        }
    }
    if (longhands := getShorthandLonghands4(key)) {
        let pri: ([]const u8)? = null;
        let vals = ManagedVec<[]const u8>.init(alloc);
        for (lh_key of longhands) {
            const entry = ruleDataGet(data, lh_key) orelse return "";
            if (cur_pri := pri) {
                if (!std.mem.eql(u8, cur_pri, entry.priority)) return "";
            } else {
                pri = entry.priority;
            }
            let sv: []const u8 = "";
            serializeCssValueOut(ctx, alloc, global_obj, entry.value, &sv);
            vals.push(sv) catch {};
        }
        if (vals.items.len == 4) {
            const v0 = vals.items[0];
            const v1 = vals.items[1];
            const v2 = vals.items[2];
            const v3 = vals.items[3];
            if (std.mem.eql(u8, v0, v1) && std.mem.eql(u8, v1, v2) && std.mem.eql(u8, v2, v3)) return v0;
            if (std.mem.eql(u8, v0, v2) && std.mem.eql(u8, v1, v3)) return std.fmt.allocPrint(alloc, "{s} {s}", .{ v0, v1 }) catch "";
            if (std.mem.eql(u8, v1, v3)) return std.fmt.allocPrint(alloc, "{s} {s} {s}", .{ v0, v1, v2 }) catch "";
            return std.fmt.allocPrint(alloc, "{s} {s} {s} {s}", .{ v0, v1, v2, v3 }) catch "";
        }
        if (vals.items.len == 2 && std.mem.eql(u8, vals.items[0], vals.items[1])) {
            return vals.items[0];
        }
        return std.mem.join(alloc, " ", vals.items) catch "";
    }
    if (std.mem.eql(u8, key, "all")) {
        return "";
    }
    let lhs_list = ManagedVec<[]const u8>.init(alloc);
    if (getExpandShorthandLonghandsOut(ctx, alloc, global_obj, key, &lhs_list)) {
        const ser_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_serializeShorthandMap");
        defer JS_FreeValue(ctx, ser_fn);
        if (JS_IsFunction(ctx, ser_fn) && lhs_list.items.len > 0) {
            const pri0 = if (e0 := ruleDataGet(data, lhs_list.items[0])) e0.priority else "";
            let i: usize = 1;
            while (i < lhs_list.items.len) : (i += 1) {
                const pi = if (ei := ruleDataGet(data, lhs_list.items[i])) ei.priority else "";
                if (!std.mem.eql(u8, pi, pri0)) {
                    return "";
                }
            }
            if (std.mem.eql(u8, key, "font")) {
                const first_v = if (e0 := ruleDataGet(data, lhs_list.items[0])) e0.value else "";
                const expected_fv: []const u8 = if (isCssWide5(first_v)) first_v else "normal";
                let fv_lhs = ManagedVec<[]const u8>.init(alloc);
                if (getExpandShorthandLonghandsOut(ctx, alloc, global_obj, "font-variant", &fv_lhs)) {
                    for (lh of fv_lhs.items) {
                        if (std.mem.eql(u8, lh, "font-variant-caps")) continue;
                        if (fe := ruleDataGet(data, lh)) {
                            if (!std.ascii.eqlIgnoreCase(fe.value, expected_fv) || !std.mem.eql(u8, fe.priority, pri0)) return "";
                        }
                    }
                }
            }
            const map_obj = JS_NewObject(ctx);
            defer JS_FreeValue(ctx, map_obj);
            for (lh of lhs_list.items) {
                let lv: []const u8 = "";
                if (le := ruleDataGet(data, lh)) {
                    serializeCssValueOut(ctx, alloc, global_obj, le.value, &lv);
                }
                if (lh_z := dupeZ(alloc, lh)) {
                    * = JS_SetPropertyStr(ctx, map_obj, lh_z.ptr, jsNewString(ctx, lv));
                }
            }
            let args: [2]JSValue = [jsNewString(ctx, key), map_obj];
            defer JS_FreeValue(ctx, args[0]);
            const res = JS_Call(ctx, ser_fn, global_obj, 2, unsafe { @ptrCast(&args[0]) });
            defer JS_FreeValue(ctx, res);
            return jsValToAllocStr(ctx, alloc, res) ?? "";
        }
    }
    return "";
}

fn ruleGetPropertyValueOut(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, data: *const RuleStyleDeclData, prop: []const u8, out: *([]const u8)) {
    out.* = ruleGetPropertyValueInternal(ctx, alloc, global_obj, data, prop);
}

fn ruleRemovePropertyInternal(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, data: *RuleStyleDeclData, prop: []const u8): []const u8 {
    const p = trimAscii(prop);
    let key = if (std.mem.startsWith(u8, p, "--")) p else (std.ascii.allocLowerString(alloc, p) catch p);
    if (alias := lookupLegacyAlias(key)) key = alias;
    let prev: []const u8 = "";
    if (std.mem.eql(u8, key, "all")) {
        if (ae := ruleDataGet(data, "all")) {
            prev = unsafe { alloc.dupe(u8, ae.value) } catch "";
            * = ruleDataDelete(data, "all");
        }
        let i: usize = 0;
        while (i < data.entries.items.len) {
            const k = data.entries.items[i].key;
            if (!std.mem.startsWith(u8, k, "--") && !std.mem.eql(u8, k, "direction") && !std.mem.eql(u8, k, "unicode-bidi")) {
                if (prev.len == 0) prev = unsafe { alloc.dupe(u8, data.entries.items[i].value) } catch "";
                if (old := data.entries.orderedRemove(i)) {
                    freeRuleDeclEntry(old);
                }
            } else {
                i += 1;
            }
        }
        ruleNotify(ctx, data);
        return prev;
    }
    if (e := ruleDataGet(data, key)) {
        prev = unsafe { alloc.dupe(u8, e.value) } catch "";
        * = ruleDataDelete(data, key);
    }
    if (longhands := getShorthandLonghands4(key)) {
        for (lh_key of longhands) {
            if (e := ruleDataGet(data, lh_key)) {
                if (prev.len == 0) prev = unsafe { alloc.dupe(u8, e.value) } catch "";
                * = ruleDataDelete(data, lh_key);
            }
        }
    }
    if (lhs := getExpandShorthandLonghands(ctx, alloc, global_obj, key)) {
        for (lh_key of lhs) {
            if (e := ruleDataGet(data, lh_key)) {
                if (prev.len == 0) prev = unsafe { alloc.dupe(u8, e.value) } catch "";
                * = ruleDataDelete(data, lh_key);
            }
        }
    }
    ruleNotify(ctx, data);
    return prev;
}

fn ruleSetPropertyInternal(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, data: *RuleStyleDeclData, prop: []const u8, val_in: ([]const u8)?, priority_in: ([]const u8)?) {
    const p = trimAscii(prop);
    if (p.len == 0) return;
    if (pri := priority_in) {
        if (pri.len > 0 && !std.ascii.eqlIgnoreCase(pri, "important") && !std.ascii.eqlIgnoreCase(pri, "!important")) {
            return;
        }
    }
    const is_important = if (pri := priority_in) (std.ascii.eqlIgnoreCase(pri, "important") || std.ascii.eqlIgnoreCase(pri, "!important")) else false;
    if (std.mem.eql(u8, data.context, "keyframe") && is_important) return;
    const p_priority: []const u8 = if (is_important) "important" else "";

    const v0 = if (vi := val_in) trimAscii(vi) else "";
    if (v0.len == 0) {
        * = ruleRemovePropertyInternal(ctx, alloc, global_obj, data, p);
        return;
    }
    let key = if (std.mem.startsWith(u8, p, "--")) p else (std.ascii.allocLowerString(alloc, p) catch p);
    let is_legacy_alias = false;
    if (alias := lookupLegacyAlias(key)) {
        is_legacy_alias = true;
        key = alias;
    }
    if (std.mem.eql(u8, data.context, "font-face")) {
        if (std.mem.startsWith(u8, p, "--")) return;
        if (!isFontFaceDescriptor(alloc, key)) return;
        if (containsCallIgnoreCase(v0, "var(") || containsCallIgnoreCase(v0, "attr(")) return;
        if (std.mem.eql(u8, key, "font-width")) key = "font-stretch";
    }
    let v = v0;
    if (!std.mem.startsWith(u8, p, "--")) {
        if (hasInvalidVarCall(v0)) return;
        if (std.mem.eql(u8, data.context, "page") && std.mem.eql(u8, key, "size")) {
            let cs: []const u8 = "";
            canonicalizePageSizeOut(ctx, alloc, global_obj, v0, &cs);
            if (cs.len == 0) return;
            v = cs;
        } else if (std.mem.eql(u8, data.context, "page") && std.mem.eql(u8, key, "page-orientation")) {
            const po = std.ascii.allocLowerString(alloc, v0) catch "";
            if (!std.mem.eql(u8, po, "upright") && !std.mem.eql(u8, po, "rotate-left") && !std.mem.eql(u8, po, "rotate-right")) return;
            v = po;
        } else if (std.mem.eql(u8, data.context, "font-face") &&
            (std.mem.eql(u8, key, "font-stretch") || std.mem.eql(u8, key, "font-weight") || std.mem.eql(u8, key, "font-style"))) {
            if (!isValidFontFaceDescriptor(ctx, alloc, global_obj, key, v0)) return;
            let ff_out: []const u8 = trimAscii(v0);
            * = callGlobalStr2Out(ctx, alloc, global_obj, "__capsurf_canonicalizeFontFaceDescriptor", key, v0, &ff_out);
            v = ff_out;
        } else {
            if (!callGlobalBool2(ctx, global_obj, "__capsurf_isValidCssValue", key, v0, true)) return;
            const pre_v0 = if (containsCallIgnoreCase(v0, "calc-mix(")) cmSimplifyAll(alloc, v0) else v0;
            v = pre_v0;
            let norm_out: []const u8 = pre_v0;
            if (callGlobalStr2Out(ctx, alloc, global_obj, "__capsurf_normalizeCssValue", key, pre_v0, &norm_out)) {
                if (containsCallIgnoreCase(norm_out, "url(\"\"") || containsCallIgnoreCase(norm_out, "url(\"'")) {
                    if (unwrapped := callGlobalStr1(ctx, alloc, global_obj, "__capsurf_normalizeCssUrlCalls", norm_out)) {
                        norm_out = unwrapped;
                    }
                }
                v = norm_out;
            }
        }
    }
    if (std.mem.eql(u8, data.context, "margin") && std.mem.eql(u8, key, "size")) return;
    if (std.mem.eql(u8, data.context, "page") && std.mem.eql(u8, key, "transform")) return;
    if (std.mem.eql(u8, data.context, "keyframe") && (std.mem.eql(u8, key, "animation") ||
        (std.mem.startsWith(u8, key, "animation-") &&
         !std.mem.eql(u8, key, "animation-timing-function") &&
         !std.mem.eql(u8, key, "animation-composition")))) {
        return;
    }

    let expanded = ManagedVec<ShorthandPair>.init(alloc);
    if (longhands := getShorthandLonghands4(key)) {
        for (lh_key of longhands) {
            ruleDataSet(data, lh_key, lh_key, v, p_priority);
        }
    } else if (callExpandShorthandOut(ctx, alloc, global_obj, key, v, &expanded)) {
        * = ruleDataDelete(data, key);
        for (pair of expanded.items) {
            ruleDataSet(data, pair.lh, pair.lh, pair.lv, p_priority);
        }
        if (std.mem.eql(u8, key, "font")) {
            const fv_val: []const u8 = if (isCssWide5(v)) v else "normal";
            let fv_lhs = ManagedVec<[]const u8>.init(alloc);
            if (getExpandShorthandLonghandsOut(ctx, alloc, global_obj, "font-variant", &fv_lhs)) {
                for (lh_key of fv_lhs.items) {
                    if (std.mem.eql(u8, lh_key, "font-variant-caps")) continue;
                    ruleDataSet(data, lh_key, lh_key, fv_val, p_priority);
                }
            }
        }
        ruleNotify(ctx, data);
        return;
    }

    const entry_name = if (std.mem.startsWith(u8, p, "--")) p else if (is_legacy_alias) key else p;
    ruleDataSet(data, key, entry_name, v, p_priority);
    if (std.mem.eql(u8, key, "font") && !containsCallIgnoreCase(v, "var(")) {
        const fv_val: []const u8 = if (isCssWide5(v)) v else "normal";
        let fv_lhs = ManagedVec<[]const u8>.init(alloc);
        if (getExpandShorthandLonghandsOut(ctx, alloc, global_obj, "font-variant", &fv_lhs)) {
            for (lh_key of fv_lhs.items) {
                ruleDataSet(data, lh_key, lh_key, fv_val, p_priority);
            }
        }
    }
    ruleNotify(ctx, data);
}

fn ruleGetOrderedIndices(alloc: std.mem.Allocator, data: *const RuleStyleDeclData): []usize {
    let idxs = unsafe { alloc.alloc(usize, data.entries.items.len) } catch {
        let empty: [0]usize = [];
        return empty[0..0];
    };
    let i: usize = 0;
    while (i < data.entries.items.len) : (i += 1) {
        idxs[i] = i;
    }
    if (std.mem.eql(u8, data.context, "font-face") && idxs.len > 1) {
        // Simple insertion sort by key
        let j: usize = 1;
        while (j < idxs.len) : (j += 1) {
            const cur = idxs[j];
            let k = j;
            while (k > 0 && std.mem.order(u8, data.entries.items[idxs[k - 1]].key, data.entries.items[cur].key) == .gt) : (k -= 1) {
                idxs[k] = idxs[k - 1];
            }
            idxs[k] = cur;
        }
    }
    return idxs;
}

fn ruleSerializeDecls(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, data: *const RuleStyleDeclData): []const u8 {
    let parts = ManagedVec<[]const u8>.init(alloc);
    const idxs = ruleGetOrderedIndices(alloc, data);

    let collapse_margin = false;
    if (std.mem.eql(u8, data.context, "page")) {
        if (mt := ruleDataGet(data, "margin-top")) {
            if (mr := ruleDataGet(data, "margin-right")) {
                if (mb := ruleDataGet(data, "margin-bottom")) {
                    if (ml := ruleDataGet(data, "margin-left")) {
                        if (std.mem.eql(u8, mr.priority, mt.priority) &&
                            std.mem.eql(u8, mb.priority, mt.priority) &&
                            std.mem.eql(u8, ml.priority, mt.priority)) {
                            collapse_margin = true;
                        }
                    }
                }
            }
        }
    }
    let margin_emitted = false;

    let collapse_overflow = false;
    if (ox := ruleDataGet(data, "overflow-x")) {
        if (oy := ruleDataGet(data, "overflow-y")) {
            if (std.mem.eql(u8, ox.priority, oy.priority)) collapse_overflow = true;
        }
    }
    let overflow_emitted = false;

    let collapse_gap = false;
    if (rg := ruleDataGet(data, "row-gap")) {
        if (cg := ruleDataGet(data, "column-gap")) {
            if (std.mem.eql(u8, rg.priority, cg.priority)) {
                let rgv: []const u8 = "";
                serializeCssValueOut(ctx, alloc, global_obj, rg.value, &rgv);
                let cgv: []const u8 = "";
                serializeCssValueOut(ctx, alloc, global_obj, cg.value, &cgv);
                if ((!isCssWide5(rgv) && !isCssWide5(cgv)) || std.ascii.eqlIgnoreCase(rgv, cgv)) {
                    collapse_gap = true;
                }
            }
        }
    }
    let gap_emitted = false;

    for (idx of idxs) {
        const entry = data.entries.items[idx];
        const k = entry.key;
        if (collapse_margin && (std.mem.eql(u8, k, "margin-top") || std.mem.eql(u8, k, "margin-right") ||
            std.mem.eql(u8, k, "margin-bottom") || std.mem.eql(u8, k, "margin-left"))) {
            if (!margin_emitted) {
                margin_emitted = true;
                let mv: []const u8 = "";
                ruleGetPropertyValueOut(ctx, alloc, global_obj, data, "margin", &mv);
                const mp = if (mt := ruleDataGet(data, "margin-top")) mt.priority else "";
                const s = if (mp.len > 0)
                    (std.fmt.allocPrint(alloc, "margin: {s} !{s}", .{ mv, mp }) catch "")
                else
                    (std.fmt.allocPrint(alloc, "margin: {s}", .{mv}) catch "");
                parts.push(s) catch {};
            }
            continue;
        }
        if (collapse_overflow && (std.mem.eql(u8, k, "overflow-x") || std.mem.eql(u8, k, "overflow-y"))) {
            if (!overflow_emitted) {
                overflow_emitted = true;
                let ov: []const u8 = "";
                ruleGetPropertyValueOut(ctx, alloc, global_obj, data, "overflow", &ov);
                const op = if (ox := ruleDataGet(data, "overflow-x")) ox.priority else "";
                const s = if (op.len > 0)
                    (std.fmt.allocPrint(alloc, "overflow: {s} !{s}", .{ ov, op }) catch "")
                else
                    (std.fmt.allocPrint(alloc, "overflow: {s}", .{ov}) catch "");
                parts.push(s) catch {};
            }
            continue;
        }
        if (collapse_gap && (std.mem.eql(u8, k, "row-gap") || std.mem.eql(u8, k, "column-gap"))) {
            if (!gap_emitted) {
                gap_emitted = true;
                let gv: []const u8 = "";
                ruleGetPropertyValueOut(ctx, alloc, global_obj, data, "gap", &gv);
                const gp = if (rg := ruleDataGet(data, "row-gap")) rg.priority else "";
                const s = if (gp.len > 0)
                    (std.fmt.allocPrint(alloc, "gap: {s} !{s}", .{ gv, gp }) catch "")
                else
                    (std.fmt.allocPrint(alloc, "gap: {s}", .{gv}) catch "");
                parts.push(s) catch {};
            }
            continue;
        }
        let v: []const u8 = "";
        serializeCssValueOut(ctx, alloc, global_obj, entry.value, &v);
        const name = if (std.mem.startsWith(u8, entry.name, "--"))
            entry.name
        else
            (std.ascii.allocLowerString(alloc, entry.name) catch entry.name);
        const s = if (entry.priority.len > 0)
            (std.fmt.allocPrint(alloc, "{s}: {s} !{s}", .{ name, v, entry.priority }) catch "")
        else
            (std.fmt.allocPrint(alloc, "{s}: {s}", .{ name, v }) catch "");
        parts.push(s) catch {};
    }
    if (parts.items.len == 0) return "";
    const joined = std.mem.join(alloc, "; ", parts.items) catch return "";
    return std.fmt.allocPrint(alloc, "{s};", .{joined}) catch joined;
}

// ============================================================================
// RuleStyleDeclaration JS Methods
// ============================================================================

@c fn qjs_rule_decl_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = argc;
    * = argv;
    const p = JS_GetOpaque(this_val, g_rule_style_decl_class_id) orelse return jsInt(0);
    const data = unsafe { @as(*const RuleStyleDeclData, @ptrCast(p)) };
    return jsInt(@as(i32, @intCast(data.entries.items.len)));
}

@c fn qjs_rule_decl_get_parent_rule(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const p = JS_GetOpaque(this_val, g_rule_style_decl_class_id) orelse return jsNull();
    const data = unsafe { @as(*const RuleStyleDeclData, @ptrCast(p)) };
    return JS_DupValue(ctx, data.parent_rule);
}

@c fn qjs_rule_decl_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const p = JS_GetOpaque(this_val, g_rule_style_decl_class_id) orelse return jsNewString(ctx, "");
    const data = unsafe { @as(*const RuleStyleDeclData, @ptrCast(p)) };
    let idx: u32 = 0;
    if (argc >= 1) {
        * = JS_ToUint32(ctx, &idx, unsafe { argv[0] });
    }
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const idxs = ruleGetOrderedIndices(alloc, data);
    if (@as(usize, idx) >= idxs.len) return jsNewString(ctx, "");
    const entry = data.entries.items[idxs[idx]];
    const out = if (entry.name.len > 0) entry.name else entry.key;
    return jsNewString(ctx, out);
}

@c fn qjs_rule_decl_get_property_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const p = JS_GetOpaque(this_val, g_rule_style_decl_class_id) orelse return jsNewString(ctx, "");
    const data = unsafe { @as(*const RuleStyleDeclData, @ptrCast(p)) };
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const prop = if (argc >= 1) (jsValToAllocStr(ctx, alloc, unsafe { argv[0] }) ?? "") else "";
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    return jsNewString(ctx, ruleGetPropertyValueInternal(ctx, alloc, global_obj, data, prop));
}

@c fn qjs_rule_decl_get_seq(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const p = JS_GetOpaque(this_val, g_rule_style_decl_class_id) orelse return jsInt(0);
    const data = unsafe { @as(*const RuleStyleDeclData, @ptrCast(p)) };
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const prop = if (argc >= 1) (jsValToAllocStr(ctx, alloc, unsafe { argv[0] }) ?? "") else "";
    const pt = trimAscii(prop);
    let key = if (std.mem.startsWith(u8, pt, "--")) pt else (std.ascii.allocLowerString(alloc, pt) catch pt);
    if (alias := lookupLegacyAlias(key)) key = alias;
    if (entry := ruleDataGet(data, key)) return jsInt(@as(i32, @intCast(entry.seq)));
    return jsInt(0);
}

@c fn qjs_rule_decl_get_property_priority(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const p = JS_GetOpaque(this_val, g_rule_style_decl_class_id) orelse return jsNewString(ctx, "");
    const data = unsafe { @as(*const RuleStyleDeclData, @ptrCast(p)) };
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const prop = if (argc >= 1) (jsValToAllocStr(ctx, alloc, unsafe { argv[0] }) ?? "") else "";
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    return jsNewString(ctx, ruleGetPropertyPriorityInternal(ctx, alloc, global_obj, data, prop));
}

@c fn qjs_rule_decl_set_property(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const p = JS_GetOpaque(this_val, g_rule_style_decl_class_id) orelse return jsUndefined();
    let data = unsafe { @as(*RuleStyleDeclData, @ptrCast(p)) };
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const prop = if (argc >= 1) (jsValToAllocStr(ctx, alloc, unsafe { argv[0] }) ?? "") else "";
    const val: ([]const u8)? = if (argc >= 2) jsValToAllocStr(ctx, alloc, unsafe { argv[1] }) else null;
    const pri: ([]const u8)? = if (argc >= 3) jsValToAllocStr(ctx, alloc, unsafe { argv[2] }) else null;
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    ruleSetPropertyInternal(ctx, alloc, global_obj, data, prop, val, pri);
    return jsUndefined();
}

@c fn qjs_rule_decl_remove_property(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const p = JS_GetOpaque(this_val, g_rule_style_decl_class_id) orelse return jsNewString(ctx, "");
    let data = unsafe { @as(*RuleStyleDeclData, @ptrCast(p)) };
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const prop = if (argc >= 1) (jsValToAllocStr(ctx, alloc, unsafe { argv[0] }) ?? "") else "";
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    return jsNewString(ctx, ruleRemovePropertyInternal(ctx, alloc, global_obj, data, prop));
}

@c fn qjs_rule_decl_get_css_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const p = JS_GetOpaque(this_val, g_rule_style_decl_class_id) orelse return jsNewString(ctx, "");
    const data = unsafe { @as(*const RuleStyleDeclData, @ptrCast(p)) };
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    return jsNewString(ctx, ruleSerializeDecls(ctx, alloc, global_obj, data));
}

@c fn qjs_rule_decl_set_css_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const p = JS_GetOpaque(this_val, g_rule_style_decl_class_id) orelse return jsUndefined();
    let data = unsafe { @as(*RuleStyleDeclData, @ptrCast(p)) };
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const text = if (argc >= 1) (jsValToAllocStr(ctx, alloc, unsafe { argv[0] }) ?? "") else "";
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    ruleDataClear(data);
    ruleParseInitial(ctx, global_obj, data, text);
    ruleNotify(ctx, data);
    return jsUndefined();
}

@c fn qjs_rule_decl_iterator(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const arr = JS_NewArray(ctx);
    if (p := JS_GetOpaque(this_val, g_rule_style_decl_class_id)) {
        const data = unsafe { @as(*const RuleStyleDeclData, @ptrCast(p)) };
        let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
        defer arena.deinit();
        const alloc = arena.allocator();
        const idxs = ruleGetOrderedIndices(alloc, data);
        let i: u32 = 0;
        for (idx of idxs) {
            const entry = data.entries.items[idx];
            const out = if (entry.name.len > 0) entry.name else entry.key;
            * = JS_SetPropertyUint32(ctx, arr, i, jsNewString(ctx, out));
            i += 1;
        }
    }
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const sym_ctor = JS_GetPropertyStr(ctx, global_obj, "Symbol");
    defer JS_FreeValue(ctx, sym_ctor);
    const sym_iter = JS_GetPropertyStr(ctx, sym_ctor, "iterator");
    defer JS_FreeValue(ctx, sym_iter);
    const iter_atom = JS_ValueToAtom(ctx, sym_iter);
    defer JS_FreeAtom(ctx, iter_atom);
    const iter_fn = JS_GetProperty(ctx, arr, iter_atom);
    defer JS_FreeValue(ctx, iter_fn);
    if (JS_IsFunction(ctx, iter_fn)) {
        const it = callZeroArgFn(ctx, iter_fn, arr);
        JS_FreeValue(ctx, arr);
        return it;
    }
    return arr;
}

// ============================================================================
// RuleStyleDeclaration Exotic Traps (Proxy replacement)
// ============================================================================

fn isBuiltinDeclMethodOrProp(prop: []const u8): bool {
    return std.mem.eql(u8, prop, "_isCSSStyleDeclaration") ||
        std.mem.eql(u8, prop, "length") ||
        std.mem.eql(u8, prop, "parentRule") ||
        std.mem.eql(u8, prop, "item") ||
        std.mem.eql(u8, prop, "getPropertyValue") ||
        std.mem.eql(u8, prop, "__capsurf_getSeq") ||
        std.mem.eql(u8, prop, "getPropertyPriority") ||
        std.mem.eql(u8, prop, "setProperty") ||
        std.mem.eql(u8, prop, "removeProperty") ||
        std.mem.eql(u8, prop, "cssText");
}

@c fn qjs_rule_decl_get_own_property(ctx: *JSContext, desc: (*JSPropertyDescriptor)?, obj: JSValue, prop_atom: u32): i32 {
    const ptr = JS_GetOpaque(obj, g_rule_style_decl_class_id) orelse return 0;
    const data = unsafe { @as(*const RuleStyleDeclData, @ptrCast(ptr)) };

    let len: usize = 0;
    const cstr = JS_AtomToCStringLen(ctx, &len, prop_atom);
    if (cstr == null) return 0;
    defer JS_FreeCString(ctx, cstr);
    const prop = unsafe { cstr.?[0..len] };

    if (entry := ruleDataGet(data, prop)) {
        if (d := desc) {
            d.flags = JS_PROP_C_W_E;
            d.value = jsNewString(ctx, entry.value);
            d.getter = jsUndefined();
            d.setter = jsUndefined();
        }
        return 1;
    }
    if (std.mem.eql(u8, prop, "_isCSSStyleDeclaration")) {
        if (d := desc) {
            d.flags = JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE;
            d.value = jsBool(true);
            d.getter = jsUndefined();
            d.setter = jsUndefined();
        }
        return 1;
    }
    if (std.mem.eql(u8, prop, "_parentRule")) {
        if (d := desc) {
            d.flags = JS_PROP_C_W_E;
            d.value = JS_DupValue(ctx, data.parent_rule);
            d.getter = jsUndefined();
            d.setter = jsUndefined();
        }
        return 1;
    }
    if (isBuiltinDeclMethodOrProp(prop)) {
        if (d := desc) {
            const v = qjs_rule_decl_get_property(ctx, obj, prop_atom, obj);
            d.flags = JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE;
            d.value = v;
            d.getter = jsUndefined();
            d.setter = jsUndefined();
        }
        return 1;
    }
    const extra_v = JS_GetProperty(ctx, data.extra_props, prop_atom);
    if (!jsIsUndefined(extra_v)) {
        if (d := desc) {
            d.flags = JS_PROP_C_W_E;
            d.value = extra_v;
            d.getter = jsUndefined();
            d.setter = jsUndefined();
        } else {
            JS_FreeValue(ctx, extra_v);
        }
        return 1;
    }
    JS_FreeValue(ctx, extra_v);
    return 0;
}

@c fn qjs_rule_decl_get_own_property_names(ctx: *JSContext, ptab: *([*]JSPropertyEnum!?), plen: *u32, obj: JSValue): i32 {
    const ptr = JS_GetOpaque(obj, g_rule_style_decl_class_id);
    if (ptr == null) {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    }
    const data = unsafe { @as(*const RuleStyleDeclData, @ptrCast(ptr.?)) };
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const idxs = ruleGetOrderedIndices(alloc, data);
    const count = idxs.len;
    if (count == 0) {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    }
    const tab_bytes = count * @sizeOf(JSPropertyEnum);
    const raw_tab = js_malloc(ctx, tab_bytes);
    if (raw_tab == null) return -1;
    const tab = unsafe { @as([*]JSPropertyEnum!, @ptrCast(raw_tab.?)) };
    let i: usize = 0;
    for (idx of idxs) {
        const key = data.entries.items[idx].key;
        const key_z = dupeZ(alloc, key) ?? "";
        unsafe {
            tab[i].is_enumerable = true;
            tab[i].atom = JS_NewAtom(ctx, key_z.ptr);
        }
        i += 1;
    }
    unsafe {
        plen.* = @as(u32, @intCast(count));
        ptab.* = tab;
    }
    return 0;
}

@c fn qjs_rule_decl_has_property(ctx: *JSContext, obj: JSValue, atom: u32): i32 {
    const ptr = JS_GetOpaque(obj, g_rule_style_decl_class_id) orelse return 0;
    const data = unsafe { @as(*const RuleStyleDeclData, @ptrCast(ptr)) };
    if (atom == data.sym_iterator_atom || atom == data.sym_to_string_tag_atom) return 1;

    let len: usize = 0;
    const cstr = JS_AtomToCStringLen(ctx, &len, atom);
    if (cstr == null) return 0;
    defer JS_FreeCString(ctx, cstr);
    const prop = unsafe { cstr.?[0..len] };

    if (std.mem.eql(u8, prop, "_isCSSStyleDeclaration") || std.mem.eql(u8, prop, "_parentRule")) return 1;
    if (std.mem.startsWith(u8, prop, "_")) {
        const ev = JS_GetProperty(ctx, data.extra_props, atom);
        defer JS_FreeValue(ctx, ev);
        return if (!jsIsUndefined(ev)) 1 else 0;
    }
    if (isBuiltinDeclMethodOrProp(prop)) return 1;
    if (std.mem.startsWith(u8, prop, "--")) return 0;
    if (std.mem.startsWith(u8, prop, "webkit-") || std.mem.startsWith(u8, prop, "moz-") ||
        std.mem.startsWith(u8, prop, "ms-") || std.mem.startsWith(u8, prop, "o-")) {
        return 0;
    }
    if (std.mem.indexOfScalar(u8, prop, '-') == null) {
        if ((std.mem.startsWith(u8, prop, "moz") && prop.len > 3 && prop[3] >= 'A' && prop[3] <= 'Z') ||
            (std.mem.startsWith(u8, prop, "ms") && prop.len > 2 && prop[2] >= 'A' && prop[2] <= 'Z') ||
            (std.mem.startsWith(u8, prop, "o") && prop.len > 1 && prop[1] >= 'A' && prop[1] <= 'Z')) {
            return 0;
        }
    }
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    if (std.mem.eql(u8, data.context, "font-face")) {
        return if (isFontFaceDescriptor(alloc, prop)) 1 else 0;
    }
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    return if (isCssPropertySupported(ctx, global_obj, prop)) 1 else 0;
}

@c fn qjs_rule_decl_get_property(ctx: *JSContext, obj: JSValue, atom: u32, receiver: JSValue): JSValue {
    * = receiver;
    const ptr = JS_GetOpaque(obj, g_rule_style_decl_class_id) orelse return jsUndefined();
    const data = unsafe { @as(*const RuleStyleDeclData, @ptrCast(ptr)) };

    if (atom == data.sym_iterator_atom) {
        return JS_NewCFunction2(ctx, qjs_rule_decl_iterator, "[Symbol.iterator]", 0, JS_CFUNC_generic, 0);
    }
    if (atom == data.sym_to_string_tag_atom) {
        return jsNewString(ctx, "CSSStyleDeclaration");
    }

    let len: usize = 0;
    const cstr = JS_AtomToCStringLen(ctx, &len, atom);
    if (cstr == null) return jsUndefined();
    defer JS_FreeCString(ctx, cstr);
    const prop = unsafe { cstr.?[0..len] };

    if (std.mem.eql(u8, prop, "_isCSSStyleDeclaration")) return jsBool(true);
    if (std.mem.eql(u8, prop, "_parentRule") || std.mem.eql(u8, prop, "parentRule")) {
        return JS_DupValue(ctx, data.parent_rule);
    }
    if (std.mem.eql(u8, prop, "length")) return jsInt(@as(i32, @intCast(data.entries.items.len)));
    if (std.mem.eql(u8, prop, "cssText")) {
        return qjs_rule_decl_get_css_text(ctx, obj, 0, unsafe { @ptrCast(&obj) });
    }
    if (std.mem.eql(u8, prop, "item")) {
        return JS_NewCFunction2(ctx, qjs_rule_decl_item, "item", 1, JS_CFUNC_generic, 0);
    }
    if (std.mem.eql(u8, prop, "getPropertyValue")) {
        return JS_NewCFunction2(ctx, qjs_rule_decl_get_property_value, "getPropertyValue", 1, JS_CFUNC_generic, 0);
    }
    if (std.mem.eql(u8, prop, "getPropertyPriority")) {
        return JS_NewCFunction2(ctx, qjs_rule_decl_get_property_priority, "getPropertyPriority", 1, JS_CFUNC_generic, 0);
    }
    if (std.mem.eql(u8, prop, "setProperty")) {
        return JS_NewCFunction2(ctx, qjs_rule_decl_set_property, "setProperty", 3, JS_CFUNC_generic, 0);
    }
    if (std.mem.eql(u8, prop, "removeProperty")) {
        return JS_NewCFunction2(ctx, qjs_rule_decl_remove_property, "removeProperty", 1, JS_CFUNC_generic, 0);
    }
    if (std.mem.eql(u8, prop, "__capsurf_getSeq")) {
        return JS_NewCFunction2(ctx, qjs_rule_decl_get_seq, "__capsurf_getSeq", 1, JS_CFUNC_generic, 0);
    }
    if (std.mem.startsWith(u8, prop, "_")) {
        return JS_GetProperty(ctx, data.extra_props, atom);
    }

    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);

    if (std.mem.eql(u8, prop, "cssFloat") || std.mem.eql(u8, prop, "float")) {
        return jsNewString(ctx, ruleGetPropertyValueInternal(ctx, alloc, global_obj, data, "float"));
    }
    if (std.mem.eql(u8, prop, "webkitTransform")) {
        return jsNewString(ctx, ruleGetPropertyValueInternal(ctx, alloc, global_obj, data, "-webkit-transform"));
    }
    if (std.mem.eql(u8, prop, "transform")) {
        return jsNewString(ctx, ruleGetPropertyValueInternal(ctx, alloc, global_obj, data, "transform"));
    }

    const is_custom = std.mem.startsWith(u8, prop, "--");
    const allow_prop = if (std.mem.eql(u8, data.context, "font-face"))
        isFontFaceDescriptor(alloc, prop)
    else
        (is_custom || isCssPropertySupported(ctx, global_obj, prop));

    if (!allow_prop) {
        const extra = JS_GetProperty(ctx, data.extra_props, atom);
        if (!jsIsUndefined(extra)) return extra;
        JS_FreeValue(ctx, extra);
        if (data.proto_obj.tag == JS_TAG_OBJECT) {
            return JS_GetProperty(ctx, data.proto_obj, atom);
        }
        return jsUndefined();
    }

    const kebab = cssPropCamelToKebab(alloc, prop);
    let val: []const u8 = "";
    ruleGetPropertyValueOut(ctx, alloc, global_obj, data, kebab, &val);
    if (val.len == 0 && is_custom) {
        ruleGetPropertyValueOut(ctx, alloc, global_obj, data, prop, &val);
    }
    if (std.mem.eql(u8, data.context, "page") && std.mem.eql(u8, kebab, "size") && val.len > 0) {
        const vl = std.ascii.allocLowerString(alloc, val) catch val;
        if (std.mem.endsWith(u8, vl, " portrait")) {
            const base = vl[0 .. vl.len - 9];
            const page_sizes: [10][]const u8 = [ "a3", "a4", "a5", "b4", "b5", "jis-b4", "jis-b5", "letter", "legal", "ledger" ];
            for (ps of page_sizes) {
                if (std.mem.eql(u8, base, ps)) return jsNewString(ctx, base);
            }
        }
    }
    return jsNewString(ctx, val);
}

@c fn qjs_rule_decl_set_property_trap(ctx: *JSContext, obj: JSValue, atom: u32, value: JSValue, receiver: JSValue, flags: i32): i32 {
    * = receiver;
    * = flags;
    const ptr = JS_GetOpaque(obj, g_rule_style_decl_class_id) orelse return 0;
    let data = unsafe { @as(*RuleStyleDeclData, @ptrCast(ptr)) };

    if (atom == data.sym_iterator_atom || atom == data.sym_to_string_tag_atom) {
        * = JS_DefinePropertyValue(ctx, data.extra_props, atom, JS_DupValue(ctx, value), JS_PROP_C_W_E);
        return 1;
    }

    let len: usize = 0;
    const cstr = JS_AtomToCStringLen(ctx, &len, atom);
    if (cstr == null) return 0;
    defer JS_FreeCString(ctx, cstr);
    const prop = unsafe { cstr.?[0..len] };

    if (std.mem.eql(u8, prop, "_parentRule")) {
        JS_FreeValue(ctx, data.parent_rule);
        data.parent_rule = JS_DupValue(ctx, value);
        return 1;
    }
    if (std.mem.startsWith(u8, prop, "_")) {
        * = JS_DefinePropertyValue(ctx, data.extra_props, atom, JS_DupValue(ctx, value), JS_PROP_C_W_E);
        return 1;
    }
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);

    if (std.mem.eql(u8, prop, "cssText")) {
        const text = jsValToAllocStr(ctx, alloc, value) ?? "";
        ruleDataClear(data);
        ruleParseInitial(ctx, global_obj, data, text);
        ruleNotify(ctx, data);
        return 1;
    }

    const kebab = cssPropCamelToKebab(alloc, prop);
    const val: ([]const u8)? = jsValToAllocStr(ctx, alloc, value);
    ruleSetPropertyInternal(ctx, alloc, global_obj, data, kebab, val, null);
    return 1;
}

let RULE_DECL_EXOTIC: JSClassExoticMethods = JSClassExoticMethods{
    get_own_property: qjs_rule_decl_get_own_property,
    get_own_property_names: qjs_rule_decl_get_own_property_names,
    delete_property: null,
    define_own_property: null,
    has_property: unsafe { @ptrCast(@constCast(&qjs_rule_decl_has_property)) },
    get_property: unsafe { @ptrCast(@constCast(&qjs_rule_decl_get_property)) },
    set_property: unsafe { @ptrCast(@constCast(&qjs_rule_decl_set_property_trap)) },
};

// ============================================================================
// __capsurf_makeRuleStyleDeclaration
// ============================================================================

@c fn qjs_make_rule_style_declaration(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    const initial_text = if (argc >= 1) (jsValToAllocStr(ctx, alloc, unsafe { argv[0] }) ?? "") else "";
    const ctx_str_in = if (argc >= 2) (jsValToAllocStr(ctx, alloc, unsafe { argv[1] }) ?? "") else "";
    const ctx_str = if (ctx_str_in.len > 0) ctx_str_in else "style";
    const parent_rule = if (argc >= 3) unsafe { argv[2] } else jsNull();
    const on_mutate = if (argc >= 4) unsafe { argv[3] } else jsUndefined();

    const obj = JS_NewObjectClass(ctx, g_rule_style_decl_class_id);
    if (jsIsException(obj)) return obj;

    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);

    let proto = jsUndefined();
    const ctor = JS_GetPropertyStr(ctx, global_obj, "CSSStyleDeclaration");
    if (ctor.tag == JS_TAG_OBJECT) {
        proto = JS_GetPropertyStr(ctx, ctor, "prototype");
        if (proto.tag == JS_TAG_OBJECT) {
            * = JS_SetPrototype(ctx, obj, proto);
        }
    }
    JS_FreeValue(ctx, ctor);

    const sym_ctor = JS_GetPropertyStr(ctx, global_obj, "Symbol");
    defer JS_FreeValue(ctx, sym_ctor);
    const sym_iter = JS_GetPropertyStr(ctx, sym_ctor, "iterator");
    defer JS_FreeValue(ctx, sym_iter);
    const sym_tag = JS_GetPropertyStr(ctx, sym_ctor, "toStringTag");
    defer JS_FreeValue(ctx, sym_tag);

    let data = unsafe { std.heap.c_allocator.create(RuleStyleDeclData) } catch {
        JS_FreeValue(ctx, proto);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = RuleStyleDeclData{
        entries: ManagedVec<RuleDeclEntry>.init(std.heap.c_allocator),
        decl_seq: 0,
        context: dupSliceAlloc(ctx_str),
        on_mutate: JS_DupValue(ctx, on_mutate),
        parent_rule: JS_DupValue(ctx, parent_rule),
        extra_props: JS_NewObject(ctx),
        proto_obj: proto,
        sym_iterator_atom: JS_ValueToAtom(ctx, sym_iter),
        sym_to_string_tag_atom: JS_ValueToAtom(ctx, sym_tag),
    };
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });

    if (initial_text.len > 0) {
        ruleParseInitial(ctx, global_obj, data, initial_text);
    }
    return obj;
}

// ============================================================================
// Registration
// ============================================================================

@c fn qjs_css_style_decl_prop_getter(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    return JS_GetPropertyStr(ctx, global_obj, "__capsurf_CSSStyleDeclaration");
}

@c fn qjs_css_style_decl_prop_setter(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const new_cls = unsafe { argv[0] };
    if (new_cls.tag != JS_TAG_OBJECT) return jsUndefined();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const base_cls = JS_GetPropertyStr(ctx, global_obj, "__capsurf_CSSStyleDeclaration");
    defer JS_FreeValue(ctx, base_cls);
    if (new_cls.u.uint64 == base_cls.u.uint64 && new_cls.tag == base_cls.tag) return jsUndefined();
    const new_proto = JS_GetPropertyStr(ctx, new_cls, "prototype");
    defer JS_FreeValue(ctx, new_proto);
    const base_proto = JS_GetPropertyStr(ctx, base_cls, "prototype");
    defer JS_FreeValue(ctx, base_proto);
    if (new_proto.tag == JS_TAG_OBJECT && base_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, new_proto, base_proto);
    }
    return jsUndefined();
}

fn installCssStyleDeclarationProperty(ctx: *JSContext, target_obj: JSValue) {
    if (target_obj.tag != JS_TAG_OBJECT) return;
    const atom = JS_NewAtom(ctx, "CSSStyleDeclaration");
    defer JS_FreeAtom(ctx, atom);
    const getter = JS_NewCFunction2(ctx, qjs_css_style_decl_prop_getter, "get CSSStyleDeclaration", 0, JS_CFUNC_generic, 0);
    const setter = JS_NewCFunction2(ctx, qjs_css_style_decl_prop_setter, "set CSSStyleDeclaration", 1, JS_CFUNC_generic, 0);
    * = JS_DefinePropertyGetSet(ctx, target_obj, atom, getter, setter, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
}

pub fn registerCssStyleDeclClass(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    webidlEnsureClassId(rt, &g_css_style_decl_class_id);
    let def = JSClassDef{
        class_name: "CSSStyleDeclaration",
        finalizer: qjs_css_style_decl_finalizer,
        gc_mark: qjs_css_style_decl_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_css_style_decl_class_id, &def);
    webidlRegisterDescriptor(g_css_style_decl_class_id, 0, "CSSStyleDeclaration");

    webidlEnsureClassId(rt, &g_rule_style_decl_class_id);
    let rdef = JSClassDef{
        class_name: "CSSStyleDeclaration",
        finalizer: qjs_rule_decl_finalizer,
        gc_mark: qjs_rule_decl_gc_mark,
        call_fn: null,
        exotic: unsafe { @ptrCast(&RULE_DECL_EXOTIC) },
    };
    * = JS_NewClass(rt, g_rule_style_decl_class_id, &rdef);

    const proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, proto, "item", qjs_css_style_decl_proto_item, 1);
    webidlDefineMethod(ctx, proto, "getPropertyValue", qjs_css_style_decl_proto_get_prop_val, 1);
    webidlDefineMethod(ctx, proto, "getPropertyPriority", qjs_css_style_decl_proto_get_prop_pri, 1);
    webidlDefineMethod(ctx, proto, "setProperty", qjs_css_style_decl_proto_set_prop, 3);
    webidlDefineMethod(ctx, proto, "removeProperty", qjs_css_style_decl_proto_remove_prop, 1);
    webidlDefineGetterSetter(ctx, proto, "cssText", qjs_css_style_decl_proto_get_css_text, qjs_css_style_decl_proto_set_css_text);
    webidlDefineGetterSetter(ctx, proto, "length", qjs_css_style_decl_proto_get_length, qjs_css_style_decl_proto_set_length);
    webidlDefineGetterSetter(ctx, proto, "parentRule", qjs_css_style_decl_proto_get_parent_rule, qjs_css_style_decl_proto_set_parent_rule);
    webidlDefineToStringTag(ctx, proto, "CSSStyleDeclaration");

    // Set Symbol.iterator = Array.prototype[Symbol.iterator]
    const sym_ctor = JS_GetPropertyStr(ctx, global_obj, "Symbol");
    defer JS_FreeValue(ctx, sym_ctor);
    const sym_iter = JS_GetPropertyStr(ctx, sym_ctor, "iterator");
    defer JS_FreeValue(ctx, sym_iter);
    const arr_ctor = JS_GetPropertyStr(ctx, global_obj, "Array");
    defer JS_FreeValue(ctx, arr_ctor);
    const arr_proto = JS_GetPropertyStr(ctx, arr_ctor, "prototype");
    defer JS_FreeValue(ctx, arr_proto);
    const iter_atom = JS_ValueToAtom(ctx, sym_iter);
    defer JS_FreeAtom(ctx, iter_atom);
    const arr_iter = JS_GetProperty(ctx, arr_proto, iter_atom);
    if (!jsIsUndefined(arr_iter)) {
        * = JS_DefinePropertyValue(ctx, proto, iter_atom, arr_iter, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
    } else {
        JS_FreeValue(ctx, arr_iter);
    }

    JS_SetClassProto(ctx, g_css_style_decl_class_id, JS_DupValue(ctx, proto));

    const ctor = JS_NewCFunction2(ctx, qjs_css_style_decl_ctor, "CSSStyleDeclaration", 0, JS_CFUNC_constructor, 0);
    * = JS_SetConstructor(ctx, ctor, proto);

    const sym_has_inst = JS_GetPropertyStr(ctx, sym_ctor, "hasInstance");
    defer JS_FreeValue(ctx, sym_has_inst);
    const has_inst_atom = JS_ValueToAtom(ctx, sym_has_inst);
    defer JS_FreeAtom(ctx, has_inst_atom);
    const has_inst_fn = JS_NewCFunction2(ctx, qjs_css_style_decl_has_instance, "[Symbol.hasInstance]", 1, JS_CFUNC_generic, 0);
    * = JS_DefinePropertyValue(ctx, ctor, has_inst_atom, has_inst_fn, JS_PROP_CONFIGURABLE);

    * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_CSSStyleDeclaration", ctor, JS_PROP_CONFIGURABLE);
    JS_FreeValue(ctx, proto);

    installCssStyleDeclarationProperty(ctx, global_obj);
    const gt = JS_GetPropertyStr(ctx, global_obj, "globalThis");
    if (gt.tag == JS_TAG_OBJECT) installCssStyleDeclarationProperty(ctx, gt);
    JS_FreeValue(ctx, gt);
    const win = JS_GetPropertyStr(ctx, global_obj, "window");
    if (win.tag == JS_TAG_OBJECT) installCssStyleDeclarationProperty(ctx, win);
    JS_FreeValue(ctx, win);

    defineMethod(ctx, global_obj, "__capsurf_makeRuleStyleDeclaration", qjs_make_rule_style_declaration, 4);
}
