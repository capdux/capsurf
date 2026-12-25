// src/js/impl/cssom_computed_impl.cp
// Pure CP CSSOM getComputedStyle enhancement & override layer.
// Sunk from src/js/shim/cssom.js:
// evalComputedLengthExprPx, getPseudoHitRect, serializeComputedTransform,
// evalLinkMediaMatchesScreen, dedupAdoptedSheetsLast, applySheetCssTextOverrides,
// getDynamicLinkOverrides, serializeComputedGradient, normalizePropColors,
// resolveVarsWithOverrides, wrapComputedStyleDecl, enhancedGetComputedStyle,
// installGetComputedStyle.

import { OwnedBytes, ManagedVec, ManagedStringMap } from "cap:col";
import {
    JSContext,
    JSRuntime,
    JSValue,
    JS_TAG_STRING,
    JS_TAG_OBJECT,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_TAG_BOOL,
    JS_TAG_NULL,
    JS_TAG_UNDEFINED,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_C_W_E,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_SetConstructor,
    JS_SetPrototype,
    JS_DefinePropertyValueStr,
    JS_GetRuntime,
    JS_DupValue,
    JS_FreeValue,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetProperty,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_ValueToAtom,
    JS_NewAtom,
    JS_FreeAtom,
    JS_DefinePropertyGetSet,
    JS_NewObject,
    JS_NewArray,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_Call,
    JS_CallConstructor,
    JS_Eval,
    JS_GetException,
    JS_IsArray,
    JS_IsFunction,
    JS_ToInt32,
    JS_ToFloat64,
    JS_ToBool,
    JS_Throw,
    jsUndefined,
    jsNull,
    jsBool,
    jsInt,
    jsFloat,
    jsIsException,
    jsNewString,
    defineMethod,
} from "../qjs_engine.cp";

// =========================================================================
// 1. Basic ASCII, String & JS Helpers
// =========================================================================

const CmCtx = struct {
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
};

fn cmIsWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0c' || c == '\x0b';
}

fn cmDummyPtr(): [*]const JSValue { let d: [1]JSValue = [jsUndefined()]; return unsafe { @ptrCast(&d[0]) }; }

fn cmDupeZ(alloc: std.mem.Allocator, s: []const u8): [:0]const u8 {
    const buf = unsafe { alloc.allocSentinel(u8, s.len, 0) } catch return "";
    unsafe { @memcpy(buf[0..s.len], s); }
    return buf;
}

fn cmTrim(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\n\r\x0c\x0b");
}

fn cmIsAlpha(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

fn cmIsDigit(c: u8): bool {
    return c >= '0' && c <= '9';
}

fn cmToLowerAscii(c: u8): u8 {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

fn cmToLowerAlloc(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out = unsafe { alloc.alloc(u8, s.len) } catch return s;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = cmToLowerAscii(s[i]);
    }
    return out;
}

fn cmEqlIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (cmToLowerAscii(a[i]) != cmToLowerAscii(b[i])) return false;
    }
    return true;
}

fn cmStartsWithIgnoreCase(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return cmEqlIgnoreCase(s[0..prefix.len], prefix);
}

fn cmEndsWithIgnoreCase(s: []const u8, suffix: []const u8): bool {
    if (s.len < suffix.len) return false;
    return cmEqlIgnoreCase(s[s.len - suffix.len .. s.len], suffix);
}

fn cmIndexOfIgnoreCase(haystack: []const u8, needle: []const u8): usize? {
    if (needle.len == 0) return 0;
    if (haystack.len < needle.len) return null;
    let i: usize = 0;
    while (i + needle.len <= haystack.len) : (i += 1) {
        if (cmEqlIgnoreCase(haystack[i .. i + needle.len], needle)) return i;
    }
    return null;
}

fn cmCollapseWsAlloc(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out = ManagedVec<u8>.init(alloc);
    let in_ws = false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (cmIsWs(s[i])) {
            if (!in_ws && out.items.len > 0) {
                out.push(' ') catch return s;
                in_ws = true;
            }
        } else {
            out.push(s[i]) catch return s;
            in_ws = false;
        }
    }
    while (out.items.len > 0 && cmIsWs(out.items[out.items.len - 1])) {
        * = out.pop();
    }
    return out.toOwnedSlice() catch &.{};
}

fn cmJsToStr(cctx: CmCtx, val: JSValue): []const u8 {
    if (val.tag == JS_TAG_UNDEFINED || val.tag == JS_TAG_NULL) return "";
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(cctx.ctx, &len, val, 0);
    if (ptr == null) return "";
    defer JS_FreeCString(cctx.ctx, ptr);
    const slice = unsafe { ptr.?[0..len] };
    return unsafe { cctx.alloc.dupe(u8, slice) } catch "";
}

fn cmJsToStrIfString(cctx: CmCtx, val: JSValue): ([]const u8)? {
    if (val.tag != JS_TAG_STRING) return null;
    return cmJsToStr(cctx, val);
}

fn cmClearException(ctx: *JSContext) {
    const ex = JS_GetException(ctx);
    JS_FreeValue(ctx, ex);
}

fn cmIsObject(val: JSValue): bool {
    return val.tag == JS_TAG_OBJECT;
}

fn cmIsNullOrUndef(val: JSValue): bool {
    return val.tag == JS_TAG_NULL || val.tag == JS_TAG_UNDEFINED;
}

fn cmSameJsValue(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    return unsafe { a.u.uint64 == b.u.uint64 };
}

fn cmCallGlobalStr1(cctx: CmCtx, fn_name: [*c]const u8, arg0: []const u8): ([]const u8)? {
    const f = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, fn_name);
    defer JS_FreeValue(cctx.ctx, f);
    if (!JS_IsFunction(cctx.ctx, f)) return null;
    const j0 = jsNewString(cctx.ctx, arg0);
    defer JS_FreeValue(cctx.ctx, j0);
    let args: [1]JSValue = [j0];
    const res = JS_Call(cctx.ctx, f, cctx.global_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        cmClearException(cctx.ctx);
        return null;
    }
    defer JS_FreeValue(cctx.ctx, res);
    if (res.tag == JS_TAG_NULL || res.tag == JS_TAG_UNDEFINED) return null;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(cctx.ctx, &len, res, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(cctx.ctx, ptr);
    const slice = unsafe { ptr.?[0..len] };
    return unsafe { cctx.alloc.dupe(u8, slice) } catch null;
}

fn cmCallGlobalStr2(cctx: CmCtx, fn_name: [*c]const u8, arg0: []const u8, arg1: []const u8): ([]const u8)? {
    const f = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, fn_name);
    defer JS_FreeValue(cctx.ctx, f);
    if (!JS_IsFunction(cctx.ctx, f)) return null;
    const j0 = jsNewString(cctx.ctx, arg0);
    defer JS_FreeValue(cctx.ctx, j0);
    const j1 = jsNewString(cctx.ctx, arg1);
    defer JS_FreeValue(cctx.ctx, j1);
    let args: [2]JSValue = [j0, j1];
    const res = JS_Call(cctx.ctx, f, cctx.global_obj, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        cmClearException(cctx.ctx);
        return null;
    }
    defer JS_FreeValue(cctx.ctx, res);
    if (res.tag == JS_TAG_NULL || res.tag == JS_TAG_UNDEFINED) return null;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(cctx.ctx, &len, res, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(cctx.ctx, ptr);
    const slice = unsafe { ptr.?[0..len] };
    return unsafe { cctx.alloc.dupe(u8, slice) } catch null;
}

fn cmCallGlobalElStr1(cctx: CmCtx, fn_name: [*c]const u8, el: JSValue, arg1: []const u8): []const u8 {
    const f = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, fn_name);
    defer JS_FreeValue(cctx.ctx, f);
    if (!JS_IsFunction(cctx.ctx, f)) return arg1;
    const j1 = jsNewString(cctx.ctx, arg1);
    defer JS_FreeValue(cctx.ctx, j1);
    let args: [2]JSValue = [el, j1];
    const res = JS_Call(cctx.ctx, f, cctx.global_obj, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        cmClearException(cctx.ctx);
        return arg1;
    }
    defer JS_FreeValue(cctx.ctx, res);
    if (res.tag == JS_TAG_NULL || res.tag == JS_TAG_UNDEFINED) return arg1;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(cctx.ctx, &len, res, 0);
    if (ptr == null) return arg1;
    defer JS_FreeCString(cctx.ctx, ptr);
    const slice = unsafe { ptr.?[0..len] };
    return unsafe { cctx.alloc.dupe(u8, slice) } catch arg1;
}

fn cmCallGlobalElStr2(cctx: CmCtx, fn_name: [*c]const u8, el: JSValue, arg1: []const u8, arg2: []const u8): []const u8 {
    const f = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, fn_name);
    defer JS_FreeValue(cctx.ctx, f);
    if (!JS_IsFunction(cctx.ctx, f)) return arg2;
    const j1 = jsNewString(cctx.ctx, arg1);
    defer JS_FreeValue(cctx.ctx, j1);
    const j2 = jsNewString(cctx.ctx, arg2);
    defer JS_FreeValue(cctx.ctx, j2);
    let args: [3]JSValue = [el, j1, j2];
    const res = JS_Call(cctx.ctx, f, cctx.global_obj, 3, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        cmClearException(cctx.ctx);
        return arg2;
    }
    defer JS_FreeValue(cctx.ctx, res);
    if (res.tag == JS_TAG_NULL || res.tag == JS_TAG_UNDEFINED) return arg2;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(cctx.ctx, &len, res, 0);
    if (ptr == null) return arg2;
    defer JS_FreeCString(cctx.ctx, ptr);
    const slice = unsafe { ptr.?[0..len] };
    return unsafe { cctx.alloc.dupe(u8, slice) } catch arg2;
}

fn cmElMatches(ctx: *JSContext, el: JSValue, sel: []const u8): bool {
    if (!cmIsObject(el)) return false;
    const m_fn = JS_GetPropertyStr(ctx, el, "matches");
    defer JS_FreeValue(ctx, m_fn);
    if (!JS_IsFunction(ctx, m_fn)) return false;
    const js_sel = jsNewString(ctx, sel);
    defer JS_FreeValue(ctx, js_sel);
    let args: [1]JSValue = [js_sel];
    const res = JS_Call(ctx, m_fn, el, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        cmClearException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, res);
    return JS_ToBool(ctx, res) > 0;
}

fn cmGetPropertyValueStr(cctx: CmCtx, decl: JSValue, prop: []const u8): ([]const u8)? {
    if (!cmIsObject(decl)) return null;
    const gpv = JS_GetPropertyStr(cctx.ctx, decl, "getPropertyValue");
    defer JS_FreeValue(cctx.ctx, gpv);
    if (JS_IsFunction(cctx.ctx, gpv)) {
        const jp = jsNewString(cctx.ctx, prop);
        defer JS_FreeValue(cctx.ctx, jp);
        let args: [1]JSValue = [jp];
        const res = JS_Call(cctx.ctx, gpv, decl, 1, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(res)) {
            cmClearException(cctx.ctx);
            return null;
        }
        defer JS_FreeValue(cctx.ctx, res);
        if (res.tag == JS_TAG_NULL || res.tag == JS_TAG_UNDEFINED) return null;
        let len: usize = 0;
        const ptr = JS_ToCStringLen2(cctx.ctx, &len, res, 0);
        if (ptr == null) return null;
        defer JS_FreeCString(cctx.ctx, ptr);
        const slice = unsafe { ptr.?[0..len] };
        return unsafe { cctx.alloc.dupe(u8, slice) } catch null;
    }
    const prop_z = cmDupeZ(cctx.alloc, prop);
    const val = JS_GetPropertyStr(cctx.ctx, decl, prop_z.ptr);
    if (jsIsException(val)) {
        cmClearException(cctx.ctx);
        return null;
    }
    defer JS_FreeValue(cctx.ctx, val);
    if (val.tag == JS_TAG_NULL || val.tag == JS_TAG_UNDEFINED) return null;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(cctx.ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(cctx.ctx, ptr);
    const slice = unsafe { ptr.?[0..len] };
    return unsafe { cctx.alloc.dupe(u8, slice) } catch null;
}

fn cmGetPropStrAlloc(cctx: CmCtx, obj: JSValue, prop: []const u8): ([]const u8)? {
    if (!cmIsObject(obj)) return null;
    const prop_z = cmDupeZ(cctx.alloc, prop);
    const val = JS_GetPropertyStr(cctx.ctx, obj, prop_z.ptr);
    if (jsIsException(val)) {
        cmClearException(cctx.ctx);
        return null;
    }
    defer JS_FreeValue(cctx.ctx, val);
    if (val.tag == JS_TAG_NULL || val.tag == JS_TAG_UNDEFINED) return null;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(cctx.ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(cctx.ctx, ptr);
    const slice = unsafe { ptr.?[0..len] };
    return unsafe { cctx.alloc.dupe(u8, slice) } catch null;
}

fn cmCssPropCamelToKebab(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    if (s.len >= 2 && s[0] == '-' && s[1] == '-') return s;
    let out = ManagedVec<u8>.init(alloc);
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c >= 'A' && c <= 'Z') {
            out.push('-') catch return s;
            out.push(c + 32) catch return s;
        } else {
            out.push(c) catch return s;
        }
    }
    return out.toOwnedSlice() catch &.{};
}

// =========================================================================
// 2. Pure CP CSS Token & Rule Splitters
// =========================================================================

fn cmSplitTopLevelComma(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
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
            } else if (c == quote) {
                quote = 0;
            }
            continue;
        }
        if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '(' || c == '[' || c == '{') {
            depth += 1;
        } else if (c == ')' || c == ']' || c == '}') {
            if (depth > 0) depth -= 1;
        } else if (c == ',' && depth == 0) {
            out.push(cmTrim(s[start..i])) catch break;
            start = i + 1;
        }
    }
    if (start <= s.len) {
        const tail = cmTrim(s[start..s.len]);
        if (tail.len > 0 || out.items.len > 0) {
            out.push(tail) catch {};
        }
    }
    return out.toOwnedSlice() catch &.{};
}

fn cmSplitCssTokens(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let out = ManagedVec<[]const u8>.init(alloc);
    let depth: i32 = 0;
    let quote: u8 = 0;
    let start: usize = 0;
    let in_tok = false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (!in_tok) {
            if (cmIsWs(c)) continue;
            in_tok = true;
            start = i;
            if (c == '"' || c == '\'') {
                quote = c;
            } else if (c == '(' || c == '[' || c == '{') {
                depth = 1;
            }
            continue;
        }
        if (quote != 0) {
            if (c == '\\' && i + 1 < s.len) {
                i += 1;
            } else if (c == quote) {
                quote = 0;
            }
            continue;
        }
        if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '(' || c == '[' || c == '{') {
            depth += 1;
        } else if (c == ')' || c == ']' || c == '}') {
            if (depth > 0) depth -= 1;
        } else if (cmIsWs(c) && depth == 0) {
            out.push(s[start..i]) catch break;
            in_tok = false;
        }
    }
    if (in_tok && start < s.len) {
        out.push(s[start..s.len]) catch {};
    }
    return out.toOwnedSlice() catch &.{};
}

fn cmStripCssComments(alloc: std.mem.Allocator, src: []const u8): []const u8 {
    if (std.mem.indexOf(u8, src, "/*") == null) return src;
    let out = ManagedVec<u8>.init(alloc);
    let i: usize = 0;
    let quote: u8 = 0;
    while (i < src.len) {
        const c = src[i];
        if (quote != 0) {
            out.push(c) catch return src;
            if (c == '\\' && i + 1 < src.len) {
                i += 1;
                out.push(src[i]) catch return src;
            } else if (c == quote) {
                quote = 0;
            }
            i += 1;
            continue;
        }
        if (c == '"' || c == '\'') {
            quote = c;
            out.push(c) catch return src;
            i += 1;
            continue;
        }
        if (c == '/' && i + 1 < src.len && src[i + 1] == '*') {
            i += 2;
            while (i + 1 < src.len && !(src[i] == '*' && src[i + 1] == '/')) : (i += 1) {}
            if (i + 1 < src.len) i += 2 else i = src.len;
            continue;
        }
        out.push(c) catch return src;
        i += 1;
    }
    return out.toOwnedSlice() catch &.{};
}

fn cmSplitStylesheetRules(alloc: std.mem.Allocator, src: []const u8): [][]const u8 {
    let out = ManagedVec<[]const u8>.init(alloc);
    let depth: i32 = 0;
    let paren: i32 = 0;
    let quote: u8 = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i < src.len) : (i += 1) {
        const c = src[i];
        if (quote != 0) {
            if (c == '\\' && i + 1 < src.len) {
                i += 1;
            } else if (c == quote) {
                quote = 0;
            }
            continue;
        }
        if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '(') {
            paren += 1;
        } else if (c == ')') {
            if (paren > 0) paren -= 1;
        } else if (c == '{' && paren == 0) {
            depth += 1;
        } else if (c == '}' && paren == 0) {
            if (depth > 0) depth -= 1;
            if (depth == 0) {
                const chunk = cmTrim(src[start .. i + 1]);
                if (chunk.len > 0) out.push(chunk) catch break;
                start = i + 1;
            }
        } else if (c == ';' && depth == 0 && paren == 0) {
            start = i + 1;
        }
    }
    return out.toOwnedSlice() catch &.{};
}

// =========================================================================
// 3. evalComputedLengthExprPx
// =========================================================================

const LenParser = struct {
    s: []const u8,
    pos: usize,
    font_px: f64,
    root_px: f64,
    vw: f64,
    vh: f64,
    failed: bool,

    fn skipWs(*_) {
        while (_.pos < _.s.len && cmIsWs(_.s[_.pos])) : (_.pos += 1) {}
    }

    fn parseExpr(*_): f64 {
        let left = _.parseTerm();
        if (_.failed) return 0.0;
        while (true) {
            _.skipWs();
            if (_.pos >= _.s.len) break;
            const op = _.s[_.pos];
            if (op == '+' || op == '-') {
                _.pos += 1;
                const right = _.parseTerm();
                if (_.failed) return 0.0;
                if (op == '+') left += right else left -= right;
            } else {
                break;
            }
        }
        return left;
    }

    fn parseTerm(*_): f64 {
        let left = _.parseFactor();
        if (_.failed) return 0.0;
        while (true) {
            _.skipWs();
            if (_.pos >= _.s.len) break;
            const op = _.s[_.pos];
            if (op == '*' || op == '/') {
                _.pos += 1;
                const right = _.parseFactor();
                if (_.failed) return 0.0;
                if (op == '*') {
                    left *= right;
                } else {
                    if (right == 0.0) {
                        _.failed = true;
                        return 0.0;
                    }
                    left /= right;
                }
            } else {
                break;
            }
        }
        return left;
    }

    fn parseFactor(*_): f64 {
        _.skipWs();
        if (_.pos >= _.s.len) {
            _.failed = true;
            return 0.0;
        }
        const c = _.s[_.pos];
        if (c == '+') {
            _.pos += 1;
            return _.parseFactor();
        }
        if (c == '-') {
            _.pos += 1;
            return -_.parseFactor();
        }
        if (c == '(') {
            _.pos += 1;
            const v = _.parseExpr();
            if (_.failed) return 0.0;
            _.skipWs();
            if (_.pos >= _.s.len || _.s[_.pos] != ')') {
                _.failed = true;
                return 0.0;
            }
            _.pos += 1;
            return v;
        }
        const num_start = _.pos;
        let has_digit = false;
        while (_.pos < _.s.len && cmIsDigit(_.s[_.pos])) : (_.pos += 1) {
            has_digit = true;
        }
        if (_.pos < _.s.len && _.s[_.pos] == '.') {
            _.pos += 1;
            while (_.pos < _.s.len && cmIsDigit(_.s[_.pos])) : (_.pos += 1) {
                has_digit = true;
            }
        }
        if (!has_digit) {
            _.failed = true;
            return 0.0;
        }
        if (_.pos < _.s.len && (_.s[_.pos] == 'e' || _.s[_.pos] == 'E')) {
            const exp_save = _.pos;
            _.pos += 1;
            if (_.pos < _.s.len && (_.s[_.pos] == '+' || _.s[_.pos] == '-')) _.pos += 1;
            let exp_digits = false;
            while (_.pos < _.s.len && cmIsDigit(_.s[_.pos])) : (_.pos += 1) {
                exp_digits = true;
            }
            if (!exp_digits) _.pos = exp_save;
        }
        const num_slice = _.s[num_start.._.pos];
        const v = std.fmt.parseFloat(f64, num_slice) catch {
            _.failed = true;
            return 0.0;
        };
        _.skipWs();
        const u_start = _.pos;
        while (_.pos < _.s.len && cmIsAlpha(_.s[_.pos])) : (_.pos += 1) {}
        const unit = _.s[u_start.._.pos];
        if (unit.len == 0 || std.mem.eql(u8, unit, "px")) return v;
        if (std.mem.eql(u8, unit, "em")) return v * _.font_px;
        if (std.mem.eql(u8, unit, "rem")) return v * _.root_px;
        if (std.mem.eql(u8, unit, "pt")) return v * 96.0 / 72.0;
        if (std.mem.eql(u8, unit, "pc")) return v * 16.0;
        if (std.mem.eql(u8, unit, "in")) return v * 96.0;
        if (std.mem.eql(u8, unit, "cm")) return v * 96.0 / 2.54;
        if (std.mem.eql(u8, unit, "mm")) return v * 96.0 / 25.4;
        if (std.mem.eql(u8, unit, "q")) return v * 96.0 / 101.6;
        if (vp := cmConvertViewportUnitToPx(unit, v, _.vw, _.vh)) return vp;
        _.failed = true;
        return 0.0;
    }
};

fn cmQuantizeViewportPx(px: f64): f64 {
    return @trunc(px * 64.0) / 64.0;
}

fn cmConvertViewportUnitToPx(unit: []const u8, v: f64, vw: f64, vh: f64): f64? {
    if (cmEqlIgnoreCase(unit, "vw") || cmEqlIgnoreCase(unit, "vi") ||
        cmEqlIgnoreCase(unit, "svw") || cmEqlIgnoreCase(unit, "svi") ||
        cmEqlIgnoreCase(unit, "lvw") || cmEqlIgnoreCase(unit, "lvi") ||
        cmEqlIgnoreCase(unit, "dvw") || cmEqlIgnoreCase(unit, "dvi"))
    {
        return cmQuantizeViewportPx(v * vw / 100.0);
    }
    if (cmEqlIgnoreCase(unit, "vh") || cmEqlIgnoreCase(unit, "vb") ||
        cmEqlIgnoreCase(unit, "svh") || cmEqlIgnoreCase(unit, "svb") ||
        cmEqlIgnoreCase(unit, "lvh") || cmEqlIgnoreCase(unit, "lvb") ||
        cmEqlIgnoreCase(unit, "dvh") || cmEqlIgnoreCase(unit, "dvb"))
    {
        return cmQuantizeViewportPx(v * vh / 100.0);
    }
    if (cmEqlIgnoreCase(unit, "vmin") || cmEqlIgnoreCase(unit, "svmin") ||
        cmEqlIgnoreCase(unit, "lvmin") || cmEqlIgnoreCase(unit, "dvmin"))
    {
        return cmQuantizeViewportPx(v * @min(vw, vh) / 100.0);
    }
    if (cmEqlIgnoreCase(unit, "vmax") || cmEqlIgnoreCase(unit, "svmax") ||
        cmEqlIgnoreCase(unit, "lvmax") || cmEqlIgnoreCase(unit, "dvmax"))
    {
        return cmQuantizeViewportPx(v * @max(vw, vh) / 100.0);
    }
    return null;
}

fn cmIsValidLengthUnitLower(unit: []const u8): bool {
    if (unit.len == 0) return false;
    if (std.mem.eql(u8, unit, "%")) return true;
    return std.mem.eql(u8, unit, "px") || std.mem.eql(u8, unit, "em") || std.mem.eql(u8, unit, "rem") ||
        std.mem.eql(u8, unit, "ex") || std.mem.eql(u8, unit, "rex") || std.mem.eql(u8, unit, "cap") || std.mem.eql(u8, unit, "rcap") ||
        std.mem.eql(u8, unit, "ch") || std.mem.eql(u8, unit, "rch") || std.mem.eql(u8, unit, "ic") || std.mem.eql(u8, unit, "ric") ||
        std.mem.eql(u8, unit, "lh") || std.mem.eql(u8, unit, "rlh") ||
        std.mem.eql(u8, unit, "vw") || std.mem.eql(u8, unit, "vh") || std.mem.eql(u8, unit, "vi") || std.mem.eql(u8, unit, "vb") ||
        std.mem.eql(u8, unit, "vmin") || std.mem.eql(u8, unit, "vmax") ||
        std.mem.eql(u8, unit, "svw") || std.mem.eql(u8, unit, "svh") || std.mem.eql(u8, unit, "svi") || std.mem.eql(u8, unit, "svb") ||
        std.mem.eql(u8, unit, "svmin") || std.mem.eql(u8, unit, "svmax") ||
        std.mem.eql(u8, unit, "lvw") || std.mem.eql(u8, unit, "lvh") || std.mem.eql(u8, unit, "lvi") || std.mem.eql(u8, unit, "lvb") ||
        std.mem.eql(u8, unit, "lvmin") || std.mem.eql(u8, unit, "lvmax") ||
        std.mem.eql(u8, unit, "dvw") || std.mem.eql(u8, unit, "dvh") || std.mem.eql(u8, unit, "dvi") || std.mem.eql(u8, unit, "dvb") ||
        std.mem.eql(u8, unit, "dvmin") || std.mem.eql(u8, unit, "dvmax") ||
        std.mem.eql(u8, unit, "cqw") || std.mem.eql(u8, unit, "cqh") || std.mem.eql(u8, unit, "cqi") || std.mem.eql(u8, unit, "cqb") ||
        std.mem.eql(u8, unit, "cqmin") || std.mem.eql(u8, unit, "cqmax") ||
        std.mem.eql(u8, unit, "cm") || std.mem.eql(u8, unit, "mm") || std.mem.eql(u8, unit, "q") ||
        std.mem.eql(u8, unit, "in") || std.mem.eql(u8, unit, "pc") || std.mem.eql(u8, unit, "pt");
}

fn cmHasLengthUnitInExpr(tl: []const u8): bool {
    if (std.mem.startsWith(u8, tl, "calc-size(") || std.mem.startsWith(u8, tl, "anchor(") ||
        std.mem.startsWith(u8, tl, "anchor-size(") ||
        std.mem.startsWith(u8, tl, "fit-content(") || std.mem.startsWith(u8, tl, "attr("))
    {
        return true;
    }
    let i: usize = 0;
    while (i < tl.len) {
        if (cmIsDigit(tl[i]) || (tl[i] == '.' && i + 1 < tl.len && cmIsDigit(tl[i + 1]))) {
            while (i < tl.len && (cmIsDigit(tl[i]) || tl[i] == '.')) : (i += 1) {}
            if (i < tl.len && tl[i] == '%') return true;
            const u_start = i;
            while (i < tl.len && cmIsAlpha(tl[i])) : (i += 1) {}
            if (i > u_start && cmIsValidLengthUnitLower(tl[u_start..i])) return true;
            continue;
        }
        i += 1;
    }
    return false;
}

fn cmIsNonZeroBareNumber(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    if (s[i] == '+' || s[i] == '-') i += 1;
    let has_digits = false;
    while (i < s.len && cmIsDigit(s[i])) : (i += 1) {
        has_digits = true;
    }
    if (i < s.len && s[i] == '.') {
        i += 1;
        while (i < s.len && cmIsDigit(s[i])) : (i += 1) {
            has_digits = true;
        }
    }
    if (!has_digits) return false;
    if (i < s.len && (s[i] == 'e' || s[i] == 'E')) {
        i += 1;
        if (i < s.len && (s[i] == '+' || s[i] == '-')) i += 1;
        let has_exp = false;
        while (i < s.len && cmIsDigit(s[i])) : (i += 1) {
            has_exp = true;
        }
        if (!has_exp) return false;
    }
    if (i != s.len) return false;
    const v = std.fmt.parseFloat(f64, s) catch return false;
    return std.math.isFinite(v) && v != 0.0;
}

fn evalComputedLengthExprPx(alloc: std.mem.Allocator, expr: []const u8, font_px: f64, root_px: f64, vw: f64, vh: f64): f64? {
    const s = cmToLowerAlloc(alloc, cmTrim(expr));
    if (s.len == 0) return null;

    if (s[s.len - 1] == ')') {
        let fn_name: []const u8 = "";
        let inner_start: usize = 0;
        if (std.mem.startsWith(u8, s, "calc(")) {
            fn_name = "calc";
            inner_start = 5;
        } else if (std.mem.startsWith(u8, s, "min(")) {
            fn_name = "min";
            inner_start = 4;
        } else if (std.mem.startsWith(u8, s, "max(")) {
            fn_name = "max";
            inner_start = 4;
        } else if (std.mem.startsWith(u8, s, "clamp(")) {
            fn_name = "clamp";
            inner_start = 6;
        }
        if (fn_name.len > 0) {
            const inner = s[inner_start .. s.len - 1];
            if (std.mem.eql(u8, fn_name, "calc")) {
                return evalComputedLengthExprPx(alloc, inner, font_px, root_px, vw, vh);
            }
            const parts = cmSplitTopLevelComma(alloc, inner);
            if (parts.len == 0) return null;
            let vals = ManagedVec<f64>.init(alloc);
            for (p of parts) {
                if (pv := evalComputedLengthExprPx(alloc, p, font_px, root_px, vw, vh)) {
                    vals.push(pv) catch return null;
                } else {
                    return null;
                }
            }
            if (std.mem.eql(u8, fn_name, "min")) {
                let m = vals.items[0];
                for (v of vals.items[1..]) {
                    if (v < m) m = v;
                }
                return m;
            }
            if (std.mem.eql(u8, fn_name, "max")) {
                let m = vals.items[0];
                for (v of vals.items[1..]) {
                    if (v > m) m = v;
                }
                return m;
            }
            if (std.mem.eql(u8, fn_name, "clamp") && vals.items.len == 3) {
                return @max(vals.items[0], @min(vals.items[1], vals.items[2]));
            }
            return null;
        }
    }

    let parser = LenParser{
        s: s,
        pos: 0,
        font_px: font_px,
        root_px: root_px,
        vw: vw,
        vh: vh,
        failed: false,
    };
    const val_px: f64 = parser.parseExpr();
    parser.skipWs();
    if (parser.failed || parser.pos != s.len || !std.math.isFinite(val_px)) return null;
    return val_px;
}

fn cmGetViewportDims(ctx: *JSContext, global_obj: JSValue): [2]f64 {
    let vw: f64 = 800.0;
    let vh: f64 = 600.0;
    const win = JS_GetPropertyStr(ctx, global_obj, "window");
    defer JS_FreeValue(ctx, win);
    if (cmIsObject(win)) {
        const jw = JS_GetPropertyStr(ctx, win, "innerWidth");
        defer JS_FreeValue(ctx, jw);
        let wv: f64 = 0.0;
        if (JS_ToFloat64(ctx, &wv, jw) == 0 && std.math.isFinite(wv) && wv > 0.0) vw = wv;
        const jh = JS_GetPropertyStr(ctx, win, "innerHeight");
        defer JS_FreeValue(ctx, jh);
        let hv: f64 = 0.0;
        if (JS_ToFloat64(ctx, &hv, jh) == 0 && std.math.isFinite(hv) && hv > 0.0) vh = hv;
    }
    let out: [2]f64 = [vw, vh];
    return out;
}

// =========================================================================
// 4. serializeComputedTransform
// =========================================================================

fn cmParsePxFloat(s: []const u8): f64 {
    const t = cmTrim(s);
    if (!cmEndsWithIgnoreCase(t, "px")) return 0.0;
    const num_s = cmTrim(t[0 .. t.len - 2]);
    const v = std.fmt.parseFloat(f64, num_s) catch return 0.0;
    if (!std.math.isFinite(v)) return 0.0;
    return v;
}

fn serializeComputedTransform(cctx: CmCtx, val_s: []const u8, computed_decl: JSValue): []const u8 {
    const trimmed = cmTrim(val_s);
    if (trimmed.len == 0 || std.mem.eql(u8, trimmed, "none")) return trimmed;

    if (disp := cmGetPropertyValueStr(cctx, computed_decl, "display")) {
        if (cmEqlIgnoreCase(cmTrim(disp), "none")) return "none";
    }

    let ref_w: f64 = 0.0;
    let ref_h: f64 = 0.0;
    if (w_str := cmGetPropertyValueStr(cctx, computed_decl, "width")) {
        ref_w = cmParsePxFloat(w_str);
    }
    if (h_str := cmGetPropertyValueStr(cctx, computed_decl, "height")) {
        ref_h = cmParsePxFloat(h_str);
    }

    const ser_fn = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, "__capsurf_serialize_transform");
    defer JS_FreeValue(cctx.ctx, ser_fn);
    if (JS_IsFunction(cctx.ctx, ser_fn)) {
        const jv = jsNewString(cctx.ctx, trimmed);
        defer JS_FreeValue(cctx.ctx, jv);
        let args: [3]JSValue = [jv, jsFloat(ref_w), jsFloat(ref_h)];
        const res = JS_Call(cctx.ctx, ser_fn, cctx.global_obj, 3, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(res)) {
            cmClearException(cctx.ctx);
        } else {
            defer JS_FreeValue(cctx.ctx, res);
            if (res.tag != JS_TAG_NULL && res.tag != JS_TAG_UNDEFINED) {
                let len: usize = 0;
                const ptr = JS_ToCStringLen2(cctx.ctx, &len, res, 0);
                if (ptr != null) {
                    defer JS_FreeCString(cctx.ctx, ptr);
                    const slice = unsafe { ptr.?[0..len] };
                    return unsafe { cctx.alloc.dupe(u8, slice) } catch trimmed;
                }
                return trimmed;
            }
        }
    }
    return trimmed;
}

// =========================================================================
// 5. evalLinkMediaMatchesScreen & Dynamic Link/Shadow Overrides
// =========================================================================

let cm_empty_u8_slice: [0]u8 = [];

fn cmDecodeDataTextCssAlloc(alloc: std.mem.Allocator, href: []const u8): []u8 {
    const comma_idx = std.mem.indexOfScalar(u8, href, ',') orelse return cm_empty_u8_slice[0..0];
    const payload = href[comma_idx + 1 ..];
    let out = ManagedVec<u8>.init(alloc);
    let di: usize = 0;
    while (di < payload.len) : (di += 1) {
        if (payload[di] == '%' && di + 2 < payload.len) {
            const hi = std.fmt.charToDigit(payload[di + 1], 16) catch null;
            const lo = std.fmt.charToDigit(payload[di + 2], 16) catch null;
            if (hi != null && lo != null) {
                out.push((hi.? << 4) | lo.?) catch return cm_empty_u8_slice[0..0];
                di += 2;
                continue;
            }
        }
        out.push(payload[di]) catch return cm_empty_u8_slice[0..0];
    }
    return out.toOwnedSlice() catch return cm_empty_u8_slice[0..0];
}

fn cmGetLinkDataCssAlloc(cctx: CmCtx, link: JSValue, get_attr: JSValue): []const u8 {
    const ctx = cctx.ctx;
    const alloc = cctx.alloc;
    const j_href_s = jsNewString(ctx, "href");
    defer JS_FreeValue(ctx, j_href_s);
    let href_args: [1]JSValue = [j_href_s];
    const href_val = JS_Call(ctx, get_attr, link, 1, unsafe { @ptrCast(&href_args[0]) });
    if (jsIsException(href_val)) {
        cmClearException(ctx);
        return "";
    }
    defer JS_FreeValue(ctx, href_val);
    const href_str = cmTrim(cmJsToStr(cctx, href_val));
    if (cmStartsWithIgnoreCase(href_str, "data:text/css")) {
        return cmDecodeDataTextCssAlloc(alloc, href_str);
    }
    return "";
}

fn evalLinkMediaMatchesScreen(alloc: std.mem.Allocator, media_attr: []const u8): bool {
    const raw = cmToLowerAlloc(alloc, cmTrim(media_attr));
    if (raw.len == 0 || std.mem.eql(u8, raw, "all") || std.mem.eql(u8, raw, "screen")) return true;
    let it = std.mem.splitScalar(u8, raw, ',');
    while (part := it.next()) {
        const q = cmTrim(part);
        if (q.len == 0) continue;
        if (std.mem.eql(u8, q, "all") || std.mem.eql(u8, q, "screen") ||
            std.mem.eql(u8, q, "only screen") || std.mem.eql(u8, q, "only all"))
        {
            return true;
        }
        if (std.mem.startsWith(u8, q, "not print")) return true;
        if (std.mem.eql(u8, q, "print") || std.mem.eql(u8, q, "only print") ||
            std.mem.eql(u8, q, "speech") || std.mem.eql(u8, q, "not screen") ||
            std.mem.eql(u8, q, "not all"))
        {
            continue;
        }
        if (std.mem.indexOf(u8, q, "print") == null) return true;
    }
    return false;
}

fn cmStripTrailingImportant(s: []const u8): []const u8 {
    const t = cmTrim(s);
    if (t.len >= 10 && cmEndsWithIgnoreCase(t, "important")) {
        let i = t.len - 9;
        while (i > 0 && cmIsWs(t[i - 1])) : (i -= 1) {}
        if (i > 0 && t[i - 1] == '!') {
            return cmTrim(t[0 .. i - 1]);
        }
    }
    return t;
}

fn cmMatchShadowRule(ctx: *JSContext, alloc: std.mem.Allocator, element: JSValue, sel_text: []const u8): bool {
    const parts = cmSplitTopLevelComma(alloc, sel_text);
    for (p of parts) {
        const s = cmTrim(p);
        if (s.len == 0 || std.mem.eql(u8, s, ":host") || std.mem.startsWith(u8, s, ":host(")) continue;
        if (cmElMatches(ctx, element, s)) return true;
    }
    return false;
}

fn cmMatchHostRule(ctx: *JSContext, alloc: std.mem.Allocator, element: JSValue, sel_text: []const u8): bool {
    const parts = cmSplitTopLevelComma(alloc, sel_text);
    for (p of parts) {
        const s = cmTrim(p);
        if (std.mem.eql(u8, s, ":host")) return true;
        if (std.mem.startsWith(u8, s, ":host(") && s[s.len - 1] == ')') {
            const inner = cmTrim(s[6 .. s.len - 1]);
            if (inner.len > 0 && cmElMatches(ctx, element, inner)) return true;
        }
    }
    return false;
}

fn cmIsBgNonColorKeyword(low: []const u8): bool {
    return std.mem.eql(u8, low, "none") ||
        std.mem.eql(u8, low, "scroll") ||
        std.mem.eql(u8, low, "fixed") ||
        std.mem.eql(u8, low, "local") ||
        std.mem.eql(u8, low, "repeat") ||
        std.mem.eql(u8, low, "no-repeat") ||
        std.mem.eql(u8, low, "repeat-x") ||
        std.mem.eql(u8, low, "repeat-y") ||
        std.mem.eql(u8, low, "space") ||
        std.mem.eql(u8, low, "round") ||
        std.mem.eql(u8, low, "left") ||
        std.mem.eql(u8, low, "right") ||
        std.mem.eql(u8, low, "top") ||
        std.mem.eql(u8, low, "bottom") ||
        std.mem.eql(u8, low, "center") ||
        std.mem.eql(u8, low, "auto") ||
        std.mem.eql(u8, low, "cover") ||
        std.mem.eql(u8, low, "contain") ||
        std.mem.eql(u8, low, "border-box") ||
        std.mem.eql(u8, low, "padding-box") ||
        std.mem.eql(u8, low, "content-box") ||
        std.mem.eql(u8, low, "text");
}

fn cmExtractBgShorthandColor(alloc: std.mem.Allocator, prop_val: []const u8): ([]const u8)? {
    const trimmed = cmTrim(prop_val);
    if (trimmed.len == 0) return null;
    if (cmStartsWithIgnoreCase(trimmed, "var(")) return null;
    const layers = cmSplitTopLevelComma(alloc, trimmed);
    if (layers.len == 0) return null;
    const last_layer = cmTrim(layers[layers.len - 1]);
    if (last_layer.len == 0) return null;
    let tok_start: usize = 0;
    let i: usize = 0;
    let depth: i32 = 0;
    let found_color: ([]const u8)? = null;
    while (i <= last_layer.len) : (i += 1) {
        const is_end = i == last_layer.len;
        const ch: u8 = if (is_end) ' ' else last_layer[i];
        if (!is_end) {
            if (ch == '(') { depth += 1; continue; }
            if (ch == ')') { if (depth > 0) depth -= 1; continue; }
            if (depth > 0) continue;
        }
        if (is_end || cmIsWs(ch)) {
            if (i > tok_start) {
                const tok = last_layer[tok_start..i];
                if (cmIsColorFuncToken(tok)) {
                    found_color = tok;
                } else if (tok.len > 0 && cmIsAlpha(tok[0]) && std.mem.indexOfScalar(u8, tok, '(') == null && std.mem.indexOfScalar(u8, tok, '/') == null) {
                    const low = cmToLowerAlloc(alloc, tok);
                    if (!cmIsBgNonColorKeyword(low)) {
                        found_color = tok;
                    }
                }
            }
            tok_start = i + 1;
        }
    }
    return found_color;
}

fn cmParseDeclsIntoOverrides(
    alloc: std.mem.Allocator,
    body_text: []const u8,
    preserve_custom: bool,
    overrides: *ManagedStringMap<[]const u8>,
) {
    let it = std.mem.splitScalar(u8, body_text, ';');
    while (decl := it.next()) {
        const colon = std.mem.indexOfScalar(u8, decl, ':') orelse continue;
        if (colon == 0) continue;
        const prop_name = cmTrim(decl[0..colon]);
        const norm_name = if (preserve_custom && std.mem.startsWith(u8, prop_name, "--"))
            prop_name
        else
            cmToLowerAlloc(alloc, prop_name);
        const prop_val = cmStripTrailingImportant(decl[colon + 1 .. decl.len]);
        if (norm_name.len > 0 && prop_val.len > 0) {
            overrides.put(norm_name, prop_val) catch {};
            if (std.mem.eql(u8, norm_name, "background")) {
                if (bg_col := cmExtractBgShorthandColor(alloc, prop_val)) {
                    overrides.put("background-color", bg_col) catch {};
                } else {
                    overrides.put("background-color", "transparent") catch {};
                }
            }
        }
    }
}

fn cmHasSiblingCall(s: []const u8): bool {
    let i: usize = 0;
    while (i + 14 <= s.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(s[i .. i + 13], "sibling-index") ||
            std.ascii.eqlIgnoreCase(s[i .. i + 13], "sibling-count"))
        {
            let j = i + 13;
            while (j < s.len && (s[j] == ' ' || s[j] == '\t' || s[j] == '\n' || s[j] == '\r')) : (j += 1) {}
            if (j < s.len && s[j] == '(') return true;
        }
    }
    return false;
}

fn cmGetSiblingIndexCount(ctx: *JSContext, el: JSValue): [2]i32 {
    let si: i32 = 1;
    let sc: i32 = 1;
    if (!cmIsObject(el)) return [si, sc];
    const pn = JS_GetPropertyStr(ctx, el, "parentNode");
    defer JS_FreeValue(ctx, pn);
    if (!cmIsObject(pn)) return [si, sc];
    const pn_nt_v = JS_GetPropertyStr(ctx, pn, "nodeType");
    let pn_nt: i32 = 0;
    * = JS_ToInt32(ctx, &pn_nt, pn_nt_v);
    JS_FreeValue(ctx, pn_nt_v);
    if (pn_nt != 11) {
        const ch = JS_GetPropertyStr(ctx, pn, "children");
        defer JS_FreeValue(ctx, ch);
        if (cmIsObject(ch)) {
            const len_v = JS_GetPropertyStr(ctx, ch, "length");
            let len_i: i32 = 0;
            * = JS_ToInt32(ctx, &len_i, len_v);
            JS_FreeValue(ctx, len_v);
            if (len_i > 0) {
                sc = len_i;
                let k: i32 = 0;
                while (k < len_i) : (k += 1) {
                    const item = JS_GetPropertyUint32(ctx, ch, @as(u32, @intCast(k)));
                    defer JS_FreeValue(ctx, item);
                    if (item.tag == el.tag && item.u.uint64 == el.u.uint64) {
                        si = k + 1;
                        break;
                    }
                }
                return [si, sc];
            }
        }
    }
    const cns = JS_GetPropertyStr(ctx, pn, "childNodes");
    defer JS_FreeValue(ctx, cns);
    if (cmIsObject(cns)) {
        const len_v = JS_GetPropertyStr(ctx, cns, "length");
        let len_i: i32 = 0;
        * = JS_ToInt32(ctx, &len_i, len_v);
        JS_FreeValue(ctx, len_v);
        if (len_i > 0) {
            let elem_count: i32 = 0;
            let k: i32 = 0;
            while (k < len_i) : (k += 1) {
                const item = JS_GetPropertyUint32(ctx, cns, @as(u32, @intCast(k)));
                defer JS_FreeValue(ctx, item);
                if (cmIsObject(item)) {
                    const nt_v = JS_GetPropertyStr(ctx, item, "nodeType");
                    let nt: i32 = 0;
                    * = JS_ToInt32(ctx, &nt, nt_v);
                    JS_FreeValue(ctx, nt_v);
                    if (nt == 1) {
                        elem_count += 1;
                        if (item.tag == el.tag && item.u.uint64 == el.u.uint64) si = elem_count;
                    }
                }
            }
            if (elem_count > 0) sc = elem_count;
        }
    }
    return [si, sc];
}

fn cmReplaceSiblingCalls(alloc: std.mem.Allocator, s: []const u8, si: i32, sc: i32): []const u8 {
    let out = ManagedVec<u8>.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        if (i + 13 <= s.len && std.ascii.eqlIgnoreCase(s[i .. i + 13], "sibling-index")) {
            let j = i + 13;
            while (j < s.len && (s[j] == ' ' || s[j] == '\t' || s[j] == '\n' || s[j] == '\r')) : (j += 1) {}
            if (j < s.len && s[j] == '(') {
                j += 1;
                while (j < s.len && (s[j] == ' ' || s[j] == '\t' || s[j] == '\n' || s[j] == '\r')) : (j += 1) {}
                if (j < s.len && s[j] == ')') {
                    const num_s = std.fmt.allocPrint(alloc, "{d}", .{si}) catch "1";
                    out.appendSlice(num_s) catch return s;
                    i = j + 1;
                    continue;
                }
            }
        } else if (i + 13 <= s.len && std.ascii.eqlIgnoreCase(s[i .. i + 13], "sibling-count")) {
            let j = i + 13;
            while (j < s.len && (s[j] == ' ' || s[j] == '\t' || s[j] == '\n' || s[j] == '\r')) : (j += 1) {}
            if (j < s.len && s[j] == '(') {
                j += 1;
                while (j < s.len && (s[j] == ' ' || s[j] == '\t' || s[j] == '\n' || s[j] == '\r')) : (j += 1) {}
                if (j < s.len && s[j] == ')') {
                    const num_s = std.fmt.allocPrint(alloc, "{d}", .{sc}) catch "1";
                    out.appendSlice(num_s) catch return s;
                    i = j + 1;
                    continue;
                }
            }
        }
        out.push(s[i]) catch return s;
        i += 1;
    }
    return out.toOwnedSlice() catch &.{};
}

fn applySheetCssTextOverrides(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    css_text: []const u8,
    element: JSValue,
    is_host_rule: bool,
    overrides: *ManagedStringMap<[]const u8>,
    has_overrides: *bool,
) {
    if (css_text.len == 0) return;
    const clean = cmStripCssComments(alloc, css_text);
    const chunks = cmSplitStylesheetRules(alloc, clean);
    let sib_loaded = false;
    let sib_si: i32 = 1;
    let sib_sc: i32 = 1;
    for (raw_chunk of chunks) {
        const chunk = cmTrim(raw_chunk);
        if (chunk.len == 0 || chunk[0] == '@') continue;
        const brace = std.mem.indexOfScalar(u8, chunk, '{') orelse continue;
        const close = std.mem.lastIndexOfScalar(u8, chunk, '}') orelse continue;
        if (brace == 0 || close <= brace) continue;
        const sel_text = cmTrim(chunk[0..brace]);
        let body_text = cmTrim(chunk[brace + 1 .. close]);
        const matched = if (is_host_rule)
            cmMatchHostRule(ctx, alloc, element, sel_text)
        else
            cmMatchShadowRule(ctx, alloc, element, sel_text);
        if (!matched) continue;
        if (cmHasSiblingCall(body_text)) {
            if (!sib_loaded) {
                const pair = cmGetSiblingIndexCount(ctx, element);
                sib_si = pair[0];
                sib_sc = pair[1];
                sib_loaded = true;
            }
            body_text = cmReplaceSiblingCalls(alloc, body_text, sib_si, sib_sc);
        }
        has_overrides.* = true;
        cmParseDeclsIntoOverrides(alloc, body_text, true, overrides);
    }
}

fn cmCollectAdoptedSheetsDedup(ctx: *JSContext, alloc: std.mem.Allocator, sheets_arr: JSValue): []JSValue {
    if (!JS_IsArray(sheets_arr)) return [];
    const len_val = JS_GetPropertyStr(ctx, sheets_arr, "length");
    defer JS_FreeValue(ctx, len_val);
    let len_i: i32 = 0;
    if (JS_ToInt32(ctx, &len_i, len_val) != 0 || len_i <= 0) return [];
    const len_u = @as(u32, @intCast(len_i));

    let rev = ManagedVec<JSValue>.init(alloc);
    let i: u32 = len_u;
    while (i > 0) {
        i -= 1;
        const s = JS_GetPropertyUint32(ctx, sheets_arr, i);
        if (!cmIsObject(s)) {
            JS_FreeValue(ctx, s);
            continue;
        }
        let seen = false;
        for (ex of rev.items) {
            if (cmSameJsValue(ex, s)) {
                seen = true;
                break;
            }
        }
        if (seen) {
            JS_FreeValue(ctx, s);
            continue;
        }
        rev.push(s) catch {
            JS_FreeValue(ctx, s);
            break;
        };
    }
    std.mem.reverse(JSValue, rev.items);
    return rev.toOwnedSlice() catch [];
}

fn cmFreeSheetSlice(ctx: *JSContext, sheets: []JSValue) {
    for (s of sheets) {
        JS_FreeValue(ctx, s);
    }
}

fn cmSheetIsDisabled(ctx: *JSContext, sheet: JSValue): bool {
    const dis = JS_GetPropertyStr(ctx, sheet, "disabled");
    defer JS_FreeValue(ctx, dis);
    return JS_ToBool(ctx, dis) > 0;
}

fn getDynamicLinkOverrides(cctx: CmCtx, element: JSValue): ManagedStringMap<[]const u8>? {
    if (!cmIsObject(element)) return null;
    const nt_val = JS_GetPropertyStr(cctx.ctx, element, "nodeType");
    defer JS_FreeValue(cctx.ctx, nt_val);
    let nt: i32 = 0;
    if (JS_ToInt32(cctx.ctx, &nt, nt_val) != 0 || nt != 1) return null;

    const ic_val = JS_GetPropertyStr(cctx.ctx, element, "isConnected");
    defer JS_FreeValue(cctx.ctx, ic_val);
    if (ic_val.tag == JS_TAG_BOOL && JS_ToBool(cctx.ctx, ic_val) == 0) return null;

    let overrides = ManagedStringMap<[]const u8>.init(cctx.alloc);
    let has_overrides = false;

    const sr = JS_GetPropertyStr(cctx.ctx, element, "_shadowRoot");
    defer JS_FreeValue(cctx.ctx, sr);
    if (cmIsObject(sr)) {
        const sr_adopted = JS_GetPropertyStr(cctx.ctx, sr, "adoptedStyleSheets");
        defer JS_FreeValue(cctx.ctx, sr_adopted);
        const host_sheets = cmCollectAdoptedSheetsDedup(cctx.ctx, cctx.alloc, sr_adopted);
        defer cmFreeSheetSlice(cctx.ctx, host_sheets);
        for (s of host_sheets) {
            if (cmSheetIsDisabled(cctx.ctx, s)) continue;
            const css_txt = cmGetPropStrAlloc(cctx, s, "_cascadeCssText") ?? "";
            applySheetCssTextOverrides(cctx.ctx, cctx.alloc, css_txt, element, true, &overrides, &has_overrides);
        }
    }

    const grn_fn = JS_GetPropertyStr(cctx.ctx, element, "getRootNode");
    defer JS_FreeValue(cctx.ctx, grn_fn);
    if (JS_IsFunction(cctx.ctx, grn_fn)) {
        const rn = JS_Call(cctx.ctx, grn_fn, element, 0, cmDummyPtr());
        if (jsIsException(rn)) {
            cmClearException(cctx.ctx);
        } else {
            defer JS_FreeValue(cctx.ctx, rn);
            if (cmIsObject(rn)) {
                const rn_nt_val = JS_GetPropertyStr(cctx.ctx, rn, "nodeType");
                defer JS_FreeValue(cctx.ctx, rn_nt_val);
                let rn_nt: i32 = 0;
                const rn_host = JS_GetPropertyStr(cctx.ctx, rn, "host");
                defer JS_FreeValue(cctx.ctx, rn_host);
                if (JS_ToInt32(cctx.ctx, &rn_nt, rn_nt_val) == 0 && rn_nt == 11 && !cmIsNullOrUndef(rn_host) && JS_ToBool(cctx.ctx, rn_host) > 0) {
                    const sr_qsa = JS_GetPropertyStr(cctx.ctx, rn, "querySelectorAll");
                    defer JS_FreeValue(cctx.ctx, sr_qsa);
                    if (JS_IsFunction(cctx.ctx, sr_qsa)) {
                        const j_st_tag = jsNewString(cctx.ctx, "style");
                        defer JS_FreeValue(cctx.ctx, j_st_tag);
                        let sq_args: [1]JSValue = [j_st_tag];
                        const sr_styles = JS_Call(cctx.ctx, sr_qsa, rn, 1, unsafe { @ptrCast(&sq_args[0]) });
                        if (jsIsException(sr_styles)) {
                            cmClearException(cctx.ctx);
                        } else {
                            defer JS_FreeValue(cctx.ctx, sr_styles);
                            let sr_st_len: i32 = 0;
                            if (cmIsObject(sr_styles)) {
                                const j_slen = JS_GetPropertyStr(cctx.ctx, sr_styles, "length");
                                defer JS_FreeValue(cctx.ctx, j_slen);
                                * = JS_ToInt32(cctx.ctx, &sr_st_len, j_slen);
                            }
                            let si: u32 = 0;
                            const sr_st_u = if (sr_st_len > 0) @as(u32, @intCast(sr_st_len)) else @as(u32, 0);
                            while (si < sr_st_u) : (si += 1) {
                                const st = JS_GetPropertyUint32(cctx.ctx, sr_styles, si);
                                defer JS_FreeValue(cctx.ctx, st);
                                if (!cmIsObject(st)) continue;

                                const st_grn = JS_GetPropertyStr(cctx.ctx, st, "getRootNode");
                                defer JS_FreeValue(cctx.ctx, st_grn);
                                if (JS_IsFunction(cctx.ctx, st_grn)) {
                                    const st_rn = JS_Call(cctx.ctx, st_grn, st, 0, cmDummyPtr());
                                    if (jsIsException(st_rn)) {
                                        cmClearException(cctx.ctx);
                                        continue;
                                    }
                                    defer JS_FreeValue(cctx.ctx, st_rn);
                                    if (!cmIsObject(st_rn) || st_rn.u.uint64 != rn.u.uint64) continue;
                                }

                                if (cmSheetIsDisabled(cctx.ctx, st)) continue;
                                let css_txt: []const u8 = "";
                                const st_sheet = JS_GetPropertyStr(cctx.ctx, st, "sheet");
                                defer JS_FreeValue(cctx.ctx, st_sheet);
                                if (cmIsObject(st_sheet)) {
                                    if (cmSheetIsDisabled(cctx.ctx, st_sheet)) continue;
                                    const sheet_css = cmGetPropStrAlloc(cctx, st_sheet, "_cascadeCssText") ?? "";
                                    if (sheet_css.len > 0) {
                                        css_txt = sheet_css;
                                    } else {
                                        const hcm = JS_GetPropertyStr(cctx.ctx, st_sheet, "_hasCssomMutation");
                                        defer JS_FreeValue(cctx.ctx, hcm);
                                        if (JS_ToBool(cctx.ctx, hcm) <= 0) {
                                            css_txt = cmGetPropStrAlloc(cctx, st, "textContent") ?? "";
                                        }
                                    }
                                } else {
                                    css_txt = cmGetPropStrAlloc(cctx, st, "textContent") ?? "";
                                }
                                if (css_txt.len > 0) {
                                    applySheetCssTextOverrides(cctx.ctx, cctx.alloc, css_txt, element, false, &overrides, &has_overrides);
                                }
                            }
                        }
                    }

                    const rn_adopted = JS_GetPropertyStr(cctx.ctx, rn, "adoptedStyleSheets");
                    defer JS_FreeValue(cctx.ctx, rn_adopted);
                    const sr_sheets = cmCollectAdoptedSheetsDedup(cctx.ctx, cctx.alloc, rn_adopted);
                    defer cmFreeSheetSlice(cctx.ctx, sr_sheets);
                    for (s of sr_sheets) {
                        if (cmSheetIsDisabled(cctx.ctx, s)) continue;
                        const css_txt = cmGetPropStrAlloc(cctx, s, "_cascadeCssText") ?? "";
                        applySheetCssTextOverrides(cctx.ctx, cctx.alloc, css_txt, element, false, &overrides, &has_overrides);
                    }
                    if (has_overrides) return overrides;
                    return null;
                }
            }
        }
    }

    let doc = JS_GetPropertyStr(cctx.ctx, element, "ownerDocument");
    if (!cmIsObject(doc)) {
        JS_FreeValue(cctx.ctx, doc);
        doc = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, "document");
    }
    defer JS_FreeValue(cctx.ctx, doc);
    if (!cmIsObject(doc)) {
        if (has_overrides) return overrides;
        return null;
    }

    const qsa_fn = JS_GetPropertyStr(cctx.ctx, doc, "querySelectorAll");
    defer JS_FreeValue(cctx.ctx, qsa_fn);
    if (!JS_IsFunction(cctx.ctx, qsa_fn)) {
        if (has_overrides) return overrides;
        return null;
    }

    let inline_only: f64 = 0.0;
    const j_inline = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, "__capsurf_inlineStyleEpoch");
    defer JS_FreeValue(cctx.ctx, j_inline);
    * = JS_ToFloat64(cctx.ctx, &inline_only, j_inline);
    if (!std.math.isFinite(inline_only)) inline_only = 0.0;

    let dom_epoch: f64 = 0.0;
    const j_dom = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, "__capsurf_domMutationEpoch");
    defer JS_FreeValue(cctx.ctx, j_dom);
    * = JS_ToFloat64(cctx.ctx, &dom_epoch, j_dom);
    if (!std.math.isFinite(dom_epoch)) dom_epoch = 0.0;

    const cur_dom_epoch = dom_epoch - inline_only;
    const j_cached = JS_GetPropertyStr(cctx.ctx, doc, "_noLinkCacheEpoch");
    defer JS_FreeValue(cctx.ctx, j_cached);
    let cached_epoch: f64 = -1.0;
    if (j_cached.tag == JS_TAG_INT || j_cached.tag == JS_TAG_FLOAT64) {
        * = JS_ToFloat64(cctx.ctx, &cached_epoch, j_cached);
        if (cached_epoch == cur_dom_epoch) {
            if (has_overrides) return overrides;
            return null;
        }
    }

    const j_link_tag = jsNewString(cctx.ctx, "link");
    defer JS_FreeValue(cctx.ctx, j_link_tag);
    let q_args: [1]JSValue = [j_link_tag];
    const links = JS_Call(cctx.ctx, qsa_fn, doc, 1, unsafe { @ptrCast(&q_args[0]) });
    if (jsIsException(links)) {
        cmClearException(cctx.ctx);
        if (has_overrides) return overrides;
        return null;
    }
    defer JS_FreeValue(cctx.ctx, links);

    let links_len: i32 = 0;
    if (cmIsObject(links)) {
        const j_len = JS_GetPropertyStr(cctx.ctx, links, "length");
        defer JS_FreeValue(cctx.ctx, j_len);
        * = JS_ToInt32(cctx.ctx, &links_len, j_len);
    }
    if (links_len <= 0) {
        * = JS_SetPropertyStr(cctx.ctx, doc, "_noLinkCacheEpoch", jsFloat(cur_dom_epoch));
        if (has_overrides) return overrides;
        return null;
    }

    let li: u32 = 0;
    const links_u = @as(u32, @intCast(links_len));
    while (li < links_u) : (li += 1) {
        const link = JS_GetPropertyUint32(cctx.ctx, links, li);
        defer JS_FreeValue(cctx.ctx, link);
        if (!cmIsObject(link)) continue;

        const l_ic = JS_GetPropertyStr(cctx.ctx, link, "isConnected");
        defer JS_FreeValue(cctx.ctx, l_ic);
        if (l_ic.tag == JS_TAG_BOOL && JS_ToBool(cctx.ctx, l_ic) == 0) continue;

        const get_attr = JS_GetPropertyStr(cctx.ctx, link, "getAttribute");
        defer JS_FreeValue(cctx.ctx, get_attr);
        if (!JS_IsFunction(cctx.ctx, get_attr)) continue;

        const l_dis = JS_GetPropertyStr(cctx.ctx, link, "disabled");
        defer JS_FreeValue(cctx.ctx, l_dis);
        if (JS_ToBool(cctx.ctx, l_dis) > 0) continue;

        const has_attr = JS_GetPropertyStr(cctx.ctx, link, "hasAttribute");
        defer JS_FreeValue(cctx.ctx, has_attr);
        if (JS_IsFunction(cctx.ctx, has_attr)) {
            const j_dis_s = jsNewString(cctx.ctx, "disabled");
            defer JS_FreeValue(cctx.ctx, j_dis_s);
            let ha_args: [1]JSValue = [j_dis_s];
            const ha_res = JS_Call(cctx.ctx, has_attr, link, 1, unsafe { @ptrCast(&ha_args[0]) });
            if (jsIsException(ha_res)) {
                cmClearException(cctx.ctx);
            } else {
                defer JS_FreeValue(cctx.ctx, ha_res);
                if (JS_ToBool(cctx.ctx, ha_res) > 0) continue;
            }
        }

        const j_rel_s = jsNewString(cctx.ctx, "rel");
        defer JS_FreeValue(cctx.ctx, j_rel_s);
        let rel_args: [1]JSValue = [j_rel_s];
        const rel_val = JS_Call(cctx.ctx, get_attr, link, 1, unsafe { @ptrCast(&rel_args[0]) });
        if (jsIsException(rel_val)) {
            cmClearException(cctx.ctx);
            continue;
        }
        const rel_str = cmToLowerAlloc(cctx.alloc, cmTrim(cmJsToStr(cctx, rel_val)));
        JS_FreeValue(cctx.ctx, rel_val);

        let has_stylesheet = false;
        let has_alternate = false;
        let rit = std.mem.tokenizeAny(u8, rel_str, " \t\n\r\x0c\x0b");
        while (tok := rit.next()) {
            if (std.mem.eql(u8, tok, "stylesheet")) has_stylesheet = true;
            if (std.mem.eql(u8, tok, "alternate")) has_alternate = true;
        }
        if (!has_stylesheet) continue;
        if (has_alternate) {
            const exp_en = JS_GetPropertyStr(cctx.ctx, link, "_explicitlyEnabled");
            defer JS_FreeValue(cctx.ctx, exp_en);
            if (JS_ToBool(cctx.ctx, exp_en) == 0) continue;
        }

        const j_media_s = jsNewString(cctx.ctx, "media");
        defer JS_FreeValue(cctx.ctx, j_media_s);
        let media_args: [1]JSValue = [j_media_s];
        const media_val = JS_Call(cctx.ctx, get_attr, link, 1, unsafe { @ptrCast(&media_args[0]) });
        if (jsIsException(media_val)) {
            cmClearException(cctx.ctx);
            continue;
        }
        const media_str = cmJsToStr(cctx, media_val);
        JS_FreeValue(cctx.ctx, media_val);
        if (!evalLinkMediaMatchesScreen(cctx.alloc, media_str)) continue;

        const sheet = JS_GetPropertyStr(cctx.ctx, link, "sheet");
        defer JS_FreeValue(cctx.ctx, sheet);
        if (!cmIsObject(sheet) || cmSheetIsDisabled(cctx.ctx, sheet)) continue;

        const load_fn = JS_GetPropertyStr(cctx.ctx, sheet, "_loadLinkSheet");
        defer JS_FreeValue(cctx.ctx, load_fn);
        if (JS_IsFunction(cctx.ctx, load_fn)) {
            const lr = JS_Call(cctx.ctx, load_fn, sheet, 0, cmDummyPtr());
            if (jsIsException(lr)) cmClearException(cctx.ctx) else JS_FreeValue(cctx.ctx, lr);
        }

        const raw_css_prop = cmGetPropStrAlloc(cctx, sheet, "_cascadeCssText") ?? "";
        const raw_css = if (raw_css_prop.len > 0) raw_css_prop else cmGetLinkDataCssAlloc(cctx, link, get_attr);
        if (raw_css.len == 0) continue;
        const clean_css = cmStripCssComments(cctx.alloc, raw_css);
        const chunks = cmSplitStylesheetRules(cctx.alloc, clean_css);
        for (raw_chunk of chunks) {
            const chunk = cmTrim(raw_chunk);
            if (chunk.len == 0 || chunk[0] == '@') continue;
            const brace = std.mem.indexOfScalar(u8, chunk, '{') orelse continue;
            const close = std.mem.lastIndexOfScalar(u8, chunk, '}') orelse continue;
            if (brace == 0 || close <= brace) continue;
            const sel_text = cmTrim(chunk[0..brace]);
            const body_text = cmTrim(chunk[brace + 1 .. close]);
            if (!cmElMatches(cctx.ctx, element, sel_text)) continue;
            has_overrides = true;
            cmParseDeclsIntoOverrides(cctx.alloc, body_text, false, &overrides);
        }
    }

    if (has_overrides) return overrides;
    return null;
}

// =========================================================================
// 6. serializeComputedGradient & normalizePropColors
// =========================================================================

fn cmIsColorFuncToken(t: []const u8): bool {
    if (t.len == 0) return false;
    if (t[0] == '#') return true;
    return cmStartsWithIgnoreCase(t, "rgb(") ||
        cmStartsWithIgnoreCase(t, "rgba(") ||
        cmStartsWithIgnoreCase(t, "hsl(") ||
        cmStartsWithIgnoreCase(t, "hsla(") ||
        cmStartsWithIgnoreCase(t, "hwb(") ||
        cmStartsWithIgnoreCase(t, "lab(") ||
        cmStartsWithIgnoreCase(t, "lch(") ||
        cmStartsWithIgnoreCase(t, "oklab(") ||
        cmStartsWithIgnoreCase(t, "oklch(") ||
        cmStartsWithIgnoreCase(t, "color(");
}

fn cmIsGradientCall(s: []const u8): bool {
    const t = cmTrim(s);
    const body = if (cmStartsWithIgnoreCase(t, "repeating-")) t[10..t.len] else t;
    return cmStartsWithIgnoreCase(body, "linear-gradient(") ||
        cmStartsWithIgnoreCase(body, "radial-gradient(") ||
        cmStartsWithIgnoreCase(body, "conic-gradient(");
}

fn cmContainsGradientCall(s: []const u8): bool {
    return cmIndexOfIgnoreCase(s, "linear-gradient(") != null ||
        cmIndexOfIgnoreCase(s, "radial-gradient(") != null ||
        cmIndexOfIgnoreCase(s, "conic-gradient(") != null;
}

fn cmContainsNonLegacyColorFunc(s: []const u8): bool {
    const funcs: [6][]const u8 = [
        "lab(",
        "oklab(",
        "lch(",
        "oklch(",
        "color(",
        "color-mix(",
    ];
    for (fn_p of funcs) {
        let pos: usize = 0;
        while (pos < s.len) {
            const idx = cmIndexOfIgnoreCase(s[pos..s.len], fn_p) orelse break;
            const abs_idx = pos + idx;
            if (abs_idx == 0 || (!cmIsAlpha(s[abs_idx - 1]) && !cmIsDigit(s[abs_idx - 1]) && s[abs_idx - 1] != '-' && s[abs_idx - 1] != '_')) {
                return true;
            }
            pos = abs_idx + fn_p.len;
        }
    }
    return false;
}

fn cmIsRectInterpSpace(sp: []const u8): bool {
    return std.mem.eql(u8, sp, "srgb") ||
        std.mem.eql(u8, sp, "srgb-linear") ||
        std.mem.eql(u8, sp, "display-p3") ||
        std.mem.eql(u8, sp, "a98-rgb") ||
        std.mem.eql(u8, sp, "prophoto-rgb") ||
        std.mem.eql(u8, sp, "rec2020") ||
        std.mem.eql(u8, sp, "lab") ||
        std.mem.eql(u8, sp, "oklab") ||
        std.mem.eql(u8, sp, "xyz") ||
        std.mem.eql(u8, sp, "xyz-d50") ||
        std.mem.eql(u8, sp, "xyz-d65");
}

fn cmIsPolarInterpSpace(sp: []const u8): bool {
    return std.mem.eql(u8, sp, "hsl") ||
        std.mem.eql(u8, sp, "hwb") ||
        std.mem.eql(u8, sp, "lch") ||
        std.mem.eql(u8, sp, "oklch");
}

fn cmIsHueMethod(hm: []const u8): bool {
    return std.mem.eql(u8, hm, "shorter") ||
        std.mem.eql(u8, hm, "longer") ||
        std.mem.eql(u8, hm, "increasing") ||
        std.mem.eql(u8, hm, "decreasing");
}

fn cmJoinTokens(alloc: std.mem.Allocator, toks: []const []const u8, sep: []const u8): []const u8 {
    let out = ManagedVec<u8>.init(alloc);
    let first = true;
    for (t of toks) {
        if (t.len == 0) continue;
        if (!first) out.appendSlice(sep) catch return "";
        out.appendSlice(t) catch return "";
        first = false;
    }
    return out.toOwnedSlice() catch &.{};
}

fn cmNormGradientStop(cctx: CmCtx, stop_str: []const u8): []const u8 {
    const toks = cmSplitCssTokens(cctx.alloc, cmTrim(stop_str));
    let out_toks = ManagedVec<[]const u8>.init(cctx.alloc);
    for (t of toks) {
        const tl = cmToLowerAlloc(cctx.alloc, t);
        if (named := cmCallGlobalStr1(cctx, "__capsurf_lookupNamedColorRgb", tl)) {
            if (named.len > 0) {
                out_toks.push(named) catch continue;
                continue;
            }
        }
        if (cmIsColorFuncToken(t)) {
            if (nc := cmCallGlobalStr1(cctx, "__capsurf_normalizeCssColor", t)) {
                out_toks.push(nc) catch continue;
                continue;
            }
        }
        out_toks.push(t) catch continue;
    }
    return unsafe { cctx.alloc.dupe(u8, cmJoinTokens(cctx.alloc, out_toks.items, " ")) } catch "";
}

fn cmHasWordIgnoreCase(s: []const u8, word: []const u8): bool {
    let pos: usize = 0;
    while (pos < s.len) {
        const idx = cmIndexOfIgnoreCase(s[pos..s.len], word) orelse return false;
        const abs_idx = pos + idx;
        const left_ok = abs_idx == 0 || (!cmIsAlpha(s[abs_idx - 1]) && !cmIsDigit(s[abs_idx - 1]) && s[abs_idx - 1] != '-' && s[abs_idx - 1] != '_');
        const right_pos = abs_idx + word.len;
        const right_ok = right_pos >= s.len || (!cmIsAlpha(s[right_pos]) && !cmIsDigit(s[right_pos]) && s[right_pos] != '-' && s[right_pos] != '_');
        if (left_ok && right_ok) return true;
        pos = abs_idx + 1;
    }
    return false;
}

fn serializeComputedGradient(cctx: CmCtx, alloc: std.mem.Allocator, val_s: []const u8): []const u8 {
    const t = cmTrim(val_s);
    if (!cmIsGradientCall(t) || t[t.len - 1] != ')') return val_s;
    const paren = std.mem.indexOfScalar(u8, t, '(') orelse return val_s;
    const fn_name = cmToLowerAlloc(alloc, t[0..paren]);
    const inner = t[paren + 1 .. t.len - 1];
    const raw_args = cmSplitTopLevelComma(alloc, inner);
    if (raw_args.len == 0) return val_s;

    let args = ManagedVec<[]const u8>.init(alloc);
    for (a of raw_args) {
        args.push(a) catch return val_s;
    }

    if (args.items.len >= 2) {
        const toks0 = cmSplitCssTokens(alloc, args.items[0]);
        let in_idx: usize? = null;
        let ti: usize = 0;
        while (ti < toks0.len) : (ti += 1) {
            if (cmEqlIgnoreCase(toks0[ti], "in")) {
                in_idx = ti;
                break;
            }
        }

        let interp_str: []const u8 = "";
        let rem_toks0 = ManagedVec<[]const u8>.init(alloc);
        let used_in = false;
        if (ii := in_idx) {
            if (ii + 1 < toks0.len) {
                const sp_l = cmToLowerAlloc(alloc, toks0[ii + 1]);
                if (cmIsRectInterpSpace(sp_l)) {
                    const mapped_sp = if (std.mem.eql(u8, sp_l, "xyz")) "xyz-d65" else sp_l;
                    interp_str = std.fmt.allocPrint(alloc, "in {s}", .{mapped_sp}) catch "";
                    for (rt_tok of toks0[0..ii]) { rem_toks0.push(rt_tok) catch {}; }
                    for (rt_tok of toks0[ii + 2 .. toks0.len]) { rem_toks0.push(rt_tok) catch {}; }
                    used_in = true;
                } else if (cmIsPolarInterpSpace(sp_l)) {
                    let end_idx = ii + 2;
                    let hue_part: []const u8 = "";
                    if (ii + 3 < toks0.len &&
                        cmIsHueMethod(cmToLowerAlloc(alloc, toks0[ii + 2])) &&
                        cmEqlIgnoreCase(toks0[ii + 3], "hue"))
                    {
                        const hm = cmToLowerAlloc(alloc, toks0[ii + 2]);
                        if (!std.mem.eql(u8, hm, "shorter")) {
                            hue_part = std.fmt.allocPrint(alloc, "{s} hue", .{hm}) catch "";
                        }
                        end_idx = ii + 4;
                    }
                    if (hue_part.len > 0) {
                        interp_str = std.fmt.allocPrint(alloc, "in {s} {s}", .{ sp_l, hue_part }) catch "";
                    } else {
                        interp_str = std.fmt.allocPrint(alloc, "in {s}", .{sp_l}) catch "";
                    }
                    for (rt_tok of toks0[0..ii]) { rem_toks0.push(rt_tok) catch {}; }
                    for (rt_tok of toks0[end_idx..toks0.len]) { rem_toks0.push(rt_tok) catch {}; }
                    used_in = true;
                }
            }
        }
        if (!used_in) {
            for (rt_tok of toks0) { rem_toks0.push(rt_tok) catch {}; }
        }

        if (interp_str.len > 0) {
            let has_non_legacy = false;
            for (a of args.items[1..]) {
                if (cmContainsNonLegacyColorFunc(a)) {
                    has_non_legacy = true;
                    break;
                }
            }
            if ((!has_non_legacy && std.mem.eql(u8, interp_str, "in srgb")) ||
                (has_non_legacy && std.mem.eql(u8, interp_str, "in oklab")))
            {
                interp_str = "";
            }
        }

        const rem_str = cmTrim(cmJoinTokens(alloc, rem_toks0.items, " "));
        const rem_low = cmToLowerAlloc(alloc, cmCollapseWsAlloc(alloc, rem_str));

        if (std.mem.eql(u8, fn_name, "linear-gradient") || std.mem.eql(u8, fn_name, "repeating-linear-gradient")) {
            const is_default_dir = std.mem.eql(u8, rem_low, "to bottom") || std.mem.eql(u8, rem_low, "180deg");
            const head = if (is_default_dir) "" else rem_str;
            const head_parts: [2][]const u8 = [head, interp_str];
            const comb = cmTrim(cmJoinTokens(alloc, &head_parts, " "));
            let start_idx: usize = 0;
            if (comb.len > 0) {
                args.items[0] = comb;
            } else if (in_idx != null || is_default_dir) {
                start_idx = 1;
            }
            let mapped = ManagedVec<[]const u8>.init(alloc);
            let idx = start_idx;
            while (idx < args.items.len) : (idx += 1) {
                if (idx == 0 && comb.len > 0) {
                    mapped.push(args.items[idx]) catch {};
                } else {
                    mapped.push(cmNormGradientStop(cctx, args.items[idx])) catch {};
                }
            }
            return std.fmt.allocPrint(alloc, "{s}({s})", .{ fn_name, cmJoinTokens(alloc, mapped.items, ", ") }) catch val_s;
        }

        if (std.mem.eql(u8, fn_name, "radial-gradient") || std.mem.eql(u8, fn_name, "repeating-radial-gradient")) {
            let head = rem_str;
            const has_radial_kw = cmHasWordIgnoreCase(rem_low, "ellipse") ||
                cmHasWordIgnoreCase(rem_low, "circle") ||
                cmHasWordIgnoreCase(rem_low, "closest-side") ||
                cmHasWordIgnoreCase(rem_low, "closest-corner") ||
                cmHasWordIgnoreCase(rem_low, "farthest-side") ||
                cmHasWordIgnoreCase(rem_low, "farthest-corner") ||
                cmHasWordIgnoreCase(rem_low, "at");
            if (has_radial_kw) {
                const at_idx = std.mem.indexOf(u8, rem_low, " at ");
                let shape_part: []const u8 = "";
                let pos_part: []const u8 = "";
                if (ai := at_idx) {
                    shape_part = if (ai <= rem_str.len) rem_str[0..ai] else rem_str;
                    pos_part = if (ai + 1 <= rem_str.len) rem_str[ai + 1 .. rem_str.len] else "";
                } else if (std.mem.startsWith(u8, rem_low, "at ")) {
                    pos_part = rem_str;
                } else {
                    shape_part = rem_str;
                }
                if (shape_part.len > 0) {
                    const s_toks = cmSplitCssTokens(alloc, shape_part);
                    let kept = ManagedVec<[]const u8>.init(alloc);
                    for (st of s_toks) {
                        const stl = cmToLowerAlloc(alloc, st);
                        if (!std.mem.eql(u8, stl, "ellipse") && !std.mem.eql(u8, stl, "farthest-corner")) {
                            kept.push(st) catch {};
                        }
                    }
                    shape_part = cmJoinTokens(alloc, kept.items, " ");
                }
                const sp_parts: [2][]const u8 = [shape_part, pos_part];
                head = cmTrim(cmJoinTokens(alloc, &sp_parts, " "));
            }
            const head_parts: [2][]const u8 = [head, interp_str];
            const comb = cmTrim(cmJoinTokens(alloc, &head_parts, " "));
            const has_default_radial = cmHasWordIgnoreCase(rem_low, "ellipse") || cmHasWordIgnoreCase(rem_low, "farthest-corner");
            let start_idx: usize = 0;
            if (comb.len > 0) {
                args.items[0] = comb;
            } else if (in_idx != null || has_default_radial) {
                start_idx = 1;
            }
            let mapped = ManagedVec<[]const u8>.init(alloc);
            let idx = start_idx;
            while (idx < args.items.len) : (idx += 1) {
                if (idx == 0 && comb.len > 0) {
                    mapped.push(args.items[idx]) catch {};
                } else {
                    mapped.push(cmNormGradientStop(cctx, args.items[idx])) catch {};
                }
            }
            return std.fmt.allocPrint(alloc, "{s}({s})", .{ fn_name, cmJoinTokens(alloc, mapped.items, ", ") }) catch val_s;
        }

        if (in_idx != null) {
            const head_parts: [2][]const u8 = [rem_str, interp_str];
            const comb = cmTrim(cmJoinTokens(alloc, &head_parts, " "));
            let start_idx: usize = 0;
            if (comb.len > 0) {
                args.items[0] = comb;
            } else {
                start_idx = 1;
            }
            let mapped = ManagedVec<[]const u8>.init(alloc);
            let idx = start_idx;
            while (idx < args.items.len) : (idx += 1) {
                if (idx == 0 && comb.len > 0) {
                    mapped.push(args.items[idx]) catch {};
                } else {
                    mapped.push(cmNormGradientStop(cctx, args.items[idx])) catch {};
                }
            }
            return std.fmt.allocPrint(alloc, "{s}({s})", .{ fn_name, cmJoinTokens(alloc, mapped.items, ", ") }) catch val_s;
        }
    }

    let mapped = ManagedVec<[]const u8>.init(alloc);
    for (a of args.items) {
        mapped.push(cmNormGradientStop(cctx, a)) catch {};
    }
    return std.fmt.allocPrint(alloc, "{s}({s})", .{ fn_name, cmJoinTokens(alloc, mapped.items, ", ") }) catch val_s;
}

fn cmIsMultiColorProp(k: []const u8): bool {
    return std.mem.eql(u8, k, "border-color") ||
        std.mem.eql(u8, k, "border-block-color") ||
        std.mem.eql(u8, k, "border-inline-color") ||
        std.mem.eql(u8, k, "caret-color") ||
        std.mem.eql(u8, k, "scrollbar-color");
}

fn cmIsColorSkipProp(k: []const u8): bool {
    return std.mem.eql(u8, k, "animation-name") ||
        std.mem.eql(u8, k, "font-family") ||
        std.mem.eql(u8, k, "content") ||
        std.mem.eql(u8, k, "quotes") ||
        std.mem.eql(u8, k, "grid-row-start") ||
        std.mem.eql(u8, k, "grid-row-end") ||
        std.mem.eql(u8, k, "grid-column-start") ||
        std.mem.eql(u8, k, "grid-column-end") ||
        std.mem.eql(u8, k, "grid-row") ||
        std.mem.eql(u8, k, "grid-column") ||
        std.mem.eql(u8, k, "grid-area");
}

fn cmIsShadowLengthTok(tl: []const u8): bool {
    if (tl.len == 0) return false;
    let i: usize = 0;
    if (tl[0] == '+' || tl[0] == '-') i = 1;
    if (i < tl.len && (cmIsDigit(tl[i]) || tl[i] == '.')) return true;
    return std.mem.startsWith(u8, tl, "calc(") ||
        std.mem.startsWith(u8, tl, "min(") ||
        std.mem.startsWith(u8, tl, "max(") ||
        std.mem.startsWith(u8, tl, "clamp(");
}

fn cmContainsFromKeyword(s: []const u8): bool {
    let pos: usize = 0;
    while (pos < s.len) {
        const idx = cmIndexOfIgnoreCase(s[pos..s.len], "from") orelse return false;
        const abs_idx = pos + idx;
        const left_ok = abs_idx == 0 || (!cmIsAlpha(s[abs_idx - 1]) && !cmIsDigit(s[abs_idx - 1]) && s[abs_idx - 1] != '-' && s[abs_idx - 1] != '_');
        const right_pos = abs_idx + 4;
        if (left_ok && right_pos < s.len && cmIsWs(s[right_pos])) return true;
        pos = abs_idx + 1;
    }
    return false;
}

fn cmReplaceCurrentColorAlloc(alloc: std.mem.Allocator, s: []const u8, cc: []const u8): []const u8 {
    if (!cmHasWordIgnoreCase(s, "currentcolor")) return s;
    let out = ManagedVec<u8>.init(alloc);
    let pos: usize = 0;
    while (pos < s.len) {
        const idx = cmIndexOfIgnoreCase(s[pos..s.len], "currentcolor") orelse {
            out.appendSlice(s[pos..s.len]) catch return s;
            break;
        };
        const abs_idx = pos + idx;
        const left_ok = abs_idx == 0 || (!cmIsAlpha(s[abs_idx - 1]) && !cmIsDigit(s[abs_idx - 1]) && s[abs_idx - 1] != '-' && s[abs_idx - 1] != '_');
        const right_pos = abs_idx + 12;
        const right_ok = right_pos >= s.len || (!cmIsAlpha(s[right_pos]) && !cmIsDigit(s[right_pos]) && s[right_pos] != '-' && s[right_pos] != '_');
        if (left_ok && right_ok) {
            out.appendSlice(s[pos..abs_idx]) catch return s;
            out.appendSlice(cc) catch return s;
            pos = right_pos;
        } else {
            out.appendSlice(s[pos .. abs_idx + 1]) catch return s;
            pos = abs_idx + 1;
        }
    }
    return out.toOwnedSlice() catch &.{};
}

fn cmIsPlainNumberStr(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    if (s[i] == '+' || s[i] == '-') i += 1;
    let has_digit = false;
    while (i < s.len && cmIsDigit(s[i])) : (i += 1) has_digit = true;
    if (i < s.len && s[i] == '.') {
        i += 1;
        while (i < s.len && cmIsDigit(s[i])) : (i += 1) has_digit = true;
    }
    return has_digit && i == s.len;
}

struct CmCalcVal {
    v: f64;
    is_pct: bool;
    is_angle: bool;
}

struct CmCalcParser {
    s: []const u8;
    pos: usize;
}

fn cmCalcSkipWs(p: *CmCalcParser) {
    while (p.pos < p.s.len && cmIsWs(p.s[p.pos])) : (p.pos += 1) {}
}

fn cmCalcMatchIdent(p: *CmCalcParser, kw: []const u8): bool {
    if (p.pos + kw.len > p.s.len) return false;
    if (!cmEqlIgnoreCase(p.s[p.pos .. p.pos + kw.len], kw)) return false;
    if (p.pos + kw.len < p.s.len) {
        const next = p.s[p.pos + kw.len];
        if (cmIsAlpha(next) || cmIsDigit(next) || next == '_' || next == '-') return false;
    }
    p.pos += kw.len;
    return true;
}

fn cmCalcParsePrimary(p: *CmCalcParser): CmCalcVal? {
    cmCalcSkipWs(p);
    if (p.pos >= p.s.len) return null;
    if (p.s[p.pos] == '+') {
        p.pos += 1;
        return cmCalcParsePrimary(p);
    }
    if (p.s[p.pos] == '-') {
        // Check if this is unary minus before non-digit or parenthesized expr
        if (p.pos + 1 < p.s.len && (p.s[p.pos + 1] == '(' || cmIsAlpha(p.s[p.pos + 1]))) {
            p.pos += 1;
            if (inner := cmCalcParsePrimary(p)) {
                return CmCalcVal{ v: -inner.v, is_pct: inner.is_pct, is_angle: inner.is_angle };
            }
            return null;
        }
    }
    if (p.s[p.pos] == '(') {
        p.pos += 1;
        const inner = cmCalcParseAdd(p) orelse return null;
        cmCalcSkipWs(p);
        if (p.pos >= p.s.len || p.s[p.pos] != ')') return null;
        p.pos += 1;
        return inner;
    }
    if (cmCalcMatchIdent(p, "nan")) {
        return CmCalcVal{ v: std.math.nan(f64), is_pct: false, is_angle: false };
    }
    if (cmCalcMatchIdent(p, "infinity")) {
        return CmCalcVal{ v: std.math.inf(f64), is_pct: false, is_angle: false };
    }
    if (cmCalcMatchIdent(p, "pi")) {
        return CmCalcVal{ v: std.math.pi, is_pct: false, is_angle: false };
    }
    if (cmCalcMatchIdent(p, "e")) {
        return CmCalcVal{ v: std.math.e, is_pct: false, is_angle: false };
    }
    const start = p.pos;
    if (p.s[p.pos] == '-') p.pos += 1;
    let has_digit = false;
    while (p.pos < p.s.len && cmIsDigit(p.s[p.pos])) : (p.pos += 1) has_digit = true;
    if (p.pos < p.s.len && p.s[p.pos] == '.') {
        p.pos += 1;
        while (p.pos < p.s.len && cmIsDigit(p.s[p.pos])) : (p.pos += 1) has_digit = true;
    }
    if (!has_digit) {
        p.pos = start;
        return null;
    }
    if (p.pos < p.s.len && (p.s[p.pos] == 'e' || p.s[p.pos] == 'E')) {
        const exp_pos = p.pos;
        p.pos += 1;
        if (p.pos < p.s.len && (p.s[p.pos] == '+' || p.s[p.pos] == '-')) p.pos += 1;
        let has_exp = false;
        while (p.pos < p.s.len && cmIsDigit(p.s[p.pos])) : (p.pos += 1) has_exp = true;
        if (!has_exp) p.pos = exp_pos;
    }
    let val = std.fmt.parseFloat(f64, p.s[start..p.pos]) catch return null;
    let is_pct = false;
    let is_angle = false;
    if (p.pos < p.s.len && p.s[p.pos] == '%') {
        p.pos += 1;
        is_pct = true;
    } else if (cmCalcMatchIdent(p, "deg")) {
        is_angle = true;
    } else if (cmCalcMatchIdent(p, "rad")) {
        val = val * 180.0 / std.math.pi;
        is_angle = true;
    } else if (cmCalcMatchIdent(p, "grad")) {
        val = val * 0.9;
        is_angle = true;
    } else if (cmCalcMatchIdent(p, "turn")) {
        val = val * 360.0;
        is_angle = true;
    }
    return CmCalcVal{ v: val, is_pct: is_pct, is_angle: is_angle };
}

fn cmCalcParseMul(p: *CmCalcParser): CmCalcVal? {
    let lhs = cmCalcParsePrimary(p) orelse return null;
    while (true) {
        cmCalcSkipWs(p);
        if (p.pos >= p.s.len) break;
        const op = p.s[p.pos];
        if (op != '*' && op != '/') break;
        p.pos += 1;
        const rhs = cmCalcParsePrimary(p) orelse return null;
        if (op == '*') {
            lhs = CmCalcVal{
                v: lhs.v * rhs.v,
                is_pct: lhs.is_pct || rhs.is_pct,
                is_angle: lhs.is_angle || rhs.is_angle,
            };
        } else {
            lhs = CmCalcVal{
                v: lhs.v / rhs.v,
                is_pct: lhs.is_pct,
                is_angle: lhs.is_angle,
            };
        }
    }
    return lhs;
}

fn cmCalcParseAdd(p: *CmCalcParser): CmCalcVal? {
    let lhs = cmCalcParseMul(p) orelse return null;
    while (true) {
        cmCalcSkipWs(p);
        if (p.pos >= p.s.len) break;
        const op = p.s[p.pos];
        if (op != '+' && op != '-') break;
        p.pos += 1;
        const rhs = cmCalcParseMul(p) orelse return null;
        const v = if (op == '+') lhs.v + rhs.v else lhs.v - rhs.v;
        lhs = CmCalcVal{
            v: v,
            is_pct: lhs.is_pct || rhs.is_pct,
            is_angle: lhs.is_angle || rhs.is_angle,
        };
    }
    return lhs;
}

fn cmEvalLabCalcToken(tok: []const u8): CmCalcVal? {
    const t = cmTrim(tok);
    if (!cmStartsWithIgnoreCase(t, "calc(") || t.len < 6 || t[t.len - 1] != ')') return null;
    let p = CmCalcParser{ s: t[5 .. t.len - 1], pos: 0 };
    const res = cmCalcParseAdd(&p) orelse return null;
    cmCalcSkipWs(&p);
    if (p.pos != p.s.len) return null;
    return res;
}

fn cmFormatLabNum(alloc: std.mem.Allocator, val: f64): []const u8 {
    if (std.math.isNan(val)) return "0";
    if (!std.math.isFinite(val)) {
        return if (val > 0.0) "infinity" else "-infinity";
    }
    const scaled = @round(val * 1000000.0) / 1000000.0;
    const clean = if (scaled == 0.0) 0.0 else scaled;
    return cmFormatFloat6(alloc, clean);
}

fn cmNormalizeComputedLabColor(alloc: std.mem.Allocator, out: []const u8): []const u8 {
    if (out.len < 6 || out[out.len - 1] != ')') return out;
    if (cmIndexOfIgnoreCase(out, "calc(") == null) return out;

    let prefix_len: usize = 0;
    let fn_name: []const u8 = "";
    let is_ok = false;
    let is_lch = false;
    if (cmStartsWithIgnoreCase(out, "oklab(")) {
        prefix_len = 6;
        fn_name = "oklab";
        is_ok = true;
    } else if (cmStartsWithIgnoreCase(out, "oklch(")) {
        prefix_len = 6;
        fn_name = "oklch";
        is_ok = true;
        is_lch = true;
    } else if (cmStartsWithIgnoreCase(out, "lab(")) {
        prefix_len = 4;
        fn_name = "lab";
    } else if (cmStartsWithIgnoreCase(out, "lch(")) {
        prefix_len = 4;
        fn_name = "lch";
        is_lch = true;
    } else {
        return out;
    }

    const inner = cmTrim(out[prefix_len .. out.len - 1]);
    let slash_idx: usize? = null;
    let depth: i32 = 0;
    let idx: usize = 0;
    while (idx < inner.len) : (idx += 1) {
        const ch = inner[idx];
        if (ch == '(') {
            depth += 1;
        } else if (ch == ')' && depth > 0) {
            depth -= 1;
        } else if (ch == '/' && depth == 0) {
            slash_idx = idx;
            break;
        }
    }

    const main_part = if (si := slash_idx) cmTrim(inner[0..si]) else inner;
    const alpha_part = if (si := slash_idx) cmTrim(inner[si + 1 .. inner.len]) else "";
    const toks = cmSplitCssTokens(alloc, main_part);
    if (toks.len != 3) return out;
    if (cmEqlIgnoreCase(toks[0], "from")) return out;

    // Channel 0: L
    let s0 = toks[0];
    if (cv0 := cmEvalLabCalcToken(toks[0])) {
        let v0 = if (std.math.isNan(cv0.v)) 0.0 else cv0.v;
        if (is_ok) {
            if (cv0.is_pct) v0 = v0 / 100.0;
            v0 = @max(0.0, @min(1.0, v0));
        } else {
            v0 = @max(0.0, @min(100.0, v0));
        }
        s0 = cmFormatLabNum(alloc, v0);
    }

    // Channel 1: a (lab/oklab) or C (lch/oklch)
    let s1 = toks[1];
    if (cv1 := cmEvalLabCalcToken(toks[1])) {
        let v1 = if (std.math.isNan(cv1.v)) 0.0 else cv1.v;
        if (cv1.is_pct) {
            v1 = if (is_ok) v1 * 0.004 else if (is_lch) v1 * 1.5 else v1 * 1.25;
        }
        if (is_lch) v1 = @max(0.0, v1);
        s1 = cmFormatLabNum(alloc, v1);
    }

    // Channel 2: b (lab/oklab) or H (lch/oklch)
    let s2 = toks[2];
    if (cv2 := cmEvalLabCalcToken(toks[2])) {
        let v2 = if (std.math.isNan(cv2.v)) 0.0 else cv2.v;
        if (is_lch) {
            if (!std.math.isFinite(v2)) {
                v2 = 0.0;
            } else {
                v2 = @mod(@mod(v2, 360.0) + 360.0, 360.0);
                if (v2 >= 360.0) v2 = 0.0;
            }
        } else if (cv2.is_pct) {
            v2 = if (is_ok) v2 * 0.004 else v2 * 1.25;
        }
        s2 = cmFormatLabNum(alloc, v2);
    }

    // Alpha
    let a_suffix: []const u8 = "";
    if (alpha_part.len > 0) {
        if (cmEqlIgnoreCase(alpha_part, "none")) {
            a_suffix = " / none";
        } else if (cva := cmEvalLabCalcToken(alpha_part)) {
            let va = if (std.math.isNan(cva.v)) 0.0 else cva.v;
            if (cva.is_pct) va = va / 100.0;
            va = @max(0.0, @min(1.0, va));
            if (va < 1.0) {
                a_suffix = std.fmt.allocPrint(alloc, " / {s}", .{cmFormatLabNum(alloc, va)}) catch "";
            }
        } else {
            a_suffix = std.fmt.allocPrint(alloc, " / {s}", .{alpha_part}) catch "";
        }
    }

    return std.fmt.allocPrint(alloc, "{s}({s} {s} {s}{s})", .{ fn_name, s0, s1, s2, a_suffix }) catch out;
}

fn cmNormalizeHslOrHwbPercent(alloc: std.mem.Allocator, out: []const u8, prefix: []const u8): []const u8 {
    if (!std.mem.startsWith(u8, out, prefix) || out[out.len - 1] != ')') return out;
    const inner = cmTrim(out[prefix.len .. out.len - 1]);
    let slash_idx: usize? = std.mem.indexOfScalar(u8, inner, '/');
    const main_part = if (si := slash_idx) cmTrim(inner[0..si]) else inner;
    const alpha_part = if (si := slash_idx) cmTrim(inner[si + 1 .. inner.len]) else "";
    const toks = cmSplitCssTokens(alloc, main_part);
    if (toks.len != 3) return out;
    const c1_str = if (cmIsPlainNumberStr(toks[1]))
        (std.fmt.allocPrint(alloc, "{s}%", .{toks[1]}) catch toks[1])
    else
        toks[1];
    const c2_str = if (cmIsPlainNumberStr(toks[2]))
        (std.fmt.allocPrint(alloc, "{s}%", .{toks[2]}) catch toks[2])
    else
        toks[2];
    if (alpha_part.len > 0) {
        return std.fmt.allocPrint(alloc, "{s}{s} {s} {s} / {s})", .{ prefix, toks[0], c1_str, c2_str, alpha_part }) catch out;
    }
    return std.fmt.allocPrint(alloc, "{s}{s} {s} {s})", .{ prefix, toks[0], c1_str, c2_str }) catch out;
}

fn cmDesugarClampNoneInColor(alloc: std.mem.Allocator, col: []const u8): []const u8 {
    if (cmIndexOfIgnoreCase(col, "clamp(") == null) return col;
    if (cmIndexOfIgnoreCase(col, "none") == null) return col;
    let out = ManagedVec<u8>.init(alloc);
    let i: usize = 0;
    let changed = false;
    while (i < col.len) {
        const prev_ok = (i == 0) || (!cmIsAlpha(col[i - 1]) && !cmIsDigit(col[i - 1]) && col[i - 1] != '_' && col[i - 1] != '-');
        if (prev_ok && i + 6 <= col.len && cmStartsWithIgnoreCase(col[i..], "clamp(")) {
            let d: i32 = 1;
            let j: usize = i + 6;
            while (j < col.len && d > 0) : (j += 1) {
                if (col[j] == '(') d += 1
                else if (col[j] == ')') d -= 1;
            }
            if (d == 0) {
                const inner = col[i + 6 .. j - 1];
                const parts = cmSplitTopLevelComma(alloc, inner);
                if (parts.len == 3) {
                    const p0 = cmTrim(parts[0]);
                    const p1 = cmTrim(parts[1]);
                    const p2 = cmTrim(parts[2]);
                    if (p0.len > 0 && p1.len > 0 && p2.len > 0) {
                        const is_none0 = cmEqlIgnoreCase(p0, "none");
                        const is_none2 = cmEqlIgnoreCase(p2, "none");
                        if (is_none0 && is_none2) {
                            const s1 = cmDesugarClampNoneInColor(alloc, p1);
                            out.appendSlice("calc(") catch return col;
                            out.appendSlice(s1) catch return col;
                            out.push(')') catch return col;
                            changed = true;
                            i = j;
                            continue;
                        } else if (is_none0) {
                            const s1 = cmDesugarClampNoneInColor(alloc, p1);
                            const s2 = cmDesugarClampNoneInColor(alloc, p2);
                            out.appendSlice("min(") catch return col;
                            out.appendSlice(s1) catch return col;
                            out.appendSlice(", ") catch return col;
                            out.appendSlice(s2) catch return col;
                            out.push(')') catch return col;
                            changed = true;
                            i = j;
                            continue;
                        } else if (is_none2) {
                            const s0 = cmDesugarClampNoneInColor(alloc, p0);
                            const s1 = cmDesugarClampNoneInColor(alloc, p1);
                            out.appendSlice("max(") catch return col;
                            out.appendSlice(s0) catch return col;
                            out.appendSlice(", ") catch return col;
                            out.appendSlice(s1) catch return col;
                            out.push(')') catch return col;
                            changed = true;
                            i = j;
                            continue;
                        }
                    }
                }
            }
        }
        out.push(col[i]) catch return col;
        i += 1;
    }
    return if (changed) (out.toOwnedSlice() catch "") else col;
}

fn normalizePropColors(cctx: CmCtx, alloc: std.mem.Allocator, k: []const u8, val: []const u8, cur_color: []const u8): []const u8 {
    if (val.len == 0) return val;
    if (cmIsGradientCall(val)) {
        return serializeComputedGradient(cctx, alloc, val);
    }
    if (std.mem.eql(u8, k, "cursor") && cmContainsGradientCall(val)) {
        const parts = cmSplitTopLevelComma(alloc, val);
        if (parts.len > 0) {
            let out_parts = ManagedVec<[]const u8>.init(alloc);
            for (p of parts) {
                const pt = cmTrim(p);
                if (cmIsGradientCall(pt)) {
                    out_parts.push(serializeComputedGradient(cctx, alloc, pt)) catch {};
                } else {
                    out_parts.push(pt) catch {};
                }
            }
            return unsafe { alloc.dupe(u8, cmJoinTokens(alloc, out_parts.items, ", ")) } catch val;
        }
    }
    if ((std.mem.eql(u8, k, "box-shadow") || std.mem.eql(u8, k, "text-shadow")) && !cmEqlIgnoreCase(cmTrim(val), "none")) {
        const layers = cmSplitTopLevelComma(alloc, val);
        if (layers.len > 0) {
            const eff_cc = if (cur_color.len > 0) cur_color else "rgb(0, 0, 0)";
            let out_layers = ManagedVec<[]const u8>.init(alloc);
            for (layer of layers) {
                const toks = cmSplitCssTokens(alloc, cmTrim(layer));
                let col: []const u8 = "";
                let has_inset = false;
                let lens = ManagedVec<[]const u8>.init(alloc);
                for (t of toks) {
                    const tl = cmToLowerAlloc(alloc, t);
                    if (std.mem.eql(u8, tl, "inset")) {
                        has_inset = true;
                    } else if (cmIsShadowLengthTok(tl)) {
                        lens.push(if (std.mem.eql(u8, tl, "0")) "0px" else t) catch {};
                    } else if (std.mem.eql(u8, tl, "currentcolor")) {
                        col = eff_cc;
                    } else {
                        col = cmCallGlobalStr1(cctx, "__capsurf_normalizeCssColor", t) ?? t;
                    }
                }
                let parts = ManagedVec<[]const u8>.init(alloc);
                if (col.len > 0) parts.push(col) catch {};
                for (ln of lens.items) parts.push(ln) catch {};
                if (has_inset) parts.push("inset") catch {};
                out_layers.push(cmJoinTokens(alloc, parts.items, " ")) catch {};
            }
            return unsafe { alloc.dupe(u8, cmJoinTokens(alloc, out_layers.items, ", ")) } catch val;
        }
    }
    if (std.mem.eql(u8, k, "outline-color")) {
        const vl = cmToLowerAlloc(alloc, cmTrim(val));
        if (std.mem.eql(u8, vl, "auto")) return vl;
    }
    if (cmIsColorSkipProp(k)) return val;

    const eff_cc = if (cur_color.len > 0) cur_color else "rgb(0, 0, 0)";
    if (cmIsMultiColorProp(k)) {
        if (std.mem.eql(u8, k, "caret-color") && cmEqlIgnoreCase(cmTrim(val), "auto")) return "auto";
        const toks = cmSplitCssTokens(alloc, val);
        let arr = ManagedVec<[]const u8>.init(alloc);
        for (t of toks) {
            const tl = cmToLowerAlloc(alloc, cmTrim(t));
            if (std.mem.eql(u8, tl, "currentcolor") || (std.mem.eql(u8, k, "caret-color") && std.mem.eql(u8, tl, "auto"))) {
                arr.push(eff_cc) catch {};
            } else if (cmContainsFromKeyword(t)) {
                const td = cmDesugarClampNoneInColor(alloc, t);
                arr.push(cmCallGlobalStr2(cctx, "__capsurf_resolveRelativeColor", td, eff_cc) ?? td) catch {};
            } else {
                const td = cmDesugarClampNoneInColor(alloc, t);
                arr.push(cmCallGlobalStr1(cctx, "__capsurf_normalizeCssColor", td) ?? td) catch {};
            }
        }
        if ((std.mem.eql(u8, k, "border-block-color") || std.mem.eql(u8, k, "border-inline-color")) &&
            arr.items.len == 2 && std.mem.eql(u8, arr.items[0], arr.items[1]))
        {
            return arr.items[0];
        }
        return unsafe { alloc.dupe(u8, cmJoinTokens(alloc, arr.items, " ")) } catch val;
    }

    let resolved_val = cmDesugarClampNoneInColor(alloc, cmReplaceCurrentColorAlloc(alloc, val, eff_cc));
    if (cmContainsFromKeyword(resolved_val)) {
        resolved_val = cmCallGlobalStr2(cctx, "__capsurf_resolveRelativeColor", resolved_val, eff_cc) ?? resolved_val;
    }
    const norm_out = cmCallGlobalStr1(cctx, "__capsurf_normalizeCssColor", resolved_val) ?? resolved_val;
    if (cmStartsWithIgnoreCase(cmTrim(norm_out), "contrast-color(")) {
        return "rgb(0, 0, 0)";
    }
    if (clamped_rgb := cmClampPlainRgbBytes(alloc, norm_out)) {
        return clamped_rgb;
    }
    if (std.mem.startsWith(u8, norm_out, "hwb(")) {
        const hwb_s = cmNormalizeHslOrHwbPercent(alloc, norm_out, "hwb(");
        return unsafe { alloc.dupe(u8, hwb_s) } catch norm_out;
    }
    if (std.mem.startsWith(u8, norm_out, "hsl(")) {
        const hsl_s = cmNormalizeHslOrHwbPercent(alloc, norm_out, "hsl(");
        return unsafe { alloc.dupe(u8, hsl_s) } catch norm_out;
    }
    if (cmIndexOfIgnoreCase(norm_out, "calc(") != null) {
        const lab_s = cmNormalizeComputedLabColor(alloc, norm_out);
        return unsafe { alloc.dupe(u8, lab_s) } catch norm_out;
    }
    return norm_out;
}

// =========================================================================
// 7. resolveVarsWithOverrides
// =========================================================================

fn cmIsCustomPropIdentChar(c: u8): bool {
    return cmIsAlpha(c) || cmIsDigit(c) || c == '_' || c == '-';
}

fn resolveVarsWithOverrides(
    cctx: CmCtx,
    element: JSValue,
    val: []const u8,
    overrides: ManagedStringMap<[]const u8>?,
): []const u8 {
    if (std.mem.indexOf(u8, val, "var(") == null) return val;
    let cur = val;
    if (ov_map := overrides) {
        let pass: u32 = 0;
        while (pass < 8 && std.mem.indexOf(u8, cur, "var(") != null) : (pass += 1) {
            let changed = false;
            let out = ManagedVec<u8>.init(cctx.alloc);
            let i: usize = 0;
            while (i < cur.len) {
                const v_idx = std.mem.indexOfPos(u8, cur, i, "var(") orelse {
                    out.appendSlice(cur[i..cur.len]) catch break;
                    break;
                };
                out.appendSlice(cur[i..v_idx]) catch break;
                let p = v_idx + 4;
                while (p < cur.len && cmIsWs(cur[p])) : (p += 1) {}
                if (p + 2 <= cur.len && cur[p] == '-' && cur[p + 1] == '-') {
                    const name_start = p;
                    p += 2;
                    while (p < cur.len && cmIsCustomPropIdentChar(cur[p])) : (p += 1) {}
                    const var_name = cur[name_start..p];
                    while (p < cur.len && cmIsWs(cur[p])) : (p += 1) {}
                    let close_pos: usize? = null;
                    if (p < cur.len && cur[p] == ')') {
                        close_pos = p;
                    } else if (p < cur.len && cur[p] == ',') {
                        p += 1;
                        while (p < cur.len && cur[p] != ')') : (p += 1) {}
                        if (p < cur.len && cur[p] == ')') close_pos = p;
                    }
                    if (cp := close_pos) {
                        if (ov_val := ov_map.get(var_name)) {
                            if (ov_val.len > 0) {
                                out.appendSlice(ov_val) catch break;
                                changed = true;
                                i = cp + 1;
                                continue;
                            }
                        }
                    }
                }
                out.appendSlice("var(") catch break;
                i = v_idx + 4;
            }
            if (!changed) break;
            cur = out.toOwnedSlice() catch "";
        }
    }
    return cmCallGlobalElStr1(cctx, "__capsurf_resolveCssVars", element, cur);
}

// =========================================================================
// 8. Cascade Winning Decl Helper (for border-*-width)
// =========================================================================

fn cmFindWinningDeclValue(
    cctx: CmCtx,
    element: JSValue,
    prop: []const u8,
    cascade: JSValue,
): ([]const u8)? {
    if (!cmIsObject(cascade)) return null;
    const rules = JS_GetPropertyStr(cctx.ctx, cascade, "rules");
    defer JS_FreeValue(cctx.ctx, rules);
    if (!JS_IsArray(rules)) return null;
    const calc_fn = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, "__capsurf_calcMatchingSpecificity");
    defer JS_FreeValue(cctx.ctx, calc_fn);
    if (!JS_IsFunction(cctx.ctx, calc_fn)) return null;

    const j_len = JS_GetPropertyStr(cctx.ctx, rules, "length");
    defer JS_FreeValue(cctx.ctx, j_len);
    let len_i: i32 = 0;
    if (JS_ToInt32(cctx.ctx, &len_i, j_len) != 0 || len_i <= 0) return null;
    const len_u = @as(u32, @intCast(len_i));
    const j_prop = jsNewString(cctx.ctx, prop);
    defer JS_FreeValue(cctx.ctx, j_prop);

    let best_imp: i32 = -1;
    let best_layer: f64 = -1.0e18;
    let best_spec: f64 = -1.0;
    let best_rule_ord: f64 = -1.0;
    let best_seq: f64 = -1.0;
    let best_val: ([]const u8)? = null;

    let ri: u32 = 0;
    while (ri < len_u) : (ri += 1) {
        const r = JS_GetPropertyUint32(cctx.ctx, rules, ri);
        defer JS_FreeValue(cctx.ctx, r);
        if (!cmIsObject(r)) continue;
        const decls = JS_GetPropertyStr(cctx.ctx, r, "decls");
        defer JS_FreeValue(cctx.ctx, decls);
        if (!cmIsObject(decls)) continue;
        const get_fn = JS_GetPropertyStr(cctx.ctx, decls, "get");
        defer JS_FreeValue(cctx.ctx, get_fn);
        if (!JS_IsFunction(cctx.ctx, get_fn)) continue;

        let g_args: [1]JSValue = [j_prop];
        const d_obj = JS_Call(cctx.ctx, get_fn, decls, 1, unsafe { @ptrCast(&g_args[0]) });
        if (jsIsException(d_obj)) {
            cmClearException(cctx.ctx);
            continue;
        }
        defer JS_FreeValue(cctx.ctx, d_obj);
        if (!cmIsObject(d_obj)) continue;

        const sel_txt = JS_GetPropertyStr(cctx.ctx, r, "selectorText");
        defer JS_FreeValue(cctx.ctx, sel_txt);
        const ns_map = JS_GetPropertyStr(cctx.ctx, r, "nsMap");
        defer JS_FreeValue(cctx.ctx, ns_map);
        let c_args: [3]JSValue = [element, sel_txt, ns_map];
        const spec_val = JS_Call(cctx.ctx, calc_fn, cctx.global_obj, 3, unsafe { @ptrCast(&c_args[0]) });
        if (jsIsException(spec_val)) {
            cmClearException(cctx.ctx);
            continue;
        }
        defer JS_FreeValue(cctx.ctx, spec_val);
        if (spec_val.tag == JS_TAG_NULL || spec_val.tag == JS_TAG_UNDEFINED) continue;

        let spec: f64 = -1.0;
        if (JS_ToFloat64(cctx.ctx, &spec, spec_val) != 0 || spec < 0.0) continue;

        const prio_s = cmGetPropStrAlloc(cctx, d_obj, "priority") ?? "";
        const imp: i32 = if (std.mem.eql(u8, prio_s, "important")) 1 else 0;

        let layer_ord: f64 = 0.0;
        const j_lo = JS_GetPropertyStr(cctx.ctx, r, "layerOrder");
        defer JS_FreeValue(cctx.ctx, j_lo);
        * = JS_ToFloat64(cctx.ctx, &layer_ord, j_lo);

        let rule_ord: f64 = 0.0;
        const j_ro = JS_GetPropertyStr(cctx.ctx, r, "ruleOrder");
        defer JS_FreeValue(cctx.ctx, j_ro);
        * = JS_ToFloat64(cctx.ctx, &rule_ord, j_ro);

        let seq: f64 = 0.0;
        const j_sq = JS_GetPropertyStr(cctx.ctx, d_obj, "seq");
        defer JS_FreeValue(cctx.ctx, j_sq);
        * = JS_ToFloat64(cctx.ctx, &seq, j_sq);

        let wins = false;
        if (imp > best_imp) {
            wins = true;
        } else if (imp == best_imp) {
            if (layer_ord > best_layer) {
                wins = true;
            } else if (layer_ord == best_layer) {
                if (spec > best_spec) {
                    wins = true;
                } else if (spec == best_spec) {
                    if (rule_ord > best_rule_ord) {
                        wins = true;
                    } else if (rule_ord == best_rule_ord && seq > best_seq) {
                        wins = true;
                    }
                }
            }
        }
        if (wins) {
            best_imp = imp;
            best_layer = layer_ord;
            best_spec = spec;
            best_rule_ord = rule_ord;
            best_seq = seq;
            best_val = cmGetPropStrAlloc(cctx, d_obj, "value");
        }
    }
    return best_val;
}

// =========================================================================
// 9. getPseudoHitRect
// =========================================================================

fn cmParsePseudoEdge(s: []const u8, dim: f64): f64? {
    const t = cmTrim(s);
    if (t.len == 0 || std.mem.eql(u8, t, "auto")) return null;
    const is_pct = t[t.len - 1] == '%';
    const num_s = if (is_pct) cmTrim(t[0 .. t.len - 1]) else t;
    let end: usize = 0;
    if (end < num_s.len && (num_s[end] == '+' || num_s[end] == '-')) end += 1;
    let has_digit = false;
    while (end < num_s.len && (cmIsDigit(num_s[end]) || num_s[end] == '.')) : (end += 1) {
        if (cmIsDigit(num_s[end])) has_digit = true;
    }
    if (!has_digit) return null;
    const v = std.fmt.parseFloat(f64, num_s[0..end]) catch return null;
    if (!std.math.isFinite(v)) return null;
    return if (is_pct) (v * dim / 100.0) else v;
}

const PseudoRect = struct {
    left: f64,
    top: f64,
    right: f64,
    bottom: f64,
    width: f64,
    height: f64,
};

fn cmReadJsRect(ctx: *JSContext, r_val: JSValue): PseudoRect? {
    if (!cmIsObject(r_val)) return null;
    let left: f64 = 0.0;
    let top: f64 = 0.0;
    let right: f64 = 0.0;
    let bottom: f64 = 0.0;
    let width: f64 = 0.0;
    let height: f64 = 0.0;

    const jl = JS_GetPropertyStr(ctx, r_val, "left");
    defer JS_FreeValue(ctx, jl);
    * = JS_ToFloat64(ctx, &left, jl);
    const jt = JS_GetPropertyStr(ctx, r_val, "top");
    defer JS_FreeValue(ctx, jt);
    * = JS_ToFloat64(ctx, &top, jt);
    const jr = JS_GetPropertyStr(ctx, r_val, "right");
    defer JS_FreeValue(ctx, jr);
    * = JS_ToFloat64(ctx, &right, jr);
    const jb = JS_GetPropertyStr(ctx, r_val, "bottom");
    defer JS_FreeValue(ctx, jb);
    * = JS_ToFloat64(ctx, &bottom, jb);
    const jw = JS_GetPropertyStr(ctx, r_val, "width");
    defer JS_FreeValue(ctx, jw);
    * = JS_ToFloat64(ctx, &width, jw);
    const jh = JS_GetPropertyStr(ctx, r_val, "height");
    defer JS_FreeValue(ctx, jh);
    * = JS_ToFloat64(ctx, &height, jh);

    return PseudoRect{
        left: left,
        top: top,
        right: right,
        bottom: bottom,
        width: width,
        height: height,
    };
}

fn cmMakeJsRect(ctx: *JSContext, r: PseudoRect): JSValue {
    const obj = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, obj, "left", jsFloat(r.left));
    * = JS_SetPropertyStr(ctx, obj, "top", jsFloat(r.top));
    * = JS_SetPropertyStr(ctx, obj, "right", jsFloat(r.right));
    * = JS_SetPropertyStr(ctx, obj, "bottom", jsFloat(r.bottom));
    * = JS_SetPropertyStr(ctx, obj, "width", jsFloat(r.width));
    * = JS_SetPropertyStr(ctx, obj, "height", jsFloat(r.height));
    return obj;
}

@c fn qjs_getPseudoHitRect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNull();
    const el = unsafe { argv[0] };
    const pseudo_val = unsafe { argv[1] };
    if (!cmIsObject(el)) return jsNull();

    const nt_val = JS_GetPropertyStr(ctx, el, "nodeType");
    defer JS_FreeValue(ctx, nt_val);
    let nt: i32 = 0;
    if (JS_ToInt32(ctx, &nt, nt_val) != 0 || nt != 1) return jsNull();

    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);

    let doc = JS_GetPropertyStr(ctx, el, "ownerDocument");
    if (!cmIsObject(doc)) {
        JS_FreeValue(ctx, doc);
        doc = JS_GetPropertyStr(ctx, global_obj, "document");
    }
    defer JS_FreeValue(ctx, doc);
    if (!cmIsObject(doc)) return jsNull();

    const qsa_fn = JS_GetPropertyStr(ctx, doc, "querySelectorAll");
    defer JS_FreeValue(ctx, qsa_fn);
    if (!JS_IsFunction(ctx, qsa_fn)) return jsNull();

    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const cctx = CmCtx{ ctx: ctx, global_obj: global_obj, alloc: alloc };

    const j_style_tag = jsNewString(ctx, "style");
    defer JS_FreeValue(ctx, j_style_tag);
    let q_args: [1]JSValue = [j_style_tag];
    const styles = JS_Call(ctx, qsa_fn, doc, 1, unsafe { @ptrCast(&q_args[0]) });
    if (jsIsException(styles)) {
        cmClearException(ctx);
        return jsNull();
    }
    defer JS_FreeValue(ctx, styles);

    let has_pseudo = false;
    let styles_len: i32 = 0;
    if (cmIsObject(styles)) {
        const j_len = JS_GetPropertyStr(ctx, styles, "length");
        defer JS_FreeValue(ctx, j_len);
        * = JS_ToInt32(ctx, &styles_len, j_len);
    }
    if (styles_len > 0) {
        let si: u32 = 0;
        const sl_u = @as(u32, @intCast(styles_len));
        while (si < sl_u) : (si += 1) {
            const st = JS_GetPropertyUint32(ctx, styles, si);
            defer JS_FreeValue(ctx, st);
            const txt = cmGetPropStrAlloc(cctx, st, "textContent") ?? "";
            if (std.mem.indexOf(u8, txt, "::before") != null || std.mem.indexOf(u8, txt, "::after") != null) {
                has_pseudo = true;
                break;
            }
        }
    }
    if (!has_pseudo) return jsNull();

    const cdc_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_collectDocCascadeData");
    defer JS_FreeValue(ctx, cdc_fn);
    if (!JS_IsFunction(ctx, cdc_fn)) return jsNull();
    let c_args: [1]JSValue = [el];
    const cascade = JS_Call(ctx, cdc_fn, global_obj, 1, unsafe { @ptrCast(&c_args[0]) });
    if (jsIsException(cascade)) {
        cmClearException(ctx);
        return jsNull();
    }
    defer JS_FreeValue(ctx, cascade);

    const rules = JS_GetPropertyStr(ctx, cascade, "rules");
    defer JS_FreeValue(ctx, rules);
    if (!JS_IsArray(rules)) return jsNull();

    const p_low = cmToLowerAlloc(alloc, cmJsToStr(cctx, pseudo_val));
    let props = ManagedStringMap<[]const u8>.init(alloc);

    const j_rlen = JS_GetPropertyStr(ctx, rules, "length");
    defer JS_FreeValue(ctx, j_rlen);
    let rlen_i: i32 = 0;
    * = JS_ToInt32(ctx, &rlen_i, j_rlen);
    if (rlen_i > 0) {
        let ri: u32 = 0;
        const rlen_u = @as(u32, @intCast(rlen_i));
        while (ri < rlen_u) : (ri += 1) {
            const r = JS_GetPropertyUint32(ctx, rules, ri);
            defer JS_FreeValue(ctx, r);
            const sel_txt = cmGetPropStrAlloc(cctx, r, "selectorText") ?? "";
            const sel_parts = cmSplitTopLevelComma(alloc, sel_txt);
            let matched = false;
            for (raw_sp of sel_parts) {
                const sp = cmTrim(raw_sp);
                if (sp.len >= p_low.len && cmEndsWithIgnoreCase(sp, p_low)) {
                    const base_raw = cmTrim(sp[0 .. sp.len - p_low.len]);
                    const base = if (base_raw.len > 0) base_raw else "*";
                    if (cmElMatches(ctx, el, base)) {
                        matched = true;
                        break;
                    }
                }
            }
            if (!matched) continue;

            const decls = JS_GetPropertyStr(ctx, r, "decls");
            defer JS_FreeValue(ctx, decls);
            const entries_fn = JS_GetPropertyStr(ctx, decls, "entries");
            defer JS_FreeValue(ctx, entries_fn);
            if (!JS_IsFunction(ctx, entries_fn)) continue;
            const iter = JS_Call(ctx, entries_fn, decls, 0, cmDummyPtr());
            if (jsIsException(iter)) {
                cmClearException(ctx);
                continue;
            }
            defer JS_FreeValue(ctx, iter);
            const next_fn = JS_GetPropertyStr(ctx, iter, "next");
            defer JS_FreeValue(ctx, next_fn);
            if (!JS_IsFunction(ctx, next_fn)) continue;
            while (true) {
                const step = JS_Call(ctx, next_fn, iter, 0, cmDummyPtr());
                if (jsIsException(step)) {
                    cmClearException(ctx);
                    break;
                }
                defer JS_FreeValue(ctx, step);
                const done_v = JS_GetPropertyStr(ctx, step, "done");
                const is_done = JS_ToBool(ctx, done_v) > 0;
                JS_FreeValue(ctx, done_v);
                if (is_done) break;
                const pair = JS_GetPropertyStr(ctx, step, "value");
                defer JS_FreeValue(ctx, pair);
                const jk = JS_GetPropertyUint32(ctx, pair, 0);
                const jd = JS_GetPropertyUint32(ctx, pair, 1);
                const k_s = cmJsToStr(cctx, jk);
                const v_s = cmGetPropStrAlloc(cctx, jd, "value") ?? "";
                JS_FreeValue(ctx, jk);
                JS_FreeValue(ctx, jd);
                if (k_s.len > 0) props.put(k_s, v_s) catch {};
            }
        }
    }

    const content = props.get("content") orelse return jsNull();
    if (std.mem.eql(u8, content, "none") || std.mem.eql(u8, content, "normal")) return jsNull();
    if (disp := props.get("display")) {
        if (std.mem.eql(u8, disp, "none")) return jsNull();
    }
    if (pe := props.get("pointer-events")) {
        if (std.mem.eql(u8, pe, "none")) return jsNull();
    }
    if (vis := props.get("visibility")) {
        if (std.mem.eql(u8, vis, "hidden")) return jsNull();
    }

    const pos = cmToLowerAlloc(alloc, props.get("position") ?? "static");
    if (std.mem.eql(u8, pos, "absolute") || std.mem.eql(u8, pos, "fixed")) {
        let cb_rect: PseudoRect? = null;
        if (std.mem.eql(u8, pos, "fixed")) {
            const dims = cmGetViewportDims(ctx, global_obj);
            cb_rect = PseudoRect{
                left: 0.0,
                top: 0.0,
                right: dims[0],
                bottom: dims[1],
                width: dims[0],
                height: dims[1],
            };
        } else {
            const gcs_fn = JS_GetPropertyStr(ctx, global_obj, "getComputedStyle");
            defer JS_FreeValue(ctx, gcs_fn);
            let cur = JS_GetPropertyStr(ctx, el, "parentElement");
            while (cmIsObject(cur)) {
                const c_nt_v = JS_GetPropertyStr(ctx, cur, "nodeType");
                let c_nt: i32 = 0;
                const ok_nt = JS_ToInt32(ctx, &c_nt, c_nt_v) == 0 && c_nt == 1;
                JS_FreeValue(ctx, c_nt_v);
                if (!ok_nt) {
                    JS_FreeValue(ctx, cur);
                    break;
                }
                if (JS_IsFunction(ctx, gcs_fn)) {
                    let g_args: [1]JSValue = [cur];
                    const pcs = JS_Call(ctx, gcs_fn, global_obj, 1, unsafe { @ptrCast(&g_args[0]) });
                    if (jsIsException(pcs)) {
                        cmClearException(ctx);
                    } else {
                        defer JS_FreeValue(ctx, pcs);
                        const ppos = cmGetPropStrAlloc(cctx, pcs, "position") ?? "";
                        if (ppos.len > 0 && !std.mem.eql(u8, ppos, "static")) {
                            const gbr = JS_GetPropertyStr(ctx, cur, "getBoundingClientRect");
                            defer JS_FreeValue(ctx, gbr);
                            if (JS_IsFunction(ctx, gbr)) {
                                const r_val = JS_Call(ctx, gbr, cur, 0, cmDummyPtr());
                                if (jsIsException(r_val)) {
                                    cmClearException(ctx);
                                } else {
                                    cb_rect = cmReadJsRect(ctx, r_val);
                                    JS_FreeValue(ctx, r_val);
                                    JS_FreeValue(ctx, cur);
                                    break;
                                }
                            }
                        }
                    }
                }
                const next_cur = JS_GetPropertyStr(ctx, cur, "parentElement");
                JS_FreeValue(ctx, cur);
                cur = next_cur;
            }
            if (cb_rect == null) {
                const doc_el = JS_GetPropertyStr(ctx, doc, "documentElement");
                defer JS_FreeValue(ctx, doc_el);
                if (cmIsObject(doc_el)) {
                    const gbr = JS_GetPropertyStr(ctx, doc_el, "getBoundingClientRect");
                    defer JS_FreeValue(ctx, gbr);
                    if (JS_IsFunction(ctx, gbr)) {
                        const r_val = JS_Call(ctx, gbr, doc_el, 0, cmDummyPtr());
                        if (jsIsException(r_val)) {
                            cmClearException(ctx);
                        } else {
                            cb_rect = cmReadJsRect(ctx, r_val);
                            JS_FreeValue(ctx, r_val);
                        }
                    }
                }
            }
        }

        const cb = cb_rect orelse return jsNull();
        if (cb.width <= 0.0 || cb.height <= 0.0) return jsNull();

        let inset_parts: [][]const u8 = [];
        if (ins := props.get("inset")) {
            if (ins.len > 0) inset_parts = cmSplitCssTokens(alloc, ins);
        }
        const top_raw = props.get("top") ?? (if (inset_parts.len > 0) inset_parts[0] else "");
        const right_raw = props.get("right") ?? (if (inset_parts.len > 1) inset_parts[1] else if (inset_parts.len > 0) inset_parts[0] else "");
        const bottom_raw = props.get("bottom") ?? (if (inset_parts.len > 2) inset_parts[2] else if (inset_parts.len > 0) inset_parts[0] else "");
        const left_raw = props.get("left") ?? (if (inset_parts.len > 3) inset_parts[3] else if (inset_parts.len > 1) inset_parts[1] else if (inset_parts.len > 0) inset_parts[0] else "");

        const t_off = cmParsePseudoEdge(top_raw, cb.height) ?? 0.0;
        const l_off = cmParsePseudoEdge(left_raw, cb.width) ?? 0.0;
        const r_off = cmParsePseudoEdge(right_raw, cb.width);
        const b_off = cmParsePseudoEdge(bottom_raw, cb.height);
        const w_val = cmParsePseudoEdge(props.get("width") ?? "", cb.width);
        const h_val = cmParsePseudoEdge(props.get("height") ?? "", cb.height);

        const left = cb.left + l_off;
        const top = cb.top + t_off;
        let right: f64 = cb.right;
        if (wv := w_val) {
            right = left + wv;
        } else if (rv := r_off) {
            right = cb.right - rv;
        }
        let bottom: f64 = cb.bottom;
        if (hv := h_val) {
            bottom = top + hv;
        } else if (bv := b_off) {
            bottom = cb.bottom - bv;
        }

        return cmMakeJsRect(ctx, PseudoRect{
            left: left,
            top: top,
            right: right,
            bottom: bottom,
            width: @max(0.0, right - left),
            height: @max(0.0, bottom - top),
        });
    }

    const gbr = JS_GetPropertyStr(ctx, el, "getBoundingClientRect");
    defer JS_FreeValue(ctx, gbr);
    if (JS_IsFunction(ctx, gbr)) {
        const r_val = JS_Call(ctx, gbr, el, 0, cmDummyPtr());
        if (jsIsException(r_val)) {
            cmClearException(ctx);
            return jsNull();
        }
        if (rc := cmReadJsRect(ctx, r_val)) {
            if (rc.width > 0.0 && rc.height > 0.0) return r_val;
        }
        JS_FreeValue(ctx, r_val);
    }
    return jsNull();
}

// =========================================================================
// 10. wrapComputedStyleDecl Proxy Traps
// =========================================================================

fn cmNormalizeAlignKeywords(alloc: std.mem.Allocator, k: []const u8, v: []const u8): []const u8 {
    if (!std.mem.eql(u8, k, "align-content") && !std.mem.eql(u8, k, "align-items") &&
        !std.mem.eql(u8, k, "align-self") && !std.mem.eql(u8, k, "justify-items") &&
        !std.mem.eql(u8, k, "justify-self"))
    {
        return v;
    }
    const ov = cmToLowerAlloc(alloc, cmCollapseWsAlloc(alloc, v));
    if (std.mem.eql(u8, ov, "first baseline")) return "baseline";
    if (std.mem.eql(u8, k, "justify-items")) {
        if (std.mem.eql(u8, ov, "left legacy")) return "legacy left";
        if (std.mem.eql(u8, ov, "right legacy")) return "legacy right";
        if (std.mem.eql(u8, ov, "center legacy")) return "legacy center";
    }
    return ov;
}

fn cmEscapeCustomIdent(alloc: std.mem.Allocator, val: []const u8): []const u8 {
    const s = cmTrim(val);
    if (s.len == 0) return val;
    if (s[0] >= '0' && s[0] <= '9') {
        return std.fmt.allocPrint(alloc, "\\3{c} {s}", .{ s[0], s[1..] }) catch val;
    }
    if (s.len >= 2 && s[0] == '-' && s[1] >= '0' && s[1] <= '9') {
        return std.fmt.allocPrint(alloc, "-\\3{c} {s}", .{ s[1], s[2..] }) catch val;
    }
    return val;
}

fn cmPostProcessComputedProp(alloc: std.mem.Allocator, kebab: []const u8, val: []const u8): []const u8 {
    if (std.mem.eql(u8, kebab, "view-transition-name")) {
        return cmEscapeCustomIdent(alloc, val);
    }
    return val;
}

fn cmConvertRelLenToPx(unit: []const u8, v: f64, font_px: f64, root_px: f64, vw: f64, vh: f64): f64? {
    if (cmEqlIgnoreCase(unit, "em")) return v * font_px;
    if (cmEqlIgnoreCase(unit, "rem")) return v * root_px;
    if (cmEqlIgnoreCase(unit, "pt")) return v * 96.0 / 72.0;
    if (cmEqlIgnoreCase(unit, "pc")) return v * 16.0;
    if (cmEqlIgnoreCase(unit, "in")) return v * 96.0;
    if (cmEqlIgnoreCase(unit, "cm")) return v * 96.0 / 2.54;
    if (cmEqlIgnoreCase(unit, "mm")) return v * 96.0 / 25.4;
    if (cmEqlIgnoreCase(unit, "q")) return v * 96.0 / 101.6;
    return cmConvertViewportUnitToPx(unit, v, vw, vh);
}

fn cmResolveShapeComputedLengths(alloc: std.mem.Allocator, s: []const u8, font_px: f64, root_px: f64, vw: f64, vh: f64): []const u8 {
    if (cmIndexOfIgnoreCase(s, "shape(") == null) return s;
    let out = ManagedVec<u8>.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        const idx = cmIndexOfIgnoreCase(s[i..s.len], "shape(") orelse {
            out.appendSlice(s[i..s.len]) catch return s;
            break;
        };
        const abs_idx = i + idx;
        const left_ok = abs_idx == 0 || (!cmIsAlpha(s[abs_idx - 1]) && !cmIsDigit(s[abs_idx - 1]) && s[abs_idx - 1] != '-' && s[abs_idx - 1] != '_');
        if (!left_ok) {
            out.appendSlice(s[i .. abs_idx + 6]) catch return s;
            i = abs_idx + 6;
            continue;
        }
        out.appendSlice(s[i .. abs_idx + 6]) catch return s;
        let p = abs_idx + 6;
        let depth: usize = 1;
        while (p < s.len && depth > 0) {
            const c = s[p];
            if (c == '(') {
                depth += 1;
                out.push(c) catch return s;
                p += 1;
                continue;
            }
            if (c == ')') {
                depth -= 1;
                out.push(c) catch return s;
                p += 1;
                continue;
            }
            const prev_ok = p == 0 || (!cmIsAlpha(s[p - 1]) && !cmIsDigit(s[p - 1]) && s[p - 1] != '_' && s[p - 1] != '-');
            const starts_num = cmIsDigit(c) ||
                ((c == '+' || c == '-' || c == '.') && p + 1 < s.len && (cmIsDigit(s[p + 1]) || (s[p + 1] == '.' && p + 2 < s.len && cmIsDigit(s[p + 2]))));
            if (prev_ok && starts_num) {
                const n_start = p;
                if (s[p] == '+' || s[p] == '-') p += 1;
                while (p < s.len && cmIsDigit(s[p])) : (p += 1) {}
                if (p < s.len && s[p] == '.') {
                    p += 1;
                    while (p < s.len && cmIsDigit(s[p])) : (p += 1) {}
                }
                if (p < s.len && (s[p] == 'e' || s[p] == 'E')) {
                    const e_save = p;
                    p += 1;
                    if (p < s.len && (s[p] == '+' || s[p] == '-')) p += 1;
                    let has_ed = false;
                    while (p < s.len && cmIsDigit(s[p])) : (p += 1) has_ed = true;
                    if (!has_ed) p = e_save;
                }
                const num_str = s[n_start..p];
                const u_start = p;
                while (p < s.len && cmIsAlpha(s[p])) : (p += 1) {}
                const unit_str = s[u_start..p];
                const right_ok = p >= s.len || (!cmIsAlpha(s[p]) && !cmIsDigit(s[p]) && s[p] != '_' && s[p] != '-');
                if (right_ok && unit_str.len > 0) {
                    if (px_v := std.fmt.parseFloat(f64, num_str) catch null) {
                        if (conv := cmConvertRelLenToPx(unit_str, px_v, font_px, root_px, vw, vh)) {
                            const fmt = std.fmt.allocPrint(alloc, "{s}px", .{cmFormatFloat6(alloc, conv)}) catch s[n_start..p];
                            out.appendSlice(fmt) catch return s;
                            continue;
                        }
                    }
                }
                out.appendSlice(s[n_start..p]) catch return s;
                continue;
            }
            out.push(c) catch return s;
            p += 1;
        }
        i = p;
    }
    return out.toOwnedSlice() catch &.{};
}

fn cmGetShapeFontAndRootPx(cctx: CmCtx, receiver: JSValue, target: JSValue, element: JSValue): [2]f64 {
    const ctx = cctx.ctx;
    const global_obj = cctx.global_obj;
    const fs_raw = cmGetPropStrAlloc(cctx, receiver, "fontSize") ??
        (cmGetPropertyValueStr(cctx, target, "font-size") ?? "16px");
    const fs_t = cmTrim(fs_raw);
    let font_px = std.fmt.parseFloat(f64, cmTrim(if (cmEndsWithIgnoreCase(fs_t, "px")) fs_t[0 .. fs_t.len - 2] else fs_t)) catch 16.0;
    if (!std.math.isFinite(font_px) || font_px <= 0.0) font_px = 16.0;
    let root_px: f64 = 16.0;
    if (cmIsObject(element)) {
        const od = JS_GetPropertyStr(ctx, element, "ownerDocument");
        defer JS_FreeValue(ctx, od);
        if (cmIsObject(od)) {
            const doc_el = JS_GetPropertyStr(ctx, od, "documentElement");
            defer JS_FreeValue(ctx, doc_el);
            if (cmIsObject(doc_el)) {
                if (cmSameJsValue(doc_el, element)) {
                    root_px = font_px;
                } else {
                    const gcs_fn = JS_GetPropertyStr(ctx, global_obj, "getComputedStyle");
                    defer JS_FreeValue(ctx, gcs_fn);
                    if (JS_IsFunction(ctx, gcs_fn)) {
                        let g_args: [1]JSValue = [doc_el];
                        const rcs = JS_Call(ctx, gcs_fn, global_obj, 1, unsafe { @ptrCast(&g_args[0]) });
                        if (jsIsException(rcs)) {
                            cmClearException(ctx);
                        } else {
                            defer JS_FreeValue(ctx, rcs);
                            if (rfs := cmGetPropStrAlloc(cctx, rcs, "fontSize")) {
                                const r_t = cmTrim(rfs);
                                const r_num = if (cmEndsWithIgnoreCase(r_t, "px")) r_t[0 .. r_t.len - 2] else r_t;
                                const rp = std.fmt.parseFloat(f64, r_num) catch 16.0;
                                if (std.math.isFinite(rp) && rp > 0.0) root_px = rp;
                            }
                        }
                    }
                }
            }
        }
    }
    const res: [2]f64 = [font_px, root_px];
    return res;
}

fn cmNormalizePathSingleQuotes(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    if (cmIndexOfIgnoreCase(s, "path(") == null) return s;
    let out = ManagedVec<u8>.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        const idx = cmIndexOfIgnoreCase(s[i..s.len], "path(") orelse {
            out.appendSlice(s[i..s.len]) catch return s;
            break;
        };
        const abs_idx = i + idx;
        const left_ok = abs_idx == 0 || (!cmIsAlpha(s[abs_idx - 1]) && !cmIsDigit(s[abs_idx - 1]) && s[abs_idx - 1] != '-' && s[abs_idx - 1] != '_');
        if (!left_ok) {
            out.appendSlice(s[i .. abs_idx + 5]) catch return s;
            i = abs_idx + 5;
            continue;
        }
        let p = abs_idx + 5;
        while (p < s.len && cmIsWs(s[p])) : (p += 1) {}
        if (p < s.len && s[p] == '\'') {
            const q_start = p + 1;
            let q_end = q_start;
            while (q_end < s.len && s[q_end] != '\'') : (q_end += 1) {}
            if (q_end < s.len && s[q_end] == '\'') {
                let tail = q_end + 1;
                while (tail < s.len && cmIsWs(s[tail])) : (tail += 1) {}
                if (tail < s.len && s[tail] == ')') {
                    out.appendSlice(s[i..abs_idx]) catch return s;
                    out.appendSlice("path(\"") catch return s;
                    out.appendSlice(s[q_start..q_end]) catch return s;
                    out.appendSlice("\")") catch return s;
                    i = tail + 1;
                    continue;
                }
            }
        }
        out.appendSlice(s[i .. abs_idx + 5]) catch return s;
        i = abs_idx + 5;
    }
    return out.toOwnedSlice() catch &.{};
}

fn cmNeedsCurColorNorm(val: []const u8): bool {
    return cmHasWordIgnoreCase(val, "currentcolor") ||
        cmContainsFromKeyword(val) ||
        cmIndexOfIgnoreCase(val, "contrast-color(") != null;
}

fn cmClampPlainRgbBytes(alloc: std.mem.Allocator, s: []const u8): ([]const u8)? {
    const tr = cmTrim(s);
    const is_rgba = std.mem.startsWith(u8, tr, "rgba(") && tr.len > 6 && tr[tr.len - 1] == ')';
    const is_rgb = std.mem.startsWith(u8, tr, "rgb(") && tr.len > 5 && tr[tr.len - 1] == ')';
    if (!is_rgb && !is_rgba) return null;
    const prefix_len: usize = if (is_rgba) 5 else 4;
    const inner = tr[prefix_len .. tr.len - 1];
    let parts: [4][]const u8 = ["", "", "", ""];
    let cnt: usize = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i <= inner.len) : (i += 1) {
        if (i == inner.len || inner[i] == ',') {
            if (cnt >= 4) return null;
            parts[cnt] = cmTrim(inner[start..i]);
            cnt += 1;
            start = i + 1;
        }
    }
    if ((is_rgb && cnt != 3) || (is_rgba && cnt != 4)) return null;
    let vals: [3]u64 = [0, 0, 0];
    let needs_clamp = false;
    let ci: usize = 0;
    while (ci < 3) : (ci += 1) {
        const tk = parts[ci];
        if (tk.len == 0) return null;
        let k: usize = 0;
        while (k < tk.len) : (k += 1) {
            if (!cmIsDigit(tk[k])) return null;
        }
        const v = std.fmt.parseInt(u64, tk, 10) catch return null;
        if (v > 255) {
            needs_clamp = true;
            vals[ci] = 255;
        } else {
            vals[ci] = v;
        }
    }
    if (!needs_clamp) return null;
    if (is_rgba) {
        return std.fmt.allocPrint(alloc, "rgba({d}, {d}, {d}, {s})", .{ vals[0], vals[1], vals[2], parts[3] }) catch null;
    }
    return std.fmt.allocPrint(alloc, "rgb({d}, {d}, {d})", .{ vals[0], vals[1], vals[2] }) catch null;
}

fn cmIsValidRgbColorFast(s: []const u8): bool {
    if (std.mem.startsWith(u8, s, "rgb(") && s[s.len - 1] == ')') {
        const inner = s[4 .. s.len - 1];
        let commas: usize = 0;
        let cur: u64 = 0;
        let i: usize = 0;
        while (i < inner.len) : (i += 1) {
            const c = inner[i];
            if (c == ',') {
                if (cur > 255) return false;
                cur = 0;
                commas += 1;
            } else if (cmIsDigit(c)) {
                cur = if (cur > 255) 256 else cur * 10 + @as(u64, c - '0');
            } else if (c != ' ') {
                return false;
            }
        }
        return commas == 2 && cur <= 255;
    }
    if (std.mem.startsWith(u8, s, "rgba(") && s[s.len - 1] == ')') {
        const inner = s[5 .. s.len - 1];
        let commas: usize = 0;
        let cur: u64 = 0;
        let i: usize = 0;
        while (i < inner.len) : (i += 1) {
            const c = inner[i];
            if (c == ',') {
                if (commas < 3 && cur > 255) return false;
                cur = 0;
                commas += 1;
            } else if (cmIsDigit(c)) {
                if (commas < 3) cur = if (cur > 255) 256 else cur * 10 + @as(u64, c - '0');
            } else if (c != ' ' && c != '.') {
                return false;
            }
        }
        return commas == 3;
    }
    return false;
}

fn cmGetReceiverColor(cctx: CmCtx, receiver: JSValue): []const u8 {
    return cmGetPropStrAlloc(cctx, receiver, "color") ?? "";
}

fn cmGetParentColor(cctx: CmCtx, element: JSValue): []const u8 {
    if (!cmIsObject(element)) return "rgb(0, 0, 0)";
    const parent_el = JS_GetPropertyStr(cctx.ctx, element, "parentElement");
    defer JS_FreeValue(cctx.ctx, parent_el);
    const gcs_fn = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, "getComputedStyle");
    defer JS_FreeValue(cctx.ctx, gcs_fn);
    if (cmIsObject(parent_el) && JS_IsFunction(cctx.ctx, gcs_fn)) {
        let g_args: [1]JSValue = [parent_el];
        const pcs = JS_Call(cctx.ctx, gcs_fn, cctx.global_obj, 1, unsafe { @ptrCast(&g_args[0]) });
        if (jsIsException(pcs)) {
            cmClearException(cctx.ctx);
        } else {
            defer JS_FreeValue(cctx.ctx, pcs);
            if (pc := cmGetPropStrAlloc(cctx, pcs, "color")) {
                if (pc.len > 0) return pc;
            }
        }
    }
    return "rgb(0, 0, 0)";
}

fn cmFormatFloat6(alloc: std.mem.Allocator, val: f64): []const u8 {
    const scaled = @round(val * 1000000.0) / 1000000.0;
    const raw = std.fmt.allocPrint(alloc, "{d:.6}", .{scaled}) catch return "0";
    if (std.mem.indexOfScalar(u8, raw, '.') != null) {
        let end = raw.len;
        while (end > 0 && raw[end - 1] == '0') : (end -= 1) {}
        if (end > 0 && raw[end - 1] == '.') end -= 1;
        return raw[0..end];
    }
    return raw;
}

fn cmOverridesObjToMap(cctx: CmCtx, ov_obj: JSValue): ManagedStringMap<[]const u8>? {
    if (!cmIsObject(ov_obj)) return null;
    const keys_fn = JS_Eval(cctx.ctx, "Object.keys", 11, "<ok>", 0);
    if (jsIsException(keys_fn)) {
        cmClearException(cctx.ctx);
        return null;
    }
    defer JS_FreeValue(cctx.ctx, keys_fn);
    let args: [1]JSValue = [ov_obj];
    const keys = JS_Call(cctx.ctx, keys_fn, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(keys)) {
        cmClearException(cctx.ctx);
        return null;
    }
    defer JS_FreeValue(cctx.ctx, keys);
    const j_len = JS_GetPropertyStr(cctx.ctx, keys, "length");
    defer JS_FreeValue(cctx.ctx, j_len);
    let len_i: i32 = 0;
    if (JS_ToInt32(cctx.ctx, &len_i, j_len) != 0 || len_i <= 0) return null;
    let map = ManagedStringMap<[]const u8>.init(cctx.alloc);
    let i: u32 = 0;
    const len_u = @as(u32, @intCast(len_i));
    while (i < len_u) : (i += 1) {
        const jk = JS_GetPropertyUint32(cctx.ctx, keys, i);
        const ks = cmJsToStr(cctx, jk);
        JS_FreeValue(cctx.ctx, jk);
        if (ks.len > 0) {
            if (vs := cmGetPropStrAlloc(cctx, ov_obj, ks)) {
                map.put(ks, vs) catch {};
            }
        }
    }
    return map;
}

fn cmMapToOverridesObj(ctx: *JSContext, alloc: std.mem.Allocator, map: ManagedStringMap<[]const u8>): JSValue {
    const obj = JS_NewObject(ctx);
    let slot: usize = 0;
    const sc = map.slotCount();
    while (slot < sc) : (slot += 1) {
        if (map.isOccupied(slot)) {
            const kz = cmDupeZ(alloc, map.keyAt(slot));
            * = JS_SetPropertyStr(ctx, obj, kz.ptr, jsNewString(ctx, map.valueAt(slot)));
        }
    }
    return obj;
}

fn cmParseContainerLenPx(s_raw: []const u8, font_px: f64, vw: f64, vh: f64): f64? {
    const s = cmTrim(s_raw);
    if (s.len == 0) return null;
    if (cmEqlIgnoreCase(s, "0")) return 0.0;
    if (cmEndsWithIgnoreCase(s, "px")) {
        const v = std.fmt.parseFloat(f64, cmTrim(s[0 .. s.len - 2])) catch return null;
        if (std.math.isFinite(v)) return v;
        return null;
    }
    if (cmEndsWithIgnoreCase(s, "rem")) {
        const v = std.fmt.parseFloat(f64, cmTrim(s[0 .. s.len - 3])) catch return null;
        if (std.math.isFinite(v)) return v * 16.0;
        return null;
    }
    if (cmEndsWithIgnoreCase(s, "em")) {
        const v = std.fmt.parseFloat(f64, cmTrim(s[0 .. s.len - 2])) catch return null;
        if (std.math.isFinite(v)) return v * font_px;
        return null;
    }
    if (cmEndsWithIgnoreCase(s, "vw")) {
        const v = std.fmt.parseFloat(f64, cmTrim(s[0 .. s.len - 2])) catch return null;
        if (std.math.isFinite(v)) return v * vw / 100.0;
        return null;
    }
    if (cmEndsWithIgnoreCase(s, "vh")) {
        const v = std.fmt.parseFloat(f64, cmTrim(s[0 .. s.len - 2])) catch return null;
        if (std.math.isFinite(v)) return v * vh / 100.0;
        return null;
    }
    return null;
}

fn cmFindNextCmpOp(s: []const u8, pos_out: *usize, len_out: *usize, kind_out: *u8): bool {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (i + 1 < s.len && s[i] == '>' && s[i + 1] == '=') {
            pos_out.* = i; len_out.* = 2; kind_out.* = 3; return true;
        }
        if (i + 1 < s.len && s[i] == '<' && s[i + 1] == '=') {
            pos_out.* = i; len_out.* = 2; kind_out.* = 4; return true;
        }
        if (s[i] == '>') {
            pos_out.* = i; len_out.* = 1; kind_out.* = 1; return true;
        }
        if (s[i] == '<') {
            pos_out.* = i; len_out.* = 1; kind_out.* = 2; return true;
        }
        if (s[i] == '=') {
            pos_out.* = i; len_out.* = 1; kind_out.* = 5; return true;
        }
    }
    return false;
}

fn cmEvalCmp(lhs: f64, kind: u8, rhs: f64): bool {
    if (kind == 1) return lhs > rhs;
    if (kind == 2) return lhs < rhs;
    if (kind == 3) return lhs >= rhs;
    if (kind == 4) return lhs <= rhs;
    if (kind == 5) return @abs(lhs - rhs) < 0.01;
    return false;
}

enum CmCqEval {
    False,
    True,
    Unknown,
}

fn cmStripOuterParens(raw: []const u8): []const u8 {
    let s = cmTrim(raw);
    while (s.len >= 2 && s[0] == '(' && s[s.len - 1] == ')') {
        let depth: i32 = 0;
        let in_q: u8 = 0;
        let matching = true;
        let i: usize = 0;
        while (i < s.len) : (i += 1) {
            const ch = s[i];
            if (in_q != 0) {
                if (ch == '\\' && i + 1 < s.len) { i += 1; } else if (ch == in_q) { in_q = 0; }
                continue;
            }
            if (ch == '"' || ch == '\'') { in_q = ch; continue; }
            if (ch == '(') {
                depth += 1;
            } else if (ch == ')') {
                depth -= 1;
            }
            if (depth == 0 && i + 1 < s.len) {
                matching = false;
                break;
            }
        }
        if (!matching) break;
        s = cmTrim(s[1 .. s.len - 1]);
    }
    return s;
}

fn cmHasRandomCall(s: []const u8): bool {
    return cmIndexOfIgnoreCase(s, "random(") != null || cmIndexOfIgnoreCase(s, "random-item(") != null;
}

fn cmIsValidPositionAreaKw(kw: []const u8): bool {
    const kws: [29][]const u8 = [
        "left", "center", "right", "span-left", "span-right",
        "x-start", "x-end", "span-x-start", "span-x-end",
        "top", "bottom", "span-top", "span-bottom",
        "y-start", "y-end", "span-y-start", "span-y-end",
        "block-start", "block-end", "span-block-start", "span-block-end",
        "inline-start", "inline-end", "span-inline-start", "span-inline-end",
        "self-block-start", "self-block-end", "self-inline-start", "self-inline-end",
    ];
    for (k of kws) {
        if (cmEqlIgnoreCase(kw, k)) return true;
    }
    return cmEqlIgnoreCase(kw, "start") ||
        cmEqlIgnoreCase(kw, "end") ||
        cmEqlIgnoreCase(kw, "span-start") ||
        cmEqlIgnoreCase(kw, "span-end") ||
        cmEqlIgnoreCase(kw, "self-start") ||
        cmEqlIgnoreCase(kw, "self-end") ||
        cmEqlIgnoreCase(kw, "span-self-start") ||
        cmEqlIgnoreCase(kw, "span-self-end") ||
        cmEqlIgnoreCase(kw, "span-all") ||
        cmEqlIgnoreCase(kw, "span-self-block-start") ||
        cmEqlIgnoreCase(kw, "span-self-block-end") ||
        cmEqlIgnoreCase(kw, "span-self-inline-start") ||
        cmEqlIgnoreCase(kw, "span-self-inline-end") ||
        cmEqlIgnoreCase(kw, "any");
}

fn cmTryTacticBit(kw: []const u8): u8 {
    if (cmEqlIgnoreCase(kw, "flip-block")) return 1;
    if (cmEqlIgnoreCase(kw, "flip-inline")) return 2;
    if (cmEqlIgnoreCase(kw, "flip-start")) return 4;
    if (cmEqlIgnoreCase(kw, "flip-x")) return 8;
    if (cmEqlIgnoreCase(kw, "flip-y")) return 16;
    return 0;
}

fn cmIsValidDashedIdent(tok: []const u8): bool {
    if (tok.len <= 2 || tok[0] != '-' || tok[1] != '-') return false;
    let i: usize = 2;
    while (i < tok.len) : (i += 1) {
        const c = tok[i];
        const ok = (c >= 'a' && c <= 'z') ||
            (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') ||
            c == '-' ||
            c == '_' ||
            c >= 0x80;
        if (!ok) return false;
    }
    return true;
}

fn cmIsValidAnchoredFallbackValue(raw: []const u8): bool {
    let it = std.mem.tokenizeAny(u8, raw, " \t\r\n");
    let toks: [8][]const u8 = [""; 8];
    let count: usize = 0;
    while (tok := it.next()) {
        if (count >= 8) return false;
        toks[count] = tok;
        count += 1;
    }
    if (count == 0) return false;
    if (count == 1) {
        const t1 = toks[0];
        return cmEqlIgnoreCase(t1, "none") ||
            cmTryTacticBit(t1) != 0 ||
            cmIsValidDashedIdent(t1) ||
            cmIsValidPositionAreaKw(t1);
    }
    let dashed_cnt: usize = 0;
    let tactic_mask: u8 = 0;
    let all_try = true;
    let ti: usize = 0;
    while (ti < count) : (ti += 1) {
        const tok = toks[ti];
        const bit = cmTryTacticBit(tok);
        if (bit != 0) {
            if ((tactic_mask & bit) != 0) {
                all_try = false;
                break;
            }
            tactic_mask |= bit;
        } else if (cmIsValidDashedIdent(tok)) {
            if (dashed_cnt >= 1) {
                all_try = false;
                break;
            }
            dashed_cnt += 1;
        } else {
            all_try = false;
            break;
        }
    }
    if (all_try) return true;
    if (count == 2) {
        const t1 = toks[0];
        const t2 = toks[1];
        if (cmEqlIgnoreCase(t1, "none") || cmEqlIgnoreCase(t2, "none")) return false;
        return cmIsValidPositionAreaKw(t1) && cmIsValidPositionAreaKw(t2);
    }
    return false;
}

fn cmHasTopLevelCqCombinator(cond_raw: []const u8): bool {
    const s = cmTrim(cond_raw);
    if (s.len >= 4 && cmEqlIgnoreCase(s[0..3], "not") && (cmIsWs(s[3]) || s[3] == '(')) {
        return true;
    }
    let d: i32 = 0;
    let in_q: u8 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (in_q != 0) {
            if (ch == '\\' && i + 1 < s.len) { i += 1; } else if (ch == in_q) { in_q = 0; }
            continue;
        }
        if (ch == '"' || ch == '\'') { in_q = ch; continue; }
        if (ch == '(') { d += 1; continue; }
        if (ch == ')') {
            if (d > 0) d -= 1;
            if (d == 0) {
                if (i + 3 <= s.len && cmEqlIgnoreCase(s[i + 1 .. i + 3], "or") && (i + 3 == s.len || cmIsWs(s[i + 3]) || s[i + 3] == '(')) return true;
                if (i + 4 <= s.len && cmEqlIgnoreCase(s[i + 1 .. i + 4], "and") && (i + 4 == s.len || cmIsWs(s[i + 4]) || s[i + 4] == '(')) return true;
            }
            continue;
        }
        if (d == 0 && cmIsWs(ch)) {
            if (i + 4 <= s.len && cmEqlIgnoreCase(s[i + 1 .. i + 3], "or") && (cmIsWs(s[i + 3]) || s[i + 3] == '(')) return true;
            if (i + 5 <= s.len && cmEqlIgnoreCase(s[i + 1 .. i + 4], "and") && (cmIsWs(s[i + 4]) || s[i + 4] == '(')) return true;
        }
    }
    return false;
}

fn cmEvalAnchoredFeature3(clause_raw: []const u8): CmCqEval {
    const s = cmStripOuterParens(clause_raw);
    if (s.len == 0) return CmCqEval.Unknown;
    if (cmHasTopLevelCqCombinator(s)) {
        return cmEvalAnchoredOrClause3(s);
    }
    if (cmEqlIgnoreCase(s, "fallback")) {
        return CmCqEval.False;
    }
    if (colon := std.mem.indexOfScalar(u8, s, ':')) {
        const feat = cmTrim(s[0..colon]);
        const val = cmTrim(s[colon + 1 ..]);
        if (cmEqlIgnoreCase(feat, "fallback")) {
            return if (cmIsValidAnchoredFallbackValue(val)) CmCqEval.False else CmCqEval.Unknown;
        }
        return CmCqEval.Unknown;
    }
    return CmCqEval.Unknown;
}

fn cmEvalAnchoredAndClause3(cond_raw: []const u8): CmCqEval {
    const s = cmTrim(cond_raw);
    if (s.len == 0) return CmCqEval.Unknown;
    if (s.len >= 4 && cmEqlIgnoreCase(s[0..3], "not") && (cmIsWs(s[3]) || s[3] == '(')) {
        const sub = cmEvalAnchoredAndClause3(s[3..]);
        if (sub == CmCqEval.True) return CmCqEval.False;
        if (sub == CmCqEval.False) return CmCqEval.True;
        return CmCqEval.Unknown;
    }
    let pos: usize = 0;
    let seg_start: usize = 0;
    let d: i32 = 0;
    let in_q: u8 = 0;
    let any_clause = false;
    let saw_unknown = false;
    while (pos < s.len) : (pos += 1) {
        const ch = s[pos];
        if (in_q != 0) {
            if (ch == '\\' && pos + 1 < s.len) { pos += 1; } else if (ch == in_q) { in_q = 0; }
            continue;
        }
        if (ch == '"' || ch == '\'') { in_q = ch; continue; }
        if (ch == '(') {
            d += 1;
        } else if (ch == ')') {
            if (d > 0) d -= 1;
            if (d == 0 && pos + 4 <= s.len &&
                cmEqlIgnoreCase(s[pos + 1 .. pos + 4], "and") &&
                (pos + 4 == s.len || cmIsWs(s[pos + 4]) || s[pos + 4] == '('))
            {
                const seg = cmTrim(s[seg_start .. pos + 1]);
                if (seg.len > 0) {
                    any_clause = true;
                    const r = cmEvalAnchoredFeature3(seg);
                    if (r == CmCqEval.False) return CmCqEval.False;
                    if (r == CmCqEval.Unknown) saw_unknown = true;
                }
                seg_start = pos + 4;
                pos += 3;
            }
        } else if (d == 0 && pos + 5 <= s.len &&
            cmIsWs(ch) &&
            cmEqlIgnoreCase(s[pos + 1 .. pos + 4], "and") &&
            (cmIsWs(s[pos + 4]) || s[pos + 4] == '('))
        {
            const seg = cmTrim(s[seg_start..pos]);
            if (seg.len > 0) {
                any_clause = true;
                const r = cmEvalAnchoredFeature3(seg);
                if (r == CmCqEval.False) return CmCqEval.False;
                if (r == CmCqEval.Unknown) saw_unknown = true;
            }
            seg_start = pos + 4;
            pos += 3;
        }
    }
    const tail = cmTrim(s[seg_start..]);
    if (tail.len > 0) {
        any_clause = true;
        const r = cmEvalAnchoredFeature3(tail);
        if (r == CmCqEval.False) return CmCqEval.False;
        if (r == CmCqEval.Unknown) saw_unknown = true;
    }
    if (!any_clause) return CmCqEval.Unknown;
    return if (saw_unknown) CmCqEval.Unknown else CmCqEval.True;
}

fn cmEvalAnchoredOrClause3(cond_raw: []const u8): CmCqEval {
    const s = cmTrim(cond_raw);
    if (s.len == 0) return CmCqEval.Unknown;
    let pos: usize = 0;
    let seg_start: usize = 0;
    let d: i32 = 0;
    let in_q: u8 = 0;
    let saw_unknown = false;
    while (pos < s.len) : (pos += 1) {
        const ch = s[pos];
        if (in_q != 0) {
            if (ch == '\\' && pos + 1 < s.len) { pos += 1; } else if (ch == in_q) { in_q = 0; }
            continue;
        }
        if (ch == '"' || ch == '\'') { in_q = ch; continue; }
        if (ch == '(') {
            d += 1;
        } else if (ch == ')') {
            if (d > 0) d -= 1;
            if (d == 0 && pos + 3 <= s.len &&
                cmEqlIgnoreCase(s[pos + 1 .. pos + 3], "or") &&
                (pos + 3 == s.len || cmIsWs(s[pos + 3]) || s[pos + 3] == '('))
            {
                const seg = cmTrim(s[seg_start .. pos + 1]);
                if (seg.len > 0) {
                    const r = cmEvalAnchoredAndClause3(seg);
                    if (r == CmCqEval.True) return CmCqEval.True;
                    if (r == CmCqEval.Unknown) saw_unknown = true;
                }
                seg_start = pos + 3;
                pos += 2;
            }
        } else if (d == 0 && pos + 4 <= s.len &&
            cmIsWs(ch) &&
            cmEqlIgnoreCase(s[pos + 1 .. pos + 3], "or") &&
            (cmIsWs(s[pos + 3]) || s[pos + 3] == '('))
        {
            const seg = cmTrim(s[seg_start..pos]);
            if (seg.len > 0) {
                const r = cmEvalAnchoredAndClause3(seg);
                if (r == CmCqEval.True) return CmCqEval.True;
                if (r == CmCqEval.Unknown) saw_unknown = true;
            }
            seg_start = pos + 3;
            pos += 2;
        }
    }
    const tail = cmTrim(s[seg_start..]);
    if (tail.len > 0) {
        const r = cmEvalAnchoredAndClause3(tail);
        if (r == CmCqEval.True) return CmCqEval.True;
        if (r == CmCqEval.Unknown) saw_unknown = true;
    }
    return if (saw_unknown) CmCqEval.Unknown else CmCqEval.False;
}

fn cmEvalContainerAtom3(raw_in: []const u8, cw: f64, ch: f64, has_block: bool, font_px: f64, vw: f64, vh: f64): CmCqEval {
    const trimmed = cmTrim(raw_in);
    if (trimmed.len == 0) return CmCqEval.False;
    if (trimmed.len >= 4 && cmEqlIgnoreCase(trimmed[0..3], "not") && (cmIsWs(trimmed[3]) || trimmed[3] == '(')) {
        const sub = cmEvalContainerAtom3(cmTrim(trimmed[3..]), cw, ch, has_block, font_px, vw, vh);
        if (sub == CmCqEval.True) return CmCqEval.False;
        if (sub == CmCqEval.False) return CmCqEval.True;
        return CmCqEval.Unknown;
    }
    const s = cmStripOuterParens(trimmed);
    if (s.len == 0) return CmCqEval.False;
    if (s.len < trimmed.len) {
        return cmEvalContainerCond3(s, cw, ch, has_block, font_px, vw, vh);
    }
    if (cmHasRandomCall(s)) {
        return CmCqEval.Unknown;
    }
    if (s.len >= 10 && cmStartsWithIgnoreCase(s, "anchored(") && s[s.len - 1] == ')') {
        return cmEvalAnchoredOrClause3(s[9 .. s.len - 1]);
    }
    if (s.len >= 7 && cmStartsWithIgnoreCase(s, "style(") && s[s.len - 1] == ')') {
        return CmCqEval.Unknown;
    }

    if (colon := std.mem.indexOfScalar(u8, s, ':')) {
        const prop = cmTrim(s[0..colon]);
        const val_s = cmTrim(s[colon + 1 ..]);
        const rhs_opt = cmParseContainerLenPx(val_s, font_px, vw, vh);
        if (rhs_opt == null) return CmCqEval.Unknown;
        const rhs = rhs_opt.?;
        if (cmEqlIgnoreCase(prop, "min-width") || cmEqlIgnoreCase(prop, "min-inline-size")) {
            return if (cw >= rhs) CmCqEval.True else CmCqEval.False;
        }
        if (cmEqlIgnoreCase(prop, "max-width") || cmEqlIgnoreCase(prop, "max-inline-size")) {
            return if (cw <= rhs) CmCqEval.True else CmCqEval.False;
        }
        if (cmEqlIgnoreCase(prop, "width") || cmEqlIgnoreCase(prop, "inline-size")) {
            return if (@abs(cw - rhs) < 0.01) CmCqEval.True else CmCqEval.False;
        }
        if (cmEqlIgnoreCase(prop, "min-height") || cmEqlIgnoreCase(prop, "min-block-size")) {
            if (!has_block) return CmCqEval.Unknown;
            return if (ch >= rhs) CmCqEval.True else CmCqEval.False;
        }
        if (cmEqlIgnoreCase(prop, "max-height") || cmEqlIgnoreCase(prop, "max-block-size")) {
            if (!has_block) return CmCqEval.Unknown;
            return if (ch <= rhs) CmCqEval.True else CmCqEval.False;
        }
        if (cmEqlIgnoreCase(prop, "height") || cmEqlIgnoreCase(prop, "block-size")) {
            if (!has_block) return CmCqEval.Unknown;
            return if (@abs(ch - rhs) < 0.01) CmCqEval.True else CmCqEval.False;
        }
        return CmCqEval.Unknown;
    }

    let op1_pos: usize = 0;
    let op1_len: usize = 0;
    let op1_kind: u8 = 0;
    if (!cmFindNextCmpOp(s, &op1_pos, &op1_len, &op1_kind)) return CmCqEval.Unknown;
    const lhs_s = cmTrim(s[0..op1_pos]);
    const rest_s = cmTrim(s[op1_pos + op1_len ..]);
    let op2_pos: usize = 0;
    let op2_len: usize = 0;
    let op2_kind: u8 = 0;
    if (cmFindNextCmpOp(rest_s, &op2_pos, &op2_len, &op2_kind)) {
        const mid_s = cmTrim(rest_s[0..op2_pos]);
        const rhs_s = cmTrim(rest_s[op2_pos + op2_len ..]);
        let pval: f64 = 0.0;
        if (cmEqlIgnoreCase(mid_s, "width") || cmEqlIgnoreCase(mid_s, "inline-size")) {
            pval = cw;
        } else if (cmEqlIgnoreCase(mid_s, "height") || cmEqlIgnoreCase(mid_s, "block-size")) {
            if (!has_block) return CmCqEval.Unknown;
            pval = ch;
        } else {
            return CmCqEval.Unknown;
        }
        const v1_opt = cmParseContainerLenPx(lhs_s, font_px, vw, vh);
        if (v1_opt == null) return CmCqEval.Unknown;
        const v2_opt = cmParseContainerLenPx(rhs_s, font_px, vw, vh);
        if (v2_opt == null) return CmCqEval.Unknown;
        return if (cmEvalCmp(v1_opt.?, op1_kind, pval) && cmEvalCmp(pval, op2_kind, v2_opt.?)) CmCqEval.True else CmCqEval.False;
    }
    if (cmEqlIgnoreCase(lhs_s, "width") || cmEqlIgnoreCase(lhs_s, "inline-size")) {
        const rhs_opt = cmParseContainerLenPx(rest_s, font_px, vw, vh);
        if (rhs_opt == null) return CmCqEval.Unknown;
        return if (cmEvalCmp(cw, op1_kind, rhs_opt.?)) CmCqEval.True else CmCqEval.False;
    }
    if (cmEqlIgnoreCase(lhs_s, "height") || cmEqlIgnoreCase(lhs_s, "block-size")) {
        if (!has_block) return CmCqEval.Unknown;
        const rhs_opt = cmParseContainerLenPx(rest_s, font_px, vw, vh);
        if (rhs_opt == null) return CmCqEval.Unknown;
        return if (cmEvalCmp(ch, op1_kind, rhs_opt.?)) CmCqEval.True else CmCqEval.False;
    }
    if (cmEqlIgnoreCase(rest_s, "width") || cmEqlIgnoreCase(rest_s, "inline-size")) {
        const lhs_opt = cmParseContainerLenPx(lhs_s, font_px, vw, vh);
        if (lhs_opt == null) return CmCqEval.Unknown;
        return if (cmEvalCmp(lhs_opt.?, op1_kind, cw)) CmCqEval.True else CmCqEval.False;
    }
    if (cmEqlIgnoreCase(rest_s, "height") || cmEqlIgnoreCase(rest_s, "block-size")) {
        if (!has_block) return CmCqEval.Unknown;
        const lhs_opt = cmParseContainerLenPx(lhs_s, font_px, vw, vh);
        if (lhs_opt == null) return CmCqEval.Unknown;
        return if (cmEvalCmp(lhs_opt.?, op1_kind, ch)) CmCqEval.True else CmCqEval.False;
    }
    return CmCqEval.Unknown;
}

fn cmIsContainerKwAt(s: []const u8, pos: usize, kw: []const u8): bool {
    if (pos + kw.len > s.len) return false;
    if (!cmEqlIgnoreCase(s[pos .. pos + kw.len], kw)) return false;
    const before_ok = (pos == 0) || cmIsWs(s[pos - 1]) || s[pos - 1] == ')';
    const after_ok = (pos + kw.len == s.len) || cmIsWs(s[pos + kw.len]) || s[pos + kw.len] == '(';
    return before_ok && after_ok;
}

fn cmEvalContainerAnd3(s_in: []const u8, cw: f64, ch: f64, has_block: bool, font_px: f64, vw: f64, vh: f64): CmCqEval {
    const s = cmTrim(s_in);
    if (s.len == 0) return CmCqEval.False;
    let pos: usize = 0;
    let seg_start: usize = 0;
    let depth: i32 = 0;
    let in_q: u8 = 0;
    let any_clause = false;
    let saw_unknown = false;
    while (pos < s.len) : (pos += 1) {
        const c = s[pos];
        if (in_q != 0) {
            if (c == '\\' && pos + 1 < s.len) { pos += 1; } else if (c == in_q) { in_q = 0; }
            continue;
        }
        if (c == '"' || c == '\'') { in_q = c; continue; }
        if (c == '(') {
            depth += 1;
        } else if (c == ')') {
            if (depth > 0) depth -= 1;
        } else if (depth == 0 && cmIsContainerKwAt(s, pos, "and")) {
            const seg = cmTrim(s[seg_start..pos]);
            if (seg.len == 0) return CmCqEval.False;
            any_clause = true;
            const r = cmEvalContainerAtom3(seg, cw, ch, has_block, font_px, vw, vh);
            if (r == CmCqEval.False) return CmCqEval.False;
            if (r == CmCqEval.Unknown) saw_unknown = true;
            seg_start = pos + 3;
            pos += 2;
            continue;
        }
    }
    const tail = cmTrim(s[seg_start..]);
    if (tail.len == 0) return CmCqEval.False;
    any_clause = true;
    const tr = cmEvalContainerAtom3(tail, cw, ch, has_block, font_px, vw, vh);
    if (tr == CmCqEval.False) return CmCqEval.False;
    if (tr == CmCqEval.Unknown) saw_unknown = true;
    if (!any_clause) return CmCqEval.False;
    return if (saw_unknown) CmCqEval.Unknown else CmCqEval.True;
}

fn cmEvalContainerCond3(cond_raw: []const u8, cw: f64, ch: f64, has_block: bool, font_px: f64, vw: f64, vh: f64): CmCqEval {
    const s = cmTrim(cond_raw);
    if (s.len == 0) return CmCqEval.False;
    let pos: usize = 0;
    let seg_start: usize = 0;
    let depth: i32 = 0;
    let in_q: u8 = 0;
    let saw_unknown = false;
    while (pos < s.len) : (pos += 1) {
        const c = s[pos];
        if (in_q != 0) {
            if (c == '\\' && pos + 1 < s.len) { pos += 1; } else if (c == in_q) { in_q = 0; }
            continue;
        }
        if (c == '"' || c == '\'') { in_q = c; continue; }
        if (c == '(') {
            depth += 1;
        } else if (c == ')') {
            if (depth > 0) depth -= 1;
        } else if (depth == 0 && (c == ',' || cmIsContainerKwAt(s, pos, "or"))) {
            const seg = cmTrim(s[seg_start..pos]);
            if (seg.len > 0) {
                const r = cmEvalContainerAnd3(seg, cw, ch, has_block, font_px, vw, vh);
                if (r == CmCqEval.True) return CmCqEval.True;
                if (r == CmCqEval.Unknown) saw_unknown = true;
            }
            if (c != ',') {
                seg_start = pos + 2;
                pos += 1;
            } else {
                seg_start = pos + 1;
            }
            continue;
        }
    }
    const tail = cmTrim(s[seg_start..]);
    if (tail.len > 0) {
        const tr = cmEvalContainerAnd3(tail, cw, ch, has_block, font_px, vw, vh);
        if (tr == CmCqEval.True) return CmCqEval.True;
        if (tr == CmCqEval.Unknown) saw_unknown = true;
    }
    return if (saw_unknown) CmCqEval.Unknown else CmCqEval.False;
}

fn cmEvalContainerCond(cond_raw: []const u8, cw: f64, ch: f64, has_block: bool, font_px: f64, vw: f64, vh: f64): bool {
    return cmEvalContainerCond3(cond_raw, cw, ch, has_block, font_px, vw, vh) == CmCqEval.True;
}

fn cmContainerNameMatches(cname_list: []const u8, target_name: []const u8): bool {
    if (target_name.len == 0) return true;
    const trimmed = cmTrim(cname_list);
    if (trimmed.len == 0 || cmEqlIgnoreCase(trimmed, "none")) return false;
    let it = std.mem.tokenizeAny(u8, trimmed, " \t\r\n");
    while (tok := it.next()) {
        if (std.mem.eql(u8, tok, target_name)) return true;
    }
    return false;
}

fn cmPseudoSelectorMatchBase(sel: []const u8, pseudo_norm: []const u8): ([]const u8)? {
    const sp = cmTrim(sel);
    if (sp.len >= pseudo_norm.len && cmEndsWithIgnoreCase(sp, pseudo_norm)) {
        const base_raw = cmTrim(sp[0 .. sp.len - pseudo_norm.len]);
        return if (base_raw.len > 0) base_raw else "*";
    }
    if (std.mem.eql(u8, pseudo_norm, "::before") && sp.len >= 7 && cmEndsWithIgnoreCase(sp, ":before")) {
        if (sp.len == 7 || sp[sp.len - 8] != ':') {
            const base_raw = cmTrim(sp[0 .. sp.len - 7]);
            return if (base_raw.len > 0) base_raw else "*";
        }
    }
    if (std.mem.eql(u8, pseudo_norm, "::after") && sp.len >= 6 && cmEndsWithIgnoreCase(sp, ":after")) {
        if (sp.len == 6 || sp[sp.len - 7] != ':') {
            const base_raw = cmTrim(sp[0 .. sp.len - 6]);
            return if (base_raw.len > 0) base_raw else "*";
        }
    }
    return null;
}

fn cmResolveContainerPseudoProp(
    cctx: CmCtx,
    element: JSValue,
    pseudo_norm: []const u8,
    prop_kebab: []const u8,
): ([]const u8)? {
    const ctx = cctx.ctx;
    const global_obj = cctx.global_obj;
    const alloc = cctx.alloc;
    if (pseudo_norm.len == 0 || prop_kebab.len == 0 || !cmIsObject(element)) return null;

    const nt_val = JS_GetPropertyStr(ctx, element, "nodeType");
    let nt: i32 = 0;
    const is_el = JS_ToInt32(ctx, &nt, nt_val) == 0 && nt == 1;
    JS_FreeValue(ctx, nt_val);
    if (!is_el) return null;

    let doc = JS_GetPropertyStr(ctx, element, "ownerDocument");
    if (!cmIsObject(doc)) {
        JS_FreeValue(ctx, doc);
        doc = JS_GetPropertyStr(ctx, global_obj, "document");
    }
    defer JS_FreeValue(ctx, doc);
    if (!cmIsObject(doc)) return null;

    const qsa_fn = JS_GetPropertyStr(ctx, doc, "querySelectorAll");
    defer JS_FreeValue(ctx, qsa_fn);
    if (!JS_IsFunction(ctx, qsa_fn)) return null;

    const j_style_tag = jsNewString(ctx, "style");
    defer JS_FreeValue(ctx, j_style_tag);
    let q_args: [1]JSValue = [j_style_tag];
    const styles = JS_Call(ctx, qsa_fn, doc, 1, unsafe { @ptrCast(&q_args[0]) });
    if (jsIsException(styles)) {
        cmClearException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, styles);

    let styles_len: i32 = 0;
    if (cmIsObject(styles)) {
        const j_len = JS_GetPropertyStr(ctx, styles, "length");
        defer JS_FreeValue(ctx, j_len);
        * = JS_ToInt32(ctx, &styles_len, j_len);
    }
    if (styles_len <= 0) return null;

    let style_texts = ManagedVec<[]const u8>.init(alloc);
    let has_cq = false;
    let si: u32 = 0;
    const sl_u = @as(u32, @intCast(styles_len));
    while (si < sl_u) : (si += 1) {
        const st = JS_GetPropertyUint32(ctx, styles, si);
        defer JS_FreeValue(ctx, st);
        const txt = cmGetPropStrAlloc(cctx, st, "textContent") ?? "";
        if (txt.len > 0 && cmIndexOfIgnoreCase(txt, "@container") != null) {
            has_cq = true;
            style_texts.push(txt) catch {};
        }
    }
    if (!has_cq) return null;

    const gcs_fn = JS_GetPropertyStr(ctx, global_obj, "getComputedStyle");
    defer JS_FreeValue(ctx, gcs_fn);
    if (!JS_IsFunction(ctx, gcs_fn)) return null;

    const dims = cmGetViewportDims(ctx, global_obj);
    let winning_val: ([]const u8)? = null;
    let winning_imp = false;

    for (css_txt of style_texts.items) {
        const clean = cmStripCssComments(alloc, css_txt);
        const chunks = cmSplitStylesheetRules(alloc, clean);
        for (raw_chunk of chunks) {
            const chunk = cmTrim(raw_chunk);
            if (chunk.len < 12 || !cmStartsWithIgnoreCase(chunk, "@container")) continue;
            if (!cmIsWs(chunk[10]) && chunk[10] != '(') continue;
            const brace = std.mem.indexOfScalar(u8, chunk, '{') orelse continue;
            const close = std.mem.lastIndexOfScalar(u8, chunk, '}') orelse continue;
            if (close <= brace) continue;

            const prelude = cmTrim(chunk[10..brace]);
            const body = cmTrim(chunk[brace + 1 .. close]);
            let cname: []const u8 = "";
            let cond: []const u8 = prelude;
            if (lp := std.mem.indexOfScalar(u8, prelude, '(')) {
                const before = cmTrim(prelude[0..lp]);
                if (before.len > 0 && !cmEqlIgnoreCase(before, "not")) {
                    if (before.len >= 4 && cmEndsWithIgnoreCase(before, "not") && cmIsWs(before[before.len - 4])) {
                        cname = cmTrim(before[0 .. before.len - 3]);
                        cond = cmTrim(prelude[before.len - 3 ..]);
                    } else {
                        cname = before;
                        cond = cmTrim(prelude[lp..]);
                    }
                }
            }

            let cond_matched = false;
            let cur = JS_DupValue(ctx, element);
            while (cmIsObject(cur)) {
                const cnt_v = JS_GetPropertyStr(ctx, cur, "nodeType");
                let cnt: i32 = 0;
                const ok_el = JS_ToInt32(ctx, &cnt, cnt_v) == 0 && cnt == 1;
                JS_FreeValue(ctx, cnt_v);
                if (!ok_el) {
                    JS_FreeValue(ctx, cur);
                    break;
                }

                let g_args: [1]JSValue = [cur];
                const cs = JS_Call(ctx, gcs_fn, global_obj, 1, unsafe { @ptrCast(&g_args[0]) });
                if (jsIsException(cs)) {
                    cmClearException(ctx);
                } else {
                    const ct = cmTrim(cmGetPropStrAlloc(cctx, cs, "containerType") ?? "");
                    const is_size_c = cmEqlIgnoreCase(ct, "size") || cmEqlIgnoreCase(ct, "inline-size");
                    if (is_size_c) {
                        const cn = cmGetPropStrAlloc(cctx, cs, "containerName") ?? "";
                        if (cmContainerNameMatches(cn, cname)) {
                            const gbr = JS_GetPropertyStr(ctx, cur, "getBoundingClientRect");
                            defer JS_FreeValue(ctx, gbr);
                            if (JS_IsFunction(ctx, gbr)) {
                                const r_val = JS_Call(ctx, gbr, cur, 0, cmDummyPtr());
                                if (jsIsException(r_val)) {
                                    cmClearException(ctx);
                                } else {
                                    if (rc := cmReadJsRect(ctx, r_val)) {
                                        const pad_l = cmParsePxFloat(cmGetPropStrAlloc(cctx, cs, "paddingLeft") ?? "");
                                        const pad_r = cmParsePxFloat(cmGetPropStrAlloc(cctx, cs, "paddingRight") ?? "");
                                        const pad_t = cmParsePxFloat(cmGetPropStrAlloc(cctx, cs, "paddingTop") ?? "");
                                        const pad_b = cmParsePxFloat(cmGetPropStrAlloc(cctx, cs, "paddingBottom") ?? "");
                                        const b_l = cmParsePxFloat(cmGetPropStrAlloc(cctx, cs, "borderLeftWidth") ?? "");
                                        const b_r = cmParsePxFloat(cmGetPropStrAlloc(cctx, cs, "borderRightWidth") ?? "");
                                        const b_t = cmParsePxFloat(cmGetPropStrAlloc(cctx, cs, "borderTopWidth") ?? "");
                                        const b_b = cmParsePxFloat(cmGetPropStrAlloc(cctx, cs, "borderBottomWidth") ?? "");
                                        const cw = @max(0.0, rc.width - pad_l - pad_r - b_l - b_r);
                                        const ch = @max(0.0, rc.height - pad_t - pad_b - b_t - b_b);
                                        const has_block = cmEqlIgnoreCase(ct, "size");
                                        let fpx = cmParsePxFloat(cmGetPropStrAlloc(cctx, cs, "fontSize") ?? "16px");
                                        if (fpx <= 0.0) fpx = 16.0;
                                        cond_matched = cmEvalContainerCond(cond, cw, ch, has_block, fpx, dims[0], dims[1]);
                                    }
                                    JS_FreeValue(ctx, r_val);
                                }
                            }
                            JS_FreeValue(ctx, cs);
                            JS_FreeValue(ctx, cur);
                            break;
                        }
                    }
                    JS_FreeValue(ctx, cs);
                }
                const next_cur = JS_GetPropertyStr(ctx, cur, "parentElement");
                JS_FreeValue(ctx, cur);
                cur = next_cur;
            }
            if (!cond_matched) continue;

            const inner_chunks = cmSplitStylesheetRules(alloc, body);
            for (raw_ir of inner_chunks) {
                const ir = cmTrim(raw_ir);
                if (ir.len == 0 || ir[0] == '@') continue;
                const ib = std.mem.indexOfScalar(u8, ir, '{') orelse continue;
                const ic = std.mem.lastIndexOfScalar(u8, ir, '}') orelse continue;
                if (ib == 0 || ic <= ib) continue;
                const sel_text = cmTrim(ir[0..ib]);
                const decl_body = cmTrim(ir[ib + 1 .. ic]);
                const sel_parts = cmSplitTopLevelComma(alloc, sel_text);
                let matched_rule = false;
                for (raw_sp of sel_parts) {
                    if (base := cmPseudoSelectorMatchBase(raw_sp, pseudo_norm)) {
                        if (cmElMatches(ctx, element, base)) {
                            matched_rule = true;
                            break;
                        }
                    }
                }
                if (!matched_rule) continue;

                let it = std.mem.splitScalar(u8, decl_body, ';');
                while (decl := it.next()) {
                    const colon = std.mem.indexOfScalar(u8, decl, ':') orelse continue;
                    if (colon == 0) continue;
                    const pname = cmTrim(decl[0..colon]);
                    if (!cmEqlIgnoreCase(pname, prop_kebab)) continue;
                    const raw_v = cmTrim(decl[colon + 1 ..]);
                    let is_imp = false;
                    if (cmEndsWithIgnoreCase(raw_v, "!important")) {
                        is_imp = true;
                    } else if (bang := std.mem.lastIndexOfScalar(u8, raw_v, '!')) {
                        if (cmEqlIgnoreCase(cmTrim(raw_v[bang + 1 ..]), "important")) is_imp = true;
                    }
                    const pval = cmStripTrailingImportant(raw_v);
                    if (pval.len > 0 && (is_imp || !winning_imp)) {
                        winning_val = unsafe { alloc.dupe(u8, pval) } catch null;
                        if (is_imp) winning_imp = true;
                    }
                }
            }
        }
    }

    if (wv := winning_val) {
        if (std.mem.eql(u8, prop_kebab, "content") && wv.len >= 2 && wv[0] == '\'' && wv[wv.len - 1] == '\'') {
            return std.fmt.allocPrint(alloc, "\"{s}\"", .{wv[1 .. wv.len - 1]}) catch wv;
        }
        return wv;
    }
    return null;
}

fn cmHasAnchorFnCall(s: []const u8): bool {
    return cmIndexOfIgnoreCase(s, "anchor(") != null || cmIndexOfIgnoreCase(s, "anchor-size(") != null;
}

fn cmHasDashedFuncCall(s: []const u8): bool {
    let i: usize = 0;
    while (i + 3 < s.len) : (i += 1) {
        if (s[i] == '-' && s[i + 1] == '-') {
            if (i == 0 || !(std.ascii.isAlphanumeric(s[i - 1]) || s[i - 1] == '-' || s[i - 1] == '_')) {
                let k = i + 2;
                while (k < s.len && (std.ascii.isAlphanumeric(s[k]) || s[k] == '-' || s[k] == '_')) : (k += 1) {}
                if (k > i + 2 && k < s.len && s[k] == '(') return true;
            }
        }
    }
    return false;
}

@c fn qjs_computed_get_property_value(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    if (argc < 1) return jsNewString(ctx, "");

    const target = unsafe { func_data[0] };
    const receiver = unsafe { func_data[1] };
    const element = unsafe { func_data[2] };
    const ov_obj = unsafe { func_data[3] };
    const has_pseudo = JS_ToBool(ctx, unsafe { func_data[4] }) != 0;
    const pseudo_val = unsafe { func_data[5] };

    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const cctx = CmCtx{ ctx: ctx, global_obj: global_obj, alloc: alloc };

    const raw_name = cmTrim(cmJsToStr(cctx, unsafe { argv[0] }));
    if (raw_name.len == 0) return jsNewString(ctx, "");
    const k = if (std.mem.startsWith(u8, raw_name, "--")) raw_name else cmToLowerAlloc(alloc, raw_name);

    if (has_pseudo) {
        const pseudo_s = cmJsToStr(cctx, pseudo_val);
        if (cq_val := cmResolveContainerPseudoProp(cctx, element, pseudo_s, k)) {
            if (std.mem.eql(u8, k, "color") || std.mem.endsWith(u8, k, "-color")) {
                const rc = if (cmNeedsCurColorNorm(cq_val))
                    (if (std.mem.eql(u8, k, "color")) cmGetParentColor(cctx, element) else cmGetReceiverColor(cctx, receiver))
                else
                    "";
                return jsNewString(ctx, normalizePropColors(cctx, alloc, k, cq_val, rc));
            }
            return jsNewString(ctx, cq_val);
        }
    }

    const ov_map = cmOverridesObjToMap(cctx, ov_obj);
    if (om := ov_map) {
        if (ov_raw := om.get(k)) {
            if (!cmHasDashedFuncCall(ov_raw) && !cmHasAnchorFnCall(ov_raw)) {
                let ov = resolveVarsWithOverrides(cctx, element, ov_raw, ov_map);
                if (std.mem.eql(u8, k, "color") || std.mem.endsWith(u8, k, "-color") || std.mem.eql(u8, k, "box-shadow") || std.mem.eql(u8, k, "text-shadow")) {
                    ov = normalizePropColors(
                        cctx,
                        alloc,
                        k,
                        ov,
                        if (cmNeedsCurColorNorm(ov))
                            (if (std.mem.eql(u8, k, "color")) cmGetParentColor(cctx, element) else cmGetReceiverColor(cctx, receiver))
                        else
                            "",
                    );
                }
                ov = cmNormalizeAlignKeywords(alloc, k, ov);
                ov = cmPostProcessComputedProp(alloc, k, ov);
                return jsNewString(ctx, ov);
            }
        }
    }

    if (std.mem.eql(u8, k, "-webkit-transform") || std.mem.eql(u8, k, "transform")) {
        const tv0 = cmGetPropertyValueStr(cctx, target, "transform") ?? "";
        const tv1 = if (tv0.len == 0) (cmGetPropertyValueStr(cctx, target, "-webkit-transform") ?? "") else tv0;
        const tv2 = if (!has_pseudo && tv1.len > 0) cmCallGlobalElStr1(cctx, "__capsurf_resolveCssVars", element, tv1) else tv1;
        const tv3 = if (tv2.len > 0) serializeComputedTransform(cctx, tv2, target) else tv2;
        return jsNewString(ctx, if (tv3.len > 0) tv3 else "none");
    }

    let val_js = jsUndefined();
    const k_z = cmDupeZ(alloc, k);
    val_js = JS_GetPropertyStr(ctx, receiver, k_z.ptr);
    if (jsIsException(val_js)) {
        cmClearException(ctx);
        val_js = jsUndefined();
    }
    if (cmIsNullOrUndef(val_js) || (val_js.tag == JS_TAG_STRING && cmJsToStr(cctx, val_js).len == 0)) {
        JS_FreeValue(ctx, val_js);
        const s_val = cmGetPropertyValueStr(cctx, target, raw_name) ?? "";
        val_js = jsNewString(ctx, s_val);
    }

    let val_s = cmJsToStrIfString(cctx, val_js);
    if (val_s == null || val_s.?.len == 0) {
        if (std.mem.startsWith(u8, k, "-webkit-") || std.mem.startsWith(u8, k, "-moz-")) {
            const unprefixed = if (std.mem.startsWith(u8, k, "-webkit-")) k[8..k.len] else k[5..k.len];
            const u_z = cmDupeZ(alloc, unprefixed);
            if (u_z.len > 0) {
                JS_FreeValue(ctx, val_js);
                val_js = JS_GetPropertyStr(ctx, receiver, u_z.ptr);
                if (jsIsException(val_js)) {
                    cmClearException(ctx);
                    val_js = jsUndefined();
                }
                if (cmIsNullOrUndef(val_js) || (val_js.tag == JS_TAG_STRING && cmJsToStr(cctx, val_js).len == 0)) {
                    JS_FreeValue(ctx, val_js);
                    const s2 = cmGetPropertyValueStr(cctx, target, unprefixed) ?? "";
                    val_js = jsNewString(ctx, s2);
                }
                val_s = cmJsToStrIfString(cctx, val_js);
            }
        }
    }

    if (vs_raw := val_s) {
        JS_FreeValue(ctx, val_js);
        const vs0 = if (has_pseudo) vs_raw else cmCallGlobalElStr2(cctx, "__capsurf_resolveWithCascadeIfNeeded", element, k, vs_raw);
        let vs = if (!has_pseudo && !std.mem.startsWith(u8, k, "--"))
            cmCallGlobalElStr1(cctx, "__capsurf_resolveCssVars", element, vs0)
        else
            vs0;
        if (!std.mem.startsWith(u8, k, "--") && (cmHasAnchorFnCall(vs0) || cmHasAnchorFnCall(vs))) {
            vs = vs_raw;
        }
        if (std.mem.eql(u8, k, "outline-color") && cmEqlIgnoreCase(cmTrim(vs), "auto")) {
            const os = cmGetPropertyValueStr(cctx, target, "outline-style") ?? "";
            if (!cmEqlIgnoreCase(cmTrim(os), "auto")) {
                const rc = cmGetReceiverColor(cctx, receiver);
                vs = if (rc.len > 0) rc else "rgb(0, 0, 0)";
            }
        }
        const is_color_prop = std.mem.eql(u8, k, "color");
        if ((is_color_prop || std.mem.endsWith(u8, k, "-color")) && cmEqlIgnoreCase(cmTrim(vs), "currentcolor")) {
            const rc = if (is_color_prop) cmGetParentColor(cctx, element) else cmGetReceiverColor(cctx, receiver);
            vs = if (rc.len > 0) rc else "rgb(0, 0, 0)";
        }
        if ((is_color_prop || std.mem.endsWith(u8, k, "-color")) && cmContainsFromKeyword(vs)) {
            const rc = if (is_color_prop) cmGetParentColor(cctx, element) else cmGetReceiverColor(cctx, receiver);
            const eff = if (rc.len > 0) rc else "rgb(0, 0, 0)";
            vs = cmCallGlobalStr2(cctx, "__capsurf_resolveRelativeColor", cmDesugarClampNoneInColor(alloc, vs), eff) ?? vs;
        }
        if (std.mem.eql(u8, k, "shape-outside") || std.mem.eql(u8, k, "clip-path") || std.mem.eql(u8, k, "offset-path")) {
            const vs_norm = cmNormalizePathSingleQuotes(alloc, vs);
            if (std.mem.eql(u8, k, "offset-path") && cmIndexOfIgnoreCase(vs_norm, "shape(") != null) {
                const fr = cmGetShapeFontAndRootPx(cctx, receiver, target, element);
                const dims = cmGetViewportDims(ctx, global_obj);
                return jsNewString(ctx, cmResolveShapeComputedLengths(alloc, vs_norm, fr[0], fr[1], dims[0], dims[1]));
            }
            return jsNewString(ctx, vs_norm);
        }
        if (!std.mem.startsWith(u8, k, "--") &&
            !std.mem.eql(u8, k, "shape-outside") &&
            !std.mem.eql(u8, k, "clip-path") &&
            !std.mem.eql(u8, k, "offset-path"))
        {
            const needs_cc = cmNeedsCurColorNorm(vs);
            const cc = if (needs_cc) (if (is_color_prop) cmGetParentColor(cctx, element) else cmGetReceiverColor(cctx, receiver)) else "";
            const norm = normalizePropColors(cctx, alloc, k, vs, cc);
            return jsNewString(ctx, cmPostProcessComputedProp(alloc, k, norm));
        }
        return jsNewString(ctx, cmPostProcessComputedProp(alloc, k, vs));
    }

    if (cmIsNullOrUndef(val_js) || JS_ToBool(ctx, val_js) == 0) {
        JS_FreeValue(ctx, val_js);
        return jsNewString(ctx, "");
    }
    return val_js;
}

fn cmIsConnected(ctx: *JSContext, el: JSValue): bool {
    if (!cmIsObject(el)) return true;
    const v = JS_GetPropertyStr(ctx, el, "isConnected");
    const has_bool = v.tag == JS_TAG_BOOL;
    const b = if (has_bool) JS_ToBool(ctx, v) != 0 else true;
    JS_FreeValue(ctx, v);
    if (has_bool && !b) return false;
    const nt0_v = JS_GetPropertyStr(ctx, el, "nodeType");
    let nt0: i32 = 0;
    const has_nt0 = JS_ToInt32(ctx, &nt0, nt0_v) == 0;
    JS_FreeValue(ctx, nt0_v);
    if (!has_nt0 || nt0 == 0) return b;
    let curr = JS_DupValue(ctx, el);
    let guard: i32 = 0;
    while (cmIsObject(curr) && guard < 10000) : (guard += 1) {
        const nt_v = JS_GetPropertyStr(ctx, curr, "nodeType");
        let nt: i32 = 0;
        const ok_nt = JS_ToInt32(ctx, &nt, nt_v) == 0;
        JS_FreeValue(ctx, nt_v);
        if (!ok_nt) {
            JS_FreeValue(ctx, curr);
            return false;
        }
        if (nt == 9) {
            JS_FreeValue(ctx, curr);
            return true;
        }
        if (nt == 11) {
            const host = JS_GetPropertyStr(ctx, curr, "host");
            if (cmIsObject(host)) {
                JS_FreeValue(ctx, curr);
                curr = host;
                continue;
            }
            JS_FreeValue(ctx, host);
            JS_FreeValue(ctx, curr);
            return false;
        }
        const next = JS_GetPropertyStr(ctx, curr, "parentNode");
        JS_FreeValue(ctx, curr);
        curr = next;
    }
    JS_FreeValue(ctx, curr);
    return false;
}

@c fn qjs_computed_proxy_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    if (argc < 3) return jsUndefined();

    const target = unsafe { argv[0] };
    const prop = unsafe { argv[1] };
    const receiver = unsafe { argv[2] };
    const element = unsafe { func_data[1] };
    const ov_obj = unsafe { func_data[2] };
    const has_pseudo = JS_ToBool(ctx, unsafe { func_data[3] }) != 0;
    const pseudo_val = unsafe { func_data[4] };

    if (prop.tag != JS_TAG_STRING) {
        const atom = JS_ValueToAtom(ctx, prop);
        defer JS_FreeAtom(ctx, atom);
        return JS_GetProperty(ctx, target, atom);
    }

    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const cctx = CmCtx{ ctx: ctx, global_obj: global_obj, alloc: alloc };

    const prop_s = cmJsToStr(cctx, prop);

    if (std.mem.eql(u8, prop_s, "getPropertyValue")) {
        let gpv_data: [6]JSValue = [target, receiver, element, ov_obj, unsafe { func_data[3] }, pseudo_val];
        return JS_NewCFunctionData2(ctx, qjs_computed_get_property_value, "getPropertyValue", 1, 0, 6, unsafe { @ptrCast(&gpv_data[0]) });
    }

    if (!std.mem.eql(u8, prop_s, "length") && !std.mem.eql(u8, prop_s, "cssText") &&
        !std.mem.eql(u8, prop_s, "item") && !std.mem.eql(u8, prop_s, "parentRule") &&
        !std.mem.eql(u8, prop_s, "setProperty") && !std.mem.eql(u8, prop_s, "removeProperty") &&
        !std.mem.eql(u8, prop_s, "getPropertyPriority") &&
        cmIsObject(element) && !cmIsConnected(ctx, element))
    {
        return jsNewString(ctx, "");
    }

    if (std.mem.eql(u8, prop_s, "cssFloat") || std.mem.eql(u8, prop_s, "float")) {
        const fv = cmGetPropertyValueStr(cctx, target, "float") ?? "";
        return jsNewString(ctx, fv);
    }

    if (std.mem.eql(u8, prop_s, "webkitTransform") || std.mem.eql(u8, prop_s, "-webkit-transform") || std.mem.eql(u8, prop_s, "transform")) {
        const tv0 = cmGetPropertyValueStr(cctx, target, "transform") ?? "";
        const tv1 = if (tv0.len == 0) (cmGetPropertyValueStr(cctx, target, "-webkit-transform") ?? "") else tv0;
        const tv2 = if (!has_pseudo && tv1.len > 0) cmCallGlobalElStr1(cctx, "__capsurf_resolveCssVars", element, tv1) else tv1;
        const tv3 = if (tv2.len > 0) serializeComputedTransform(cctx, tv2, target) else tv2;
        return jsNewString(ctx, if (tv3.len > 0) tv3 else "none");
    }

    const kebab = cmCssPropCamelToKebab(alloc, prop_s);
    const ov_map = cmOverridesObjToMap(cctx, ov_obj);
    if (om := ov_map) {
        if (ov_raw := om.get(kebab)) {
            if (!cmHasDashedFuncCall(ov_raw) && !cmHasAnchorFnCall(ov_raw)) {
                const ov0 = resolveVarsWithOverrides(cctx, element, ov_raw, ov_map);
                let ov1 = ov0;
                if (std.mem.eql(u8, kebab, "color") || std.mem.endsWith(u8, kebab, "-color") || std.mem.eql(u8, kebab, "box-shadow") || std.mem.eql(u8, kebab, "text-shadow")) {
                    ov1 = normalizePropColors(
                        cctx,
                        alloc,
                        kebab,
                        ov0,
                        if (cmNeedsCurColorNorm(ov0))
                            (if (std.mem.eql(u8, kebab, "color")) cmGetParentColor(cctx, element) else cmGetReceiverColor(cctx, receiver))
                        else
                            "",
                    );
                }
            if (std.mem.eql(u8, kebab, "background-image") || std.mem.eql(u8, kebab, "mask-image") || std.mem.eql(u8, kebab, "list-style-image") || std.mem.eql(u8, kebab, "border-image-source")) {
                if (std.mem.indexOf(u8, ov1, "url(") != null && std.mem.indexOf(u8, ov1, "http://") == null && std.mem.indexOf(u8, ov1, "https://") == null) {
                    if (t_abs := cmGetPropertyValueStr(cctx, target, kebab)) {
                        if (std.mem.indexOf(u8, t_abs, "http://") != null || std.mem.indexOf(u8, t_abs, "https://") != null) {
                            return jsNewString(ctx, cmPostProcessComputedProp(alloc, kebab, t_abs));
                        }
                    }
                }
            }
            return jsNewString(ctx, cmPostProcessComputedProp(alloc, kebab, ov1));
            }
        }
    }

    if (std.mem.eql(u8, kebab, "color")) {
        if (has_pseudo) {
            const pseudo_s = cmJsToStr(cctx, pseudo_val);
            if (cq_col := cmResolveContainerPseudoProp(cctx, element, pseudo_s, "color")) {
                const parent_col = if (cmNeedsCurColorNorm(cq_col)) cmGetParentColor(cctx, element) else "rgb(0, 0, 0)";
                const val2 = normalizePropColors(cctx, alloc, "color", cq_col, parent_col);
                return jsNewString(ctx, if (val2.len > 0) val2 else "rgb(0, 0, 0)");
            }
        }
        const val0 = cmGetPropertyValueStr(cctx, target, "color") ?? "";
        const val1 = if (has_pseudo) val0 else cmCallGlobalElStr2(cctx, "__capsurf_resolveWithCascadeIfNeeded", element, "color", val0);
        if (val1.len > 0) {
            if (cmIsValidRgbColorFast(val1)) return jsNewString(ctx, val1);
            const parent_col = if (cmNeedsCurColorNorm(val1)) cmGetParentColor(cctx, element) else "rgb(0, 0, 0)";
            const val2 = normalizePropColors(cctx, alloc, "color", val1, parent_col);
            return jsNewString(ctx, if (val2.len > 0) val2 else "rgb(0, 0, 0)");
        }
        return jsNewString(ctx, "rgb(0, 0, 0)");
    }

    if (std.mem.eql(u8, kebab, "direction")) {
        const val0 = cmGetPropertyValueStr(cctx, target, "direction") ?? "";
        if (val0.len > 0) {
            const val1 = if (has_pseudo) val0 else cmCallGlobalElStr1(cctx, "__capsurf_resolveCssVars", element, val0);
            const lower = cmToLowerAlloc(alloc, cmTrim(val1));
            if (std.mem.eql(u8, lower, "ltr") || std.mem.eql(u8, lower, "rtl")) {
                return jsNewString(ctx, lower);
            }
        }
        const gd_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_getComputedDirection");
        defer JS_FreeValue(ctx, gd_fn);
        if (JS_IsFunction(ctx, gd_fn)) {
            let args: [1]JSValue = [element];
            const gd_res = JS_Call(ctx, gd_fn, global_obj, 1, unsafe { @ptrCast(&args[0]) });
            if (!jsIsException(gd_res)) {
                const dir_s = cmJsToStr(cctx, gd_res);
                JS_FreeValue(ctx, gd_res);
                return jsNewString(ctx, dir_s);
            }
            cmClearException(ctx);
        }
        return jsNewString(ctx, "ltr");
    }

    if (std.mem.eql(u8, kebab, "background-color")) {
        const val0 = cmGetPropertyValueStr(cctx, target, "background-color") ?? "";
        const val1 = if (val0.len == 0) (cmGetPropertyValueStr(cctx, target, "background") ?? "") else val0;
        const val2 = if (has_pseudo) val1 else cmCallGlobalElStr2(cctx, "__capsurf_resolveWithCascadeIfNeeded", element, "background-color", val1);
        if (val2.len > 0) {
            const val3 = if (has_pseudo) val2 else cmCallGlobalElStr1(cctx, "__capsurf_resolveCssVars", element, val2);
            const rc = if (cmNeedsCurColorNorm(val3)) cmGetReceiverColor(cctx, receiver) else "";
            const eff = if (rc.len > 0) rc else "rgb(0, 0, 0)";
            const val4 = if (cmContainsFromKeyword(val3))
                (cmCallGlobalStr2(cctx, "__capsurf_resolveRelativeColor", cmDesugarClampNoneInColor(alloc, val3), eff) ?? val3)
            else
                val3;
            return jsNewString(ctx, normalizePropColors(cctx, alloc, "background-color", val4, rc));
        }
        return jsNewString(ctx, val2);
    }

    if (std.mem.endsWith(u8, kebab, "-color")) {
        const val0 = cmGetPropertyValueStr(cctx, target, kebab) ?? "";
        const val1 = if (has_pseudo) val0 else cmCallGlobalElStr2(cctx, "__capsurf_resolveWithCascadeIfNeeded", element, kebab, val0);
        if (val1.len > 0) {
            const val2 = if (has_pseudo) val1 else cmCallGlobalElStr1(cctx, "__capsurf_resolveCssVars", element, val1);
            const is_outline_auto = std.mem.eql(u8, kebab, "outline-color") && cmEqlIgnoreCase(cmTrim(val2), "auto");
            const rc = if (is_outline_auto || cmNeedsCurColorNorm(val2)) cmGetReceiverColor(cctx, receiver) else "";
            const eff_rc = if (rc.len > 0) rc else "rgb(0, 0, 0)";
            let val3 = val2;
            if (is_outline_auto) {
                const os = cmGetPropertyValueStr(cctx, target, "outline-style") ?? "";
                if (!cmEqlIgnoreCase(cmTrim(os), "auto")) val3 = eff_rc;
            }
            const val4 = if (cmEqlIgnoreCase(cmTrim(val3), "currentcolor")) eff_rc else val3;
            const val5 = if (cmContainsFromKeyword(val4)) (cmCallGlobalStr2(cctx, "__capsurf_resolveRelativeColor", cmDesugarClampNoneInColor(alloc, val4), eff_rc) ?? val4) else val4;
            return jsNewString(ctx, normalizePropColors(cctx, alloc, kebab, val5, rc));
        }
        return jsNewString(ctx, val1);
    }

    if (std.mem.eql(u8, kebab, "shape-outside") || std.mem.eql(u8, kebab, "clip-path") || std.mem.eql(u8, kebab, "offset-path")) {
        const val0 = cmGetPropertyValueStr(cctx, target, kebab) ?? "";
        if (val0.len > 0) {
            const val1 = if (has_pseudo) val0 else cmCallGlobalElStr1(cctx, "__capsurf_resolveCssVars", element, val0);
            let out_s = cmNormalizePathSingleQuotes(alloc, val1);
            if (std.mem.eql(u8, kebab, "offset-path") && cmIndexOfIgnoreCase(out_s, "shape(") != null) {
                const fr = cmGetShapeFontAndRootPx(cctx, receiver, target, element);
                const dims = cmGetViewportDims(ctx, global_obj);
                out_s = cmResolveShapeComputedLengths(alloc, out_s, fr[0], fr[1], dims[0], dims[1]);
            }
            return jsNewString(ctx, out_s);
        }
        return jsNewString(ctx, val0);
    }

    if (std.mem.eql(u8, kebab, "border-top-width") ||
        std.mem.eql(u8, kebab, "border-right-width") ||
        std.mem.eql(u8, kebab, "border-bottom-width") ||
        std.mem.eql(u8, kebab, "border-left-width"))
    {
        const val0 = cmGetPropertyValueStr(cctx, target, kebab) ?? "";
        const val1 = if (has_pseudo) val0 else cmCallGlobalElStr2(cctx, "__capsurf_resolveWithCascadeIfNeeded", element, kebab, val0);
        const val = if (!has_pseudo && val1.len > 0) cmCallGlobalElStr1(cctx, "__capsurf_resolveCssVars", element, val1) else val1;

        const side = kebab[7 .. kebab.len - 6];
        const style_prop = std.fmt.allocPrint(alloc, "border-{s}-style", .{side}) catch "";
        const b_style0 = cmGetPropertyValueStr(cctx, target, style_prop) ?? "";
        let b_style = if (has_pseudo) b_style0 else cmCallGlobalElStr2(cctx, "__capsurf_resolveWithCascadeIfNeeded", element, style_prop, b_style0);

        let is_el = false;
        if (cmIsObject(element)) {
            const nt_v = JS_GetPropertyStr(ctx, element, "nodeType");
            defer JS_FreeValue(ctx, nt_v);
            let nt: i32 = 0;
            is_el = JS_ToInt32(ctx, &nt, nt_v) == 0 && nt == 1;
        }

        let cascade = jsUndefined();
        defer JS_FreeValue(ctx, cascade);
        if (is_el && (b_style.len == 0 || std.mem.eql(u8, b_style, "none"))) {
            const cdc_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_collectDocCascadeData");
            defer JS_FreeValue(ctx, cdc_fn);
            if (JS_IsFunction(ctx, cdc_fn)) {
                let c_args: [1]JSValue = [element];
                cascade = JS_Call(ctx, cdc_fn, global_obj, 1, unsafe { @ptrCast(&c_args[0]) });
                if (jsIsException(cascade)) {
                    cmClearException(ctx);
                    cascade = jsUndefined();
                } else {
                    if (win_style := cmFindWinningDeclValue(cctx, element, style_prop, cascade)) {
                        if (win_style.len > 0) b_style = win_style;
                    }
                }
            }
        }
        if (b_style.len > 0) b_style = cmCallGlobalElStr1(cctx, "__capsurf_resolveCssVars", element, b_style);
        const b_style_low = cmToLowerAlloc(alloc, cmTrim(b_style));
        if (b_style_low.len == 0 || std.mem.eql(u8, b_style_low, "none") || std.mem.eql(u8, b_style_low, "hidden")) {
            return jsNewString(ctx, "0px");
        }

        let authored: []const u8 = "";
        if (cmIsObject(element)) {
            const st_obj = JS_GetPropertyStr(ctx, element, "style");
            defer JS_FreeValue(ctx, st_obj);
            if (cmIsObject(st_obj)) {
                authored = cmGetPropertyValueStr(cctx, st_obj, kebab) ?? "";
            }
        }
        if (authored.len == 0 && is_el) {
            if (cmIsNullOrUndef(cascade)) {
                const cdc_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_collectDocCascadeData");
                defer JS_FreeValue(ctx, cdc_fn);
                if (JS_IsFunction(ctx, cdc_fn)) {
                    let c_args: [1]JSValue = [element];
                    cascade = JS_Call(ctx, cdc_fn, global_obj, 1, unsafe { @ptrCast(&c_args[0]) });
                    if (jsIsException(cascade)) {
                        cmClearException(ctx);
                        cascade = jsUndefined();
                    }
                }
            }
            if (!cmIsNullOrUndef(cascade)) {
                if (win_auth := cmFindWinningDeclValue(cctx, element, kebab, cascade)) {
                    if (win_auth.len > 0) authored = win_auth;
                }
            }
        }
        if (authored.len > 0) authored = cmCallGlobalElStr1(cctx, "__capsurf_resolveCssVars", element, authored);
        const auth_low = cmToLowerAlloc(alloc, cmTrim(authored));
        if ((auth_low.len == 0 || std.mem.eql(u8, auth_low, "initial") || std.mem.eql(u8, auth_low, "unset") ||
            std.mem.eql(u8, auth_low, "revert") || std.mem.eql(u8, auth_low, "medium") ||
            cmIsNonZeroBareNumber(auth_low)) &&
            (val.len == 0 || std.mem.eql(u8, val, "0px")))
        {
            return jsNewString(ctx, "3px");
        }
        const auth_is_math = auth_low.len > 0 && (cmStartsWithIgnoreCase(auth_low, "calc(") ||
            cmStartsWithIgnoreCase(auth_low, "min(") ||
            cmStartsWithIgnoreCase(auth_low, "max(") ||
            cmStartsWithIgnoreCase(auth_low, "clamp("));
        if (auth_is_math && !cmHasLengthUnitInExpr(auth_low)) {
            if (val.len == 0 || std.mem.eql(u8, val, "0px")) {
                return jsNewString(ctx, "3px");
            }
            return jsNewString(ctx, val);
        }
        if (auth_is_math)
        {
            const fs_raw = cmGetPropStrAlloc(cctx, receiver, "fontSize") ??
                (cmGetPropertyValueStr(cctx, target, "font-size") ?? "16px");
            let font_px = std.fmt.parseFloat(f64, cmTrim(if (cmEndsWithIgnoreCase(cmTrim(fs_raw), "px")) cmTrim(fs_raw)[0 .. cmTrim(fs_raw).len - 2] else fs_raw)) catch 16.0;
            if (!std.math.isFinite(font_px) || font_px == 0.0) font_px = 16.0;
            let root_px: f64 = 16.0;
            if (cmIsObject(element)) {
                const od = JS_GetPropertyStr(ctx, element, "ownerDocument");
                defer JS_FreeValue(ctx, od);
                if (cmIsObject(od)) {
                    const doc_el = JS_GetPropertyStr(ctx, od, "documentElement");
                    defer JS_FreeValue(ctx, doc_el);
                    if (cmIsObject(doc_el)) {
                        if (cmSameJsValue(doc_el, element)) {
                            root_px = font_px;
                        } else {
                            const gcs_fn = JS_GetPropertyStr(ctx, global_obj, "getComputedStyle");
                            defer JS_FreeValue(ctx, gcs_fn);
                            if (JS_IsFunction(ctx, gcs_fn)) {
                                let g_args: [1]JSValue = [doc_el];
                                const rcs = JS_Call(ctx, gcs_fn, global_obj, 1, unsafe { @ptrCast(&g_args[0]) });
                                if (jsIsException(rcs)) {
                                    cmClearException(ctx);
                                } else {
                                    defer JS_FreeValue(ctx, rcs);
                                    if (rfs := cmGetPropStrAlloc(cctx, rcs, "fontSize")) {
                                        const r_t = cmTrim(rfs);
                                        const r_num = if (cmEndsWithIgnoreCase(r_t, "px")) r_t[0 .. r_t.len - 2] else r_t;
                                        const rp = std.fmt.parseFloat(f64, r_num) catch 16.0;
                                        if (std.math.isFinite(rp) && rp > 0.0) root_px = rp;
                                    }
                                }
                            }
                        }
                    }
                }
            }
            const dims = cmGetViewportDims(ctx, global_obj);
            if (px_val := evalComputedLengthExprPx(alloc, authored, font_px, root_px, dims[0], dims[1])) {
                const clamped = @max(0.0, px_val);
                const out_s = std.fmt.allocPrint(alloc, "{s}px", .{cmFormatFloat6(alloc, clamped)}) catch "0px";
                return jsNewString(ctx, out_s);
            }
        }
        return jsNewString(ctx, if (val.len > 0) val else "0px");
    }

    if (std.mem.startsWith(u8, kebab, "padding-")) {
        const val0 = cmGetPropertyValueStr(cctx, target, kebab) ?? "";
        const val1 = if (has_pseudo) val0 else cmCallGlobalElStr2(cctx, "__capsurf_resolveWithCascadeIfNeeded", element, kebab, val0);
        if (val1.len == 0) {
            const sh = cmGetPropertyValueStr(cctx, target, "padding") ?? "";
            const val2 = if (!has_pseudo && sh.len > 0) cmCallGlobalElStr1(cctx, "__capsurf_resolveCssVars", element, sh) else if (has_pseudo) sh else val1;
            return jsNewString(ctx, val2);
        } else {
            return jsNewString(ctx, if (has_pseudo) val1 else cmCallGlobalElStr1(cctx, "__capsurf_resolveCssVars", element, val1));
        }
    }

    if (std.mem.startsWith(u8, kebab, "margin-")) {
        const val0 = cmGetPropertyValueStr(cctx, target, kebab) ?? "";
        const val1 = if (has_pseudo) val0 else cmCallGlobalElStr2(cctx, "__capsurf_resolveWithCascadeIfNeeded", element, kebab, val0);
        if (val1.len == 0) {
            const sh = cmGetPropertyValueStr(cctx, target, "margin") ?? "";
            const val2 = if (!has_pseudo && sh.len > 0) cmCallGlobalElStr1(cctx, "__capsurf_resolveCssVars", element, sh) else if (has_pseudo) sh else val1;
            return jsNewString(ctx, val2);
        } else {
            return jsNewString(ctx, if (has_pseudo) val1 else cmCallGlobalElStr1(cctx, "__capsurf_resolveCssVars", element, val1));
        }
    }

    if (has_pseudo && !std.mem.startsWith(u8, prop_s, "--")) {
        const pseudo_s = cmJsToStr(cctx, pseudo_val);
        if (cq_val := cmResolveContainerPseudoProp(cctx, element, pseudo_s, kebab)) {
            if (!cmIsColorSkipProp(kebab)) {
                const rc = if (cmNeedsCurColorNorm(cq_val)) cmGetReceiverColor(cctx, receiver) else "";
                return jsNewString(ctx, normalizePropColors(cctx, alloc, kebab, cq_val, rc));
            }
            return jsNewString(ctx, cq_val);
        }
    }

    const prop_z = cmDupeZ(alloc, prop_s);
    const tval = JS_GetPropertyStr(ctx, target, prop_z.ptr);
    if (jsIsException(tval)) {
        cmClearException(ctx);
        return jsUndefined();
    }
    if (tval.tag == JS_TAG_STRING) {
        const vs0 = cmJsToStr(cctx, tval);
        JS_FreeValue(ctx, tval);
        const vs1 = if (has_pseudo) vs0 else cmCallGlobalElStr2(cctx, "__capsurf_resolveWithCascadeIfNeeded", element, kebab, vs0);
        let vs2 = if (!has_pseudo && !std.mem.startsWith(u8, prop_s, "--"))
            cmCallGlobalElStr1(cctx, "__capsurf_resolveCssVars", element, vs1)
        else
            vs1;
        if (!std.mem.startsWith(u8, prop_s, "--") && (cmHasAnchorFnCall(vs1) || cmHasAnchorFnCall(vs2))) {
            vs2 = vs0;
        }
        if (!std.mem.startsWith(u8, prop_s, "--") && !cmIsColorSkipProp(kebab)) {
            const rc = if (cmNeedsCurColorNorm(vs2)) cmGetReceiverColor(cctx, receiver) else "";
            const norm = normalizePropColors(cctx, alloc, kebab, vs2, rc);
            return jsNewString(ctx, cmPostProcessComputedProp(alloc, kebab, norm));
        }
        return jsNewString(ctx, cmPostProcessComputedProp(alloc, kebab, vs2));
    }
    return tval;
}

@c fn qjs_computed_proxy_has(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
): JSValue {
    * = this_val;
    if (argc < 2) return jsBool(false);
    const target = unsafe { argv[0] };
    const prop = unsafe { argv[1] };

    const atom = JS_ValueToAtom(ctx, prop);
    const cur = JS_GetProperty(ctx, target, atom);
    JS_FreeAtom(ctx, atom);
    const in_target = cur.tag != JS_TAG_UNDEFINED;
    JS_FreeValue(ctx, cur);
    if (in_target) return jsBool(true);

    if (prop.tag == JS_TAG_STRING) {
        let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
        defer arena.deinit();
        const alloc = arena.allocator();
        const global_obj = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global_obj);
        const cctx = CmCtx{ ctx: ctx, global_obj: global_obj, alloc: alloc };
        const prop_s = cmJsToStr(cctx, prop);
        const k = cmCssPropCamelToKebab(alloc, prop_s);
        if (std.mem.eql(u8, k, "border") || std.mem.eql(u8, k, "border-top") ||
            std.mem.eql(u8, k, "border-right") || std.mem.eql(u8, k, "border-bottom") ||
            std.mem.eql(u8, k, "border-left") || std.mem.eql(u8, k, "font") ||
            std.mem.eql(u8, k, "margin") || std.mem.eql(u8, k, "padding") ||
            std.mem.eql(u8, k, "background") || std.mem.eql(u8, k, "outline"))
        {
            return jsBool(true);
        }
        const sh_map = JS_GetPropertyStr(ctx, global_obj, "__capsurf_shorthandLonghands");
        defer JS_FreeValue(ctx, sh_map);
        if (cmIsObject(sh_map)) {
            const kz = cmDupeZ(alloc, k);
            const entry = JS_GetPropertyStr(ctx, sh_map, kz.ptr);
            const has_k = entry.tag != JS_TAG_UNDEFINED;
            JS_FreeValue(ctx, entry);
            if (has_k) return jsBool(true);
        }
    }
    return jsBool(false);
}

fn wrapComputedStyleDecl(
    ctx: *JSContext,
    global_obj: JSValue,
    decl: JSValue,
    element: JSValue,
    pseudo_elt: JSValue,
): JSValue {
    if (!cmIsObject(decl)) return JS_DupValue(ctx, decl);

    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const cctx = CmCtx{ ctx: ctx, global_obj: global_obj, alloc: alloc };

    const pseudo_s = cmTrim(cmJsToStr(cctx, pseudo_elt));
    const has_pseudo = pseudo_s.len > 0;
    let pseudo_norm: []const u8 = "";
    if (has_pseudo) {
        let p_low = cmToLowerAlloc(alloc, pseudo_s);
        if (std.mem.startsWith(u8, p_low, ":") && !std.mem.startsWith(u8, p_low, "::")) {
            p_low = std.fmt.allocPrint(alloc, ":{s}", .{p_low}) catch p_low;
        }
        pseudo_norm = p_low;
    }
    const pseudo_val = if (has_pseudo) jsNewString(ctx, pseudo_norm) else jsNull();
    defer JS_FreeValue(ctx, pseudo_val);
    let ov_obj = jsNull();
    if (!has_pseudo) {
        if (ov_map := getDynamicLinkOverrides(cctx, element)) {
            ov_obj = cmMapToOverridesObj(ctx, alloc, ov_map);
        }
    }
    defer JS_FreeValue(ctx, ov_obj);

    const proxy_ctor = JS_GetPropertyStr(ctx, global_obj, "Proxy");
    defer JS_FreeValue(ctx, proxy_ctor);
    if (!JS_IsFunction(ctx, proxy_ctor)) return JS_DupValue(ctx, decl);

    const handler = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, handler);

    let trap_data: [5]JSValue = [decl, element, ov_obj, jsBool(has_pseudo), pseudo_val];
    const get_trap = JS_NewCFunctionData2(ctx, qjs_computed_proxy_get, "get", 3, 0, 5, unsafe { @ptrCast(&trap_data[0]) });
    const has_trap = JS_NewCFunction2(ctx, qjs_computed_proxy_has, "has", 2, JS_CFUNC_generic, 0);
    * = JS_SetPropertyStr(ctx, handler, "get", get_trap);
    * = JS_SetPropertyStr(ctx, handler, "has", has_trap);

    let p_args: [2]JSValue = [decl, handler];
    const proxied = JS_CallConstructor(ctx, proxy_ctor, 2, unsafe { @ptrCast(&p_args[0]) });
    if (jsIsException(proxied)) {
        cmClearException(ctx);
        return JS_DupValue(ctx, decl);
    }
    return proxied;
}

// =========================================================================
// 11. enhancedGetComputedStyle & installGetComputedStyle
// =========================================================================

@c fn qjs_enhanced_get_computed_style(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const state = unsafe { func_data[0] };
    const captured = JS_GetPropertyStr(ctx, state, "captured");
    defer JS_FreeValue(ctx, captured);
    if (!JS_IsFunction(ctx, captured)) {
        const te = JS_Eval(ctx, "new TypeError('getComputedStyle is not initialized')", 48, "<gcs>", 0);
        return JS_Throw(ctx, te);
    }

    const element = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const pseudo_elt = if (argc >= 2) unsafe { argv[1] } else jsUndefined();

    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);

    if (cmIsObject(element)) {
        const nt_v = JS_GetPropertyStr(ctx, element, "nodeType");
        let nt: i32 = 0;
        const is_el = JS_ToInt32(ctx, &nt, nt_v) == 0 && nt == 1;
        JS_FreeValue(ctx, nt_v);
        if (is_el) {
            const sync_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_syncAtProperties");
            defer JS_FreeValue(ctx, sync_fn);
            if (JS_IsFunction(ctx, sync_fn)) {
                const od = JS_GetPropertyStr(ctx, element, "ownerDocument");
                defer JS_FreeValue(ctx, od);
                let s_args: [1]JSValue = [od];
                const sr = JS_Call(ctx, sync_fn, global_obj, 1, unsafe { @ptrCast(&s_args[0]) });
                if (jsIsException(sr)) cmClearException(ctx) else JS_FreeValue(ctx, sr);
            }
        }
    }

    let c_args: [2]JSValue = [element, pseudo_elt];
    const raw = JS_Call(ctx, captured, this_val, 2, unsafe { @ptrCast(&c_args[0]) });
    if (jsIsException(raw)) return raw;
    defer JS_FreeValue(ctx, raw);
    return wrapComputedStyleDecl(ctx, global_obj, raw, element, pseudo_elt);
}

@c fn qjs_gcs_dispatch(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const state = unsafe { func_data[0] };
    const enhanced = unsafe { func_data[1] };
    let has_pseudo = false;
    if (argc >= 2) {
        const pval = unsafe { argv[1] };
        if (pval.tag != JS_TAG_NULL && pval.tag != JS_TAG_UNDEFINED) {
            let plen: usize = 0;
            const p_ptr = JS_ToCStringLen2(ctx, &plen, pval, 0);
            if (p_ptr != null) {
                const p_slice = unsafe { p_ptr.?[0..plen] };
                has_pseudo = cmTrim(p_slice).len > 0;
                JS_FreeCString(ctx, p_ptr);
            }
        }
    }
    if (has_pseudo) {
        return JS_Call(ctx, enhanced, this_val, argc, argv);
    }
    const ov = JS_GetPropertyStr(ctx, state, "override");
    defer JS_FreeValue(ctx, ov);
    if (JS_IsFunction(ctx, ov)) {
        return JS_Call(ctx, ov, this_val, argc, argv);
    }
    return JS_Call(ctx, enhanced, this_val, argc, argv);
}

@c fn qjs_gcs_getter(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const state = unsafe { func_data[0] };
    const enhanced = unsafe { func_data[1] };
    const dispatch = unsafe { func_data[2] };

    const ov = JS_GetPropertyStr(ctx, state, "override");
    const has_ov = ov.tag != JS_TAG_NULL && ov.tag != JS_TAG_UNDEFINED;
    JS_FreeValue(ctx, ov);
    if (has_ov) return JS_DupValue(ctx, dispatch);

    const cap = JS_GetPropertyStr(ctx, state, "captured");
    const has_cap = cap.tag != JS_TAG_NULL && cap.tag != JS_TAG_UNDEFINED;
    JS_FreeValue(ctx, cap);
    if (has_cap) return JS_DupValue(ctx, enhanced);
    return jsUndefined();
}

@c fn qjs_gcs_setter(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    if (argc < 1) return jsUndefined();
    const fn_val = unsafe { argv[0] };
    const state = unsafe { func_data[0] };
    const enhanced = unsafe { func_data[1] };
    const dispatch = unsafe { func_data[2] };

    if (cmSameJsValue(fn_val, enhanced) || cmSameJsValue(fn_val, dispatch)) return jsUndefined();
    const cap = JS_GetPropertyStr(ctx, state, "captured");
    defer JS_FreeValue(ctx, cap);
    if (cmSameJsValue(fn_val, cap)) return jsUndefined();

    if ((cap.tag == JS_TAG_NULL || cap.tag == JS_TAG_UNDEFINED) && JS_IsFunction(ctx, fn_val)) {
        * = JS_SetPropertyStr(ctx, state, "captured", JS_DupValue(ctx, fn_val));
    } else {
        * = JS_SetPropertyStr(ctx, state, "override", JS_DupValue(ctx, fn_val));
    }
    return jsUndefined();
}

@c fn qjs_installGetComputedStyle(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    if (argc < 1) return jsUndefined();
    const target_obj = unsafe { argv[0] };
    if (!cmIsObject(target_obj)) return jsUndefined();

    const state = unsafe { func_data[0] };
    const enhanced = unsafe { func_data[1] };
    const dispatch = unsafe { func_data[2] };
    const atom = JS_NewAtom(ctx, "getComputedStyle");
    defer JS_FreeAtom(ctx, atom);

    const existing = JS_GetProperty(ctx, target_obj, atom);
    if (JS_IsFunction(ctx, existing) && !cmSameJsValue(existing, enhanced) && !cmSameJsValue(existing, dispatch)) {
        const cap = JS_GetPropertyStr(ctx, state, "captured");
        const has_cap = cap.tag != JS_TAG_NULL && cap.tag != JS_TAG_UNDEFINED;
        JS_FreeValue(ctx, cap);
        if (!has_cap) {
            * = JS_SetPropertyStr(ctx, state, "captured", JS_DupValue(ctx, existing));
        }
    }
    JS_FreeValue(ctx, existing);

    let data: [3]JSValue = [state, enhanced, dispatch];
    const getter = JS_NewCFunctionData2(ctx, qjs_gcs_getter, "get", 0, 0, 3, unsafe { @ptrCast(&data[0]) });
    const setter = JS_NewCFunctionData2(ctx, qjs_gcs_setter, "set", 1, 0, 3, unsafe { @ptrCast(&data[0]) });
    * = JS_DefinePropertyGetSet(ctx, target_obj, atom, getter, setter, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    return jsUndefined();
}

// =========================================================================
// 12. Registration Entrypoint
// =========================================================================

pub fn registerCssomComputedHelpers(ctx: *JSContext, global: JSValue) {
    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };
    * = rt;

    defineMethod(ctx, global, "__capsurf_getPseudoHitRect", qjs_getPseudoHitRect, 2);

    const state = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, state);
    * = JS_SetPropertyStr(ctx, state, "captured", jsNull());
    * = JS_SetPropertyStr(ctx, state, "override", jsNull());

    let e_data: [1]JSValue = [state];
    const enhanced_fn = JS_NewCFunctionData2(ctx, qjs_enhanced_get_computed_style, "getComputedStyle", 2, 0, 1, unsafe { @ptrCast(&e_data[0]) });
    defer JS_FreeValue(ctx, enhanced_fn);

    let d_data: [2]JSValue = [state, enhanced_fn];
    const dispatch_fn = JS_NewCFunctionData2(ctx, qjs_gcs_dispatch, "getComputedStyle", 2, 0, 2, unsafe { @ptrCast(&d_data[0]) });
    defer JS_FreeValue(ctx, dispatch_fn);

    const mark_fn = JS_GetPropertyStr(ctx, global, "markNative");
    defer JS_FreeValue(ctx, mark_fn);
    if (JS_IsFunction(ctx, mark_fn)) {
        const j_name = jsNewString(ctx, "getComputedStyle");
        defer JS_FreeValue(ctx, j_name);
        let m_args: [2]JSValue = [enhanced_fn, j_name];
        const mr = JS_Call(ctx, mark_fn, global, 2, unsafe { @ptrCast(&m_args[0]) });
        if (jsIsException(mr)) cmClearException(ctx) else JS_FreeValue(ctx, mr);
        let m_args2: [2]JSValue = [dispatch_fn, j_name];
        const mr2 = JS_Call(ctx, mark_fn, global, 2, unsafe { @ptrCast(&m_args2[0]) });
        if (jsIsException(mr2)) cmClearException(ctx) else JS_FreeValue(ctx, mr2);
    }

    * = JS_SetPropertyStr(ctx, global, "__capsurf_enhancedGetComputedStyle", JS_DupValue(ctx, enhanced_fn));

    let i_data: [3]JSValue = [state, enhanced_fn, dispatch_fn];
    const install_fn = JS_NewCFunctionData2(ctx, qjs_installGetComputedStyle, "__capsurf_installGetComputedStyle", 1, 0, 3, unsafe { @ptrCast(&i_data[0]) });
    * = JS_SetPropertyStr(ctx, global, "__capsurf_installGetComputedStyle", install_fn);
    defineMethod(ctx, global, "__capsurf_install_cssom_typed_tail", qjs_install_cssom_typed_tail, 0);
}

// ============================================================================
// CSSStyleValue / CSSUnitValue / CSSUnparsedValue & Element.prototype.computedStyleMap
// ============================================================================

@c fn qjs_css_style_value_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = new_target; * = argc; * = argv;
    return jsUndefined();
}

@c fn qjs_css_style_value_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    return jsNewString(ctx, "");
}

@c fn qjs_css_unit_value_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    const obj = JS_NewObject(ctx);
    const ctor = unsafe { JS_GetPropertyStr(ctx, JS_GetGlobalObject(ctx), "CSSUnitValue") };
    const proto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
    if (cmIsObject(proto)) * = JS_SetPrototype(ctx, obj, proto);
    JS_FreeValue(ctx, proto);
    JS_FreeValue(ctx, ctor);
    let num_v: f64 = 0.0;
    if (argc >= 1) * = JS_ToFloat64(ctx, &num_v, unsafe { argv[0] });
    * = JS_SetPropertyStr(ctx, obj, "value", jsFloat(num_v));
    if (argc >= 2 && !cmIsNullOrUndef(unsafe { argv[1] }) && JS_ToBool(ctx, unsafe { argv[1] }) != 0) {
        let len: usize = 0;
        const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[1] }, 0);
        if (ptr != null) {
            * = JS_SetPropertyStr(ctx, obj, "unit", jsNewString(ctx, unsafe { ptr.?[0..len] }));
            JS_FreeCString(ctx, ptr);
        } else {
            * = JS_SetPropertyStr(ctx, obj, "unit", jsNewString(ctx, "number"));
        }
    } else {
        * = JS_SetPropertyStr(ctx, obj, "unit", jsNewString(ctx, "number"));
    }
    return obj;
}

@c fn qjs_css_unit_value_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const alloc = std.heap.c_allocator;
    const v_val = JS_GetPropertyStr(ctx, this_val, "value");
    let v_len: usize = 0;
    const v_ptr = JS_ToCStringLen2(ctx, &v_len, v_val, 0);
    const v_s = if (v_ptr != null) unsafe { v_ptr.?[0..v_len] } else "";
    const u_val = JS_GetPropertyStr(ctx, this_val, "unit");
    let u_len: usize = 0;
    const u_ptr = JS_ToCStringLen2(ctx, &u_len, u_val, 0);
    const u_s = if (u_ptr != null) unsafe { u_ptr.?[0..u_len] } else "";
    let out = OwnedBytes.init(alloc);
    if (std.mem.eql(u8, u_s, "number")) {
        out.appendSlice(v_s) catch {};
    } else if (std.mem.eql(u8, u_s, "percent")) {
        out.appendFmt("{s}%", .{v_s}) catch {};
    } else {
        out.appendFmt("{s}{s}", .{ v_s, u_s }) catch {};
    }
    if (v_ptr != null) JS_FreeCString(ctx, v_ptr);
    if (u_ptr != null) JS_FreeCString(ctx, u_ptr);
    JS_FreeValue(ctx, v_val);
    JS_FreeValue(ctx, u_val);
    return jsNewString(ctx, out.asSlice());
}

@c fn qjs_css_unparsed_value_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let arr = JS_NewArray(ctx);
    if (argc >= 1 && JS_IsArray(unsafe { argv[0] })) {
        const sl_fn = JS_GetPropertyStr(ctx, unsafe { argv[0] }, "slice");
        if (JS_IsFunction(ctx, sl_fn)) {
            const sl = JS_Call(ctx, sl_fn, unsafe { argv[0] }, 0, cmDummyPtr());
            if (!jsIsException(sl)) {
                JS_FreeValue(ctx, arr);
                arr = sl;
            } else {
                cmClearException(ctx);
            }
        }
        JS_FreeValue(ctx, sl_fn);
    }
    const ctor = JS_GetPropertyStr(ctx, g, "CSSUnparsedValue");
    const proto = JS_GetPropertyStr(ctx, ctor, "prototype");
    if (cmIsObject(proto)) * = JS_SetPrototype(ctx, arr, proto);
    JS_FreeValue(ctx, proto);
    JS_FreeValue(ctx, ctor);
    return arr;
}

@c fn qjs_css_unparsed_value_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const join_fn = JS_GetPropertyStr(ctx, this_val, "join");
    defer JS_FreeValue(ctx, join_fn);
    if (JS_IsFunction(ctx, join_fn)) {
        let jargs: [1]JSValue = [jsNewString(ctx, "")];
        const r = JS_Call(ctx, join_fn, this_val, 1, unsafe { @ptrCast(&jargs[0]) });
        JS_FreeValue(ctx, jargs[0]);
        return r;
    }
    return jsNewString(ctx, "");
}

@c fn qjs_csm_fallback_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    return JS_DupValue(ctx, unsafe { func_data[0] });
}

fn cmSplitNumberUnit(s: []const u8): struct { num: f64, unit: []const u8 }? {
    if (s.len == 0) return null;
    let i: usize = 0;
    if (s[i] == '+' || s[i] == '-') i += 1;
    let has_digit = false;
    while (i < s.len && std.ascii.isDigit(s[i])) : (i += 1) has_digit = true;
    if (i < s.len && s[i] == '.') {
        i += 1;
        while (i < s.len && std.ascii.isDigit(s[i])) : (i += 1) has_digit = true;
    }
    if (!has_digit) return null;
    if (i < s.len && (s[i] == 'e' || s[i] == 'E')) {
        let ei = i + 1;
        if (ei < s.len && (s[ei] == '+' || s[ei] == '-')) ei += 1;
        let exp_d = false;
        while (ei < s.len && std.ascii.isDigit(s[ei])) : (ei += 1) exp_d = true;
        if (exp_d) i = ei;
    }
    const num = std.fmt.parseFloat(f64, s[0..i]) catch return null;
    const unit = s[i..];
    if (unit.len == 0) return .{ .num = num, .unit = "number" };
    if (std.mem.eql(u8, unit, "%")) return .{ .num = num, .unit = "percent" };
    const valid_units: [24][]const u8 = [
        "px", "em", "rem", "ex", "ch", "vw", "vh", "vmin", "vmax",
        "cm", "mm", "q", "in", "pt", "pc", "deg", "rad", "grad",
        "turn", "s", "ms", "dppx", "dpi", "dpcm",
    ];
    for (vu of valid_units) {
        if (std.ascii.eqlIgnoreCase(unit, vu)) return .{ .num = num, .unit = vu };
    }
    return null;
}

@c fn qjs_csm_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const el = unsafe { func_data[0] };
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const alloc = std.heap.c_allocator;
    let pname_ob = OwnedBytes.init(alloc);
    if (argc >= 1 && !cmIsNullOrUndef(unsafe { argv[0] })) {
        let l: usize = 0;
        const p = JS_ToCStringLen2(ctx, &l, unsafe { argv[0] }, 0);
        if (p != null) {
            defer JS_FreeCString(ctx, p);
            pname_ob.appendSlice(unsafe { p.?[0..l] }) catch {};
        }
    }
    const pname = pname_ob.asSlice();

    if (cmIsObject(el)) {
        const sync_fn = JS_GetPropertyStr(ctx, g, "__capsurf_syncAtProperties");
        if (JS_IsFunction(ctx, sync_fn)) {
            let sargs: [1]JSValue = [JS_GetPropertyStr(ctx, el, "ownerDocument")];
            const sr = JS_Call(ctx, sync_fn, g, 1, unsafe { @ptrCast(&sargs[0]) });
            if (jsIsException(sr)) cmClearException(ctx) else JS_FreeValue(ctx, sr);
            JS_FreeValue(ctx, sargs[0]);
        }
        JS_FreeValue(ctx, sync_fn);
    }

    let v_str_ob = OwnedBytes.init(alloc);
    const gcs = JS_GetPropertyStr(ctx, g, "getComputedStyle");
    if (JS_IsFunction(ctx, gcs)) {
        let gargs: [1]JSValue = [el];
        const cs = JS_Call(ctx, gcs, g, 1, unsafe { @ptrCast(&gargs[0]) });
        if (!jsIsException(cs) && cmIsObject(cs)) {
            const gpv = JS_GetPropertyStr(ctx, cs, "getPropertyValue");
            if (JS_IsFunction(ctx, gpv)) {
                let pargs: [1]JSValue = [jsNewString(ctx, pname)];
                const pv = JS_Call(ctx, gpv, cs, 1, unsafe { @ptrCast(&pargs[0]) });
                JS_FreeValue(ctx, pargs[0]);
                if (!jsIsException(pv) && !cmIsNullOrUndef(pv)) {
                    let vl: usize = 0;
                    const vp = JS_ToCStringLen2(ctx, &vl, pv, 0);
                    if (vp != null) {
                        v_str_ob.clear();
                        v_str_ob.appendSlice(cmTrim(unsafe { vp.?[0..vl] })) catch {};
                        JS_FreeCString(ctx, vp);
                    }
                    JS_FreeValue(ctx, pv);
                } else if (jsIsException(pv)) cmClearException(ctx);
            }
            JS_FreeValue(ctx, gpv);
        } else if (jsIsException(cs)) cmClearException(ctx);
        JS_FreeValue(ctx, cs);
    }
    JS_FreeValue(ctx, gcs);

    const v_str = v_str_ob.asSlice();
    if (std.mem.startsWith(u8, pname, "--")) {
        let syn_ob = OwnedBytes.fromSlice(alloc, "*") catch return jsUndefined();
        const reg_map = JS_GetPropertyStr(ctx, g, "__capsurf_registeredProperties");
        let reg = jsUndefined();
        if (cmIsObject(reg_map)) {
            const get_fn = JS_GetPropertyStr(ctx, reg_map, "get");
            if (JS_IsFunction(ctx, get_fn)) {
                let rargs: [1]JSValue = [jsNewString(ctx, pname)];
                reg = JS_Call(ctx, get_fn, reg_map, 1, unsafe { @ptrCast(&rargs[0]) });
                JS_FreeValue(ctx, rargs[0]);
            }
            JS_FreeValue(ctx, get_fn);
        }
        JS_FreeValue(ctx, reg_map);
        if (cmIsNullOrUndef(reg)) {
            JS_FreeValue(ctx, reg);
            const at_map = JS_GetPropertyStr(ctx, g, "__capsurf_atProperties");
            if (cmIsObject(at_map)) {
                const get_fn = JS_GetPropertyStr(ctx, at_map, "get");
                if (JS_IsFunction(ctx, get_fn)) {
                    let rargs: [1]JSValue = [jsNewString(ctx, pname)];
                    reg = JS_Call(ctx, get_fn, at_map, 1, unsafe { @ptrCast(&rargs[0]) });
                    JS_FreeValue(ctx, rargs[0]);
                }
                JS_FreeValue(ctx, get_fn);
            }
            JS_FreeValue(ctx, at_map);
        }
        if (cmIsObject(reg)) {
            const sv = JS_GetPropertyStr(ctx, reg, "syntax");
            if (!cmIsNullOrUndef(sv)) {
                let sl: usize = 0;
                const sp = JS_ToCStringLen2(ctx, &sl, sv, 0);
                if (sp != null) {
                    const tr = cmTrim(unsafe { sp.?[0..sl] });
                    if (tr.len > 0) {
                        syn_ob.clear();
                        syn_ob.appendSlice(tr) catch {};
                    }
                    JS_FreeCString(ctx, sp);
                }
            }
            JS_FreeValue(ctx, sv);
        }
        JS_FreeValue(ctx, reg);

        const unit_ctor = JS_GetPropertyStr(ctx, g, "CSSUnitValue");
        defer JS_FreeValue(ctx, unit_ctor);
        const syn_str = syn_ob.asSlice();
        if (!std.mem.eql(u8, syn_str, "*") && v_str.len > 0 && JS_IsFunction(ctx, unit_ctor)) {
            if (parsed := cmSplitNumberUnit(v_str)) {
                let uargs: [2]JSValue = [jsFloat(parsed.num), jsNewString(ctx, parsed.unit)];
                const r = JS_CallConstructor(ctx, unit_ctor, 2, unsafe { @ptrCast(&uargs[0]) });
                JS_FreeValue(ctx, uargs[1]);
                return r;
            }
        }
        const unp_ctor = JS_GetPropertyStr(ctx, g, "CSSUnparsedValue");
        defer JS_FreeValue(ctx, unp_ctor);
        if (JS_IsFunction(ctx, unp_ctor)) {
            const arr = JS_NewArray(ctx);
            if (v_str.len > 0) * = JS_SetPropertyUint32(ctx, arr, 0, jsNewString(ctx, v_str));
            let uargs: [1]JSValue = [arr];
            const r = JS_CallConstructor(ctx, unp_ctor, 1, unsafe { @ptrCast(&uargs[0]) });
            JS_FreeValue(ctx, arr);
            return r;
        }
    }

    const fb = JS_NewObject(ctx);
    let fdata: [1]JSValue = [jsNewString(ctx, v_str)];
    const ts_fn = JS_NewCFunctionData2(ctx, qjs_csm_fallback_to_string, "toString", 0, 0, 1, unsafe { @ptrCast(&fdata[0]) });
    JS_FreeValue(ctx, fdata[0]);
    * = JS_SetPropertyStr(ctx, fb, "toString", ts_fn);
    return fb;
}

@c fn qjs_csm_has(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const el = unsafe { func_data[0] };
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const gcs = JS_GetPropertyStr(ctx, g, "getComputedStyle");
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return jsBool(false);
    let gargs: [1]JSValue = [el];
    const cs = JS_Call(ctx, gcs, g, 1, unsafe { @ptrCast(&gargs[0]) });
    if (jsIsException(cs)) {
        cmClearException(ctx);
        return jsBool(false);
    }
    defer JS_FreeValue(ctx, cs);
    if (!cmIsObject(cs)) return jsBool(false);
    const gpv = JS_GetPropertyStr(ctx, cs, "getPropertyValue");
    defer JS_FreeValue(ctx, gpv);
    if (!JS_IsFunction(ctx, gpv)) return jsBool(false);
    let pargs: [1]JSValue = [if (argc >= 1) unsafe { argv[0] } else jsUndefined()];
    const pv = JS_Call(ctx, gpv, cs, 1, unsafe { @ptrCast(&pargs[0]) });
    if (jsIsException(pv)) {
        cmClearException(ctx);
        return jsBool(false);
    }
    const ok = JS_ToBool(ctx, pv) != 0;
    JS_FreeValue(ctx, pv);
    return jsBool(ok);
}

@c fn qjs_el_computed_style_map(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const obj = JS_NewObject(ctx);
    let fdata: [1]JSValue = [this_val];
    const get_fn = JS_NewCFunctionData2(ctx, qjs_csm_get, "get", 1, 0, 1, unsafe { @ptrCast(&fdata[0]) });
    const has_fn = JS_NewCFunctionData2(ctx, qjs_csm_has, "has", 1, 0, 1, unsafe { @ptrCast(&fdata[0]) });
    * = JS_SetPropertyStr(ctx, obj, "get", get_fn);
    * = JS_SetPropertyStr(ctx, obj, "has", has_fn);
    return obj;
}

@c fn qjs_install_cssom_typed_tail(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    const cur_csv = JS_GetPropertyStr(ctx, g, "CSSStyleValue");
    const need_csv = !JS_IsFunction(ctx, cur_csv);
    JS_FreeValue(ctx, cur_csv);
    if (need_csv) {
        const csv_proto = JS_NewObject(ctx);
        defineMethod(ctx, csv_proto, "toString", qjs_css_style_value_to_string, 0);
        const csv_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_style_value_ctor, "CSSStyleValue", 0, JS_CFUNC_constructor, 0) };
        * = JS_SetConstructor(ctx, csv_ctor, csv_proto);

        const cuv_proto = JS_NewObject(ctx);
        * = JS_SetPrototype(ctx, cuv_proto, csv_proto);
        defineMethod(ctx, cuv_proto, "toString", qjs_css_unit_value_to_string, 0);
        const cuv_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_unit_value_ctor, "CSSUnitValue", 2, JS_CFUNC_constructor, 0) };
        * = JS_SetConstructor(ctx, cuv_ctor, cuv_proto);

        const arr_ctor = JS_GetPropertyStr(ctx, g, "Array");
        const arr_proto = JS_GetPropertyStr(ctx, arr_ctor, "prototype");
        const cuvp_proto = JS_NewObject(ctx);
        if (cmIsObject(arr_proto)) * = JS_SetPrototype(ctx, cuvp_proto, arr_proto);
        JS_FreeValue(ctx, arr_proto);
        JS_FreeValue(ctx, arr_ctor);
        defineMethod(ctx, cuvp_proto, "toString", qjs_css_unparsed_value_to_string, 0);
        const cuvp_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_unparsed_value_ctor, "CSSUnparsedValue", 1, JS_CFUNC_constructor, 0) };
        * = JS_SetConstructor(ctx, cuvp_ctor, cuvp_proto);

        unsafe { * = JS_DefinePropertyValueStr(ctx, g, "CSSStyleValue", JS_DupValue(ctx, csv_ctor), JS_PROP_C_W_E); }
        unsafe { * = JS_DefinePropertyValueStr(ctx, g, "CSSUnitValue", JS_DupValue(ctx, cuv_ctor), JS_PROP_C_W_E); }
        unsafe { * = JS_DefinePropertyValueStr(ctx, g, "CSSUnparsedValue", JS_DupValue(ctx, cuvp_ctor), JS_PROP_C_W_E); }
        const win = JS_GetPropertyStr(ctx, g, "window");
        if (cmIsObject(win)) {
            unsafe { * = JS_DefinePropertyValueStr(ctx, win, "CSSStyleValue", JS_DupValue(ctx, csv_ctor), JS_PROP_C_W_E); }
            unsafe { * = JS_DefinePropertyValueStr(ctx, win, "CSSUnitValue", JS_DupValue(ctx, cuv_ctor), JS_PROP_C_W_E); }
            unsafe { * = JS_DefinePropertyValueStr(ctx, win, "CSSUnparsedValue", JS_DupValue(ctx, cuvp_ctor), JS_PROP_C_W_E); }
        }
        JS_FreeValue(ctx, win);
        JS_FreeValue(ctx, csv_ctor);
        JS_FreeValue(ctx, csv_proto);
        JS_FreeValue(ctx, cuv_ctor);
        JS_FreeValue(ctx, cuv_proto);
        JS_FreeValue(ctx, cuvp_ctor);
        JS_FreeValue(ctx, cuvp_proto);
    }

    const el_ctor = JS_GetPropertyStr(ctx, g, "Element");
    defer JS_FreeValue(ctx, el_ctor);
    const el_proto = JS_GetPropertyStr(ctx, el_ctor, "prototype");
    defer JS_FreeValue(ctx, el_proto);
    if (cmIsObject(el_proto)) {
        defineMethod(ctx, el_proto, "computedStyleMap", qjs_el_computed_style_map, 0);
    }
    return jsUndefined();
}
