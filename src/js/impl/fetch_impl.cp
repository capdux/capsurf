// src/js/impl/fetch_impl.cp
// Native CP implementation for Fetch API (Headers & Headers Iterator)

import { ManagedVec } from "cap:col";
import {
    isValidHeaderName,
    isValidHeaderValue,
    stripHttpWhitespace,
} from "../../net/headers_parser.cp";
import {
    isForbiddenRequestHeader,
    isForbiddenResponseHeader,
} from "../../net/forbidden_headers.cp";
import {
    isSafelistRequestHeader,
} from "../../net/cors.cp";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JSPropertyEnum,
    JS_TAG_OBJECT,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_IsArray,
    JS_IsFunction,
    JS_SetClassProto,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetProperty,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_FreeAtom,
    JS_ValueToAtom,
    JS_AtomToCStringLen,
    JS_NewCFunction2,
    JS_CFUNC_constructor,
    JS_Call,
    JS_ToCStringLen2,
    JS_ToFloat64,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_PROP_CONFIGURABLE,
    JS_PROP_C_W_E,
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
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

@c {
    fn JS_GetOwnPropertyNames(ctx: *JSContext, ptab: *([*]JSPropertyEnum!?), plen: *u32, obj: JSValue, flags: i32): i32;
    fn JS_FreePropertyEnum(ctx: *JSContext, tab: [*]JSPropertyEnum!?, len: u32);
    fn JS_GetClassProto(ctx: *JSContext, class_id: u32): JSValue;
}

const JS_GPN_STRING_MASK: i32 = 1;
const JS_GPN_ENUM_ONLY: i32 = 16;

pub enum HeadersGuard {
    none,
    immutable,
    request,
    request_no_cors,
    response,
}

pub struct HeaderKV {
    name: []u8,
    value: []u8,
}

pub struct HeadersData {
    entries: ManagedVec<HeaderKV>,
    set_cookies: ManagedVec<[]u8>,
    guard: HeadersGuard = .none,
}

pub struct HeadersIterData {
    kind: u8 = 0, // 0 = keys, 1 = values, 2 = entries
    idx: usize = 0,
    headers_obj: JSValue,
}

let g_headers_class_id: u32 = 0;
let g_headers_iter_class_id: u32 = 0;

pub fn headersGetClassId(): u32 {
    return g_headers_class_id;
}

// ---------------------------------------------------------------------------
// Internal Helpers
// ---------------------------------------------------------------------------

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

fn isValidByteStringUtf8(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) {
        const b = s[i];
        if (b < 0x80) {
            i += 1;
        } else if (b == 0xC2 || b == 0xC3) {
            // Code points U+0080..U+00FF (Latin-1)
            if (i + 1 >= s.len) return false;
            const b1 = s[i + 1];
            if (b1 < 0x80 || b1 > 0xBF) return false;
            i += 2;
        } else {
            // Any code point > 0xFF or invalid UTF-8
            return false;
        }
    }
    return true;
}

fn allocLowercase(alloc: std.mem.Allocator, s: []const u8): ([]u8)? {
    // QJS HeadersData owned lowercase string slice
    let buf = unsafe { alloc.alloc(u8, s.len) } catch return null;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        buf[i] = std.ascii.toLower(s[i]);
    }
    return buf;
}

fn allocCopy(alloc: std.mem.Allocator, s: []const u8): ([]u8)? {
    // QJS HeadersData owned string slice
    const buf = unsafe { alloc.alloc(u8, s.len) } catch return null;
    std.mem.copyForwards(u8, buf, s);
    return buf;
}

fn validateAndLowerName(ctx: *JSContext, alloc: std.mem.Allocator, raw_name: []const u8): ([]u8)? {
    if (!isValidHeaderName(raw_name)) {
        * = webidlThrowTypeError(ctx, "Failed to execute on 'Headers': Invalid header name.");
        return null;
    }
    const lower_opt = allocLowercase(alloc, raw_name);
    if (lower_opt == null) {
        * = webidlThrowTypeError(ctx, "Failed to execute on 'Headers': Out of memory.");
        return null;
    }
    return lower_opt.?;
}

fn validateAndNormalizeValue(ctx: *JSContext, raw_val: []const u8): ([]const u8)? {
    const trimmed = stripHttpWhitespace(raw_val);
    if (!isValidByteStringUtf8(trimmed) || !isValidHeaderValue(trimmed)) {
        * = webidlThrowTypeError(ctx, "Failed to execute on 'Headers': Invalid header value.");
        return null;
    }
    return trimmed;
}

fn findHeaderIndex(data: *const HeadersData, lower_name: []const u8): usize? {
    let i: usize = 0;
    while (i < data.entries.items.len) : (i += 1) {
        if (std.mem.eql(u8, data.entries.items[i].name, lower_name)) {
            return i;
        }
    }
    return null;
}

fn insertSortedEntry(alloc: std.mem.Allocator, data: *HeadersData, lower_name: []u8, val_copy: []u8): bool {
    let pos: usize = 0;
    while (pos < data.entries.items.len) : (pos += 1) {
        if (std.mem.order(u8, lower_name, data.entries.items[pos].name) == .lt) {
            break;
        }
    }
    data.entries.insert(pos, HeaderKV{ name: lower_name, value: val_copy }) catch return false;
    return true;
}

fn rebuildSetCookieJoined(alloc: std.mem.Allocator, data: *HeadersData): ([]u8)? {
    if (data.set_cookies.items.len == 0) {
        return allocCopy(alloc, "");
    }
    let total_len: usize = 0;
    let i: usize = 0;
    while (i < data.set_cookies.items.len) : (i += 1) {
        if (i > 0) total_len += 2;
        total_len += data.set_cookies.items[i].len;
    }
    // QJS HeadersData owned joined set-cookie string
    let buf = unsafe { alloc.alloc(u8, total_len) } catch return null;
    let off: usize = 0;
    i = 0;
    while (i < data.set_cookies.items.len) : (i += 1) {
        if (i > 0) {
            buf[off] = ',';
            buf[off + 1] = ' ';
            off += 2;
        }
        const item = data.set_cookies.items[i];
        std.mem.copyForwards(u8, buf[off .. off + item.len], item);
        off += item.len;
    }
    return buf;
}

fn clearHeadersData(alloc: std.mem.Allocator, data: *HeadersData) {
    let i: usize = 0;
    while (i < data.entries.items.len) : (i += 1) {
        unsafe { alloc.free(data.entries.items[i].name); }
        unsafe { alloc.free(data.entries.items[i].value); }
    }
    data.entries.deinit();
    i = 0;
    while (i < data.set_cookies.items.len) : (i += 1) {
        unsafe { alloc.free(data.set_cookies.items[i]); }
    }
    data.set_cookies.deinit();
}

fn headersAppendRaw(ctx: *JSContext, data: *HeadersData, raw_name: []const u8, raw_val: []const u8): bool {
    if (data.guard == .immutable) {
        * = webidlThrowTypeError(ctx, "Failed to execute 'append' on 'Headers': Headers are immutable");
        return false;
    }
    const alloc = std.heap.c_allocator;
    const key = validateAndLowerName(ctx, alloc, raw_name) ?? return false;
    let key_owned = true;
    defer {
        if (key_owned) unsafe { alloc.free(key); }
    }

    const val = validateAndNormalizeValue(ctx, raw_val) ?? return false;

    if (data.guard == .request && isForbiddenRequestHeader(key, val)) {
        return true;
    }

    const idx_opt = findHeaderIndex(data, key);

    if (data.guard == .request_no_cors) {
        if (idx := idx_opt) {
            const existing = data.entries.items[idx].value;
            let comb = unsafe { alloc.alloc(u8, existing.len + 2 + val.len) } catch {
                * = webidlThrowTypeError(ctx, "Failed to execute 'append' on 'Headers': Out of memory.");
                return false;
            };
            defer unsafe { alloc.free(comb); }
            std.mem.copyForwards(u8, comb[0..existing.len], existing);
            comb[existing.len] = ',';
            comb[existing.len + 1] = ' ';
            std.mem.copyForwards(u8, comb[existing.len + 2 ..], val);
            if (!isSafelistRequestHeader(key, comb)) {
                return true;
            }
        } else {
            if (!isSafelistRequestHeader(key, val)) {
                return true;
            }
        }
    }

    if (data.guard == .response && isForbiddenResponseHeader(key)) {
        return true;
    }

    if (std.mem.eql(u8, key, "set-cookie")) {
        const sc_copy_opt = allocCopy(alloc, val);
        if (sc_copy_opt == null) {
            * = webidlThrowTypeError(ctx, "Failed to execute 'append' on 'Headers': Out of memory.");
            return false;
        }
        const sc_copy = sc_copy_opt.?;
        data.set_cookies.push(sc_copy) catch {
            unsafe { alloc.free(sc_copy); }
            * = webidlThrowTypeError(ctx, "Failed to execute 'append' on 'Headers': Out of memory.");
            return false;
        };
        const joined_opt = rebuildSetCookieJoined(alloc, data);
        if (joined_opt == null) {
            * = webidlThrowTypeError(ctx, "Failed to execute 'append' on 'Headers': Out of memory.");
            return false;
        }
        const joined = joined_opt.?;
        if (idx := idx_opt) {
            unsafe { alloc.free(data.entries.items[idx].value); }
            data.entries.items[idx].value = joined;
        } else {
            if (!insertSortedEntry(alloc, data, key, joined)) {
                unsafe { alloc.free(joined); }
                * = webidlThrowTypeError(ctx, "Failed to execute 'append' on 'Headers': Out of memory.");
                return false;
            }
            key_owned = false;
        }
        return true;
    }

    if (idx := idx_opt) {
        const existing = data.entries.items[idx].value;
        // QJS HeadersData owned combined value slice
        let comb = unsafe { alloc.alloc(u8, existing.len + 2 + val.len) } catch {
            * = webidlThrowTypeError(ctx, "Failed to execute 'append' on 'Headers': Out of memory.");
            return false;
        };
        std.mem.copyForwards(u8, comb[0..existing.len], existing);
        comb[existing.len] = ',';
        comb[existing.len + 1] = ' ';
        std.mem.copyForwards(u8, comb[existing.len + 2 ..], val);
        unsafe { alloc.free(existing); }
        data.entries.items[idx].value = comb;
    } else {
        const val_copy_opt = allocCopy(alloc, val);
        if (val_copy_opt == null) {
            * = webidlThrowTypeError(ctx, "Failed to execute 'append' on 'Headers': Out of memory.");
            return false;
        }
        const val_copy = val_copy_opt.?;
        if (!insertSortedEntry(alloc, data, key, val_copy)) {
            unsafe { alloc.free(val_copy); }
            * = webidlThrowTypeError(ctx, "Failed to execute 'append' on 'Headers': Out of memory.");
            return false;
        }
        key_owned = false;
    }
    return true;
}

fn headersAppendFromJS(ctx: *JSContext, data: *HeadersData, name_val: JSValue, val_val: JSValue): bool {
    let nlen: usize = 0;
    const nptr = JS_ToCStringLen2(ctx, &nlen, name_val, 0);
    if (nptr == null) return false;
    defer JS_FreeCString(ctx, nptr);

    let vlen: usize = 0;
    const vptr = JS_ToCStringLen2(ctx, &vlen, val_val, 0);
    if (vptr == null) return false;
    defer JS_FreeCString(ctx, vptr);

    const name_slice = unsafe { nptr.?[0..nlen] };
    const val_slice = unsafe { vptr.?[0..vlen] };
    return headersAppendRaw(ctx, data, name_slice, val_slice);
}

// ---------------------------------------------------------------------------
// Headers Finalizer & GC Mark
// ---------------------------------------------------------------------------

@c fn qjs_headers_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_headers_class_id)) {
        const data = unsafe { @as(*HeadersData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        clearHeadersData(alloc, data);
        unsafe { alloc.destroy(data); } // QJS opaque GC finalizer
    }
}

@c fn qjs_headers_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    * = rt;
    * = val;
    * = mark_func;
}

// ---------------------------------------------------------------------------
// Headers Constructor
// ---------------------------------------------------------------------------

fn fillFromPairIterator(ctx: *JSContext, data: *HeadersData, item: JSValue, iter_atom: u32): bool {
    if (JS_IsArray(item)) {
        const plen_v = unsafe { JS_GetPropertyStr(ctx, item, "length") };
        if (jsIsException(plen_v)) return false;
        let plen_f: f64 = 0.0;
        * = JS_ToFloat64(ctx, &plen_f, plen_v);
        JS_FreeValue(ctx, plen_v);
        const plen: i32 = @as(i32, @intFromFloat(plen_f));
        if (plen != 2) {
            * = webidlThrowTypeError(ctx, "Failed to construct 'Headers': Each header entry must be a 2-element sequence");
            return false;
        }
        const k_val = JS_GetPropertyUint32(ctx, item, 0);
        if (jsIsException(k_val)) return false;
        defer JS_FreeValue(ctx, k_val);
        const v_val = JS_GetPropertyUint32(ctx, item, 1);
        if (jsIsException(v_val)) return false;
        defer JS_FreeValue(ctx, v_val);
        return headersAppendFromJS(ctx, data, k_val, v_val);
    }

    if (item.tag != JS_TAG_OBJECT || iter_atom == 0) {
        * = webidlThrowTypeError(ctx, "Failed to construct 'Headers': Value in sequence is not a sequence");
        return false;
    }

    const sub_iter_fn = JS_GetProperty(ctx, item, iter_atom);
    if (jsIsException(sub_iter_fn)) return false;
    defer JS_FreeValue(ctx, sub_iter_fn);
    if (!JS_IsFunction(ctx, sub_iter_fn)) {
        * = webidlThrowTypeError(ctx, "Failed to construct 'Headers': Value in sequence is not a sequence");
        return false;
    }

    let dummy0: [1]JSValue = [jsUndefined()];
    const sub_it = unsafe { JS_Call(ctx, sub_iter_fn, item, 0, @ptrCast(&dummy0[0])) };
    if (jsIsException(sub_it)) return false;
    defer JS_FreeValue(ctx, sub_it);
    if (sub_it.tag != JS_TAG_OBJECT) {
        * = webidlThrowTypeError(ctx, "Failed to construct 'Headers': Value in sequence is not iterable");
        return false;
    }

    const sub_next = unsafe { JS_GetPropertyStr(ctx, sub_it, "next") };
    if (jsIsException(sub_next)) return false;
    defer JS_FreeValue(ctx, sub_next);
    if (!JS_IsFunction(ctx, sub_next)) {
        * = webidlThrowTypeError(ctx, "Failed to construct 'Headers': Value in sequence is not iterable");
        return false;
    }

    let k_val = jsUndefined();
    let v_val = jsUndefined();
    let count: u32 = 0;
    let ok = true;

    while (true) {
        let dummy1: [1]JSValue = [jsUndefined()];
        const step = unsafe { JS_Call(ctx, sub_next, sub_it, 0, @ptrCast(&dummy1[0])) };
        if (jsIsException(step)) {
            ok = false;
            break;
        }
        const done_v = unsafe { JS_GetPropertyStr(ctx, step, "done") };
        if (jsIsException(done_v)) {
            JS_FreeValue(ctx, step);
            ok = false;
            break;
        }
        const is_done = jsToBool(ctx, done_v);
        JS_FreeValue(ctx, done_v);
        if (is_done) {
            JS_FreeValue(ctx, step);
            break;
        }
        const step_val = unsafe { JS_GetPropertyStr(ctx, step, "value") };
        JS_FreeValue(ctx, step);
        if (jsIsException(step_val)) {
            ok = false;
            break;
        }
        if (count == 0) {
            k_val = step_val;
        } else if (count == 1) {
            v_val = step_val;
        } else {
            JS_FreeValue(ctx, step_val);
            count += 1;
            break;
        }
        count += 1;
    }

    defer {
        if (!jsIsUndefined(k_val)) JS_FreeValue(ctx, k_val);
        if (!jsIsUndefined(v_val)) JS_FreeValue(ctx, v_val);
    }

    if (!ok) return false;
    if (count != 2) {
        * = webidlThrowTypeError(ctx, "Failed to construct 'Headers': Each header entry must be a 2-element sequence");
        return false;
    }
    return headersAppendFromJS(ctx, data, k_val, v_val);
}

@c fn qjs_headers_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Constructor Headers requires 'new'");
    }
    const alloc = std.heap.c_allocator;
    // QJS opaque state owned by GC finalizer
    let data = unsafe { alloc.create(HeadersData) } catch return jsException();
    data.* = HeadersData{
        entries: ManagedVec<HeaderKV>.init(alloc),
        set_cookies: ManagedVec<[]u8>.init(alloc),
        guard: .none,
    };

    let init_ok = true;
    if (argc >= 1) {
        const init_val = unsafe { argv[0] };
        if (!jsIsUndefined(init_val)) {
            if (init_val.tag != JS_TAG_OBJECT || JS_IsFunction(ctx, init_val)) {
                clearHeadersData(alloc, data);
                unsafe { alloc.destroy(data); }
                return webidlThrowTypeError(ctx, "Failed to construct 'Headers': The provided value is not of type '(sequence<sequence<ByteString>> or record<ByteString, ByteString>)'");
            }

            const iter_atom = getSymbolIteratorAtom(ctx);
            defer {
                if (iter_atom != 0) JS_FreeAtom(ctx, iter_atom);
            }

            let iter_method = jsUndefined();
            if (iter_atom != 0) {
                iter_method = JS_GetProperty(ctx, init_val, iter_atom);
                if (jsIsException(iter_method)) {
                    clearHeadersData(alloc, data);
                    unsafe { alloc.destroy(data); }
                    return jsException();
                }
            }
            defer JS_FreeValue(ctx, iter_method);

            if (JS_IsFunction(ctx, iter_method)) {
                // Fast path: init is Headers with unmodified Symbol.iterator
                let used_fast = false;
                if (src_ptr := JS_GetOpaque(init_val, g_headers_class_id)) {
                    const hdr_proto = JS_GetClassProto(ctx, g_headers_class_id);
                    defer JS_FreeValue(ctx, hdr_proto);
                    const proto_iter = if (iter_atom != 0) JS_GetProperty(ctx, hdr_proto, iter_atom) else jsUndefined();
                    defer JS_FreeValue(ctx, proto_iter);
                    if (iter_method.tag == proto_iter.tag && iter_method.u.uint64 == proto_iter.u.uint64) {
                        used_fast = true;
                        const src_data = unsafe { @as(*const HeadersData, @ptrCast(src_ptr)) };
                        let ei: usize = 0;
                        while (ei < src_data.entries.items.len) : (ei += 1) {
                            const entry = src_data.entries.items[ei];
                            if (std.mem.eql(u8, entry.name, "set-cookie") && src_data.set_cookies.items.len > 0) {
                                let sj: usize = 0;
                                while (sj < src_data.set_cookies.items.len) : (sj += 1) {
                                    if (!headersAppendRaw(ctx, data, "set-cookie", src_data.set_cookies.items[sj])) {
                                        init_ok = false;
                                        break;
                                    }
                                }
                                if (!init_ok) break;
                            } else {
                                if (!headersAppendRaw(ctx, data, entry.name, entry.value)) {
                                    init_ok = false;
                                    break;
                                }
                            }
                        }
                    }
                }

                if (!used_fast) {
                    let dummy2: [1]JSValue = [jsUndefined()];
                    const it = unsafe { JS_Call(ctx, iter_method, init_val, 0, @ptrCast(&dummy2[0])) };
                    if (jsIsException(it)) {
                        init_ok = false;
                    } else {
                        defer JS_FreeValue(ctx, it);
                        if (it.tag != JS_TAG_OBJECT) {
                            * = webidlThrowTypeError(ctx, "Failed to construct 'Headers': The provided value is not iterable");
                            init_ok = false;
                        } else {
                            const next_fn = unsafe { JS_GetPropertyStr(ctx, it, "next") };
                            defer JS_FreeValue(ctx, next_fn);
                            if (jsIsException(next_fn) || !JS_IsFunction(ctx, next_fn)) {
                                if (!jsIsException(next_fn)) {
                                    * = webidlThrowTypeError(ctx, "Failed to construct 'Headers': The provided value is not iterable");
                                }
                                init_ok = false;
                            } else {
                                while (true) {
                                    let dummy3: [1]JSValue = [jsUndefined()];
                                    const step = unsafe { JS_Call(ctx, next_fn, it, 0, @ptrCast(&dummy3[0])) };
                                    if (jsIsException(step)) {
                                        init_ok = false;
                                        break;
                                    }
                                    const done_v = unsafe { JS_GetPropertyStr(ctx, step, "done") };
                                    if (jsIsException(done_v)) {
                                        JS_FreeValue(ctx, step);
                                        init_ok = false;
                                        break;
                                    }
                                    const is_done = jsToBool(ctx, done_v);
                                    JS_FreeValue(ctx, done_v);
                                    if (is_done) {
                                        JS_FreeValue(ctx, step);
                                        break;
                                    }
                                    const item = unsafe { JS_GetPropertyStr(ctx, step, "value") };
                                    JS_FreeValue(ctx, step);
                                    if (jsIsException(item)) {
                                        init_ok = false;
                                        break;
                                    }
                                    const step_ok = fillFromPairIterator(ctx, data, item, iter_atom);
                                    JS_FreeValue(ctx, item);
                                    if (!step_ok) {
                                        init_ok = false;
                                        break;
                                    }
                                }
                            }
                        }
                    }
                }
            } else {
                // Plain record / dictionary
                let ptab: [*]JSPropertyEnum!? = null;
                let plen: u32 = 0;
                if (JS_GetOwnPropertyNames(ctx, &ptab, &plen, init_val, JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) < 0) {
                    init_ok = false;
                } else {
                    defer JS_FreePropertyEnum(ctx, ptab, plen);
                    let pi: u32 = 0;
                    while (pi < plen) : (pi += 1) {
                        const atom = unsafe { ptab.?[pi].atom };
                        let klen: usize = 0;
                        const kptr = JS_AtomToCStringLen(ctx, &klen, atom);
                        if (kptr == null) {
                            init_ok = false;
                            break;
                        }
                        const prop_val = JS_GetProperty(ctx, init_val, atom);
                        if (jsIsException(prop_val)) {
                            JS_FreeCString(ctx, kptr);
                            init_ok = false;
                            break;
                        }
                        let vlen: usize = 0;
                        const vptr = JS_ToCStringLen2(ctx, &vlen, prop_val, 0);
                        JS_FreeValue(ctx, prop_val);
                        if (vptr == null) {
                            JS_FreeCString(ctx, kptr);
                            init_ok = false;
                            break;
                        }
                        const k_slice = unsafe { kptr.?[0..klen] };
                        const v_slice = unsafe { vptr.?[0..vlen] };
                        const ok_add = headersAppendRaw(ctx, data, k_slice, v_slice);
                        JS_FreeCString(ctx, kptr);
                        JS_FreeCString(ctx, vptr);
                        if (!ok_add) {
                            init_ok = false;
                            break;
                        }
                    }
                }
            }
        }
    }

    if (!init_ok) {
        clearHeadersData(alloc, data);
        unsafe { alloc.destroy(data); }
        return jsException();
    }

    const obj = JS_NewObjectClass(ctx, g_headers_class_id);
    if (jsIsException(obj)) {
        clearHeadersData(alloc, data);
        unsafe { alloc.destroy(data); }
        return obj;
    }
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

// ---------------------------------------------------------------------------
// Headers Methods
// ---------------------------------------------------------------------------

@c fn qjs_headers_append(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_headers_class_id) ?? return jsException();
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'append' on 'Headers': 2 arguments required.");
    }
    const data = unsafe { @as(*HeadersData, @ptrCast(ptr)) };
    const k_arg = unsafe { argv[0] };
    const v_arg = unsafe { argv[1] };
    if (!headersAppendFromJS(ctx, data, k_arg, v_arg)) {
        return jsException();
    }
    return jsUndefined();
}

@c fn qjs_headers_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_headers_class_id) ?? return jsException();
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'set' on 'Headers': 2 arguments required.");
    }
    const data = unsafe { @as(*HeadersData, @ptrCast(ptr)) };
    if (data.guard == .immutable) {
        return webidlThrowTypeError(ctx, "Failed to execute 'set' on 'Headers': Headers are immutable");
    }

    let nlen: usize = 0;
    const nptr = JS_ToCStringLen2(ctx, &nlen, unsafe { argv[0] }, 0);
    if (nptr == null) return jsException();
    defer JS_FreeCString(ctx, nptr);

    let vlen: usize = 0;
    const vptr = JS_ToCStringLen2(ctx, &vlen, unsafe { argv[1] }, 0);
    if (vptr == null) return jsException();
    defer JS_FreeCString(ctx, vptr);

    const alloc = std.heap.c_allocator;
    const key = validateAndLowerName(ctx, alloc, unsafe { nptr.?[0..nlen] }) ?? return jsException();
    let key_owned = true;
    defer {
        if (key_owned) unsafe { alloc.free(key); }
    }

    const val = validateAndNormalizeValue(ctx, unsafe { vptr.?[0..vlen] }) ?? return jsException();

    if (data.guard == .request && isForbiddenRequestHeader(key, val)) {
        return jsUndefined();
    }
    if (data.guard == .request_no_cors && !isSafelistRequestHeader(key, val)) {
        return jsUndefined();
    }
    if (data.guard == .response && isForbiddenResponseHeader(key)) {
        return jsUndefined();
    }

    if (std.mem.eql(u8, key, "set-cookie")) {
        let si: usize = 0;
        while (si < data.set_cookies.items.len) : (si += 1) {
            unsafe { alloc.free(data.set_cookies.items[si]); }
        }
        data.set_cookies.clearRetainingCapacity();
        const sc_copy = allocCopy(alloc, val) ?? return webidlThrowTypeError(ctx, "Failed to execute 'set' on 'Headers': Out of memory.");
        data.set_cookies.push(sc_copy) catch {
            unsafe { alloc.free(sc_copy); }
            return webidlThrowTypeError(ctx, "Failed to execute 'set' on 'Headers': Out of memory.");
        };
    }

    const val_copy = allocCopy(alloc, val) ?? return webidlThrowTypeError(ctx, "Failed to execute 'set' on 'Headers': Out of memory.");
    if (idx := findHeaderIndex(data, key)) {
        unsafe { alloc.free(data.entries.items[idx].value); }
        data.entries.items[idx].value = val_copy;
    } else {
        if (!insertSortedEntry(alloc, data, key, val_copy)) {
            unsafe { alloc.free(val_copy); }
            return webidlThrowTypeError(ctx, "Failed to execute 'set' on 'Headers': Out of memory.");
        }
        key_owned = false;
    }
    return jsUndefined();
}

@c fn qjs_headers_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_headers_class_id) ?? return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'get' on 'Headers': 1 argument required.");
    }
    const data = unsafe { @as(*const HeadersData, @ptrCast(ptr)) };

    let nlen: usize = 0;
    const nptr = JS_ToCStringLen2(ctx, &nlen, unsafe { argv[0] }, 0);
    if (nptr == null) return jsException();
    defer JS_FreeCString(ctx, nptr);

    const alloc = std.heap.c_allocator;
    const key = validateAndLowerName(ctx, alloc, unsafe { nptr.?[0..nlen] }) ?? return jsException();
    defer unsafe { alloc.free(key); }

    if (idx := findHeaderIndex(data, key)) {
        return jsNewString(ctx, data.entries.items[idx].value);
    }
    return jsNull();
}

@c fn qjs_headers_get_set_cookie(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_headers_class_id) ?? return jsException();
    const data = unsafe { @as(*const HeadersData, @ptrCast(ptr)) };
    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return arr;
    let i: usize = 0;
    while (i < data.set_cookies.items.len) : (i += 1) {
        * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(i)), jsNewString(ctx, data.set_cookies.items[i]));
    }
    return arr;
}

@c fn qjs_headers_has(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_headers_class_id) ?? return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'has' on 'Headers': 1 argument required.");
    }
    const data = unsafe { @as(*const HeadersData, @ptrCast(ptr)) };

    let nlen: usize = 0;
    const nptr = JS_ToCStringLen2(ctx, &nlen, unsafe { argv[0] }, 0);
    if (nptr == null) return jsException();
    defer JS_FreeCString(ctx, nptr);

    const alloc = std.heap.c_allocator;
    const key = validateAndLowerName(ctx, alloc, unsafe { nptr.?[0..nlen] }) ?? return jsException();
    defer unsafe { alloc.free(key); }

    return jsBool(findHeaderIndex(data, key) != null);
}

@c fn qjs_headers_delete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_headers_class_id) ?? return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'delete' on 'Headers': 1 argument required.");
    }
    const data = unsafe { @as(*HeadersData, @ptrCast(ptr)) };
    if (data.guard == .immutable) {
        return webidlThrowTypeError(ctx, "Failed to execute 'delete' on 'Headers': Headers are immutable");
    }

    let nlen: usize = 0;
    const nptr = JS_ToCStringLen2(ctx, &nlen, unsafe { argv[0] }, 0);
    if (nptr == null) return jsException();
    defer JS_FreeCString(ctx, nptr);

    const alloc = std.heap.c_allocator;
    const key = validateAndLowerName(ctx, alloc, unsafe { nptr.?[0..nlen] }) ?? return jsException();
    defer unsafe { alloc.free(key); }

    if (data.guard == .request && isForbiddenRequestHeader(key, "")) {
        return jsUndefined();
    }
    if (data.guard == .request_no_cors && !isSafelistRequestHeader(key, "") && !std.mem.eql(u8, key, "content-type") && !std.mem.eql(u8, key, "range")) {
        return jsUndefined();
    }
    if (data.guard == .response && isForbiddenResponseHeader(key)) {
        return jsUndefined();
    }

    if (std.mem.eql(u8, key, "set-cookie")) {
        let si: usize = 0;
        while (si < data.set_cookies.items.len) : (si += 1) {
            unsafe { alloc.free(data.set_cookies.items[si]); }
        }
        data.set_cookies.clearRetainingCapacity();
    }

    if (idx := findHeaderIndex(data, key)) {
        if (removed := data.entries.orderedRemove(idx)) {
            unsafe { alloc.free(removed.name); }
            unsafe { alloc.free(removed.value); }
        }
    }
    return jsUndefined();
}

@c fn qjs_headers_for_each(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_headers_class_id) ?? return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'forEach' on 'Headers': 1 argument required.");
    }
    const cb = unsafe { argv[0] };
    if (!JS_IsFunction(ctx, cb)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'forEach' on 'Headers': parameter 1 is not of type 'Function'.");
    }
    const this_arg = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const data = unsafe { @as(*const HeadersData, @ptrCast(ptr)) };

    // Snapshot entries so mutations inside callback do not invalidate slice
    const alloc = std.heap.c_allocator;
    let snap_names = ManagedVec<[]u8>.init(alloc);
    let snap_vals = ManagedVec<[]u8>.init(alloc);
    defer {
        let j: usize = 0;
        while (j < snap_names.items.len) : (j += 1) {
            unsafe { alloc.free(snap_names.items[j]); }
            unsafe { alloc.free(snap_vals.items[j]); }
        }
    }

    let i: usize = 0;
    while (i < data.entries.items.len) : (i += 1) {
        const entry = data.entries.items[i];
        if (std.mem.eql(u8, entry.name, "set-cookie") && data.set_cookies.items.len > 0) {
            let sj: usize = 0;
            while (sj < data.set_cookies.items.len) : (sj += 1) {
                const nc = allocCopy(alloc, "set-cookie") ?? return jsException();
                const vc_opt = allocCopy(alloc, data.set_cookies.items[sj]);
                if (vc_opt == null) {
                    unsafe { alloc.free(nc); }
                    return jsException();
                }
                const vc = vc_opt.?;
                snap_names.push(nc) catch {
                    unsafe { alloc.free(nc); }
                    unsafe { alloc.free(vc); }
                    return jsException();
                };
                snap_vals.push(vc) catch {
                    unsafe { alloc.free(vc); }
                    return jsException();
                };
            }
        } else {
            const nc = allocCopy(alloc, entry.name) ?? return jsException();
            const vc_opt = allocCopy(alloc, entry.value);
            if (vc_opt == null) {
                unsafe { alloc.free(nc); }
                return jsException();
            }
            const vc = vc_opt.?;
            snap_names.push(nc) catch {
                unsafe { alloc.free(nc); }
                unsafe { alloc.free(vc); }
                return jsException();
            };
            snap_vals.push(vc) catch {
                unsafe { alloc.free(vc); }
                return jsException();
            };
        }
    }

    i = 0;
    while (i < snap_names.items.len) : (i += 1) {
        const v_val = jsNewString(ctx, snap_vals.items[i]);
        const k_val = jsNewString(ctx, snap_names.items[i]);
        let c_args: [3]JSValue = [v_val, k_val, this_val];
        const res = unsafe { JS_Call(ctx, cb, this_arg, 3, @ptrCast(&c_args)) };
        JS_FreeValue(ctx, v_val);
        JS_FreeValue(ctx, k_val);
        if (jsIsException(res)) return jsException();
        JS_FreeValue(ctx, res);
    }
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// Headers Iterator
// ---------------------------------------------------------------------------

@c fn qjs_headers_iter_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_headers_iter_class_id)) {
        const data = unsafe { @as(*HeadersIterData, @ptrCast(ptr)) };
        if (!jsIsUndefined(data.headers_obj)) {
            JS_FreeValueRT(rt, data.headers_obj);
        }
        unsafe { std.heap.c_allocator.destroy(data); } // QJS opaque GC finalizer
    }
}

@c fn qjs_headers_iter_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_headers_iter_class_id)) {
        const data = unsafe { @as(*HeadersIterData, @ptrCast(ptr)) };
        if (!jsIsUndefined(data.headers_obj)) {
            JS_MarkValue(rt, data.headers_obj, mark_func);
        }
    }
}

@c fn qjs_headers_iter_next(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_headers_iter_class_id) ?? return jsException();
    const iter_data = unsafe { @as(*HeadersIterData, @ptrCast(ptr)) };

    const res_obj = JS_NewObject(ctx);
    let done = true;
    let val = jsUndefined();

    if (hdr_ptr := JS_GetOpaque(iter_data.headers_obj, g_headers_class_id)) {
        const hdr_data = unsafe { @as(*const HeadersData, @ptrCast(hdr_ptr)) };
        let cur: usize = 0;
        let ei: usize = 0;
        while (ei < hdr_data.entries.items.len) : (ei += 1) {
            const entry = hdr_data.entries.items[ei];
            if (std.mem.eql(u8, entry.name, "set-cookie") && hdr_data.set_cookies.items.len > 0) {
                const sc_len = hdr_data.set_cookies.items.len;
                if (iter_data.idx < cur + sc_len) {
                    const sc_val = hdr_data.set_cookies.items[iter_data.idx - cur];
                    iter_data.idx += 1;
                    done = false;
                    if (iter_data.kind == 0) {
                        val = jsNewString(ctx, "set-cookie");
                    } else if (iter_data.kind == 1) {
                        val = jsNewString(ctx, sc_val);
                    } else {
                        const pair = JS_NewArray(ctx);
                        * = JS_SetPropertyUint32(ctx, pair, 0, jsNewString(ctx, "set-cookie"));
                        * = JS_SetPropertyUint32(ctx, pair, 1, jsNewString(ctx, sc_val));
                        val = pair;
                    }
                    break;
                }
                cur += sc_len;
            } else {
                if (iter_data.idx == cur) {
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
                    break;
                }
                cur += 1;
            }
        }
    }

    unsafe {
        * = JS_SetPropertyStr(ctx, res_obj, "value", val);
        * = JS_SetPropertyStr(ctx, res_obj, "done", jsBool(done));
    }
    return res_obj;
}

@c fn qjs_headers_iter_self(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return JS_DupValue(ctx, this_val);
}

fn makeHeadersIterator(ctx: *JSContext, this_val: JSValue, kind: u8): JSValue {
    * = webidlCheckBrand(ctx, this_val, g_headers_class_id) ?? return jsException();
    const alloc = std.heap.c_allocator;
    // QJS opaque state owned by GC finalizer
    let iter_data = unsafe { alloc.create(HeadersIterData) } catch return jsException();
    iter_data.* = HeadersIterData{
        kind: kind,
        idx: 0,
        headers_obj: JS_DupValue(ctx, this_val),
    };
    const obj = JS_NewObjectClass(ctx, g_headers_iter_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, iter_data.headers_obj);
        unsafe { alloc.destroy(iter_data); }
        return obj;
    }
    * = JS_SetOpaque(obj, unsafe { @ptrCast(iter_data) });
    return obj;
}

@c fn qjs_headers_keys(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return makeHeadersIterator(ctx, this_val, 0);
}

@c fn qjs_headers_values(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return makeHeadersIterator(ctx, this_val, 1);
}

@c fn qjs_headers_entries(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return makeHeadersIterator(ctx, this_val, 2);
}

@c fn qjs_headers_get_guard(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_headers_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*HeadersData, @ptrCast(ptr.?)) };
    if (data.guard == HeadersGuard.immutable) return jsNewString(ctx, "immutable");
    if (data.guard == HeadersGuard.request) return jsNewString(ctx, "request");
    if (data.guard == HeadersGuard.request_no_cors) return jsNewString(ctx, "request-no-cors");
    if (data.guard == HeadersGuard.response) return jsNewString(ctx, "response");
    return jsNewString(ctx, "none");
}

@c fn qjs_headers_set_guard(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_headers_class_id);
    if (ptr == null) return jsException();
    if (argc < 1) return jsUndefined();
    let data = unsafe { @as(*HeadersData, @ptrCast(ptr.?)) };
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (cstr == null) return jsUndefined();
    defer JS_FreeCString(ctx, cstr);
    const s = unsafe { cstr.?[0..len] };
    if (std.mem.eql(u8, s, "immutable")) data.guard = HeadersGuard.immutable
    else if (std.mem.eql(u8, s, "request")) data.guard = HeadersGuard.request
    else if (std.mem.eql(u8, s, "request-no-cors")) data.guard = HeadersGuard.request_no_cors
    else if (std.mem.eql(u8, s, "response")) data.guard = HeadersGuard.response
    else data.guard = HeadersGuard.none;
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// Registration
// ---------------------------------------------------------------------------

pub fn registerFetchClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // 1. Headers Iterator
    if (g_headers_iter_class_id == 0) * = JS_NewClassID(rt, &g_headers_iter_class_id);
    let iter_def = JSClassDef{
        class_name: "Headers Iterator",
        finalizer: qjs_headers_iter_finalizer,
        gc_mark: qjs_headers_iter_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_headers_iter_class_id, &iter_def);
    webidlRegisterDescriptor(g_headers_iter_class_id, 0, "Headers Iterator");
    const iter_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, iter_proto, "next", qjs_headers_iter_next, 0);
    const iter_atom = getSymbolIteratorAtom(ctx);
    if (iter_atom != 0) {
        const self_fn = unsafe { JS_NewCFunction2(ctx, qjs_headers_iter_self, "[Symbol.iterator]", 0, 0, 0) };
        * = JS_DefinePropertyValue(ctx, iter_proto, iter_atom, self_fn, JS_PROP_C_W_E);
    }
    webidlDefineToStringTag(ctx, iter_proto, "Headers Iterator");
    JS_SetClassProto(ctx, g_headers_iter_class_id, iter_proto);

    // 2. Headers
    if (g_headers_class_id == 0) * = JS_NewClassID(rt, &g_headers_class_id);
    let hdr_def = JSClassDef{
        class_name: "Headers",
        finalizer: qjs_headers_finalizer,
        gc_mark: qjs_headers_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_headers_class_id, &hdr_def);
    webidlRegisterDescriptor(g_headers_class_id, 0, "Headers");
    const hdr_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, hdr_proto, "append", qjs_headers_append, 2);
    webidlDefineMethod(ctx, hdr_proto, "delete", qjs_headers_delete, 1);
    webidlDefineMethod(ctx, hdr_proto, "get", qjs_headers_get, 1);
    webidlDefineMethod(ctx, hdr_proto, "getSetCookie", qjs_headers_get_set_cookie, 0);
    webidlDefineMethod(ctx, hdr_proto, "has", qjs_headers_has, 1);
    webidlDefineMethod(ctx, hdr_proto, "set", qjs_headers_set, 2);
    webidlDefineMethod(ctx, hdr_proto, "forEach", qjs_headers_for_each, 1);
    webidlDefineMethod(ctx, hdr_proto, "keys", qjs_headers_keys, 0);
    webidlDefineMethod(ctx, hdr_proto, "values", qjs_headers_values, 0);
    webidlDefineMethod(ctx, hdr_proto, "entries", qjs_headers_entries, 0);
    webidlDefineGetterSetter(ctx, hdr_proto, "_guard", qjs_headers_get_guard, qjs_headers_set_guard);
    if (iter_atom != 0) {
        const entries_fn = unsafe { JS_GetPropertyStr(ctx, hdr_proto, "entries") };
        * = JS_DefinePropertyValue(ctx, hdr_proto, iter_atom, entries_fn, JS_PROP_CONFIGURABLE | 2);
        JS_FreeAtom(ctx, iter_atom);
    }
    webidlDefineToStringTag(ctx, hdr_proto, "Headers");
    JS_SetClassProto(ctx, g_headers_class_id, JS_DupValue(ctx, hdr_proto));
    const hdr_ctor = unsafe { JS_NewCFunction2(ctx, qjs_headers_ctor, "Headers", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, hdr_ctor, hdr_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "Headers", hdr_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, hdr_proto);
}
