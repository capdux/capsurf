// src/js/impl/compression_impl.cp
// Web Compression Streams API: CompressionStream & DecompressionStream
// Uses zlib (via cap:pack NativeZlib) for gzip/deflate/deflate-raw and cap:pack brotli for brotli.

import {
    JSContext,
    JSRuntime,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_SetClassProto,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_IsFunction,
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
    JS_GetArrayBuffer,
    JS_GetTypedArrayBuffer,
    JS_NewUint8ArrayCopy,
    JS_PROP_C_W_E,
    jsUndefined,
    jsException,
    jsIsUndefined,
    jsIsException,
} from "../qjs_engine.cp";

import {
    webidlThrowTypeError,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

import {
    z_stream_s,
    NativeZlib,
    zlibVersion,
    brotliCompress,
    brotliDecompress,
} from "cap:pack";

@c {
    "quickjs.h",
    fn JS_GetOpaque2(ctx: *JSContext, obj: JSValue, class_id: u32): *!?;
    fn JS_IsDataView(val: JSValue): bool;
    fn JS_IsArrayBuffer(obj: JSValue): bool;
    fn JS_IsImmutableArrayBuffer(obj: JSValue): i32;
}

const COMP_FMT_DEFLATE: u8 = 0;
const COMP_FMT_DEFLATE_RAW: u8 = 1;
const COMP_FMT_GZIP: u8 = 2;
const COMP_FMT_BROTLI: u8 = 3;

const Z_NO_FLUSH: i32 = 0;
const Z_FINISH: i32 = 4;
const Z_OK: i32 = 0;
const Z_STREAM_END: i32 = 1;
const Z_NEED_DICT: i32 = 2;
const Z_BUF_ERROR: i32 = -5;
const Z_DEFAULT_COMPRESSION: i32 = -1;
const Z_DEFLATED: i32 = 8;
const Z_DEFAULT_STRATEGY: i32 = 0;

pub let g_compression_stream_class_id: u32 = 0;
pub let g_decompression_stream_class_id: u32 = 0;

struct CompressionStreamData {
    format: u8;
    strm_init: bool;
    strm: z_stream_s;
    buf: [*]u8!?;
    buf_len: usize;
    buf_cap: usize;
    readable_val: JSValue;
    writable_val: JSValue;
}

struct DecompressionStreamData {
    format: u8;
    strm_init: bool;
    finished: bool;
    strm: z_stream_s;
    buf: [*]u8!?;
    buf_len: usize;
    buf_cap: usize;
    readable_val: JSValue;
    writable_val: JSValue;
}

fn compParseFormat(ctx: *JSContext, val: JSValue): u8? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    if (std.mem.eql(u8, s, "deflate")) return COMP_FMT_DEFLATE;
    if (std.mem.eql(u8, s, "deflate-raw")) return COMP_FMT_DEFLATE_RAW;
    if (std.mem.eql(u8, s, "gzip")) return COMP_FMT_GZIP;
    if (std.mem.eql(u8, s, "brotli")) return COMP_FMT_BROTLI;
    * = webidlThrowTypeError(ctx, "Unsupported compression format");
    return null;
}

fn compWindowBits(fmt: u8): i32 {
    if (fmt == COMP_FMT_DEFLATE) return 15;
    if (fmt == COMP_FMT_DEFLATE_RAW) return -15;
    return 31; // gzip: 15 + 16
}

fn compAppendBuf(buf_ptr: *([*]u8!?), buf_len: *usize, buf_cap: *usize, data: []const u8): bool {
    if (data.len == 0) return true;
    const alloc = std.heap.c_allocator;
    if (buf_len.* + data.len > buf_cap.*) {
        let next_cap: usize = if (buf_cap.* < 1024) @as(usize, 1024) else buf_cap.*;
        while (next_cap < buf_len.* + data.len) {
            next_cap = next_cap * 2;
        }
        const new_slice = alloc.alloc(u8, next_cap) catch return false;
        if (old_p := buf_ptr.*) {
            if (buf_len.* > 0) {
                unsafe { @memcpy(new_slice[0..buf_len.*], old_p[0..buf_len.*]); }
            }
            alloc.free(unsafe { old_p[0..buf_cap.*] });
        }
        buf_ptr.* = new_slice.ptr;
        buf_cap.* = next_cap;
    }
    if (p := buf_ptr.*) {
        unsafe { @memcpy(p[buf_len.* .. buf_len.* + data.len], data); }
        buf_len.* += data.len;
        return true;
    }
    return false;
}

fn compExtractBufferSource(ctx: *JSContext, chunk: JSValue, out_need_free: *bool): ([]u8)? {
    out_need_free.* = false;
    const alloc = std.heap.c_allocator;

    // 1. ArrayBuffer (exclude SharedArrayBuffer: JS_IsArrayBuffer is false for SharedArrayBuffer)
    if (JS_IsArrayBuffer(chunk)) {
        let ab_len: usize = 0;
        if (ab_ptr := JS_GetArrayBuffer(ctx, &ab_len, chunk)) {
            if (ab_len == 0) return alloc.alloc(u8, 0) catch null;
            const copy = alloc.alloc(u8, ab_len) catch return null;
            @memcpy(copy, unsafe { ab_ptr[0..ab_len] });
            out_need_free.* = true;
            return copy;
        }
        return null; // detached ArrayBuffer -> JS_GetArrayBuffer already threw TypeError
    }

    // 2. TypedArray
    let off: usize = 0;
    let blen: usize = 0;
    let bpe: usize = 0;
    const view_ab = JS_GetTypedArrayBuffer(ctx, chunk, &off, &blen, &bpe);
    if (!jsIsException(view_ab)) {
        defer JS_FreeValue(ctx, view_ab);
        if (!JS_IsArrayBuffer(view_ab)) {
            * = webidlThrowTypeError(ctx, "SharedArrayBuffer-backed views are not supported");
            return null;
        }
        let full_len: usize = 0;
        if (full_ptr := JS_GetArrayBuffer(ctx, &full_len, view_ab)) {
            if (blen == 0) return alloc.alloc(u8, 0) catch null;
            if (off + blen <= full_len) {
                const copy = alloc.alloc(u8, blen) catch return null;
                @memcpy(copy, unsafe { full_ptr[off .. off + blen] });
                out_need_free.* = true;
                return copy;
            }
        }
        return null;
    } else {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
    }

    // 3. DataView
    if (JS_IsDataView(chunk)) {
        const buf_prop = unsafe { JS_GetPropertyStr(ctx, chunk, "buffer") };
        defer JS_FreeValue(ctx, buf_prop);
        if (!JS_IsArrayBuffer(buf_prop)) {
            * = webidlThrowTypeError(ctx, "SharedArrayBuffer-backed DataView is not supported");
            return null;
        }
        const off_prop = unsafe { JS_GetPropertyStr(ctx, chunk, "byteOffset") };
        defer JS_FreeValue(ctx, off_prop);
        const len_prop = unsafe { JS_GetPropertyStr(ctx, chunk, "byteLength") };
        defer JS_FreeValue(ctx, len_prop);
        let boff: f64 = 0.0;
        let blen2: f64 = 0.0;
        * = unsafe { JS_ToFloat64(ctx, &boff, off_prop) };
        * = unsafe { JS_ToFloat64(ctx, &blen2, len_prop) };
        let full_len: usize = 0;
        if (full_ptr := JS_GetArrayBuffer(ctx, &full_len, buf_prop)) {
            const uoff = if (boff >= 0.0) @as(usize, @intFromFloat(boff)) else @as(usize, 0);
            const ulen = if (blen2 >= 0.0) @as(usize, @intFromFloat(blen2)) else @as(usize, 0);
            if (ulen == 0) return alloc.alloc(u8, 0) catch null;
            if (uoff + ulen <= full_len) {
                const copy = alloc.alloc(u8, ulen) catch return null;
                @memcpy(copy, unsafe { full_ptr[uoff .. uoff + ulen] });
                out_need_free.* = true;
                return copy;
            }
        }
        return null;
    }

    * = webidlThrowTypeError(ctx, "Chunk must be a BufferSource");
    return null;
}

fn compEnqueueBytes(ctx: *JSContext, ctrl: JSValue, bytes: []const u8) {
    if (bytes.len == 0) return;
    const eq_fn = unsafe { JS_GetPropertyStr(ctx, ctrl, "enqueue") };
    defer JS_FreeValue(ctx, eq_fn);
    if (!JS_IsFunction(ctx, eq_fn)) return;
    const u8arr = unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(bytes.ptr), bytes.len) };
    let args: [1]JSValue = [u8arr];
    const r = unsafe { JS_Call(ctx, eq_fn, ctrl, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, u8arr);
}

fn compCreateTransformStream(ctx: *JSContext, transformer: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    const ts_ctor = unsafe { JS_GetPropertyStr(ctx, g, "TransformStream") };
    JS_FreeValue(ctx, g);
    if (jsIsUndefined(ts_ctor)) {
        JS_FreeValue(ctx, ts_ctor);
        return webidlThrowTypeError(ctx, "TransformStream is not available");
    }
    let args: [1]JSValue = [transformer];
    const ts = JS_CallConstructor(ctx, ts_ctor, 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, ts_ctor);
    return ts;
}

// ---------------------------------------------------------------------------
// CompressionStream
// ---------------------------------------------------------------------------

@c fn qjs_cs_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_compression_stream_class_id)) {
        let data = unsafe { @as(*CompressionStreamData, @ptrCast(ptr)) };
        if (data.strm_init) {
            * = NativeZlib.deflateEnd(&data.strm);
            data.strm_init = false;
        }
        if (p := data.buf) {
            std.heap.c_allocator.free(unsafe { p[0..data.buf_cap] });
            data.buf = null;
        }
        JS_FreeValueRT(rt, data.readable_val);
        JS_FreeValueRT(rt, data.writable_val);
        std.heap.c_allocator.destroy(data);
    }
}

@c fn qjs_cs_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_compression_stream_class_id)) {
        const data = unsafe { @as(*CompressionStreamData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.readable_val, mark_func);
        JS_MarkValue(rt, data.writable_val, mark_func);
    }
}

@c fn qjs_cs_transform(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]const JSValue!,
): JSValue {
    * = this_val; * = magic;
    if (argc < 2) return jsUndefined();
    const cs_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(cs_obj, g_compression_stream_class_id);
    if (ptr == null) return jsUndefined();
    let data = unsafe { @as(*CompressionStreamData, @ptrCast(ptr.?)) };

    let need_free = false;
    const chunk_opt = compExtractBufferSource(ctx, unsafe { argv[0] }, &need_free);
    if (chunk_opt == null) return jsException();
    const input = chunk_opt.?;
    defer if (need_free) std.heap.c_allocator.free(input);

    const ctrl = unsafe { argv[1] };

    if (data.format == COMP_FMT_BROTLI) {
        if (!compAppendBuf(&data.buf, &data.buf_len, &data.buf_cap, input)) {
            return webidlThrowTypeError(ctx, "Out of memory");
        }
        return jsUndefined();
    }

    if (input.len == 0) return jsUndefined();

    data.strm.next_in = unsafe { @ptrCast(input.ptr) };
    data.strm.avail_in = @as(u32, @intCast(input.len));

    let out_buf: [16384]u8 = undefined;
    while (true) {
        data.strm.next_out = unsafe { @ptrCast(&out_buf[0]) };
        data.strm.avail_out = 16384;
        const ret = NativeZlib.deflate(&data.strm, Z_NO_FLUSH);
        if (ret < 0 && ret != Z_BUF_ERROR) {
            return webidlThrowTypeError(ctx, "Compression failed");
        }
        const produced: usize = @as(usize, 16384 - data.strm.avail_out);
        if (produced > 0) {
            compEnqueueBytes(ctx, ctrl, out_buf[0..produced]);
        }
        if (data.strm.avail_in == 0 && data.strm.avail_out > 0) break;
    }
    return jsUndefined();
}

@c fn qjs_cs_flush(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]const JSValue!,
): JSValue {
    * = this_val; * = magic;
    if (argc < 1) return jsUndefined();
    const cs_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(cs_obj, g_compression_stream_class_id);
    if (ptr == null) return jsUndefined();
    let data = unsafe { @as(*CompressionStreamData, @ptrCast(ptr.?)) };
    const ctrl = unsafe { argv[0] };

    if (data.format == COMP_FMT_BROTLI) {
        let src: []const u8 = "";
        if (p := data.buf) {
            src = unsafe { p[0..data.buf_len] };
        }
        const compressed = brotliCompress(std.heap.c_allocator, src) catch {
            return webidlThrowTypeError(ctx, "Brotli compression failed");
        };
        defer std.heap.c_allocator.free(compressed);
        compEnqueueBytes(ctx, ctrl, compressed);
        return jsUndefined();
    }

    let dummy_in: u8 = 0;
    data.strm.next_in = unsafe { @ptrCast(&dummy_in) };
    data.strm.avail_in = 0;

    let out_buf: [16384]u8 = undefined;
    while (true) {
        data.strm.next_out = unsafe { @ptrCast(&out_buf[0]) };
        data.strm.avail_out = 16384;
        const ret = NativeZlib.deflate(&data.strm, Z_FINISH);
        if (ret < 0 && ret != Z_BUF_ERROR) {
            return webidlThrowTypeError(ctx, "Compression flush failed");
        }
        const produced: usize = @as(usize, 16384 - data.strm.avail_out);
        if (produced > 0) {
            compEnqueueBytes(ctx, ctrl, out_buf[0..produced]);
        }
        if (ret == Z_STREAM_END) break;
        if (produced == 0 && ret == Z_BUF_ERROR) break;
    }
    return jsUndefined();
}

@c fn qjs_cs_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to construct 'CompressionStream': 1 argument required, but only 0 present.");
    }
    const fmt_opt = compParseFormat(ctx, unsafe { argv[0] });
    if (fmt_opt == null) return jsException();
    const fmt = fmt_opt.?;

    const alloc = std.heap.c_allocator;
    let data = alloc.create(CompressionStreamData) catch return webidlThrowTypeError(ctx, "Out of memory");
    data.* = CompressionStreamData{
        format: fmt,
        strm_init: false,
        strm: std.mem.zeroes(z_stream_s),
        buf: null,
        buf_len: 0,
        buf_cap: 0,
        readable_val: jsUndefined(),
        writable_val: jsUndefined(),
    };

    if (fmt != COMP_FMT_BROTLI) {
        const wbits = compWindowBits(fmt);
        const ver = zlibVersion();
        const ret = NativeZlib.deflateInit2_(
            &data.strm,
            Z_DEFAULT_COMPRESSION,
            Z_DEFLATED,
            wbits,
            8,
            Z_DEFAULT_STRATEGY,
            ver,
            @as(i32, @intCast(@sizeOf(z_stream_s))),
        );
        if (ret != Z_OK) {
            alloc.destroy(data);
            return webidlThrowTypeError(ctx, "Failed to initialize CompressionStream");
        }
        data.strm_init = true;
    }

    const obj = JS_NewObjectClass(ctx, g_compression_stream_class_id);
    if (jsIsException(obj)) {
        if (data.strm_init) * = NativeZlib.deflateEnd(&data.strm);
        alloc.destroy(data);
        return obj;
    }
    * = JS_SetOpaque(obj, data);

    let fdata: [1]JSValue = [obj];
    const tf_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_cs_transform, "transform", 2, 0, 1, @ptrCast(&fdata[0])) };
    const fl_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_cs_flush, "flush", 1, 0, 1, @ptrCast(&fdata[0])) };
    const transformer = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, transformer, "transform", tf_fn); }
    unsafe { * = JS_SetPropertyStr(ctx, transformer, "flush", fl_fn); }

    const ts = compCreateTransformStream(ctx, transformer);
    JS_FreeValue(ctx, transformer);
    if (jsIsException(ts)) {
        JS_FreeValue(ctx, obj);
        return ts;
    }
    data.readable_val = unsafe { JS_GetPropertyStr(ctx, ts, "readable") };
    data.writable_val = unsafe { JS_GetPropertyStr(ctx, ts, "writable") };
    JS_FreeValue(ctx, ts);
    return obj;
}

@c fn qjs_cs_get_readable(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque2(ctx, this_val, g_compression_stream_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*CompressionStreamData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.readable_val);
}

@c fn qjs_cs_get_writable(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque2(ctx, this_val, g_compression_stream_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*CompressionStreamData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.writable_val);
}

// ---------------------------------------------------------------------------
// DecompressionStream
// ---------------------------------------------------------------------------

@c fn qjs_ds_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_decompression_stream_class_id)) {
        let data = unsafe { @as(*DecompressionStreamData, @ptrCast(ptr)) };
        if (data.strm_init) {
            * = NativeZlib.inflateEnd(&data.strm);
            data.strm_init = false;
        }
        if (p := data.buf) {
            std.heap.c_allocator.free(unsafe { p[0..data.buf_cap] });
            data.buf = null;
        }
        JS_FreeValueRT(rt, data.readable_val);
        JS_FreeValueRT(rt, data.writable_val);
        std.heap.c_allocator.destroy(data);
    }
}

@c fn qjs_ds_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_decompression_stream_class_id)) {
        const data = unsafe { @as(*DecompressionStreamData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.readable_val, mark_func);
        JS_MarkValue(rt, data.writable_val, mark_func);
    }
}

@c fn qjs_ds_transform(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]const JSValue!,
): JSValue {
    * = this_val; * = magic;
    if (argc < 2) return jsUndefined();
    const ds_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(ds_obj, g_decompression_stream_class_id);
    if (ptr == null) return jsUndefined();
    let data = unsafe { @as(*DecompressionStreamData, @ptrCast(ptr.?)) };

    let need_free = false;
    const chunk_opt = compExtractBufferSource(ctx, unsafe { argv[0] }, &need_free);
    if (chunk_opt == null) return jsException();
    const input = chunk_opt.?;
    defer if (need_free) std.heap.c_allocator.free(input);

    const ctrl = unsafe { argv[1] };

    if (data.format == COMP_FMT_BROTLI) {
        if (data.finished) {
            if (input.len > 0) {
                return webidlThrowTypeError(ctx, "Junk found after end of compressed data");
            }
            return jsUndefined();
        }
        if (!compAppendBuf(&data.buf, &data.buf_len, &data.buf_cap, input)) {
            return webidlThrowTypeError(ctx, "Out of memory");
        }
        let src: []const u8 = "";
        if (p := data.buf) {
            src = unsafe { p[0..data.buf_len] };
        }
        if (src.len > 0) {
            if (decompressed := brotliDecompress(std.heap.c_allocator, src) catch null) {
                defer std.heap.c_allocator.free(decompressed);
                compEnqueueBytes(ctx, ctrl, decompressed);
                data.finished = true;
                let has_trailing = false;
                if (src.len > 1) {
                    if (prev_dec := brotliDecompress(std.heap.c_allocator, src[0 .. src.len - 1]) catch null) {
                        std.heap.c_allocator.free(prev_dec);
                        has_trailing = true;
                    }
                }
                data.buf_len = 0;
                if (has_trailing) {
                    return webidlThrowTypeError(ctx, "Junk found after end of compressed data");
                }
            }
        }
        return jsUndefined();
    }

    if (input.len == 0) return jsUndefined();

    if (data.finished) {
        return webidlThrowTypeError(ctx, "Junk found after end of compressed data");
    }

    data.strm.next_in = unsafe { @ptrCast(input.ptr) };
    data.strm.avail_in = @as(u32, @intCast(input.len));

    let out_buf: [16384]u8 = undefined;
    while (true) {
        data.strm.next_out = unsafe { @ptrCast(&out_buf[0]) };
        data.strm.avail_out = 16384;
        const ret = NativeZlib.inflate(&data.strm, Z_NO_FLUSH);
        const produced: usize = @as(usize, 16384 - data.strm.avail_out);
        if (produced > 0) {
            compEnqueueBytes(ctx, ctrl, out_buf[0..produced]);
        }
        if (ret == Z_STREAM_END) {
            data.finished = true;
            if (data.strm.avail_in > 0) {
                return webidlThrowTypeError(ctx, "Junk found after end of compressed data");
            }
            break;
        }
        if (ret == Z_NEED_DICT || (ret < 0 && ret != Z_BUF_ERROR)) {
            return webidlThrowTypeError(ctx, "Decompression failed: invalid compressed data");
        }
        if (data.strm.avail_in == 0 && data.strm.avail_out > 0) break;
    }
    return jsUndefined();
}

@c fn qjs_ds_flush(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]const JSValue!,
): JSValue {
    * = this_val; * = magic;
    if (argc < 1) return jsUndefined();
    const ds_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(ds_obj, g_decompression_stream_class_id);
    if (ptr == null) return jsUndefined();
    let data = unsafe { @as(*DecompressionStreamData, @ptrCast(ptr.?)) };
    const ctrl = unsafe { argv[0] };

    if (data.format == COMP_FMT_BROTLI) {
        if (data.finished) return jsUndefined();
        let src: []const u8 = "";
        if (p := data.buf) {
            src = unsafe { p[0..data.buf_len] };
        }
        const decompressed = brotliDecompress(std.heap.c_allocator, src) catch {
            return webidlThrowTypeError(ctx, "Brotli decompression failed");
        };
        defer std.heap.c_allocator.free(decompressed);
        compEnqueueBytes(ctx, ctrl, decompressed);
        data.finished = true;
        return jsUndefined();
    }

    if (data.finished) return jsUndefined();

    let dummy_in: u8 = 0;
    data.strm.next_in = unsafe { @ptrCast(&dummy_in) };
    data.strm.avail_in = 0;

    let out_buf: [16384]u8 = undefined;
    while (true) {
        data.strm.next_out = unsafe { @ptrCast(&out_buf[0]) };
        data.strm.avail_out = 16384;
        const ret = NativeZlib.inflate(&data.strm, Z_FINISH);
        const produced: usize = @as(usize, 16384 - data.strm.avail_out);
        if (produced > 0) {
            compEnqueueBytes(ctx, ctrl, out_buf[0..produced]);
        }
        if (ret == Z_STREAM_END) {
            data.finished = true;
            return jsUndefined();
        }
        if (ret == Z_NEED_DICT || ret < 0) {
            return webidlThrowTypeError(ctx, "Incomplete or corrupt compressed data");
        }
        if (produced == 0) {
            return webidlThrowTypeError(ctx, "Incomplete compressed data");
        }
    }
}

@c fn qjs_ds_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to construct 'DecompressionStream': 1 argument required, but only 0 present.");
    }
    const fmt_opt = compParseFormat(ctx, unsafe { argv[0] });
    if (fmt_opt == null) return jsException();
    const fmt = fmt_opt.?;

    const alloc = std.heap.c_allocator;
    let data = alloc.create(DecompressionStreamData) catch return webidlThrowTypeError(ctx, "Out of memory");
    data.* = DecompressionStreamData{
        format: fmt,
        strm_init: false,
        finished: false,
        strm: std.mem.zeroes(z_stream_s),
        buf: null,
        buf_len: 0,
        buf_cap: 0,
        readable_val: jsUndefined(),
        writable_val: jsUndefined(),
    };

    if (fmt != COMP_FMT_BROTLI) {
        const wbits = compWindowBits(fmt);
        const ver = zlibVersion();
        const ret = NativeZlib.inflateInit2_(
            &data.strm,
            wbits,
            ver,
            @as(i32, @intCast(@sizeOf(z_stream_s))),
        );
        if (ret != Z_OK) {
            alloc.destroy(data);
            return webidlThrowTypeError(ctx, "Failed to initialize DecompressionStream");
        }
        data.strm_init = true;
    }

    const obj = JS_NewObjectClass(ctx, g_decompression_stream_class_id);
    if (jsIsException(obj)) {
        if (data.strm_init) * = NativeZlib.inflateEnd(&data.strm);
        alloc.destroy(data);
        return obj;
    }
    * = JS_SetOpaque(obj, data);

    let fdata: [1]JSValue = [obj];
    const tf_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_ds_transform, "transform", 2, 0, 1, @ptrCast(&fdata[0])) };
    const fl_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_ds_flush, "flush", 1, 0, 1, @ptrCast(&fdata[0])) };
    const transformer = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, transformer, "transform", tf_fn); }
    unsafe { * = JS_SetPropertyStr(ctx, transformer, "flush", fl_fn); }

    const ts = compCreateTransformStream(ctx, transformer);
    JS_FreeValue(ctx, transformer);
    if (jsIsException(ts)) {
        JS_FreeValue(ctx, obj);
        return ts;
    }
    data.readable_val = unsafe { JS_GetPropertyStr(ctx, ts, "readable") };
    data.writable_val = unsafe { JS_GetPropertyStr(ctx, ts, "writable") };
    JS_FreeValue(ctx, ts);
    return obj;
}

@c fn qjs_ds_get_readable(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque2(ctx, this_val, g_decompression_stream_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*DecompressionStreamData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.readable_val);
}

@c fn qjs_ds_get_writable(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque2(ctx, this_val, g_decompression_stream_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*DecompressionStreamData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.writable_val);
}

// ---------------------------------------------------------------------------
// Registration
// ---------------------------------------------------------------------------

pub fn registerCompressionClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // CompressionStream
    let cs_def = JSClassDef{
        class_name: "CompressionStream",
        finalizer: qjs_cs_finalizer,
        gc_mark: qjs_cs_gc_mark,
        call_fn: null,
        exotic: null,
    };
    if (g_compression_stream_class_id == 0) {
        * = JS_NewClassID(rt, &g_compression_stream_class_id);
    }
    * = JS_NewClass(rt, g_compression_stream_class_id, &cs_def);
    const cs_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, cs_proto, "readable", qjs_cs_get_readable, null);
    webidlDefineGetterSetter(ctx, cs_proto, "writable", qjs_cs_get_writable, null);
    webidlDefineToStringTag(ctx, cs_proto, "CompressionStream");
    JS_SetClassProto(ctx, g_compression_stream_class_id, JS_DupValue(ctx, cs_proto));
    const cs_ctor = JS_NewCFunction2(ctx, qjs_cs_ctor, "CompressionStream", 1, JS_CFUNC_constructor, 0);
    JS_SetConstructor(ctx, cs_ctor, cs_proto);
    JS_FreeValue(ctx, cs_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CompressionStream", cs_ctor, JS_PROP_C_W_E); }

    // DecompressionStream
    let ds_def = JSClassDef{
        class_name: "DecompressionStream",
        finalizer: qjs_ds_finalizer,
        gc_mark: qjs_ds_gc_mark,
        call_fn: null,
        exotic: null,
    };
    if (g_decompression_stream_class_id == 0) {
        * = JS_NewClassID(rt, &g_decompression_stream_class_id);
    }
    * = JS_NewClass(rt, g_decompression_stream_class_id, &ds_def);
    const ds_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, ds_proto, "readable", qjs_ds_get_readable, null);
    webidlDefineGetterSetter(ctx, ds_proto, "writable", qjs_ds_get_writable, null);
    webidlDefineToStringTag(ctx, ds_proto, "DecompressionStream");
    JS_SetClassProto(ctx, g_decompression_stream_class_id, JS_DupValue(ctx, ds_proto));
    const ds_ctor = JS_NewCFunction2(ctx, qjs_ds_ctor, "DecompressionStream", 1, JS_CFUNC_constructor, 0);
    JS_SetConstructor(ctx, ds_ctor, ds_proto);
    JS_FreeValue(ctx, ds_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "DecompressionStream", ds_ctor, JS_PROP_C_W_E); }
}
