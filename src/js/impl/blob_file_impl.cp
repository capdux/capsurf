// src/js/impl/blob_file_impl.cp
// Native CP implementation for WHATWG Blob, File, and FileList

import { OwnedBytes, ManagedVec } from "cap:col";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSClassExoticMethods,
    JSGCObjectHeader,
    JSPropertyEnum,
    JSPropertyDescriptor,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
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
    JS_NewAtomUInt32,
    JS_AtomToCStringLen,
    JS_FreeAtom,
    JS_ValueToAtom,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_NewStringLen,
    JS_NewArrayBufferCopy,
    JS_NewUint8ArrayCopy,
    JS_ToCStringLen2,
    JS_ToFloat64,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_GetArrayBuffer,
    JS_GetTypedArrayBuffer,
    JS_NewPromiseCapability,
    JS_GetException,
    JS_IsFunction,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_C_W_E,
    jsInt,
    jsFloat,
    jsNewString,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
    jsToBool,
} from "../qjs_engine.cp";
import { getHostMilliTimestamp } from "../../eval/host_clock.cp";

import {
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

@c {
    fn js_malloc(ctx: *JSContext, size: usize): *!?;
}

let g_blob_class_id: u32 = 0;
let g_file_class_id: u32 = 0;
let g_filelist_class_id: u32 = 0;
let g_dti_class_id: u32 = 0;
let g_dtil_class_id: u32 = 0;
let g_dt_class_id: u32 = 0;

struct BlobData {
    bytes: []u8,
    mime_type: []u8,
    name: []u8,
    last_modified: f64,
    webkit_relative_path: []u8,
}

struct FileListData {
    files: ManagedVec<JSValue>,
}

// ============================================================================
// Internal Helpers
// ============================================================================

fn bfAllocDupe(slice: []const u8): ([]u8)? {
    const alloc = std.heap.c_allocator;
    // Backing byte buffer owned by QuickJS opaque BlobData/File (freed in GC finalizer)
    const out = unsafe { alloc.alloc(u8, slice.len) } catch return null;
    if (slice.len > 0) {
        @memcpy(out, slice);
    }
    return out;
}

fn bfAllocBlobData(bytes: []u8, mime_type: []u8, name: []u8, last_modified: f64, rel_path: []u8): (*BlobData!)? {
    const alloc = std.heap.c_allocator;
    // QuickJS opaque BlobData is heap-allocated and released in GC finalizer
    let data = unsafe { alloc.create(BlobData) } catch return null;
    unsafe {
        data.* = BlobData {
            bytes: bytes,
            mime_type: mime_type,
            name: name,
            last_modified: last_modified,
            webkit_relative_path: rel_path,
        };
    }
    return data;
}

fn bfFreeBlobData(data: *BlobData!) {
    const alloc = std.heap.c_allocator;
    unsafe {
        if (data.bytes.len > 0) unsafe { alloc.free(data.bytes); }
        if (data.mime_type.len > 0) unsafe { alloc.free(data.mime_type); }
        if (data.name.len > 0) unsafe { alloc.free(data.name); }
        if (data.webkit_relative_path.len > 0) unsafe { alloc.free(data.webkit_relative_path); }
        // QuickJS opaque state released in GC finalizer
        unsafe { alloc.destroy(data); }
    }
}

fn bfJsToSlice(ctx: *JSContext, val: JSValue): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const src = unsafe { ptr.?[0..len] };
    return bfAllocDupe(src);
}

fn bfIsCesu8SurrogateAt(s: []const u8, i: usize): bool {
    return i + 2 < s.len && s[i] == 0xED && s[i + 1] >= 0xA0 && s[i + 1] <= 0xBF && s[i + 2] >= 0x80 && s[i + 2] <= 0xBF;
}

fn bfIsCesu8SurrogatePairAt(s: []const u8, i: usize): bool {
    return s[i + 1] <= 0xAF && i + 5 < s.len && s[i + 3] == 0xED && s[i + 4] >= 0xB0 && s[i + 4] <= 0xBF && s[i + 5] >= 0x80 && s[i + 5] <= 0xBF;
}

fn bfHasCesu8Surrogate(s: []const u8): bool {
    let i: usize = 0;
    while (i + 2 < s.len) : (i += 1) {
        if (bfIsCesu8SurrogateAt(s, i)) return true;
    }
    return false;
}

fn bfSanitizeUSVSlice(s: []const u8): ([]u8)? {
    if (!bfHasCesu8Surrogate(s)) return bfAllocDupe(s);
    const alloc = std.heap.c_allocator;
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        if (bfIsCesu8SurrogateAt(s, i)) {
            if (bfIsCesu8SurrogatePairAt(s, i)) {
                out.appendSlice(s[i .. i + 6]) catch return null;
                i += 6;
                continue;
            }
            out.appendSlice("\xEF\xBF\xBD") catch return null;
            i += 3;
            continue;
        }
        out.appendByte(s[i]) catch return null;
        i += 1;
    }
    return out.toOwnedSlice() catch null;
}

fn bfJsToUSVSlice(ctx: *JSContext, val: JSValue): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const src = unsafe { ptr.?[0..len] };
    return bfSanitizeUSVSlice(src);
}

fn bfAppendUSVPart(src: []const u8, native_endings: bool, out_list: *OwnedBytes): bool {
    const alloc = std.heap.c_allocator;
    if (!bfHasCesu8Surrogate(src)) {
        if (native_endings) return bfNormalizeNativeEndings(src, out_list);
        out_list.appendSlice(src) catch return false;
        return true;
    }
    let i: usize = 0;
    while (i < src.len) {
        if (bfIsCesu8SurrogateAt(src, i)) {
            if (bfIsCesu8SurrogatePairAt(src, i)) {
                out_list.appendSlice(src[i .. i + 6]) catch return false;
                i += 6;
                continue;
            }
            out_list.appendSlice("\xEF\xBF\xBD") catch return false;
            i += 3;
            continue;
        }
        if (native_endings && src[i] == '\r') {
            out_list.appendByte('\n') catch return false;
            if (i + 1 < src.len && src[i + 1] == '\n') {
                i += 2;
            } else {
                i += 1;
            }
        } else {
            out_list.appendByte(src[i]) catch return false;
            i += 1;
        }
    }
    return true;
}

fn bfNormalizeBlobTypeAlloc(raw: []const u8): ([]u8)? {
    for (c of raw) {
        if (c < 0x20 || c > 0x7e) {
            return bfAllocDupe("");
        }
    }
    const alloc = std.heap.c_allocator;
    // Backing mime buffer owned by QuickJS opaque BlobData/File (freed in GC finalizer)
    let out = unsafe { alloc.alloc(u8, raw.len) } catch return null;
    let i: usize = 0;
    while (i < raw.len) : (i += 1) {
        const ch = raw[i];
        out[i] = if (ch >= 'A' && ch <= 'Z') ch + 32 else ch;
    }
    return out;
}

fn bfNormalizeNativeEndings(src: []const u8, out_list: *OwnedBytes): bool {
    const alloc = std.heap.c_allocator;
    let i: usize = 0;
    while (i < src.len) : (i += 1) {
        if (src[i] == '\r') {
            out_list.appendByte('\n') catch return false;
            if (i + 1 < src.len && src[i + 1] == '\n') {
                i += 1;
            }
        } else {
            out_list.appendByte(src[i]) catch return false;
        }
    }
    return true;
}

fn bfGetSymbolIteratorAtom(ctx: *JSContext): u32 {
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

fn bfIsObjectOrFunc(ctx: *JSContext, val: JSValue): bool {
    return val.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, val);
}

fn bfGetBlobDataFromAny(val: JSValue): (*BlobData!)? {
    if (val.tag != JS_TAG_OBJECT) return null;
    if (p := JS_GetOpaque(val, g_blob_class_id)) {
        return unsafe { @as(*BlobData!, @ptrCast(p)) };
    }
    if (p := JS_GetOpaque(val, g_file_class_id)) {
        return unsafe { @as(*BlobData!, @ptrCast(p)) };
    }
    return null;
}

fn bfExtractArrayBufferOrView(ctx: *JSContext, val: JSValue, out_bytes: *OwnedBytes): i32 {
    // Returns: 1 = matched & appended, 0 = not AB/View, -1 = JS exception / OOM
    const alloc = std.heap.c_allocator;
    let ab_len: usize = 0;
    if (ab_ptr := JS_GetArrayBuffer(ctx, &ab_len, val)) {
        if (ab_len > 0) {
            out_bytes.appendSlice(unsafe { ab_ptr[0..ab_len] }) catch return -1;
        }
        return 1;
    }

    let offset: usize = 0;
    let byte_len: usize = 0;
    let bpe: usize = 0;
    const view_ab = JS_GetTypedArrayBuffer(ctx, val, &offset, &byte_len, &bpe);
    if (!jsIsException(view_ab)) {
        defer JS_FreeValue(ctx, view_ab);
        let full_len: usize = 0;
        if (full_ptr := JS_GetArrayBuffer(ctx, &full_len, view_ab)) {
            if (offset + byte_len <= full_len && byte_len > 0) {
                out_bytes.appendSlice(unsafe { full_ptr[offset .. offset + byte_len] }) catch return -1;
            }
        }
        return 1;
    }
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);

    // Check DataView or ArrayBuffer.isView(val) fallback
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ab_ctor = unsafe { JS_GetPropertyStr(ctx, global, "ArrayBuffer") };
    defer JS_FreeValue(ctx, ab_ctor);
    if (!jsIsUndefined(ab_ctor) && !jsIsException(ab_ctor)) {
        const is_view_fn = unsafe { JS_GetPropertyStr(ctx, ab_ctor, "isView") };
        defer JS_FreeValue(ctx, is_view_fn);
        if (JS_IsFunction(ctx, is_view_fn)) {
            let args: [1]JSValue = [val];
            const res = JS_Call(ctx, is_view_fn, ab_ctor, 1, unsafe { @ptrCast(&args[0]) });
            defer JS_FreeValue(ctx, res);
            if (!jsIsException(res) && jsToBool(ctx, res)) {
                const buf_prop = unsafe { JS_GetPropertyStr(ctx, val, "buffer") };
                defer JS_FreeValue(ctx, buf_prop);
                const off_prop = unsafe { JS_GetPropertyStr(ctx, val, "byteOffset") };
                defer JS_FreeValue(ctx, off_prop);
                const len_prop = unsafe { JS_GetPropertyStr(ctx, val, "byteLength") };
                defer JS_FreeValue(ctx, len_prop);
                let boff: f64 = 0.0;
                let blen: f64 = 0.0;
                * = JS_ToFloat64(ctx, &boff, off_prop);
                * = JS_ToFloat64(ctx, &blen, len_prop);
                let full_len: usize = 0;
                if (full_ptr := JS_GetArrayBuffer(ctx, &full_len, buf_prop)) {
                    const uoff: usize = if (boff >= 0.0) @as(usize, @intFromFloat(boff)) else 0;
                    const ulen: usize = if (blen >= 0.0) @as(usize, @intFromFloat(blen)) else 0;
                    if (uoff + ulen <= full_len && ulen > 0) {
                        out_bytes.appendSlice(unsafe { full_ptr[uoff .. uoff + ulen] }) catch return -1;
                    }
                }
                return 1;
            }
        }
    }

    return 0;
}

fn bfCollectAndEncodeParts(ctx: *JSContext, parts_val: JSValue, native_endings: bool): ([]u8)? {
    const alloc = std.heap.c_allocator;
    let out = OwnedBytes.init(alloc);

    if (jsIsUndefined(parts_val)) {
        return out.toOwnedSlice() catch null;
    }
    if (!bfIsObjectOrFunc(ctx, parts_val)) {
        * = webidlThrowTypeError(ctx, "Failed to construct 'Blob': The provided value cannot be converted to a sequence.");
        return null;
    }

    const iter_atom = bfGetSymbolIteratorAtom(ctx);
    if (iter_atom == 0) {
        * = webidlThrowTypeError(ctx, "Failed to construct 'Blob': The provided value cannot be converted to a sequence.");
        return null;
    }
    defer JS_FreeAtom(ctx, iter_atom);

    const iter_method = JS_GetProperty(ctx, parts_val, iter_atom);
    if (jsIsException(iter_method)) return null;
    defer JS_FreeValue(ctx, iter_method);

    if (!JS_IsFunction(ctx, iter_method)) {
        * = webidlThrowTypeError(ctx, "Failed to construct 'Blob': The provided value cannot be converted to a sequence.");
        return null;
    }

    let empty_args: [0]JSValue = [];
    const it = JS_Call(ctx, iter_method, parts_val, 0, unsafe { @ptrCast(&empty_args) });
    if (jsIsException(it)) return null;
    defer JS_FreeValue(ctx, it);

    const next_fn = unsafe { JS_GetPropertyStr(ctx, it, "next") };
    if (jsIsException(next_fn)) return null;
    defer JS_FreeValue(ctx, next_fn);

    if (!JS_IsFunction(ctx, next_fn)) {
        * = webidlThrowTypeError(ctx, "Failed to construct 'Blob': Iterator has no next method.");
        return null;
    }

    while (true) {
        const step = JS_Call(ctx, next_fn, it, 0, unsafe { @ptrCast(&empty_args) });
        if (jsIsException(step)) return null;
        defer JS_FreeValue(ctx, step);

        const done_val = unsafe { JS_GetPropertyStr(ctx, step, "done") };
        if (jsIsException(done_val)) return null;
        const done_bool = jsToBool(ctx, done_val);
        JS_FreeValue(ctx, done_val);
        if (done_bool) break;

        const part = unsafe { JS_GetPropertyStr(ctx, step, "value") };
        if (jsIsException(part)) return null;
        defer JS_FreeValue(ctx, part);

        if (part.tag == JS_TAG_STRING) {
            let slen: usize = 0;
            const sptr = JS_ToCStringLen2(ctx, &slen, part, 0);
            if (sptr == null) return null;
            defer JS_FreeCString(ctx, sptr);
            const slice = unsafe { sptr.?[0..slen] };
            if (!bfAppendUSVPart(slice, native_endings, &out)) return null;
        } else if (bdata := bfGetBlobDataFromAny(part)) {
            if (bdata.bytes.len > 0) {
                out.appendSlice(bdata.bytes) catch return null;
            }
        } else {
            const ab_rc = bfExtractArrayBufferOrView(ctx, part, &out);
            if (ab_rc < 0) return null;
            if (ab_rc == 0) {
                let slen: usize = 0;
                const sptr = JS_ToCStringLen2(ctx, &slen, part, 0);
                if (sptr == null) return null;
                defer JS_FreeCString(ctx, sptr);
                const slice = unsafe { sptr.?[0..slen] };
                if (!bfAppendUSVPart(slice, native_endings, &out)) return null;
            }
        }
    }

    return out.toOwnedSlice() catch null;
}

fn jsToBoolSafe(ctx: *JSContext, val: JSValue): bool {
    return jsToBool(ctx, val);
}

fn bfMakeResolvedPromise(ctx: *JSContext, val: JSValue): JSValue {
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const promise = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    if (jsIsException(promise)) {
        JS_FreeValue(ctx, val);
        return promise;
    }
    let args: [1]JSValue = [val];
    const r = JS_Call(ctx, funcs[0], jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, val);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return promise;
}

fn bfMakeRejectedPromise(ctx: *JSContext, err_val: JSValue): JSValue {
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const promise = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    if (jsIsException(promise)) {
        JS_FreeValue(ctx, err_val);
        return promise;
    }
    let args: [1]JSValue = [err_val];
    const r = JS_Call(ctx, funcs[1], jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, err_val);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return promise;
}

fn bfMakeSanitizedUtf8(bytes: []const u8): ([]u8)? {
    const alloc = std.heap.c_allocator;
    let out = OwnedBytes.init(alloc);

    let i: usize = 0;
    while (i < bytes.len) {
        const b0 = bytes[i];
        if (b0 < 0x80) {
            out.appendByte(b0) catch return null;
            i += 1;
        } else if ((b0 & 0xE0) == 0xC0) {
            if (b0 >= 0xC2 && i + 1 < bytes.len && (bytes[i + 1] & 0xC0) == 0x80) {
                out.appendSlice(bytes[i .. i + 2]) catch return null;
                i += 2;
            } else {
                out.appendSlice("\xEF\xBF\xBD") catch return null;
                i += 1;
            }
        } else if ((b0 & 0xF0) == 0xE0) {
            if (i + 2 < bytes.len && (bytes[i + 1] & 0xC0) == 0x80 && (bytes[i + 2] & 0xC0) == 0x80) {
                const b1 = bytes[i + 1];
                const ok = !((b0 == 0xE0 && b1 < 0xA0) || (b0 == 0xED && b1 >= 0xA0));
                if (ok) {
                    out.appendSlice(bytes[i .. i + 3]) catch return null;
                    i += 3;
                } else {
                    out.appendSlice("\xEF\xBF\xBD") catch return null;
                    i += 1;
                }
            } else {
                out.appendSlice("\xEF\xBF\xBD") catch return null;
                i += 1;
            }
        } else if ((b0 & 0xF8) == 0xF0) {
            if (b0 <= 0xF4 && i + 3 < bytes.len && (bytes[i + 1] & 0xC0) == 0x80 && (bytes[i + 2] & 0xC0) == 0x80 && (bytes[i + 3] & 0xC0) == 0x80) {
                const b1 = bytes[i + 1];
                const ok = !((b0 == 0xF0 && b1 < 0x90) || (b0 == 0xF4 && b1 > 0x8F));
                if (ok) {
                    out.appendSlice(bytes[i .. i + 4]) catch return null;
                    i += 4;
                } else {
                    out.appendSlice("\xEF\xBF\xBD") catch return null;
                    i += 1;
                }
            } else {
                out.appendSlice("\xEF\xBF\xBD") catch return null;
                i += 1;
            }
        } else {
            out.appendSlice("\xEF\xBF\xBD") catch return null;
            i += 1;
        }
    }
    return out.toOwnedSlice() catch null;
}

fn bfToClampedInt64(ctx: *JSContext, val: JSValue, fallback: i64): i64 {
    if (jsIsUndefined(val)) return fallback;
    let n: f64 = 0.0;
    if (JS_ToFloat64(ctx, &n, val) < 0) return 0;
    if (std.math.isNan(n)) return 0;
    if (std.math.isPositiveInf(n)) return std.math.maxInt(i64);
    if (std.math.isNegativeInf(n)) return std.math.minInt(i64);
    const fl = @floor(n);
    const frac = n - fl;
    let rounded: f64 = 0.0;
    if (frac == 0.5) {
        const fl_i = @as(i64, @intFromFloat(fl));
        rounded = if (@mod(fl_i, 2) == 0) fl else fl + 1.0;
    } else {
        rounded = @round(n);
    }
    if (rounded >= @as(f64, @floatFromInt(std.math.maxInt(i64)))) return std.math.maxInt(i64);
    if (rounded <= @as(f64, @floatFromInt(std.math.minInt(i64)))) return std.math.minInt(i64);
    return @as(i64, @intFromFloat(rounded));
}

fn bfParseBlobOptions(ctx: *JSContext, opts: JSValue, out_native: *bool, out_type: *([]u8)?, param_idx_msg: []const u8): bool {
    out_native.* = false;
    out_type.* = null;
    if (jsIsUndefined(opts) || jsIsNull(opts)) {
        out_type.* = bfAllocDupe("");
        return out_type.* != null;
    }
    if (!bfIsObjectOrFunc(ctx, opts)) {
        * = webidlThrowTypeError(ctx, param_idx_msg);
        return false;
    }

    const endings_val = unsafe { JS_GetPropertyStr(ctx, opts, "endings") };
    if (jsIsException(endings_val)) return false;
    defer JS_FreeValue(ctx, endings_val);
    if (!jsIsUndefined(endings_val)) {
        const e_slice = bfJsToSlice(ctx, endings_val);
        if (e_slice == null) return false;
        defer unsafe { std.heap.c_allocator.free(e_slice.?); }
        if (std.mem.eql(u8, e_slice.?, "native")) {
            out_native.* = true;
        } else if (!std.mem.eql(u8, e_slice.?, "transparent")) {
            let msg_buf: [256]u8 = [0; 256];
            const msg = std.fmt.bufPrint(&msg_buf, "Failed to construct 'Blob': The provided value '{s}' is not a valid enum value of type EndingType.", .{e_slice.?}) catch "Invalid EndingType";
            * = webidlThrowTypeError(ctx, msg);
            return false;
        }
    }

    const raw_type_val = unsafe { JS_GetPropertyStr(ctx, opts, "_rawType") };
    if (jsIsException(raw_type_val)) return false;
    defer JS_FreeValue(ctx, raw_type_val);
    if (!jsIsUndefined(raw_type_val) && !jsIsNull(raw_type_val)) {
        out_type.* = bfJsToSlice(ctx, raw_type_val);
        return out_type.* != null;
    }

    const type_val = unsafe { JS_GetPropertyStr(ctx, opts, "type") };
    if (jsIsException(type_val)) return false;
    defer JS_FreeValue(ctx, type_val);
    if (jsIsUndefined(type_val) || jsIsNull(type_val)) {
        out_type.* = bfAllocDupe("");
        return out_type.* != null;
    }
    const raw_str = bfJsToSlice(ctx, type_val);
    if (raw_str == null) return false;
    defer unsafe { std.heap.c_allocator.free(raw_str.?); }
    out_type.* = bfNormalizeBlobTypeAlloc(raw_str.?);
    return out_type.* != null;
}

// ============================================================================
// Blob Implementation
// ============================================================================

@c fn qjs_blob_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_blob_class_id)) {
        bfFreeBlobData(unsafe { @as(*BlobData!, @ptrCast(ptr)) });
        * = JS_SetOpaque(val, null);
    }
}

@c fn qjs_file_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_file_class_id)) {
        bfFreeBlobData(unsafe { @as(*BlobData!, @ptrCast(ptr)) });
        * = JS_SetOpaque(val, null);
    }
}

@c fn qjs_blob_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'Blob': Please use the 'new' operator.");
    }
    const parts_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const opts_val = if (argc >= 2) unsafe { argv[1] } else jsUndefined();

    let native_endings = false;
    let mime_opt: ([]u8)? = null;
    if (!bfParseBlobOptions(ctx, opts_val, &native_endings, &mime_opt, "Failed to construct 'Blob': parameter 2 is not an object.")) {
        return jsException();
    }
    const mime_type = mime_opt.?;

    const bytes_opt = bfCollectAndEncodeParts(ctx, parts_val, native_endings);
    if (bytes_opt == null) {
        if (mime_type.len > 0) unsafe { std.heap.c_allocator.free(mime_type); }
        return jsException();
    }
    const bytes = bytes_opt.?;

    const empty_name = bfAllocDupe("") orelse {
        if (bytes.len > 0) unsafe { std.heap.c_allocator.free(bytes); }
        if (mime_type.len > 0) unsafe { std.heap.c_allocator.free(mime_type); }
        return jsException();
    };
    const empty_rel = bfAllocDupe("") orelse {
        if (bytes.len > 0) unsafe { std.heap.c_allocator.free(bytes); }
        if (mime_type.len > 0) unsafe { std.heap.c_allocator.free(mime_type); }
        return jsException();
    };

    const data_opt = bfAllocBlobData(bytes, mime_type, empty_name, 0.0, empty_rel);
    if (data_opt == null) {
        if (bytes.len > 0) unsafe { std.heap.c_allocator.free(bytes); }
        if (mime_type.len > 0) unsafe { std.heap.c_allocator.free(mime_type); }
        return jsException();
    }

    const obj = JS_NewObjectClass(ctx, g_blob_class_id);
    if (jsIsException(obj)) {
        bfFreeBlobData(data_opt.?);
        return obj;
    }
    const proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (!jsIsException(proto) && proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, obj, proto);
    }
    JS_FreeValue(ctx, proto);
    * = JS_SetOpaque(obj, data_opt.?);
    return obj;
}

@c fn qjs_blob_get_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_blob_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*BlobData!, @ptrCast(ptr.?)) };
    return jsFloat(@as(f64, @floatFromInt(data.bytes.len)));
}

@c fn qjs_blob_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_blob_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*BlobData!, @ptrCast(ptr.?)) };
    return jsNewString(ctx, data.mime_type);
}

@c fn qjs_blob_slice(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_blob_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*BlobData!, @ptrCast(ptr.?)) };

    const size_i64: i64 = @as(i64, @intCast(data.bytes.len));
    const start_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const end_val = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const ct_val = if (argc >= 3) unsafe { argv[2] } else jsUndefined();

    const rel_start = bfToClampedInt64(ctx, start_val, 0);
    const rel_end = bfToClampedInt64(ctx, end_val, size_i64);

    let span_start: i64 = 0;
    if (rel_start < 0) {
        const s = size_i64 + rel_start;
        span_start = if (s > 0) s else 0;
    } else {
        span_start = if (rel_start < size_i64) rel_start else size_i64;
    }

    let span_end: i64 = 0;
    if (rel_end < 0) {
        const s = size_i64 + rel_end;
        span_end = if (s > 0) s else 0;
    } else {
        span_end = if (rel_end < size_i64) rel_end else size_i64;
    }

    const span: usize = if (span_end > span_start) @as(usize, @intCast(span_end - span_start)) else 0;
    const start_idx: usize = @as(usize, @intCast(span_start));

    let norm_type: []u8 = undefined;
    if (jsIsUndefined(ct_val)) {
        norm_type = bfAllocDupe("") orelse return jsException();
    } else {
        const raw_ct = bfJsToSlice(ctx, ct_val) orelse return jsException();
        defer unsafe { std.heap.c_allocator.free(raw_ct); }
        norm_type = bfNormalizeBlobTypeAlloc(raw_ct) orelse return jsException();
    }

    const sliced = bfAllocDupe(data.bytes[start_idx .. start_idx + span]) orelse {
        if (norm_type.len > 0) unsafe { std.heap.c_allocator.free(norm_type); }
        return jsException();
    };
    const empty_name = bfAllocDupe("") orelse {
        if (sliced.len > 0) unsafe { std.heap.c_allocator.free(sliced); }
        if (norm_type.len > 0) unsafe { std.heap.c_allocator.free(norm_type); }
        return jsException();
    };
    const empty_rel = bfAllocDupe("") orelse {
        if (sliced.len > 0) unsafe { std.heap.c_allocator.free(sliced); }
        if (norm_type.len > 0) unsafe { std.heap.c_allocator.free(norm_type); }
        return jsException();
    };

    const new_data = bfAllocBlobData(sliced, norm_type, empty_name, 0.0, empty_rel) orelse {
        if (sliced.len > 0) unsafe { std.heap.c_allocator.free(sliced); }
        if (norm_type.len > 0) unsafe { std.heap.c_allocator.free(norm_type); }
        return jsException();
    };

    const new_obj = JS_NewObjectClass(ctx, g_blob_class_id);
    if (jsIsException(new_obj)) {
        bfFreeBlobData(new_data);
        return new_obj;
    }
    * = JS_SetOpaque(new_obj, new_data);
    return new_obj;
}

@c fn qjs_blob_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_blob_class_id);
    if (ptr == null) {
        const ex = JS_GetException(ctx);
        return bfMakeRejectedPromise(ctx, ex);
    }
    const data = unsafe { @as(*BlobData!, @ptrCast(ptr.?)) };
    const clean = bfMakeSanitizedUtf8(data.bytes) orelse {
        * = webidlThrowTypeError(ctx, "Out of memory");
        const ex = JS_GetException(ctx);
        return bfMakeRejectedPromise(ctx, ex);
    };
    defer if (clean.len > 0) unsafe { std.heap.c_allocator.free(clean); }
    const str_val = jsNewString(ctx, clean);
    return bfMakeResolvedPromise(ctx, str_val);
}

@c fn qjs_blob_array_buffer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_blob_class_id);
    if (ptr == null) {
        const ex = JS_GetException(ctx);
        return bfMakeRejectedPromise(ctx, ex);
    }
    const data = unsafe { @as(*BlobData!, @ptrCast(ptr.?)) };
    const ab_val = unsafe { JS_NewArrayBufferCopy(ctx, data.bytes.ptr, data.bytes.len) };
    if (jsIsException(ab_val)) {
        const ex = JS_GetException(ctx);
        return bfMakeRejectedPromise(ctx, ex);
    }
    return bfMakeResolvedPromise(ctx, ab_val);
}

@c fn qjs_blob_bytes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_blob_class_id);
    if (ptr == null) {
        const ex = JS_GetException(ctx);
        return bfMakeRejectedPromise(ctx, ex);
    }
    const data = unsafe { @as(*BlobData!, @ptrCast(ptr.?)) };
    const u8_val = unsafe { JS_NewUint8ArrayCopy(ctx, data.bytes.ptr, data.bytes.len) };
    if (jsIsException(u8_val)) {
        const ex = JS_GetException(ctx);
        return bfMakeRejectedPromise(ctx, ex);
    }
    return bfMakeResolvedPromise(ctx, u8_val);
}

@c fn qjs_blob_get_bytes_sync(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_blob_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*BlobData!, @ptrCast(ptr.?)) };
    return unsafe { JS_NewUint8ArrayCopy(ctx, data.bytes.ptr, data.bytes.len) };
}

@c fn qjs_blob_stream_start(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val; * = magic;
    if (argc < 1) return jsUndefined();
    const controller = unsafe { argv[0] };
    const bytes_val = unsafe { func_data[0] };

    const enq_fn = unsafe { JS_GetPropertyStr(ctx, controller, "enqueue") };
    if (JS_IsFunction(ctx, enq_fn)) {
        let args: [1]JSValue = [bytes_val];
        const r = JS_Call(ctx, enq_fn, controller, 1, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, enq_fn);

    const close_fn = unsafe { JS_GetPropertyStr(ctx, controller, "close") };
    if (JS_IsFunction(ctx, close_fn)) {
        let empty_args: [0]JSValue = [];
        const r = JS_Call(ctx, close_fn, controller, 0, unsafe { @ptrCast(&empty_args) });
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, close_fn);

    return jsUndefined();
}

@c fn qjs_blob_stream(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_blob_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*BlobData!, @ptrCast(ptr.?)) };

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const rs_ctor = unsafe { JS_GetPropertyStr(ctx, global, "ReadableStream") };
    defer JS_FreeValue(ctx, rs_ctor);
    if (jsIsUndefined(rs_ctor) || jsIsException(rs_ctor)) {
        return webidlThrowTypeError(ctx, "ReadableStream not implemented");
    }

    const bytes_val = unsafe { JS_NewUint8ArrayCopy(ctx, data.bytes.ptr, data.bytes.len) };
    if (jsIsException(bytes_val)) return jsException();
    defer JS_FreeValue(ctx, bytes_val);

    let fdata: [1]JSValue = [bytes_val];
    const start_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_blob_stream_start, "start", 1, 0, 1, @ptrCast(&fdata[0])) };
    const source_obj = JS_NewObject(ctx);
    unsafe { * = JS_DefinePropertyValueStr(ctx, source_obj, "start", start_fn, JS_PROP_C_W_E); }

    let ctor_args: [1]JSValue = [source_obj];
    const stream = JS_CallConstructor(ctx, rs_ctor, 1, unsafe { @ptrCast(&ctor_args[0]) });
    JS_FreeValue(ctx, source_obj);
    return stream;
}

@c fn qjs_blob_text_stream(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const stream = qjs_blob_stream(ctx, this_val, argc, argv);
    if (jsIsException(stream)) return stream;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const tds_ctor = unsafe { JS_GetPropertyStr(ctx, global, "TextDecoderStream") };
    defer JS_FreeValue(ctx, tds_ctor);
    if (!JS_IsFunction(ctx, tds_ctor)) {
        JS_FreeValue(ctx, stream);
        return webidlThrowTypeError(ctx, "TextDecoderStream is not defined");
    }
    let empty_args: [0]JSValue = [];
    const tds = JS_CallConstructor(ctx, tds_ctor, 0, unsafe { @ptrCast(&empty_args) });
    if (jsIsException(tds)) {
        JS_FreeValue(ctx, stream);
        return tds;
    }
    defer JS_FreeValue(ctx, tds);
    const pipe_fn = unsafe { JS_GetPropertyStr(ctx, stream, "pipeThrough") };
    defer JS_FreeValue(ctx, pipe_fn);
    let pipe_args: [1]JSValue = [tds];
    const out = JS_Call(ctx, pipe_fn, stream, 1, unsafe { @ptrCast(&pipe_args[0]) });
    JS_FreeValue(ctx, stream);
    return out;
}

// ============================================================================
// File Implementation
// ============================================================================

@c fn qjs_file_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'File': Please use the 'new' operator.");
    }
    if (argc < 2) {
        let msg_buf: [160]u8 = [0; 160];
        const msg = std.fmt.bufPrint(&msg_buf, "Failed to construct 'File': 2 arguments required, but only {d} present.", .{argc}) catch "Failed to construct 'File': 2 arguments required.";
        return webidlThrowTypeError(ctx, msg);
    }

    const parts_val = unsafe { argv[0] };
    const name_val = unsafe { argv[1] };
    const opts_val = if (argc >= 3) unsafe { argv[2] } else jsUndefined();

    let native_endings = false;
    let mime_opt: ([]u8)? = null;
    if (!bfParseBlobOptions(ctx, opts_val, &native_endings, &mime_opt, "Failed to construct 'File': parameter 3 is not an object.")) {
        return jsException();
    }
    const mime_type = mime_opt.?;

    const bytes_opt = bfCollectAndEncodeParts(ctx, parts_val, native_endings);
    if (bytes_opt == null) {
        if (mime_type.len > 0) unsafe { std.heap.c_allocator.free(mime_type); }
        return jsException();
    }
    const bytes = bytes_opt.?;

    const file_name_opt = bfJsToUSVSlice(ctx, name_val);
    if (file_name_opt == null) {
        if (bytes.len > 0) unsafe { std.heap.c_allocator.free(bytes); }
        if (mime_type.len > 0) unsafe { std.heap.c_allocator.free(mime_type); }
        return jsException();
    }
    const file_name = file_name_opt.?;

    let last_mod: f64 = @as(f64, @floatFromInt(getHostMilliTimestamp()));
    let rel_path: []u8 = bfAllocDupe("") orelse {
        if (bytes.len > 0) unsafe { std.heap.c_allocator.free(bytes); }
        if (mime_type.len > 0) unsafe { std.heap.c_allocator.free(mime_type); }
        if (file_name.len > 0) unsafe { std.heap.c_allocator.free(file_name); }
        return jsException();
    };

    if (bfIsObjectOrFunc(ctx, opts_val)) {
        const lm_val = unsafe { JS_GetPropertyStr(ctx, opts_val, "lastModified") };
        if (!jsIsException(lm_val) && !jsIsUndefined(lm_val) && !jsIsNull(lm_val)) {
            let lm_num: f64 = 0.0;
            if (JS_ToFloat64(ctx, &lm_num, lm_val) == 0) {
                last_mod = lm_num;
            }
        }
        JS_FreeValue(ctx, lm_val);

        const wrp_val = unsafe { JS_GetPropertyStr(ctx, opts_val, "webkitRelativePath") };
        if (!jsIsException(wrp_val) && jsToBoolSafe(ctx, wrp_val)) {
            if (wrp_slice := bfJsToSlice(ctx, wrp_val)) {
                if (rel_path.len > 0) unsafe { std.heap.c_allocator.free(rel_path); }
                rel_path = wrp_slice;
            }
        }
        JS_FreeValue(ctx, wrp_val);
    }

    const data_opt = bfAllocBlobData(bytes, mime_type, file_name, last_mod, rel_path);
    if (data_opt == null) {
        if (bytes.len > 0) unsafe { std.heap.c_allocator.free(bytes); }
        if (mime_type.len > 0) unsafe { std.heap.c_allocator.free(mime_type); }
        if (file_name.len > 0) unsafe { std.heap.c_allocator.free(file_name); }
        if (rel_path.len > 0) unsafe { std.heap.c_allocator.free(rel_path); }
        return jsException();
    }

    const obj = JS_NewObjectClass(ctx, g_file_class_id);
    if (jsIsException(obj)) {
        bfFreeBlobData(data_opt.?);
        return obj;
    }
    const proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (!jsIsException(proto) && proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, obj, proto);
    }
    JS_FreeValue(ctx, proto);
    * = JS_SetOpaque(obj, data_opt.?);
    return obj;
}

@c fn qjs_file_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_file_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*BlobData!, @ptrCast(ptr.?)) };
    return jsNewString(ctx, data.name);
}

@c fn qjs_file_get_last_modified(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_file_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*BlobData!, @ptrCast(ptr.?)) };
    return jsFloat(data.last_modified);
}

@c fn qjs_file_get_webkit_relative_path(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_file_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*BlobData!, @ptrCast(ptr.?)) };
    return jsNewString(ctx, data.webkit_relative_path);
}

// ============================================================================
// FileList Implementation
// ============================================================================

@c fn qjs_filelist_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_filelist_class_id)) {
        let data = unsafe { @as(*FileListData!, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        for (item of data.files.items) {
            JS_FreeValueRT(rt, item);
        }
        data.files.deinit();
        // QuickJS opaque state released in GC finalizer
        unsafe { alloc.destroy(data); }
        * = JS_SetOpaque(val, null);
    }
}

@c fn qjs_filelist_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_filelist_class_id)) {
        const data = unsafe { @as(*FileListData!, @ptrCast(ptr)) };
        for (item of data.files.items) {
            JS_MarkValue(rt, item, mark_func);
        }
    }
}

fn bfParseArrayIndex(s: []const u8): usize? {
    if (s.len == 0 || s.len > 10) return null;
    if (s.len > 1 && s[0] == '0') return null;
    let val: usize = 0;
    for (c of s) {
        if (c < '0' || c > '9') return null;
        val = val * 10 + @as(usize, c - '0');
    }
    if (val > 0xFFFF_FFFE) return null;
    return val;
}

@c fn qjs_filelist_get_own_property(ctx: *JSContext, desc: (*JSPropertyDescriptor)?, obj: JSValue, prop: u32): i32 {
    const ptr = JS_GetOpaque(obj, g_filelist_class_id);
    if (ptr == null) return 0;
    const data = unsafe { @as(*FileListData!, @ptrCast(ptr.?)) };

    let len: usize = 0;
    const cstr = JS_AtomToCStringLen(ctx, &len, prop);
    if (cstr == null) return 0;
    defer JS_FreeCString(ctx, cstr);
    const s = unsafe { cstr.?[0..len] };

    if (idx := bfParseArrayIndex(s)) {
        if (idx >= data.files.items.len) return 0;
        if (d := desc) {
            d.flags = JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE;
            d.value = JS_DupValue(ctx, data.files.items[idx]);
            d.getter = jsUndefined();
            d.setter = jsUndefined();
        }
        return 1;
    }
    return 0;
}

@c fn qjs_filelist_get_own_property_names(ctx: *JSContext, ptab: *([*]JSPropertyEnum!?), plen: *u32, obj: JSValue): i32 {
    const ptr = JS_GetOpaque(obj, g_filelist_class_id);
    if (ptr == null) {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    }
    const data = unsafe { @as(*FileListData!, @ptrCast(ptr.?)) };
    const n = data.files.items.len;
    if (n == 0) {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    }

    const tab_ptr = js_malloc(ctx, @sizeOf(JSPropertyEnum) * n);
    if (tab_ptr == null) {
        unsafe { plen.* = 0; ptab.* = null; }
        return -1;
    }
    let tab = unsafe { @as([*]JSPropertyEnum, @ptrCast(tab_ptr.?)) };

    let i: usize = 0;
    while (i < n) : (i += 1) {
        unsafe {
            tab[i] = JSPropertyEnum {
                is_enumerable: true,
                atom: JS_NewAtomUInt32(ctx, @as(u32, @intCast(i))),
            };
        }
    }
    unsafe {
        plen.* = @as(u32, @intCast(n));
        ptab.* = tab;
    }
    return 0;
}

let FILELIST_EXOTIC: JSClassExoticMethods = JSClassExoticMethods {
    get_own_property: qjs_filelist_get_own_property,
    get_own_property_names: qjs_filelist_get_own_property_names,
    delete_property: null,
    define_own_property: null,
    has_property: null,
    get_property: null,
    set_property: null,
};

@c fn qjs_filelist_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_filelist_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_filelist_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*FileListData!, @ptrCast(ptr.?)) };
    return jsInt(@as(i32, @intCast(data.files.items.len)));
}

@c fn qjs_filelist_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_filelist_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*FileListData!, @ptrCast(ptr.?)) };
    if (argc < 1) return jsNull();
    let idx_f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &idx_f, unsafe { argv[0] }) < 0) return jsException();
    let idx_u32: u32 = 0;
    if (std.math.isFinite(idx_f) && idx_f >= 0.0) {
        const truncated = @trunc(idx_f);
        const mod_val = @mod(truncated, 4294967296.0);
        idx_u32 = @as(u32, @intFromFloat(mod_val));
    }
    const idx = @as(usize, idx_u32);
    if (idx < data.files.items.len) {
        return JS_DupValue(ctx, data.files.items[idx]);
    }
    return jsNull();
}

@c fn qjs_filelist_iterator(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_filelist_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*FileListData!, @ptrCast(ptr.?)) };

    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return arr;
    let i: usize = 0;
    while (i < data.files.items.len) : (i += 1) {
        * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(i)), JS_DupValue(ctx, data.files.items[i]));
    }

    const iter_atom = bfGetSymbolIteratorAtom(ctx);
    if (iter_atom == 0) {
        JS_FreeValue(ctx, arr);
        return webidlThrowTypeError(ctx, "Symbol.iterator not found");
    }
    defer JS_FreeAtom(ctx, iter_atom);

    const iter_fn = JS_GetProperty(ctx, arr, iter_atom);
    defer JS_FreeValue(ctx, iter_fn);
    let empty_args: [0]JSValue = [];
    const it = JS_Call(ctx, iter_fn, arr, 0, unsafe { @ptrCast(&empty_args) });
    JS_FreeValue(ctx, arr);
    return it;
}

pub fn cloneBlobOrFileJS(ctx: *JSContext, v: JSValue): JSValue {
    let class_id: u32 = 0;
    let src_ptr: *!? = null;
    if (g_file_class_id != 0) {
        if (p := JS_GetOpaque(v, g_file_class_id)) {
            class_id = g_file_class_id;
            src_ptr = p;
        }
    }
    if (class_id == 0 && g_blob_class_id != 0) {
        if (p := JS_GetOpaque(v, g_blob_class_id)) {
            class_id = g_blob_class_id;
            src_ptr = p;
        }
    }
    if (class_id == 0 || src_ptr == null) return jsUndefined();

    const src = unsafe { @as(*BlobData!, @ptrCast(src_ptr.?)) };
    const alloc = std.heap.c_allocator;
    const bytes_copy = bfAllocDupe(src.bytes) orelse return jsException();
    const mime_copy = bfAllocDupe(src.mime_type) orelse {
        if (bytes_copy.len > 0) unsafe { alloc.free(bytes_copy); }
        return jsException();
    };
    const name_copy = bfAllocDupe(src.name) orelse {
        if (bytes_copy.len > 0) unsafe { alloc.free(bytes_copy); }
        if (mime_copy.len > 0) unsafe { alloc.free(mime_copy); }
        return jsException();
    };
    const rel_copy = bfAllocDupe(src.webkit_relative_path) orelse {
        if (bytes_copy.len > 0) unsafe { alloc.free(bytes_copy); }
        if (mime_copy.len > 0) unsafe { alloc.free(mime_copy); }
        if (name_copy.len > 0) unsafe { alloc.free(name_copy); }
        return jsException();
    };
    const data_opt = bfAllocBlobData(bytes_copy, mime_copy, name_copy, src.last_modified, rel_copy);
    if (data_opt == null) {
        if (bytes_copy.len > 0) unsafe { alloc.free(bytes_copy); }
        if (mime_copy.len > 0) unsafe { alloc.free(mime_copy); }
        if (name_copy.len > 0) unsafe { alloc.free(name_copy); }
        if (rel_copy.len > 0) unsafe { alloc.free(rel_copy); }
        return jsException();
    }
    const out = JS_NewObjectClass(ctx, class_id);
    if (jsIsException(out)) {
        bfFreeBlobData(data_opt.?);
        return out;
    }
    * = JS_SetOpaque(out, data_opt.?);
    return out;
}

pub fn encodeBlobToPayloadJS(ctx: *JSContext, v: JSValue): JSValue {
    const src_ptr = bfGetBlobDataFromAny(v) orelse return jsUndefined();
    const src = src_ptr;
    const obj = JS_NewObject(ctx);
    if (jsIsException(obj)) return jsUndefined();
    const tag_val = jsNewString(ctx, "blob");
    * = unsafe { JS_SetPropertyStr(ctx, obj, "__t", tag_val) };
    const mime_val = jsNewString(ctx, src.mime_type);
    * = unsafe { JS_SetPropertyStr(ctx, obj, "t", mime_val) };
    const arr = JS_NewArray(ctx);
    if (!jsIsException(arr)) {
        let i: usize = 0;
        while (i < src.bytes.len) : (i += 1) {
            * = JS_SetPropertyUint32(ctx, arr, @intCast(i), jsInt(@intCast(src.bytes[i])));
        }
        * = unsafe { JS_SetPropertyStr(ctx, obj, "d", arr) };
    }
    return obj;
}

pub fn createFileListJS(ctx: *JSContext, files: []const JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    // QuickJS opaque FileListData is heap-allocated and released in GC finalizer
    let data = unsafe { alloc.create(FileListData) } catch return jsException();
    unsafe {
        data.* = FileListData {
            files: ManagedVec<JSValue>.init(alloc),
        };
    }
    for (f of files) {
        data.files.push(JS_DupValue(ctx, f)) catch {
            for (item of data.files.items) JS_FreeValue(ctx, item);
            data.files.deinit();
            // QuickJS opaque state released in GC finalizer
        unsafe { alloc.destroy(data); }
            return jsException();
        };
    }
    const obj = JS_NewObjectClass(ctx, g_filelist_class_id);
    if (jsIsException(obj)) {
        for (item of data.files.items) JS_FreeValue(ctx, item);
        data.files.deinit();
        // QuickJS opaque state released in GC finalizer
        unsafe { alloc.destroy(data); }
        return obj;
    }
    * = JS_SetOpaque(obj, data);
    return obj;
}

// ============================================================================
// Registration
// ============================================================================

pub fn registerBlobFileClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // 1. Blob
    if (g_blob_class_id == 0) * = JS_NewClassID(rt, &g_blob_class_id);
    let blob_def = JSClassDef {
        class_name: "Blob",
        finalizer: qjs_blob_finalizer,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_blob_class_id, &blob_def);
    webidlRegisterDescriptor(g_blob_class_id, 0, "Blob");

    const blob_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, blob_proto, "size", qjs_blob_get_size, null);
    webidlDefineGetterSetter(ctx, blob_proto, "type", qjs_blob_get_type, null);
    webidlDefineGetterSetter(ctx, blob_proto, "_bytes", qjs_blob_get_bytes_sync, null);
    webidlDefineMethod(ctx, blob_proto, "slice", qjs_blob_slice, 0);
    webidlDefineMethod(ctx, blob_proto, "text", qjs_blob_text, 0);
    webidlDefineMethod(ctx, blob_proto, "arrayBuffer", qjs_blob_array_buffer, 0);
    webidlDefineMethod(ctx, blob_proto, "bytes", qjs_blob_bytes, 0);
    webidlDefineMethod(ctx, blob_proto, "stream", qjs_blob_stream, 0);
    webidlDefineMethod(ctx, blob_proto, "textStream", qjs_blob_text_stream, 0);
    webidlDefineToStringTag(ctx, blob_proto, "Blob");
    JS_SetClassProto(ctx, g_blob_class_id, JS_DupValue(ctx, blob_proto));

    const blob_ctor = unsafe { JS_NewCFunction2(ctx, qjs_blob_ctor, "Blob", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, blob_ctor, blob_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "Blob", blob_ctor, JS_PROP_C_W_E); }

    // 2. File (inherits Blob.prototype)
    if (g_file_class_id == 0) * = JS_NewClassID(rt, &g_file_class_id);
    let file_def = JSClassDef {
        class_name: "File",
        finalizer: qjs_file_finalizer,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_file_class_id, &file_def);
    webidlRegisterDescriptor(g_file_class_id, g_blob_class_id, "File");

    const file_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, file_proto, blob_proto);
    webidlDefineGetterSetter(ctx, file_proto, "name", qjs_file_get_name, null);
    webidlDefineGetterSetter(ctx, file_proto, "lastModified", qjs_file_get_last_modified, null);
    webidlDefineGetterSetter(ctx, file_proto, "webkitRelativePath", qjs_file_get_webkit_relative_path, null);
    webidlDefineToStringTag(ctx, file_proto, "File");
    JS_SetClassProto(ctx, g_file_class_id, JS_DupValue(ctx, file_proto));

    const file_ctor = unsafe { JS_NewCFunction2(ctx, qjs_file_ctor, "File", 2, JS_CFUNC_constructor, 0) };
    * = JS_SetPrototype(ctx, file_ctor, blob_ctor);
    * = JS_SetConstructor(ctx, file_ctor, file_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "File", file_ctor, JS_PROP_C_W_E); }

    JS_FreeValue(ctx, file_proto);
    JS_FreeValue(ctx, blob_proto);

    // 3. FileList
    if (g_filelist_class_id == 0) * = JS_NewClassID(rt, &g_filelist_class_id);
    let fl_def = JSClassDef {
        class_name: "FileList",
        finalizer: qjs_filelist_finalizer,
        gc_mark: qjs_filelist_gc_mark,
        call_fn: null,
        exotic: unsafe { @ptrCast(&FILELIST_EXOTIC) },
    };
    * = JS_NewClass(rt, g_filelist_class_id, &fl_def);
    webidlRegisterDescriptor(g_filelist_class_id, 0, "FileList");

    const fl_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, fl_proto, "length", qjs_filelist_get_length, null);
    webidlDefineMethod(ctx, fl_proto, "item", qjs_filelist_item, 1);
    const iter_atom = bfGetSymbolIteratorAtom(ctx);
    if (iter_atom != 0) {
        const iter_fn = unsafe { JS_NewCFunction2(ctx, qjs_filelist_iterator, "[Symbol.iterator]", 0, JS_CFUNC_generic, 0) };
        * = JS_DefinePropertyValue(ctx, fl_proto, iter_atom, iter_fn, JS_PROP_C_W_E);
        JS_FreeAtom(ctx, iter_atom);
    }
    webidlDefineToStringTag(ctx, fl_proto, "FileList");
    JS_SetClassProto(ctx, g_filelist_class_id, JS_DupValue(ctx, fl_proto));

    const fl_ctor = unsafe { JS_NewCFunction2(ctx, qjs_filelist_ctor, "FileList", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, fl_ctor, fl_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "FileList", fl_ctor, JS_PROP_C_W_E); }

    JS_FreeValue(ctx, fl_proto);
    webidlDefineMethod(ctx, global_obj, "__capsurf_createFileList", qjs_create_file_list_global, 1);
    registerDataTransferClasses(ctx, rt, global_obj);
}

// ============================================================================
// DataTransferItem, DataTransferItemList, DataTransfer
// ============================================================================

struct DataTransferItemData {
    kind: []u8; // "string" | "file"
    mime: []u8;
    str_val: []u8;
    file_val: JSValue;
}

struct DataTransferData {
    items: ManagedVec<JSValue>;
    drop_effect: []u8;
    effect_allowed: []u8;
    item_list: JSValue;
    files_list: JSValue;
}

fn syncDtFilesList(ctx: *JSContext, d: *DataTransferData) {
    if (d.files_list.tag != JS_TAG_OBJECT) return;
    const fl_ptr = JS_GetOpaque(d.files_list, g_filelist_class_id) orelse return;
    let fld = unsafe { @as(*FileListData, @ptrCast(fl_ptr)) };
    const alloc = std.heap.c_allocator;
    for (f of fld.files.items) JS_FreeValue(ctx, f);
    fld.files.clearRetainingCapacity();
    for (it of d.items.items) {
        if (ip := JS_GetOpaque(it, g_dti_class_id)) {
            const idata = unsafe { @as(*DataTransferItemData, @ptrCast(ip)) };
            if (std.mem.eql(u8, idata.kind, "file")) {
                fld.files.push(JS_DupValue(ctx, idata.file_val)) catch {};
            }
        }
    }
}

struct DataTransferItemListData {
    dt: JSValue;
}

@c fn qjs_create_file_list_global(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.c_allocator;
    let files = ManagedVec<JSValue>.init(alloc);
    defer {
        for (f of files.items) JS_FreeValue(ctx, f);
        files.deinit();
    }
    if (argc >= 1 && unsafe { argv[0].tag == JS_TAG_OBJECT }) {
        const len_v = unsafe { JS_GetPropertyStr(ctx, argv[0], "length") };
        let f_len: f64 = 0.0;
        * = JS_ToFloat64(ctx, &f_len, len_v);
        JS_FreeValue(ctx, len_v);
        const n: i32 = if (f_len > 0.0) @as(i32, @intFromFloat(@min(f_len, 4096.0))) else 0;
        let i: i32 = 0;
        while (i < n) : (i += 1) {
            files.push(JS_GetPropertyUint32(ctx, unsafe { argv[0] }, @as(u32, @intCast(i)))) catch {};
        }
    }
    return createFileListJS(ctx, files.items);
}

fn dtNormalizeFormat(alloc: std.mem.Allocator, fmt: []const u8): []u8 {
    const low = std.ascii.allocLowerString(alloc, fmt) catch return unsafe { alloc.dupe(u8, "") } catch unreachable;
    if (std.mem.eql(u8, low, "text")) {
        unsafe { alloc.free(low); }
        return unsafe { alloc.dupe(u8, "text/plain") } catch unreachable;
    }
    if (std.mem.eql(u8, low, "url")) {
        unsafe { alloc.free(low); }
        return unsafe { alloc.dupe(u8, "text/uri-list") } catch unreachable;
    }
    return low;
}

fn dtJsToSlice(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): []u8 {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) unsafe { return alloc.dupe(u8, "") catch unreachable; }
    defer JS_FreeCString(ctx, ptr);
    const out = unsafe { alloc.alloc(u8, len) } catch return unsafe { alloc.dupe(u8, "") } catch unreachable;
    unsafe { @memcpy(out, ptr.?[0..len]); }
    return out;
}

@c fn qjs_dti_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_dti_class_id)) {
        let d = unsafe { @as(*DataTransferItemData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        unsafe { alloc.free(d.kind); }
        unsafe { alloc.free(d.mime); }
        unsafe { alloc.free(d.str_val); }
        JS_FreeValueRT(rt, d.file_val);
        // QuickJS opaque state released in GC finalizer
        unsafe { alloc.destroy(d); }
    }
}

@c fn qjs_dti_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_dti_class_id)) {
        const d = unsafe { @as(*DataTransferItemData, @ptrCast(ptr)) };
        JS_MarkValue(rt, d.file_val, mark_func);
    }
}

@c fn qjs_dti_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn createDtiJS(ctx: *JSContext, kind: []const u8, mime: []const u8, str_val: []const u8, file_val: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    const obj = JS_NewObjectClass(ctx, g_dti_class_id);
    if (jsIsException(obj)) return obj;
    // QuickJS opaque DataTransferItemData is heap-allocated and released in GC finalizer
    let d = unsafe { alloc.create(DataTransferItemData) } catch return jsException();
    d.* = DataTransferItemData{
        kind: unsafe { alloc.dupe(u8, kind) catch unreachable },
        mime: unsafe { alloc.dupe(u8, mime) catch unreachable },
        str_val: unsafe { alloc.dupe(u8, str_val) catch unreachable },
        file_val: JS_DupValue(ctx, file_val),
    };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(d)) };
    return obj;
}

@c fn qjs_dti_get_kind(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_dti_class_id);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*DataTransferItemData, @ptrCast(ptr.?)) };
    return jsNewString(ctx, d.kind);
}

@c fn qjs_dti_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_dti_class_id);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*DataTransferItemData, @ptrCast(ptr.?)) };
    return jsNewString(ctx, d.mime);
}

@c fn qjs_dti_get_as_file(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_dti_class_id);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*DataTransferItemData, @ptrCast(ptr.?)) };
    if (std.mem.eql(u8, d.kind, "file")) return JS_DupValue(ctx, d.file_val);
    return jsNull();
}

@c fn qjs_dti_get_as_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque(this_val, g_dti_class_id);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*DataTransferItemData, @ptrCast(ptr.?)) };
    if (!std.mem.eql(u8, d.kind, "string")) return jsUndefined();
    const cb = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (!JS_IsFunction(ctx, cb)) return jsUndefined();

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const st_fn = unsafe { JS_GetPropertyStr(ctx, g, "setTimeout") };
    defer JS_FreeValue(ctx, st_fn);
    const str_js = jsNewString(ctx, d.str_val);
    if (JS_IsFunction(ctx, st_fn)) {
        // Queue via setTimeout(function(){ cb(str); }, 0) or direct microtask
        const qmt = unsafe { JS_GetPropertyStr(ctx, g, "queueMicrotask") };
        if (JS_IsFunction(ctx, qmt)) {
            let args: [1]JSValue = [str_js];
            const r = unsafe { JS_Call(ctx, cb, jsUndefined(), 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r);
        } else {
            let args: [1]JSValue = [str_js];
            const r = unsafe { JS_Call(ctx, cb, jsUndefined(), 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, qmt);
    } else {
        let args: [1]JSValue = [str_js];
        const r = unsafe { JS_Call(ctx, cb, jsUndefined(), 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, str_js);
    return jsUndefined();
}

@c fn qjs_dtil_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_dtil_class_id)) {
        let d = unsafe { @as(*DataTransferItemListData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, d.dt);
        // QuickJS opaque state released in GC finalizer
        unsafe { std.heap.c_allocator.destroy(d); }
    }
}

@c fn qjs_dtil_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_dtil_class_id)) {
        const d = unsafe { @as(*DataTransferItemListData, @ptrCast(ptr)) };
        JS_MarkValue(rt, d.dt, mark_func);
    }
}

fn getDtDataFromDtil(ctx: *JSContext, dtil_val: JSValue): (*DataTransferData)? {
    * = ctx;
    const lp = JS_GetOpaque(dtil_val, g_dtil_class_id) orelse return null;
    const ld = unsafe { @as(*DataTransferItemListData, @ptrCast(lp)) };
    const dp = JS_GetOpaque(ld.dt, g_dt_class_id) orelse return null;
    return unsafe { @as(*DataTransferData, @ptrCast(dp)) };
}

@c fn qjs_dtil_get_own_property(ctx: *JSContext, desc: (*JSPropertyDescriptor)?, obj: JSValue, prop: u32): i32 {
    const dtd = getDtDataFromDtil(ctx, obj) orelse return 0;
    let len: usize = 0;
    const cstr = JS_AtomToCStringLen(ctx, &len, prop);
    if (cstr == null) return 0;
    defer JS_FreeCString(ctx, cstr);
    const name = unsafe { cstr.?[0..len] };
    if (name.len == 0) return 0;
    for (ch of name) {
        if (ch < '0' || ch > '9') return 0;
    }
    const idx = std.fmt.parseInt(usize, name, 10) catch return 0;
    if (idx < dtd.items.items.len) {
        if (d := desc) {
            d.flags = JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE;
            d.value = JS_DupValue(ctx, dtd.items.items[idx]);
            d.getter = jsUndefined();
            d.setter = jsUndefined();
        }
        return 1;
    }
    return 0;
}

const DTIL_EXOTIC = JSClassExoticMethods{
    get_own_property: qjs_dtil_get_own_property,
    get_own_property_names: null,
    delete_property: null,
    define_own_property: null,
    has_property: null,
    get_property: null,
    set_property: null,
};

@c fn qjs_dtil_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_dtil_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const dtd = getDtDataFromDtil(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsInt(@as(i32, @intCast(dtd.items.items.len)));
}

@c fn qjs_dtil_add(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let dtd = getDtDataFromDtil(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'add' on 'DataTransferItemList': 1 argument required, but only 0 present.");
    }
    const alloc = std.heap.c_allocator;
    const data_v = unsafe { argv[0] };
    if (argc == 1) {
        if (JS_GetOpaque(data_v, g_file_class_id) == null) {
            return webidlThrowTypeError(ctx, "Failed to execute 'add' on 'DataTransferItemList': parameter 1 is not of type 'File'.");
        }
        const tv = unsafe { JS_GetPropertyStr(ctx, data_v, "type") };
        const mime = dtJsToSlice(ctx, alloc, tv);
        defer unsafe { alloc.free(mime); }
        JS_FreeValue(ctx, tv);
        const item = createDtiJS(ctx, "file", mime, "", data_v);
        if (!jsIsException(item)) {
            dtd.items.push(JS_DupValue(ctx, item)) catch {};
            syncDtFilesList(ctx, dtd);
        }
        return item;
    }
    const raw_type = dtJsToSlice(ctx, alloc, unsafe { argv[1] });
    defer unsafe { alloc.free(raw_type); }
    const norm = dtNormalizeFormat(alloc, raw_type);
    defer unsafe { alloc.free(norm); }
    const str_val = dtJsToSlice(ctx, alloc, data_v);
    defer unsafe { alloc.free(str_val); }

    for (it of dtd.items.items) {
        if (p := JS_GetOpaque(it, g_dti_class_id)) {
            const idata = unsafe { @as(*DataTransferItemData, @ptrCast(p)) };
            if (std.mem.eql(u8, idata.kind, "string") && std.mem.eql(u8, idata.mime, norm)) {
                return webidlThrowDOMException(ctx, "An item already exists for this type.", "NotSupportedError");
            }
        }
    }
    const item = createDtiJS(ctx, "string", norm, str_val, jsNull());
    if (!jsIsException(item)) dtd.items.push(JS_DupValue(ctx, item)) catch {};
    return item;
}

@c fn qjs_dtil_remove(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let dtd = getDtDataFromDtil(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return jsUndefined();
    let f: f64 = 0.0;
    * = JS_ToFloat64(ctx, &f, unsafe { argv[0] });
    const idx: usize = if (std.math.isNan(f) || std.math.isInf(f) || f < 0.0) 0 else @as(usize, @intFromFloat(@trunc(f)));
    if (idx >= dtd.items.items.len) return jsUndefined();
    if (removed := dtd.items.orderedRemove(idx)) {
        JS_FreeValue(ctx, removed);
    }
    syncDtFilesList(ctx, dtd);
    return jsUndefined();
}

@c fn qjs_dtil_clear(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let dtd = getDtDataFromDtil(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    for (it of dtd.items.items) JS_FreeValue(ctx, it);
    dtd.items.clearRetainingCapacity();
    syncDtFilesList(ctx, dtd);
    return jsUndefined();
}

@c fn qjs_dtil_iterator(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const dtd = getDtDataFromDtil(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const arr = JS_NewArray(ctx);
    let i: usize = 0;
    while (i < dtd.items.items.len) : (i += 1) {
        * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(i)), JS_DupValue(ctx, dtd.items.items[i]));
    }
    const sym_atom = bfGetSymbolIteratorAtom(ctx);
    if (sym_atom != 0) {
        const iter_fn = JS_GetProperty(ctx, arr, sym_atom);
        JS_FreeAtom(ctx, sym_atom);
        if (JS_IsFunction(ctx, iter_fn)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const it = unsafe { JS_Call(ctx, iter_fn, arr, 0, @ptrCast(&dummy[0])) };
            JS_FreeValue(ctx, iter_fn);
            JS_FreeValue(ctx, arr);
            return it;
        }
        JS_FreeValue(ctx, iter_fn);
    }
    return arr;
}

@c fn qjs_dt_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_dt_class_id)) {
        let d = unsafe { @as(*DataTransferData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        for (it of d.items.items) JS_FreeValueRT(rt, it);
        d.items.deinit();
        unsafe { alloc.free(d.drop_effect); }
        unsafe { alloc.free(d.effect_allowed); }
        JS_FreeValueRT(rt, d.item_list);
        JS_FreeValueRT(rt, d.files_list);
        // QuickJS opaque state released in GC finalizer
        unsafe { alloc.destroy(d); }
    }
}

@c fn qjs_dt_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_dt_class_id)) {
        const d = unsafe { @as(*DataTransferData, @ptrCast(ptr)) };
        for (it of d.items.items) JS_MarkValue(rt, it, mark_func);
        JS_MarkValue(rt, d.item_list, mark_func);
        JS_MarkValue(rt, d.files_list, mark_func);
    }
}

@c fn qjs_dt_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'DataTransfer': Please use the 'new' operator.");
    }
    const obj = JS_NewObjectClass(ctx, g_dt_class_id);
    if (jsIsException(obj)) return obj;
    const alloc = std.heap.c_allocator;
    // QuickJS opaque DataTransferData is heap-allocated and released in GC finalizer
    let d = unsafe { alloc.create(DataTransferData) } catch return jsException();
    const dtil = JS_NewObjectClass(ctx, g_dtil_class_id);
    if (!jsIsException(dtil)) {
        // QuickJS opaque DataTransferItemListData is heap-allocated and released in GC finalizer
    let ld = unsafe { alloc.create(DataTransferItemListData) } catch return jsException();
        ld.* = DataTransferItemListData{ dt: JS_DupValue(ctx, obj) };
        * = unsafe { JS_SetOpaque(dtil, @ptrCast(ld)) };
    }
    let empty_files: [0]JSValue = [];
    const fl = createFileListJS(ctx, empty_files[0..0]);
    d.* = DataTransferData{
        items: ManagedVec<JSValue>.init(alloc),
        drop_effect: unsafe { alloc.dupe(u8, "none") catch unreachable },
        effect_allowed: unsafe { alloc.dupe(u8, "uninitialized") catch unreachable },
        item_list: dtil,
        files_list: fl,
    };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(d)) };
    return obj;
}

@c fn qjs_dt_get_drop_effect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_dt_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*DataTransferData, @ptrCast(ptr)) };
    return jsNewString(ctx, d.drop_effect);
}

@c fn qjs_dt_set_drop_effect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let d = unsafe { @as(*DataTransferData, @ptrCast(JS_GetOpaque(this_val, g_dt_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    if (argc < 1) return jsUndefined();
    const alloc = std.heap.c_allocator;
    const s = dtJsToSlice(ctx, alloc, unsafe { argv[0] });
    if (std.mem.eql(u8, s, "none") || std.mem.eql(u8, s, "copy") || std.mem.eql(u8, s, "link") || std.mem.eql(u8, s, "move")) {
        unsafe { alloc.free(d.drop_effect); }
        d.drop_effect = s;
    } else {
        unsafe { alloc.free(s); }
    }
    return jsUndefined();
}

@c fn qjs_dt_get_effect_allowed(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_dt_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*DataTransferData, @ptrCast(ptr)) };
    return jsNewString(ctx, d.effect_allowed);
}

@c fn qjs_dt_set_effect_allowed(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let d = unsafe { @as(*DataTransferData, @ptrCast(JS_GetOpaque(this_val, g_dt_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    if (argc < 1) return jsUndefined();
    const alloc = std.heap.c_allocator;
    const s = dtJsToSlice(ctx, alloc, unsafe { argv[0] });
    if (std.mem.eql(u8, s, "none") || std.mem.eql(u8, s, "copy") || std.mem.eql(u8, s, "copyLink") ||
        std.mem.eql(u8, s, "copyMove") || std.mem.eql(u8, s, "link") || std.mem.eql(u8, s, "linkMove") ||
        std.mem.eql(u8, s, "move") || std.mem.eql(u8, s, "all") || std.mem.eql(u8, s, "uninitialized")) {
        unsafe { alloc.free(d.effect_allowed); }
        d.effect_allowed = s;
    } else {
        unsafe { alloc.free(s); }
    }
    return jsUndefined();
}

@c fn qjs_dt_get_items(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_dt_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*DataTransferData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, d.item_list);
}

@c fn qjs_dt_get_files(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_dt_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*DataTransferData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, d.files_list);
}

@c fn qjs_dt_get_types(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_dt_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*DataTransferData, @ptrCast(ptr)) };
    const alloc = std.heap.c_allocator;
    let seen = ManagedVec<[]const u8>.init(alloc);
    const out = JS_NewArray(ctx);
    let idx: u32 = 0;
    let has_files = false;
    for (it of d.items.items) {
        if (ip := JS_GetOpaque(it, g_dti_class_id)) {
            const idata = unsafe { @as(*DataTransferItemData, @ptrCast(ip)) };
            if (std.mem.eql(u8, idata.kind, "file")) {
                has_files = true;
            } else {
                let dup = false;
                for (s of seen.items) {
                    if (std.mem.eql(u8, s, idata.mime)) { dup = true; break; }
                }
                if (!dup) {
                    seen.push(idata.mime) catch {};
                    * = JS_SetPropertyUint32(ctx, out, idx, jsNewString(ctx, idata.mime));
                    idx += 1;
                }
            }
        }
    }
    if (has_files) {
        let dup = false;
        for (s of seen.items) {
            if (std.mem.eql(u8, s, "Files")) { dup = true; break; }
        }
        if (!dup) * = JS_SetPropertyUint32(ctx, out, idx, jsNewString(ctx, "Files"));
    }
    return out;
}

@c fn qjs_dt_set_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let d = unsafe { @as(*DataTransferData, @ptrCast(JS_GetOpaque(this_val, g_dt_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const alloc = std.heap.c_allocator;
    const raw_fmt = if (argc >= 1) dtJsToSlice(ctx, alloc, unsafe { argv[0] }) else (unsafe { alloc.dupe(u8, "") } catch unreachable);
    defer unsafe { alloc.free(raw_fmt); }
    const norm = dtNormalizeFormat(alloc, raw_fmt);
    defer unsafe { alloc.free(norm); }
    const str_val = if (argc >= 2 && !jsIsNull(unsafe { argv[1] }) && !jsIsUndefined(unsafe { argv[1] })) dtJsToSlice(ctx, alloc, unsafe { argv[1] }) else (unsafe { alloc.dupe(u8, "") } catch unreachable);
    defer unsafe { alloc.free(str_val); }

    for (it of d.items.items) {
        if (ip := JS_GetOpaque(it, g_dti_class_id)) {
            let idata = unsafe { @as(*DataTransferItemData, @ptrCast(ip)) };
            if (std.mem.eql(u8, idata.kind, "string") && std.mem.eql(u8, idata.mime, norm)) {
                unsafe { alloc.free(idata.str_val); }
                idata.str_val = unsafe { alloc.dupe(u8, str_val) } catch unreachable;
                return jsUndefined();
            }
        }
    }
    const item = createDtiJS(ctx, "string", norm, str_val, jsNull());
    if (!jsIsException(item)) d.items.push(item) catch {};
    return jsUndefined();
}

@c fn qjs_dt_get_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque(this_val, g_dt_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*DataTransferData, @ptrCast(ptr)) };
    const alloc = std.heap.c_allocator;
    const raw_fmt = if (argc >= 1) dtJsToSlice(ctx, alloc, unsafe { argv[0] }) else (unsafe { alloc.dupe(u8, "") } catch unreachable);
    defer unsafe { alloc.free(raw_fmt); }
    const norm = dtNormalizeFormat(alloc, raw_fmt);
    defer unsafe { alloc.free(norm); }

    for (it of d.items.items) {
        if (ip := JS_GetOpaque(it, g_dti_class_id)) {
            const idata = unsafe { @as(*DataTransferItemData, @ptrCast(ip)) };
            if (std.mem.eql(u8, idata.kind, "string") && std.mem.eql(u8, idata.mime, norm)) {
                return jsNewString(ctx, idata.str_val);
            }
        }
    }
    return jsNewString(ctx, "");
}

@c fn qjs_dt_clear_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let d = unsafe { @as(*DataTransferData, @ptrCast(JS_GetOpaque(this_val, g_dt_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const alloc = std.heap.c_allocator;
    if (argc < 1 || jsIsUndefined(unsafe { argv[0] })) {
        let i: usize = d.items.items.len;
        while (i > 0) {
            i -= 1;
            const it = d.items.items[i];
            if (ip := JS_GetOpaque(it, g_dti_class_id)) {
                const idata = unsafe { @as(*DataTransferItemData, @ptrCast(ip)) };
                if (std.mem.eql(u8, idata.kind, "string")) {
                    if (rem := d.items.orderedRemove(i)) JS_FreeValue(ctx, rem);
                }
            }
        }
        return jsUndefined();
    }
    const raw_fmt = dtJsToSlice(ctx, alloc, unsafe { argv[0] });
    defer unsafe { alloc.free(raw_fmt); }
    const norm = dtNormalizeFormat(alloc, raw_fmt);
    defer unsafe { alloc.free(norm); }
    let i: usize = d.items.items.len;
    while (i > 0) {
        i -= 1;
        const it = d.items.items[i];
        if (ip := JS_GetOpaque(it, g_dti_class_id)) {
            const idata = unsafe { @as(*DataTransferItemData, @ptrCast(ip)) };
            if (std.mem.eql(u8, idata.kind, "string") && std.mem.eql(u8, idata.mime, norm)) {
                if (rem := d.items.orderedRemove(i)) JS_FreeValue(ctx, rem);
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_dt_set_drag_image(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque(this_val, g_dt_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    * = ptr;
    * = argc;
    * = argv;
    return jsUndefined();
}

fn registerDataTransferClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    if (g_dti_class_id == 0) * = JS_NewClassID(rt, &g_dti_class_id);
    let dti_def = JSClassDef{
        class_name: "DataTransferItem",
        finalizer: qjs_dti_finalizer,
        gc_mark: qjs_dti_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_dti_class_id, &dti_def);
    const dti_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, dti_proto, "kind", qjs_dti_get_kind, null);
    webidlDefineGetterSetter(ctx, dti_proto, "type", qjs_dti_get_type, null);
    webidlDefineMethod(ctx, dti_proto, "getAsFile", qjs_dti_get_as_file, 0);
    webidlDefineMethod(ctx, dti_proto, "getAsString", qjs_dti_get_as_string, 1);
    webidlDefineToStringTag(ctx, dti_proto, "DataTransferItem");
    JS_SetClassProto(ctx, g_dti_class_id, JS_DupValue(ctx, dti_proto));
    const dti_ctor = unsafe { JS_NewCFunction2(ctx, qjs_dti_ctor, "DataTransferItem", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, dti_ctor, dti_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "DataTransferItem", dti_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, dti_proto);

    if (g_dtil_class_id == 0) * = JS_NewClassID(rt, &g_dtil_class_id);
    let dtil_def = JSClassDef{
        class_name: "DataTransferItemList",
        finalizer: qjs_dtil_finalizer,
        gc_mark: qjs_dtil_gc_mark,
        call_fn: null,
        exotic: unsafe { @ptrCast(@constCast(&DTIL_EXOTIC)) },
    };
    * = JS_NewClass(rt, g_dtil_class_id, &dtil_def);
    const dtil_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, dtil_proto, "length", qjs_dtil_get_length, null);
    webidlDefineMethod(ctx, dtil_proto, "add", qjs_dtil_add, 1);
    webidlDefineMethod(ctx, dtil_proto, "remove", qjs_dtil_remove, 1);
    webidlDefineMethod(ctx, dtil_proto, "clear", qjs_dtil_clear, 0);
    const iter_atom = bfGetSymbolIteratorAtom(ctx);
    if (iter_atom != 0) {
        const iter_fn = unsafe { JS_NewCFunction2(ctx, qjs_dtil_iterator, "[Symbol.iterator]", 0, JS_CFUNC_generic, 0) };
        * = JS_DefinePropertyValue(ctx, dtil_proto, iter_atom, iter_fn, JS_PROP_C_W_E);
        JS_FreeAtom(ctx, iter_atom);
    }
    webidlDefineToStringTag(ctx, dtil_proto, "DataTransferItemList");
    JS_SetClassProto(ctx, g_dtil_class_id, JS_DupValue(ctx, dtil_proto));
    const dtil_ctor = unsafe { JS_NewCFunction2(ctx, qjs_dtil_ctor, "DataTransferItemList", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, dtil_ctor, dtil_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "DataTransferItemList", dtil_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, dtil_proto);

    if (g_dt_class_id == 0) * = JS_NewClassID(rt, &g_dt_class_id);
    let dt_def = JSClassDef{
        class_name: "DataTransfer",
        finalizer: qjs_dt_finalizer,
        gc_mark: qjs_dt_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_dt_class_id, &dt_def);
    const dt_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, dt_proto, "dropEffect", qjs_dt_get_drop_effect, qjs_dt_set_drop_effect);
    webidlDefineGetterSetter(ctx, dt_proto, "effectAllowed", qjs_dt_get_effect_allowed, qjs_dt_set_effect_allowed);
    webidlDefineGetterSetter(ctx, dt_proto, "items", qjs_dt_get_items, null);
    webidlDefineGetterSetter(ctx, dt_proto, "files", qjs_dt_get_files, null);
    webidlDefineGetterSetter(ctx, dt_proto, "types", qjs_dt_get_types, null);
    webidlDefineMethod(ctx, dt_proto, "setData", qjs_dt_set_data, 2);
    webidlDefineMethod(ctx, dt_proto, "getData", qjs_dt_get_data, 1);
    webidlDefineMethod(ctx, dt_proto, "clearData", qjs_dt_clear_data, 0);
    webidlDefineMethod(ctx, dt_proto, "setDragImage", qjs_dt_set_drag_image, 3);
    webidlDefineToStringTag(ctx, dt_proto, "DataTransfer");
    JS_SetClassProto(ctx, g_dt_class_id, JS_DupValue(ctx, dt_proto));
    const dt_ctor = unsafe { JS_NewCFunction2(ctx, qjs_dt_ctor, "DataTransfer", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, dt_ctor, dt_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "DataTransfer", dt_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, dt_proto);
}
