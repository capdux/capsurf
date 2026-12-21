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
import { OwnedBytes, ManagedVec } from "cap:col";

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
        // Low-level C-backed growable buffer owned by QuickJS opaque CompressionStreamData/DecompressionStreamData.
        const new_slice = unsafe { alloc.alloc(u8, next_cap) } catch return false;
        if (old_p := buf_ptr.*) {
            if (buf_len.* > 0) {
                unsafe { @memcpy(new_slice[0..buf_len.*], old_p[0..buf_len.*]); }
            }
            unsafe { alloc.free(old_p[0..buf_cap.*]); }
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
            if (ab_len == 0) return unsafe { alloc.alloc(u8, 0) } catch null;
            const copy = unsafe { alloc.alloc(u8, ab_len) } catch return null;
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
            if (blen == 0) return unsafe { alloc.alloc(u8, 0) } catch null;
            if (off + blen <= full_len) {
                const copy = unsafe { alloc.alloc(u8, blen) } catch return null;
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
            if (ulen == 0) return unsafe { alloc.alloc(u8, 0) } catch null;
            if (uoff + ulen <= full_len) {
                const copy = unsafe { alloc.alloc(u8, ulen) } catch return null;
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
        // QuickJS GC finalizer releases opaque CompressionStreamData and its buffer.
        if (p := data.buf) {
            unsafe { std.heap.c_allocator.free(p[0..data.buf_cap]); }
            data.buf = null;
        }
        JS_FreeValueRT(rt, data.readable_val);
        JS_FreeValueRT(rt, data.writable_val);
        unsafe { std.heap.c_allocator.destroy(data); }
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
    defer if (need_free) unsafe { std.heap.c_allocator.free(input); }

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

const COMP_BR_CODE_LEN_ORDER: [18]u8 = [
    1, 2, 3, 4, 0, 5, 17, 6, 16, 7, 8, 9, 10, 11, 12, 13, 14, 15,
];

const COMP_BR_INSERT_OFFSET: [24]u32 = [
    0, 1, 2, 3, 4, 5, 6, 8, 10, 14, 18, 26,
    34, 50, 66, 98, 130, 194, 322, 578, 1090, 2114, 6210, 22594,
];

const COMP_BR_INSERT_NBITS: [24]u6 = [
    0, 0, 0, 0, 0, 0, 1, 1, 2, 2, 3, 3,
    4, 4, 5, 5, 6, 7, 8, 9, 10, 12, 14, 24,
];

const COMP_BR_COPY_OFFSET: [24]u32 = [
    2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 14, 18,
    22, 30, 38, 54, 70, 102, 134, 198, 326, 582, 1094, 2118,
];

const COMP_BR_COPY_NBITS: [24]u6 = [
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 2, 2,
    3, 3, 4, 4, 5, 5, 6, 7, 8, 9, 10, 24,
];

struct CompBrBitWriter {
    buf: OwnedBytes;
    cur_byte: u8;
    bit_pos: u4;
    oom: bool;

    fn writeBit(*_, bit: u32) {
        if (_.oom) return;
        if ((bit & 1) != 0) {
            _.cur_byte |= (@as(u8, 1) << @as(u3, @intCast(_.bit_pos)));
        }
        if (_.bit_pos == 7) {
            _.buf.appendByte(_.cur_byte) catch { _.oom = true; return; };
            _.cur_byte = 0;
            _.bit_pos = 0;
        } else {
            _.bit_pos += 1;
        }
    }

    fn writeBits(*_, val: u32, n: u6) {
        if (_.oom || n == 0) return;
        let i: u6 = 0;
        while (i < n) : (i += 1) {
            _.writeBit((val >> @as(u5, @intCast(i))) & 1);
        }
    }

    fn flush(*_) {
        if (_.oom) return;
        if (_.bit_pos != 0) {
            _.buf.appendByte(_.cur_byte) catch { _.oom = true; return; };
            _.cur_byte = 0;
            _.bit_pos = 0;
        }
    }
}

struct CompBrCmd {
    lit_start: u32;
    lit_len: u32;
    copy_len: u32;
    dist: u32;
}

struct CompBrHuffNode {
    freq: u64;
    parent: i16;
}

fn compBrEncodeInsLen(ins_len: u32, code_out: *u8, nbits_out: *u6, extra_out: *u32) {
    let i: usize = 0;
    while (i < 24) : (i += 1) {
        const base = COMP_BR_INSERT_OFFSET[i];
        const nb = COMP_BR_INSERT_NBITS[i];
        const span: u32 = if (nb == 24) 0xFFFFFF else ((@as(u32, 1) << @as(u5, @intCast(nb))) - 1);
        if (ins_len <= base + span) {
            code_out.* = @as(u8, @intCast(i));
            nbits_out.* = nb;
            extra_out.* = ins_len - base;
            return;
        }
    }
    code_out.* = 23;
    nbits_out.* = 24;
    extra_out.* = ins_len - COMP_BR_INSERT_OFFSET[23];
}

fn compBrEncodeCopyLen(copy_len: u32, code_out: *u8, nbits_out: *u6, extra_out: *u32) {
    if (copy_len == 0) {
        code_out.* = 0;
        nbits_out.* = 0;
        extra_out.* = 0;
        return;
    }
    let i: usize = 0;
    while (i < 24) : (i += 1) {
        const base = COMP_BR_COPY_OFFSET[i];
        const nb = COMP_BR_COPY_NBITS[i];
        const span: u32 = if (nb == 24) 0xFFFFFF else ((@as(u32, 1) << @as(u5, @intCast(nb))) - 1);
        if (copy_len <= base + span) {
            code_out.* = @as(u8, @intCast(i));
            nbits_out.* = nb;
            extra_out.* = copy_len - base;
            return;
        }
    }
    code_out.* = 23;
    nbits_out.* = 24;
    extra_out.* = copy_len - COMP_BR_COPY_OFFSET[23];
}

fn compBrCombineCmd(ins_code: u8, copy_code: u8): u16 {
    const ig = ins_code >> 3;
    const cg = copy_code >> 3;
    let range_idx: u16 = 2;
    if (ig == 0 && cg == 0) range_idx = 2
    else if (ig == 0 && cg == 1) range_idx = 3
    else if (ig == 1 && cg == 0) range_idx = 4
    else if (ig == 1 && cg == 1) range_idx = 5
    else if (ig == 0 && cg == 2) range_idx = 6
    else if (ig == 2 && cg == 0) range_idx = 7
    else if (ig == 1 && cg == 2) range_idx = 8
    else if (ig == 2 && cg == 1) range_idx = 9
    else range_idx = 10;
    return (range_idx << 6) | (@as(u16, ins_code & 7) << 3) | @as(u16, copy_code & 7);
}

fn compBrEncodeDist(dist: u32, dsym_out: *u8, nbits_out: *u6, extra_out: *u32) {
    const v = dist + 3;
    let hb: u32 = 0;
    let tmp = v >> 1;
    while (tmp > 0) : (tmp >>= 1) {
        hb += 1;
    }
    const ndistbits = hb - 1;
    const hcode_bit = (v >> @as(u5, @intCast(ndistbits))) & 1;
    const dcode = ((ndistbits - 1) << 1) + hcode_bit;
    dsym_out.* = @as(u8, @intCast(16 + dcode));
    nbits_out.* = @as(u6, @intCast(ndistbits));
    extra_out.* = v & ((@as(u32, 1) << @as(u5, @intCast(ndistbits))) - 1);
}

fn compBrBuildLengths(alloc: std.mem.Allocator, freqs: []const u32, lengths: []u8): bool {
    @memset(lengths, 0);
    const n = freqs.len;
    let active: usize = 0;
    let syms4: [4]usize = [0, 0, 0, 0];
    let i: usize = 0;
    while (i < n) : (i += 1) {
        if (freqs[i] > 0) {
            if (active < 4) syms4[active] = i;
            active += 1;
        }
    }
    if (active == 0) {
        lengths[0] = 1;
        return true;
    }
    if (active == 1) {
        lengths[syms4[0]] = 1;
        return true;
    }
    if (active == 2) {
        lengths[syms4[0]] = 1;
        lengths[syms4[1]] = 1;
        return true;
    }
    if (active == 3) {
        // Place highest freq at depth 1
        let best: usize = 0;
        if (freqs[syms4[1]] > freqs[syms4[best]]) best = 1;
        if (freqs[syms4[2]] > freqs[syms4[best]]) best = 2;
        lengths[syms4[0]] = 2;
        lengths[syms4[1]] = 2;
        lengths[syms4[2]] = 2;
        lengths[syms4[best]] = 1;
        return true;
    }
    if (active == 4) {
        lengths[syms4[0]] = 2;
        lengths[syms4[1]] = 2;
        lengths[syms4[2]] = 2;
        lengths[syms4[3]] = 2;
        return true;
    }

    // Fixed-size Huffman scratch buffers scoped to this function.
    let nodes = unsafe { alloc.alloc(CompBrHuffNode, n * 2) } catch return false;
    defer unsafe { alloc.free(nodes); }
    let node_count: usize = 0;
    let sym_to_node = unsafe { alloc.alloc(i16, n) } catch return false;
    defer unsafe { alloc.free(sym_to_node); }

    i = 0;
    while (i < n) : (i += 1) {
        if (freqs[i] > 0) {
            nodes[node_count] = CompBrHuffNode{ freq: @as(u64, freqs[i]), parent: -1 };
            sym_to_node[i] = @as(i16, @intCast(node_count));
            node_count += 1;
        } else {
            sym_to_node[i] = -1;
        }
    }

    let remaining = active;
    while (remaining > 1) : (remaining -= 1) {
        let min1: usize = 0;
        let min2: usize = 0;
        let has1 = false;
        let has2 = false;
        let j: usize = 0;
        while (j < node_count) : (j += 1) {
            if (nodes[j].parent != -1) continue;
            if (!has1 || nodes[j].freq < nodes[min1].freq) {
                if (has1) {
                    min2 = min1;
                    has2 = true;
                }
                min1 = j;
                has1 = true;
            } else if (!has2 || nodes[j].freq < nodes[min2].freq) {
                min2 = j;
                has2 = true;
            }
        }
        const p_idx: i16 = @as(i16, @intCast(node_count));
        nodes[min1].parent = p_idx;
        nodes[min2].parent = p_idx;
        nodes[node_count] = CompBrHuffNode{
            freq: nodes[min1].freq + nodes[min2].freq,
            parent: -1,
        };
        node_count += 1;
    }

    let kraft: i32 = 0;
    i = 0;
    while (i < n) : (i += 1) {
        const ni = sym_to_node[i];
        if (ni >= 0) {
            let depth: u8 = 0;
            let cur = ni;
            while (nodes[@as(usize, @intCast(cur))].parent != -1) {
                depth += 1;
                cur = nodes[@as(usize, @intCast(cur))].parent;
            }
            if (depth == 0) depth = 1;
            if (depth > 15) depth = 15;
            lengths[i] = depth;
            kraft += @as(i32, 32768) >> @as(u5, @intCast(depth));
        }
    }

    while (kraft > 32768) {
        let pick: usize = n;
        i = 0;
        while (i < n) : (i += 1) {
            if (lengths[i] > 0 && lengths[i] < 15) {
                if (pick == n || lengths[i] > lengths[pick] || (lengths[i] == lengths[pick] && freqs[i] < freqs[pick])) {
                    pick = i;
                }
            }
        }
        if (pick == n) break;
        kraft -= @as(i32, 32768) >> @as(u5, @intCast(lengths[pick] + 1));
        lengths[pick] += 1;
    }

    while (kraft < 32768) {
        const need = 32768 - kraft;
        let pick: usize = n;
        i = 0;
        while (i < n) : (i += 1) {
            if (lengths[i] > 1) {
                const add = @as(i32, 32768) >> @as(u5, @intCast(lengths[i]));
                if (add <= need) {
                    if (pick == n || lengths[i] < lengths[pick]) {
                        pick = i;
                    }
                }
            }
        }
        if (pick == n) break;
        kraft += @as(i32, 32768) >> @as(u5, @intCast(lengths[pick]));
        lengths[pick] -= 1;
    }

    return kraft == 32768;
}

fn compBrIsSingleSymbol(lengths: []const u8): bool {
    let count: usize = 0;
    for (l of lengths) {
        if (l > 0) {
            count += 1;
            if (count > 1) return false;
        }
    }
    return count == 1;
}

fn compBrBuildCodes(lengths: []const u8, codes: []u16) {
    let bl_count: [16]u32 = [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0];
    for (l of lengths) {
        if (l > 0) bl_count[l] += 1;
    }
    let next_code: [16]u32 = [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0];
    let code: u32 = 0;
    let bits: usize = 1;
    while (bits < 16) : (bits += 1) {
        code = (code + bl_count[bits - 1]) << 1;
        next_code[bits] = code;
    }
    let s: usize = 0;
    while (s < lengths.len) : (s += 1) {
        const l = lengths[s];
        if (l == 0) {
            codes[s] = 0;
            continue;
        }
        const nc = next_code[l];
        next_code[l] += 1;
        let rev: u32 = 0;
        let b: u8 = 0;
        while (b < l) : (b += 1) {
            rev = (rev << 1) | ((nc >> @as(u5, @intCast(b))) & 1);
        }
        codes[s] = @as(u16, @intCast(rev));
    }
}

fn compBrWritePrefixCode(bw: *CompBrBitWriter, lengths: []const u8, max_bits: u6) {
    let active: usize = 0;
    let syms4: [4]u32 = [0, 0, 0, 0];
    let s: usize = 0;
    while (s < lengths.len) : (s += 1) {
        if (lengths[s] > 0) {
            if (active < 4) syms4[active] = @as(u32, @intCast(s));
            active += 1;
        }
    }
    if (active <= 4) {
        bw.writeBits(1, 2); // Simple prefix code (hskip = 1)
        bw.writeBits(@as(u32, @intCast(active - 1)), 2);
        if (active == 3) {
            // Put depth-1 symbol first
            let order: [3]u32 = [syms4[0], syms4[1], syms4[2]];
            if (lengths[syms4[1]] == 1) {
                order[0] = syms4[1];
                order[1] = syms4[0];
            } else if (lengths[syms4[2]] == 1) {
                order[0] = syms4[2];
                order[2] = syms4[0];
            }
            bw.writeBits(order[0], max_bits);
            bw.writeBits(order[1], max_bits);
            bw.writeBits(order[2], max_bits);
        } else {
            let i: usize = 0;
            while (i < active) : (i += 1) {
                bw.writeBits(syms4[i], max_bits);
            }
            if (active == 4) {
                bw.writeBit(0); // tree_select = 0 -> [2, 2, 2, 2]
            }
        }
        return;
    }

    // Complex prefix code (hskip = 0): cl_lengths[0..15] = 4, cl_lengths[16..17] = 0
    bw.writeBits(0, 2);
    let idx: usize = 0;
    while (idx < 18) : (idx += 1) {
        const code_idx = COMP_BR_CODE_LEN_ORDER[idx];
        if (code_idx == 16 || code_idx == 17) {
            bw.writeBits(0, 2);
        } else {
            bw.writeBits(1, 2); // length 4 -> LSB-first 01
        }
    }
    let cl_space: i32 = 32768;
    s = 0;
    while (s < lengths.len && cl_space > 0) : (s += 1) {
        const x: u32 = @as(u32, lengths[s]);
        const rev4: u32 = ((x & 1) << 3) | ((x & 2) << 1) | ((x & 4) >> 1) | ((x & 8) >> 3);
        bw.writeBits(rev4, 4);
        if (x > 0) {
            cl_space -= @as(i32, 32768) >> @as(u5, @intCast(x));
        }
    }
}

fn compBrotliCompressBest(alloc: std.mem.Allocator, src: []const u8): []u8 ! anyerror {
    if (src.len < 64 || src.len > 16777216) {
        return brotliCompress(alloc, src);
    }

    const hash_size: usize = 16384;
    // Fixed-size LZ77 hash table scratch buffer scoped to this function.
    let head = unsafe { alloc.alloc(i32, hash_size) } catch return brotliCompress(alloc, src);
    defer unsafe { alloc.free(head); }
    @memset(head, -1);

    let cmds = ManagedVec<CompBrCmd>.init(alloc);

    let pos: usize = 0;
    let lit_start: usize = 0;
    while (pos + 4 <= src.len) {
        const v32: u32 = @as(u32, src[pos]) |
            (@as(u32, src[pos + 1]) << 8) |
            (@as(u32, src[pos + 2]) << 16) |
            (@as(u32, src[pos + 3]) << 24);
        const h: usize = @as(usize, (v32 *% 0x1e35a7bd) >> 18);
        const prev = head[h];
        head[h] = @as(i32, @intCast(pos));
        if (prev >= 0) {
            const p = @as(usize, @intCast(prev));
            const dist = pos - p;
            if (dist >= 1 && dist <= 65520 &&
                src[p] == src[pos] && src[p + 1] == src[pos + 1] &&
                src[p + 2] == src[pos + 2] && src[p + 3] == src[pos + 3])
            {
                let mlen: usize = 4;
                while (pos + mlen < src.len && src[p + mlen] == src[pos + mlen]) : (mlen += 1) {}
                cmds.push(CompBrCmd{
                    lit_start: @as(u32, @intCast(lit_start)),
                    lit_len: @as(u32, @intCast(pos - lit_start)),
                    copy_len: @as(u32, @intCast(mlen)),
                    dist: @as(u32, @intCast(dist)),
                }) catch return brotliCompress(alloc, src);
                pos += mlen;
                lit_start = pos;
                continue;
            }
        }
        pos += 1;
    }
    if (lit_start < src.len) {
        cmds.push(CompBrCmd{
            lit_start: @as(u32, @intCast(lit_start)),
            lit_len: @as(u32, @intCast(src.len - lit_start)),
            copy_len: 0,
            dist: 0,
        }) catch return brotliCompress(alloc, src);
    }

    let lit_freq: [256]u32 = [0; 256];
    let iac_freq = unsafe { alloc.alloc(u32, 704) } catch return brotliCompress(alloc, src);
    defer unsafe { alloc.free(iac_freq); }
    @memset(iac_freq, 0);
    let dist_freq: [64]u32 = [0; 64];

    for (cmd of cmds.items) {
        let k: u32 = 0;
        while (k < cmd.lit_len) : (k += 1) {
            lit_freq[src[@as(usize, cmd.lit_start + k)]] += 1;
        }
        let ins_code: u8 = 0;
        let ins_nb: u6 = 0;
        let ins_ex: u32 = 0;
        compBrEncodeInsLen(cmd.lit_len, &ins_code, &ins_nb, &ins_ex);
        let copy_code: u8 = 0;
        let copy_nb: u6 = 0;
        let copy_ex: u32 = 0;
        compBrEncodeCopyLen(cmd.copy_len, &copy_code, &copy_nb, &copy_ex);
        const csym = compBrCombineCmd(ins_code, copy_code);
        iac_freq[csym] += 1;
        if (cmd.copy_len > 0) {
            let dsym: u8 = 0;
            let dnb: u6 = 0;
            let dex: u32 = 0;
            compBrEncodeDist(cmd.dist, &dsym, &dnb, &dex);
            dist_freq[dsym] += 1;
        }
    }

    let lit_lens: [256]u8 = [0; 256];
    let iac_lens = unsafe { alloc.alloc(u8, 704) } catch return brotliCompress(alloc, src);
    defer unsafe { alloc.free(iac_lens); }
    let dist_lens: [64]u8 = [0; 64];

    if (!compBrBuildLengths(alloc, lit_freq[0..256], lit_lens[0..256])) return brotliCompress(alloc, src);
    if (!compBrBuildLengths(alloc, iac_freq, iac_lens)) return brotliCompress(alloc, src);
    if (!compBrBuildLengths(alloc, dist_freq[0..64], dist_lens[0..64])) return brotliCompress(alloc, src);

    let lit_codes: [256]u16 = [0; 256];
    let iac_codes = unsafe { alloc.alloc(u16, 704) } catch return brotliCompress(alloc, src);
    defer unsafe { alloc.free(iac_codes); }
    let dist_codes: [64]u16 = [0; 64];

    compBrBuildCodes(lit_lens[0..256], lit_codes[0..256]);
    compBrBuildCodes(iac_lens, iac_codes);
    compBrBuildCodes(dist_lens[0..64], dist_codes[0..64]);

    const lit_single = compBrIsSingleSymbol(lit_lens[0..256]);
    const iac_single = compBrIsSingleSymbol(iac_lens);
    const dist_single = compBrIsSingleSymbol(dist_lens[0..64]);

    let bw = CompBrBitWriter{
        buf: OwnedBytes.init(alloc),
        cur_byte: 0,
        bit_pos: 0,
        oom: false,
    };

    // Stream header: WBITS=16 (bit 0 = 0)
    bw.writeBit(0);
    // Meta-block header: ISLAST=1, ISLASTEMPTY=0
    bw.writeBit(1);
    bw.writeBit(0);
    const mlen_m1: u32 = @as(u32, @intCast(src.len - 1));
    if (mlen_m1 <= 0xFFFF) {
        bw.writeBits(0, 2); // 4 nibbles
        bw.writeBits(mlen_m1, 16);
    } else if (mlen_m1 <= 0xFFFFF) {
        bw.writeBits(1, 2); // 5 nibbles
        bw.writeBits(mlen_m1, 20);
    } else {
        bw.writeBits(2, 2); // 6 nibbles
        bw.writeBits(mlen_m1, 24);
    }

    // NBLTYPESL=1, NBLTYPESI=1, NBLTYPESD=1
    bw.writeBit(0);
    bw.writeBit(0);
    bw.writeBit(0);
    // NPOSTFIX=0 (2 bits), NDIRECT=0 (4 bits)
    bw.writeBits(0, 2);
    bw.writeBits(0, 4);
    // Context mode for literal block type 0 = 0 (2 bits)
    bw.writeBits(0, 2);
    // NTREESL=1, NTREESD=1
    bw.writeBit(0);
    bw.writeBit(0);

    // 3 Prefix trees
    compBrWritePrefixCode(&bw, lit_lens[0..256], 8);
    compBrWritePrefixCode(&bw, iac_lens, 10);
    compBrWritePrefixCode(&bw, dist_lens[0..64], 6);

    // Commands
    for (cmd of cmds.items) {
        let ins_code: u8 = 0;
        let ins_nb: u6 = 0;
        let ins_ex: u32 = 0;
        compBrEncodeInsLen(cmd.lit_len, &ins_code, &ins_nb, &ins_ex);
        let copy_code: u8 = 0;
        let copy_nb: u6 = 0;
        let copy_ex: u32 = 0;
        compBrEncodeCopyLen(cmd.copy_len, &copy_code, &copy_nb, &copy_ex);
        const csym = compBrCombineCmd(ins_code, copy_code);

        if (!iac_single) {
            bw.writeBits(@as(u32, iac_codes[csym]), @as(u6, @intCast(iac_lens[csym])));
        }
        bw.writeBits(ins_ex, ins_nb);
        bw.writeBits(copy_ex, copy_nb);

        let k: u32 = 0;
        while (k < cmd.lit_len) : (k += 1) {
            const b = src[@as(usize, cmd.lit_start + k)];
            if (!lit_single) {
                bw.writeBits(@as(u32, lit_codes[b]), @as(u6, @intCast(lit_lens[b])));
            }
        }

        if (cmd.copy_len > 0) {
            let dsym: u8 = 0;
            let dnb: u6 = 0;
            let dex: u32 = 0;
            compBrEncodeDist(cmd.dist, &dsym, &dnb, &dex);
            if (!dist_single) {
                bw.writeBits(@as(u32, dist_codes[dsym]), @as(u6, @intCast(dist_lens[dsym])));
            }
            bw.writeBits(dex, dnb);
        }
    }

    bw.flush();
    if (bw.oom || bw.buf.items.len >= src.len) {
        return brotliCompress(alloc, src);
    }
    const out = bw.buf.toOwnedSlice() catch {
        return brotliCompress(alloc, src);
    };
    if (check := brotliDecompress(alloc, out) catch null) {
        unsafe { alloc.free(check); }
        return out;
    }
    unsafe { alloc.free(out); }
    return brotliCompress(alloc, src);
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
        const compressed = compBrotliCompressBest(std.heap.c_allocator, src) catch {
            return webidlThrowTypeError(ctx, "Brotli compression failed");
        };
        defer unsafe { std.heap.c_allocator.free(compressed); }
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
    // QuickJS opaque state object; released in qjs_cs_finalizer.
    let data = unsafe { alloc.create(CompressionStreamData) } catch return webidlThrowTypeError(ctx, "Out of memory");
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
            unsafe { alloc.destroy(data); }
            return webidlThrowTypeError(ctx, "Failed to initialize CompressionStream");
        }
        data.strm_init = true;
    }

    const obj = JS_NewObjectClass(ctx, g_compression_stream_class_id);
    if (jsIsException(obj)) {
        if (data.strm_init) * = NativeZlib.deflateEnd(&data.strm);
        unsafe { alloc.destroy(data); }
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
        // QuickJS GC finalizer releases opaque DecompressionStreamData and its buffer.
        if (p := data.buf) {
            unsafe { std.heap.c_allocator.free(p[0..data.buf_cap]); }
            data.buf = null;
        }
        JS_FreeValueRT(rt, data.readable_val);
        JS_FreeValueRT(rt, data.writable_val);
        unsafe { std.heap.c_allocator.destroy(data); }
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
    defer if (need_free) unsafe { std.heap.c_allocator.free(input); }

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
                defer unsafe { std.heap.c_allocator.free(decompressed); }
                compEnqueueBytes(ctx, ctrl, decompressed);
                data.finished = true;
                let has_trailing = false;
                if (src.len > 1) {
                    if (prev_dec := brotliDecompress(std.heap.c_allocator, src[0 .. src.len - 1]) catch null) {
                        unsafe { std.heap.c_allocator.free(prev_dec); }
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
        defer unsafe { std.heap.c_allocator.free(decompressed); }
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
    // QuickJS opaque state object; released in qjs_ds_finalizer.
    let data = unsafe { alloc.create(DecompressionStreamData) } catch return webidlThrowTypeError(ctx, "Out of memory");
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
            unsafe { alloc.destroy(data); }
            return webidlThrowTypeError(ctx, "Failed to initialize DecompressionStream");
        }
        data.strm_init = true;
    }

    const obj = JS_NewObjectClass(ctx, g_decompression_stream_class_id);
    if (jsIsException(obj)) {
        if (data.strm_init) * = NativeZlib.inflateEnd(&data.strm);
        unsafe { alloc.destroy(data); }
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
