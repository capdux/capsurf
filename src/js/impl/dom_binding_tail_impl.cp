// src/js/impl/dom_binding_tail_impl.cp
// Native CP implementation for dom_binding.cp tail scripts:
// 1. Remote Objects / CDP Eval Helpers
// 2. getComputedStyle Proxy & DOM/CSS Patches
// 3. UA Widgets & Attribute Hooks

import { webidlBindReceiverRealmProto } from "./realm_proto_impl.cp";
import { webidlDefineGetterSetter, webidlThrowTypeError } from "../webidl_runtime.cp";
import { htmlReflectRequireLocalBrand, htmlReflectGetStr, htmlReflectSetStr } from "./html_reflect_impl.cp";

import {
    JSContext,
    JSValue,
    JSPropertyEnum,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_BOOL,
    JS_TAG_NULL,
    JS_TAG_UNDEFINED,
    JS_TAG_FLOAT64,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetProperty,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_FreeAtom,
    JS_AtomToCStringLen,
    JS_ValueToAtom,
    JS_NewObject,
    JS_NewArray,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_Call,
    JS_CallConstructor,
    JS_Eval,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToFloat64,
    JS_ToInt32,
    JS_FreeValue,
    JS_DupValue,
    JS_GetException,
    JS_Throw,
    JS_NewError,
    JS_IsArray,
    JS_IsFunction,
    JS_IsPromise,
    JS_GetUint8Array,
    JS_GetArrayBuffer,
    JS_NewUint8ArrayCopy,
    JS_PROP_CONFIGURABLE,
    JS_PROP_C_W_E,
    jsInt,
    jsFloat,
    jsBool,
    jsToBool,
    jsNewString,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
} from "../qjs_engine.cp";

import {
    webidlThrowTypeError,
} from "../webidl_runtime.cp";

import { OwnedBytes, ManagedVec } from "cap:col";

@c {
    "quickjs.h",
    fn JS_NewProxy(ctx: *JSContext, target: JSValue, handler: JSValue): JSValue;
    fn JS_GetOwnPropertyNames(ctx: *JSContext, ptab: *([*]JSPropertyEnum!?), plen: *u32, obj: JSValue, flags: i32): i32;
    fn JS_FreePropertyEnum(ctx: *JSContext, tab: [*]JSPropertyEnum!?, len: u32);
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
    fn JS_IsInstanceOf(ctx: *JSContext, val: JSValue, obj: JSValue): i32;
    fn JS_IsDate(v: JSValue): bool;
    fn JS_IsRegExp(val: JSValue): bool;
    fn JS_IsMap(val: JSValue): bool;
    fn JS_IsSet(val: JSValue): bool;
    fn JS_IsError(val: JSValue): bool;
    fn JS_IsArrayBuffer(obj: JSValue): bool;
    fn JS_IsDataView(val: JSValue): bool;
    fn JS_SetProperty(ctx: *JSContext, this_obj: JSValue, prop: u32, val: JSValue): i32;
}

const DTL_TAG_BIG_INT: i64 = -9;
const DTL_TAG_SYMBOL: i64 = -8;
const DTL_TAG_SHORT_BIG_INT: i64 = 7;
const DTL_GPN_STRING_ENUM: i32 = 17; // JS_GPN_STRING_MASK (1) | JS_GPN_ENUM_ONLY (16)

let dtl_empty_u8_arr: [0]u8 = [];

fn dtlEmptyU8(): []u8 {
    return dtl_empty_u8_arr[0..0];
}

// ============================================================================
// Common Helpers
// ============================================================================

fn dtlGetArg(argc: i32, argv: [*]const JSValue!, idx: i32): JSValue {
    if (idx < argc) return unsafe { argv[idx]; }
    return jsUndefined();
}

let dtl_dummy_argv: [1]JSValue = undefined;

fn dtlIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT && !jsIsNull(v);
}

fn dtlIsNum(v: JSValue): bool {
    return v.tag == JS_TAG_INT || v.tag == JS_TAG_FLOAT64;
}

fn dtlIsBigInt(v: JSValue): bool {
    return v.tag == DTL_TAG_BIG_INT || v.tag == DTL_TAG_SHORT_BIG_INT;
}

fn dtlIsSymbol(v: JSValue): bool {
    return v.tag == DTL_TAG_SYMBOL;
}

fn dtlIsStr(v: JSValue): bool {
    return v.tag == JS_TAG_STRING;
}

fn dtlSameVal(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    return unsafe { a.u.uint64 == b.u.uint64; }
}

fn dtlClearExc(ctx: *JSContext) {
    const ex = JS_GetException(ctx);
    JS_FreeValue(ctx, ex);
}

fn dtlThrowError(ctx: *JSContext, msg: []const u8): JSValue {
    const err_obj = JS_NewError(ctx);
    if (!jsIsException(err_obj)) {
        * = JS_SetPropertyStr(ctx, err_obj, "message", jsNewString(ctx, msg));
    }
    return JS_Throw(ctx, err_obj);
}

fn dtlToOwnedSlice(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): []u8 {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        dtlClearExc(ctx);
        let empty: [0]u8 = [];
        return empty[0..0];
    }
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len]; }
    const out = unsafe { alloc.alloc(u8, s.len) } catch {
        let empty: [0]u8 = [];
        return empty[0..0];
    };
    @memcpy(out, s);
    return out;
}

fn dtlValToString(ctx: *JSContext, val: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const str_ctor = JS_GetPropertyStr(ctx, global, "String");
    defer JS_FreeValue(ctx, str_ctor);
    if (JS_IsFunction(ctx, str_ctor)) {
        let args: [1]JSValue = [val];
        const res = JS_Call(ctx, str_ctor, global, 1, unsafe { @ptrCast(&args[0]) });
        if (!jsIsException(res)) return res;
        dtlClearExc(ctx);
    }
    return jsNewString(ctx, "");
}

fn dtlTrimAscii(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\r\n");
}

fn dtlLowerInto(dst: []u8, src: []const u8): []const u8 {
    const n = @min(dst.len, src.len);
    let i: usize = 0;
    while (i < n) : (i += 1) {
        dst[i] = std.ascii.toLower(src[i]);
    }
    return dst[0..n];
}

fn dtlAsciiLowerEql(a: []const u8, b: []const u8): bool {
    return std.ascii.eqlIgnoreCase(a, b);
}

fn dtlIsTruthy(ctx: *JSContext, v: JSValue): bool {
    return jsToBool(ctx, v);
}

fn dtlParseInt10(s: []const u8): i64 {
    const trimmed = std.mem.trimStart(u8, s, " \t\r\n");
    if (trimmed.len == 0) return -1;
    let idx: usize = 0;
    let neg = false;
    if (trimmed[0] == '-') {
        neg = true;
        idx = 1;
    } else if (trimmed[0] == '+') {
        idx = 1;
    }
    let acc: i64 = 0;
    let has_digit = false;
    while (idx < trimmed.len) : (idx += 1) {
        const ch = trimmed[idx];
        if (ch < '0' || ch > '9') break;
        has_digit = true;
        acc = acc * 10 + i64(ch - '0');
    }
    if (!has_digit) return -1;
    return if (neg) -acc else acc;
}

fn dtlParseHexByte(a: u8, b: u8): i32 {
    const hi = dtlHexDigit(a);
    const lo = dtlHexDigit(b);
    if (hi < 0 || lo < 0) return -1;
    return (hi << 4) | lo;
}

fn dtlHexDigit(c: u8): i32 {
    if (c >= '0' && c <= '9') return i32(c - '0');
    if (c >= 'a' && c <= 'f') return i32(c - 'a') + 10;
    if (c >= 'A' && c <= 'F') return i32(c - 'A') + 10;
    return -1;
}

fn dtlGetNid(ctx: *JSContext, obj: JSValue): i32 {
    if (!dtlIsObj(obj)) return 0;
    const nv = JS_GetPropertyStr(ctx, obj, "_nid");
    defer JS_FreeValue(ctx, nv);
    if (!dtlIsNum(nv)) return 0;
    let nid: i32 = 0;
    if (JS_ToInt32(ctx, &nid, nv) != 0) {
        dtlClearExc(ctx);
        return 0;
    }
    return nid;
}

fn dtlGetTagLower(ctx: *JSContext, el: JSValue, buf: *[64]u8): usize {
    if (!dtlIsObj(el)) return 0;
    const ln = JS_GetPropertyStr(ctx, el, "localName");
    if (dtlIsStr(ln)) {
        defer JS_FreeValue(ctx, ln);
        let len: usize = 0;
        const p = JS_ToCStringLen2(ctx, &len, ln, 0);
        if (p != null) {
            defer JS_FreeCString(ctx, p);
            return dtlLowerInto(buf[0..], unsafe { p.?[0..len] }).len;
        }
    } else {
        JS_FreeValue(ctx, ln);
    }
    const tn = JS_GetPropertyStr(ctx, el, "tagName");
    defer JS_FreeValue(ctx, tn);
    if (!dtlIsStr(tn)) return 0;
    let tlen: usize = 0;
    const tp = JS_ToCStringLen2(ctx, &tlen, tn, 0);
    if (tp == null) return 0;
    defer JS_FreeCString(ctx, tp);
    return dtlLowerInto(buf[0..], unsafe { tp.?[0..tlen] }).len;
}

fn dtlGetAttrSlice(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, attr: [*c]const u8): []u8 {
    let empty: [0]u8 = [];
    if (!dtlIsObj(el)) return empty[0..0];
    const ga = JS_GetPropertyStr(ctx, el, "getAttribute");
    defer JS_FreeValue(ctx, ga);
    if (!JS_IsFunction(ctx, ga)) return empty[0..0];
    let args: [1]JSValue = [JS_NewStringLen(ctx, attr, std.mem.len(attr))];
    defer JS_FreeValue(ctx, args[0]);
    const res = JS_Call(ctx, ga, el, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        dtlClearExc(ctx);
        return empty[0..0];
    }
    defer JS_FreeValue(ctx, res);
    if (jsIsNull(res) || jsIsUndefined(res)) return empty[0..0];
    return dtlToOwnedSlice(ctx, alloc, res);
}

fn dtlHasAttr(ctx: *JSContext, el: JSValue, attr: [*c]const u8): bool {
    if (!dtlIsObj(el)) return false;
    const ha = JS_GetPropertyStr(ctx, el, "hasAttribute");
    defer JS_FreeValue(ctx, ha);
    if (!JS_IsFunction(ctx, ha)) return false;
    let args: [1]JSValue = [JS_NewStringLen(ctx, attr, std.mem.len(attr))];
    defer JS_FreeValue(ctx, args[0]);
    const res = JS_Call(ctx, ha, el, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        dtlClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, res);
    return jsToBool(ctx, res);
}

fn dtlBase64Encode(alloc: std.mem.Allocator, data: []const u8): []u8 {
    const alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const out_len = ((data.len + 2) / 3) * 4;
    let out = unsafe { alloc.alloc(u8, out_len) } catch {
        let empty: [0]u8 = [];
        return empty[0..0];
    };
    let i: usize = 0;
    let o: usize = 0;
    while (i + 3 <= data.len) : (i += 3) {
        const b0 = u32(data[i]);
        const b1 = u32(data[i + 1]);
        const b2 = u32(data[i + 2]);
        const v = (b0 << 16) | (b1 << 8) | b2;
        out[o] = alphabet[(v >> 18) & 0x3F];
        out[o + 1] = alphabet[(v >> 12) & 0x3F];
        out[o + 2] = alphabet[(v >> 6) & 0x3F];
        out[o + 3] = alphabet[v & 0x3F];
        o += 4;
    }
    const rem = data.len - i;
    if (rem == 1) {
        const v = u32(data[i]) << 16;
        out[o] = alphabet[(v >> 18) & 0x3F];
        out[o + 1] = alphabet[(v >> 12) & 0x3F];
        out[o + 2] = '=';
        out[o + 3] = '=';
    } else if (rem == 2) {
        const v = (u32(data[i]) << 16) | (u32(data[i + 1]) << 8);
        out[o] = alphabet[(v >> 18) & 0x3F];
        out[o + 1] = alphabet[(v >> 12) & 0x3F];
        out[o + 2] = alphabet[(v >> 6) & 0x3F];
        out[o + 3] = '=';
    }
    return out;
}

fn dtlIsInstanceOfGlobal(ctx: *JSContext, global: JSValue, val: JSValue, ctor_name: [*c]const u8): bool {
    const ctor = JS_GetPropertyStr(ctx, global, ctor_name);
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return false;
    return JS_IsInstanceOf(ctx, val, ctor) > 0;
}

fn dtlIsTypedArrayView(ctx: *JSContext, global: JSValue, val: JSValue): bool {
    const ab = JS_GetPropertyStr(ctx, global, "ArrayBuffer");
    defer JS_FreeValue(ctx, ab);
    if (!JS_IsFunction(ctx, ab)) return false;
    const is_view = JS_GetPropertyStr(ctx, ab, "isView");
    defer JS_FreeValue(ctx, is_view);
    if (!JS_IsFunction(ctx, is_view)) return false;
    let args: [1]JSValue = [val];
    const res = JS_Call(ctx, is_view, ab, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        dtlClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, res);
    return jsToBool(ctx, res);
}

fn dtlAddIsolatedOid(ctx: *JSContext, global: JSValue, oid: JSValue) {
    const in_iso = JS_GetPropertyStr(ctx, global, "__capsurf_in_isolated");
    const is_iso = jsToBool(ctx, in_iso);
    JS_FreeValue(ctx, in_iso);
    if (!is_iso) return;

    let iso_set = JS_GetPropertyStr(ctx, global, "__capsurf_isolated_oids");
    if (!dtlIsObj(iso_set)) {
        JS_FreeValue(ctx, iso_set);
        const set_ctor = JS_GetPropertyStr(ctx, global, "Set");
        defer JS_FreeValue(ctx, set_ctor);
        if (!JS_IsFunction(ctx, set_ctor)) return;
        iso_set = JS_CallConstructor(ctx, set_ctor, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
        if (jsIsException(iso_set)) {
            dtlClearExc(ctx);
            return;
        }
        * = JS_SetPropertyStr(ctx, global, "__capsurf_isolated_oids", JS_DupValue(ctx, iso_set));
    }
    defer JS_FreeValue(ctx, iso_set);
    const add_fn = JS_GetPropertyStr(ctx, iso_set, "add");
    defer JS_FreeValue(ctx, add_fn);
    if (JS_IsFunction(ctx, add_fn)) {
        let args: [1]JSValue = [oid];
        const r = JS_Call(ctx, add_fn, iso_set, 1, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(r)) dtlClearExc(ctx) else JS_FreeValue(ctx, r);
    }
}

// ============================================================================
// Part 1: Remote Objects & CDP Eval Helpers
// ============================================================================

@c fn dtlStoreObject(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const val = dtlGetArg(argc, argv, 0);
    if (jsIsNull(val) || jsIsUndefined(val)) return jsNull();
    if (!dtlIsObj(val) && !JS_IsFunction(ctx, val) && !dtlIsSymbol(val)) return jsNull();

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const next_v = JS_GetPropertyStr(ctx, global, "__capsurf_next_object_id");
    let next_id: i64 = 1;
    if (dtlIsNum(next_v)) {
        let tmp: f64 = 1.0;
        if (JS_ToFloat64(ctx, &tmp, next_v) == 0 && !std.math.isNan(tmp)) {
            next_id = @as(i64, @intFromFloat(tmp));
        }
    }
    JS_FreeValue(ctx, next_v);
    * = JS_SetPropertyStr(ctx, global, "__capsurf_next_object_id", jsFloat(f64(next_id + 1)));

    let id_buf: [64]u8 = undefined;
    const id_str = std.fmt.bufPrint(id_buf[0..], "capsurf:obj:{d}", .{ next_id }) catch "capsurf:obj:0";
    const id_js = jsNewString(ctx, id_str);

    const map_obj = JS_GetPropertyStr(ctx, global, "__capsurf_remote_objects");
    defer JS_FreeValue(ctx, map_obj);
    if (dtlIsObj(map_obj)) {
        const set_fn = JS_GetPropertyStr(ctx, map_obj, "set");
        defer JS_FreeValue(ctx, set_fn);
        if (JS_IsFunction(ctx, set_fn)) {
            let args: [2]JSValue = [id_js, val];
            const sr = JS_Call(ctx, set_fn, map_obj, 2, unsafe { @ptrCast(&args[0]) });
            if (jsIsException(sr)) dtlClearExc(ctx) else JS_FreeValue(ctx, sr);
        }
    }
    return id_js;
}

@c fn dtlGetObject(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const id_val = dtlGetArg(argc, argv, 0);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    if (dtlIsStr(id_val)) {
        let id_len: usize = 0;
        const id_ptr = JS_ToCStringLen2(ctx, &id_len, id_val, 0);
        if (id_ptr != null) {
            defer JS_FreeCString(ctx, id_ptr);
            const id_s = unsafe { id_ptr.?[0..id_len]; }
            if (std.mem.eql(u8, id_s, "global") || std.mem.eql(u8, id_s, "globalThis")) {
                return JS_DupValue(ctx, global);
            }
            if (std.mem.eql(u8, id_s, "doc:0")) {
                const doc = JS_GetPropertyStr(ctx, global, "document");
                if (jsIsException(doc)) {
                    dtlClearExc(ctx);
                    return jsUndefined();
                }
                return doc;
            }
            if (std.mem.startsWith(u8, id_s, "node:")) {
                const nid_i64 = dtlParseInt10(id_s[5..]);
                if (nid_i64 > 0) {
                    const nid = i32(nid_i64);
                    const doc = JS_GetPropertyStr(ctx, global, "document");
                    if (dtlIsObj(doc)) {
                        const alloc = std.heap.c_allocator;
                        let stack = ManagedVec<JSValue>.init(alloc);
                        defer {
                            for (it of stack.items) JS_FreeValue(ctx, it);
                        }
                        stack.push(doc) catch JS_FreeValue(ctx, doc);
                        while (stack.items.len > 0) {
                            const cur = stack.pop().?;
                            if (dtlGetNid(ctx, cur) == nid) return cur;
                            const sr = JS_GetPropertyStr(ctx, cur, "shadowRoot");
                            if (dtlIsObj(sr)) {
                                stack.push(sr) catch JS_FreeValue(ctx, sr);
                            } else {
                                JS_FreeValue(ctx, sr);
                            }
                            const ch = JS_GetPropertyStr(ctx, cur, "childNodes");
                            if (dtlIsObj(ch)) {
                                const lv = JS_GetPropertyStr(ctx, ch, "length");
                                let clen: i32 = 0;
                                if (dtlIsNum(lv) && JS_ToInt32(ctx, &clen, lv) == 0 && clen > 0) {
                                    let ci: i32 = clen - 1;
                                    while (ci >= 0) : (ci -= 1) {
                                        const child = JS_GetPropertyUint32(ctx, ch, u32(ci));
                                        if (dtlIsObj(child)) {
                                            stack.push(child) catch JS_FreeValue(ctx, child);
                                        } else {
                                            JS_FreeValue(ctx, child);
                                        }
                                    }
                                }
                                JS_FreeValue(ctx, lv);
                            }
                            JS_FreeValue(ctx, ch);
                            JS_FreeValue(ctx, cur);
                        }
                    } else {
                        JS_FreeValue(ctx, doc);
                    }

                    let suf_buf: [32]u8 = undefined;
                    const suffix = std.fmt.bufPrint(suf_buf[0..], ":{d}", .{ nid }) catch "";
                    if (suffix.len > 0) {
                        const wc = JS_GetPropertyStr(ctx, global, "__capsurf_wrappers");
                        if (dtlIsObj(wc)) {
                            let ptab: [*]JSPropertyEnum!? = null;
                            let plen: u32 = 0;
                            if (JS_GetOwnPropertyNames(ctx, &ptab, &plen, wc, DTL_GPN_STRING_ENUM) == 0) {
                                let wi: u32 = 0;
                                while (wi < plen) : (wi += 1) {
                                    const atom = unsafe { ptab.?[wi].atom; }
                                    let klen: usize = 0;
                                    const kp = JS_AtomToCStringLen(ctx, &klen, atom);
                                    if (kp != null) {
                                        const ks = unsafe { kp.?[0..klen]; }
                                        const match_suf = std.mem.endsWith(u8, ks, suffix);
                                        JS_FreeCString(ctx, kp);
                                        if (match_suf) {
                                            const wv = JS_GetProperty(ctx, wc, atom);
                                            if (dtlGetNid(ctx, wv) == nid) {
                                                JS_FreePropertyEnum(ctx, ptab, plen);
                                                JS_FreeValue(ctx, wc);
                                                return wv;
                                            }
                                            JS_FreeValue(ctx, wv);
                                        }
                                    }
                                }
                                JS_FreePropertyEnum(ctx, ptab, plen);
                            }
                        }
                        JS_FreeValue(ctx, wc);

                        const wwc = JS_GetPropertyStr(ctx, global, "__capsurf_weak_wrappers");
                        if (dtlIsObj(wwc)) {
                            let ptab2: [*]JSPropertyEnum!? = null;
                            let plen2: u32 = 0;
                            if (JS_GetOwnPropertyNames(ctx, &ptab2, &plen2, wwc, DTL_GPN_STRING_ENUM) == 0) {
                                let wi2: u32 = 0;
                                while (wi2 < plen2) : (wi2 += 1) {
                                    const atom = unsafe { ptab2.?[wi2].atom; }
                                    let klen: usize = 0;
                                    const kp = JS_AtomToCStringLen(ctx, &klen, atom);
                                    if (kp != null) {
                                        const ks = unsafe { kp.?[0..klen]; }
                                        const match_suf = std.mem.endsWith(u8, ks, suffix);
                                        JS_FreeCString(ctx, kp);
                                        if (match_suf) {
                                            const wr = JS_GetProperty(ctx, wwc, atom);
                                            if (dtlIsObj(wr)) {
                                                const dfn = JS_GetPropertyStr(ctx, wr, "deref");
                                                if (JS_IsFunction(ctx, dfn)) {
                                                    const t = JS_Call(ctx, dfn, wr, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
                                                    if (!jsIsException(t)) {
                                                        if (dtlGetNid(ctx, t) == nid) {
                                                            JS_FreeValue(ctx, dfn);
                                                            JS_FreeValue(ctx, wr);
                                                            JS_FreePropertyEnum(ctx, ptab2, plen2);
                                                            JS_FreeValue(ctx, wwc);
                                                            return t;
                                                        }
                                                        JS_FreeValue(ctx, t);
                                                    } else {
                                                        dtlClearExc(ctx);
                                                    }
                                                }
                                                JS_FreeValue(ctx, dfn);
                                            }
                                            JS_FreeValue(ctx, wr);
                                        }
                                    }
                                }
                                JS_FreePropertyEnum(ctx, ptab2, plen2);
                            }
                        }
                        JS_FreeValue(ctx, wwc);
                    }
                }
                return jsUndefined();
            }
        }
    }

    const map_obj = JS_GetPropertyStr(ctx, global, "__capsurf_remote_objects");
    defer JS_FreeValue(ctx, map_obj);
    if (!dtlIsObj(map_obj)) return jsUndefined();
    const get_fn = JS_GetPropertyStr(ctx, map_obj, "get");
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return jsUndefined();
    let args: [1]JSValue = [id_val];
    const res = JS_Call(ctx, get_fn, map_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        dtlClearExc(ctx);
        return jsUndefined();
    }
    return res;
}

fn dtlGetClassNameHelper(ctx: *JSContext, global: JSValue, val: JSValue): JSValue {
    if (jsIsNull(val) || jsIsUndefined(val)) return jsUndefined();
    const is_fn = JS_IsFunction(ctx, val);
    if (!dtlIsObj(val) && !is_fn) return jsUndefined();

    const ctor = JS_GetPropertyStr(ctx, val, "constructor");
    if (jsIsException(ctor)) {
        dtlClearExc(ctx);
    } else {
        if (!jsIsNull(ctor) && !jsIsUndefined(ctor)) {
            const cname = JS_GetPropertyStr(ctx, ctor, "name");
            if (jsIsException(cname)) {
                dtlClearExc(ctx);
            } else {
                if (dtlIsStr(cname)) {
                    let nlen: usize = 0;
                    const np = JS_ToCStringLen2(ctx, &nlen, cname, 0);
                    if (np != null) {
                        JS_FreeCString(ctx, np);
                        if (nlen > 0) {
                            JS_FreeValue(ctx, ctor);
                            return cname;
                        }
                    }
                }
                JS_FreeValue(ctx, cname);
            }
        }
        JS_FreeValue(ctx, ctor);
    }

    const obj_ctor = JS_GetPropertyStr(ctx, global, "Object");
    if (dtlIsObj(obj_ctor) || JS_IsFunction(ctx, obj_ctor)) {
        const obj_proto = JS_GetPropertyStr(ctx, obj_ctor, "prototype");
        if (dtlIsObj(obj_proto)) {
            const to_str = JS_GetPropertyStr(ctx, obj_proto, "toString");
            if (JS_IsFunction(ctx, to_str)) {
                const s_val = JS_Call(ctx, to_str, val, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
                if (jsIsException(s_val)) {
                    dtlClearExc(ctx);
                } else {
                    if (dtlIsStr(s_val)) {
                        let slen: usize = 0;
                        const sp = JS_ToCStringLen2(ctx, &slen, s_val, 0);
                        if (sp != null) {
                            const ss = unsafe { sp.?[0..slen]; }
                            if (ss.len > 9 && std.mem.startsWith(u8, ss, "[object ") && ss[ss.len - 1] == ']') {
                                const out = jsNewString(ctx, ss[8..(ss.len - 1)]);
                                JS_FreeCString(ctx, sp);
                                JS_FreeValue(ctx, s_val);
                                JS_FreeValue(ctx, to_str);
                                JS_FreeValue(ctx, obj_proto);
                                JS_FreeValue(ctx, obj_ctor);
                                return out;
                            }
                            JS_FreeCString(ctx, sp);
                        }
                    }
                    JS_FreeValue(ctx, s_val);
                }
            }
            JS_FreeValue(ctx, to_str);
        }
        JS_FreeValue(ctx, obj_proto);
    }
    JS_FreeValue(ctx, obj_ctor);

    if (JS_IsArray(val)) return jsNewString(ctx, "Array");
    if (is_fn) return jsNewString(ctx, "Function");
    return jsNewString(ctx, "Object");
}

@c fn dtlGetClassName(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    return dtlGetClassNameHelper(ctx, global, dtlGetArg(argc, argv, 0));
}

fn dtlSeenLookupOrInsert(
    ctx: *JSContext,
    seen: JSValue,
    v: JSValue,
    dsv: JSValue,
    next_ref_id: *i32,
): JSValue? {
    if (!dtlIsObj(seen)) return null;
    const has_fn = JS_GetPropertyStr(ctx, seen, "has");
    defer JS_FreeValue(ctx, has_fn);
    if (!JS_IsFunction(ctx, has_fn)) return null;

    let h_args: [1]JSValue = [v];
    const h_res = JS_Call(ctx, has_fn, seen, 1, unsafe { @ptrCast(&h_args[0]) });
    if (jsIsException(h_res)) {
        dtlClearExc(ctx);
        return null;
    }
    const already = jsToBool(ctx, h_res);
    JS_FreeValue(ctx, h_res);

    if (already) {
        const get_fn = JS_GetPropertyStr(ctx, seen, "get");
        defer JS_FreeValue(ctx, get_fn);
        if (JS_IsFunction(ctx, get_fn)) {
            const entry = JS_Call(ctx, get_fn, seen, 1, unsafe { @ptrCast(&h_args[0]) });
            if (!jsIsException(entry) && dtlIsObj(entry)) {
                defer JS_FreeValue(ctx, entry);
                const rid_v = JS_GetPropertyStr(ctx, entry, "refId");
                let rid: i32 = 0;
                * = JS_ToInt32(ctx, &rid, rid_v);
                JS_FreeValue(ctx, rid_v);
                const edsv = JS_GetPropertyStr(ctx, entry, "dsv");
                defer JS_FreeValue(ctx, edsv);
                if (rid == 0) {
                    rid = next_ref_id.*;
                    next_ref_id.* = rid + 1;
                    * = JS_SetPropertyStr(ctx, entry, "refId", jsInt(rid));
                    * = JS_SetPropertyStr(ctx, edsv, "weakLocalObjectReference", jsInt(rid));
                }
                const out = JS_NewObject(ctx);
                * = JS_SetPropertyStr(ctx, out, "type", JS_GetPropertyStr(ctx, edsv, "type"));
                * = JS_SetPropertyStr(ctx, out, "weakLocalObjectReference", jsInt(rid));
                return out;
            }
            if (jsIsException(entry)) dtlClearExc(ctx) else JS_FreeValue(ctx, entry);
        }
        return null;
    }

    const set_fn = JS_GetPropertyStr(ctx, seen, "set");
    defer JS_FreeValue(ctx, set_fn);
    if (JS_IsFunction(ctx, set_fn)) {
        const entry = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, entry, "dsv", JS_DupValue(ctx, dsv));
        * = JS_SetPropertyStr(ctx, entry, "refId", jsInt(0));
        let s_args: [2]JSValue = [v, entry];
        const sr = JS_Call(ctx, set_fn, seen, 2, unsafe { @ptrCast(&s_args[0]) });
        if (jsIsException(sr)) dtlClearExc(ctx) else JS_FreeValue(ctx, sr);
        JS_FreeValue(ctx, entry);
    }
    return null;
}

fn dtlSeenCheckOnly(ctx: *JSContext, seen: JSValue, v: JSValue, next_ref_id: *i32): JSValue? {
    if (!dtlIsObj(seen)) return null;
    const has_fn = JS_GetPropertyStr(ctx, seen, "has");
    defer JS_FreeValue(ctx, has_fn);
    if (!JS_IsFunction(ctx, has_fn)) return null;
    let h_args: [1]JSValue = [v];
    const h_res = JS_Call(ctx, has_fn, seen, 1, unsafe { @ptrCast(&h_args[0]) });
    if (jsIsException(h_res)) {
        dtlClearExc(ctx);
        return null;
    }
    const already = jsToBool(ctx, h_res);
    JS_FreeValue(ctx, h_res);
    if (!already) return null;

    const get_fn = JS_GetPropertyStr(ctx, seen, "get");
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return null;
    const entry = JS_Call(ctx, get_fn, seen, 1, unsafe { @ptrCast(&h_args[0]) });
    if (jsIsException(entry)) {
        dtlClearExc(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, entry);
    if (!dtlIsObj(entry)) return null;

    const rid_v = JS_GetPropertyStr(ctx, entry, "refId");
    let rid: i32 = 0;
    * = JS_ToInt32(ctx, &rid, rid_v);
    JS_FreeValue(ctx, rid_v);
    const edsv = JS_GetPropertyStr(ctx, entry, "dsv");
    defer JS_FreeValue(ctx, edsv);
    if (rid == 0) {
        rid = next_ref_id.*;
        next_ref_id.* = rid + 1;
        * = JS_SetPropertyStr(ctx, entry, "refId", jsInt(rid));
        * = JS_SetPropertyStr(ctx, edsv, "weakLocalObjectReference", jsInt(rid));
    }
    const out = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, out, "type", JS_GetPropertyStr(ctx, edsv, "type"));
    * = JS_SetPropertyStr(ctx, out, "weakLocalObjectReference", jsInt(rid));
    return out;
}

fn dtlSeenStore(ctx: *JSContext, seen: JSValue, v: JSValue, dsv: JSValue) {
    if (!dtlIsObj(seen)) return;
    const set_fn = JS_GetPropertyStr(ctx, seen, "set");
    defer JS_FreeValue(ctx, set_fn);
    if (!JS_IsFunction(ctx, set_fn)) return;
    const entry = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, entry, "dsv", JS_DupValue(ctx, dsv));
    * = JS_SetPropertyStr(ctx, entry, "refId", jsInt(0));
    let s_args: [2]JSValue = [v, entry];
    const sr = JS_Call(ctx, set_fn, seen, 2, unsafe { @ptrCast(&s_args[0]) });
    if (jsIsException(sr)) dtlClearExc(ctx) else JS_FreeValue(ctx, sr);
    JS_FreeValue(ctx, entry);
}

fn dtlDeepSer(
    ctx: *JSContext,
    global: JSValue,
    v: JSValue,
    depth: i32,
    limit: i32,
    seen: JSValue,
    next_ref_id: *i32,
): JSValue {
    if (jsIsUndefined(v)) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "undefined"));
        return o;
    }
    if (jsIsNull(v)) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "null"));
        return o;
    }
    if (v.tag == JS_TAG_BOOL) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "boolean"));
        * = JS_SetPropertyStr(ctx, o, "value", JS_DupValue(ctx, v));
        return o;
    }
    if (dtlIsStr(v)) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "string"));
        * = JS_SetPropertyStr(ctx, o, "value", JS_DupValue(ctx, v));
        return o;
    }
    if (dtlIsNum(v)) {
        let num: f64 = 0.0;
        * = JS_ToFloat64(ctx, &num, v);
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "number"));
        if (std.math.isNan(num)) {
            * = JS_SetPropertyStr(ctx, o, "value", jsNewString(ctx, "NaN"));
        } else if (num == 0.0 && std.math.signbit(num)) {
            * = JS_SetPropertyStr(ctx, o, "value", jsNewString(ctx, "-0"));
        } else if (num == std.math.inf(f64)) {
            * = JS_SetPropertyStr(ctx, o, "value", jsNewString(ctx, "Infinity"));
        } else if (num == -std.math.inf(f64)) {
            * = JS_SetPropertyStr(ctx, o, "value", jsNewString(ctx, "-Infinity"));
        } else {
            * = JS_SetPropertyStr(ctx, o, "value", JS_DupValue(ctx, v));
        }
        return o;
    }
    if (dtlIsBigInt(v)) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "bigint"));
        * = JS_SetPropertyStr(ctx, o, "value", dtlValToString(ctx, v));
        return o;
    }
    if (dtlIsSymbol(v)) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "symbol"));
        return o;
    }
    const is_fn = JS_IsFunction(ctx, v);
    if (!dtlIsObj(v) && !is_fn) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "undefined"));
        return o;
    }

    if (ref_obj := dtlSeenCheckOnly(ctx, seen, v, next_ref_id)) {
        return ref_obj;
    }

    if (is_fn) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "function"));
        dtlSeenStore(ctx, seen, v, o);
        return o;
    }

    const win_v = JS_GetPropertyStr(ctx, global, "window");
    const is_win = dtlSameVal(v, global) || (!jsIsUndefined(win_v) && dtlSameVal(v, win_v));
    JS_FreeValue(ctx, win_v);
    if (is_win) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "window"));
        dtlSeenStore(ctx, seen, v, o);
        return o;
    }

    const nt_v = JS_GetPropertyStr(ctx, v, "nodeType");
    const is_node = dtlIsNum(nt_v);
    JS_FreeValue(ctx, nt_v);
    if (is_node) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "node"));
        dtlSeenStore(ctx, seen, v, o);
        return o;
    }

    if (JS_IsDate(v)) {
        const gt_fn = JS_GetPropertyStr(ctx, v, "getTime");
        let is_valid = false;
        if (JS_IsFunction(ctx, gt_fn)) {
            const tv = JS_Call(ctx, gt_fn, v, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
            if (!jsIsException(tv)) {
                let tm: f64 = 0.0;
                if (JS_ToFloat64(ctx, &tm, tv) == 0 && !std.math.isNan(tm)) is_valid = true;
                JS_FreeValue(ctx, tv);
            } else {
                dtlClearExc(ctx);
            }
        }
        JS_FreeValue(ctx, gt_fn);

        let iso_val: JSValue = undefined;
        if (is_valid) {
            const iso_fn = JS_GetPropertyStr(ctx, v, "toISOString");
            if (JS_IsFunction(ctx, iso_fn)) {
                iso_val = JS_Call(ctx, iso_fn, v, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
                if (jsIsException(iso_val)) {
                    dtlClearExc(ctx);
                    iso_val = jsNewString(ctx, "Invalid Date");
                }
            } else {
                iso_val = jsNewString(ctx, "Invalid Date");
            }
            JS_FreeValue(ctx, iso_fn);
        } else {
            iso_val = jsNewString(ctx, "Invalid Date");
        }
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "date"));
        * = JS_SetPropertyStr(ctx, o, "value", iso_val);
        dtlSeenStore(ctx, seen, v, o);
        return o;
    }

    if (JS_IsRegExp(v)) {
        const rv = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, rv, "pattern", JS_GetPropertyStr(ctx, v, "source"));
        const fl = JS_GetPropertyStr(ctx, v, "flags");
        if (dtlIsStr(fl)) {
            * = JS_SetPropertyStr(ctx, rv, "flags", fl);
        } else {
            JS_FreeValue(ctx, fl);
            * = JS_SetPropertyStr(ctx, rv, "flags", jsNewString(ctx, ""));
        }
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "regexp"));
        * = JS_SetPropertyStr(ctx, o, "value", rv);
        dtlSeenStore(ctx, seen, v, o);
        return o;
    }

    if (JS_IsError(v)) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "error"));
        dtlSeenStore(ctx, seen, v, o);
        return o;
    }

    if (dtlIsInstanceOfGlobal(ctx, global, v, "WeakMap")) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "weakmap"));
        dtlSeenStore(ctx, seen, v, o);
        return o;
    }
    if (dtlIsInstanceOfGlobal(ctx, global, v, "WeakSet")) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "weakset"));
        dtlSeenStore(ctx, seen, v, o);
        return o;
    }
    if (JS_IsPromise(v)) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "promise"));
        dtlSeenStore(ctx, seen, v, o);
        return o;
    }
    if (JS_IsArrayBuffer(v)) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "arraybuffer"));
        dtlSeenStore(ctx, seen, v, o);
        return o;
    }
    if (dtlIsTypedArrayView(ctx, global, v)) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "typedarray"));
        dtlSeenStore(ctx, seen, v, o);
        return o;
    }

    if (JS_IsArray(v)) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "array"));
        dtlSeenStore(ctx, seen, v, o);
        if (depth < limit) {
            const items = JS_NewArray(ctx);
            const lv = JS_GetPropertyStr(ctx, v, "length");
            let alen: i32 = 0;
            * = JS_ToInt32(ctx, &alen, lv);
            JS_FreeValue(ctx, lv);
            let i: i32 = 0;
            while (i < alen) : (i += 1) {
                const elem = JS_GetPropertyUint32(ctx, v, u32(i));
                const ser_elem = dtlDeepSer(ctx, global, elem, depth + 1, limit, seen, next_ref_id);
                JS_FreeValue(ctx, elem);
                * = JS_SetPropertyUint32(ctx, items, u32(i), ser_elem);
            }
            * = JS_SetPropertyStr(ctx, o, "value", items);
        }
        return o;
    }

    if (JS_IsMap(v)) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "map"));
        dtlSeenStore(ctx, seen, v, o);
        if (depth < limit) {
            const entries = JS_NewArray(ctx);
            const arr_ctor = JS_GetPropertyStr(ctx, global, "Array");
            const from_fn = JS_GetPropertyStr(ctx, arr_ctor, "from");
            const ents_fn = JS_GetPropertyStr(ctx, v, "entries");
            if (JS_IsFunction(ctx, from_fn) && JS_IsFunction(ctx, ents_fn)) {
                const it = JS_Call(ctx, ents_fn, v, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
                if (!jsIsException(it)) {
                    let f_args: [1]JSValue = [it];
                    const pair_arr = JS_Call(ctx, from_fn, arr_ctor, 1, unsafe { @ptrCast(&f_args[0]) });
                    if (!jsIsException(pair_arr)) {
                        const lv = JS_GetPropertyStr(ctx, pair_arr, "length");
                        let plen: i32 = 0;
                        * = JS_ToInt32(ctx, &plen, lv);
                        JS_FreeValue(ctx, lv);
                        let i: i32 = 0;
                        while (i < plen) : (i += 1) {
                            const pair = JS_GetPropertyUint32(ctx, pair_arr, u32(i));
                            const mk = JS_GetPropertyUint32(ctx, pair, 0);
                            const mv = JS_GetPropertyUint32(ctx, pair, 1);
                            const k_ser = if (dtlIsStr(mk)) JS_DupValue(ctx, mk) else dtlDeepSer(ctx, global, mk, depth + 1, limit, seen, next_ref_id);
                            const v_ser = dtlDeepSer(ctx, global, mv, depth + 1, limit, seen, next_ref_id);
                            const out_pair = JS_NewArray(ctx);
                            * = JS_SetPropertyUint32(ctx, out_pair, 0, k_ser);
                            * = JS_SetPropertyUint32(ctx, out_pair, 1, v_ser);
                            * = JS_SetPropertyUint32(ctx, entries, u32(i), out_pair);
                            JS_FreeValue(ctx, mk);
                            JS_FreeValue(ctx, mv);
                            JS_FreeValue(ctx, pair);
                        }
                        JS_FreeValue(ctx, pair_arr);
                    } else {
                        dtlClearExc(ctx);
                    }
                    JS_FreeValue(ctx, it);
                } else {
                    dtlClearExc(ctx);
                }
            }
            JS_FreeValue(ctx, ents_fn);
            JS_FreeValue(ctx, from_fn);
            JS_FreeValue(ctx, arr_ctor);
            * = JS_SetPropertyStr(ctx, o, "value", entries);
        }
        return o;
    }

    if (JS_IsSet(v)) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "set"));
        dtlSeenStore(ctx, seen, v, o);
        if (depth < limit) {
            const vals = JS_NewArray(ctx);
            const arr_ctor = JS_GetPropertyStr(ctx, global, "Array");
            const from_fn = JS_GetPropertyStr(ctx, arr_ctor, "from");
            const vals_fn = JS_GetPropertyStr(ctx, v, "values");
            if (JS_IsFunction(ctx, from_fn) && JS_IsFunction(ctx, vals_fn)) {
                const it = JS_Call(ctx, vals_fn, v, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
                if (!jsIsException(it)) {
                    let f_args: [1]JSValue = [it];
                    const varr = JS_Call(ctx, from_fn, arr_ctor, 1, unsafe { @ptrCast(&f_args[0]) });
                    if (!jsIsException(varr)) {
                        const lv = JS_GetPropertyStr(ctx, varr, "length");
                        let vlen: i32 = 0;
                        * = JS_ToInt32(ctx, &vlen, lv);
                        JS_FreeValue(ctx, lv);
                        let i: i32 = 0;
                        while (i < vlen) : (i += 1) {
                            const sv = JS_GetPropertyUint32(ctx, varr, u32(i));
                            const s_ser = dtlDeepSer(ctx, global, sv, depth + 1, limit, seen, next_ref_id);
                            JS_FreeValue(ctx, sv);
                            * = JS_SetPropertyUint32(ctx, vals, u32(i), s_ser);
                        }
                        JS_FreeValue(ctx, varr);
                    } else {
                        dtlClearExc(ctx);
                    }
                    JS_FreeValue(ctx, it);
                } else {
                    dtlClearExc(ctx);
                }
            }
            JS_FreeValue(ctx, vals_fn);
            JS_FreeValue(ctx, from_fn);
            JS_FreeValue(ctx, arr_ctor);
            * = JS_SetPropertyStr(ctx, o, "value", vals);
        }
        return o;
    }

    const o = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "object"));
    dtlSeenStore(ctx, seen, v, o);
    if (depth < limit) {
        const pairs = JS_NewArray(ctx);
        let ptab: [*]JSPropertyEnum!? = null;
        let plen: u32 = 0;
        if (JS_GetOwnPropertyNames(ctx, &ptab, &plen, v, DTL_GPN_STRING_ENUM) == 0) {
            let pi: u32 = 0;
            while (pi < plen) : (pi += 1) {
                const atom = unsafe { ptab.?[pi].atom; }
                let klen: usize = 0;
                const kp = JS_AtomToCStringLen(ctx, &klen, atom);
                const k_js = if (kp != null) jsNewString(ctx, unsafe { kp.?[0..klen] }) else jsNewString(ctx, "");
                if (kp != null) JS_FreeCString(ctx, kp);
                const pv = JS_GetProperty(ctx, v, atom);
                const v_ser = dtlDeepSer(ctx, global, pv, depth + 1, limit, seen, next_ref_id);
                JS_FreeValue(ctx, pv);
                const pair = JS_NewArray(ctx);
                * = JS_SetPropertyUint32(ctx, pair, 0, k_js);
                * = JS_SetPropertyUint32(ctx, pair, 1, v_ser);
                * = JS_SetPropertyUint32(ctx, pairs, pi, pair);
            }
            JS_FreePropertyEnum(ctx, ptab, plen);
        }
        * = JS_SetPropertyStr(ctx, o, "value", pairs);
    }
    return o;
}

fn dtlDeepSerializeHelper(ctx: *JSContext, global: JSValue, val: JSValue, max_depth_val: JSValue): JSValue {
    let limit: i32 = 99;
    if (dtlIsNum(max_depth_val)) {
        let md: f64 = 0.0;
        if (JS_ToFloat64(ctx, &md, max_depth_val) == 0 && !std.math.isNan(md) && md >= 0.0) {
            limit = if (md > 1000000.0) 1000000 else @as(i32, @intFromFloat(md));
        }
    }
    let seen = jsNull();
    const map_ctor = JS_GetPropertyStr(ctx, global, "Map");
    if (JS_IsFunction(ctx, map_ctor)) {
        const m = JS_CallConstructor(ctx, map_ctor, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
        if (!jsIsException(m)) seen = m else dtlClearExc(ctx);
    }
    JS_FreeValue(ctx, map_ctor);
    defer JS_FreeValue(ctx, seen);

    let next_ref_id: i32 = 1;
    return dtlDeepSer(ctx, global, val, 0, limit, seen, &next_ref_id);
}

@c fn dtlDeepSerialize(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    return dtlDeepSerializeHelper(ctx, global, dtlGetArg(argc, argv, 0), dtlGetArg(argc, argv, 1));
}

fn dtlDeepDeserializeHelper(ctx: *JSContext, global: JSValue, dsv: JSValue): JSValue {
    if (!dtlIsObj(dsv)) return JS_DupValue(ctx, dsv);
    const tv = JS_GetPropertyStr(ctx, dsv, "type");
    defer JS_FreeValue(ctx, tv);
    if (!dtlIsStr(tv)) return JS_GetPropertyStr(ctx, dsv, "value");

    let tlen: usize = 0;
    const tp = JS_ToCStringLen2(ctx, &tlen, tv, 0);
    if (tp == null) return JS_GetPropertyStr(ctx, dsv, "value");
    const ts = unsafe { tp.?[0..tlen]; }
    defer JS_FreeCString(ctx, tp);

    if (std.mem.eql(u8, ts, "undefined")) return jsUndefined();
    if (std.mem.eql(u8, ts, "null")) return jsNull();
    if (std.mem.eql(u8, ts, "boolean") || std.mem.eql(u8, ts, "string")) {
        return JS_GetPropertyStr(ctx, dsv, "value");
    }
    if (std.mem.eql(u8, ts, "number")) {
        const v = JS_GetPropertyStr(ctx, dsv, "value");
        if (dtlIsStr(v)) {
            let vlen: usize = 0;
            const vp = JS_ToCStringLen2(ctx, &vlen, v, 0);
            if (vp != null) {
                const vs = unsafe { vp.?[0..vlen]; }
                defer JS_FreeCString(ctx, vp);
                if (std.mem.eql(u8, vs, "NaN")) {
                    JS_FreeValue(ctx, v);
                    return jsFloat(std.math.nan(f64));
                }
                if (std.mem.eql(u8, vs, "-0")) {
                    JS_FreeValue(ctx, v);
                    return jsFloat(-0.0);
                }
                if (std.mem.eql(u8, vs, "Infinity")) {
                    JS_FreeValue(ctx, v);
                    return jsFloat(std.math.inf(f64));
                }
                if (std.mem.eql(u8, vs, "-Infinity")) {
                    JS_FreeValue(ctx, v);
                    return jsFloat(-std.math.inf(f64));
                }
            }
        }
        return v;
    }
    if (std.mem.eql(u8, ts, "bigint")) {
        const bi_fn = JS_GetPropertyStr(ctx, global, "BigInt");
        defer JS_FreeValue(ctx, bi_fn);
        const v = JS_GetPropertyStr(ctx, dsv, "value");
        defer JS_FreeValue(ctx, v);
        if (JS_IsFunction(ctx, bi_fn)) {
            let args: [1]JSValue = [v];
            return JS_Call(ctx, bi_fn, global, 1, unsafe { @ptrCast(&args[0]) });
        }
        return jsUndefined();
    }
    if (std.mem.eql(u8, ts, "date")) {
        const date_ctor = JS_GetPropertyStr(ctx, global, "Date");
        defer JS_FreeValue(ctx, date_ctor);
        const v = JS_GetPropertyStr(ctx, dsv, "value");
        defer JS_FreeValue(ctx, v);
        if (JS_IsFunction(ctx, date_ctor)) {
            let args: [1]JSValue = [v];
            return JS_CallConstructor(ctx, date_ctor, 1, unsafe { @ptrCast(&args[0]) });
        }
        return jsUndefined();
    }
    if (std.mem.eql(u8, ts, "regexp")) {
        const v = JS_GetPropertyStr(ctx, dsv, "value");
        defer JS_FreeValue(ctx, v);
        if (dtlIsObj(v)) {
            const pat = JS_GetPropertyStr(ctx, v, "pattern");
            defer JS_FreeValue(ctx, pat);
            if (dtlIsStr(pat)) {
                const fl = JS_GetPropertyStr(ctx, v, "flags");
                defer JS_FreeValue(ctx, fl);
                const fl_arg = if (dtlIsStr(fl)) JS_DupValue(ctx, fl) else jsNewString(ctx, "");
                defer JS_FreeValue(ctx, fl_arg);
                const re_ctor = JS_GetPropertyStr(ctx, global, "RegExp");
                defer JS_FreeValue(ctx, re_ctor);
                if (JS_IsFunction(ctx, re_ctor)) {
                    let args: [2]JSValue = [pat, fl_arg];
                    return JS_CallConstructor(ctx, re_ctor, 2, unsafe { @ptrCast(&args[0]) });
                }
            }
        }
        return JS_GetPropertyStr(ctx, dsv, "value");
    }
    if (std.mem.eql(u8, ts, "array")) {
        const v = JS_GetPropertyStr(ctx, dsv, "value");
        defer JS_FreeValue(ctx, v);
        if (JS_IsArray(v)) {
            const out = JS_NewArray(ctx);
            const lv = JS_GetPropertyStr(ctx, v, "length");
            let alen: i32 = 0;
            * = JS_ToInt32(ctx, &alen, lv);
            JS_FreeValue(ctx, lv);
            let i: i32 = 0;
            while (i < alen) : (i += 1) {
                const elem = JS_GetPropertyUint32(ctx, v, u32(i));
                const de = dtlDeepDeserializeHelper(ctx, global, elem);
                JS_FreeValue(ctx, elem);
                * = JS_SetPropertyUint32(ctx, out, u32(i), de);
            }
            return out;
        }
        return JS_DupValue(ctx, v);
    }
    if (std.mem.eql(u8, ts, "object")) {
        const v = JS_GetPropertyStr(ctx, dsv, "value");
        defer JS_FreeValue(ctx, v);
        if (JS_IsArray(v)) {
            const out = JS_NewObject(ctx);
            const lv = JS_GetPropertyStr(ctx, v, "length");
            let plen: i32 = 0;
            * = JS_ToInt32(ctx, &plen, lv);
            JS_FreeValue(ctx, lv);
            let i: i32 = 0;
            while (i < plen) : (i += 1) {
                const pair = JS_GetPropertyUint32(ctx, v, u32(i));
                if (JS_IsArray(pair)) {
                    const plv = JS_GetPropertyStr(ctx, pair, "length");
                    let pair_len: i32 = 0;
                    * = JS_ToInt32(ctx, &pair_len, plv);
                    JS_FreeValue(ctx, plv);
                    if (pair_len >= 2) {
                        const k = JS_GetPropertyUint32(ctx, pair, 0);
                        const val = JS_GetPropertyUint32(ctx, pair, 1);
                        const atom = JS_ValueToAtom(ctx, k);
                        const dval = dtlDeepDeserializeHelper(ctx, global, val);
                        * = JS_SetProperty(ctx, out, atom, dval);
                        JS_FreeAtom(ctx, atom);
                        JS_FreeValue(ctx, k);
                        JS_FreeValue(ctx, val);
                    }
                }
                JS_FreeValue(ctx, pair);
            }
            return out;
        }
        return JS_DupValue(ctx, v);
    }
    if (std.mem.eql(u8, ts, "map")) {
        const v = JS_GetPropertyStr(ctx, dsv, "value");
        defer JS_FreeValue(ctx, v);
        if (JS_IsArray(v)) {
            const map_ctor = JS_GetPropertyStr(ctx, global, "Map");
            defer JS_FreeValue(ctx, map_ctor);
            const m = JS_CallConstructor(ctx, map_ctor, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
            if (jsIsException(m)) return m;
            const set_fn = JS_GetPropertyStr(ctx, m, "set");
            defer JS_FreeValue(ctx, set_fn);
            const lv = JS_GetPropertyStr(ctx, v, "length");
            let plen: i32 = 0;
            * = JS_ToInt32(ctx, &plen, lv);
            JS_FreeValue(ctx, lv);
            let i: i32 = 0;
            while (i < plen) : (i += 1) {
                const pair = JS_GetPropertyUint32(ctx, v, u32(i));
                if (JS_IsArray(pair)) {
                    const plv = JS_GetPropertyStr(ctx, pair, "length");
                    let pair_len: i32 = 0;
                    * = JS_ToInt32(ctx, &pair_len, plv);
                    JS_FreeValue(ctx, plv);
                    if (pair_len >= 2) {
                        const k = JS_GetPropertyUint32(ctx, pair, 0);
                        const val = JS_GetPropertyUint32(ctx, pair, 1);
                        const dk = if (dtlIsStr(k)) JS_DupValue(ctx, k) else dtlDeepDeserializeHelper(ctx, global, k);
                        const dv = dtlDeepDeserializeHelper(ctx, global, val);
                        let s_args: [2]JSValue = [dk, dv];
                        const sr = JS_Call(ctx, set_fn, m, 2, unsafe { @ptrCast(&s_args[0]) });
                        if (jsIsException(sr)) dtlClearExc(ctx) else JS_FreeValue(ctx, sr);
                        JS_FreeValue(ctx, dk);
                        JS_FreeValue(ctx, dv);
                        JS_FreeValue(ctx, k);
                        JS_FreeValue(ctx, val);
                    }
                }
                JS_FreeValue(ctx, pair);
            }
            return m;
        }
        return JS_DupValue(ctx, v);
    }
    if (std.mem.eql(u8, ts, "set")) {
        const v = JS_GetPropertyStr(ctx, dsv, "value");
        defer JS_FreeValue(ctx, v);
        if (JS_IsArray(v)) {
            const set_ctor = JS_GetPropertyStr(ctx, global, "Set");
            defer JS_FreeValue(ctx, set_ctor);
            const s = JS_CallConstructor(ctx, set_ctor, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
            if (jsIsException(s)) return s;
            const add_fn = JS_GetPropertyStr(ctx, s, "add");
            defer JS_FreeValue(ctx, add_fn);
            const lv = JS_GetPropertyStr(ctx, v, "length");
            let slen: i32 = 0;
            * = JS_ToInt32(ctx, &slen, lv);
            JS_FreeValue(ctx, lv);
            let i: i32 = 0;
            while (i < slen) : (i += 1) {
                const elem = JS_GetPropertyUint32(ctx, v, u32(i));
                const de = dtlDeepDeserializeHelper(ctx, global, elem);
                let a_args: [1]JSValue = [de];
                const ar = JS_Call(ctx, add_fn, s, 1, unsafe { @ptrCast(&a_args[0]) });
                if (jsIsException(ar)) dtlClearExc(ctx) else JS_FreeValue(ctx, ar);
                JS_FreeValue(ctx, de);
                JS_FreeValue(ctx, elem);
            }
            return s;
        }
        return JS_DupValue(ctx, v);
    }
    return JS_GetPropertyStr(ctx, dsv, "value");
}

@c fn dtlDeepDeserialize(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    return dtlDeepDeserializeHelper(ctx, global, dtlGetArg(argc, argv, 0));
}

fn dtlCheckDepth(ctx: *JSContext, seen_ws: JSValue, x: JSValue, depth: i32): bool {
    if (!dtlIsObj(x)) return true;
    if (dtlIsObj(seen_ws)) {
        const has_fn = JS_GetPropertyStr(ctx, seen_ws, "has");
        const add_fn = JS_GetPropertyStr(ctx, seen_ws, "add");
        defer JS_FreeValue(ctx, has_fn);
        defer JS_FreeValue(ctx, add_fn);
        if (JS_IsFunction(ctx, has_fn)) {
            let args: [1]JSValue = [x];
            const hr = JS_Call(ctx, has_fn, seen_ws, 1, unsafe { @ptrCast(&args[0]) });
            if (jsIsException(hr)) {
                dtlClearExc(ctx);
            } else {
                const is_seen = jsToBool(ctx, hr);
                JS_FreeValue(ctx, hr);
                if (is_seen) {
                    * = dtlThrowError(ctx, "Object reference chain is too long");
                    return false;
                }
            }
        }
        if (JS_IsFunction(ctx, add_fn)) {
            let args: [1]JSValue = [x];
            const ar = JS_Call(ctx, add_fn, seen_ws, 1, unsafe { @ptrCast(&args[0]) });
            if (jsIsException(ar)) dtlClearExc(ctx) else JS_FreeValue(ctx, ar);
        }
    }
    if (depth > 100) {
        * = dtlThrowError(ctx, "Object reference chain is too long");
        return false;
    }

    let ok = true;
    if (JS_IsArray(x)) {
        const lv = JS_GetPropertyStr(ctx, x, "length");
        let alen: i32 = 0;
        * = JS_ToInt32(ctx, &alen, lv);
        JS_FreeValue(ctx, lv);
        let i: i32 = 0;
        while (i < alen) : (i += 1) {
            const elem = JS_GetPropertyUint32(ctx, x, u32(i));
            ok = dtlCheckDepth(ctx, seen_ws, elem, depth + 1);
            JS_FreeValue(ctx, elem);
            if (!ok) break;
        }
    } else {
        let ptab: [*]JSPropertyEnum!? = null;
        let plen: u32 = 0;
        if (JS_GetOwnPropertyNames(ctx, &ptab, &plen, x, DTL_GPN_STRING_ENUM) == 0) {
            let i: u32 = 0;
            while (i < plen) : (i += 1) {
                const atom = unsafe { ptab.?[i].atom; }
                const pv = JS_GetProperty(ctx, x, atom);
                ok = dtlCheckDepth(ctx, seen_ws, pv, depth + 1);
                JS_FreeValue(ctx, pv);
                if (!ok) break;
            }
            JS_FreePropertyEnum(ctx, ptab, plen);
        }
    }

    if (dtlIsObj(seen_ws)) {
        const del_fn = JS_GetPropertyStr(ctx, seen_ws, "delete");
        defer JS_FreeValue(ctx, del_fn);
        if (JS_IsFunction(ctx, del_fn)) {
            let args: [1]JSValue = [x];
            const dr = JS_Call(ctx, del_fn, seen_ws, 1, unsafe { @ptrCast(&args[0]) });
            if (jsIsException(dr)) dtlClearExc(ctx) else JS_FreeValue(ctx, dr);
        }
    }
    return ok;
}

@c fn dtlFormatRemoteObject(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const val = dtlGetArg(argc, argv, 0);
    let return_by_value = jsToBool(ctx, dtlGetArg(argc, argv, 1));
    const ser_mode_val = dtlGetArg(argc, argv, 2);
    const max_depth_val = dtlGetArg(argc, argv, 3);

    let is_deep = false;
    if (dtlIsStr(ser_mode_val)) {
        let slen: usize = 0;
        const sp = JS_ToCStringLen2(ctx, &slen, ser_mode_val, 0);
        if (sp != null) {
            const ss = unsafe { sp.?[0..slen]; }
            if (std.mem.eql(u8, ss, "json")) return_by_value = true
            else if (std.mem.eql(u8, ss, "idOnly")) return_by_value = false
            else if (std.mem.eql(u8, ss, "deep")) is_deep = true;
            JS_FreeCString(ctx, sp);
        }
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    if (jsIsUndefined(val)) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "undefined"));
        if (is_deep) * = JS_SetPropertyStr(ctx, o, "deepSerializedValue", dtlDeepSerializeHelper(ctx, global, val, max_depth_val));
        return o;
    }
    if (jsIsNull(val)) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "object"));
        * = JS_SetPropertyStr(ctx, o, "subtype", jsNewString(ctx, "null"));
        * = JS_SetPropertyStr(ctx, o, "value", jsNull());
        if (is_deep) * = JS_SetPropertyStr(ctx, o, "deepSerializedValue", dtlDeepSerializeHelper(ctx, global, val, max_depth_val));
        return o;
    }
    if (val.tag == JS_TAG_BOOL) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "boolean"));
        * = JS_SetPropertyStr(ctx, o, "value", JS_DupValue(ctx, val));
        if (is_deep) * = JS_SetPropertyStr(ctx, o, "deepSerializedValue", dtlDeepSerializeHelper(ctx, global, val, max_depth_val));
        return o;
    }
    if (dtlIsStr(val)) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "string"));
        * = JS_SetPropertyStr(ctx, o, "value", JS_DupValue(ctx, val));
        if (is_deep) * = JS_SetPropertyStr(ctx, o, "deepSerializedValue", dtlDeepSerializeHelper(ctx, global, val, max_depth_val));
        return o;
    }
    if (dtlIsNum(val)) {
        let num: f64 = 0.0;
        * = JS_ToFloat64(ctx, &num, val);
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "number"));
        if (std.math.isNan(num)) {
            * = JS_SetPropertyStr(ctx, o, "unserializableValue", jsNewString(ctx, "NaN"));
        } else if (num == 0.0 && std.math.signbit(num)) {
            * = JS_SetPropertyStr(ctx, o, "unserializableValue", jsNewString(ctx, "-0"));
        } else if (num == std.math.inf(f64)) {
            * = JS_SetPropertyStr(ctx, o, "unserializableValue", jsNewString(ctx, "Infinity"));
        } else if (num == -std.math.inf(f64)) {
            * = JS_SetPropertyStr(ctx, o, "unserializableValue", jsNewString(ctx, "-Infinity"));
        } else {
            * = JS_SetPropertyStr(ctx, o, "value", JS_DupValue(ctx, val));
        }
        if (is_deep) * = JS_SetPropertyStr(ctx, o, "deepSerializedValue", dtlDeepSerializeHelper(ctx, global, val, max_depth_val));
        return o;
    }
    if (dtlIsSymbol(val)) {
        if (return_by_value && !is_deep) {
            const o = JS_NewObject(ctx);
            * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "undefined"));
            return o;
        }
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "symbol"));
        * = JS_SetPropertyStr(ctx, o, "description", dtlValToString(ctx, val));
        if (!return_by_value) {
            let s_args: [1]JSValue = [val];
            const oid = dtlStoreObject(ctx, global, 1, unsafe { @ptrCast(&s_args[0]) });
            * = JS_SetPropertyStr(ctx, o, "objectId", JS_DupValue(ctx, oid));
            dtlAddIsolatedOid(ctx, global, oid);
            JS_FreeValue(ctx, oid);
        }
        if (is_deep) * = JS_SetPropertyStr(ctx, o, "deepSerializedValue", dtlDeepSerializeHelper(ctx, global, val, max_depth_val));
        return o;
    }
    if (dtlIsBigInt(val)) {
        const s = dtlValToString(ctx, val);
        const alloc = std.heap.c_allocator;
        const sl = dtlToOwnedSlice(ctx, alloc, s);
        JS_FreeValue(ctx, s);
        defer if (sl.len > 0) { unsafe { alloc.free(sl); } } // QuickJS/cross-fn owned slice free
        let buf = OwnedBytes.init(alloc);
        * = buf.appendSlice(sl) catch {};
        * = buf.appendByte('n') catch {};
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "bigint"));
        * = JS_SetPropertyStr(ctx, o, "unserializableValue", jsNewString(ctx, buf.items));
        if (is_deep) * = JS_SetPropertyStr(ctx, o, "deepSerializedValue", dtlDeepSerializeHelper(ctx, global, val, max_depth_val));
        return o;
    }
    if (JS_IsFunction(ctx, val)) {
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "function"));
        * = JS_SetPropertyStr(ctx, o, "className", jsNewString(ctx, "Function"));
        * = JS_SetPropertyStr(ctx, o, "description", dtlValToString(ctx, val));
        if (!return_by_value) {
            let s_args: [1]JSValue = [val];
            const oid = dtlStoreObject(ctx, global, 1, unsafe { @ptrCast(&s_args[0]) });
            * = JS_SetPropertyStr(ctx, o, "objectId", JS_DupValue(ctx, oid));
            dtlAddIsolatedOid(ctx, global, oid);
            JS_FreeValue(ctx, oid);
        }
        if (is_deep) * = JS_SetPropertyStr(ctx, o, "deepSerializedValue", dtlDeepSerializeHelper(ctx, global, val, max_depth_val));
        return o;
    }
    if (dtlIsObj(val)) {
        const is_arr = JS_IsArray(val);
        const win_v = JS_GetPropertyStr(ctx, global, "window");
        const is_win = dtlSameVal(val, global) || (!jsIsUndefined(win_v) && dtlSameVal(val, win_v));
        JS_FreeValue(ctx, win_v);

        const class_name = if (is_win) jsNewString(ctx, "Window") else dtlGetClassNameHelper(ctx, global, val);
        const o = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "object"));
        * = JS_SetPropertyStr(ctx, o, "className", JS_DupValue(ctx, class_name));

        let subtype: []const u8 = "";
        if (is_win) subtype = "window"
        else if (is_arr) subtype = "array"
        else {
            const ntv = JS_GetPropertyStr(ctx, val, "nodeType");
            const has_nt = dtlIsNum(ntv);
            JS_FreeValue(ctx, ntv);
            if (has_nt) subtype = "node"
            else if (JS_IsDate(val)) subtype = "date"
            else if (JS_IsRegExp(val)) subtype = "regexp"
            else if (JS_IsError(val)) subtype = "error"
            else if (JS_IsMap(val)) subtype = "map"
            else if (JS_IsSet(val)) subtype = "set"
            else if (dtlIsInstanceOfGlobal(ctx, global, val, "WeakMap")) subtype = "weakmap"
            else if (dtlIsInstanceOfGlobal(ctx, global, val, "WeakSet")) subtype = "weakset"
            else if (JS_IsPromise(val)) subtype = "promise"
            else if (JS_IsArrayBuffer(val)) subtype = "arraybuffer"
            else if (JS_IsDataView(val)) subtype = "dataview"
            else if (dtlIsTypedArrayView(ctx, global, val)) subtype = "typedarray";
        }
        if (subtype.len > 0) {
            * = JS_SetPropertyStr(ctx, o, "subtype", jsNewString(ctx, subtype));
        }

        if (return_by_value && !is_deep) {
            JS_FreeValue(ctx, class_name);
            if (is_win) {
                JS_FreeValue(ctx, o);
                const wo = JS_NewObject(ctx);
                * = JS_SetPropertyStr(ctx, wo, "type", jsNewString(ctx, "object"));
                * = JS_SetPropertyStr(ctx, wo, "subtype", jsNewString(ctx, "window"));
                * = JS_SetPropertyStr(ctx, wo, "className", jsNewString(ctx, "Window"));
                * = JS_SetPropertyStr(ctx, wo, "description", jsNewString(ctx, "Window"));
                return wo;
            }
            let seen_ws = jsNull();
            const ws_ctor = JS_GetPropertyStr(ctx, global, "WeakSet");
            if (JS_IsFunction(ctx, ws_ctor)) {
                const ws = JS_CallConstructor(ctx, ws_ctor, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
                if (!jsIsException(ws)) seen_ws = ws else dtlClearExc(ctx);
            }
            JS_FreeValue(ctx, ws_ctor);
            const depth_ok = dtlCheckDepth(ctx, seen_ws, val, 0);
            JS_FreeValue(ctx, seen_ws);
            if (!depth_ok) {
                JS_FreeValue(ctx, o);
                return jsException();
            }
            if (std.mem.eql(u8, subtype, "regexp") || std.mem.eql(u8, subtype, "date")) {
                * = JS_SetPropertyStr(ctx, o, "description", dtlValToString(ctx, val));
            }
            if (!std.mem.eql(u8, subtype, "regexp")) {
                * = JS_SetPropertyStr(ctx, o, "value", JS_DupValue(ctx, val));
            }
            return o;
        }

        if (!return_by_value) {
            let s_args: [1]JSValue = [val];
            const oid = dtlStoreObject(ctx, global, 1, unsafe { @ptrCast(&s_args[0]) });
            * = JS_SetPropertyStr(ctx, o, "objectId", JS_DupValue(ctx, oid));
            dtlAddIsolatedOid(ctx, global, oid);
            JS_FreeValue(ctx, oid);
        }

        let desc_val: JSValue = undefined;
        if (std.mem.eql(u8, subtype, "regexp") || std.mem.eql(u8, subtype, "date")) {
            desc_val = dtlValToString(ctx, val);
        } else if (std.mem.eql(u8, subtype, "error")) {
            const st = JS_GetPropertyStr(ctx, val, "stack");
            const raw_s = if (dtlIsTruthy(ctx, st)) dtlValToString(ctx, st) else dtlValToString(ctx, val);
            JS_FreeValue(ctx, st);
            const alloc = std.heap.c_allocator;
            const raw_sl = dtlToOwnedSlice(ctx, alloc, raw_s);
            JS_FreeValue(ctx, raw_s);
            const rep = std.mem.replaceOwned(u8, alloc, raw_sl, "at evaluate (", "at UtilityScript.evaluate (") catch raw_sl;
            desc_val = jsNewString(ctx, rep);
            if (unsafe { @intFromPtr(rep.ptr) != @intFromPtr(raw_sl.ptr) } && rep.len > 0) unsafe { alloc.free(rep); }
            if (raw_sl.len > 0) unsafe { alloc.free(raw_sl); }
        } else if (std.mem.eql(u8, subtype, "array")) {
            const lv = JS_GetPropertyStr(ctx, val, "length");
            let alen: i32 = 0;
            * = JS_ToInt32(ctx, &alen, lv);
            JS_FreeValue(ctx, lv);
            let abuf: [48]u8 = undefined;
            const astr = std.fmt.bufPrint(abuf[0..], "Array({d})", .{ alen }) catch "Array(0)";
            desc_val = jsNewString(ctx, astr);
        } else {
            desc_val = JS_DupValue(ctx, class_name);
        }
        * = JS_SetPropertyStr(ctx, o, "description", JS_DupValue(ctx, desc_val));
        JS_FreeValue(ctx, class_name);

        if (std.mem.eql(u8, subtype, "array") && !return_by_value) {
            let ptab: [*]JSPropertyEnum!? = null;
            let plen: u32 = 0;
            if (JS_GetOwnPropertyNames(ctx, &ptab, &plen, val, DTL_GPN_STRING_ENUM) == 0) {
                const props = JS_NewArray(ctx);
                const limit: u32 = @min(plen, 100);
                let pi: u32 = 0;
                while (pi < limit) : (pi += 1) {
                    const atom = unsafe { ptab.?[pi].atom; }
                    let klen: usize = 0;
                    const kp = JS_AtomToCStringLen(ctx, &klen, atom);
                    const pk_js = if (kp != null) jsNewString(ctx, unsafe { kp.?[0..klen] }) else jsNewString(ctx, "");
                    if (kp != null) JS_FreeCString(ctx, kp);
                    const pv = JS_GetProperty(ctx, val, atom);
                    if (jsIsException(pv)) {
                        dtlClearExc(ctx);
                        JS_FreeValue(ctx, pk_js);
                        continue;
                    }
                    const p_obj = JS_NewObject(ctx);
                    * = JS_SetPropertyStr(ctx, p_obj, "name", pk_js);
                    if (jsIsNull(pv)) {
                        * = JS_SetPropertyStr(ctx, p_obj, "type", jsNewString(ctx, "object"));
                        * = JS_SetPropertyStr(ctx, p_obj, "subtype", jsNewString(ctx, "null"));
                        * = JS_SetPropertyStr(ctx, p_obj, "value", jsNewString(ctx, "null"));
                    } else if (jsIsUndefined(pv) || pv.tag == JS_TAG_BOOL || dtlIsNum(pv) || dtlIsStr(pv)) {
                        const pt = if (jsIsUndefined(pv)) "undefined" else if (pv.tag == JS_TAG_BOOL) "boolean" else if (dtlIsNum(pv)) "number" else "string";
                        * = JS_SetPropertyStr(ctx, p_obj, "type", jsNewString(ctx, pt));
                        * = JS_SetPropertyStr(ctx, p_obj, "value", dtlValToString(ctx, pv));
                    } else if (JS_IsFunction(ctx, pv)) {
                        * = JS_SetPropertyStr(ctx, p_obj, "type", jsNewString(ctx, "function"));
                        * = JS_SetPropertyStr(ctx, p_obj, "value", jsNewString(ctx, ""));
                    } else if (JS_IsArray(pv)) {
                        const plv = JS_GetPropertyStr(ctx, pv, "length");
                        let sub_len: i32 = 0;
                        * = JS_ToInt32(ctx, &sub_len, plv);
                        JS_FreeValue(ctx, plv);
                        let sbuf: [48]u8 = undefined;
                        const sstr = std.fmt.bufPrint(sbuf[0..], "Array({d})", .{ sub_len }) catch "Array(0)";
                        * = JS_SetPropertyStr(ctx, p_obj, "type", jsNewString(ctx, "object"));
                        * = JS_SetPropertyStr(ctx, p_obj, "value", jsNewString(ctx, sstr));
                    } else {
                        * = JS_SetPropertyStr(ctx, p_obj, "type", jsNewString(ctx, "object"));
                        * = JS_SetPropertyStr(ctx, p_obj, "value", jsNewString(ctx, "Object"));
                    }
                    JS_FreeValue(ctx, pv);
                    * = JS_SetPropertyUint32(ctx, props, pi, p_obj);
                }
                const preview = JS_NewObject(ctx);
                * = JS_SetPropertyStr(ctx, preview, "type", jsNewString(ctx, "object"));
                * = JS_SetPropertyStr(ctx, preview, "subtype", jsNewString(ctx, "array"));
                * = JS_SetPropertyStr(ctx, preview, "description", JS_DupValue(ctx, desc_val));
                * = JS_SetPropertyStr(ctx, preview, "overflow", jsBool(plen > 100));
                * = JS_SetPropertyStr(ctx, preview, "properties", props);
                * = JS_SetPropertyStr(ctx, o, "preview", preview);
                JS_FreePropertyEnum(ctx, ptab, plen);
            }
        }
        JS_FreeValue(ctx, desc_val);

        if (is_deep) {
            * = JS_SetPropertyStr(ctx, o, "deepSerializedValue", dtlDeepSerializeHelper(ctx, global, val, max_depth_val));
        }

        const fmt_hook = JS_GetPropertyStr(ctx, global, "__capsurf_fmt_hook");
        if (JS_IsFunction(ctx, fmt_hook)) {
            let h_args: [2]JSValue = [o, val];
            const h_res = JS_Call(ctx, fmt_hook, global, 2, unsafe { @ptrCast(&h_args[0]) });
            JS_FreeValue(ctx, fmt_hook);
            JS_FreeValue(ctx, o);
            return h_res;
        }
        JS_FreeValue(ctx, fmt_hook);
        return o;
    }

    const o = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "undefined"));
    if (is_deep) * = JS_SetPropertyStr(ctx, o, "deepSerializedValue", dtlDeepSerializeHelper(ctx, global, val, max_depth_val));
    return o;
}

@c fn dtlSafeStringify(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    const orig_stringify = unsafe { func_data[0]; }
    const v = dtlGetArg(argc, argv, 0);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const arr_ctor = JS_GetPropertyStr(ctx, global, "Array");
    const arr_proto = JS_GetPropertyStr(ctx, arr_ctor, "prototype");
    const obj_ctor = JS_GetPropertyStr(ctx, global, "Object");
    const obj_proto = JS_GetPropertyStr(ctx, obj_ctor, "prototype");
    defer JS_FreeValue(ctx, arr_ctor);
    defer JS_FreeValue(ctx, arr_proto);
    defer JS_FreeValue(ctx, obj_ctor);
    defer JS_FreeValue(ctx, obj_proto);

    let has_to_json = false;
    let saved_desc = jsUndefined();
    const hop = JS_GetPropertyStr(ctx, obj_proto, "hasOwnProperty");
    if (JS_IsFunction(ctx, hop)) {
        const tj_str = jsNewString(ctx, "toJSON");
        let h_args: [1]JSValue = [tj_str];
        const hr = JS_Call(ctx, hop, arr_proto, 1, unsafe { @ptrCast(&h_args[0]) });
        if (!jsIsException(hr)) {
            has_to_json = jsToBool(ctx, hr);
            JS_FreeValue(ctx, hr);
        } else {
            dtlClearExc(ctx);
        }
        JS_FreeValue(ctx, tj_str);
    }
    JS_FreeValue(ctx, hop);

    if (has_to_json) {
        const gopd = JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor");
        if (JS_IsFunction(ctx, gopd)) {
            const tj_str = jsNewString(ctx, "toJSON");
            let g_args: [2]JSValue = [arr_proto, tj_str];
            const dr = JS_Call(ctx, gopd, obj_ctor, 2, unsafe { @ptrCast(&g_args[0]) });
            if (!jsIsException(dr)) saved_desc = dr else dtlClearExc(ctx);
            JS_FreeValue(ctx, tj_str);
        }
        JS_FreeValue(ctx, gopd);
        const atom = JS_NewAtom(ctx, "toJSON");
        * = JS_DeleteProperty(ctx, arr_proto, atom, 0);
        JS_FreeAtom(ctx, atom);
    }

    let s_args: [1]JSValue = [v];
    const res = JS_Call(ctx, orig_stringify, global, 1, unsafe { @ptrCast(&s_args[0]) });

    if (has_to_json && dtlIsObj(saved_desc)) {
        const dp = JS_GetPropertyStr(ctx, obj_ctor, "defineProperty");
        if (JS_IsFunction(ctx, dp)) {
            const tj_str = jsNewString(ctx, "toJSON");
            let d_args: [3]JSValue = [arr_proto, tj_str, saved_desc];
            const dpr = JS_Call(ctx, dp, obj_ctor, 3, unsafe { @ptrCast(&d_args[0]) });
            if (jsIsException(dpr)) dtlClearExc(ctx) else JS_FreeValue(ctx, dpr);
            JS_FreeValue(ctx, tj_str);
        }
        JS_FreeValue(ctx, dp);
    }
    JS_FreeValue(ctx, saved_desc);
    return res;
}

@c fn dtlRestoreIsoOnSettle(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    const is_reject = magic != 0;
    const val = dtlGetArg(argc, argv, 0);
    const state = unsafe { func_data[0]; }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const rn = JS_GetPropertyStr(ctx, state, "restoredNode");
    if (jsToBool(ctx, rn)) {
        const atom = JS_NewAtom(ctx, "Node");
        * = JS_DeleteProperty(ctx, global, atom, 0);
        JS_FreeAtom(ctx, atom);
    }
    JS_FreeValue(ctx, rn);

    const rmo = JS_GetPropertyStr(ctx, state, "restoredMo");
    if (jsToBool(ctx, rmo)) {
        const atom = JS_NewAtom(ctx, "MutationObserver");
        * = JS_DeleteProperty(ctx, global, atom, 0);
        JS_FreeAtom(ctx, atom);
    }
    JS_FreeValue(ctx, rmo);

    const hse = JS_GetPropertyStr(ctx, state, "hasSavedEvent");
    if (jsToBool(ctx, hse)) {
        const se = JS_GetPropertyStr(ctx, state, "savedEvent");
        * = JS_SetPropertyStr(ctx, global, "Event", se);
    }
    JS_FreeValue(ctx, hse);

    if (is_reject) return JS_Throw(ctx, JS_DupValue(ctx, val));
    return JS_DupValue(ctx, val);
}

fn dtlRestoreIsoState(ctx: *JSContext, global: JSValue, state: JSValue) {
    const rn = JS_GetPropertyStr(ctx, state, "restoredNode");
    if (jsToBool(ctx, rn)) {
        const atom = JS_NewAtom(ctx, "Node");
        * = JS_DeleteProperty(ctx, global, atom, 0);
        JS_FreeAtom(ctx, atom);
    }
    JS_FreeValue(ctx, rn);

    const rmo = JS_GetPropertyStr(ctx, state, "restoredMo");
    if (jsToBool(ctx, rmo)) {
        const atom = JS_NewAtom(ctx, "MutationObserver");
        * = JS_DeleteProperty(ctx, global, atom, 0);
        JS_FreeAtom(ctx, atom);
    }
    JS_FreeValue(ctx, rmo);

    const hse = JS_GetPropertyStr(ctx, state, "hasSavedEvent");
    if (jsToBool(ctx, hse)) {
        const se = JS_GetPropertyStr(ctx, state, "savedEvent");
        * = JS_SetPropertyStr(ctx, global, "Event", se);
    }
    JS_FreeValue(ctx, hse);
}

@c fn dtlCallFn(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    const orig_parse = unsafe { func_data[0]; }
    const id_val = dtlGetArg(argc, argv, 0);
    const fn_decl_val = dtlGetArg(argc, argv, 1);
    const args_json_val = dtlGetArg(argc, argv, 2);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const alloc = std.heap.c_allocator;
    const id_slice = dtlToOwnedSlice(ctx, alloc, id_val);
    defer if (id_slice.len > 0) { unsafe { alloc.free(id_slice); } } // QuickJS/cross-fn owned slice free

    let g_args: [1]JSValue = [id_val];
    const target = dtlGetObject(ctx, global, 1, unsafe { @ptrCast(&g_args[0]) });
    defer JS_FreeValue(ctx, target);
    if (!dtlIsTruthy(ctx, target) && !std.mem.eql(u8, id_slice, "global") && !std.mem.eql(u8, id_slice, "globalThis")) {
        let ebuf = OwnedBytes.init(alloc);
        * = ebuf.appendSlice("Could not find object with id ") catch {};
        * = ebuf.appendSlice(id_slice) catch {};
        return dtlThrowError(ctx, ebuf.items);
    }

    const fn_decl_slice = dtlToOwnedSlice(ctx, alloc, fn_decl_val);
    defer if (fn_decl_slice.len > 0) { unsafe { alloc.free(fn_decl_slice); } } // QuickJS/cross-fn owned slice free

    let fn_val = jsUndefined();
    {
        let src_buf = OwnedBytes.init(alloc);
        * = src_buf.appendByte('(') catch {};
        * = src_buf.appendSlice(fn_decl_slice) catch {};
        * = src_buf.appendSlice(")\x00") catch {};
        if (src_buf.items.len > 0) {
            fn_val = unsafe { JS_Eval(ctx, @ptrCast(src_buf.items.ptr), src_buf.items.len - 1, "<call_fn>", 0); }
        }
    }
    if (jsIsException(fn_val)) {
        const exc = JS_GetException(ctx);
        const is_syntax = dtlIsInstanceOfGlobal(ctx, global, exc, "SyntaxError");
        if (!is_syntax) {
            return JS_Throw(ctx, exc);
        }
        JS_FreeValue(ctx, exc);

        let obj_buf = OwnedBytes.init(alloc);
        * = obj_buf.appendSlice("({") catch {};
        * = obj_buf.appendSlice(fn_decl_slice) catch {};
        * = obj_buf.appendSlice("})\x00") catch {};
        const obj_val = if (obj_buf.items.len > 0) unsafe { JS_Eval(ctx, @ptrCast(obj_buf.items.ptr), obj_buf.items.len - 1, "<call_fn_method>", 0) } else jsException();
        if (jsIsException(obj_val)) return obj_val;
        defer JS_FreeValue(ctx, obj_val);
        let ptab: [*]JSPropertyEnum!? = null;
        let plen: u32 = 0;
        if (JS_GetOwnPropertyNames(ctx, &ptab, &plen, obj_val, DTL_GPN_STRING_ENUM) == 0) {
            if (plen == 1) {
                const atom = unsafe { ptab.?[0].atom; }
                fn_val = JS_GetProperty(ctx, obj_val, atom);
            } else {
                fn_val = jsUndefined();
            }
            JS_FreePropertyEnum(ctx, ptab, plen);
        } else {
            fn_val = jsUndefined();
        }
    }
    defer JS_FreeValue(ctx, fn_val);

    if (!JS_IsFunction(ctx, fn_val)) {
        return webidlThrowTypeError(ctx, "functionDeclaration did not evaluate to a function");
    }

    const iso_set = JS_GetPropertyStr(ctx, global, "__capsurf_isolated_oids");
    defer JS_FreeValue(ctx, iso_set);
    let is_iso = false;
    if (dtlIsObj(iso_set)) {
        const has_fn = JS_GetPropertyStr(ctx, iso_set, "has");
        if (JS_IsFunction(ctx, has_fn)) {
            let h_args: [1]JSValue = [id_val];
            const hr = JS_Call(ctx, has_fn, iso_set, 1, unsafe { @ptrCast(&h_args[0]) });
            if (!jsIsException(hr)) {
                is_iso = jsToBool(ctx, hr);
                JS_FreeValue(ctx, hr);
            } else {
                dtlClearExc(ctx);
            }
        }
        JS_FreeValue(ctx, has_fn);
    }

    let raw_args = jsUndefined();
    if (dtlIsTruthy(ctx, args_json_val)) {
        let p_args: [1]JSValue = [args_json_val];
        raw_args = JS_Call(ctx, orig_parse, global, 1, unsafe { @ptrCast(&p_args[0]) });
        if (jsIsException(raw_args)) return raw_args;
    } else {
        raw_args = JS_NewArray(ctx);
    }
    defer JS_FreeValue(ctx, raw_args);

    let call_args = ManagedVec<JSValue>.init(alloc);
    defer {
        for (it of call_args.items) JS_FreeValue(ctx, it);
    }

    const rlv = JS_GetPropertyStr(ctx, raw_args, "length");
    let raw_len: i32 = 0;
    * = JS_ToInt32(ctx, &raw_len, rlv);
    JS_FreeValue(ctx, rlv);

    let ai: i32 = 0;
    while (ai < raw_len) : (ai += 1) {
        const arg_raw = JS_GetPropertyUint32(ctx, raw_args, u32(ai));
        const arg = if (dtlIsTruthy(ctx, arg_raw)) arg_raw else JS_NewObject(ctx);
        if (!dtlIsTruthy(ctx, arg_raw)) JS_FreeValue(ctx, arg_raw);
        defer JS_FreeValue(ctx, arg);

        const oid = JS_GetPropertyStr(ctx, arg, "objectId");
        if (dtlIsTruthy(ctx, oid)) {
            defer JS_FreeValue(ctx, oid);
            if (!is_iso && dtlIsObj(iso_set)) {
                const has_fn = JS_GetPropertyStr(ctx, iso_set, "has");
                if (JS_IsFunction(ctx, has_fn)) {
                    let h_args: [1]JSValue = [oid];
                    const hr = JS_Call(ctx, has_fn, iso_set, 1, unsafe { @ptrCast(&h_args[0]) });
                    if (!jsIsException(hr)) {
                        is_iso = jsToBool(ctx, hr);
                        JS_FreeValue(ctx, hr);
                    } else {
                        dtlClearExc(ctx);
                    }
                }
                JS_FreeValue(ctx, has_fn);
            }
            let r_args: [1]JSValue = [oid];
            const resolved = dtlGetObject(ctx, global, 1, unsafe { @ptrCast(&r_args[0]) });
            const oid_sl = dtlToOwnedSlice(ctx, alloc, oid);
            defer if (oid_sl.len > 0) { unsafe { alloc.free(oid_sl); } } // QuickJS/cross-fn owned slice free
            if (jsIsUndefined(resolved) && !std.mem.eql(u8, oid_sl, "global") && !std.mem.eql(u8, oid_sl, "globalThis")) {
                JS_FreeValue(ctx, resolved);
                let ebuf = OwnedBytes.init(alloc);
                * = ebuf.appendSlice("Could not find object with id ") catch {};
                * = ebuf.appendSlice(oid_sl) catch {};
                return dtlThrowError(ctx, ebuf.items);
            }
            call_args.push(resolved) catch JS_FreeValue(ctx, resolved);
            continue;
        }
        JS_FreeValue(ctx, oid);

        const unserv = JS_GetPropertyStr(ctx, arg, "unserializableValue");
        if (!jsIsUndefined(unserv)) {
            defer JS_FreeValue(ctx, unserv);
            const us = dtlToOwnedSlice(ctx, alloc, unserv);
            defer if (us.len > 0) { unsafe { alloc.free(us); } } // QuickJS/cross-fn owned slice free
            let push_v = jsUndefined();
            if (std.mem.eql(u8, us, "NaN")) push_v = jsFloat(std.math.nan(f64))
            else if (std.mem.eql(u8, us, "-0")) push_v = jsFloat(-0.0)
            else if (std.mem.eql(u8, us, "Infinity")) push_v = jsFloat(std.math.inf(f64))
            else if (std.mem.eql(u8, us, "-Infinity")) push_v = jsFloat(-std.math.inf(f64))
            else if (us.len >= 2 && us[us.len - 1] == 'n') {
                const bi_fn = JS_GetPropertyStr(ctx, global, "BigInt");
                if (JS_IsFunction(ctx, bi_fn)) {
                    const num_str = jsNewString(ctx, us[0..(us.len - 1)]);
                    let b_args: [1]JSValue = [num_str];
                    push_v = JS_Call(ctx, bi_fn, global, 1, unsafe { @ptrCast(&b_args[0]) });
                    JS_FreeValue(ctx, num_str);
                }
                JS_FreeValue(ctx, bi_fn);
            }
            call_args.push(push_v) catch JS_FreeValue(ctx, push_v);
            continue;
        }
        JS_FreeValue(ctx, unserv);

        const dsv = JS_GetPropertyStr(ctx, arg, "deepSerializedValue");
        if (!jsIsUndefined(dsv)) {
            defer JS_FreeValue(ctx, dsv);
            const dv = dtlDeepDeserializeHelper(ctx, global, dsv);
            call_args.push(dv) catch JS_FreeValue(ctx, dv);
            continue;
        }
        JS_FreeValue(ctx, dsv);

        const subt = JS_GetPropertyStr(ctx, arg, "subtype");
        if (dtlIsStr(subt)) {
            const sub_sl = dtlToOwnedSlice(ctx, alloc, subt);
            const is_re = std.mem.eql(u8, sub_sl, "regexp");
            if (sub_sl.len > 0) unsafe { alloc.free(sub_sl); }
            if (is_re) {
                const rv = JS_GetPropertyStr(ctx, arg, "value");
                if (dtlIsObj(rv)) {
                    const pat = JS_GetPropertyStr(ctx, rv, "pattern");
                    if (dtlIsStr(pat)) {
                        const fl = JS_GetPropertyStr(ctx, rv, "flags");
                        const fl_arg = if (dtlIsStr(fl)) JS_DupValue(ctx, fl) else jsNewString(ctx, "");
                        const re_ctor = JS_GetPropertyStr(ctx, global, "RegExp");
                        if (JS_IsFunction(ctx, re_ctor)) {
                            let r_args: [2]JSValue = [pat, fl_arg];
                            const re_obj = JS_CallConstructor(ctx, re_ctor, 2, unsafe { @ptrCast(&r_args[0]) });
                            JS_FreeValue(ctx, re_ctor);
                            JS_FreeValue(ctx, fl_arg);
                            JS_FreeValue(ctx, fl);
                            JS_FreeValue(ctx, pat);
                            JS_FreeValue(ctx, rv);
                            JS_FreeValue(ctx, subt);
                            call_args.push(re_obj) catch JS_FreeValue(ctx, re_obj);
                            continue;
                        }
                        JS_FreeValue(ctx, re_ctor);
                        JS_FreeValue(ctx, fl_arg);
                        JS_FreeValue(ctx, fl);
                    }
                    JS_FreeValue(ctx, pat);
                }
                JS_FreeValue(ctx, rv);
            }
        }
        JS_FreeValue(ctx, subt);

        const atom_v = JS_NewAtom(ctx, "value");
        const has_val_prop = JS_GetProperty(ctx, arg, atom_v);
        JS_FreeAtom(ctx, atom_v);
        if (!jsIsUndefined(has_val_prop)) {
            call_args.push(has_val_prop) catch JS_FreeValue(ctx, has_val_prop);
        } else {
            JS_FreeValue(ctx, has_val_prop);
            call_args.push(jsUndefined()) catch {};
        }
    }

    const iso_state = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, iso_state);
    let restored_node = false;
    let restored_mo = false;
    let has_saved_event = false;

    if (is_iso) {
        const cur_node = JS_GetPropertyStr(ctx, global, "Node");
        const orig_node = JS_GetPropertyStr(ctx, global, "__capsurf_orig_Node");
        if (jsIsUndefined(cur_node) && !jsIsUndefined(orig_node)) {
            * = JS_SetPropertyStr(ctx, global, "Node", JS_DupValue(ctx, orig_node));
            restored_node = true;
        }
        JS_FreeValue(ctx, cur_node);
        JS_FreeValue(ctx, orig_node);

        const cur_mo = JS_GetPropertyStr(ctx, global, "MutationObserver");
        const orig_mo = JS_GetPropertyStr(ctx, global, "__capsurf_orig_MutationObserver");
        if (jsIsUndefined(cur_mo) && !jsIsUndefined(orig_mo)) {
            * = JS_SetPropertyStr(ctx, global, "MutationObserver", JS_DupValue(ctx, orig_mo));
            restored_mo = true;
        }
        JS_FreeValue(ctx, cur_mo);
        JS_FreeValue(ctx, orig_mo);

        const cur_ev = JS_GetPropertyStr(ctx, global, "Event");
        const native_ev_ns = JS_GetPropertyStr(ctx, global, "__capsurf_nativeEvents");
        if (!JS_IsFunction(ctx, cur_ev) && dtlIsObj(native_ev_ns)) {
            const nat_ev = JS_GetPropertyStr(ctx, native_ev_ns, "Event");
            if (dtlIsTruthy(ctx, nat_ev)) {
                * = JS_SetPropertyStr(ctx, iso_state, "savedEvent", JS_DupValue(ctx, cur_ev));
                has_saved_event = true;
                * = JS_SetPropertyStr(ctx, global, "Event", nat_ev);
            } else {
                JS_FreeValue(ctx, nat_ev);
            }
        }
        JS_FreeValue(ctx, cur_ev);
        JS_FreeValue(ctx, native_ev_ns);
    }
    * = JS_SetPropertyStr(ctx, iso_state, "restoredNode", jsBool(restored_node));
    * = JS_SetPropertyStr(ctx, iso_state, "restoredMo", jsBool(restored_mo));
    * = JS_SetPropertyStr(ctx, iso_state, "hasSavedEvent", jsBool(has_saved_event));

    const this_arg = if (dtlIsTruthy(ctx, target)) target else global;
    const argc_call = i32(call_args.items.len);
    const argv_call: [*]const JSValue! = if (argc_call > 0) unsafe { @ptrCast(call_args.items.ptr) } else unsafe { @ptrCast(&dtl_dummy_argv[0]); }
    const res = JS_Call(ctx, fn_val, this_arg, argc_call, argv_call);
    if (jsIsException(res)) {
        dtlRestoreIsoState(ctx, global, iso_state);
        return res;
    }

    if (dtlIsObj(res)) {
        const then_fn = JS_GetPropertyStr(ctx, res, "then");
        if (JS_IsFunction(ctx, then_fn)) {
            let fdata: [1]JSValue = [iso_state];
            const on_ok = JS_NewCFunctionData2(ctx, dtlRestoreIsoOnSettle, "onFulfill", 1, 0, 1, unsafe { @ptrCast(&fdata[0]) });
            const on_err = JS_NewCFunctionData2(ctx, dtlRestoreIsoOnSettle, "onReject", 1, 1, 1, unsafe { @ptrCast(&fdata[0]) });
            let t_args: [2]JSValue = [on_ok, on_err];
            const p_res = JS_Call(ctx, then_fn, res, 2, unsafe { @ptrCast(&t_args[0]) });
            JS_FreeValue(ctx, on_ok);
            JS_FreeValue(ctx, on_err);
            JS_FreeValue(ctx, then_fn);
            JS_FreeValue(ctx, res);
            return p_res;
        }
        JS_FreeValue(ctx, then_fn);
    }

    dtlRestoreIsoState(ctx, global, iso_state);
    return res;
}

@c fn dtlFontsGetter(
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
    return JS_DupValue(ctx, unsafe { func_data[0] });
}

@c fn dtlFontsCheck(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsBool(true);
}

@c fn dtlFontsLoad(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const p_ctor = JS_GetPropertyStr(ctx, global, "Promise");
    defer JS_FreeValue(ctx, p_ctor);
    const res_fn = JS_GetPropertyStr(ctx, p_ctor, "resolve");
    defer JS_FreeValue(ctx, res_fn);
    if (JS_IsFunction(ctx, res_fn)) {
        const arr = JS_NewArray(ctx);
        let args: [1]JSValue = [arr];
        const p = JS_Call(ctx, res_fn, p_ctor, 1, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, arr);
        return p;
    }
    return jsUndefined();
}

@c fn dtlNoop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

@c fn dtlScrollIntoViewWrapper(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const orig_siv = unsafe { func_data[0]; }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    * = JS_SetPropertyStr(ctx, global, "__capsurf_ignore_sticky", jsBool(true));
    let s_args: [1]JSValue = [dtlGetArg(argc, argv, 0)];
    const res = JS_Call(ctx, orig_siv, this_val, 1, unsafe { @ptrCast(&s_args[0]) });
    * = JS_SetPropertyStr(ctx, global, "__capsurf_ignore_sticky", jsBool(false));
    const chk_lazy = JS_GetPropertyStr(ctx, global, "__capsurf_checkLazyIframes");
    if (JS_IsFunction(ctx, chk_lazy)) {
        let l_args: [1]JSValue = [this_val];
        const lres = JS_Call(ctx, chk_lazy, global, 1, unsafe { @ptrCast(&l_args[0]) });
        if (jsIsException(lres)) dtlClearExc(ctx);
        JS_FreeValue(ctx, lres);
    }
    JS_FreeValue(ctx, chk_lazy);
    return res;
}

fn dtlRegisterRemoteObjects(ctx: *JSContext, global: JSValue) {
    const ro = JS_GetPropertyStr(ctx, global, "__capsurf_remote_objects");
    if (!dtlIsTruthy(ctx, ro)) {
        const map_ctor = JS_GetPropertyStr(ctx, global, "Map");
        if (JS_IsFunction(ctx, map_ctor)) {
            const m = JS_CallConstructor(ctx, map_ctor, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
            if (!jsIsException(m)) {
                * = JS_SetPropertyStr(ctx, global, "__capsurf_remote_objects", m);
            } else {
                dtlClearExc(ctx);
            }
        }
        JS_FreeValue(ctx, map_ctor);
        * = JS_SetPropertyStr(ctx, global, "__capsurf_next_object_id", jsInt(1));
    }
    JS_FreeValue(ctx, ro);

    * = JS_SetPropertyStr(ctx, global, "__capsurf_store_object", JS_NewCFunction2(ctx, dtlStoreObject, "__capsurf_store_object", 1, JS_CFUNC_generic, 0));
    * = JS_SetPropertyStr(ctx, global, "__capsurf_get_object", JS_NewCFunction2(ctx, dtlGetObject, "__capsurf_get_object", 1, JS_CFUNC_generic, 0));
    * = JS_SetPropertyStr(ctx, global, "__capsurf_get_class_name", JS_NewCFunction2(ctx, dtlGetClassName, "__capsurf_get_class_name", 1, JS_CFUNC_generic, 0));
    * = JS_SetPropertyStr(ctx, global, "__capsurf_deep_serialize", JS_NewCFunction2(ctx, dtlDeepSerialize, "__capsurf_deep_serialize", 2, JS_CFUNC_generic, 0));
    * = JS_SetPropertyStr(ctx, global, "__capsurf_deep_deserialize", JS_NewCFunction2(ctx, dtlDeepDeserialize, "__capsurf_deep_deserialize", 1, JS_CFUNC_generic, 0));
    * = JS_SetPropertyStr(ctx, global, "__capsurf_format_remote_object", JS_NewCFunction2(ctx, dtlFormatRemoteObject, "__capsurf_format_remote_object", 4, JS_CFUNC_generic, 0));

    const json_obj = JS_GetPropertyStr(ctx, global, "JSON");
    const orig_parse = JS_GetPropertyStr(ctx, json_obj, "parse");
    const orig_stringify = JS_GetPropertyStr(ctx, json_obj, "stringify");
    JS_FreeValue(ctx, json_obj);

    let ss_data: [1]JSValue = [orig_stringify];
    * = JS_SetPropertyStr(ctx, global, "__capsurf_safe_stringify", JS_NewCFunctionData2(ctx, dtlSafeStringify, "__capsurf_safe_stringify", 1, 0, 1, unsafe { @ptrCast(&ss_data[0]) }));
    JS_FreeValue(ctx, orig_stringify);

    let cf_data: [1]JSValue = [orig_parse];
    * = JS_SetPropertyStr(ctx, global, "__capsurf_call_fn", JS_NewCFunctionData2(ctx, dtlCallFn, "__capsurf_call_fn", 3, 0, 1, unsafe { @ptrCast(&cf_data[0]) }));
    JS_FreeValue(ctx, orig_parse);

    // document.fonts fallback
    const doc = JS_GetPropertyStr(ctx, global, "document");
    if (dtlIsObj(doc)) {
        const cur_fonts = JS_GetPropertyStr(ctx, doc, "fonts");
        const has_fonts = dtlIsTruthy(ctx, cur_fonts);
        JS_FreeValue(ctx, cur_fonts);
        if (!has_fonts) {
            const p_ctor = JS_GetPropertyStr(ctx, global, "Promise");
            const res_fn = JS_GetPropertyStr(ctx, p_ctor, "resolve");
            let ready_p = jsUndefined();
            if (JS_IsFunction(ctx, res_fn)) {
                ready_p = JS_Call(ctx, res_fn, p_ctor, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
                if (jsIsException(ready_p)) {
                    dtlClearExc(ctx);
                    ready_p = jsUndefined();
                }
            }
            JS_FreeValue(ctx, res_fn);
            JS_FreeValue(ctx, p_ctor);

            const fonts_obj = JS_NewObject(ctx);
            * = JS_SetPropertyStr(ctx, fonts_obj, "status", jsNewString(ctx, "loaded"));
            * = JS_SetPropertyStr(ctx, fonts_obj, "size", jsInt(0));
            * = JS_SetPropertyStr(ctx, fonts_obj, "ready", ready_p);
            * = JS_SetPropertyStr(ctx, fonts_obj, "check", JS_NewCFunction2(ctx, dtlFontsCheck, "check", 0, JS_CFUNC_generic, 0));
            * = JS_SetPropertyStr(ctx, fonts_obj, "load", JS_NewCFunction2(ctx, dtlFontsLoad, "load", 0, JS_CFUNC_generic, 0));
            * = JS_SetPropertyStr(ctx, fonts_obj, "forEach", JS_NewCFunction2(ctx, dtlNoop, "forEach", 0, JS_CFUNC_generic, 0));

            let fg_data: [1]JSValue = [fonts_obj];
            const fg = JS_NewCFunctionData2(ctx, dtlFontsGetter, "get fonts", 0, 0, 1, unsafe { @ptrCast(&fg_data[0]) });
            const atom = JS_NewAtom(ctx, "fonts");
            const rc = JS_DefinePropertyGetSet(ctx, doc, atom, fg, jsUndefined(), JS_PROP_CONFIGURABLE);
            if (rc < 0) dtlClearExc(ctx);
            JS_FreeAtom(ctx, atom);
            JS_FreeValue(ctx, fonts_obj);
        }
    }
    JS_FreeValue(ctx, doc);

    // Element.prototype.scrollIntoView wrapper
    const el_ctor = JS_GetPropertyStr(ctx, global, "Element");
    if (dtlIsObj(el_ctor) || JS_IsFunction(ctx, el_ctor)) {
        const el_proto = JS_GetPropertyStr(ctx, el_ctor, "prototype");
        if (dtlIsObj(el_proto)) {
            const orig_siv = JS_GetPropertyStr(ctx, el_proto, "scrollIntoView");
            if (JS_IsFunction(ctx, orig_siv)) {
                let siv_data: [1]JSValue = [orig_siv];
                const wrapped_siv = JS_NewCFunctionData2(ctx, dtlScrollIntoViewWrapper, "scrollIntoView", 1, 0, 1, unsafe { @ptrCast(&siv_data[0]) });
                * = JS_SetPropertyStr(ctx, el_proto, "scrollIntoView", wrapped_siv);
            }
            JS_FreeValue(ctx, orig_siv);
        }
        JS_FreeValue(ctx, el_proto);
    }
    JS_FreeValue(ctx, el_ctor);
}

// ============================================================================
// Part 2: getComputedStyle Proxy & DOM/CSS Patches
// ============================================================================

fn dtlLookupNamedColor(s: []const u8): ([]const u8)? {
    if (std.mem.eql(u8, s, "crimson")) return "rgb(220, 20, 60)";
    if (std.mem.eql(u8, s, "navy")) return "rgb(0, 0, 128)";
    if (std.mem.eql(u8, s, "red")) return "rgb(255, 0, 0)";
    if (std.mem.eql(u8, s, "green")) return "rgb(0, 128, 0)";
    if (std.mem.eql(u8, s, "blue")) return "rgb(0, 0, 255)";
    if (std.mem.eql(u8, s, "black")) return "rgb(0, 0, 0)";
    if (std.mem.eql(u8, s, "white")) return "rgb(255, 255, 255)";
    if (std.mem.eql(u8, s, "gray") || std.mem.eql(u8, s, "grey")) return "rgb(128, 128, 128)";
    if (std.mem.eql(u8, s, "orange")) return "rgb(255, 165, 0)";
    if (std.mem.eql(u8, s, "purple")) return "rgb(128, 0, 128)";
    if (std.mem.eql(u8, s, "pink")) return "rgb(255, 192, 203)";
    if (std.mem.eql(u8, s, "yellow")) return "rgb(255, 255, 0)";
    if (std.mem.eql(u8, s, "cyan") || std.mem.eql(u8, s, "aqua")) return "rgb(0, 255, 255)";
    if (std.mem.eql(u8, s, "magenta") || std.mem.eql(u8, s, "fuchsia")) return "rgb(255, 0, 255)";
    if (std.mem.eql(u8, s, "teal")) return "rgb(0, 128, 128)";
    if (std.mem.eql(u8, s, "indigo")) return "rgb(75, 0, 130)";
    if (std.mem.eql(u8, s, "violet")) return "rgb(238, 130, 238)";
    if (std.mem.eql(u8, s, "tomato")) return "rgb(255, 99, 71)";
    if (std.mem.eql(u8, s, "coral")) return "rgb(255, 127, 80)";
    if (std.mem.eql(u8, s, "gold")) return "rgb(255, 215, 0)";
    if (std.mem.eql(u8, s, "lime")) return "rgb(0, 255, 0)";
    if (std.mem.eql(u8, s, "olive")) return "rgb(128, 128, 0)";
    if (std.mem.eql(u8, s, "maroon")) return "rgb(128, 0, 0)";
    if (std.mem.eql(u8, s, "silver")) return "rgb(192, 192, 192)";
    if (std.mem.eql(u8, s, "rebeccapurple")) return "rgb(102, 51, 153)";
    if (std.mem.eql(u8, s, "dodgerblue")) return "rgb(30, 144, 255)";
    if (std.mem.eql(u8, s, "steelblue")) return "rgb(70, 130, 180)";
    return null;
}

fn dtlNormColor(alloc: std.mem.Allocator, raw: []const u8): []u8 {
    const trimmed = dtlTrimAscii(raw);
    if (trimmed.len == 0) {
        let empty: [0]u8 = [];
        return empty[0..0];
    }
    let low = unsafe { alloc.alloc(u8, trimmed.len) } catch {
        let empty: [0]u8 = [];
        return empty[0..0];
    };
    defer unsafe { alloc.free(low); } // QuickJS/cross-fn owned slice free
    let i: usize = 0;
    while (i < trimmed.len) : (i += 1) low[i] = std.ascii.toLower(trimmed[i]);

    if (std.mem.eql(u8, low, "auto")) {
        return unsafe { alloc.dupe(u8, "auto") } catch {
            let empty: [0]u8 = [];
            return empty[0..0];
        };
    }
    if (named := dtlLookupNamedColor(low)) {
        return unsafe { alloc.dupe(u8, named) } catch {
            let empty: [0]u8 = [];
            return empty[0..0];
        };
    }
    if (low[0] == '#') {
        const h = low[1..];
        if (h.len == 3) {
            const r = dtlParseHexByte(h[0], h[0]);
            const g = dtlParseHexByte(h[1], h[1]);
            const b = dtlParseHexByte(h[2], h[2]);
            if (r >= 0 && g >= 0 && b >= 0) {
                return std.fmt.allocPrint(alloc, "rgb({d}, {d}, {d})", .{ r, g, b }) catch {
                    let empty: [0]u8 = [];
                    return empty[0..0];
                };
            }
        } else if (h.len == 6) {
            const r = dtlParseHexByte(h[0], h[1]);
            const g = dtlParseHexByte(h[2], h[3]);
            const b = dtlParseHexByte(h[4], h[5]);
            if (r >= 0 && g >= 0 && b >= 0) {
                return std.fmt.allocPrint(alloc, "rgb({d}, {d}, {d})", .{ r, g, b }) catch {
                    let empty: [0]u8 = [];
                    return empty[0..0];
                };
            }
        }
    }
    return unsafe { alloc.dupe(u8, trimmed) } catch {
        let empty: [0]u8 = [];
        return empty[0..0];
    };
}

fn dtlCsGetPropValue(ctx: *JSContext, alloc: std.mem.Allocator, cs: JSValue, prop_name: [*c]const u8): []u8 {
    let empty: [0]u8 = [];
    if (!dtlIsObj(cs)) return empty[0..0];
    const gpv = JS_GetPropertyStr(ctx, cs, "getPropertyValue");
    defer JS_FreeValue(ctx, gpv);
    if (!JS_IsFunction(ctx, gpv)) return empty[0..0];
    let args: [1]JSValue = [JS_NewStringLen(ctx, prop_name, std.mem.len(prop_name))];
    defer JS_FreeValue(ctx, args[0]);
    const res = JS_Call(ctx, gpv, cs, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        dtlClearExc(ctx);
        return empty[0..0];
    }
    defer JS_FreeValue(ctx, res);
    if (jsIsNull(res) || jsIsUndefined(res)) return empty[0..0];
    return dtlToOwnedSlice(ctx, alloc, res);
}

fn dtlResolveAccent(ctx: *JSContext, global: JSValue, orig_gcs: JSValue, el: JSValue, cs: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    const direct = dtlCsGetPropValue(ctx, alloc, cs, "accent-color");
    defer if (direct.len > 0) { unsafe { alloc.free(direct); } } // QuickJS/cross-fn owned slice free
    const direct_t = dtlTrimAscii(direct);
    if (direct_t.len > 0 && !dtlAsciiLowerEql(direct_t, "auto")) {
        const nc = dtlNormColor(alloc, direct);
        defer if (nc.len > 0) { unsafe { alloc.free(nc); } } // QuickJS/cross-fn owned slice free
        return jsNewString(ctx, nc);
    }
    if (dtlIsObj(el)) {
        const inline_st = JS_GetPropertyStr(ctx, el, "style");
        if (dtlIsObj(inline_st)) {
            const iv = dtlCsGetPropValue(ctx, alloc, inline_st, "accent-color");
            JS_FreeValue(ctx, inline_st);
            defer if (iv.len > 0) { unsafe { alloc.free(iv); } } // QuickJS/cross-fn owned slice free
            const iv_t = dtlTrimAscii(iv);
            if (dtlAsciiLowerEql(iv_t, "auto") || dtlAsciiLowerEql(iv_t, "initial")) {
                return jsNewString(ctx, "auto");
            }
        } else {
            JS_FreeValue(ctx, inline_st);
        }
    }

    let p = if (dtlIsObj(el)) JS_GetPropertyStr(ctx, el, "parentElement") else jsNull();
    while (dtlIsObj(p)) {
        let g_args: [1]JSValue = [p];
        const pcs = JS_Call(ctx, orig_gcs, global, 1, unsafe { @ptrCast(&g_args[0]) });
        if (!jsIsException(pcs)) {
            const pv = dtlCsGetPropValue(ctx, alloc, pcs, "accent-color");
            JS_FreeValue(ctx, pcs);
            const pv_t = dtlTrimAscii(pv);
            if (pv_t.len > 0 && !dtlAsciiLowerEql(pv_t, "auto")) {
                const nc = dtlNormColor(alloc, pv);
                unsafe { alloc.free(pv); }
                JS_FreeValue(ctx, p);
                const out = jsNewString(ctx, nc);
                if (nc.len > 0) unsafe { alloc.free(nc); }
                return out;
            }
            if (pv.len > 0) unsafe { alloc.free(pv); }
        } else {
            dtlClearExc(ctx);
        }
        const next_p = JS_GetPropertyStr(ctx, p, "parentElement");
        JS_FreeValue(ctx, p);
        p = next_p;
    }
    JS_FreeValue(ctx, p);

    let tbuf: [64]u8 = undefined;
    const tag = tbuf[0..dtlGetTagLower(ctx, el, &tbuf)];
    if (std.mem.eql(u8, tag, "input")) {
        const tp = dtlGetAttrSlice(ctx, alloc, el, "type");
        defer if (tp.len > 0) { unsafe { alloc.free(tp); } } // QuickJS/cross-fn owned slice free
        if (dtlAsciiLowerEql(dtlTrimAscii(tp), "range")) {
            const doc = JS_GetPropertyStr(ctx, global, "document");
            defer JS_FreeValue(ctx, doc);
            if (dtlIsObj(doc)) {
                const qsa = JS_GetPropertyStr(ctx, doc, "querySelectorAll");
                defer JS_FreeValue(ctx, qsa);
                if (JS_IsFunction(ctx, qsa)) {
                    const sel_arg = jsNewString(ctx, "style");
                    let q_args: [1]JSValue = [sel_arg];
                    const styles = JS_Call(ctx, qsa, doc, 1, unsafe { @ptrCast(&q_args[0]) });
                    JS_FreeValue(ctx, sel_arg);
                    if (!jsIsException(styles)) {
                        defer JS_FreeValue(ctx, styles);
                        const lv = JS_GetPropertyStr(ctx, styles, "length");
                        let slen: i32 = 0;
                        * = JS_ToInt32(ctx, &slen, lv);
                        JS_FreeValue(ctx, lv);
                        let found: []u8 = dtlEmptyU8();
                        defer if (found.len > 0) { unsafe { alloc.free(found); } } // QuickJS/cross-fn owned slice free
                        const matches_fn = JS_GetPropertyStr(ctx, el, "matches");
                        defer JS_FreeValue(ctx, matches_fn);
                        let si: i32 = 0;
                        while (si < slen) : (si += 1) {
                            const st = JS_GetPropertyUint32(ctx, styles, u32(si));
                            const tc = JS_GetPropertyStr(ctx, st, "textContent");
                            const txt = if (dtlIsTruthy(ctx, tc)) dtlToOwnedSlice(ctx, alloc, tc) else dtlEmptyU8();
                            JS_FreeValue(ctx, tc);
                            JS_FreeValue(ctx, st);
                            defer if (txt.len > 0) { unsafe { alloc.free(txt); } } // QuickJS/cross-fn owned slice free

                            let pos: usize = 0;
                            while (pos < txt.len) {
                                const ob = std.mem.indexOfScalarPos(u8, txt, pos, '{') orelse break;
                                const cb = std.mem.indexOfScalarPos(u8, txt, ob + 1, '}') orelse break;
                                const sel_hdr = txt[pos..ob];
                                const body = txt[(ob + 1)..cb];
                                pos = cb + 1;
                                if (std.mem.indexOfScalar(u8, sel_hdr, '}') != null) continue;
                                if (std.mem.indexOfScalar(u8, body, '{') != null) continue;

                                let matched = false;
                                let sit = std.mem.splitScalar(u8, sel_hdr, ',');
                                while (raw_sel := sit.next()) {
                                    const s = dtlTrimAscii(raw_sel);
                                    const thumb_idx = std.mem.indexOf(u8, s, "::-webkit-slider-thumb") orelse std.mem.indexOf(u8, s, "::-moz-range-thumb");
                                    if (tidx := thumb_idx) {
                                        const base_s = dtlTrimAscii(s[0..tidx]);
                                        const use_s = if (base_s.len > 0) base_s else "*";
                                        if (JS_IsFunction(ctx, matches_fn)) {
                                            const bjs = jsNewString(ctx, use_s);
                                            let m_args: [1]JSValue = [bjs];
                                            const mr = JS_Call(ctx, matches_fn, el, 1, unsafe { @ptrCast(&m_args[0]) });
                                            JS_FreeValue(ctx, bjs);
                                            if (!jsIsException(mr)) {
                                                matched = jsToBool(ctx, mr);
                                                JS_FreeValue(ctx, mr);
                                            } else {
                                                dtlClearExc(ctx);
                                            }
                                        }
                                        if (matched) break;
                                    }
                                }
                                if (matched) {
                                    let dit = std.mem.splitScalar(u8, body, ';');
                                    while (decl := dit.next()) {
                                        const col = std.mem.indexOfScalar(u8, decl, ':') orelse continue;
                                        const pn = dtlTrimAscii(decl[0..col]);
                                        if (dtlAsciiLowerEql(pn, "background-color") || dtlAsciiLowerEql(pn, "background")) {
                                            const raw_pv = dtlTrimAscii(decl[(col + 1)..]);
                                            const pv_clean = std.mem.replaceOwned(u8, alloc, raw_pv, "!important", "") catch raw_pv;
                                            const nc = dtlNormColor(alloc, pv_clean);
                                            if (unsafe { @intFromPtr(pv_clean.ptr) != @intFromPtr(raw_pv.ptr) } && pv_clean.len > 0) unsafe { alloc.free(pv_clean); }
                                            if (nc.len > 0 && !std.mem.eql(u8, nc, "auto")) {
                                                if (found.len > 0) unsafe { alloc.free(found); }
                                                found = nc;
                                            } else if (nc.len > 0) {
                                                unsafe { alloc.free(nc); }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                        if (found.len > 0) return jsNewString(ctx, found);
                    } else {
                        dtlClearExc(ctx);
                    }
                }
            }
        }
    }
    return jsNewString(ctx, "auto");
}

fn dtlHasContainerRules(ctx: *JSContext, global: JSValue): bool {
    const doc = JS_GetPropertyStr(ctx, global, "document");
    defer JS_FreeValue(ctx, doc);
    if (!dtlIsObj(doc)) return false;
    const qsa = JS_GetPropertyStr(ctx, doc, "querySelectorAll");
    defer JS_FreeValue(ctx, qsa);
    if (!JS_IsFunction(ctx, qsa)) return false;
    const s_arg = jsNewString(ctx, "style");
    let args: [1]JSValue = [s_arg];
    const styles = JS_Call(ctx, qsa, doc, 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, s_arg);
    if (jsIsException(styles)) {
        dtlClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, styles);
    const lv = JS_GetPropertyStr(ctx, styles, "length");
    let slen: i32 = 0;
    * = JS_ToInt32(ctx, &slen, lv);
    JS_FreeValue(ctx, lv);
    const alloc = std.heap.c_allocator;
    let i: i32 = 0;
    while (i < slen) : (i += 1) {
        const st = JS_GetPropertyUint32(ctx, styles, u32(i));
        const tc = JS_GetPropertyStr(ctx, st, "textContent");
        const txt = if (dtlIsTruthy(ctx, tc)) dtlToOwnedSlice(ctx, alloc, tc) else dtlEmptyU8();
        JS_FreeValue(ctx, tc);
        JS_FreeValue(ctx, st);
        const has = std.mem.indexOf(u8, txt, "@container") != null;
        if (txt.len > 0) unsafe { alloc.free(txt); }
        if (has) return true;
    }
    return false;
}

fn dtlHasTransitionRules(ctx: *JSContext, global: JSValue): bool {
    const doc = JS_GetPropertyStr(ctx, global, "document");
    defer JS_FreeValue(ctx, doc);
    if (!dtlIsObj(doc)) return false;
    const qsa = JS_GetPropertyStr(ctx, doc, "querySelectorAll");
    defer JS_FreeValue(ctx, qsa);
    if (!JS_IsFunction(ctx, qsa)) return false;
    const s_arg = jsNewString(ctx, "style");
    let args: [1]JSValue = [s_arg];
    const styles = JS_Call(ctx, qsa, doc, 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, s_arg);
    if (jsIsException(styles)) {
        dtlClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, styles);
    const lv = JS_GetPropertyStr(ctx, styles, "length");
    let slen: i32 = 0;
    * = JS_ToInt32(ctx, &slen, lv);
    JS_FreeValue(ctx, lv);
    const alloc = std.heap.c_allocator;
    let i: i32 = 0;
    while (i < slen) : (i += 1) {
        const st = JS_GetPropertyUint32(ctx, styles, u32(i));
        const tc = JS_GetPropertyStr(ctx, st, "textContent");
        const txt = if (dtlIsTruthy(ctx, tc)) dtlToOwnedSlice(ctx, alloc, tc) else dtlEmptyU8();
        JS_FreeValue(ctx, tc);
        JS_FreeValue(ctx, st);
        const has = std.mem.indexOf(u8, txt, "transition") != null;
        if (txt.len > 0) unsafe { alloc.free(txt); }
        if (has) return true;
    }
    return false;
}

fn dtlCpProp(ctx: *JSContext, global: JSValue, el: JSValue, name: []const u8): JSValue {
    const nid = dtlGetNid(ctx, el);
    if (nid <= 0) return jsNewString(ctx, "");
    const gcp = JS_GetPropertyStr(ctx, global, "__capsurf_get_computed_prop");
    defer JS_FreeValue(ctx, gcp);
    if (!JS_IsFunction(ctx, gcp)) return jsNewString(ctx, "");
    const n_js = jsNewString(ctx, name);
    let args: [2]JSValue = [jsInt(nid), n_js];
    const res = JS_Call(ctx, gcp, global, 2, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, n_js);
    if (jsIsException(res)) {
        dtlClearExc(ctx);
        return jsNewString(ctx, "");
    }
    if (!dtlIsTruthy(ctx, res)) {
        JS_FreeValue(ctx, res);
        return jsNewString(ctx, "");
    }
    return res;
}

fn dtlIsCssWideKeyword(s: []const u8): bool {
    const t = dtlTrimAscii(s);
    return dtlAsciiLowerEql(t, "initial") || dtlAsciiLowerEql(t, "unset") || dtlAsciiLowerEql(t, "inherit") || dtlAsciiLowerEql(t, "revert") || dtlAsciiLowerEql(t, "revert-layer");
}

fn dtlDecodeNumEntities(alloc: std.mem.Allocator, s: []const u8): []u8 {
    if (std.mem.indexOf(u8, s, "&#") == null) {
        return unsafe { alloc.dupe(u8, s) } catch {
            let empty: [0]u8 = [];
            return empty[0..0];
        };
    }
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        if (i + 3 < s.len && s[i] == '&' && s[i + 1] == '#') {
            if (s[i + 2] == 'x' || s[i + 2] == 'X') {
                let j = i + 3;
                let cp_hex: u32 = 0;
                let count: usize = 0;
                while (j < s.len) : (j += 1) {
                    const d = dtlHexDigit(s[j]);
                    if (d < 0) break;
                    cp_hex = (cp_hex << 4) | u32(d);
                    count += 1;
                }
                if (count > 0 && j < s.len && s[j] == ';' && cp_hex <= 0x10FFFF) {
                    let ubuf: [4]u8 = undefined;
                    const ulen = std.unicode.utf8Encode(@intCast(cp_hex), ubuf[0..]) catch 0;
                    if (ulen > 0) {
                        * = out.appendSlice(ubuf[0..ulen]) catch {};
                        i = j + 1;
                        continue;
                    }
                }
            } else {
                let j = i + 2;
                let cp_dec: u32 = 0;
                let count: usize = 0;
                while (j < s.len && s[j] >= '0' && s[j] <= '9') : (j += 1) {
                    cp_dec = cp_dec * 10 + u32(s[j] - '0');
                    count += 1;
                }
                if (count > 0 && j < s.len && s[j] == ';' && cp_dec <= 0x10FFFF) {
                    let ubuf: [4]u8 = undefined;
                    const ulen = std.unicode.utf8Encode(@intCast(cp_dec), ubuf[0..]) catch 0;
                    if (ulen > 0) {
                        * = out.appendSlice(ubuf[0..ulen]) catch {};
                        i = j + 1;
                        continue;
                    }
                }
            }
        }
        * = out.appendByte(s[i]) catch {};
        i += 1;
    }
    return out.toOwnedSlice() catch {
        let empty: [0]u8 = [];
        return empty[0..0];
    };
}

fn dtlNextCodepointLossy(s: []const u8, idx: *usize): u21? {
    if (idx.* >= s.len) return null;
    const b0 = s[idx.*];
    const seq_len = std.unicode.utf8ByteSequenceLength(b0) catch {
        idx.* += 1;
        return 0xFFFD;
    };
    if (idx.* + seq_len > s.len) {
        idx.* += 1;
        return 0xFFFD;
    }
    const cp = std.unicode.utf8Decode(s[idx.* .. idx.* + seq_len]) catch {
        const step: usize = if (seq_len == 3 && b0 == 0xED && s[idx.* + 1] >= 0xA0 && s[idx.* + 1] <= 0xBF) 3 else 1;
        idx.* += step;
        return 0xFFFD;
    };
    idx.* += seq_len;
    return cp;
}

fn dtlFirstStrongDir(alloc: std.mem.Allocator, raw: []const u8): ([]const u8)? {
    if (raw.len == 0) return null;
    const decoded = dtlDecodeNumEntities(alloc, raw);
    defer if (decoded.len > 0) { unsafe { alloc.free(decoded); } } // QuickJS/cross-fn owned slice free
    let idx: usize = 0;
    while (cp := dtlNextCodepointLossy(decoded, &idx)) {
        if ((cp >= 0x0590 && cp <= 0x08FF) || (cp >= 0xFB1D && cp <= 0xFDFF) || (cp >= 0xFE70 && cp <= 0xFEFF) || (cp >= 0x10800 && cp <= 0x10FFF) || (cp >= 0x1E800 && cp <= 0x1EFFF)) {
            return "rtl";
        }
        if ((cp >= 0x0041 && cp <= 0x005A) || (cp >= 0x0061 && cp <= 0x007A) || (cp >= 0x00C0 && cp <= 0x02B8) || (cp >= 0x0370 && cp <= 0x058F) || (cp >= 0x0900 && cp <= 0x1FFF) || (cp >= 0x2C00 && cp <= 0x2DFF) || (cp >= 0x3040 && cp <= 0xA4CF) || (cp >= 0xAC00 && cp <= 0xD7AF)) {
            return "ltr";
        }
    }
    return null;
}

fn dtlFormDirAuto(ctx: *JSContext, el: JSValue): ([]const u8)? {
    if (!dtlIsObj(el)) return null;
    const nt_v = JS_GetPropertyStr(ctx, el, "nodeType");
    let nt: i32 = 0;
    const is_el = dtlIsNum(nt_v) && JS_ToInt32(ctx, &nt, nt_v) == 0 && nt == 1;
    JS_FreeValue(ctx, nt_v);
    if (!is_el) return null;

    let tbuf: [64]u8 = undefined;
    const tag = tbuf[0..dtlGetTagLower(ctx, el, &tbuf)];
    const alloc = std.heap.c_allocator;

    if (std.mem.eql(u8, tag, "input")) {
        const tp_attr = dtlGetAttrSlice(ctx, alloc, el, "type");
        let tp_s: []const u8 = dtlTrimAscii(tp_attr);
        let tp_prop: []u8 = dtlEmptyU8();
        defer if (tp_attr.len > 0) { unsafe { alloc.free(tp_attr); } } // QuickJS/cross-fn owned slice free
        defer if (tp_prop.len > 0) { unsafe { alloc.free(tp_prop); } } // QuickJS/cross-fn owned slice free
        if (tp_s.len == 0) {
            const tv = JS_GetPropertyStr(ctx, el, "type");
            if (dtlIsTruthy(ctx, tv)) tp_prop = dtlToOwnedSlice(ctx, alloc, tv);
            JS_FreeValue(ctx, tv);
            tp_s = dtlTrimAscii(tp_prop);
            if (tp_s.len == 0) tp_s = "text";
        }
        const da_raw = dtlGetAttrSlice(ctx, alloc, el, "dir");
        defer if (da_raw.len > 0) { unsafe { alloc.free(da_raw); } } // QuickJS/cross-fn owned slice free
        const da = dtlTrimAscii(da_raw);

        if (dtlAsciiLowerEql(da, "auto")) {
            if (dtlAsciiLowerEql(tp_s, "text") || dtlAsciiLowerEql(tp_s, "search") || dtlAsciiLowerEql(tp_s, "tel") || dtlAsciiLowerEql(tp_s, "url") || dtlAsciiLowerEql(tp_s, "email") || dtlAsciiLowerEql(tp_s, "password") || dtlAsciiLowerEql(tp_s, "submit") || dtlAsciiLowerEql(tp_s, "reset") || dtlAsciiLowerEql(tp_s, "button") || dtlAsciiLowerEql(tp_s, "hidden")) {
                const vd = JS_GetPropertyStr(ctx, el, "_valueDirty");
                const is_dirty = jsToBool(ctx, vd);
                JS_FreeValue(ctx, vd);
                let val_sl: []u8 = dtlEmptyU8();
                defer if (val_sl.len > 0) { unsafe { alloc.free(val_sl); } } // QuickJS/cross-fn owned slice free
                if (is_dirty) {
                    const vv = JS_GetPropertyStr(ctx, el, "value");
                    if (dtlIsTruthy(ctx, vv)) val_sl = dtlToOwnedSlice(ctx, alloc, vv);
                    JS_FreeValue(ctx, vv);
                } else {
                    val_sl = dtlGetAttrSlice(ctx, alloc, el, "value");
                    if (val_sl.len == 0) {
                        const vv = JS_GetPropertyStr(ctx, el, "value");
                        if (dtlIsTruthy(ctx, vv)) val_sl = dtlToOwnedSlice(ctx, alloc, vv);
                        JS_FreeValue(ctx, vv);
                    }
                }
                return dtlFirstStrongDir(alloc, val_sl) orelse "ltr";
            }
            return "ltr";
        }
        if (!dtlAsciiLowerEql(da, "ltr") && !dtlAsciiLowerEql(da, "rtl") && dtlAsciiLowerEql(tp_s, "tel")) {
            return "ltr";
        }
        return null;
    }

    if (std.mem.eql(u8, tag, "textarea")) {
        const da_raw = dtlGetAttrSlice(ctx, alloc, el, "dir");
        defer if (da_raw.len > 0) { unsafe { alloc.free(da_raw); } } // QuickJS/cross-fn owned slice free
        if (!dtlAsciiLowerEql(dtlTrimAscii(da_raw), "auto")) return null;
        const vd = JS_GetPropertyStr(ctx, el, "_valueDirty");
        const is_dirty = jsToBool(ctx, vd);
        JS_FreeValue(ctx, vd);
        let val_sl: []u8 = dtlEmptyU8();
        defer if (val_sl.len > 0) { unsafe { alloc.free(val_sl); } } // QuickJS/cross-fn owned slice free
        const vv = JS_GetPropertyStr(ctx, el, "value");
        if (dtlIsTruthy(ctx, vv)) val_sl = dtlToOwnedSlice(ctx, alloc, vv);
        JS_FreeValue(ctx, vv);
        if (!is_dirty && val_sl.len == 0) {
            const tc = JS_GetPropertyStr(ctx, el, "textContent");
            if (dtlIsTruthy(ctx, tc)) val_sl = dtlToOwnedSlice(ctx, alloc, tc);
            JS_FreeValue(ctx, tc);
        }
        return dtlFirstStrongDir(alloc, val_sl) orelse "ltr";
    }
    return null;
}

fn dtlLinkMediaMatches(ctx: *JSContext, global: JSValue, link_el: JSValue): bool {
    const alloc = std.heap.c_allocator;
    const m_raw = dtlGetAttrSlice(ctx, alloc, link_el, "media");
    defer if (m_raw.len > 0) { unsafe { alloc.free(m_raw); } } // QuickJS/cross-fn owned slice free
    const m = dtlTrimAscii(m_raw);
    if (m.len == 0) return true;

    const win = JS_GetPropertyStr(ctx, global, "window");
    if (dtlIsObj(win)) {
        const mm = JS_GetPropertyStr(ctx, win, "matchMedia");
        if (JS_IsFunction(ctx, mm)) {
            const m_js = jsNewString(ctx, m);
            let args: [1]JSValue = [m_js];
            const mql = JS_Call(ctx, mm, win, 1, unsafe { @ptrCast(&args[0]) });
            JS_FreeValue(ctx, m_js);
            if (!jsIsException(mql)) {
                const mv = JS_GetPropertyStr(ctx, mql, "matches");
                const matched = jsToBool(ctx, mv);
                JS_FreeValue(ctx, mv);
                JS_FreeValue(ctx, mql);
                JS_FreeValue(ctx, mm);
                JS_FreeValue(ctx, win);
                return matched;
            }
            dtlClearExc(ctx);
        }
        JS_FreeValue(ctx, mm);
    }
    JS_FreeValue(ctx, win);

    let lm = unsafe { alloc.alloc(u8, m.len) } catch return true;
    defer unsafe { alloc.free(lm); } // QuickJS/cross-fn owned slice free
    let i: usize = 0;
    while (i < m.len) : (i += 1) lm[i] = std.ascii.toLower(m[i]);
    const has_print_or_speech = std.mem.indexOf(u8, lm, "print") != null || std.mem.indexOf(u8, lm, "speech") != null;
    if (has_print_or_speech && std.mem.indexOf(u8, lm, "screen") == null && std.mem.indexOf(u8, lm, "all") == null) {
        return false;
    }
    return true;
}

@c fn dtlSyncFromOwnerWrapper(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const orig_sync = unsafe { func_data[0]; }
    const r = JS_Call(ctx, orig_sync, this_val, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
    if (jsIsException(r)) return r;
    JS_FreeValue(ctx, r);

    const on = JS_GetPropertyStr(ctx, this_val, "ownerNode");
    defer JS_FreeValue(ctx, on);
    if (dtlIsObj(on)) {
        let tbuf: [64]u8 = undefined;
        const tag = tbuf[0..dtlGetTagLower(ctx, on, &tbuf)];
        if (std.mem.eql(u8, tag, "link") || std.mem.eql(u8, tag, "style")) {
            const global = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, global);
            if (!dtlLinkMediaMatches(ctx, global, on)) {
                * = JS_SetPropertyStr(ctx, this_val, "_cascadeCssText", jsNewString(ctx, ""));
            }
        }
    }
    return jsUndefined();
}

fn dtlParseColorSchemeDark(raw: []const u8): bool? {
    const t = dtlTrimAscii(raw);
    if (t.len == 0) return null;
    if (dtlAsciiLowerEql(t, "normal")) return null;
    let has_l = false;
    let has_d = false;
    let it = std.mem.tokenizeAny(u8, t, " \t\r\n");
    while (tok := it.next()) {
        if (dtlAsciiLowerEql(tok, "light")) has_l = true
        else if (dtlAsciiLowerEql(tok, "dark")) has_d = true;
    }
    if (has_d && !has_l) return true;
    if (has_l && !has_d) return false;
    return null;
}

fn dtlHasBothLightDark(raw: []const u8): bool {
    let has_l = false;
    let has_d = false;
    let it = std.mem.tokenizeAny(u8, dtlTrimAscii(raw), " \t\r\n");
    while (tok := it.next()) {
        if (dtlAsciiLowerEql(tok, "light")) has_l = true
        else if (dtlAsciiLowerEql(tok, "dark")) has_d = true;
    }
    return has_l && has_d;
}

fn dtlDocPreferredColorSchemeDark(ctx: *JSContext, global: JSValue, el: JSValue): bool {
    let doc = if (dtlIsObj(el)) JS_GetPropertyStr(ctx, el, "ownerDocument") else jsUndefined();
    if (!dtlIsObj(doc)) {
        JS_FreeValue(ctx, doc);
        doc = JS_GetPropertyStr(ctx, global, "document");
    }
    defer JS_FreeValue(ctx, doc);
    if (dtlIsObj(doc)) {
        const win = JS_GetPropertyStr(ctx, doc, "defaultView");
        defer JS_FreeValue(ctx, win);
        if (dtlIsObj(win)) {
            const mm = JS_GetPropertyStr(ctx, win, "matchMedia");
            defer JS_FreeValue(ctx, mm);
            if (JS_IsFunction(ctx, mm)) {
                const jq = jsNewString(ctx, "(prefers-color-scheme: dark)");
                defer JS_FreeValue(ctx, jq);
                let args: [1]JSValue = [jq];
                const mql = JS_Call(ctx, mm, win, 1, unsafe { @ptrCast(&args[0]) });
                if (!jsIsException(mql)) {
                    defer JS_FreeValue(ctx, mql);
                    if (dtlIsObj(mql)) {
                        const mv = JS_GetPropertyStr(ctx, mql, "matches");
                        defer JS_FreeValue(ctx, mv);
                        return jsToBool(ctx, mv);
                    }
                } else {
                    dtlClearExc(ctx);
                }
            }
        }
    }
    return false;
}

fn dtlUsedColorSchemeDark(ctx: *JSContext, global: JSValue, orig_gcs: JSValue, el: JSValue): bool {
    const alloc = std.heap.c_allocator;
    let cur = JS_DupValue(ctx, el);
    while (dtlIsObj(cur)) {
        const nt_v = JS_GetPropertyStr(ctx, cur, "nodeType");
        let nt: i32 = 0;
        const is_el = dtlIsNum(nt_v) && JS_ToInt32(ctx, &nt, nt_v) == 0 && nt == 1;
        JS_FreeValue(ctx, nt_v);
        if (!is_el) break;

        let raw: []u8 = dtlEmptyU8();
        const st = JS_GetPropertyStr(ctx, cur, "style");
        if (dtlIsObj(st)) {
            raw = dtlCsGetPropValue(ctx, alloc, st, "color-scheme");
        }
        JS_FreeValue(ctx, st);

        if (raw.len == 0) {
            let g_args: [1]JSValue = [cur];
            const cs = JS_Call(ctx, orig_gcs, global, 1, unsafe { @ptrCast(&g_args[0]) });
            if (!jsIsException(cs)) {
                raw = dtlCsGetPropValue(ctx, alloc, cs, "color-scheme");
                JS_FreeValue(ctx, cs);
            } else {
                dtlClearExc(ctx);
            }
        }
        const parsed = dtlParseColorSchemeDark(raw);
        const both = dtlHasBothLightDark(raw);
        if (raw.len > 0) unsafe { alloc.free(raw); }
        if (is_dark := parsed) {
            JS_FreeValue(ctx, cur);
            return is_dark;
        }
        if (both) {
            JS_FreeValue(ctx, cur);
            return dtlDocPreferredColorSchemeDark(ctx, global, el);
        }
        const next_cur = JS_GetPropertyStr(ctx, cur, "parentElement");
        JS_FreeValue(ctx, cur);
        cur = next_cur;
    }
    JS_FreeValue(ctx, cur);
    return dtlDocPreferredColorSchemeDark(ctx, global, el);
}

fn dtlResolveLightDark(
    ctx: *JSContext,
    global: JSValue,
    orig_gcs: JSValue,
    wrapped_gcs: JSValue,
    raw: []const u8,
    el: JSValue,
    prop_name: []const u8,
): JSValue {
    const alloc = std.heap.c_allocator;
    let cur = unsafe { alloc.dupe(u8, dtlTrimAscii(raw)) } catch return jsNewString(ctx, raw);
    defer if (cur.len > 0) { unsafe { alloc.free(cur); } } // QuickJS/cross-fn owned slice free

    let iter: i32 = 0;
    while (iter < 16) : (iter += 1) {
        if (cur.len < 12) break;
        if (!dtlAsciiLowerEql(cur[0..11], "light-dark(") || cur[cur.len - 1] != ')') break;
        const inner = cur[11..(cur.len - 1)];
        let depth: i32 = 0;
        let split_idx: usize? = null;
        let i: usize = 0;
        while (i < inner.len) : (i += 1) {
            const ch = inner[i];
            if (ch == '(') depth += 1
            else if (ch == ')') depth -= 1
            else if (ch == ',' && depth == 0) {
                split_idx = i;
                break;
            }
        }
        if (split_idx == null) break;
        const sidx = split_idx.?;
        const light_arg = dtlTrimAscii(inner[0..sidx]);
        const dark_arg = dtlTrimAscii(inner[(sidx + 1)..]);
        const chosen = if (dtlUsedColorSchemeDark(ctx, global, orig_gcs, el)) dark_arg else light_arg;
        const next_cur = unsafe { alloc.dupe(u8, chosen) } catch break;
        unsafe { alloc.free(cur); }
        cur = next_cur;
    }

    if (dtlAsciiLowerEql(cur, "currentcolor")) {
        if (dtlAsciiLowerEql(prop_name, "color")) {
            const p = if (dtlIsObj(el)) JS_GetPropertyStr(ctx, el, "parentElement") else jsNull();
            defer JS_FreeValue(ctx, p);
            if (dtlIsTruthy(ctx, p)) {
                let args: [1]JSValue = [p];
                const pcs = JS_Call(ctx, wrapped_gcs, global, 1, unsafe { @ptrCast(&args[0]) });
                if (!jsIsException(pcs)) {
                    defer JS_FreeValue(ctx, pcs);
                    const gpv = JS_GetPropertyStr(ctx, pcs, "getPropertyValue");
                    defer JS_FreeValue(ctx, gpv);
                    if (JS_IsFunction(ctx, gpv)) {
                        const c_str = jsNewString(ctx, "color");
                        let c_args: [1]JSValue = [c_str];
                        const cr = JS_Call(ctx, gpv, pcs, 1, unsafe { @ptrCast(&c_args[0]) });
                        JS_FreeValue(ctx, c_str);
                        if (!jsIsException(cr)) return cr;
                        dtlClearExc(ctx);
                    }
                } else {
                    dtlClearExc(ctx);
                }
            }
            return jsNewString(ctx, "rgb(0, 0, 0)");
        }
        if (dtlIsTruthy(ctx, el)) {
            let args: [1]JSValue = [el];
            const ecs = JS_Call(ctx, wrapped_gcs, global, 1, unsafe { @ptrCast(&args[0]) });
            if (!jsIsException(ecs)) {
                defer JS_FreeValue(ctx, ecs);
                const gpv = JS_GetPropertyStr(ctx, ecs, "getPropertyValue");
                defer JS_FreeValue(ctx, gpv);
                if (JS_IsFunction(ctx, gpv)) {
                    const c_str = jsNewString(ctx, "color");
                    let c_args: [1]JSValue = [c_str];
                    const cr = JS_Call(ctx, gpv, ecs, 1, unsafe { @ptrCast(&c_args[0]) });
                    JS_FreeValue(ctx, c_str);
                    if (!jsIsException(cr)) return cr;
                    dtlClearExc(ctx);
                }
            } else {
                dtlClearExc(ctx);
            }
        }
        return jsNewString(ctx, "rgb(0, 0, 0)");
    }

    if (dtlContainsIgnoreCase(cur, "from ") ||
        dtlContainsIgnoreCase(cur, "color-mix(") ||
        dtlContainsIgnoreCase(cur, "lab(") ||
        dtlContainsIgnoreCase(cur, "oklab(") ||
        dtlContainsIgnoreCase(cur, "lch(") ||
        dtlContainsIgnoreCase(cur, "oklch(") ||
        dtlContainsIgnoreCase(cur, "hwb(") ||
        dtlContainsIgnoreCase(cur, "color("))
    {
        if (dtlContainsIgnoreCase(cur, "from ") &&
            !std.ascii.startsWithIgnoreCase(cur, "color-mix(") &&
            !std.ascii.startsWithIgnoreCase(cur, "contrast-color("))
        {
            const rel_fn = JS_GetPropertyStr(ctx, global, "__capsurf_resolveRelativeColor");
            defer JS_FreeValue(ctx, rel_fn);
            if (JS_IsFunction(ctx, rel_fn)) {
                let cc_val = jsUndefined();
                if (dtlAsciiLowerEql(prop_name, "color")) {
                    const p = if (dtlIsObj(el)) JS_GetPropertyStr(ctx, el, "parentElement") else jsNull();
                    defer JS_FreeValue(ctx, p);
                    if (dtlIsTruthy(ctx, p)) {
                        let p_args: [1]JSValue = [p];
                        const pcs = JS_Call(ctx, wrapped_gcs, global, 1, unsafe { @ptrCast(&p_args[0]) });
                        if (!jsIsException(pcs)) {
                            defer JS_FreeValue(ctx, pcs);
                            const gpv = JS_GetPropertyStr(ctx, pcs, "getPropertyValue");
                            defer JS_FreeValue(ctx, gpv);
                            if (JS_IsFunction(ctx, gpv)) {
                                const c_str = jsNewString(ctx, "color");
                                let c_args: [1]JSValue = [c_str];
                                const cr = JS_Call(ctx, gpv, pcs, 1, unsafe { @ptrCast(&c_args[0]) });
                                JS_FreeValue(ctx, c_str);
                                if (!jsIsException(cr)) cc_val = cr else dtlClearExc(ctx);
                            }
                        } else {
                            dtlClearExc(ctx);
                        }
                    }
                } else if (dtlIsTruthy(ctx, el)) {
                    let e_args: [1]JSValue = [el];
                    const ecs = JS_Call(ctx, wrapped_gcs, global, 1, unsafe { @ptrCast(&e_args[0]) });
                    if (!jsIsException(ecs)) {
                        defer JS_FreeValue(ctx, ecs);
                        const gpv = JS_GetPropertyStr(ctx, ecs, "getPropertyValue");
                        defer JS_FreeValue(ctx, gpv);
                        if (JS_IsFunction(ctx, gpv)) {
                            const c_str = jsNewString(ctx, "color");
                            let c_args: [1]JSValue = [c_str];
                            const cr = JS_Call(ctx, gpv, ecs, 1, unsafe { @ptrCast(&c_args[0]) });
                            JS_FreeValue(ctx, c_str);
                            if (!jsIsException(cr)) cc_val = cr else dtlClearExc(ctx);
                        }
                    } else {
                        dtlClearExc(ctx);
                    }
                }
                if (cc_val.tag != JS_TAG_STRING) {
                    JS_FreeValue(ctx, cc_val);
                    cc_val = jsNewString(ctx, "rgb(0, 0, 0)");
                }
                defer JS_FreeValue(ctx, cc_val);
                const cur_js = jsNewString(ctx, cur);
                defer JS_FreeValue(ctx, cur_js);
                let r_args: [2]JSValue = [cur_js, cc_val];
                const resolved = JS_Call(ctx, rel_fn, global, 2, unsafe { @ptrCast(&r_args[0]) });
                if (!jsIsException(resolved)) {
                    if (resolved.tag == JS_TAG_STRING) return resolved;
                    JS_FreeValue(ctx, resolved);
                } else {
                    dtlClearExc(ctx);
                }
            }
        } else {
            const norm_fn = JS_GetPropertyStr(ctx, global, "__capsurf_normalizeCssColor");
            defer JS_FreeValue(ctx, norm_fn);
            if (JS_IsFunction(ctx, norm_fn)) {
                const cur_js = jsNewString(ctx, cur);
                defer JS_FreeValue(ctx, cur_js);
                let n_args: [1]JSValue = [cur_js];
                const resolved = JS_Call(ctx, norm_fn, global, 1, unsafe { @ptrCast(&n_args[0]) });
                if (!jsIsException(resolved)) {
                    if (resolved.tag == JS_TAG_STRING) return resolved;
                    JS_FreeValue(ctx, resolved);
                } else {
                    dtlClearExc(ctx);
                }
            }
        }
    }

    const nc = dtlNormColor(alloc, cur);
    defer if (nc.len > 0) { unsafe { alloc.free(nc); } } // QuickJS/cross-fn owned slice free
    return jsNewString(ctx, nc);
}

fn dtlHasLinkSheets(ctx: *JSContext, global: JSValue): bool {
    const doc = JS_GetPropertyStr(ctx, global, "document");
    defer JS_FreeValue(ctx, doc);
    if (!dtlIsObj(doc)) return false;
    const qsa = JS_GetPropertyStr(ctx, doc, "querySelectorAll");
    defer JS_FreeValue(ctx, qsa);
    if (!JS_IsFunction(ctx, qsa)) return false;
    const l_arg = jsNewString(ctx, "link");
    let args: [1]JSValue = [l_arg];
    const ls = JS_Call(ctx, qsa, doc, 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, l_arg);
    if (jsIsException(ls)) {
        dtlClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, ls);
    const lv = JS_GetPropertyStr(ctx, ls, "length");
    let llen: i32 = 0;
    * = JS_ToInt32(ctx, &llen, lv);
    JS_FreeValue(ctx, lv);
    const alloc = std.heap.c_allocator;
    let i: i32 = 0;
    while (i < llen) : (i += 1) {
        const lk = JS_GetPropertyUint32(ctx, ls, u32(i));
        const rel = dtlGetAttrSlice(ctx, alloc, lk, "rel");
        JS_FreeValue(ctx, lk);
        let low = unsafe { alloc.alloc(u8, rel.len) } catch {
            if (rel.len > 0) unsafe { alloc.free(rel); }
            continue;
        };
        let j: usize = 0;
        while (j < rel.len) : (j += 1) low[j] = std.ascii.toLower(rel[j]);
        if (rel.len > 0) unsafe { alloc.free(rel); }
        const has = std.mem.indexOf(u8, low, "stylesheet") != null;
        unsafe { alloc.free(low); }
        if (has) return true;
    }
    return false;
}

fn dtlResolveAutoMargin(ctx: *JSContext, global: JSValue, el: JSValue, target: JSValue, prop_name: []const u8): JSValue? {
    const nid = dtlGetNid(ctx, el);
    if (nid <= 0) return null;
    const nt_v = JS_GetPropertyStr(ctx, el, "nodeType");
    let nt: i32 = 0;
    const is_el = dtlIsNum(nt_v) && JS_ToInt32(ctx, &nt, nt_v) == 0 && nt == 1;
    JS_FreeValue(ctx, nt_v);
    if (!is_el) return null;

    const get_box_fn = JS_GetPropertyStr(ctx, global, "__capsurf_get_layout_box");
    defer JS_FreeValue(ctx, get_box_fn);
    if (!JS_IsFunction(ctx, get_box_fn)) return null;

    const alloc = std.heap.c_allocator;
    let kebab = OwnedBytes.init(alloc);
    for (ch of prop_name) {
        if (ch >= 'A' && ch <= 'Z') {
            * = kebab.appendByte('-') catch {};
            * = kebab.appendByte(std.ascii.toLower(ch)) catch {};
        } else {
            * = kebab.appendByte(std.ascii.toLower(ch)) catch {};
        }
    }
    const p = kebab.items;

    let box_key: [:0]const u8 = "";
    let has_key = true;
    if (std.mem.eql(u8, p, "margin-top")) box_key = "marginTop"
    else if (std.mem.eql(u8, p, "margin-right")) box_key = "marginRight"
    else if (std.mem.eql(u8, p, "margin-bottom")) box_key = "marginBottom"
    else if (std.mem.eql(u8, p, "margin-left")) box_key = "marginLeft"
    else if (std.mem.eql(u8, p, "margin-block-start") || std.mem.eql(u8, p, "margin-block-end") || std.mem.eql(u8, p, "margin-inline-start") || std.mem.eql(u8, p, "margin-inline-end")) {
        let wm_sl = dtlToOwnedSlice(ctx, alloc, JS_GetPropertyStr(ctx, target, "writingMode"));
        if (wm_sl.len == 0) wm_sl = dtlCsGetPropValue(ctx, alloc, target, "writing-mode");
        defer if (wm_sl.len > 0) { unsafe { alloc.free(wm_sl); } } // QuickJS/cross-fn owned slice free
        const wm = dtlTrimAscii(wm_sl);

        let dir_sl = dtlToOwnedSlice(ctx, alloc, JS_GetPropertyStr(ctx, target, "direction"));
        if (dir_sl.len == 0) dir_sl = dtlCsGetPropValue(ctx, alloc, target, "direction");
        defer if (dir_sl.len > 0) { unsafe { alloc.free(dir_sl); } } // QuickJS/cross-fn owned slice free
        const is_rtl = dtlAsciiLowerEql(dtlTrimAscii(dir_sl), "rtl");

        if (dtlAsciiLowerEql(wm, "vertical-rl") || dtlAsciiLowerEql(wm, "sideways-rl")) {
            if (std.mem.eql(u8, p, "margin-block-start")) box_key = "marginRight"
            else if (std.mem.eql(u8, p, "margin-block-end")) box_key = "marginLeft"
            else if (std.mem.eql(u8, p, "margin-inline-start")) box_key = if (is_rtl) "marginBottom" else "marginTop"
            else box_key = if (is_rtl) "marginTop" else "marginBottom";
        } else if (dtlAsciiLowerEql(wm, "vertical-lr") || dtlAsciiLowerEql(wm, "sideways-lr")) {
            if (std.mem.eql(u8, p, "margin-block-start")) box_key = "marginLeft"
            else if (std.mem.eql(u8, p, "margin-block-end")) box_key = "marginRight"
            else if (std.mem.eql(u8, p, "margin-inline-start")) box_key = if (is_rtl) "marginBottom" else "marginTop"
            else box_key = if (is_rtl) "marginTop" else "marginBottom";
        } else {
            if (std.mem.eql(u8, p, "margin-block-start")) box_key = "marginTop"
            else if (std.mem.eql(u8, p, "margin-block-end")) box_key = "marginBottom"
            else if (std.mem.eql(u8, p, "margin-inline-start")) box_key = if (is_rtl) "marginRight" else "marginLeft"
            else box_key = if (is_rtl) "marginLeft" else "marginRight";
        }
    } else {
        has_key = false;
    }
    if (!has_key) return null;

    let b_args: [1]JSValue = [jsInt(nid)];
    const box = JS_Call(ctx, get_box_fn, global, 1, unsafe { @ptrCast(&b_args[0]) });
    if (jsIsException(box)) {
        dtlClearExc(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, box);
    if (!dtlIsObj(box)) return null;

    const vis = JS_GetPropertyStr(ctx, box, "visible");
    const is_hidden = (vis.tag == JS_TAG_BOOL && !jsToBool(ctx, vis));
    JS_FreeValue(ctx, vis);
    if (is_hidden) return null;

    const mv = JS_GetPropertyStr(ctx, box, box_key.ptr);
    defer JS_FreeValue(ctx, mv);
    if (!dtlIsNum(mv)) return null;
    let n: f64 = 0.0;
    * = JS_ToFloat64(ctx, &n, mv);
    if (std.math.isNan(n) || n == std.math.inf(f64) || n == -std.math.inf(f64) || @abs(n) < 1.0e-9) {
        return jsNewString(ctx, "0px");
    }
    const rounded = @round(n * 10000.0) / 10000.0;
    let fbuf: [64]u8 = undefined;
    const fstr = std.fmt.bufPrint(fbuf[0..], "{d}px", .{ rounded }) catch "0px";
    return jsNewString(ctx, fstr);
}

fn dtlElementHasInlineDir(ctx: *JSContext, el: JSValue): bool {
    if (!dtlIsObj(el)) return false;
    const st = JS_GetPropertyStr(ctx, el, "style");
    defer JS_FreeValue(ctx, st);
    if (!dtlIsObj(st)) return false;
    const alloc = std.heap.c_allocator;
    const idir = dtlCsGetPropValue(ctx, alloc, st, "direction");
    defer if (idir.len > 0) { unsafe { alloc.free(idir); } } // QuickJS/cross-fn owned slice free
    const t = dtlTrimAscii(idir);
    return dtlAsciiLowerEql(t, "ltr") || dtlAsciiLowerEql(t, "rtl");
}

fn dtlContainsIgnoreCase(haystack: []const u8, needle: []const u8): bool {
    if (needle.len > haystack.len) return false;
    let i: usize = 0;
    while (i + needle.len <= haystack.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(haystack[i..(i + needle.len)], needle)) return true;
    }
    return false;
}

@c fn dtlGcsGetPropertyValue(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    const target = unsafe { func_data[0]; }
    const el = unsafe { func_data[1]; }
    const orig_gcs = unsafe { func_data[2]; }
    const wrapped_gcs = unsafe { func_data[3]; }
    const name_val = dtlGetArg(argc, argv, 0);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const alloc = std.heap.c_allocator;
    const name_raw = dtlToOwnedSlice(ctx, alloc, name_val);
    defer if (name_raw.len > 0) { unsafe { alloc.free(name_raw); } } // QuickJS/cross-fn owned slice free
    let ln = unsafe { alloc.alloc(u8, name_raw.len) } catch return jsNewString(ctx, "");
    defer unsafe { alloc.free(ln); } // QuickJS/cross-fn owned slice free
    const trimmed = dtlTrimAscii(name_raw);
    let i: usize = 0;
    while (i < trimmed.len) : (i += 1) ln[i] = std.ascii.toLower(trimmed[i]);
    const ln_s = ln[0..trimmed.len];

    if (std.mem.eql(u8, ln_s, "accent-color")) {
        return dtlResolveAccent(ctx, global, orig_gcs, el, target);
    }
    if (std.mem.eql(u8, ln_s, "direction")) {
        if (!dtlElementHasInlineDir(ctx, el)) {
            if (fd := dtlFormDirAuto(ctx, el)) return jsNewString(ctx, fd);
        }
    }
    if (std.mem.eql(u8, ln_s, "container-type") || std.mem.eql(u8, ln_s, "container-name")) {
        const cv = dtlCpProp(ctx, global, el, ln_s);
        const cv_sl = dtlToOwnedSlice(ctx, alloc, cv);
        const valid = cv_sl.len > 0 && !dtlIsCssWideKeyword(cv_sl);
        if (cv_sl.len > 0) unsafe { alloc.free(cv_sl); }
        if (valid) return cv;
        JS_FreeValue(ctx, cv);
    }
    if ((std.mem.eql(u8, ln_s, "padding-left") || std.mem.eql(u8, ln_s, "padding-right") || std.mem.eql(u8, ln_s, "padding-top") || std.mem.eql(u8, ln_s, "padding-bottom") || std.mem.eql(u8, ln_s, "color") || std.mem.eql(u8, ln_s, "background-color") || std.mem.eql(u8, ln_s, "border-color") || std.mem.eql(u8, ln_s, "border-top-color") || std.mem.eql(u8, ln_s, "border-right-color") || std.mem.eql(u8, ln_s, "border-bottom-color") || std.mem.eql(u8, ln_s, "border-left-color")) && dtlHasContainerRules(ctx, global)) {
        const is_cq_trans_prop = std.mem.eql(u8, ln_s, "color") || std.mem.eql(u8, ln_s, "background-color");
        if (!is_cq_trans_prop || !dtlHasTransitionRules(ctx, global)) {
            const cv = dtlCpProp(ctx, global, el, ln_s);
            if (dtlIsTruthy(ctx, cv)) return cv;
            JS_FreeValue(ctx, cv);
        }
    }

    const gpv = JS_GetPropertyStr(ctx, target, "getPropertyValue");
    let res = jsNewString(ctx, "");
    if (JS_IsFunction(ctx, gpv)) {
        let g_args: [1]JSValue = [name_val];
        const call_r = JS_Call(ctx, gpv, target, 1, unsafe { @ptrCast(&g_args[0]) });
        if (!jsIsException(call_r)) {
            JS_FreeValue(ctx, res);
            res = call_r;
        } else {
            dtlClearExc(ctx);
        }
    }
    JS_FreeValue(ctx, gpv);

    if (dtlIsStr(res)) {
        const r_sl = dtlToOwnedSlice(ctx, alloc, res);
        defer if (r_sl.len > 0) { unsafe { alloc.free(r_sl); } } // QuickJS/cross-fn owned slice free
        if (std.mem.eql(u8, r_sl, "auto")) {
            if (am := dtlResolveAutoMargin(ctx, global, el, target, ln_s)) {
                JS_FreeValue(ctx, res);
                return am;
            }
        }
        if (dtlContainsIgnoreCase(r_sl, "light-dark(") || dtlAsciiLowerEql(dtlTrimAscii(r_sl), "currentcolor")) {
            const ld = dtlResolveLightDark(ctx, global, orig_gcs, wrapped_gcs, r_sl, el, ln_s);
            JS_FreeValue(ctx, res);
            res = ld;
        }
    }
    if (!dtlIsTruthy(ctx, res) && std.mem.eql(u8, ln_s, "visibility")) {
        JS_FreeValue(ctx, res);
        return jsNewString(ctx, "visible");
    }
    if (!dtlIsTruthy(ctx, res) && std.mem.eql(u8, ln_s, "background-color") && dtlHasLinkSheets(ctx, global)) {
        const cv = dtlCpProp(ctx, global, el, "background-color");
        const cv_sl = dtlToOwnedSlice(ctx, alloc, cv);
        const non_trans = cv_sl.len > 0 && !std.mem.eql(u8, cv_sl, "rgba(0, 0, 0, 0)");
        if (cv_sl.len > 0) unsafe { alloc.free(cv_sl); }
        if (non_trans) {
            JS_FreeValue(ctx, res);
            return cv;
        }
        JS_FreeValue(ctx, cv);
    }
    return res;
}

@c fn dtlGcsProxyGet(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    const target = dtlGetArg(argc, argv, 0);
    const prop_val = dtlGetArg(argc, argv, 1);
    const el = unsafe { func_data[0]; }
    const orig_gcs = unsafe { func_data[1]; }
    const wrapped_gcs = unsafe { func_data[2]; }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    if (dtlIsStr(prop_val)) {
        const alloc = std.heap.c_allocator;
        const prop = dtlToOwnedSlice(ctx, alloc, prop_val);
        defer if (prop.len > 0) { unsafe { alloc.free(prop); } } // QuickJS/cross-fn owned slice free

        if (std.mem.eql(u8, prop, "getPropertyValue")) {
            let fdata: [4]JSValue = [target, el, orig_gcs, wrapped_gcs];
            return JS_NewCFunctionData2(ctx, dtlGcsGetPropertyValue, "getPropertyValue", 1, 0, 4, unsafe { @ptrCast(&fdata[0]) });
        }
        if (std.mem.eql(u8, prop, "accentColor") || std.mem.eql(u8, prop, "accent-color")) {
            return dtlResolveAccent(ctx, global, orig_gcs, el, target);
        }
        if (std.mem.eql(u8, prop, "direction")) {
            if (!dtlElementHasInlineDir(ctx, el)) {
                if (fd := dtlFormDirAuto(ctx, el)) return jsNewString(ctx, fd);
            }
        }
        if (std.mem.eql(u8, prop, "containerType") || std.mem.eql(u8, prop, "container-type")) {
            const cv = dtlCpProp(ctx, global, el, "container-type");
            const cv_sl = dtlToOwnedSlice(ctx, alloc, cv);
            const valid = cv_sl.len > 0 && !dtlIsCssWideKeyword(cv_sl);
            if (cv_sl.len > 0) unsafe { alloc.free(cv_sl); }
            if (valid) return cv;
            JS_FreeValue(ctx, cv);
        }
        if (std.mem.eql(u8, prop, "containerName") || std.mem.eql(u8, prop, "container-name")) {
            const cv = dtlCpProp(ctx, global, el, "container-name");
            const cv_sl = dtlToOwnedSlice(ctx, alloc, cv);
            const valid = cv_sl.len > 0 && !dtlIsCssWideKeyword(cv_sl);
            if (cv_sl.len > 0) unsafe { alloc.free(cv_sl); }
            if (valid) return cv;
            JS_FreeValue(ctx, cv);
        }
        if ((std.mem.eql(u8, prop, "paddingLeft") || std.mem.eql(u8, prop, "paddingRight") || std.mem.eql(u8, prop, "paddingTop") || std.mem.eql(u8, prop, "paddingBottom") || std.mem.eql(u8, prop, "color") || std.mem.eql(u8, prop, "backgroundColor") || std.mem.eql(u8, prop, "borderColor") || std.mem.eql(u8, prop, "borderTopColor") || std.mem.eql(u8, prop, "borderRightColor") || std.mem.eql(u8, prop, "borderBottomColor") || std.mem.eql(u8, prop, "borderLeftColor") || std.mem.eql(u8, prop, "border-color") || std.mem.eql(u8, prop, "border-top-color") || std.mem.eql(u8, prop, "border-right-color") || std.mem.eql(u8, prop, "border-bottom-color") || std.mem.eql(u8, prop, "border-left-color")) && dtlHasContainerRules(ctx, global)) {
            const is_cq_trans_prop = std.mem.eql(u8, prop, "color") || std.mem.eql(u8, prop, "backgroundColor");
            if (!is_cq_trans_prop || !dtlHasTransitionRules(ctx, global)) {
                const cv = dtlCpProp(ctx, global, el, prop);
                if (dtlIsTruthy(ctx, cv)) return cv;
                JS_FreeValue(ctx, cv);
            }
        }
    }

    const atom = JS_ValueToAtom(ctx, prop_val);
    let v = JS_GetProperty(ctx, target, atom);
    JS_FreeAtom(ctx, atom);
    if (jsIsException(v)) return v;

    if (dtlIsStr(v) && dtlIsStr(prop_val)) {
        const alloc = std.heap.c_allocator;
        const prop = dtlToOwnedSlice(ctx, alloc, prop_val);
        const v_sl = dtlToOwnedSlice(ctx, alloc, v);
        defer if (prop.len > 0) { unsafe { alloc.free(prop); } } // QuickJS/cross-fn owned slice free
        defer if (v_sl.len > 0) { unsafe { alloc.free(v_sl); } } // QuickJS/cross-fn owned slice free
        if (std.mem.eql(u8, v_sl, "auto")) {
            if (am := dtlResolveAutoMargin(ctx, global, el, target, prop)) {
                JS_FreeValue(ctx, v);
                return am;
            }
        }
        if (dtlContainsIgnoreCase(v_sl, "light-dark(") || dtlAsciiLowerEql(dtlTrimAscii(v_sl), "currentcolor")) {
            const ld = dtlResolveLightDark(ctx, global, orig_gcs, wrapped_gcs, v_sl, el, prop);
            JS_FreeValue(ctx, v);
            v = ld;
        }
    }
    if (!dtlIsTruthy(ctx, v) && dtlIsStr(prop_val)) {
        const alloc = std.heap.c_allocator;
        const prop = dtlToOwnedSlice(ctx, alloc, prop_val);
        defer if (prop.len > 0) { unsafe { alloc.free(prop); } } // QuickJS/cross-fn owned slice free
        if (std.mem.eql(u8, prop, "visibility")) {
            JS_FreeValue(ctx, v);
            return jsNewString(ctx, "visible");
        }
        if ((std.mem.eql(u8, prop, "backgroundColor") || std.mem.eql(u8, prop, "background-color")) && dtlHasLinkSheets(ctx, global)) {
            const cv = dtlCpProp(ctx, global, el, "background-color");
            const cv_sl = dtlToOwnedSlice(ctx, alloc, cv);
            const non_trans = cv_sl.len > 0 && !std.mem.eql(u8, cv_sl, "rgba(0, 0, 0, 0)");
            if (cv_sl.len > 0) unsafe { alloc.free(cv_sl); }
            if (non_trans) {
                JS_FreeValue(ctx, v);
                return cv;
            }
            JS_FreeValue(ctx, cv);
        }
    }

    if (JS_IsFunction(ctx, v)) {
        const bind_fn = JS_GetPropertyStr(ctx, v, "bind");
        if (JS_IsFunction(ctx, bind_fn)) {
            let b_args: [1]JSValue = [target];
            const bound = JS_Call(ctx, bind_fn, v, 1, unsafe { @ptrCast(&b_args[0]) });
            JS_FreeValue(ctx, bind_fn);
            if (!jsIsException(bound)) {
                JS_FreeValue(ctx, v);
                return bound;
            }
            dtlClearExc(ctx);
        } else {
            JS_FreeValue(ctx, bind_fn);
        }
    }
    return v;
}

@c fn dtlWrappedGcs(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    const orig_gcs = unsafe { func_data[0]; }
    const self_box = unsafe { func_data[1]; }
    const wrapped_fn = JS_GetPropertyStr(ctx, self_box, "fn");
    defer JS_FreeValue(ctx, wrapped_fn);

    const el = dtlGetArg(argc, argv, 0);
    const pseudo = dtlGetArg(argc, argv, 1);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let g_args: [2]JSValue = [el, pseudo];
    const cs = JS_Call(ctx, orig_gcs, global, 2, unsafe { @ptrCast(&g_args[0]) });
    if (jsIsException(cs)) return cs;
    if (!dtlIsObj(cs)) return cs;

    const handler = JS_NewObject(ctx);
    let p_data: [3]JSValue = [el, orig_gcs, wrapped_fn];
    const get_trap = JS_NewCFunctionData2(ctx, dtlGcsProxyGet, "get", 2, 0, 3, unsafe { @ptrCast(&p_data[0]) });
    * = JS_SetPropertyStr(ctx, handler, "get", get_trap);
    const proxied = JS_NewProxy(ctx, cs, handler);
    JS_FreeValue(ctx, handler);
    JS_FreeValue(ctx, cs);
    return proxied;
}

@c fn dtlFetchMockHeadersGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsNull();
}

@c fn dtlFetchMockText(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const p_ctor = JS_GetPropertyStr(ctx, global, "Promise");
    defer JS_FreeValue(ctx, p_ctor);
    const res_fn = JS_GetPropertyStr(ctx, p_ctor, "resolve");
    defer JS_FreeValue(ctx, res_fn);
    let args: [1]JSValue = [jsNewString(ctx, "")];
    const p = JS_Call(ctx, res_fn, p_ctor, 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, args[0]);
    return p;
}

@c fn dtlFetchMockArrayBuffer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const p_ctor = JS_GetPropertyStr(ctx, global, "Promise");
    defer JS_FreeValue(ctx, p_ctor);
    const res_fn = JS_GetPropertyStr(ctx, p_ctor, "resolve");
    defer JS_FreeValue(ctx, res_fn);
    const ab_ctor = JS_GetPropertyStr(ctx, global, "ArrayBuffer");
    defer JS_FreeValue(ctx, ab_ctor);
    let ab_args: [1]JSValue = [jsInt(0)];
    const ab = JS_CallConstructor(ctx, ab_ctor, 1, unsafe { @ptrCast(&ab_args[0]) });
    let args: [1]JSValue = [ab];
    const p = JS_Call(ctx, res_fn, p_ctor, 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, ab);
    return p;
}

@c fn dtlWrappedFetch(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const orig_fetch = unsafe { func_data[0]; }
    const input = dtlGetArg(argc, argv, 0);
    const alloc = std.heap.c_allocator;

    let raw_url: []u8 = dtlEmptyU8();
    if (dtlIsStr(input)) {
        raw_url = dtlToOwnedSlice(ctx, alloc, input);
    } else if (dtlIsObj(input)) {
        const uv = JS_GetPropertyStr(ctx, input, "url");
        if (dtlIsTruthy(ctx, uv)) raw_url = dtlToOwnedSlice(ctx, alloc, uv) else raw_url = dtlToOwnedSlice(ctx, alloc, input);
        JS_FreeValue(ctx, uv);
    } else if (!jsIsUndefined(input) && !jsIsNull(input)) {
        raw_url = dtlToOwnedSlice(ctx, alloc, input);
    }
    defer if (raw_url.len > 0) { unsafe { alloc.free(raw_url); } } // QuickJS/cross-fn owned slice free

    let pth = raw_url;
    if (pth.len >= 7 && (dtlAsciiLowerEql(pth[0..7], "http://") || (pth.len >= 8 && dtlAsciiLowerEql(pth[0..8], "https://")))) {
        const scheme_end: usize = if (pth[4] == 's' || pth[4] == 'S') 8 else 7;
        if (slash := std.mem.indexOfScalarPos(u8, pth, scheme_end, '/')) {
            pth = pth[slash..];
        } else {
            pth = "";
        }
    }
    if (q := std.mem.indexOfScalar(u8, pth, '?')) pth = pth[0..q];
    if (h := std.mem.indexOfScalar(u8, pth, '#')) pth = pth[0..h];

    if (std.mem.startsWith(u8, pth, "/__ks_resource/")) {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const resp = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, resp, "ok", jsBool(false));
        * = JS_SetPropertyStr(ctx, resp, "status", jsInt(404));
        * = JS_SetPropertyStr(ctx, resp, "statusText", jsNewString(ctx, "Not Found"));
        * = JS_SetPropertyStr(ctx, resp, "url", jsNewString(ctx, raw_url));
        const hdrs = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, hdrs, "get", JS_NewCFunction2(ctx, dtlFetchMockHeadersGet, "get", 1, JS_CFUNC_generic, 0));
        * = JS_SetPropertyStr(ctx, resp, "headers", hdrs);
        * = JS_SetPropertyStr(ctx, resp, "text", JS_NewCFunction2(ctx, dtlFetchMockText, "text", 0, JS_CFUNC_generic, 0));
        * = JS_SetPropertyStr(ctx, resp, "arrayBuffer", JS_NewCFunction2(ctx, dtlFetchMockArrayBuffer, "arrayBuffer", 0, JS_CFUNC_generic, 0));

        const p_ctor = JS_GetPropertyStr(ctx, global, "Promise");
        defer JS_FreeValue(ctx, p_ctor);
        const res_fn = JS_GetPropertyStr(ctx, p_ctor, "resolve");
        defer JS_FreeValue(ctx, res_fn);
        let p_args: [1]JSValue = [resp];
        const pr = JS_Call(ctx, res_fn, p_ctor, 1, unsafe { @ptrCast(&p_args[0]) });
        JS_FreeValue(ctx, resp);
        return pr;
    }

    return JS_Call(ctx, orig_fetch, this_val, argc, argv);
}

fn dtlGetLayoutBox(ctx: *JSContext, global: JSValue, el: JSValue): JSValue {
    const nid = dtlGetNid(ctx, el);
    if (nid <= 0) return jsNull();
    const gbl = JS_GetPropertyStr(ctx, global, "__capsurf_get_layout_box");
    defer JS_FreeValue(ctx, gbl);
    if (!JS_IsFunction(ctx, gbl)) return jsNull();
    let args: [1]JSValue = [jsInt(nid)];
    const r = JS_Call(ctx, gbl, global, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(r)) {
        dtlClearExc(ctx);
        return jsNull();
    }
    return r;
}

fn dtlIsNoBox(ctx: *JSContext, global: JSValue, wrapped_gcs: JSValue, el: JSValue, box: JSValue): bool {
    if (!dtlIsObj(el)) return true;
    const nt_v = JS_GetPropertyStr(ctx, el, "nodeType");
    let nt: i32 = 0;
    const is_el = dtlIsNum(nt_v) && JS_ToInt32(ctx, &nt, nt_v) == 0 && nt == 1;
    JS_FreeValue(ctx, nt_v);
    if (!is_el) return true;

    const ic = JS_GetPropertyStr(ctx, el, "isConnected");
    const conn = jsToBool(ctx, ic);
    JS_FreeValue(ctx, ic);
    if (!conn) return true;

    if (dtlIsObj(box)) {
        const nb = JS_GetPropertyStr(ctx, box, "noBox");
        if (nb.tag == JS_TAG_BOOL) {
            const res = jsToBool(ctx, nb);
            JS_FreeValue(ctx, nb);
            return res;
        }
        JS_FreeValue(ctx, nb);
    }

    let args: [1]JSValue = [el];
    const cs = JS_Call(ctx, wrapped_gcs, global, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(cs)) {
        dtlClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, cs);
    const dv = JS_GetPropertyStr(ctx, cs, "display");
    defer JS_FreeValue(ctx, dv);
    const alloc = std.heap.c_allocator;
    const d_sl = dtlToOwnedSlice(ctx, alloc, dv);
    defer if (d_sl.len > 0) { unsafe { alloc.free(d_sl); } } // QuickJS/cross-fn owned slice free
    const d = dtlTrimAscii(d_sl);
    return dtlAsciiLowerEql(d, "none") || dtlAsciiLowerEql(d, "contents");
}

fn dtlGetPos(ctx: *JSContext, global: JSValue, wrapped_gcs: JSValue, el: JSValue, box: JSValue, out_buf: *[32]u8): usize {
    const alloc = std.heap.c_allocator;
    if (dtlIsObj(box)) {
        const pv = JS_GetPropertyStr(ctx, box, "position");
        if (dtlIsStr(pv)) {
            const p_sl = dtlToOwnedSlice(ctx, alloc, pv);
            JS_FreeValue(ctx, pv);
            defer if (p_sl.len > 0) { unsafe { alloc.free(p_sl); } } // QuickJS/cross-fn owned slice free
            return dtlLowerInto(out_buf[0..], dtlTrimAscii(p_sl)).len;
        }
        JS_FreeValue(ctx, pv);
    }
    let args: [1]JSValue = [el];
    const cs = JS_Call(ctx, wrapped_gcs, global, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(cs)) {
        dtlClearExc(ctx);
        @memcpy(out_buf[0..6], "static");
        return 6;
    }
    defer JS_FreeValue(ctx, cs);
    const pv = JS_GetPropertyStr(ctx, cs, "position");
    defer JS_FreeValue(ctx, pv);
    if (!dtlIsStr(pv)) {
        @memcpy(out_buf[0..6], "static");
        return 6;
    }
    const p_sl = dtlToOwnedSlice(ctx, alloc, pv);
    defer if (p_sl.len > 0) { unsafe { alloc.free(p_sl); } } // QuickJS/cross-fn owned slice free
    const trimmed = dtlTrimAscii(p_sl);
    if (trimmed.len == 0) {
        @memcpy(out_buf[0..6], "static");
        return 6;
    }
    return dtlLowerInto(out_buf[0..], trimmed).len;
}

fn dtlSameObj(a: JSValue, b: JSValue): bool {
    return a.tag == JS_TAG_OBJECT && b.tag == JS_TAG_OBJECT && a.u.uint64 == b.u.uint64;
}

fn dtlIsShadowIncludingAncestor(ctx: *JSContext, candidate: JSValue, node: JSValue): bool {
    if (!dtlIsObj(candidate) || !dtlIsObj(node)) return false;
    let cur = JS_DupValue(ctx, node);
    let hops: u32 = 0;
    while (dtlIsObj(cur) && hops < 128) : (hops += 1) {
        if (dtlSameObj(cur, candidate)) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        const nt_v = JS_GetPropertyStr(ctx, cur, "nodeType");
        let nt: i32 = 0;
        * = JS_ToInt32(ctx, &nt, nt_v);
        JS_FreeValue(ctx, nt_v);
        if (nt == 11) {
            const host = JS_GetPropertyStr(ctx, cur, "host");
            JS_FreeValue(ctx, cur);
            cur = host;
            continue;
        }
        let next = JS_GetPropertyStr(ctx, cur, "parentNode");
        if (!dtlIsObj(next)) {
            JS_FreeValue(ctx, next);
            next = JS_GetPropertyStr(ctx, cur, "parentElement");
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn dtlFindSlotInShadowSubtree(ctx: *JSContext, root: JSValue, want_slot: []const u8, depth: u32): JSValue {
    if (depth > 32 || !dtlIsObj(root)) return jsNull();
    const kids = JS_GetPropertyStr(ctx, root, "childNodes");
    defer JS_FreeValue(ctx, kids);
    if (!dtlIsObj(kids)) return jsNull();
    const lv = JS_GetPropertyStr(ctx, kids, "length");
    let len: i32 = 0;
    * = JS_ToInt32(ctx, &len, lv);
    JS_FreeValue(ctx, lv);
    const alloc = std.heap.c_allocator;
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
        if (dtlIsObj(k)) {
            const nt_v = JS_GetPropertyStr(ctx, k, "nodeType");
            let nt: i32 = 0;
            * = JS_ToInt32(ctx, &nt, nt_v);
            JS_FreeValue(ctx, nt_v);
            if (nt == 1) {
                let kbuf: [64]u8 = undefined;
                const ktag = kbuf[0..dtlGetTagLower(ctx, k, &kbuf)];
                if (std.mem.eql(u8, ktag, "slot")) {
                    const ga = JS_GetPropertyStr(ctx, k, "getAttribute");
                    let sname_sl: []u8 = "";
                    if (JS_IsFunction(ctx, ga)) {
                        let a: [1]JSValue = [jsNewString(ctx, "name")];
                        const nv = JS_Call(ctx, ga, k, 1, unsafe { @ptrCast(&a[0]) });
                        JS_FreeValue(ctx, a[0]);
                        if (jsIsException(nv)) {
                            dtlClearExc(ctx);
                        } else {
                            if (dtlIsStr(nv)) {
                                sname_sl = dtlToOwnedSlice(ctx, alloc, nv);
                            }
                            JS_FreeValue(ctx, nv);
                        }
                    }
                    JS_FreeValue(ctx, ga);
                    const matched = std.mem.eql(u8, sname_sl, want_slot);
                    if (sname_sl.len > 0) unsafe { alloc.free(sname_sl); }
                    if (matched) return k;
                }
                const sub = dtlFindSlotInShadowSubtree(ctx, k, want_slot, depth + 1);
                if (dtlIsObj(sub)) {
                    JS_FreeValue(ctx, k);
                    return sub;
                }
                JS_FreeValue(ctx, sub);
            }
        }
        JS_FreeValue(ctx, k);
    }
    return jsNull();
}

fn dtlGetFlatTreeParentElement(ctx: *JSContext, el: JSValue): JSValue {
    if (!dtlIsObj(el)) return jsNull();
    let p = JS_GetPropertyStr(ctx, el, "parentNode");
    if (!dtlIsObj(p)) {
        JS_FreeValue(ctx, p);
        p = JS_GetPropertyStr(ctx, el, "parentElement");
    }
    if (!dtlIsObj(p)) {
        JS_FreeValue(ctx, p);
        return jsNull();
    }
    const pnt_v = JS_GetPropertyStr(ctx, p, "nodeType");
    let pnt: i32 = 0;
    * = JS_ToInt32(ctx, &pnt, pnt_v);
    JS_FreeValue(ctx, pnt_v);
    if (pnt == 1) {
        const sr = JS_GetPropertyStr(ctx, p, "_shadowRoot");
        if (dtlIsObj(sr)) {
            const as_v = JS_GetPropertyStr(ctx, el, "_assignedSlot");
            if (dtlIsObj(as_v)) {
                JS_FreeValue(ctx, sr);
                JS_FreeValue(ctx, p);
                return as_v;
            }
            JS_FreeValue(ctx, as_v);
            const alloc = std.heap.c_allocator;
            const ga = JS_GetPropertyStr(ctx, el, "getAttribute");
            let want_sl: []u8 = "";
            if (JS_IsFunction(ctx, ga)) {
                let a: [1]JSValue = [jsNewString(ctx, "slot")];
                const sv = JS_Call(ctx, ga, el, 1, unsafe { @ptrCast(&a[0]) });
                JS_FreeValue(ctx, a[0]);
                if (jsIsException(sv)) {
                    dtlClearExc(ctx);
                } else {
                    if (dtlIsStr(sv)) {
                        want_sl = dtlToOwnedSlice(ctx, alloc, sv);
                    }
                    JS_FreeValue(ctx, sv);
                }
            }
            JS_FreeValue(ctx, ga);
            const slot_el = dtlFindSlotInShadowSubtree(ctx, sr, want_sl, 0);
            if (want_sl.len > 0) unsafe { alloc.free(want_sl); }
            JS_FreeValue(ctx, sr);
            JS_FreeValue(ctx, p);
            if (dtlIsObj(slot_el)) return slot_el;
            JS_FreeValue(ctx, slot_el);
            return jsNull();
        }
        JS_FreeValue(ctx, sr);
        return p;
    }
    if (pnt == 11) {
        const host = JS_GetPropertyStr(ctx, p, "host");
        JS_FreeValue(ctx, p);
        if (dtlIsObj(host)) return host;
        JS_FreeValue(ctx, host);
        return jsNull();
    }
    JS_FreeValue(ctx, p);
    return jsNull();
}

fn dtlIsFixedContainingBlock(ctx: *JSContext, global: JSValue, wrapped_gcs: JSValue, el: JSValue): bool {
    let args: [1]JSValue = [el];
    const cs = JS_Call(ctx, wrapped_gcs, global, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(cs)) {
        dtlClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, cs);
    if (!dtlIsObj(cs)) return false;
    const alloc = std.heap.c_allocator;
    const props: [4][:0]const u8 = ["transform", "filter", "perspective", "backdropFilter"];
    let pi: usize = 0;
    while (pi < 4) : (pi += 1) {
        const pv = JS_GetPropertyStr(ctx, cs, props[pi].ptr);
        if (dtlIsStr(pv)) {
            const sl = dtlToOwnedSlice(ctx, alloc, pv);
            JS_FreeValue(ctx, pv);
            const trimmed = dtlTrimAscii(sl);
            const is_cb = trimmed.len > 0 && !dtlAsciiLowerEql(trimmed, "none");
            if (sl.len > 0) unsafe { alloc.free(sl); }
            if (is_cb) return true;
        } else {
            JS_FreeValue(ctx, pv);
        }
    }
    const contain_v = JS_GetPropertyStr(ctx, cs, "contain");
    if (dtlIsStr(contain_v)) {
        const sl = dtlToOwnedSlice(ctx, alloc, contain_v);
        JS_FreeValue(ctx, contain_v);
        const trimmed = dtlTrimAscii(sl);
        const is_cb = (std.mem.indexOf(u8, trimmed, "paint") != null) ||
            (std.mem.indexOf(u8, trimmed, "layout") != null) ||
            (std.mem.indexOf(u8, trimmed, "strict") != null) ||
            (std.mem.indexOf(u8, trimmed, "content") != null);
        if (sl.len > 0) unsafe { alloc.free(sl); }
        if (is_cb) return true;
    } else {
        JS_FreeValue(ctx, contain_v);
    }
    const wc_v = JS_GetPropertyStr(ctx, cs, "willChange");
    if (dtlIsStr(wc_v)) {
        const sl = dtlToOwnedSlice(ctx, alloc, wc_v);
        JS_FreeValue(ctx, wc_v);
        const trimmed = dtlTrimAscii(sl);
        const is_cb = (std.mem.indexOf(u8, trimmed, "transform") != null) ||
            (std.mem.indexOf(u8, trimmed, "perspective") != null) ||
            (std.mem.indexOf(u8, trimmed, "filter") != null) ||
            (std.mem.indexOf(u8, trimmed, "backdrop-filter") != null) ||
            (std.mem.indexOf(u8, trimmed, "contain") != null);
        if (sl.len > 0) unsafe { alloc.free(sl); }
        if (is_cb) return true;
    } else {
        JS_FreeValue(ctx, wc_v);
    }
    return false;
}

fn dtlHasFixedContainingBlockAbove(ctx: *JSContext, global: JSValue, wrapped_gcs: JSValue, start: JSValue): bool {
    let anc = dtlGetFlatTreeParentElement(ctx, start);
    let hops: u32 = 0;
    while (dtlIsObj(anc) && hops < 128) : (hops += 1) {
        let abuf: [64]u8 = undefined;
        const atag = abuf[0..dtlGetTagLower(ctx, anc, &abuf)];
        if (std.mem.eql(u8, atag, "html") || std.mem.eql(u8, atag, "body")) {
            JS_FreeValue(ctx, anc);
            return false;
        }
        if (dtlIsFixedContainingBlock(ctx, global, wrapped_gcs, anc)) {
            JS_FreeValue(ctx, anc);
            return true;
        }
        const next = dtlGetFlatTreeParentElement(ctx, anc);
        JS_FreeValue(ctx, anc);
        anc = next;
    }
    JS_FreeValue(ctx, anc);
    return false;
}

fn dtlFindOffsetParent(ctx: *JSContext, global: JSValue, wrapped_gcs: JSValue, el: JSValue, box: JSValue): JSValue {
    let tbuf: [64]u8 = undefined;
    const tag = tbuf[0..dtlGetTagLower(ctx, el, &tbuf)];
    if (std.mem.eql(u8, tag, "body")) return jsNull();
    if (std.mem.eql(u8, tag, "html")) {
        const od = JS_GetPropertyStr(ctx, el, "ownerDocument");
        let is_root = false;
        if (dtlIsObj(od)) {
            const doc_el = JS_GetPropertyStr(ctx, od, "documentElement");
            is_root = dtlIsObj(doc_el) && doc_el.u.uint64 == el.u.uint64;
            JS_FreeValue(ctx, doc_el);
        }
        JS_FreeValue(ctx, od);
        if (is_root) return jsNull();
    }

    if (dtlIsNoBox(ctx, global, wrapped_gcs, el, box)) return jsNull();

    let pbuf: [32]u8 = undefined;
    const pos = pbuf[0..dtlGetPos(ctx, global, wrapped_gcs, el, box, &pbuf)];
    const is_self_fixed = std.mem.eql(u8, pos, "fixed");

    if (is_self_fixed) {
        // Fixed element only has an offsetParent if a fixed-position containing block exists.
        let anc = dtlGetFlatTreeParentElement(ctx, el);
        let found_cb = false;
        let hops: u32 = 0;
        while (dtlIsObj(anc) && hops < 128) : (hops += 1) {
            let abuf: [64]u8 = undefined;
            const atag = abuf[0..dtlGetTagLower(ctx, anc, &abuf)];
            if (std.mem.eql(u8, atag, "html")) {
                JS_FreeValue(ctx, anc);
                return jsNull();
            }
            if (!found_cb) {
                if (std.mem.eql(u8, atag, "body")) {
                    JS_FreeValue(ctx, anc);
                    return jsNull();
                }
                if (dtlIsFixedContainingBlock(ctx, global, wrapped_gcs, anc)) {
                    found_cb = true;
                    if (dtlIsShadowIncludingAncestor(ctx, anc, el)) return anc;
                }
            } else {
                if (dtlIsShadowIncludingAncestor(ctx, anc, el)) {
                    if (std.mem.eql(u8, atag, "body")) return anc;
                    const abox = dtlGetLayoutBox(ctx, global, anc);
                    let apbuf: [32]u8 = undefined;
                    const apos = apbuf[0..dtlGetPos(ctx, global, wrapped_gcs, anc, abox, &apbuf)];
                    JS_FreeValue(ctx, abox);
                    if (apos.len > 0 && !std.mem.eql(u8, apos, "static")) return anc;
                    if (dtlIsFixedContainingBlock(ctx, global, wrapped_gcs, anc)) return anc;
                }
            }
            const next_anc = dtlGetFlatTreeParentElement(ctx, anc);
            JS_FreeValue(ctx, anc);
            anc = next_anc;
        }
        JS_FreeValue(ctx, anc);
        return jsNull();
    }

    let anc = dtlGetFlatTreeParentElement(ctx, el);
    let hops: u32 = 0;
    while (dtlIsObj(anc) && hops < 128) : (hops += 1) {
        let abuf: [64]u8 = undefined;
        const atag = abuf[0..dtlGetTagLower(ctx, anc, &abuf)];
        const abox = dtlGetLayoutBox(ctx, global, anc);
        let apbuf: [32]u8 = undefined;
        const apos = apbuf[0..dtlGetPos(ctx, global, wrapped_gcs, anc, abox, &apbuf)];
        JS_FreeValue(ctx, abox);

        const is_shadow_inc = dtlIsShadowIncludingAncestor(ctx, anc, el);
        if (!is_shadow_inc) {
            if (std.mem.eql(u8, apos, "fixed")) {
                if (!dtlHasFixedContainingBlockAbove(ctx, global, wrapped_gcs, anc)) {
                    JS_FreeValue(ctx, anc);
                    return jsNull();
                }
            }
            const next_anc = dtlGetFlatTreeParentElement(ctx, anc);
            JS_FreeValue(ctx, anc);
            anc = next_anc;
            continue;
        }

        if (std.mem.eql(u8, atag, "body")) return anc;
        if (apos.len > 0 && !std.mem.eql(u8, apos, "static")) return anc;
        if (std.mem.eql(u8, pos, "static") && (std.mem.eql(u8, atag, "td") || std.mem.eql(u8, atag, "th") || std.mem.eql(u8, atag, "table"))) {
            return anc;
        }
        const next_anc = dtlGetFlatTreeParentElement(ctx, anc);
        JS_FreeValue(ctx, anc);
        anc = next_anc;
    }
    JS_FreeValue(ctx, anc);
    return jsNull();
}

fn dtlIsInFlatTree(ctx: *JSContext, el: JSValue): bool {
    if (!dtlIsObj(el)) return false;
    let cur = JS_DupValue(ctx, el);
    let hops: u32 = 0;
    while (dtlIsObj(cur) && hops < 256) : (hops += 1) {
        let tbuf: [64]u8 = undefined;
        const tag = tbuf[0..dtlGetTagLower(ctx, cur, &tbuf)];
        if (std.mem.eql(u8, tag, "html") || std.mem.eql(u8, tag, "body")) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        const next = dtlGetFlatTreeParentElement(ctx, cur);
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

@c fn dtlOffsetParentGetter(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const wrapped_gcs = unsafe { func_data[0]; }
    if (!dtlIsObj(this_val)) return jsNull();
    const nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    let nt: i32 = 0;
    const is_el = dtlIsNum(nt_v) && JS_ToInt32(ctx, &nt, nt_v) == 0 && nt == 1;
    JS_FreeValue(ctx, nt_v);
    if (!is_el) return jsNull();

    const ic = JS_GetPropertyStr(ctx, this_val, "isConnected");
    const conn = jsToBool(ctx, ic);
    JS_FreeValue(ctx, ic);
    if (!conn) return jsNull();
    if (!dtlIsInFlatTree(ctx, this_val)) return jsNull();

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const box = dtlGetLayoutBox(ctx, global, this_val);
    defer JS_FreeValue(ctx, box);
    return dtlFindOffsetParent(ctx, global, wrapped_gcs, this_val, box);
}

fn dtlBoxGetF64(ctx: *JSContext, box: JSValue, key: [*:0]const u8): f64 {
    const v = JS_GetPropertyStr(ctx, box, key);
    defer JS_FreeValue(ctx, v);
    let out: f64 = 0.0;
    if (JS_ToFloat64(ctx, &out, v) != 0 || std.math.isNan(out) || std.math.isInf(out)) return 0.0;
    return out;
}

fn dtlParseNumPrefix(s: []const u8): f64 {
    let i: usize = 0;
    while (i < s.len && (s[i] == ' ' || s[i] == '\t' || s[i] == ',')) : (i += 1) {}
    let end = i;
    if (end < s.len && (s[end] == '-' || s[end] == '+')) end += 1;
    let has_digit = false;
    while (end < s.len && ((s[end] >= '0' && s[end] <= '9') || s[end] == '.')) : (end += 1) {
        if (s[end] >= '0' && s[end] <= '9') has_digit = true;
    }
    if (!has_digit) return 0.0;
    return std.fmt.parseFloat(f64, s[i..end]) catch 0.0;
}

fn dtlParseNthArg(args_str: []const u8, idx: usize): f64 {
    let cur_idx: usize = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i <= args_str.len) : (i += 1) {
        if (i == args_str.len || args_str[i] == ',') {
            if (cur_idx == idx) {
                return dtlParseNumPrefix(args_str[start..i]);
            }
            cur_idx += 1;
            start = i + 1;
        }
    }
    return 0.0;
}

fn dtlGetTransformTranslate(ctx: *JSContext, global: JSValue, wrapped_gcs: JSValue, el: JSValue, is_y: bool): f64 {
    let args: [1]JSValue = [el];
    const cs = JS_Call(ctx, wrapped_gcs, global, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(cs)) {
        dtlClearExc(ctx);
        return 0.0;
    }
    defer JS_FreeValue(ctx, cs);
    if (!dtlIsObj(cs)) return 0.0;
    const tv = JS_GetPropertyStr(ctx, cs, "transform");
    defer JS_FreeValue(ctx, tv);
    if (!dtlIsStr(tv)) return 0.0;
    const alloc = std.heap.c_allocator;
    const sl = dtlToOwnedSlice(ctx, alloc, tv);
    defer if (sl.len > 0) { unsafe { alloc.free(sl); } } // QuickJS/cross-fn owned slice free
    const trimmed = dtlTrimAscii(sl);
    if (trimmed.len == 0 || dtlAsciiLowerEql(trimmed, "none")) return 0.0;

    let sum: f64 = 0.0;
    let pos: usize = 0;
    while (pos < trimmed.len) {
        if (lp := std.mem.indexOfPos(u8, trimmed, pos, "(")) {
            const rp = std.mem.indexOfPos(u8, trimmed, lp + 1, ")") ?? trimmed.len;
            const fname = dtlTrimAscii(trimmed[pos..lp]);
            const fargs = trimmed[lp + 1 .. rp];
            if (dtlAsciiLowerEql(fname, "translate") || dtlAsciiLowerEql(fname, "translate3d")) {
                sum += dtlParseNthArg(fargs, if (is_y) 1 else 0);
            } else if (dtlAsciiLowerEql(fname, "translatex")) {
                if (!is_y) sum += dtlParseNthArg(fargs, 0);
            } else if (dtlAsciiLowerEql(fname, "translatey")) {
                if (is_y) sum += dtlParseNthArg(fargs, 0);
            } else if (dtlAsciiLowerEql(fname, "matrix")) {
                sum += dtlParseNthArg(fargs, if (is_y) 5 else 4);
            } else if (dtlAsciiLowerEql(fname, "matrix3d")) {
                sum += dtlParseNthArg(fargs, if (is_y) 13 else 12);
            }
            pos = if (rp < trimmed.len) rp + 1 else trimmed.len;
        } else {
            break;
        }
    }
    return sum;
}

fn dtlSumTransformTranslateUpTo(ctx: *JSContext, global: JSValue, wrapped_gcs: JSValue, start_el: JSValue, stop_op: JSValue, is_y: bool): f64 {
    let sum: f64 = 0.0;
    let cur = JS_DupValue(ctx, start_el);
    let hops: u32 = 0;
    while (dtlIsObj(cur) && hops < 128) : (hops += 1) {
        if (dtlIsObj(stop_op) && cur.u.uint64 == stop_op.u.uint64) {
            JS_FreeValue(ctx, cur);
            return sum;
        }
        sum += dtlGetTransformTranslate(ctx, global, wrapped_gcs, cur, is_y);
        const next = dtlGetFlatTreeParentElement(ctx, cur);
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return sum;
}

fn dtlIsStickyStr(ctx: *JSContext, val: JSValue): bool {
    if (!dtlIsStr(val)) return false;
    let slen: usize = 0;
    const sptr = JS_ToCStringLen2(ctx, &slen, val, 0);
    if (sptr == null) return false;
    defer JS_FreeCString(ctx, sptr);
    const sl = unsafe { sptr.?[0..slen] };
    return dtlAsciiLowerEql(dtlTrimAscii(sl), "sticky");
}

fn dtlHasStickyInChain(ctx: *JSContext, global: JSValue, start_el: JSValue, start_box: JSValue): bool {
    if (dtlIsObj(start_box)) {
        const pv = JS_GetPropertyStr(ctx, start_box, "position");
        const is_s = dtlIsStickyStr(ctx, pv);
        JS_FreeValue(ctx, pv);
        if (is_s) return true;
    }
    const gcp = JS_GetPropertyStr(ctx, global, "__capsurf_get_computed_prop");
    defer JS_FreeValue(ctx, gcp);
    const has_gcp = JS_IsFunction(ctx, gcp);
    const j_pos = if (has_gcp) jsNewString(ctx, "position") else jsUndefined();
    defer JS_FreeValue(ctx, j_pos);

    let anc = dtlGetFlatTreeParentElement(ctx, start_el);
    let hops: u32 = 0;
    while (dtlIsObj(anc) && hops < 64) : (hops += 1) {
        let is_s = false;
        const nid = dtlGetNid(ctx, anc);
        if (nid > 0 && has_gcp) {
            let args: [2]JSValue = [jsInt(nid), j_pos];
            const pv = JS_Call(ctx, gcp, global, 2, unsafe { @ptrCast(&args[0]) });
            if (jsIsException(pv)) {
                dtlClearExc(ctx);
            } else {
                is_s = dtlIsStickyStr(ctx, pv);
                JS_FreeValue(ctx, pv);
            }
        } else {
            const abox = dtlGetLayoutBox(ctx, global, anc);
            if (dtlIsObj(abox)) {
                const pv = JS_GetPropertyStr(ctx, abox, "position");
                is_s = dtlIsStickyStr(ctx, pv);
                JS_FreeValue(ctx, pv);
            }
            JS_FreeValue(ctx, abox);
        }
        if (is_s) {
            JS_FreeValue(ctx, anc);
            return true;
        }
        const next_anc = dtlGetFlatTreeParentElement(ctx, anc);
        JS_FreeValue(ctx, anc);
        anc = next_anc;
    }
    JS_FreeValue(ctx, anc);
    return false;
}

fn dtlGetOwnPropGetter(ctx: *JSContext, global: JSValue, proto: JSValue, prop_name: []const u8): JSValue {
    if (!dtlIsObj(proto)) return jsUndefined();
    const obj_ctor = JS_GetPropertyStr(ctx, global, "Object");
    defer JS_FreeValue(ctx, obj_ctor);
    if (!dtlIsObj(obj_ctor) && !JS_IsFunction(ctx, obj_ctor)) return jsUndefined();
    const gopd = JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor");
    defer JS_FreeValue(ctx, gopd);
    if (!JS_IsFunction(ctx, gopd)) return jsUndefined();
    const j_prop = jsNewString(ctx, prop_name);
    defer JS_FreeValue(ctx, j_prop);
    let args: [2]JSValue = [proto, j_prop];
    const desc = JS_Call(ctx, gopd, obj_ctor, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(desc)) {
        dtlClearExc(ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, desc);
    if (!dtlIsObj(desc)) return jsUndefined();
    const getter = JS_GetPropertyStr(ctx, desc, "get");
    if (JS_IsFunction(ctx, getter)) return getter;
    JS_FreeValue(ctx, getter);
    return jsUndefined();
}

fn dtlOffsetCoord(ctx: *JSContext, this_val: JSValue, wrapped_gcs: JSValue, orig_getter: JSValue, is_y: bool): JSValue {
    if (!dtlIsObj(this_val)) return jsFloat(0.0);
    const nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    let nt: i32 = 0;
    const is_el = dtlIsNum(nt_v) && JS_ToInt32(ctx, &nt, nt_v) == 0 && nt == 1;
    JS_FreeValue(ctx, nt_v);
    if (!is_el) return jsFloat(0.0);

    const ic = JS_GetPropertyStr(ctx, this_val, "isConnected");
    const conn = jsToBool(ctx, ic);
    JS_FreeValue(ctx, ic);
    if (!conn) return jsFloat(0.0);
    if (!dtlIsInFlatTree(ctx, this_val)) return jsFloat(0.0);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const box = dtlGetLayoutBox(ctx, global, this_val);
    defer JS_FreeValue(ctx, box);
    if (!dtlIsObj(box) || dtlIsNoBox(ctx, global, wrapped_gcs, this_val, box)) return jsFloat(0.0);

    let tbuf: [64]u8 = undefined;
    const tag = tbuf[0..dtlGetTagLower(ctx, this_val, &tbuf)];
    if (std.mem.eql(u8, tag, "body")) return jsFloat(0.0);
    if (std.mem.eql(u8, tag, "html")) {
        const od = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
        let is_root = false;
        if (dtlIsObj(od)) {
            const doc_el = JS_GetPropertyStr(ctx, od, "documentElement");
            is_root = dtlIsObj(doc_el) && doc_el.u.uint64 == this_val.u.uint64;
            JS_FreeValue(ctx, doc_el);
        }
        JS_FreeValue(ctx, od);
        if (is_root) return jsFloat(0.0);
    }

    if (JS_IsFunction(ctx, orig_getter) && dtlHasStickyInChain(ctx, global, this_val, box)) {
        const nat_v = JS_Call(ctx, orig_getter, this_val, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
        if (jsIsException(nat_v)) {
            dtlClearExc(ctx);
        } else {
            let nat_f: f64 = 0.0;
            const ok = JS_ToFloat64(ctx, &nat_f, nat_v) == 0 && !std.math.isNan(nat_f) && !std.math.isInf(nat_f);
            JS_FreeValue(ctx, nat_v);
            if (ok) {
                const op_s = dtlFindOffsetParent(ctx, global, wrapped_gcs, this_val, box);
                defer JS_FreeValue(ctx, op_s);
                let stop_op = jsNull();
                if (dtlIsObj(op_s)) {
                    const op_s_box = dtlGetLayoutBox(ctx, global, op_s);
                    defer JS_FreeValue(ctx, op_s_box);
                    let op_s_tbuf: [64]u8 = undefined;
                    const op_s_tag = op_s_tbuf[0..dtlGetTagLower(ctx, op_s, &op_s_tbuf)];
                    let op_s_pbuf: [32]u8 = undefined;
                    const op_s_pos = op_s_pbuf[0..dtlGetPos(ctx, global, wrapped_gcs, op_s, op_s_box, &op_s_pbuf)];
                    if (!(std.mem.eql(u8, op_s_tag, "body") && std.mem.eql(u8, op_s_pos, "static"))) {
                        stop_op = op_s;
                    }
                }
                const tx_s = dtlSumTransformTranslateUpTo(ctx, global, wrapped_gcs, this_val, stop_op, is_y);
                return jsFloat(@round(nat_f - tx_s));
            }
        }
    }

    const el_coord = dtlBoxGetF64(ctx, box, if (is_y) "y" else "x");
    const op = dtlFindOffsetParent(ctx, global, wrapped_gcs, this_val, box);
    defer JS_FreeValue(ctx, op);
    if (!dtlIsObj(op)) {
        const tx = dtlSumTransformTranslateUpTo(ctx, global, wrapped_gcs, this_val, jsNull(), is_y);
        return jsFloat(@round(el_coord - tx));
    }

    const op_box = dtlGetLayoutBox(ctx, global, op);
    defer JS_FreeValue(ctx, op_box);
    if (!dtlIsObj(op_box)) {
        const tx = dtlSumTransformTranslateUpTo(ctx, global, wrapped_gcs, this_val, jsNull(), is_y);
        return jsFloat(@round(el_coord - tx));
    }

    let op_tbuf: [64]u8 = undefined;
    const op_tag = op_tbuf[0..dtlGetTagLower(ctx, op, &op_tbuf)];
    let op_pbuf: [32]u8 = undefined;
    const op_pos = op_pbuf[0..dtlGetPos(ctx, global, wrapped_gcs, op, op_box, &op_pbuf)];
    if (std.mem.eql(u8, op_tag, "body") && std.mem.eql(u8, op_pos, "static")) {
        const tx = dtlSumTransformTranslateUpTo(ctx, global, wrapped_gcs, this_val, jsNull(), is_y);
        return jsFloat(@round(el_coord - tx));
    }

    const tx = dtlSumTransformTranslateUpTo(ctx, global, wrapped_gcs, this_val, op, is_y);
    const op_coord = dtlBoxGetF64(ctx, op_box, if (is_y) "y" else "x");
    const op_border = dtlBoxGetF64(ctx, op_box, if (is_y) "borderTop" else "borderLeft");
    return jsFloat(@round((el_coord - tx) - (op_coord + op_border)));
}

@c fn dtlOffsetLeftGetter(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = magic;
    return dtlOffsetCoord(ctx, this_val, unsafe { func_data[0] }, unsafe { func_data[1] }, false);
}

@c fn dtlOffsetTopGetter(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = magic;
    return dtlOffsetCoord(ctx, this_val, unsafe { func_data[0] }, unsafe { func_data[1] }, true);
}

fn dtlIsWideCp(cp: u21): bool {
    return (cp >= 0x2E80 && cp <= 0x9FFF) ||
        (cp >= 0xAC00 && cp <= 0xD7AF) ||
        (cp >= 0xF900 && cp <= 0xFAFF) ||
        (cp >= 0xFE30 && cp <= 0xFE6F) ||
        (cp >= 0xFF00 && cp <= 0xFF60) ||
        (cp >= 0xFFE0 && cp <= 0xFFE6) ||
        (cp >= 0x20000 && cp <= 0x2FA1F);
}

@c fn dtlRectListItem(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let idx: i32 = 0;
    if (argc >= 1) * = JS_ToInt32(ctx, &idx, unsafe { argv[0] });
    if (idx < 0) return jsNull();
    const v = JS_GetPropertyUint32(ctx, this_val, u32(idx));
    if (jsIsUndefined(v)) return jsNull();
    return v;
}

@c fn dtlRangeGetClientRects(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const orig_gcr = unsafe { func_data[0]; }
    const orig_gcs = unsafe { func_data[1]; }

    const list = JS_Call(ctx, orig_gcr, this_val, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
    if (jsIsException(list)) return list;

    const col_v = JS_GetPropertyStr(ctx, this_val, "collapsed");
    const is_col = jsToBool(ctx, col_v);
    JS_FreeValue(ctx, col_v);
    if (is_col || !dtlIsObj(list)) return list;

    const lv = JS_GetPropertyStr(ctx, list, "length");
    let llen: i32 = 0;
    * = JS_ToInt32(ctx, &llen, lv);
    JS_FreeValue(ctx, lv);
    if (llen <= 0) return list;

    const sc = JS_GetPropertyStr(ctx, this_val, "startContainer");
    const ec = JS_GetPropertyStr(ctx, this_val, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    if (!dtlIsObj(sc) || !dtlSameVal(sc, ec)) return list;

    const nt_v = JS_GetPropertyStr(ctx, sc, "nodeType");
    let nt: i32 = 0;
    * = JS_ToInt32(ctx, &nt, nt_v);
    JS_FreeValue(ctx, nt_v);

    const so_v = JS_GetPropertyStr(ctx, this_val, "startOffset");
    const eo_v = JS_GetPropertyStr(ctx, this_val, "endOffset");
    let so: i32 = 0;
    let eo: i32 = 0;
    * = JS_ToInt32(ctx, &so, so_v);
    * = JS_ToInt32(ctx, &eo, eo_v);
    JS_FreeValue(ctx, so_v);
    JS_FreeValue(ctx, eo_v);

    const alloc = std.heap.c_allocator;
    let txt: []u8 = dtlEmptyU8();
    defer if (txt.len > 0) { unsafe { alloc.free(txt); } } // QuickJS/cross-fn owned slice free
    let host_el = jsNull();
    defer JS_FreeValue(ctx, host_el);

    if (nt == 3) {
        let raw_v = JS_GetPropertyStr(ctx, sc, "data");
        if (!dtlIsTruthy(ctx, raw_v)) {
            JS_FreeValue(ctx, raw_v);
            raw_v = JS_GetPropertyStr(ctx, sc, "textContent");
        }
        if (dtlIsTruthy(ctx, raw_v)) {
            const slice_fn = JS_GetPropertyStr(ctx, raw_v, "slice");
            if (JS_IsFunction(ctx, slice_fn)) {
                let s_args: [2]JSValue = [jsInt(so), jsInt(eo)];
                const sliced = JS_Call(ctx, slice_fn, raw_v, 2, unsafe { @ptrCast(&s_args[0]) });
                if (!jsIsException(sliced)) {
                    txt = dtlToOwnedSlice(ctx, alloc, sliced);
                    JS_FreeValue(ctx, sliced);
                } else {
                    dtlClearExc(ctx);
                }
            }
            JS_FreeValue(ctx, slice_fn);
        }
        JS_FreeValue(ctx, raw_v);
        host_el = JS_GetPropertyStr(ctx, sc, "parentElement");
        if (!dtlIsTruthy(ctx, host_el)) {
            JS_FreeValue(ctx, host_el);
            host_el = JS_GetPropertyStr(ctx, sc, "parentNode");
        }
    } else if (nt == 1 && so == 0) {
        const ch = JS_GetPropertyStr(ctx, sc, "childNodes");
        let ch_len: i32 = 0;
        if (dtlIsObj(ch)) {
            const clv = JS_GetPropertyStr(ctx, ch, "length");
            * = JS_ToInt32(ctx, &ch_len, clv);
            JS_FreeValue(ctx, clv);
        }
        JS_FreeValue(ctx, ch);
        if (eo == ch_len) {
            const tc = JS_GetPropertyStr(ctx, sc, "textContent");
            if (dtlIsTruthy(ctx, tc)) txt = dtlToOwnedSlice(ctx, alloc, tc);
            JS_FreeValue(ctx, tc);
            host_el = JS_DupValue(ctx, sc);
        }
    }

    if (txt.len == 0) return list;

    let has_wide = false;
    {
        let idx: usize = 0;
        while (cp := dtlNextCodepointLossy(txt, &idx)) {
            if (dtlIsWideCp(cp)) {
                has_wide = true;
                break;
            }
        }
    }
    if (!has_wide) return list;

    if (dtlIsObj(host_el)) {
        const st = JS_GetPropertyStr(ctx, host_el, "style");
        if (dtlIsObj(st)) {
            const lsv = JS_GetPropertyStr(ctx, st, "letterSpacing");
            if (lsv.tag == JS_TAG_STRING) {
                let ls_len: usize = 0;
                const ls_cs = JS_ToCStringLen2(ctx, &ls_len, lsv, 0);
                if (ls_cs != null) {
                    const ls_trimmed = std.mem.trim(u8, unsafe { ls_cs.?[0..ls_len] }, " \t\r\n");
                    const has_ls = ls_trimmed.len > 0;
                    JS_FreeCString(ctx, ls_cs);
                    if (has_ls) {
                        JS_FreeValue(ctx, lsv);
                        JS_FreeValue(ctx, st);
                        return list;
                    }
                }
            }
            JS_FreeValue(ctx, lsv);
        }
        JS_FreeValue(ctx, st);
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let fsz: f64 = 16.0;
    if (dtlIsObj(host_el)) {
        const hnt_v = JS_GetPropertyStr(ctx, host_el, "nodeType");
        let hnt: i32 = 0;
        const is_h_el = dtlIsNum(hnt_v) && JS_ToInt32(ctx, &hnt, hnt_v) == 0 && hnt == 1;
        JS_FreeValue(ctx, hnt_v);
        if (is_h_el) {
            let g_args: [1]JSValue = [host_el];
            const cs = JS_Call(ctx, orig_gcs, global, 1, unsafe { @ptrCast(&g_args[0]) });
            if (!jsIsException(cs)) {
                const fsv = JS_GetPropertyStr(ctx, cs, "fontSize");
                const pf = JS_GetPropertyStr(ctx, global, "parseFloat");
                if (JS_IsFunction(ctx, pf)) {
                    let p_args: [1]JSValue = [fsv];
                    const f_num = JS_Call(ctx, pf, global, 1, unsafe { @ptrCast(&p_args[0]) });
                    if (!jsIsException(f_num)) {
                        let fs: f64 = 0.0;
                        if (JS_ToFloat64(ctx, &fs, f_num) == 0 && !std.math.isNan(fs) && fs > 0.0 && fs != std.math.inf(f64)) {
                            fsz = fs;
                        }
                        JS_FreeValue(ctx, f_num);
                    } else {
                        dtlClearExc(ctx);
                    }
                }
                JS_FreeValue(ctx, pf);
                JS_FreeValue(ctx, fsv);
                JS_FreeValue(ctx, cs);
            } else {
                dtlClearExc(ctx);
            }
        }
    }

    let mw: f64 = 0.0;
    {
        let idx: usize = 0;
        while (cp := dtlNextCodepointLossy(txt, &idx)) {
            if (cp == 0x200E || cp == 0x200F || (cp >= 0x202A && cp <= 0x202E) || (cp >= 0x2066 && cp <= 0x2069)) {
                continue;
            }
            mw += if (dtlIsWideCp(cp)) fsz else (fsz * 0.5);
        }
    }

    const r0 = JS_GetPropertyUint32(ctx, list, 0);
    defer JS_FreeValue(ctx, r0);
    let rx: f64 = 0.0;
    let ry: f64 = 0.0;
    let rl: f64 = 0.0;
    let rt: f64 = 0.0;
    let rh: f64 = 0.0;
    const x_v = JS_GetPropertyStr(ctx, r0, "x");
    const y_v = JS_GetPropertyStr(ctx, r0, "y");
    const l_v = JS_GetPropertyStr(ctx, r0, "left");
    const t_v = JS_GetPropertyStr(ctx, r0, "top");
    const h_v = JS_GetPropertyStr(ctx, r0, "height");
    * = JS_ToFloat64(ctx, &rx, x_v);
    * = JS_ToFloat64(ctx, &ry, y_v);
    * = JS_ToFloat64(ctx, &rl, l_v);
    * = JS_ToFloat64(ctx, &rt, t_v);
    * = JS_ToFloat64(ctx, &rh, h_v);
    JS_FreeValue(ctx, x_v);
    JS_FreeValue(ctx, y_v);
    JS_FreeValue(ctx, l_v);
    JS_FreeValue(ctx, t_v);
    JS_FreeValue(ctx, h_v);
    if (std.math.isNan(rh) || rh < 0.0) rh = 0.0;
    const mh = @max(rh, fsz);

    let nr = jsUndefined();
    const dr_ctor = JS_GetPropertyStr(ctx, global, "DOMRect");
    if (JS_IsFunction(ctx, dr_ctor)) {
        let d_args: [4]JSValue = [jsFloat(rx), jsFloat(ry), jsFloat(mw), jsFloat(mh)];
        nr = JS_CallConstructor(ctx, dr_ctor, 4, unsafe { @ptrCast(&d_args[0]) });
        if (jsIsException(nr)) {
            dtlClearExc(ctx);
            nr = jsUndefined();
        }
    }
    JS_FreeValue(ctx, dr_ctor);

    if (jsIsUndefined(nr)) {
        nr = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, nr, "x", jsFloat(rx));
        * = JS_SetPropertyStr(ctx, nr, "y", jsFloat(ry));
        * = JS_SetPropertyStr(ctx, nr, "left", jsFloat(rl));
        * = JS_SetPropertyStr(ctx, nr, "top", jsFloat(rt));
        * = JS_SetPropertyStr(ctx, nr, "width", jsFloat(mw));
        * = JS_SetPropertyStr(ctx, nr, "height", jsFloat(mh));
        * = JS_SetPropertyStr(ctx, nr, "right", jsFloat(rl + mw));
        * = JS_SetPropertyStr(ctx, nr, "bottom", jsFloat(rt + mh));
    }

    const out = JS_NewArray(ctx);
    * = JS_SetPropertyUint32(ctx, out, 0, nr);
    * = JS_SetPropertyStr(ctx, out, "item", JS_NewCFunction2(ctx, dtlRectListItem, "item", 1, JS_CFUNC_generic, 0));
    JS_FreeValue(ctx, list);
    return out;
}

fn dtlRegisterCssGcsPatches(ctx: *JSContext, global: JSValue) {
    const orig_gcs = JS_GetPropertyStr(ctx, global, "getComputedStyle");
    if (!JS_IsFunction(ctx, orig_gcs)) {
        JS_FreeValue(ctx, orig_gcs);
        return;
    }
    defer JS_FreeValue(ctx, orig_gcs);

    // CSSStyleSheet.prototype._syncFromOwner media filter
    const css_ss = JS_GetPropertyStr(ctx, global, "CSSStyleSheet");
    if (dtlIsObj(css_ss) || JS_IsFunction(ctx, css_ss)) {
        const proto = JS_GetPropertyStr(ctx, css_ss, "prototype");
        if (dtlIsObj(proto)) {
            const orig_sync = JS_GetPropertyStr(ctx, proto, "_syncFromOwner");
            if (JS_IsFunction(ctx, orig_sync)) {
                let s_data: [1]JSValue = [orig_sync];
                const wrapped_sync = JS_NewCFunctionData2(ctx, dtlSyncFromOwnerWrapper, "_syncFromOwner", 0, 0, 1, unsafe { @ptrCast(&s_data[0]) });
                * = JS_SetPropertyStr(ctx, proto, "_syncFromOwner", wrapped_sync);
            }
            JS_FreeValue(ctx, orig_sync);
        }
        JS_FreeValue(ctx, proto);
    }
    JS_FreeValue(ctx, css_ss);

    // wrappedGcs
    const self_box = JS_NewObject(ctx);
    let wg_data: [2]JSValue = [orig_gcs, self_box];
    const wrapped_gcs = JS_NewCFunctionData2(ctx, dtlWrappedGcs, "getComputedStyle", 2, 0, 2, unsafe { @ptrCast(&wg_data[0]) });
    * = JS_SetPropertyStr(ctx, self_box, "fn", JS_DupValue(ctx, wrapped_gcs));
    JS_FreeValue(ctx, self_box);

    * = JS_SetPropertyStr(ctx, global, "getComputedStyle", JS_DupValue(ctx, wrapped_gcs));
    const win = JS_GetPropertyStr(ctx, global, "window");
    if (dtlIsObj(win)) {
        * = JS_SetPropertyStr(ctx, win, "getComputedStyle", JS_DupValue(ctx, wrapped_gcs));
    }

    // fetch wrapper
    const orig_fetch = JS_GetPropertyStr(ctx, global, "fetch");
    if (JS_IsFunction(ctx, orig_fetch)) {
        let f_data: [1]JSValue = [orig_fetch];
        const wrapped_fetch = JS_NewCFunctionData2(ctx, dtlWrappedFetch, "fetch", 1, 0, 1, unsafe { @ptrCast(&f_data[0]) });
        * = JS_SetPropertyStr(ctx, global, "fetch", JS_DupValue(ctx, wrapped_fetch));
        if (dtlIsObj(win)) {
            * = JS_SetPropertyStr(ctx, win, "fetch", JS_DupValue(ctx, wrapped_fetch));
        }
        JS_FreeValue(ctx, wrapped_fetch);
    }
    JS_FreeValue(ctx, orig_fetch);
    JS_FreeValue(ctx, win);

    // HTMLElement.prototype.offsetParent
    let op_proto = jsUndefined();
    const html_el = JS_GetPropertyStr(ctx, global, "HTMLElement");
    if (dtlIsObj(html_el) || JS_IsFunction(ctx, html_el)) {
        op_proto = JS_GetPropertyStr(ctx, html_el, "prototype");
    }
    JS_FreeValue(ctx, html_el);
    if (!dtlIsObj(op_proto)) {
        JS_FreeValue(ctx, op_proto);
        const el_ctor = JS_GetPropertyStr(ctx, global, "Element");
        if (dtlIsObj(el_ctor) || JS_IsFunction(ctx, el_ctor)) {
            op_proto = JS_GetPropertyStr(ctx, el_ctor, "prototype");
        }
        JS_FreeValue(ctx, el_ctor);
    }
    if (dtlIsObj(op_proto)) {
        let op_data: [1]JSValue = [wrapped_gcs];
        const op_get = JS_NewCFunctionData2(ctx, dtlOffsetParentGetter, "get offsetParent", 0, 0, 1, unsafe { @ptrCast(&op_data[0]) });
        const atom = JS_NewAtom(ctx, "offsetParent");
        const rc = JS_DefinePropertyGetSet(ctx, op_proto, atom, op_get, jsUndefined(), JS_PROP_CONFIGURABLE);
        if (rc < 0) dtlClearExc(ctx);
        JS_FreeAtom(ctx, atom);

        let el_proto_orig = jsUndefined();
        const el_ctor_orig = JS_GetPropertyStr(ctx, global, "Element");
        if (dtlIsObj(el_ctor_orig) || JS_IsFunction(ctx, el_ctor_orig)) {
            el_proto_orig = JS_GetPropertyStr(ctx, el_ctor_orig, "prototype");
        }
        JS_FreeValue(ctx, el_ctor_orig);

        let orig_ol_get = dtlGetOwnPropGetter(ctx, global, op_proto, "offsetLeft");
        if (!JS_IsFunction(ctx, orig_ol_get)) {
            JS_FreeValue(ctx, orig_ol_get);
            orig_ol_get = dtlGetOwnPropGetter(ctx, global, el_proto_orig, "offsetLeft");
        }
        let orig_ot_get = dtlGetOwnPropGetter(ctx, global, op_proto, "offsetTop");
        if (!JS_IsFunction(ctx, orig_ot_get)) {
            JS_FreeValue(ctx, orig_ot_get);
            orig_ot_get = dtlGetOwnPropGetter(ctx, global, el_proto_orig, "offsetTop");
        }
        JS_FreeValue(ctx, el_proto_orig);

        let ol_data: [2]JSValue = [wrapped_gcs, orig_ol_get];
        const ol_get = JS_NewCFunctionData2(ctx, dtlOffsetLeftGetter, "get offsetLeft", 0, 0, 2, unsafe { @ptrCast(&ol_data[0]) });
        const ol_atom = JS_NewAtom(ctx, "offsetLeft");
        const ol_rc = JS_DefinePropertyGetSet(ctx, op_proto, ol_atom, ol_get, jsUndefined(), JS_PROP_CONFIGURABLE);
        if (ol_rc < 0) dtlClearExc(ctx);
        JS_FreeAtom(ctx, ol_atom);
        JS_FreeValue(ctx, orig_ol_get);

        let ot_data: [2]JSValue = [wrapped_gcs, orig_ot_get];
        const ot_get = JS_NewCFunctionData2(ctx, dtlOffsetTopGetter, "get offsetTop", 0, 0, 2, unsafe { @ptrCast(&ot_data[0]) });
        const ot_atom = JS_NewAtom(ctx, "offsetTop");
        const ot_rc = JS_DefinePropertyGetSet(ctx, op_proto, ot_atom, ot_get, jsUndefined(), JS_PROP_CONFIGURABLE);
        if (ot_rc < 0) dtlClearExc(ctx);
        JS_FreeAtom(ctx, ot_atom);
        JS_FreeValue(ctx, orig_ot_get);
    }
    JS_FreeValue(ctx, op_proto);
    JS_FreeValue(ctx, wrapped_gcs);

    // Range.prototype.getClientRects
    const range_ctor = JS_GetPropertyStr(ctx, global, "Range");
    if (dtlIsObj(range_ctor) || JS_IsFunction(ctx, range_ctor)) {
        const r_proto = JS_GetPropertyStr(ctx, range_ctor, "prototype");
        if (dtlIsObj(r_proto)) {
            const orig_gcr = JS_GetPropertyStr(ctx, r_proto, "getClientRects");
            if (JS_IsFunction(ctx, orig_gcr)) {
                let gcr_data: [2]JSValue = [orig_gcr, orig_gcs];
                const wrapped_gcr = JS_NewCFunctionData2(ctx, dtlRangeGetClientRects, "getClientRects", 0, 0, 2, unsafe { @ptrCast(&gcr_data[0]) });
                * = JS_SetPropertyStr(ctx, r_proto, "getClientRects", wrapped_gcr);
            }
            JS_FreeValue(ctx, orig_gcr);
        }
        JS_FreeValue(ctx, r_proto);
    }
    JS_FreeValue(ctx, range_ctor);
}

// ============================================================================
// Part 3: UA Widgets & Attribute Hooks
// ============================================================================

@c fn dtlSetIframeImage(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    const iframe_bitmaps = unsafe { func_data[0]; }
    const node_id_v = dtlGetArg(argc, argv, 0);
    const w_v = dtlGetArg(argc, argv, 1);
    const h_v = dtlGetArg(argc, argv, 2);
    const rgba_v = dtlGetArg(argc, argv, 3);

    if (!dtlIsNum(node_id_v) || !dtlIsTruthy(ctx, w_v) || !dtlIsTruthy(ctx, h_v) || !dtlIsTruthy(ctx, rgba_v)) {
        return jsInt(-1);
    }
    let nid_f: f64 = 0.0;
    let wf: f64 = 0.0;
    let hf: f64 = 0.0;
    * = JS_ToFloat64(ctx, &nid_f, node_id_v);
    * = JS_ToFloat64(ctx, &wf, w_v);
    * = JS_ToFloat64(ctx, &hf, h_v);
    if (std.math.isNan(nid_f) || nid_f <= 0.0) return jsInt(-1);

    let w_i: i32 = 0;
    let h_i: i32 = 0;
    * = JS_ToInt32(ctx, &w_i, w_v);
    * = JS_ToInt32(ctx, &h_i, h_v);
    if (w_i <= 0 || h_i <= 0) return jsInt(-1);
    const need = usize(w_i) * usize(h_i) * 4;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let bytes_u8 = jsUndefined();
    const u8_ctor = JS_GetPropertyStr(ctx, global, "Uint8Array");
    defer JS_FreeValue(ctx, u8_ctor);
    if (JS_IsFunction(ctx, u8_ctor) && JS_IsInstanceOf(ctx, rgba_v, u8_ctor) > 0) {
        bytes_u8 = JS_DupValue(ctx, rgba_v);
    } else if (JS_IsFunction(ctx, u8_ctor)) {
        const buf_prop = JS_GetPropertyStr(ctx, rgba_v, "buffer");
        const src_arg = if (dtlIsTruthy(ctx, buf_prop)) buf_prop else JS_DupValue(ctx, rgba_v);
        if (!dtlIsTruthy(ctx, buf_prop)) JS_FreeValue(ctx, buf_prop);
        let u_args: [1]JSValue = [src_arg];
        bytes_u8 = JS_CallConstructor(ctx, u8_ctor, 1, unsafe { @ptrCast(&u_args[0]) });
        JS_FreeValue(ctx, src_arg);
        if (jsIsException(bytes_u8)) {
            dtlClearExc(ctx);
            return jsInt(-1);
        }
    }
    defer JS_FreeValue(ctx, bytes_u8);

    let blen: usize = 0;
    const bptr = JS_GetUint8Array(ctx, &blen, bytes_u8);
    if (bptr == null || blen < need) {
        dtlClearExc(ctx);
        return jsInt(-1);
    }

    const alloc = std.heap.c_allocator;
    const b64 = dtlBase64Encode(alloc, unsafe { bptr.?[0..need] });
    defer if (b64.len > 0) { unsafe { alloc.free(b64); } } // QuickJS/cross-fn owned slice free

    const entry_str = std.fmt.allocPrint(alloc, "{d}:{d}:{d}:{s}", .{ @as(i64, @intFromFloat(nid_f)), w_i, h_i, b64 }) catch return jsInt(-1);
    defer unsafe { alloc.free(entry_str); } // QuickJS/cross-fn owned slice free
    const entry_js = jsNewString(ctx, entry_str);

    const set_fn = JS_GetPropertyStr(ctx, iframe_bitmaps, "set");
    defer JS_FreeValue(ctx, set_fn);
    if (JS_IsFunction(ctx, set_fn)) {
        let s_args: [2]JSValue = [node_id_v, entry_js];
        const sr = JS_Call(ctx, set_fn, iframe_bitmaps, 2, unsafe { @ptrCast(&s_args[0]) });
        if (jsIsException(sr)) dtlClearExc(ctx) else JS_FreeValue(ctx, sr);
    }
    JS_FreeValue(ctx, entry_js);
    return jsInt(0);
}

fn dtlReadU32LE(bytes: []const u8, off: usize): u32 {
    return u32(bytes[off]) | (u32(bytes[off + 1]) << 8) | (u32(bytes[off + 2]) << 16) | (u32(bytes[off + 3]) << 24);
}

@c fn dtlGetCanvasBitmapsWrapper(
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
    const orig_fn = unsafe { func_data[0]; }
    const iframe_bitmaps = unsafe { func_data[1]; }
    const ks_sym = unsafe { func_data[2]; }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const alloc = std.heap.c_allocator;

    let res_buf = OwnedBytes.init(alloc);

    if (JS_IsFunction(ctx, orig_fn)) {
        const orig_r = JS_Call(ctx, orig_fn, global, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
        if (!jsIsException(orig_r)) {
            if (dtlIsTruthy(ctx, orig_r)) {
                const s = dtlToOwnedSlice(ctx, alloc, orig_r);
                * = res_buf.appendSlice(s) catch {};
                if (s.len > 0) unsafe { alloc.free(s); }
            }
            JS_FreeValue(ctx, orig_r);
        } else {
            dtlClearExc(ctx);
        }
    }

    const size_v = JS_GetPropertyStr(ctx, iframe_bitmaps, "size");
    let bm_size: i32 = 0;
    * = JS_ToInt32(ctx, &bm_size, size_v);
    JS_FreeValue(ctx, size_v);
    if (bm_size > 0) {
        const arr_ctor = JS_GetPropertyStr(ctx, global, "Array");
        const from_fn = JS_GetPropertyStr(ctx, arr_ctor, "from");
        const vals_fn = JS_GetPropertyStr(ctx, iframe_bitmaps, "values");
        if (JS_IsFunction(ctx, from_fn) && JS_IsFunction(ctx, vals_fn)) {
            const it = JS_Call(ctx, vals_fn, iframe_bitmaps, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
            if (!jsIsException(it)) {
                let f_args: [1]JSValue = [it];
                const varr = JS_Call(ctx, from_fn, arr_ctor, 1, unsafe { @ptrCast(&f_args[0]) });
                if (!jsIsException(varr)) {
                    const lv = JS_GetPropertyStr(ctx, varr, "length");
                    let vlen: i32 = 0;
                    * = JS_ToInt32(ctx, &vlen, lv);
                    JS_FreeValue(ctx, lv);
                    let i: i32 = 0;
                    while (i < vlen) : (i += 1) {
                        const ev = JS_GetPropertyUint32(ctx, varr, u32(i));
                        const es = dtlToOwnedSlice(ctx, alloc, ev);
                        JS_FreeValue(ctx, ev);
                        if (es.len > 0) {
                            if (res_buf.items.len > 0) * = res_buf.appendByte(';') catch {};
                            * = res_buf.appendSlice(es) catch {};
                            unsafe { alloc.free(es); }
                        }
                    }
                    JS_FreeValue(ctx, varr);
                } else {
                    dtlClearExc(ctx);
                }
                JS_FreeValue(ctx, it);
            } else {
                dtlClearExc(ctx);
            }
        }
        JS_FreeValue(ctx, vals_fn);
        JS_FreeValue(ctx, from_fn);
        JS_FreeValue(ctx, arr_ctor);
    }

    // RBI resources
    const ks_atom = JS_ValueToAtom(ctx, ks_sym);
    const cur_ks = JS_GetProperty(ctx, global, ks_atom);
    JS_FreeAtom(ctx, ks_atom);
    defer JS_FreeValue(ctx, cur_ks);
    if (dtlIsObj(cur_ks)) {
        const dd = JS_GetPropertyStr(ctx, cur_ks, "domDebug");
        defer JS_FreeValue(ctx, dd);
        const rbi_fn = if (dtlIsObj(dd)) JS_GetPropertyStr(ctx, dd, "renderRbiResources") else jsUndefined();
        defer JS_FreeValue(ctx, rbi_fn);
        const doc = JS_GetPropertyStr(ctx, global, "document");
        defer JS_FreeValue(ctx, doc);
        if (JS_IsFunction(ctx, rbi_fn) && dtlIsObj(doc)) {
            const qsa = JS_GetPropertyStr(ctx, doc, "querySelectorAll");
            defer JS_FreeValue(ctx, qsa);
            if (JS_IsFunction(ctx, qsa)) {
                const q_arg = jsNewString(ctx, "img[src]");
                let q_args: [1]JSValue = [q_arg];
                const all_imgs = JS_Call(ctx, qsa, doc, 1, unsafe { @ptrCast(&q_args[0]) });
                JS_FreeValue(ctx, q_arg);
                if (!jsIsException(all_imgs)) {
                    defer JS_FreeValue(ctx, all_imgs);
                    const lv = JS_GetPropertyStr(ctx, all_imgs, "length");
                    let ilen: i32 = 0;
                    * = JS_ToInt32(ctx, &ilen, lv);
                    JS_FreeValue(ctx, lv);

                    let img_nids = ManagedVec<u32>.init(alloc);
                    let i: i32 = 0;
                    while (i < ilen) : (i += 1) {
                        const im = JS_GetPropertyUint32(ctx, all_imgs, u32(i));
                        const nid = dtlGetNid(ctx, im);
                        JS_FreeValue(ctx, im);
                        if (nid > 0) * = img_nids.push(u32(nid)) catch {};
                    }
                    if (img_nids.items.len > 0) {
                        const hb_opt: ([]u8)? = unsafe { alloc.alloc(u8, img_nids.items.len * 8) } catch null;
                        if (*hash_bytes := hb_opt) {
                            defer unsafe { alloc.free(hash_bytes); } // QuickJS/cross-fn owned slice free
                            @memset(hash_bytes, 0);
                            let hi: usize = 0;
                            while (hi < img_nids.items.len) : (hi += 1) {
                                const nid = img_nids.items[hi];
                                hash_bytes[hi * 8] = u8(nid & 0xff);
                                hash_bytes[hi * 8 + 1] = u8((nid >> 8) & 0xff);
                                hash_bytes[hi * 8 + 2] = u8((nid >> 16) & 0xff);
                                hash_bytes[hi * 8 + 3] = u8((nid >> 24) & 0xff);
                            }
                            let empty_u8: [0]u8 = [];
                            const z0 = JS_NewUint8ArrayCopy(ctx, unsafe { @ptrCast(&empty_u8) }, 0);
                            const z1 = JS_NewUint8ArrayCopy(ctx, unsafe { @ptrCast(&empty_u8) }, 0);
                            const h_arr = JS_NewUint8ArrayCopy(ctx, unsafe { @ptrCast(hash_bytes.ptr) }, hash_bytes.len);
                            let r_args: [3]JSValue = [z0, z1, h_arr];
                            const out_v = JS_Call(ctx, rbi_fn, dd, 3, unsafe { @ptrCast(&r_args[0]) });
                            JS_FreeValue(ctx, z0);
                            JS_FreeValue(ctx, z1);
                            JS_FreeValue(ctx, h_arr);

                            if (!jsIsException(out_v)) {
                                defer JS_FreeValue(ctx, out_v);
                                let out_len: usize = 0;
                                const out_ptr = JS_GetUint8Array(ctx, &out_len, out_v);
                                if (out_ptr != null && out_len >= 4) {
                                    const out_bytes = unsafe { out_ptr.?[0..out_len]; }
                                    const count = dtlReadU32LE(out_bytes, 0);
                                    let pos: usize = 4;
                                    let ci: u32 = 0;
                                    while (ci < count && pos + 13 <= out_len) : (ci += 1) {
                                        const kind = out_bytes[pos];
                                        const payload_len = usize(dtlReadU32LE(out_bytes, pos + 9));
                                        if (kind == 2 && pos + 22 <= out_len) {
                                            const w = dtlReadU32LE(out_bytes, pos + 13);
                                            const h = dtlReadU32LE(out_bytes, pos + 17);
                                            const need = usize(w) * usize(h) * 4;
                                            const rgba_off = pos + 22;
                                            if (w > 0 && h > 0 && rgba_off + need <= out_len) {
                                                const target_nid = dtlReadU32LE(out_bytes, pos + 1);
                                                const nid = if (target_nid > 0) target_nid else if (usize(ci) < img_nids.items.len) img_nids.items[usize(ci)] else 0;
                                                if (nid > 0) {
                                                    const b64 = dtlBase64Encode(alloc, out_bytes[rgba_off..(rgba_off + need)]);
                                                    const item = std.fmt.allocPrint(alloc, "{d}:{d}:{d}:{s}", .{ nid, w, h, b64 }) catch dtlEmptyU8();
                                                    if (b64.len > 0) unsafe { alloc.free(b64); }
                                                    if (item.len > 0) {
                                                        if (res_buf.items.len > 0) * = res_buf.appendByte(';') catch {};
                                                        * = res_buf.appendSlice(item) catch {};
                                                        unsafe { alloc.free(item); }
                                                    }
                                                }
                                            }
                                        }
                                        pos += 13 + payload_len;
                                    }
                                } else {
                                    dtlClearExc(ctx);
                                }
                            } else {
                                dtlClearExc(ctx);
                            }
                        }
                    }
                } else {
                    dtlClearExc(ctx);
                }
            }
        }
    }

    return jsNewString(ctx, res_buf.items);
}

fn dtlDateNowMs(ctx: *JSContext, global: JSValue): f64 {
    const date_ctor = JS_GetPropertyStr(ctx, global, "Date");
    defer JS_FreeValue(ctx, date_ctor);
    const now_fn = JS_GetPropertyStr(ctx, date_ctor, "now");
    defer JS_FreeValue(ctx, now_fn);
    if (JS_IsFunction(ctx, now_fn)) {
        const nv = JS_Call(ctx, now_fn, date_ctor, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
        if (!jsIsException(nv)) {
            let ms: f64 = 0.0;
            * = JS_ToFloat64(ctx, &ms, nv);
            JS_FreeValue(ctx, nv);
            return ms;
        }
        dtlClearExc(ctx);
    }
    return 0.0;
}

fn dtlCloseSelectDropdown(ctx: *JSContext, state: JSValue) {
    const ov = JS_GetPropertyStr(ctx, state, "openOverlay");
    if (dtlIsObj(ov)) {
        const pn = JS_GetPropertyStr(ctx, ov, "parentNode");
        if (dtlIsObj(pn)) {
            const rc = JS_GetPropertyStr(ctx, pn, "removeChild");
            if (JS_IsFunction(ctx, rc)) {
                let args: [1]JSValue = [ov];
                const r = JS_Call(ctx, rc, pn, 1, unsafe { @ptrCast(&args[0]) });
                if (jsIsException(r)) dtlClearExc(ctx) else JS_FreeValue(ctx, r);
            }
            JS_FreeValue(ctx, rc);
        }
        JS_FreeValue(ctx, pn);
    }
    JS_FreeValue(ctx, ov);
    * = JS_SetPropertyStr(ctx, state, "openOverlay", jsNull());
    * = JS_SetPropertyStr(ctx, state, "openSelect", jsNull());
}

fn dtlOpenSelectDropdown(ctx: *JSContext, global: JSValue, state: JSValue, sel: JSValue) {
    dtlCloseSelectDropdown(ctx, state);
    const doc = JS_GetPropertyStr(ctx, global, "document");
    defer JS_FreeValue(ctx, doc);
    if (!dtlIsObj(doc) || !dtlIsObj(sel)) return;
    const body = JS_GetPropertyStr(ctx, doc, "body");
    defer JS_FreeValue(ctx, body);
    if (!dtlIsObj(body)) return;

    let left_v: f64 = 0.0;
    let bottom_v: f64 = 24.0;
    let width_v: f64 = 200.0;
    const gbcr = JS_GetPropertyStr(ctx, sel, "getBoundingClientRect");
    if (JS_IsFunction(ctx, gbcr)) {
        const r = JS_Call(ctx, gbcr, sel, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
        if (!jsIsException(r)) {
            if (dtlIsObj(r)) {
                const lv = JS_GetPropertyStr(ctx, r, "left");
                const bv = JS_GetPropertyStr(ctx, r, "bottom");
                const wv = JS_GetPropertyStr(ctx, r, "width");
                if (dtlIsNum(lv)) * = JS_ToFloat64(ctx, &left_v, lv);
                if (dtlIsNum(bv)) * = JS_ToFloat64(ctx, &bottom_v, bv);
                if (dtlIsNum(wv)) * = JS_ToFloat64(ctx, &width_v, wv);
                JS_FreeValue(ctx, lv);
                JS_FreeValue(ctx, bv);
                JS_FreeValue(ctx, wv);
            }
            JS_FreeValue(ctx, r);
        } else {
            dtlClearExc(ctx);
        }
    }
    JS_FreeValue(ctx, gbcr);
    const w = if (width_v > 120.0) width_v else 120.0;

    const ce = JS_GetPropertyStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce);
    if (!JS_IsFunction(ctx, ce)) return;

    const div_str = jsNewString(ctx, "div");
    let c_args: [1]JSValue = [div_str];
    const overlay = JS_Call(ctx, ce, doc, 1, unsafe { @ptrCast(&c_args[0]) });
    JS_FreeValue(ctx, div_str);
    if (jsIsException(overlay)) {
        dtlClearExc(ctx);
        return;
    }
    defer JS_FreeValue(ctx, overlay);

    const sa = JS_GetPropertyStr(ctx, overlay, "setAttribute");
    if (JS_IsFunction(ctx, sa)) {
        const a0 = jsNewString(ctx, "data-kitesurf-ua");
        const a1 = jsNewString(ctx, "select-dropdown");
        let s_args: [2]JSValue = [a0, a1];
        const sr = JS_Call(ctx, sa, overlay, 2, unsafe { @ptrCast(&s_args[0]) });
        if (jsIsException(sr)) dtlClearExc(ctx) else JS_FreeValue(ctx, sr);
        JS_FreeValue(ctx, a0);
        JS_FreeValue(ctx, a1);
    }
    JS_FreeValue(ctx, sa);

    const alloc = std.heap.c_allocator;
    const css_str = std.fmt.allocPrint(alloc, "position:fixed;left:{d}px;top:{d}px;width:{d}px;background:#ffffff;border:1px solid #888;z-index:2147483647;display:block;", .{ left_v, bottom_v, w }) catch "";
    const ov_st = JS_GetPropertyStr(ctx, overlay, "style");
    if (dtlIsObj(ov_st) && css_str.len > 0) {
        * = JS_SetPropertyStr(ctx, ov_st, "cssText", jsNewString(ctx, css_str));
    }
    if (css_str.len > 0) unsafe { alloc.free(css_str); }
    JS_FreeValue(ctx, ov_st);

    const qsa = JS_GetPropertyStr(ctx, sel, "querySelectorAll");
    let opts = jsUndefined();
    if (JS_IsFunction(ctx, qsa)) {
        const opt_s = jsNewString(ctx, "option");
        let q_args: [1]JSValue = [opt_s];
        opts = JS_Call(ctx, qsa, sel, 1, unsafe { @ptrCast(&q_args[0]) });
        JS_FreeValue(ctx, opt_s);
        if (jsIsException(opts)) {
            dtlClearExc(ctx);
            opts = jsUndefined();
        }
    }
    JS_FreeValue(ctx, qsa);

    if (dtlIsObj(opts)) {
        const lv = JS_GetPropertyStr(ctx, opts, "length");
        let olen: i32 = 0;
        * = JS_ToInt32(ctx, &olen, lv);
        JS_FreeValue(ctx, lv);

        const ov_ac = JS_GetPropertyStr(ctx, overlay, "appendChild");
        let i: i32 = 0;
        while (i < olen) : (i += 1) {
            const opt = JS_GetPropertyUint32(ctx, opts, u32(i));
            const row_s = jsNewString(ctx, "div");
            let r_args: [1]JSValue = [row_s];
            const row = JS_Call(ctx, ce, doc, 1, unsafe { @ptrCast(&r_args[0]) });
            JS_FreeValue(ctx, row_s);
            if (!jsIsException(row)) {
                const tc = JS_GetPropertyStr(ctx, opt, "textContent");
                * = JS_SetPropertyStr(ctx, row, "textContent", if (dtlIsTruthy(ctx, tc)) tc else jsNewString(ctx, ""));
                if (!dtlIsTruthy(ctx, tc)) JS_FreeValue(ctx, tc);
                const rst = JS_GetPropertyStr(ctx, row, "style");
                if (dtlIsObj(rst)) {
                    * = JS_SetPropertyStr(ctx, rst, "cssText", jsNewString(ctx, "display:block;height:24px;line-height:24px;padding:0 6px;box-sizing:border-box;"));
                }
                JS_FreeValue(ctx, rst);
                * = JS_SetPropertyStr(ctx, row, "_ksSelect", JS_DupValue(ctx, sel));
                * = JS_SetPropertyStr(ctx, row, "_ksOption", JS_DupValue(ctx, opt));
                if (JS_IsFunction(ctx, ov_ac)) {
                    let a_args: [1]JSValue = [row];
                    const ar = JS_Call(ctx, ov_ac, overlay, 1, unsafe { @ptrCast(&a_args[0]) });
                    if (jsIsException(ar)) dtlClearExc(ctx) else JS_FreeValue(ctx, ar);
                }
                JS_FreeValue(ctx, row);
            } else {
                dtlClearExc(ctx);
            }
            JS_FreeValue(ctx, opt);
        }
        JS_FreeValue(ctx, ov_ac);
    }
    JS_FreeValue(ctx, opts);

    const body_ac = JS_GetPropertyStr(ctx, body, "appendChild");
    if (JS_IsFunction(ctx, body_ac)) {
        let a_args: [1]JSValue = [overlay];
        const ar = JS_Call(ctx, body_ac, body, 1, unsafe { @ptrCast(&a_args[0]) });
        if (jsIsException(ar)) dtlClearExc(ctx) else JS_FreeValue(ctx, ar);
    }
    JS_FreeValue(ctx, body_ac);

    * = JS_SetPropertyStr(ctx, state, "openSelect", JS_DupValue(ctx, sel));
    * = JS_SetPropertyStr(ctx, state, "openOverlay", JS_DupValue(ctx, overlay));
}

fn dtlFindSelectAncestor(ctx: *JSContext, el: JSValue): JSValue {
    let cur = JS_DupValue(ctx, el);
    while (dtlIsObj(cur)) {
        const nt_v = JS_GetPropertyStr(ctx, cur, "nodeType");
        let nt: i32 = 0;
        const is_el = dtlIsNum(nt_v) && JS_ToInt32(ctx, &nt, nt_v) == 0 && nt == 1;
        JS_FreeValue(ctx, nt_v);
        if (!is_el) break;

        let tbuf: [64]u8 = undefined;
        const tag = tbuf[0..dtlGetTagLower(ctx, cur, &tbuf)];
        if (std.mem.eql(u8, tag, "select")) return cur;

        let next_cur = JS_GetPropertyStr(ctx, cur, "parentNode");
        if (!dtlIsObj(next_cur)) {
            JS_FreeValue(ctx, next_cur);
            next_cur = JS_GetPropertyStr(ctx, cur, "parentElement");
        }
        JS_FreeValue(ctx, cur);
        cur = next_cur;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}

fn dtlHitOverlayRow(ctx: *JSContext, state: JSValue, tgt: JSValue, ev: JSValue): JSValue {
    const ov = JS_GetPropertyStr(ctx, state, "openOverlay");
    defer JS_FreeValue(ctx, ov);
    if (!dtlIsObj(ov)) return jsNull();
    const osel = JS_GetPropertyStr(ctx, state, "openSelect");
    defer JS_FreeValue(ctx, osel);

    let cur = JS_DupValue(ctx, tgt);
    while (dtlIsObj(cur)) {
        const ko = JS_GetPropertyStr(ctx, cur, "_ksOption");
        const ks = JS_GetPropertyStr(ctx, cur, "_ksSelect");
        const hit = dtlIsTruthy(ctx, ko) && dtlSameVal(ks, osel);
        JS_FreeValue(ctx, ko);
        JS_FreeValue(ctx, ks);
        if (hit) return cur;

        let next_cur = JS_GetPropertyStr(ctx, cur, "parentNode");
        if (!dtlIsObj(next_cur)) {
            JS_FreeValue(ctx, next_cur);
            next_cur = JS_GetPropertyStr(ctx, cur, "parentElement");
        }
        JS_FreeValue(ctx, cur);
        cur = next_cur;
    }
    JS_FreeValue(ctx, cur);

    const cx_v = JS_GetPropertyStr(ctx, ev, "clientX");
    const cy_v = JS_GetPropertyStr(ctx, ev, "clientY");
    defer JS_FreeValue(ctx, cx_v);
    defer JS_FreeValue(ctx, cy_v);
    if (dtlIsNum(cx_v) && dtlIsNum(cy_v)) {
        let cx: f64 = 0.0;
        let cy: f64 = 0.0;
        * = JS_ToFloat64(ctx, &cx, cx_v);
        * = JS_ToFloat64(ctx, &cy, cy_v);
        const kids = JS_GetPropertyStr(ctx, ov, "children");
        defer JS_FreeValue(ctx, kids);
        if (dtlIsObj(kids)) {
            const lv = JS_GetPropertyStr(ctx, kids, "length");
            let klen: i32 = 0;
            * = JS_ToInt32(ctx, &klen, lv);
            JS_FreeValue(ctx, lv);
            let i: i32 = 0;
            while (i < klen) : (i += 1) {
                const row = JS_GetPropertyUint32(ctx, kids, u32(i));
                const gbcr = JS_GetPropertyStr(ctx, row, "getBoundingClientRect");
                if (JS_IsFunction(ctx, gbcr)) {
                    const rr = JS_Call(ctx, gbcr, row, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
                    if (!jsIsException(rr)) {
                        let rl: f64 = 0.0;
                        let rright: f64 = 0.0;
                        let rtop: f64 = 0.0;
                        let rbot: f64 = 0.0;
                        const v0 = JS_GetPropertyStr(ctx, rr, "left");
                        const v1 = JS_GetPropertyStr(ctx, rr, "right");
                        const v2 = JS_GetPropertyStr(ctx, rr, "top");
                        const v3 = JS_GetPropertyStr(ctx, rr, "bottom");
                        * = JS_ToFloat64(ctx, &rl, v0);
                        * = JS_ToFloat64(ctx, &rright, v1);
                        * = JS_ToFloat64(ctx, &rtop, v2);
                        * = JS_ToFloat64(ctx, &rbot, v3);
                        JS_FreeValue(ctx, v0);
                        JS_FreeValue(ctx, v1);
                        JS_FreeValue(ctx, v2);
                        JS_FreeValue(ctx, v3);
                        JS_FreeValue(ctx, rr);
                        if (cx >= rl && cx <= rright && cy >= rtop && cy <= rbot) {
                            JS_FreeValue(ctx, gbcr);
                            return row;
                        }
                    } else {
                        dtlClearExc(ctx);
                    }
                }
                JS_FreeValue(ctx, gbcr);
                JS_FreeValue(ctx, row);
            }
        }
    }
    return jsNull();
}

fn dtlHandleSelectEvent(ctx: *JSContext, global: JSValue, state: JSValue, ev: JSValue, target: JSValue) {
    if (!dtlIsObj(ev)) return;
    const handled_v = JS_GetPropertyStr(ctx, ev, "_ksSelectHandled");
    const already = jsToBool(ctx, handled_v);
    JS_FreeValue(ctx, handled_v);
    if (already) return;

    const et_v = JS_GetPropertyStr(ctx, ev, "type");
    defer JS_FreeValue(ctx, et_v);
    const alloc = std.heap.c_allocator;
    const et = dtlToOwnedSlice(ctx, alloc, et_v);
    defer if (et.len > 0) { unsafe { alloc.free(et); } } // QuickJS/cross-fn owned slice free
    if (!std.mem.eql(u8, et, "mousedown") && !std.mem.eql(u8, et, "click")) return;

    * = JS_SetPropertyStr(ctx, ev, "_ksSelectHandled", jsBool(true));

    const ov_chk = JS_GetPropertyStr(ctx, state, "openOverlay");
    if (dtlIsObj(ov_chk)) {
        const pn = JS_GetPropertyStr(ctx, ov_chk, "parentNode");
        const has_pn = dtlIsTruthy(ctx, pn);
        JS_FreeValue(ctx, pn);
        if (!has_pn) {
            * = JS_SetPropertyStr(ctx, state, "openOverlay", jsNull());
            * = JS_SetPropertyStr(ctx, state, "openSelect", jsNull());
        }
    }
    JS_FreeValue(ctx, ov_chk);

    let tgt = JS_DupValue(ctx, target);
    const ev_tgt = JS_GetPropertyStr(ctx, ev, "target");
    if (dtlIsObj(ev_tgt)) {
        const nt_v = JS_GetPropertyStr(ctx, ev_tgt, "nodeType");
        let nt: i32 = 0;
        if (dtlIsNum(nt_v) && JS_ToInt32(ctx, &nt, nt_v) == 0 && nt == 1) {
            JS_FreeValue(ctx, tgt);
            tgt = JS_DupValue(ctx, ev_tgt);
        }
        JS_FreeValue(ctx, nt_v);
    }
    JS_FreeValue(ctx, ev_tgt);
    defer JS_FreeValue(ctx, tgt);

    const last_v = JS_GetPropertyStr(ctx, state, "lastOpenMs");
    let last_ms: f64 = 0.0;
    if (dtlIsNum(last_v)) * = JS_ToFloat64(ctx, &last_ms, last_v);
    JS_FreeValue(ctx, last_v);

    if (std.mem.eql(u8, et, "click") && (dtlDateNowMs(ctx, global) - last_ms) < 100.0) {
        return;
    }

    const cur_ov = JS_GetPropertyStr(ctx, state, "openOverlay");
    const has_ov = dtlIsObj(cur_ov);
    JS_FreeValue(ctx, cur_ov);

    if (has_ov) {
        const row = dtlHitOverlayRow(ctx, state, tgt, ev);
        defer JS_FreeValue(ctx, row);
        if (dtlIsObj(row)) {
            const opt = JS_GetPropertyStr(ctx, row, "_ksOption");
            defer JS_FreeValue(ctx, opt);
            if (dtlIsObj(opt)) {
                const sel = JS_GetPropertyStr(ctx, row, "_ksSelect");
                defer JS_FreeValue(ctx, sel);
                const dis_v = JS_GetPropertyStr(ctx, opt, "disabled");
                const is_dis = jsToBool(ctx, dis_v) || dtlHasAttr(ctx, opt, "disabled");
                JS_FreeValue(ctx, dis_v);
                if (!is_dis && dtlIsObj(sel)) {
                    let new_val = jsUndefined();
                    if (dtlHasAttr(ctx, opt, "value")) {
                        const va = dtlGetAttrSlice(ctx, alloc, opt, "value");
                        new_val = jsNewString(ctx, va);
                        if (va.len > 0) unsafe { alloc.free(va); }
                    } else {
                        const tc = JS_GetPropertyStr(ctx, opt, "textContent");
                        new_val = if (dtlIsTruthy(ctx, tc)) tc else jsNewString(ctx, "");
                        if (!dtlIsTruthy(ctx, tc)) JS_FreeValue(ctx, tc);
                    }
                    * = JS_SetPropertyStr(ctx, sel, "value", new_val);
                    dtlCloseSelectDropdown(ctx, state);

                    const ev_ctor = JS_GetPropertyStr(ctx, global, "Event");
                    const de_fn = JS_GetPropertyStr(ctx, sel, "dispatchEvent");
                    if (JS_IsFunction(ctx, ev_ctor) && JS_IsFunction(ctx, de_fn)) {
                        const opt_obj = JS_NewObject(ctx);
                        * = JS_SetPropertyStr(ctx, opt_obj, "bubbles", jsBool(true));

                        const in_s = jsNewString(ctx, "input");
                        let e1_args: [2]JSValue = [in_s, opt_obj];
                        const e1 = JS_CallConstructor(ctx, ev_ctor, 2, unsafe { @ptrCast(&e1_args[0]) });
                        JS_FreeValue(ctx, in_s);
                        if (!jsIsException(e1)) {
                            let d1_args: [1]JSValue = [e1];
                            const dr1 = JS_Call(ctx, de_fn, sel, 1, unsafe { @ptrCast(&d1_args[0]) });
                            if (jsIsException(dr1)) dtlClearExc(ctx) else JS_FreeValue(ctx, dr1);
                            JS_FreeValue(ctx, e1);
                        } else {
                            dtlClearExc(ctx);
                        }

                        const ch_s = jsNewString(ctx, "change");
                        let e2_args: [2]JSValue = [ch_s, opt_obj];
                        const e2 = JS_CallConstructor(ctx, ev_ctor, 2, unsafe { @ptrCast(&e2_args[0]) });
                        JS_FreeValue(ctx, ch_s);
                        if (!jsIsException(e2)) {
                            let d2_args: [1]JSValue = [e2];
                            const dr2 = JS_Call(ctx, de_fn, sel, 1, unsafe { @ptrCast(&d2_args[0]) });
                            if (jsIsException(dr2)) dtlClearExc(ctx) else JS_FreeValue(ctx, dr2);
                            JS_FreeValue(ctx, e2);
                        } else {
                            dtlClearExc(ctx);
                        }
                        JS_FreeValue(ctx, opt_obj);
                    }
                    JS_FreeValue(ctx, de_fn);
                    JS_FreeValue(ctx, ev_ctor);
                }
                return;
            }
        }
        const clicked_sel = dtlFindSelectAncestor(ctx, tgt);
        defer JS_FreeValue(ctx, clicked_sel);
        const cur_osel = JS_GetPropertyStr(ctx, state, "openSelect");
        const was_same = dtlIsObj(clicked_sel) && dtlSameVal(clicked_sel, cur_osel);
        JS_FreeValue(ctx, cur_osel);
        dtlCloseSelectDropdown(ctx, state);
        if (dtlIsObj(clicked_sel) && !was_same) {
            dtlOpenSelectDropdown(ctx, global, state, clicked_sel);
            * = JS_SetPropertyStr(ctx, state, "lastOpenMs", jsFloat(dtlDateNowMs(ctx, global)));
        }
        return;
    }

    const sel = dtlFindSelectAncestor(ctx, tgt);
    defer JS_FreeValue(ctx, sel);
    if (dtlIsObj(sel)) {
        dtlOpenSelectDropdown(ctx, global, state, sel);
        * = JS_SetPropertyStr(ctx, state, "lastOpenMs", jsFloat(dtlDateNowMs(ctx, global)));
    }
}

@c fn dtlWrappedDispatchEvent(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const orig_dispatch = unsafe { func_data[0]; }
    const state = unsafe { func_data[1]; }
    const ev = dtlGetArg(argc, argv, 0);

    let d_args: [1]JSValue = [ev];
    const ret = JS_Call(ctx, orig_dispatch, this_val, 1, unsafe { @ptrCast(&d_args[0]) });
    if (jsIsException(ret)) return ret;

    if (jsToBool(ctx, ret) && dtlIsObj(ev)) {
        const dp_v = JS_GetPropertyStr(ctx, ev, "defaultPrevented");
        const is_dp = jsToBool(ctx, dp_v);
        JS_FreeValue(ctx, dp_v);
        if (!is_dp) {
            const global = JS_GetGlobalObject(ctx);
            dtlHandleSelectEvent(ctx, global, state, ev, this_val);
            JS_FreeValue(ctx, global);
        }
    }
    return ret;
}

fn dtlParseFirstSrcsetUrl(raw: []const u8): []const u8 {
    let it = std.mem.splitScalar(u8, raw, ',');
    while (part := it.next()) {
        const t = dtlTrimAscii(part);
        if (t.len == 0) continue;
        let i: usize = 0;
        while (i < t.len) : (i += 1) {
            const ch = t[i];
            if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') break;
        }
        const url = t[0..i];
        if (url.len > 0) return url;
    }
    return "";
}

fn dtlIsFetchableImgUrl(u: []const u8): bool {
    if (u.len == 0) return false;
    if (!((u[0] >= 'a' && u[0] <= 'z') || (u[0] >= 'A' && u[0] <= 'Z'))) return true;
    let i: usize = 1;
    while (i < u.len) : (i += 1) {
        const ch = u[i];
        if (ch == ':') {
            const sch = u[0..i];
            return dtlAsciiLowerEql(sch, "http") || dtlAsciiLowerEql(sch, "https") || dtlAsciiLowerEql(sch, "data") || dtlAsciiLowerEql(sch, "blob");
        }
        const is_scheme_ch = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '+' || ch == '.' || ch == '-';
        if (!is_scheme_ch) return true;
    }
    return true;
}

@c fn dtlImgAsyncFireEvent(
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
    const is_error = magic != 0;
    const el = unsafe { func_data[0]; }
    const seq_v = unsafe { func_data[1]; }
    const cand_v = unsafe { func_data[2]; }

    const cur_seq_v = JS_GetPropertyStr(ctx, el, "_imgLoadSeq");
    const same_seq = dtlSameVal(cur_seq_v, seq_v);
    JS_FreeValue(ctx, cur_seq_v);
    if (!same_seq) return jsUndefined();

    * = JS_SetPropertyStr(ctx, el, "_imgComplete", jsBool(true));
    if (is_error) {
        * = JS_SetPropertyStr(ctx, el, "_imgError", jsBool(true));
        * = JS_SetPropertyStr(ctx, el, "_lastCandidate", JS_DupValue(ctx, cand_v));
        const dims = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, dims, "width", jsInt(0));
        * = JS_SetPropertyStr(ctx, dims, "height", jsInt(0));
        * = JS_SetPropertyStr(ctx, el, "_lastDims", dims);
    } else {
        * = JS_SetPropertyStr(ctx, el, "_imgError", jsBool(false));
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ev_ctor = JS_GetPropertyStr(ctx, global, "Event");
    const de_fn = JS_GetPropertyStr(ctx, el, "dispatchEvent");
    if (JS_IsFunction(ctx, ev_ctor) && JS_IsFunction(ctx, de_fn)) {
        const ename = if (is_error) jsNewString(ctx, "error") else jsNewString(ctx, "load");
        let e_args: [1]JSValue = [ename];
        const ev = JS_CallConstructor(ctx, ev_ctor, 1, unsafe { @ptrCast(&e_args[0]) });
        JS_FreeValue(ctx, ename);
        if (!jsIsException(ev)) {
            let d_args: [1]JSValue = [ev];
            const dr = JS_Call(ctx, de_fn, el, 1, unsafe { @ptrCast(&d_args[0]) });
            if (jsIsException(dr)) dtlClearExc(ctx) else JS_FreeValue(ctx, dr);
            JS_FreeValue(ctx, ev);
        } else {
            dtlClearExc(ctx);
        }
    }
    JS_FreeValue(ctx, de_fn);
    JS_FreeValue(ctx, ev_ctor);
    return jsUndefined();
}

fn dtlSyncCheckedState(ctx: *JSContext, el: JSValue, b: bool) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_v = JS_GetPropertyStr(ctx, g, "__capsurf_set_checked_state");
    defer JS_FreeValue(ctx, fn_v);
    if (JS_IsFunction(ctx, fn_v)) {
        let args: [2]JSValue = [el, jsBool(b)];
        const r = JS_Call(ctx, fn_v, g, 2, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, r);
    }
}

@c fn dtlWrappedSetAttribute(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const orig_set_attr = unsafe { func_data[0]; }
    if (argc < 2) {
        return JS_Call(ctx, orig_set_attr, this_val, argc, argv);
    }
    const name_v = dtlGetArg(argc, argv, 0);
    const val_v = dtlGetArg(argc, argv, 1);

    let s_args: [2]JSValue = [name_v, val_v];
    const res = JS_Call(ctx, orig_set_attr, this_val, 2, unsafe { @ptrCast(&s_args[0]) });
    if (jsIsException(res)) return res;

    let tbuf: [64]u8 = undefined;
    const tag = tbuf[0..dtlGetTagLower(ctx, this_val, &tbuf)];
    const alloc = std.heap.c_allocator;

    if (std.mem.eql(u8, tag, "img")) {
        const ln_raw = dtlToOwnedSlice(ctx, alloc, name_v);
        defer if (ln_raw.len > 0) { unsafe { alloc.free(ln_raw); } } // QuickJS/cross-fn owned slice free
        if (dtlAsciiLowerEql(ln_raw, "srcset") || dtlAsciiLowerEql(ln_raw, "src")) {
            const srcset_raw = dtlGetAttrSlice(ctx, alloc, this_val, "srcset");
            const src_raw = dtlGetAttrSlice(ctx, alloc, this_val, "src");
            defer if (srcset_raw.len > 0) { unsafe { alloc.free(srcset_raw); } } // QuickJS/cross-fn owned slice free
            defer if (src_raw.len > 0) { unsafe { alloc.free(src_raw); } } // QuickJS/cross-fn owned slice free

            const candidate = if (srcset_raw.len > 0) dtlParseFirstSrcsetUrl(srcset_raw) else src_raw;
            if (src_raw.len == 0 && srcset_raw.len == 0) {
                * = JS_SetPropertyStr(ctx, this_val, "_imgComplete", jsBool(true));
                * = JS_SetPropertyStr(ctx, this_val, "_lastCandidate", jsNewString(ctx, ""));
                const dims = JS_NewObject(ctx);
                * = JS_SetPropertyStr(ctx, dims, "width", jsInt(0));
                * = JS_SetPropertyStr(ctx, dims, "height", jsInt(0));
                * = JS_SetPropertyStr(ctx, this_val, "_lastDims", dims);
            } else if (candidate.len == 0 || !dtlIsFetchableImgUrl(candidate)) {
                * = JS_SetPropertyStr(ctx, this_val, "_imgComplete", jsBool(false));
                const prev_seq_v = JS_GetPropertyStr(ctx, this_val, "_imgLoadSeq");
                let prev_seq: i32 = 0;
                if (dtlIsNum(prev_seq_v)) * = JS_ToInt32(ctx, &prev_seq, prev_seq_v);
                JS_FreeValue(ctx, prev_seq_v);
                const seq_v = jsInt(prev_seq + 1);
                * = JS_SetPropertyStr(ctx, this_val, "_imgLoadSeq", seq_v);

                const global = JS_GetGlobalObject(ctx);
                const st_fn = JS_GetPropertyStr(ctx, global, "setTimeout");
                if (JS_IsFunction(ctx, st_fn)) {
                    const cand_js = jsNewString(ctx, candidate);
                    let fdata: [3]JSValue = [this_val, seq_v, cand_js];
                    const cb = JS_NewCFunctionData2(ctx, dtlImgAsyncFireEvent, "onImgErr", 0, 1, 3, unsafe { @ptrCast(&fdata[0]) });
                    JS_FreeValue(ctx, cand_js);
                    let t_args: [2]JSValue = [cb, jsInt(0)];
                    const tr = JS_Call(ctx, st_fn, global, 2, unsafe { @ptrCast(&t_args[0]) });
                    if (jsIsException(tr)) dtlClearExc(ctx) else JS_FreeValue(ctx, tr);
                    JS_FreeValue(ctx, cb);
                }
                JS_FreeValue(ctx, st_fn);
                JS_FreeValue(ctx, global);
            } else {
                const lc_v = JS_GetPropertyStr(ctx, this_val, "_lastCandidate");
                const lc = dtlToOwnedSlice(ctx, alloc, lc_v);
                JS_FreeValue(ctx, lc_v);
                const match_last = lc.len > 0 && (std.mem.eql(u8, candidate, lc) || std.mem.eql(u8, src_raw, lc));
                if (lc.len > 0) unsafe { alloc.free(lc); }
                if (match_last) {
                    * = JS_SetPropertyStr(ctx, this_val, "_imgComplete", jsBool(false));
                    const prev_seq_v = JS_GetPropertyStr(ctx, this_val, "_imgLoadSeq");
                    let prev_seq: i32 = 0;
                    if (dtlIsNum(prev_seq_v)) * = JS_ToInt32(ctx, &prev_seq, prev_seq_v);
                    JS_FreeValue(ctx, prev_seq_v);
                    const seq_v = jsInt(prev_seq + 1);
                    * = JS_SetPropertyStr(ctx, this_val, "_imgLoadSeq", seq_v);

                    const global = JS_GetGlobalObject(ctx);
                    const st_fn = JS_GetPropertyStr(ctx, global, "setTimeout");
                    if (JS_IsFunction(ctx, st_fn)) {
                        const empty_js = jsNewString(ctx, "");
                        let fdata: [3]JSValue = [this_val, seq_v, empty_js];
                        const cb = JS_NewCFunctionData2(ctx, dtlImgAsyncFireEvent, "onImgLoad", 0, 0, 3, unsafe { @ptrCast(&fdata[0]) });
                        JS_FreeValue(ctx, empty_js);
                        let t_args: [2]JSValue = [cb, jsInt(0)];
                        const tr = JS_Call(ctx, st_fn, global, 2, unsafe { @ptrCast(&t_args[0]) });
                        if (jsIsException(tr)) dtlClearExc(ctx) else JS_FreeValue(ctx, tr);
                        JS_FreeValue(ctx, cb);
                    }
                    JS_FreeValue(ctx, st_fn);
                    JS_FreeValue(ctx, global);
                }
            }
        }
    } else if (std.mem.eql(u8, tag, "source")) {
        const ln_raw = dtlToOwnedSlice(ctx, alloc, name_v);
        defer if (ln_raw.len > 0) { unsafe { alloc.free(ln_raw); } } // QuickJS/cross-fn owned slice free
        if (dtlAsciiLowerEql(ln_raw, "srcset") || dtlAsciiLowerEql(ln_raw, "src") || dtlAsciiLowerEql(ln_raw, "type") || dtlAsciiLowerEql(ln_raw, "media")) {
            const pic = JS_GetPropertyStr(ctx, this_val, "parentElement");
            defer JS_FreeValue(ctx, pic);
            if (dtlIsObj(pic)) {
                let pbuf: [64]u8 = undefined;
                const ptag = pbuf[0..dtlGetTagLower(ctx, pic, &pbuf)];
                if (std.mem.eql(u8, ptag, "picture")) {
                    const kids = JS_GetPropertyStr(ctx, pic, "children");
                    defer JS_FreeValue(ctx, kids);
                    if (dtlIsObj(kids)) {
                        const lv = JS_GetPropertyStr(ctx, kids, "length");
                        let klen: i32 = 0;
                        if (dtlIsNum(lv)) * = JS_ToInt32(ctx, &klen, lv);
                        JS_FreeValue(ctx, lv);
                        const global = JS_GetGlobalObject(ctx);
                        const trig = JS_GetPropertyStr(ctx, global, "__capsurf_triggerImageLoad");
                        if (JS_IsFunction(ctx, trig)) {
                            let ki: i32 = 0;
                            while (ki < klen) : (ki += 1) {
                                const child = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(ki)));
                                if (dtlIsObj(child)) {
                                    let cbuf: [64]u8 = undefined;
                                    const ctag = cbuf[0..dtlGetTagLower(ctx, child, &cbuf)];
                                    if (std.mem.eql(u8, ctag, "img")) {
                                        const cur = JS_GetPropertyStr(ctx, child, "currentSrc");
                                        let targs: [3]JSValue = [child, cur, jsBool(true)];
                                        const tr = JS_Call(ctx, trig, global, 3, unsafe { @ptrCast(&targs[0]) });
                                        if (jsIsException(tr)) dtlClearExc(ctx) else JS_FreeValue(ctx, tr);
                                        JS_FreeValue(ctx, cur);
                                    }
                                }
                                JS_FreeValue(ctx, child);
                            }
                        }
                        JS_FreeValue(ctx, trig);
                        JS_FreeValue(ctx, global);
                    }
                }
            }
        }
    } else if (std.mem.eql(u8, tag, "input")) {
        const ln_raw = dtlToOwnedSlice(ctx, alloc, name_v);
        defer if (ln_raw.len > 0) { unsafe { alloc.free(ln_raw); } } // QuickJS/cross-fn owned slice free
        if (dtlAsciiLowerEql(ln_raw, "checked")) {
            const cd_v = JS_GetPropertyStr(ctx, this_val, "_checkedDirty");
            const ub_v = JS_GetPropertyStr(ctx, this_val, "_uncheckedByRadioAttr");
            const should_sync = !jsToBool(ctx, cd_v) || jsToBool(ctx, ub_v);
            JS_FreeValue(ctx, cd_v);
            JS_FreeValue(ctx, ub_v);
            if (should_sync) {
                * = JS_SetPropertyStr(ctx, this_val, "_checkedDirty", jsBool(false));
                * = JS_SetPropertyStr(ctx, this_val, "_uncheckedByRadioAttr", jsBool(false));
                dtlSyncCheckedState(ctx, this_val, true);
                const itype = dtlGetAttrSlice(ctx, alloc, this_val, "type");
                const rname = dtlGetAttrSlice(ctx, alloc, this_val, "name");
                defer if (itype.len > 0) { unsafe { alloc.free(itype); } } // QuickJS/cross-fn owned slice free
                defer if (rname.len > 0) { unsafe { alloc.free(rname); } } // QuickJS/cross-fn owned slice free
                if (dtlAsciiLowerEql(itype, "radio") && rname.len > 0) {
                    const global = JS_GetGlobalObject(ctx);
                    defer JS_FreeValue(ctx, global);
                    let root = jsUndefined();
                    const grn = JS_GetPropertyStr(ctx, this_val, "getRootNode");
                    if (JS_IsFunction(ctx, grn)) {
                        root = JS_Call(ctx, grn, this_val, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
                        if (jsIsException(root)) {
                            dtlClearExc(ctx);
                            root = jsUndefined();
                        }
                    }
                    JS_FreeValue(ctx, grn);
                    if (!dtlIsTruthy(ctx, root)) {
                        JS_FreeValue(ctx, root);
                        root = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
                    }
                    if (!dtlIsTruthy(ctx, root)) {
                        JS_FreeValue(ctx, root);
                        root = JS_GetPropertyStr(ctx, global, "document");
                    }
                    if (dtlIsObj(root)) {
                        const qsa = JS_GetPropertyStr(ctx, root, "querySelectorAll");
                        if (JS_IsFunction(ctx, qsa)) {
                            const sel_s = jsNewString(ctx, "input[type=\"radio\"]");
                            let q_args: [1]JSValue = [sel_s];
                            const radios = JS_Call(ctx, qsa, root, 1, unsafe { @ptrCast(&q_args[0]) });
                            JS_FreeValue(ctx, sel_s);
                            if (!jsIsException(radios)) {
                                const lv = JS_GetPropertyStr(ctx, radios, "length");
                                let rlen: i32 = 0;
                                * = JS_ToInt32(ctx, &rlen, lv);
                                JS_FreeValue(ctx, lv);
                                let ri: i32 = 0;
                                while (ri < rlen) : (ri += 1) {
                                    const rr = JS_GetPropertyUint32(ctx, radios, u32(ri));
                                    if (!dtlSameVal(rr, this_val)) {
                                        const rr_name = dtlGetAttrSlice(ctx, alloc, rr, "name");
                                        const same_name = std.mem.eql(u8, rr_name, rname);
                                        if (rr_name.len > 0) unsafe { alloc.free(rr_name); }
                                        if (same_name) {
                                            const rcd = JS_GetPropertyStr(ctx, rr, "_checkedDirty");
                                            if (!jsToBool(ctx, rcd)) {
                                                * = JS_SetPropertyStr(ctx, rr, "_uncheckedByRadioAttr", jsBool(true));
                                            }
                                            JS_FreeValue(ctx, rcd);
                                            * = JS_SetPropertyStr(ctx, rr, "_checkedDirty", jsBool(true));
                                            * = JS_SetPropertyStr(ctx, rr, "_checked", jsBool(false));
                                            dtlSyncCheckedState(ctx, rr, false);
                                        }
                                    }
                                    JS_FreeValue(ctx, rr);
                                }
                                JS_FreeValue(ctx, radios);
                            } else {
                                dtlClearExc(ctx);
                            }
                        }
                        JS_FreeValue(ctx, qsa);
                    }
                    JS_FreeValue(ctx, root);
                }
            }
        }
    }
    return res;
}

@c fn dtlWrappedRemoveAttribute(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const orig_rm_attr = unsafe { func_data[0]; }
    if (argc < 1) {
        return JS_Call(ctx, orig_rm_attr, this_val, argc, argv);
    }
    const name_v = dtlGetArg(argc, argv, 0);

    let r_args: [1]JSValue = [name_v];
    const res = JS_Call(ctx, orig_rm_attr, this_val, 1, unsafe { @ptrCast(&r_args[0]) });
    if (jsIsException(res)) return res;

    let tbuf: [64]u8 = undefined;
    const tag = tbuf[0..dtlGetTagLower(ctx, this_val, &tbuf)];
    if (std.mem.eql(u8, tag, "img")) {
        const alloc = std.heap.c_allocator;
        const ln_raw = dtlToOwnedSlice(ctx, alloc, name_v);
        defer if (ln_raw.len > 0) { unsafe { alloc.free(ln_raw); } } // QuickJS/cross-fn owned slice free
        if (dtlAsciiLowerEql(ln_raw, "src") || dtlAsciiLowerEql(ln_raw, "srcset")) {
            const s_raw = dtlGetAttrSlice(ctx, alloc, this_val, "src");
            const ss_raw = dtlGetAttrSlice(ctx, alloc, this_val, "srcset");
            const both_empty = (s_raw.len == 0 && ss_raw.len == 0);
            if (s_raw.len > 0) unsafe { alloc.free(s_raw); }
            if (ss_raw.len > 0) unsafe { alloc.free(ss_raw); }
            if (both_empty) {
                const prev_seq_v = JS_GetPropertyStr(ctx, this_val, "_imgLoadSeq");
                let prev_seq: i32 = 0;
                if (dtlIsNum(prev_seq_v)) * = JS_ToInt32(ctx, &prev_seq, prev_seq_v);
                JS_FreeValue(ctx, prev_seq_v);
                * = JS_SetPropertyStr(ctx, this_val, "_imgLoadSeq", jsInt(prev_seq + 1));
                * = JS_SetPropertyStr(ctx, this_val, "_imgComplete", jsBool(true));
                * = JS_SetPropertyStr(ctx, this_val, "_lastCandidate", jsNewString(ctx, ""));
                const dims = JS_NewObject(ctx);
                * = JS_SetPropertyStr(ctx, dims, "width", jsInt(0));
                * = JS_SetPropertyStr(ctx, dims, "height", jsInt(0));
                * = JS_SetPropertyStr(ctx, this_val, "_lastDims", dims);
            }
        }
    }
    return res;
}

fn dtlWrapDispatchOnProto(ctx: *JSContext, global: JSValue, ctor_name: [*c]const u8, state: JSValue) {
    const ctor = JS_GetPropertyStr(ctx, global, ctor_name);
    defer JS_FreeValue(ctx, ctor);
    if (!dtlIsObj(ctor) && !JS_IsFunction(ctx, ctor)) return;
    const proto = JS_GetPropertyStr(ctx, ctor, "prototype");
    defer JS_FreeValue(ctx, proto);
    if (!dtlIsObj(proto)) return;

    const obj_ctor = JS_GetPropertyStr(ctx, global, "Object");
    const obj_proto = JS_GetPropertyStr(ctx, obj_ctor, "prototype");
    const hop = JS_GetPropertyStr(ctx, obj_proto, "hasOwnProperty");
    let has_own = false;
    if (JS_IsFunction(ctx, hop)) {
        const dn = jsNewString(ctx, "dispatchEvent");
        let h_args: [1]JSValue = [dn];
        const hr = JS_Call(ctx, hop, proto, 1, unsafe { @ptrCast(&h_args[0]) });
        if (!jsIsException(hr)) {
            has_own = jsToBool(ctx, hr);
            JS_FreeValue(ctx, hr);
        } else {
            dtlClearExc(ctx);
        }
        JS_FreeValue(ctx, dn);
    }
    JS_FreeValue(ctx, hop);
    JS_FreeValue(ctx, obj_proto);
    JS_FreeValue(ctx, obj_ctor);
    if (!has_own) return;

    const orig_dispatch = JS_GetPropertyStr(ctx, proto, "dispatchEvent");
    defer JS_FreeValue(ctx, orig_dispatch);
    if (!JS_IsFunction(ctx, orig_dispatch)) return;
    const kw = JS_GetPropertyStr(ctx, orig_dispatch, "_ksWrapped");
    const is_wrapped = jsToBool(ctx, kw);
    JS_FreeValue(ctx, kw);
    if (is_wrapped) return;

    let d_data: [2]JSValue = [orig_dispatch, state];
    const wrapped = JS_NewCFunctionData2(ctx, dtlWrappedDispatchEvent, "dispatchEvent", 1, 0, 2, unsafe { @ptrCast(&d_data[0]) });
    * = JS_SetPropertyStr(ctx, wrapped, "_ksWrapped", jsBool(true));
    * = JS_SetPropertyStr(ctx, proto, "dispatchEvent", wrapped);
}

fn dtlRegisterUaWidgets(ctx: *JSContext, global: JSValue) {
    // 1. iframe bitmap bridge (kitesurf.internals.domDebug.setIframeImage)
    let ks_sym = jsUndefined();
    const sym_ctor = JS_GetPropertyStr(ctx, global, "Symbol");
    const for_fn = JS_GetPropertyStr(ctx, sym_ctor, "for");
    if (JS_IsFunction(ctx, for_fn)) {
        const s_arg = jsNewString(ctx, "kitesurf.internals");
        let f_args: [1]JSValue = [s_arg];
        ks_sym = JS_Call(ctx, for_fn, sym_ctor, 1, unsafe { @ptrCast(&f_args[0]) });
        JS_FreeValue(ctx, s_arg);
        if (jsIsException(ks_sym)) {
            dtlClearExc(ctx);
            ks_sym = jsUndefined();
        }
    }
    JS_FreeValue(ctx, for_fn);
    JS_FreeValue(ctx, sym_ctor);
    defer JS_FreeValue(ctx, ks_sym);

    if (!jsIsUndefined(ks_sym)) {
        const ks_atom = JS_ValueToAtom(ctx, ks_sym);
        let ks = JS_GetProperty(ctx, global, ks_atom);
        if (!dtlIsObj(ks)) {
            JS_FreeValue(ctx, ks);
            ks = JS_NewObject(ctx);
            * = JS_SetProperty(ctx, global, ks_atom, JS_DupValue(ctx, ks));
        }
        JS_FreeAtom(ctx, ks_atom);

        let dd = JS_GetPropertyStr(ctx, ks, "domDebug");
        if (!dtlIsObj(dd)) {
            JS_FreeValue(ctx, dd);
            dd = JS_NewObject(ctx);
            * = JS_SetPropertyStr(ctx, ks, "domDebug", JS_DupValue(ctx, dd));
        }

        let iframe_bitmaps = jsUndefined();
        const map_ctor = JS_GetPropertyStr(ctx, global, "Map");
        if (JS_IsFunction(ctx, map_ctor)) {
            iframe_bitmaps = JS_CallConstructor(ctx, map_ctor, 0, unsafe { @ptrCast(&dtl_dummy_argv[0]) });
            if (jsIsException(iframe_bitmaps)) {
                dtlClearExc(ctx);
                iframe_bitmaps = jsUndefined();
            }
        }
        JS_FreeValue(ctx, map_ctor);

        if (dtlIsObj(iframe_bitmaps)) {
            let si_data: [1]JSValue = [iframe_bitmaps];
            const set_img_fn = JS_NewCFunctionData2(ctx, dtlSetIframeImage, "setIframeImage", 4, 0, 1, unsafe { @ptrCast(&si_data[0]) });
            * = JS_SetPropertyStr(ctx, dd, "setIframeImage", set_img_fn);

            const orig_get_bm = JS_GetPropertyStr(ctx, global, "__capsurf_get_canvas_bitmaps");
            let gb_data: [3]JSValue = [orig_get_bm, iframe_bitmaps, ks_sym];
            const wrapped_gb = JS_NewCFunctionData2(ctx, dtlGetCanvasBitmapsWrapper, "__capsurf_get_canvas_bitmaps", 0, 0, 3, unsafe { @ptrCast(&gb_data[0]) });
            * = JS_SetPropertyStr(ctx, global, "__capsurf_get_canvas_bitmaps", wrapped_gb);
            JS_FreeValue(ctx, orig_get_bm);
        }
        JS_FreeValue(ctx, iframe_bitmaps);
        JS_FreeValue(ctx, dd);
        JS_FreeValue(ctx, ks);
    }

    // 2. UA <select> dropdown overlay
    const sel_state = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, sel_state, "openSelect", jsNull());
    * = JS_SetPropertyStr(ctx, sel_state, "openOverlay", jsNull());
    * = JS_SetPropertyStr(ctx, sel_state, "lastOpenMs", jsFloat(0.0));
    dtlWrapDispatchOnProto(ctx, global, "EventTarget", sel_state);
    dtlWrapDispatchOnProto(ctx, global, "Node", sel_state);
    dtlWrapDispatchOnProto(ctx, global, "Element", sel_state);
    dtlWrapDispatchOnProto(ctx, global, "HTMLElement", sel_state);
    dtlWrapDispatchOnProto(ctx, global, "HTMLSelectElement", sel_state);
    JS_FreeValue(ctx, sel_state);

    // 3. Element.prototype.setAttribute / removeAttribute hooks
    const el_ctor = JS_GetPropertyStr(ctx, global, "Element");
    if (dtlIsObj(el_ctor) || JS_IsFunction(ctx, el_ctor)) {
        const el_proto = JS_GetPropertyStr(ctx, el_ctor, "prototype");
        if (dtlIsObj(el_proto)) {
            const orig_sa = JS_GetPropertyStr(ctx, el_proto, "setAttribute");
            if (JS_IsFunction(ctx, orig_sa)) {
                let sa_data: [1]JSValue = [orig_sa];
                const wrapped_sa = JS_NewCFunctionData2(ctx, dtlWrappedSetAttribute, "setAttribute", 2, 0, 1, unsafe { @ptrCast(&sa_data[0]) });
                * = JS_SetPropertyStr(ctx, el_proto, "setAttribute", wrapped_sa);
            }
            JS_FreeValue(ctx, orig_sa);

            const orig_ra = JS_GetPropertyStr(ctx, el_proto, "removeAttribute");
            if (JS_IsFunction(ctx, orig_ra)) {
                let ra_data: [1]JSValue = [orig_ra];
                const wrapped_ra = JS_NewCFunctionData2(ctx, dtlWrappedRemoveAttribute, "removeAttribute", 1, 0, 1, unsafe { @ptrCast(&ra_data[0]) });
                * = JS_SetPropertyStr(ctx, el_proto, "removeAttribute", wrapped_ra);
            }
            JS_FreeValue(ctx, orig_ra);
        }
        JS_FreeValue(ctx, el_proto);
    }
    JS_FreeValue(ctx, el_ctor);
}

// ============================================================================
// Global Attributes Patches (ParsedDocument getElementById, CDATASection dir=auto, :lang() NS)
// ============================================================================

fn dtlGetNodeType(ctx: *JSContext, node: JSValue): i32 {
    if (!dtlIsObj(node)) return 0;
    const nt_v = JS_GetPropertyStr(ctx, node, "nodeType");
    defer JS_FreeValue(ctx, nt_v);
    let nt: i32 = 0;
    if (!dtlIsNum(nt_v) || JS_ToInt32(ctx, &nt, nt_v) != 0) {
        dtlClearExc(ctx);
        return 0;
    }
    return nt;
}

fn dtlGetChildrenArray(ctx: *JSContext, node: JSValue): JSValue {
    const c1 = JS_GetPropertyStr(ctx, node, "_children");
    if (dtlIsObj(c1)) return c1;
    JS_FreeValue(ctx, c1);
    const c2 = JS_GetPropertyStr(ctx, node, "childNodes");
    if (dtlIsObj(c2)) return c2;
    JS_FreeValue(ctx, c2);
    return jsNull();
}

fn dtlWalkGetElementById(ctx: *JSContext, alloc: std.mem.Allocator, node: JSValue, want_id: []const u8, depth: u32): JSValue {
    if (!dtlIsObj(node) || depth > 256) return jsNull();
    const kids = dtlGetChildrenArray(ctx, node);
    defer JS_FreeValue(ctx, kids);
    if (!dtlIsObj(kids)) return jsNull();
    const len_v = JS_GetPropertyStr(ctx, kids, "length");
    let klen: i32 = 0;
    if (!dtlIsNum(len_v) || JS_ToInt32(ctx, &klen, len_v) != 0) {
        dtlClearExc(ctx);
        klen = 0;
    }
    JS_FreeValue(ctx, len_v);
    let i: i32 = 0;
    while (i < klen) : (i += 1) {
        const ch = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
        if (dtlGetNodeType(ctx, ch) == 1) {
            const cid = dtlGetAttrSlice(ctx, alloc, ch, "id");
            const matched = cid.len == want_id.len && std.mem.eql(u8, cid, want_id);
            if (cid.len > 0) unsafe { alloc.free(cid); }
            if (matched) return ch;
            const sub = dtlWalkGetElementById(ctx, alloc, ch, want_id, depth + 1);
            JS_FreeValue(ctx, ch);
            if (dtlIsObj(sub)) return sub;
            JS_FreeValue(ctx, sub);
        } else {
            JS_FreeValue(ctx, ch);
        }
    }
    return jsNull();
}

@c fn dtlParsedGetElementById(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
): JSValue {
    const alloc = std.heap.c_allocator;
    const arg0 = if (argc >= 1) unsafe { argv[0] } else jsNewString(ctx, "undefined");
    defer if (argc < 1) JS_FreeValue(ctx, arg0);
    const want_id = dtlToOwnedSlice(ctx, alloc, arg0);
    defer if (want_id.len > 0) { unsafe { alloc.free(want_id); } } // QuickJS/cross-fn owned slice free
    if (want_id.len == 0) return jsNull();
    const res = dtlWalkGetElementById(ctx, alloc, this_val, want_id, 0);
    return res;
}

fn dtlScanDirAutoWithCdata(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    node: JSValue,
    is_root: bool,
    depth: u32,
    found_cdata: *bool,
): ([]const u8)? {
    if (!dtlIsObj(node) || depth > 64) return null;
    const nt = dtlGetNodeType(ctx, node);
    if (nt == 3 || nt == 4) {
        if (nt == 4) found_cdata.* = true;
        let txt_v = JS_GetPropertyStr(ctx, node, "data");
        if (jsIsException(txt_v) || jsIsUndefined(txt_v)) {
            if (jsIsException(txt_v)) dtlClearExc(ctx) else JS_FreeValue(ctx, txt_v);
            txt_v = JS_GetPropertyStr(ctx, node, "textContent");
            if (jsIsException(txt_v)) {
                dtlClearExc(ctx);
                return null;
            }
        }
        defer JS_FreeValue(ctx, txt_v);
        const txt = dtlToOwnedSlice(ctx, alloc, txt_v);
        defer if (txt.len > 0) { unsafe { alloc.free(txt); } } // QuickJS/cross-fn owned slice free
        return dtlFirstStrongDir(alloc, txt);
    }
    if (nt != 1 && nt != 11) return null;

    if (!is_root && nt == 1) {
        let tbuf: [64]u8 = undefined;
        const tlen = dtlGetTagLower(ctx, node, &tbuf);
        const tag = tbuf[0..tlen];
        if (std.mem.eql(u8, tag, "bdi") || std.mem.eql(u8, tag, "script") ||
            std.mem.eql(u8, tag, "style") || std.mem.eql(u8, tag, "textarea")) {
            return null;
        }
        const da_raw = dtlGetAttrSlice(ctx, alloc, node, "dir");
        const da = dtlTrimAscii(da_raw);
        const has_valid_dir = dtlAsciiLowerEql(da, "ltr") || dtlAsciiLowerEql(da, "rtl") || dtlAsciiLowerEql(da, "auto");
        if (da_raw.len > 0) unsafe { alloc.free(da_raw); }
        if (has_valid_dir) return null;
    }

    const kids = dtlGetChildrenArray(ctx, node);
    defer JS_FreeValue(ctx, kids);
    if (!dtlIsObj(kids)) return null;
    const len_v = JS_GetPropertyStr(ctx, kids, "length");
    let klen: i32 = 0;
    if (!dtlIsNum(len_v) || JS_ToInt32(ctx, &klen, len_v) != 0) {
        dtlClearExc(ctx);
        klen = 0;
    }
    JS_FreeValue(ctx, len_v);
    let i: i32 = 0;
    while (i < klen) : (i += 1) {
        const ch = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
        const d = dtlScanDirAutoWithCdata(ctx, alloc, ch, false, depth + 1, found_cdata);
        JS_FreeValue(ctx, ch);
        if (d != null) return d;
    }
    return null;
}

@c fn dtlWrappedGetNodeDirectionality(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const orig_fn = unsafe { func_data[0]; }
    const el = dtlGetArg(argc, argv, 0);
    if (dtlIsObj(el)) {
        const alloc = std.heap.c_allocator;
        let cur = JS_DupValue(ctx, el);
        let steps: u32 = 0;
        while (dtlIsObj(cur) && steps < 512) : (steps += 1) {
            const nt = dtlGetNodeType(ctx, cur);
            if (nt == 1) {
                const da_raw = dtlGetAttrSlice(ctx, alloc, cur, "dir");
                const da = dtlTrimAscii(da_raw);
                const is_ltr = dtlAsciiLowerEql(da, "ltr");
                const is_rtl = dtlAsciiLowerEql(da, "rtl");
                const is_auto = dtlAsciiLowerEql(da, "auto");
                if (da_raw.len > 0) unsafe { alloc.free(da_raw); }
                if (is_ltr || is_rtl) break;

                let tbuf: [64]u8 = undefined;
                const tlen = dtlGetTagLower(ctx, cur, &tbuf);
                const tag = tbuf[0..tlen];
                if (is_auto || std.mem.eql(u8, tag, "bdi")) {
                    let found_cdata = false;
                    const res = dtlScanDirAutoWithCdata(ctx, alloc, cur, true, 0, &found_cdata);
                    if (found_cdata) {
                        JS_FreeValue(ctx, cur);
                        return jsNewString(ctx, res orelse "ltr");
                    }
                    break;
                }
            }
            let nxt = JS_GetPropertyStr(ctx, cur, "parentNode");
            if (jsIsException(nxt)) {
                dtlClearExc(ctx);
                nxt = jsNull();
            }
            JS_FreeValue(ctx, cur);
            cur = nxt;
        }
        JS_FreeValue(ctx, cur);
    }
    if (JS_IsFunction(ctx, orig_fn)) {
        let args: [1]JSValue = [el];
        return JS_Call(ctx, orig_fn, this_val, if (argc >= 1) 1 else 0, unsafe { @ptrCast(&args[0]) });
    }
    return jsNewString(ctx, "ltr");
}

@c fn dtlWrappedElementMatches(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const orig_matches = unsafe { func_data[0]; }
    if (argc >= 1) {
        const alloc = std.heap.c_allocator;
        const sel_raw = dtlToOwnedSlice(ctx, alloc, unsafe { argv[0] });
        const has_lang = dtlContainsIgnoreCase(sel_raw, ":lang(");
        const has_state = dtlContainsIgnoreCase(sel_raw, ":state(");
        let has_ns = false;
        let ki: usize = 0;
        while (ki < sel_raw.len) : (ki += 1) {
            if (sel_raw[ki] == '|' && (ki + 1 >= sel_raw.len || (sel_raw[ki + 1] != '=' && sel_raw[ki + 1] != '|'))) {
                has_ns = true;
                break;
            }
        }
        if (sel_raw.len > 0) unsafe { alloc.free(sel_raw); }
        if (has_lang || has_state || has_ns) {
            let in_shadow = false;
            const grn = JS_GetPropertyStr(ctx, this_val, "getRootNode");
            if (JS_IsFunction(ctx, grn)) {
                let dummy: [1]JSValue = [jsUndefined()];
                const root = JS_Call(ctx, grn, this_val, 0, unsafe { @ptrCast(&dummy[0]) });
                if (!jsIsException(root)) {
                    const host = JS_GetPropertyStr(ctx, root, "host");
                    in_shadow = dtlIsObj(host);
                    JS_FreeValue(ctx, host);
                } else {
                    const exc = JS_GetException(ctx);
                    JS_FreeValue(ctx, exc);
                }
                JS_FreeValue(ctx, root);
            }
            JS_FreeValue(ctx, grn);
            if (!in_shadow) {
                if (!has_state && JS_IsFunction(ctx, orig_matches)) {
                    let margs: [1]JSValue = [unsafe { argv[0] }];
                    const mr = JS_Call(ctx, orig_matches, this_val, 1, unsafe { @ptrCast(&margs[0]) });
                    if (jsIsException(mr)) return mr;
                    JS_FreeValue(ctx, mr);
                }
                const global = JS_GetGlobalObject(ctx);
                defer JS_FreeValue(ctx, global);
                const mes = JS_GetPropertyStr(ctx, global, "matchesElementSelector");
                defer JS_FreeValue(ctx, mes);
                if (JS_IsFunction(ctx, mes)) {
                    let args4: [4]JSValue = [this_val, unsafe { argv[0] }, jsNull(), jsBool(true)];
                    return JS_Call(ctx, mes, global, 4, unsafe { @ptrCast(&args4[0]) });
                }
            }
        }
    }
    if (JS_IsFunction(ctx, orig_matches)) {
        return JS_Call(ctx, orig_matches, this_val, argc, unsafe { @constCast(argv) });
    }
    return jsBool(false);
}

fn dtlRegisterGlobalAttrPatches(ctx: *JSContext, global: JSValue) {
    // 1. Patch ParsedDocument.prototype.getElementById & ParsedElement.prototype.getElementById
    //    so numeric/special IDs do not throw SyntaxError via querySelector("#" + id).
    const pd_ctor = JS_GetPropertyStr(ctx, global, "ParsedDocument");
    if (dtlIsObj(pd_ctor) || JS_IsFunction(ctx, pd_ctor)) {
        const pd_proto = JS_GetPropertyStr(ctx, pd_ctor, "prototype");
        if (dtlIsObj(pd_proto)) {
            const fn_v = JS_NewCFunction2(ctx, dtlParsedGetElementById, "getElementById", 1, JS_CFUNC_generic, 0);
            * = JS_SetPropertyStr(ctx, pd_proto, "getElementById", fn_v);
        }
        JS_FreeValue(ctx, pd_proto);
    }
    JS_FreeValue(ctx, pd_ctor);

    const pe_ctor = JS_GetPropertyStr(ctx, global, "ParsedElement");
    if (dtlIsObj(pe_ctor) || JS_IsFunction(ctx, pe_ctor)) {
        const pe_proto = JS_GetPropertyStr(ctx, pe_ctor, "prototype");
        if (dtlIsObj(pe_proto)) {
            const fn_v = JS_NewCFunction2(ctx, dtlParsedGetElementById, "getElementById", 1, JS_CFUNC_generic, 0);
            * = JS_SetPropertyStr(ctx, pe_proto, "getElementById", fn_v);
        }
        JS_FreeValue(ctx, pe_proto);
    }
    JS_FreeValue(ctx, pe_ctor);

    // 2. Wrap __capsurf_getNodeDirectionality to include CDATASection (nodeType == 4) in dir=auto scans
    const orig_dir = JS_GetPropertyStr(ctx, global, "__capsurf_getNodeDirectionality");
    if (JS_IsFunction(ctx, orig_dir)) {
        let dir_data: [1]JSValue = [orig_dir];
        const wrapped_dir = JS_NewCFunctionData2(ctx, dtlWrappedGetNodeDirectionality, "__capsurf_getNodeDirectionality", 1, 0, 1, unsafe { @ptrCast(&dir_data[0]) });
        * = JS_SetPropertyStr(ctx, global, "__capsurf_getNodeDirectionality", wrapped_dir);
    }
    JS_FreeValue(ctx, orig_dir);

    // 3. Wrap Element.prototype.matches to route :lang(...) through matchesElementSelector (HTML NS + xml:lang)
    const el_ctor = JS_GetPropertyStr(ctx, global, "Element");
    if (dtlIsObj(el_ctor) || JS_IsFunction(ctx, el_ctor)) {
        const el_proto = JS_GetPropertyStr(ctx, el_ctor, "prototype");
        if (dtlIsObj(el_proto)) {
            const orig_m = JS_GetPropertyStr(ctx, el_proto, "matches");
            if (JS_IsFunction(ctx, orig_m)) {
                let m_data: [1]JSValue = [orig_m];
                const wrapped_m = JS_NewCFunctionData2(ctx, dtlWrappedElementMatches, "matches", 1, 0, 1, unsafe { @ptrCast(&m_data[0]) });
                * = JS_SetPropertyStr(ctx, el_proto, "matches", wrapped_m);
            }
            JS_FreeValue(ctx, orig_m);
        }
        JS_FreeValue(ctx, el_proto);
    }
    JS_FreeValue(ctx, el_ctor);
}

// ============================================================================
// WebIDL Relevant Realm Factory & Cached Collection Wrappers
// ============================================================================

fn dtlRealmIfaceForMagic(magic: i32): []const u8 {
    if (magic == 0) return "Element";
    if (magic == 1) return "DocumentFragment";
    if (magic == 2) return "Text";
    if (magic == 3) return "Comment";
    if (magic == 4) return "ProcessingInstruction";
    if (magic == 5) return "NodeList";
    if (magic == 6) return "HTMLCollection";
    return "Object";
}

@c fn dtlWrappedRealmFactory(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    const orig_fn = unsafe { func_data[0] };
    if (!JS_IsFunction(ctx, orig_fn)) return jsUndefined();
    const res = JS_Call(ctx, orig_fn, this_val, argc, unsafe { @constCast(argv) });
    if (jsIsException(res)) return res;
    if (dtlIsObj(res)) {
        webidlBindReceiverRealmProto(ctx, res, this_val, dtlRealmIfaceForMagic(magic));
    }
    return res;
}

fn dtlWrapProtoRealmFactory(ctx: *JSContext, proto: JSValue, name: [*:0]const u8, arity: i32, magic: i32) {
    const orig = JS_GetPropertyStr(ctx, proto, name);
    if (!JS_IsFunction(ctx, orig)) {
        JS_FreeValue(ctx, orig);
        return;
    }
    let fdata: [1]JSValue = [orig];
    const wrapped = JS_NewCFunctionData2(ctx, dtlWrappedRealmFactory, name, arity, magic, 1, unsafe { @ptrCast(&fdata[0]) });
    * = JS_DefinePropertyValueStr(ctx, proto, name, wrapped, JS_PROP_C_W_E);
    JS_FreeValue(ctx, orig);
}

fn dtlMapGet(ctx: *JSContext, map_obj: JSValue, key: JSValue): JSValue {
    const get_fn = JS_GetPropertyStr(ctx, map_obj, "get");
    if (!JS_IsFunction(ctx, get_fn)) {
        JS_FreeValue(ctx, get_fn);
        return jsUndefined();
    }
    let args: [1]JSValue = [key];
    const r = JS_Call(ctx, get_fn, map_obj, 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, get_fn);
    if (jsIsException(r)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return jsUndefined();
    }
    return r;
}

fn dtlMapSet(ctx: *JSContext, map_obj: JSValue, key: JSValue, val: JSValue) {
    const set_fn = JS_GetPropertyStr(ctx, map_obj, "set");
    if (!JS_IsFunction(ctx, set_fn)) {
        JS_FreeValue(ctx, set_fn);
        return;
    }
    let args: [2]JSValue = [key, val];
    const r = JS_Call(ctx, set_fn, map_obj, 2, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, set_fn);
    if (jsIsException(r)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
    } else {
        JS_FreeValue(ctx, r);
    }
}

fn dtlNewMap(ctx: *JSContext, global: JSValue, ctor_name: [*:0]const u8): JSValue {
    const ctor = JS_GetPropertyStr(ctx, global, ctor_name);
    if (!JS_IsFunction(ctx, ctor)) {
        JS_FreeValue(ctx, ctor);
        return jsUndefined();
    }
    let dummy: [1]JSValue = [jsUndefined()];
    const m = JS_CallConstructor(ctx, ctor, 0, unsafe { @ptrCast(&dummy[0]) });
    JS_FreeValue(ctx, ctor);
    if (jsIsException(m)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return jsUndefined();
    }
    return m;
}

fn dtlBuildNsCacheKey(ctx: *JSContext, ns_arg: JSValue, local_arg: JSValue): JSValue {
    // Both args already verified: ns_arg is null/undefined/string, local_arg is string.
    let loc_len: usize = 0;
    const loc_ptr = JS_ToCStringLen2(ctx, &loc_len, local_arg, 0);
    if (loc_ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, loc_ptr);
    const loc_s = unsafe { loc_ptr.?[0..loc_len] };

    let ns_s: []const u8 = "";
    let ns_ptr: [*]const u8!? = null;
    if (ns_arg.tag == JS_TAG_STRING) {
        let nlen: usize = 0;
        const p = JS_ToCStringLen2(ctx, &nlen, ns_arg, 0);
        if (p != null) {
            ns_ptr = p;
            ns_s = unsafe { p.?[0..nlen] };
        }
    }
    defer if (ns_ptr != null) JS_FreeCString(ctx, ns_ptr);

    const eff_ns: []const u8 = if (ns_s.len == 0) "\x01null" else ns_s;
    let stack_buf: [256]u8 = [0; 256];
    const total = eff_ns.len + 1 + loc_s.len;
    if (total <= stack_buf.len) {
        @memcpy(stack_buf[0..eff_ns.len], eff_ns);
        stack_buf[eff_ns.len] = 1;
        @memcpy(stack_buf[eff_ns.len + 1 .. total], loc_s);
        return jsNewString(ctx, stack_buf[0..total]);
    }
    // Very long NS + localName: skip cache rather than allocating
    return jsUndefined();
}

@c fn dtlWrappedCachedCollection(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    const orig_fn = unsafe { func_data[0] };
    const wm_cache = unsafe { func_data[1] };
    const global = unsafe { func_data[2] };
    if (!JS_IsFunction(ctx, orig_fn)) return jsUndefined();

    const min_args: i32 = if (magic == 1) 2 else 1;
    let cache_key = jsUndefined();
    defer JS_FreeValue(ctx, cache_key);

    if (dtlIsObj(this_val) && dtlIsObj(wm_cache) && argc >= min_args) {
        if (magic == 1) {
            const a0 = unsafe { argv[0] };
            const a1 = unsafe { argv[1] };
            if ((jsIsNull(a0) || jsIsUndefined(a0) || a0.tag == JS_TAG_STRING) && a1.tag == JS_TAG_STRING) {
                cache_key = dtlBuildNsCacheKey(ctx, a0, a1);
            }
        } else {
            const a0 = unsafe { argv[0] };
            if (a0.tag == JS_TAG_STRING) {
                cache_key = JS_DupValue(ctx, a0);
            }
        }
    }

    if (cache_key.tag == JS_TAG_STRING) {
        const sub_map = dtlMapGet(ctx, wm_cache, this_val);
        if (dtlIsObj(sub_map)) {
            const hit = dtlMapGet(ctx, sub_map, cache_key);
            JS_FreeValue(ctx, sub_map);
            if (dtlIsObj(hit)) {
                webidlBindReceiverRealmProto(ctx, hit, this_val, "HTMLCollection");
                return hit;
            }
            JS_FreeValue(ctx, hit);
        } else {
            JS_FreeValue(ctx, sub_map);
        }
    }

    const res = JS_Call(ctx, orig_fn, this_val, argc, unsafe { @constCast(argv) });
    if (jsIsException(res)) return res;
    if (!dtlIsObj(res)) return res;

    webidlBindReceiverRealmProto(ctx, res, this_val, "HTMLCollection");

    if (cache_key.tag == JS_TAG_STRING) {
        // Only cache live HTMLCollections (identified by having namedItem method; static NodeLists do not)
        const ni_fn = JS_GetPropertyStr(ctx, res, "namedItem");
        const is_live_hc = JS_IsFunction(ctx, ni_fn);
        JS_FreeValue(ctx, ni_fn);
        if (is_live_hc) {
            let sub_map = dtlMapGet(ctx, wm_cache, this_val);
            if (!dtlIsObj(sub_map)) {
                JS_FreeValue(ctx, sub_map);
                sub_map = dtlNewMap(ctx, global, "Map");
                if (dtlIsObj(sub_map)) {
                    dtlMapSet(ctx, wm_cache, this_val, sub_map);
                }
            }
            if (dtlIsObj(sub_map)) {
                dtlMapSet(ctx, sub_map, cache_key, res);
            }
            JS_FreeValue(ctx, sub_map);
        }
    }

    return res;
}

fn dtlWrapProtoCachedCollection(ctx: *JSContext, proto: JSValue, name: [*:0]const u8, arity: i32, magic: i32, wm_cache: JSValue, global: JSValue) {
    const orig = JS_GetPropertyStr(ctx, proto, name);
    if (!JS_IsFunction(ctx, orig)) {
        JS_FreeValue(ctx, orig);
        return;
    }
    let fdata: [3]JSValue = [orig, wm_cache, global];
    const wrapped = JS_NewCFunctionData2(ctx, dtlWrappedCachedCollection, name, arity, magic, 3, unsafe { @ptrCast(&fdata[0]) });
    * = JS_DefinePropertyValueStr(ctx, proto, name, wrapped, JS_PROP_C_W_E);
    JS_FreeValue(ctx, orig);
}

fn dtlRegisterRealmFactoryWrappers(ctx: *JSContext, global: JSValue) {
    const wm_tag = dtlNewMap(ctx, global, "WeakMap");
    defer JS_FreeValue(ctx, wm_tag);
    const wm_tag_ns = dtlNewMap(ctx, global, "WeakMap");
    defer JS_FreeValue(ctx, wm_tag_ns);
    const wm_class = dtlNewMap(ctx, global, "WeakMap");
    defer JS_FreeValue(ctx, wm_class);

    const doc_ctor = JS_GetPropertyStr(ctx, global, "Document");
    if (dtlIsObj(doc_ctor) || JS_IsFunction(ctx, doc_ctor)) {
        const doc_proto = JS_GetPropertyStr(ctx, doc_ctor, "prototype");
        if (dtlIsObj(doc_proto)) {
            dtlWrapProtoRealmFactory(ctx, doc_proto, "createElement", 1, 0);
            dtlWrapProtoRealmFactory(ctx, doc_proto, "createElementNS", 2, 0);
            dtlWrapProtoRealmFactory(ctx, doc_proto, "createDocumentFragment", 0, 1);
            dtlWrapProtoRealmFactory(ctx, doc_proto, "createTextNode", 1, 2);
            dtlWrapProtoRealmFactory(ctx, doc_proto, "createComment", 1, 3);
            dtlWrapProtoRealmFactory(ctx, doc_proto, "createProcessingInstruction", 2, 4);
            dtlWrapProtoRealmFactory(ctx, doc_proto, "querySelectorAll", 1, 5);
            dtlWrapProtoCachedCollection(ctx, doc_proto, "getElementsByTagName", 1, 0, wm_tag, global);
            dtlWrapProtoCachedCollection(ctx, doc_proto, "getElementsByTagNameNS", 2, 1, wm_tag_ns, global);
            dtlWrapProtoCachedCollection(ctx, doc_proto, "getElementsByClassName", 1, 2, wm_class, global);
        }
        JS_FreeValue(ctx, doc_proto);
    }
    JS_FreeValue(ctx, doc_ctor);

    const pd_ctor = JS_GetPropertyStr(ctx, global, "ParsedDocument");
    if (dtlIsObj(pd_ctor) || JS_IsFunction(ctx, pd_ctor)) {
        const pd_proto = JS_GetPropertyStr(ctx, pd_ctor, "prototype");
        if (dtlIsObj(pd_proto)) {
            dtlWrapProtoRealmFactory(ctx, pd_proto, "createElement", 1, 0);
            dtlWrapProtoRealmFactory(ctx, pd_proto, "createElementNS", 2, 0);
            dtlWrapProtoRealmFactory(ctx, pd_proto, "createDocumentFragment", 0, 1);
            dtlWrapProtoRealmFactory(ctx, pd_proto, "createTextNode", 1, 2);
            dtlWrapProtoRealmFactory(ctx, pd_proto, "createComment", 1, 3);
            dtlWrapProtoRealmFactory(ctx, pd_proto, "createProcessingInstruction", 2, 4);
            dtlWrapProtoRealmFactory(ctx, pd_proto, "querySelectorAll", 1, 5);
            dtlWrapProtoCachedCollection(ctx, pd_proto, "getElementsByTagName", 1, 0, wm_tag, global);
            dtlWrapProtoCachedCollection(ctx, pd_proto, "getElementsByTagNameNS", 2, 1, wm_tag_ns, global);
            dtlWrapProtoCachedCollection(ctx, pd_proto, "getElementsByClassName", 1, 2, wm_class, global);
        }
        JS_FreeValue(ctx, pd_proto);
    }
    JS_FreeValue(ctx, pd_ctor);
}

@c fn dtlInputGetName(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!htmlReflectRequireLocalBrand(ctx, this_val, "input")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "name");
}

@c fn dtlInputSetName(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!htmlReflectRequireLocalBrand(ctx, this_val, "input")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetStr(ctx, this_val, "name", val);
}

fn dtlFixInputNameAccessor(ctx: *JSContext, global: JSValue) {
    const input_ctor = JS_GetPropertyStr(ctx, global, "HTMLInputElement");
    if (dtlIsObj(input_ctor) || JS_IsFunction(ctx, input_ctor)) {
        const input_proto = JS_GetPropertyStr(ctx, input_ctor, "prototype");
        if (dtlIsObj(input_proto)) {
            const atom = unsafe { JS_NewAtom(ctx, "name") };
            defer JS_FreeAtom(ctx, atom);
            const g_fn = unsafe { JS_NewCFunction2(ctx, dtlInputGetName, "get name", 0, JS_CFUNC_generic, 0) };
            const s_fn = unsafe { JS_NewCFunction2(ctx, dtlInputSetName, "set name", 1, JS_CFUNC_generic, 0) };
            * = JS_DefinePropertyGetSet(ctx, input_proto, atom, g_fn, s_fn, 5);
        }
        JS_FreeValue(ctx, input_proto);
    }
    JS_FreeValue(ctx, input_ctor);
}

// ============================================================================
// Public Entry Point
// ============================================================================

pub fn registerDomBindingTail(ctx: *JSContext, global: JSValue) {
    dtlRegisterRemoteObjects(ctx, global);
    dtlRegisterCssGcsPatches(ctx, global);
    dtlRegisterUaWidgets(ctx, global);
    dtlRegisterGlobalAttrPatches(ctx, global);
    dtlFixInputNameAccessor(ctx, global);
    dtlRegisterRealmFactoryWrappers(ctx, global);
}
