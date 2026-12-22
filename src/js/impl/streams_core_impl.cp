import { ManagedVec } from "cap:col";
// src/js/impl/streams_core_impl.cp
// Native CP implementation for WHATWG Streams Standard:
// ReadableStream, ReadableStreamDefaultReader, ReadableStreamBYOBReader,
// ReadableStreamDefaultController, ReadableByteStreamController, ReadableStreamBYOBRequest,
// WritableStream, WritableStreamDefaultWriter, WritableStreamDefaultController,
// TransformStream, TransformStreamDefaultController.

import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_UNDEFINED,
    JS_TAG_NULL,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewArray,
    JS_NewObjectClass,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetProperty,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_ValueToAtom,
    JS_FreeAtom,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_IsFunction,
    JS_IsArray,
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
    JS_Throw,
    JS_GetArrayBuffer,
    JS_NewArrayBufferCopy,
    JS_GetTypedArrayBuffer,
    JS_GetTypedArrayType,
    JS_NewUint8ArrayCopy,
    JS_NewPromiseCapability,
    JS_PROP_C_W_E,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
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
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlThrowRangeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

@c {
    "quickjs.h",
    fn JS_EnqueueJob(
        ctx: *JSContext,
        job_func: (@c fn(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue),
        argc: i32,
        argv: [*]const JSValue!,
    ): i32;
    fn JS_GetOwnPropertyNames(ctx: *JSContext, ptab: *(*!?), plen: *u32, obj: JSValue, flags: i32): i32;
    fn JS_FreePropertyEnum(ctx: *JSContext, tab: *!?, len: u32);
    fn JS_GetClassProto(ctx: *JSContext, class_id: u32): JSValue;
    fn JS_DetachArrayBuffer(ctx: *JSContext, obj: JSValue);
    fn JS_IsInstanceOf(ctx: *JSContext, val: JSValue, obj: JSValue): i32;
    fn JS_IsSameValue(ctx: *JSContext, op1: JSValue, op2: JSValue): bool;
}

// ---------------------------------------------------------------------------
// Class IDs
// ---------------------------------------------------------------------------

pub let g_rs_class_id: u32 = 0;
pub let g_rs_reader_class_id: u32 = 0;
pub let g_rs_byob_reader_class_id: u32 = 0;
pub let g_rs_ctrl_class_id: u32 = 0;
pub let g_rs_byte_ctrl_class_id: u32 = 0;
pub let g_rs_byob_req_class_id: u32 = 0;
pub let g_rs_async_iter_class_id: u32 = 0;
pub let g_ws_class_id: u32 = 0;
pub let g_ws_writer_class_id: u32 = 0;
pub let g_ws_ctrl_class_id: u32 = 0;
pub let g_ts_class_id: u32 = 0;
pub let g_ts_ctrl_class_id: u32 = 0;

// Internal helper class IDs
let g_tee_state_class_id: u32 = 0;
let g_pipe_state_class_id: u32 = 0;
let g_from_iter_state_class_id: u32 = 0;

// ---------------------------------------------------------------------------
// Enums & Data Structures
// ---------------------------------------------------------------------------

enum StreamState {
    readable,
    closed,
    errored,
}

enum WritableState {
    writable,
    erroring,
    errored,
    closed,
}

struct QueueItem {
    value: JSValue,
    size: f64,
}

struct ReadRequest {
    resolve_fn: JSValue,
    reject_fn: JSValue,
}

struct ByobReadRequest {
    view_obj: JSValue,
    resolve_fn: JSValue,
    reject_fn: JSValue,
    min_bytes: usize = 1,
    filled_bytes: usize = 0,
    is_auto_alloc: bool = false,
    byte_offset: usize = 0,
    byte_length: usize = 0,
    buffer_byte_length: usize = 0,
}

struct ReadableStreamData {
    underlying_source: JSValue,
    pull_fn: JSValue,
    cancel_fn: JSValue,
    size_fn: JSValue,
    controller_obj: JSValue,
    reader_obj: JSValue,
    stored_error: JSValue,
    pending_byob_req_obj: JSValue,
    queue: ManagedVec<QueueItem> = ManagedVec<QueueItem>.init(std.heap.c_allocator),
    read_requests: ManagedVec<ReadRequest> = ManagedVec<ReadRequest>.init(std.heap.c_allocator),
    byob_requests: ManagedVec<ByobReadRequest> = ManagedVec<ByobReadRequest>.init(std.heap.c_allocator),
    high_water_mark: f64,
    queue_total_size: f64,
    auto_allocate_chunk_size: f64,
    state: StreamState,
    is_byte_stream: bool,
    disturbed: bool,
    close_requested: bool,
    started: bool,
    pulling: bool,
    pull_again: bool,
    was_canceled: bool = false,
}

struct RSDefaultControllerData {
    stream_obj: JSValue,
}

struct RSByteControllerData {
    stream_obj: JSValue,
}

struct RSBYOBRequestData {
    controller_obj: JSValue,
    view_obj: JSValue,
}

struct RSDefaultReaderData {
    stream_obj: JSValue,
    closed_promise: JSValue,
    closed_resolve: JSValue,
    closed_reject: JSValue,
    closed_settled: bool,
}

struct RSBYOBReaderData {
    stream_obj: JSValue,
    closed_promise: JSValue,
    closed_resolve: JSValue,
    closed_reject: JSValue,
    closed_settled: bool,
}

struct RSAsyncIterData {
    reader_obj: JSValue,
    ongoing_promise: JSValue,
    prevent_cancel: bool,
    is_finished: bool,
}

struct TeeStateData {
    stream_obj: JSValue,
    reader_obj: JSValue,
    ctrl1_obj: JSValue,
    ctrl2_obj: JSValue,
    cancel_promise: JSValue,
    cancel_resolve: JSValue,
    cancel_reject: JSValue,
    reason1: JSValue,
    reason2: JSValue,
    closed_error: JSValue,
    canceled1: bool,
    canceled2: bool,
    reading: bool,
    read_again_1: bool,
    read_again_2: bool,
    has_closed_error: bool,
    is_byte_stream: bool,
    is_byob_reader: bool,
}

struct PipeStateData {
    source_obj: JSValue,
    dest_obj: JSValue,
    reader_obj: JSValue,
    writer_obj: JSValue,
    signal_obj: JSValue,
    abort_listener: JSValue,
    pipe_promise: JSValue,
    pipe_resolve: JSValue,
    pipe_reject: JSValue,
    current_write: JSValue,
    pending_err: JSValue,
    prevent_abort: bool,
    prevent_cancel: bool,
    prevent_close: bool,
    shutting_down: bool,
    reading: bool,
    in_flight_write: bool,
    original_is_error: bool,
}

struct FromIterStateData {
    iter_obj: JSValue,
}

struct WriteQueueItem {
    is_close: bool,
    chunk: JSValue,
    size: f64,
    resolve_fn: JSValue,
    reject_fn: JSValue,
}

struct WritableStreamData {
    underlying_sink: JSValue,
    write_fn: JSValue,
    close_fn: JSValue,
    abort_fn: JSValue,
    size_fn: JSValue,
    controller_obj: JSValue,
    writer_obj: JSValue,
    stored_error: JSValue,
    close_req_resolve: JSValue,
    close_req_reject: JSValue,
    pending_abort_reason: JSValue,
    pending_abort_promise: JSValue,
    pending_abort_resolve: JSValue,
    pending_abort_reject: JSValue,
    write_queue: ManagedVec<WriteQueueItem> = ManagedVec<WriteQueueItem>.init(std.heap.c_allocator),
    high_water_mark: f64,
    queue_total_size: f64,
    state: WritableState,
    started: bool,
    in_flight: bool,
    in_flight_close: bool,
    has_close_req: bool,
    has_pending_abort: bool,
    pending_abort_was_erroring: bool,
}

struct WSDefaultWriterData {
    stream_obj: JSValue,
    ready_promise: JSValue,
    ready_resolve: JSValue,
    ready_reject: JSValue,
    closed_promise: JSValue,
    closed_resolve: JSValue,
    closed_reject: JSValue,
    ready_settled: bool,
    ready_rejected: bool,
    closed_settled: bool,
}

struct WSDefaultControllerData {
    stream_obj: JSValue,
    abort_ctrl_obj: JSValue,
    signal_obj: JSValue,
}

struct TransformStreamData {
    transformer: JSValue,
    transform_fn: JSValue,
    flush_fn: JSValue,
    cancel_fn: JSValue,
    readable_obj: JSValue,
    writable_obj: JSValue,
    controller_obj: JSValue,
    readable_ctrl_obj: JSValue,
    writable_ctrl_obj: JSValue,
    backpressure_change_promise: JSValue,
    backpressure_change_resolve: JSValue,
    cancel_promise: JSValue,
    flush_promise: JSValue,
    finish_promise: JSValue,
    start_resolve: JSValue,
    controller_error: JSValue,
    backpressure_set: bool,
    backpressure: bool,
    abort_called: bool,
    has_controller_error: bool,
}

struct TSDefaultControllerData {
    ts_obj: JSValue,
}

// ---------------------------------------------------------------------------
// Generic QuickJS Helpers
// ---------------------------------------------------------------------------

fn callFn0(ctx: *JSContext, fn_val: JSValue, this_val: JSValue): JSValue {
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_Call(ctx, fn_val, this_val, 0, unsafe { @ptrCast(&dummy[0]) });
}

fn callFn1(ctx: *JSContext, fn_val: JSValue, this_val: JSValue, arg0: JSValue): JSValue {
    let args: [1]JSValue = [arg0];
    return JS_Call(ctx, fn_val, this_val, 1, unsafe { @ptrCast(&args[0]) });
}

fn callFn2(ctx: *JSContext, fn_val: JSValue, this_val: JSValue, arg0: JSValue, arg1: JSValue): JSValue {
    let args: [2]JSValue = [arg0, arg1];
    return JS_Call(ctx, fn_val, this_val, 2, unsafe { @ptrCast(&args[0]) });
}

fn isObjectOrFn(val: JSValue): bool {
    return val.tag == JS_TAG_OBJECT;
}

fn makeReadResult(ctx: *JSContext, value: JSValue, done: bool): JSValue {
    const obj = JS_NewObject(ctx);
    if (jsIsException(obj)) return obj;
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "value", JS_DupValue(ctx, value));
        * = JS_SetPropertyStr(ctx, obj, "done", jsBool(done));
    }
    return obj;
}

fn makeReadResultForStream(ctx: *JSContext, stream_obj: JSValue, value: JSValue, done: bool): JSValue {
    const obj = makeReadResult(ctx, value, done);
    if (jsIsException(obj)) return obj;
    const realm = unsafe { JS_GetPropertyStr(ctx, stream_obj, "__capsurf_realm") };
    if (realm.tag == JS_TAG_OBJECT) {
        const realm_obj_ctor = unsafe { JS_GetPropertyStr(ctx, realm, "Object") };
        if (realm_obj_ctor.tag == JS_TAG_OBJECT) {
            unsafe { * = JS_DefinePropertyValueStr(ctx, obj, "constructor", realm_obj_ctor, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE); }
        } else {
            JS_FreeValue(ctx, realm_obj_ctor);
        }
    }
    JS_FreeValue(ctx, realm);
    return obj;
}

fn resolveFnCall(ctx: *JSContext, fn_val: JSValue, val: JSValue) {
    if (!JS_IsFunction(ctx, fn_val)) return;
    const res = callFn1(ctx, fn_val, jsUndefined(), val);
    JS_FreeValue(ctx, res);
}

fn promiseResolveVal(ctx: *JSContext, val: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    const p_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Promise") };
    JS_FreeValue(ctx, g);
    if (jsIsException(p_ctor) || jsIsUndefined(p_ctor)) {
        JS_FreeValue(ctx, p_ctor);
        return jsException();
    }
    const res_fn = unsafe { JS_GetPropertyStr(ctx, p_ctor, "resolve") };
    if (jsIsException(res_fn) || !JS_IsFunction(ctx, res_fn)) {
        JS_FreeValue(ctx, res_fn);
        JS_FreeValue(ctx, p_ctor);
        return jsException();
    }
    const out = callFn1(ctx, res_fn, p_ctor, val);
    JS_FreeValue(ctx, res_fn);
    JS_FreeValue(ctx, p_ctor);
    return out;
}

fn promiseRejectVal(ctx: *JSContext, err_val: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    const p_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Promise") };
    JS_FreeValue(ctx, g);
    if (jsIsException(p_ctor) || jsIsUndefined(p_ctor)) {
        JS_FreeValue(ctx, p_ctor);
        return jsException();
    }
    const rej_fn = unsafe { JS_GetPropertyStr(ctx, p_ctor, "reject") };
    if (jsIsException(rej_fn) || !JS_IsFunction(ctx, rej_fn)) {
        JS_FreeValue(ctx, rej_fn);
        JS_FreeValue(ctx, p_ctor);
        return jsException();
    }
    const out = callFn1(ctx, rej_fn, p_ctor, err_val);
    JS_FreeValue(ctx, rej_fn);
    JS_FreeValue(ctx, p_ctor);
    return out;
}

fn promiseRejectTypeError(ctx: *JSContext, msg: []const u8): JSValue {
    const err_obj = webidlThrowTypeError(ctx, msg);
    if (jsIsException(err_obj)) {
        const exc = JS_GetException(ctx);
        const p = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return p;
    }
    const p = promiseRejectVal(ctx, err_obj);
    JS_FreeValue(ctx, err_obj);
    return p;
}

fn promiseRejectRangeError(ctx: *JSContext, msg: []const u8): JSValue {
    const err_obj = webidlThrowRangeError(ctx, msg);
    if (jsIsException(err_obj)) {
        const exc = JS_GetException(ctx);
        const p = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return p;
    }
    const p = promiseRejectVal(ctx, err_obj);
    JS_FreeValue(ctx, err_obj);
    return p;
}

@c fn qjs_streams_noop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = this_val; * = argc; * = argv;
    return jsUndefined();
}

fn markPromiseHandled(ctx: *JSContext, prom: JSValue) {
    if (jsIsUndefined(prom) || jsIsNull(prom) || jsIsException(prom)) return;
    const then_fn = unsafe { JS_GetPropertyStr(ctx, prom, "then") };
    if (JS_IsFunction(ctx, then_fn)) {
        const noop = unsafe { JS_NewCFunction2(ctx, qjs_streams_noop, "", 0, 0, 0) };
        const res = callFn2(ctx, then_fn, prom, jsUndefined(), noop);
        JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, noop);
    }
    JS_FreeValue(ctx, then_fn);
}

fn promiseThen(ctx: *JSContext, prom: JSValue, on_fulfilled: JSValue, on_rejected: JSValue): JSValue {
    const then_fn = unsafe { JS_GetPropertyStr(ctx, prom, "then") };
    if (!JS_IsFunction(ctx, then_fn)) {
        JS_FreeValue(ctx, then_fn);
        return promiseResolveVal(ctx, jsUndefined());
    }
    const out = callFn2(ctx, then_fn, prom, on_fulfilled, on_rejected);
    JS_FreeValue(ctx, then_fn);
    return out;
}

fn makeTypeErrorObj(ctx: *JSContext, msg: []const u8): JSValue {
    * = webidlThrowTypeError(ctx, msg);
    return JS_GetException(ctx);
}

fn makeRangeErrorObj(ctx: *JSContext, msg: []const u8): JSValue {
    * = webidlThrowRangeError(ctx, msg);
    return JS_GetException(ctx);
}

fn getSymbolAtom(ctx: *JSContext, name: [*c]const u8): u32 {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") };
    defer JS_FreeValue(ctx, sym_ctor);
    if (jsIsUndefined(sym_ctor) || jsIsException(sym_ctor)) return 0;
    const sym = unsafe { JS_GetPropertyStr(ctx, sym_ctor, name) };
    defer JS_FreeValue(ctx, sym);
    if (jsIsUndefined(sym) || jsIsException(sym)) return 0;
    return JS_ValueToAtom(ctx, sym);
}

fn extractQueuingStrategy(
    ctx: *JSContext,
    strategy: JSValue,
    default_hwm: f64,
    is_byte: bool,
    out_hwm: *f64,
    out_size_fn: *JSValue,
): bool {
    if (jsIsUndefined(strategy)) {
        out_hwm.* = default_hwm;
        out_size_fn.* = jsUndefined();
        return true;
    }
    if (!isObjectOrFn(strategy)) {
        * = webidlThrowTypeError(ctx, "Invalid queuing strategy");
        return false;
    }
    const hwm_val = unsafe { JS_GetPropertyStr(ctx, strategy, "highWaterMark") };
    if (jsIsException(hwm_val)) return false;
    let hwm = default_hwm;
    if (!jsIsUndefined(hwm_val)) {
        let parsed: f64 = 0.0;
        if (JS_ToFloat64(ctx, &parsed, hwm_val) < 0) {
            JS_FreeValue(ctx, hwm_val);
            return false;
        }
        if (std.math.isNan(parsed) || parsed < 0.0) {
            JS_FreeValue(ctx, hwm_val);
            * = webidlThrowRangeError(ctx, "Invalid highWaterMark");
            return false;
        }
        hwm = parsed;
    }
    JS_FreeValue(ctx, hwm_val);

    const raw_size = unsafe { JS_GetPropertyStr(ctx, strategy, "size") };
    if (jsIsException(raw_size)) return false;
    if (!jsIsUndefined(raw_size)) {
        if (is_byte) {
            JS_FreeValue(ctx, raw_size);
            * = webidlThrowRangeError(ctx, "Invalid size algorithm for byte stream");
            return false;
        }
        if (!JS_IsFunction(ctx, raw_size)) {
            JS_FreeValue(ctx, raw_size);
            * = webidlThrowTypeError(ctx, "Queuing strategy 'size' is not a function");
            return false;
        }
    }
    out_hwm.* = hwm;
    out_size_fn.* = raw_size;
    return true;
}

fn computeChunkSize(ctx: *JSContext, size_fn: JSValue, chunk: JSValue, out_size: *f64): bool {
    if (jsIsUndefined(size_fn) || !JS_IsFunction(ctx, size_fn)) {
        out_size.* = 1.0;
        return true;
    }
    const res = callFn1(ctx, size_fn, jsUndefined(), chunk);
    if (jsIsException(res)) return false;
    let sz: f64 = 0.0;
    if (JS_ToFloat64(ctx, &sz, res) < 0) {
        JS_FreeValue(ctx, res);
        return false;
    }
    JS_FreeValue(ctx, res);
    if (std.math.isNan(sz) || sz < 0.0 || std.math.isInf(sz)) {
        * = webidlThrowRangeError(ctx, "Invalid chunk size");
        return false;
    }
    out_size.* = sz;
    return true;
}

fn isArrayBufferViewNonDataView(ctx: *JSContext, val: JSValue): bool {
    if (!isObjectOrFn(val)) return false;
    const ta_type = JS_GetTypedArrayType(val);
    * = ctx;
    return ta_type >= 0;
}

fn isAnyArrayBufferView(ctx: *JSContext, val: JSValue): bool {
    if (!isObjectOrFn(val)) return false;
    const g = JS_GetGlobalObject(ctx);
    const ab_ctor = unsafe { JS_GetPropertyStr(ctx, g, "ArrayBuffer") };
    JS_FreeValue(ctx, g);
    if (jsIsException(ab_ctor)) return false;
    const is_view_fn = unsafe { JS_GetPropertyStr(ctx, ab_ctor, "isView") };
    const res = callFn1(ctx, is_view_fn, ab_ctor, val);
    JS_FreeValue(ctx, is_view_fn);
    JS_FreeValue(ctx, ab_ctor);
    if (jsIsException(res)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    const ok = jsToBool(ctx, res);
    JS_FreeValue(ctx, res);
    return ok;
}

fn getViewByteInfo(ctx: *JSContext, view: JSValue, out_offset: *usize, out_len: *usize, out_bpe: *usize): JSValue {
    const ab = JS_GetTypedArrayBuffer(ctx, view, out_offset, out_len, out_bpe);
    if (!jsIsException(ab)) return ab;
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
    // Fallback for DataView
    const buf = unsafe { JS_GetPropertyStr(ctx, view, "buffer") };
    if (jsIsException(buf)) return buf;
    const bo_val = unsafe { JS_GetPropertyStr(ctx, view, "byteOffset") };
    if (jsIsException(bo_val)) {
        JS_FreeValue(ctx, buf);
        return bo_val;
    }
    const bl_val = unsafe { JS_GetPropertyStr(ctx, view, "byteLength") };
    if (jsIsException(bl_val)) {
        JS_FreeValue(ctx, bo_val);
        JS_FreeValue(ctx, buf);
        return bl_val;
    }
    let bo_f: f64 = 0.0;
    let bl_f: f64 = 0.0;
    * = JS_ToFloat64(ctx, &bo_f, bo_val);
    * = JS_ToFloat64(ctx, &bl_f, bl_val);
    JS_FreeValue(ctx, bo_val);
    JS_FreeValue(ctx, bl_val);
    out_offset.* = @as(usize, @intFromFloat(bo_f));
    out_len.* = @as(usize, @intFromFloat(bl_f));
    out_bpe.* = 1;
    return buf;
}

fn isTransferableAB(ctx: *JSContext, ab: JSValue): bool {
    const nt = unsafe { JS_GetPropertyStr(ctx, ab, "__cp_non_transferable") };
    const is_nt = jsToBool(ctx, nt);
    JS_FreeValue(ctx, nt);
    if (is_nt) return false;
    const g = JS_GetGlobalObject(ctx);
    const sab_ctor = unsafe { JS_GetPropertyStr(ctx, g, "SharedArrayBuffer") };
    const ab_ctor = unsafe { JS_GetPropertyStr(ctx, g, "ArrayBuffer") };
    JS_FreeValue(ctx, g);
    if (JS_IsFunction(ctx, sab_ctor)) {
        const is_sab = JS_IsInstanceOf(ctx, ab, sab_ctor) > 0;
        JS_FreeValue(ctx, sab_ctor);
        if (is_sab) {
            JS_FreeValue(ctx, ab_ctor);
            return false;
        }
    } else {
        JS_FreeValue(ctx, sab_ctor);
    }
    if (JS_IsFunction(ctx, ab_ctor)) {
        const ab_proto = unsafe { JS_GetPropertyStr(ctx, ab_ctor, "prototype") };
        const proto_tr = unsafe { JS_GetPropertyStr(ctx, ab_proto, "transfer") };
        const ab_tr = unsafe { JS_GetPropertyStr(ctx, ab, "transfer") };
        let same_tr = true;
        if (jsIsException(ab_tr)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
            same_tr = false;
        } else if (!jsIsException(proto_tr)) {
            same_tr = JS_IsSameValue(ctx, ab_tr, proto_tr);
        }
        JS_FreeValue(ctx, ab_tr);
        JS_FreeValue(ctx, proto_tr);
        JS_FreeValue(ctx, ab_proto);
        JS_FreeValue(ctx, ab_ctor);
        if (!same_tr) return false;
    } else {
        JS_FreeValue(ctx, ab_ctor);
    }
    let sz: usize = 0;
    const ptr = JS_GetArrayBuffer(ctx, &sz, ab);
    if (ptr == null) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    return true;
}

fn rsEnqueueViewPrefixToQueue(ctx: *JSContext, s: *ReadableStreamData, view: JSValue, nbytes: usize) {
    if (nbytes == 0) return;
    let off: usize = 0;
    let blen: usize = 0;
    let bpe: usize = 1;
    const ab = getViewByteInfo(ctx, view, &off, &blen, &bpe);
    if (jsIsException(ab)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return;
    }
    defer JS_FreeValue(ctx, ab);
    const copy_len = if (nbytes < blen) nbytes else blen;
    if (copy_len == 0) return;
    let full_len: usize = 0;
    if (full_ptr := JS_GetArrayBuffer(ctx, &full_len, ab)) {
        if (off + copy_len <= full_len) {
            const u8_copy = unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(&full_ptr[off]), copy_len) };
            if (!jsIsException(u8_copy)) {
                const sz = @as(f64, @floatFromInt(copy_len));
                s.queue.push(QueueItem{ value: u8_copy, size: sz }) catch {
                    JS_FreeValue(ctx, u8_copy);
                    return;
                };
                s.queue_total_size += sz;
            } else {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            }
        }
    }
}

fn enqueueOddRemainder(ctx: *JSContext, s: *ReadableStreamData, view: JSValue, total_filled: usize): usize {
    const is_dv = !isArrayBufferViewNonDataView(ctx, view);
    if (is_dv) return total_filled;
    let off: usize = 0;
    let blen: usize = 0;
    let bpe: usize = 1;
    const ab = getViewByteInfo(ctx, view, &off, &blen, &bpe);
    if (jsIsException(ab)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return total_filled;
    }
    defer JS_FreeValue(ctx, ab);
    if (bpe <= 1) return total_filled;
    const rem_bytes = total_filled % bpe;
    if (rem_bytes == 0) return total_filled;
    const commit_bytes = total_filled - rem_bytes;
    let full_len: usize = 0;
    if (full_ptr := JS_GetArrayBuffer(ctx, &full_len, ab)) {
        if (off + commit_bytes + rem_bytes <= full_len) {
            const rem_u8 = unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(&full_ptr[off + commit_bytes]), rem_bytes) };
            if (!jsIsException(rem_u8)) {
                const rsz = @as(f64, @floatFromInt(rem_bytes));
                s.queue.insert(0, QueueItem{ value: rem_u8, size: rsz }) catch {
                    JS_FreeValue(ctx, rem_u8);
                };
                s.queue_total_size += rsz;
            } else {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            }
        }
    }
    return commit_bytes;
}

fn getViewEffectiveBpe(ctx: *JSContext, view_obj: JSValue, bpe_hint: usize): usize {
    const is_dv = !isArrayBufferViewNonDataView(ctx, view_obj);
    if (is_dv) return 1;
    if (bpe_hint > 1) return bpe_hint;
    let bpe: usize = 1;
    const bpe_val = unsafe { JS_GetPropertyStr(ctx, view_obj, "BYTES_PER_ELEMENT") };
    if (!jsIsException(bpe_val) && !jsIsUndefined(bpe_val)) {
        let bpe_f: f64 = 1.0;
        if (JS_ToFloat64(ctx, &bpe_f, bpe_val) >= 0 && bpe_f >= 1.0) {
            bpe = @as(usize, @intFromFloat(bpe_f));
        }
    } else if (jsIsException(bpe_val)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
    }
    JS_FreeValue(ctx, bpe_val);
    if (bpe == 0) return 1;
    return bpe;
}

fn cloneAndRebuildHeadByobView(
    ctx: *JSContext,
    s: *ReadableStreamData,
    src_ptr: [*]u8!,
    src_sz: usize,
    view_off: usize,
    view_len: usize,
    view_bpe: usize,
) {
    if (s.byob_requests.items.len == 0) return;
    const cloned_ab = unsafe { JS_NewArrayBufferCopy(ctx, src_ptr, src_sz) };
    if (jsIsException(cloned_ab)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return;
    }
    const is_dv = !isArrayBufferViewNonDataView(ctx, s.byob_requests.items[0].view_obj);
    const bpe = if (is_dv) @as(usize, 1) else getViewEffectiveBpe(ctx, s.byob_requests.items[0].view_obj, view_bpe);
    const out_elems = if (is_dv) view_len else (view_len / bpe);
    const ctor = unsafe { JS_GetPropertyStr(ctx, s.byob_requests.items[0].view_obj, "constructor") };
    if (!jsIsException(ctor) && JS_IsFunction(ctx, ctor)) {
        let cargs: [3]JSValue = [
            cloned_ab,
            jsFloat(@as(f64, @floatFromInt(view_off))),
            jsFloat(@as(f64, @floatFromInt(out_elems))),
        ];
        const new_breq_view = JS_CallConstructor(ctx, ctor, 3, unsafe { @ptrCast(&cargs[0]) });
        if (!jsIsException(new_breq_view)) {
            JS_FreeValue(ctx, s.byob_requests.items[0].view_obj);
            s.byob_requests.items[0].view_obj = new_breq_view;
        } else {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        }
    } else if (jsIsException(ctor)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
    }
    JS_FreeValue(ctx, ctor);
    JS_FreeValue(ctx, cloned_ab);
}

fn makeViewSliceCopy(ctx: *JSContext, view: JSValue, byte_count: usize): JSValue {
    let off: usize = 0;
    let blen: usize = 0;
    let bpe: usize = 1;
    const ab = getViewByteInfo(ctx, view, &off, &blen, &bpe);
    if (jsIsException(ab)) return ab;
    defer JS_FreeValue(ctx, ab);
    if (!isTransferableAB(ctx, ab)) {
        return webidlThrowTypeError(ctx, "Cannot transfer ArrayBuffer");
    }
    let full_len: usize = 0;
    const full_ptr = JS_GetArrayBuffer(ctx, &full_len, ab);
    if (full_ptr == null) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return webidlThrowTypeError(ctx, "Detached ArrayBuffer");
    }
    const cloned_ab = unsafe { JS_NewArrayBufferCopy(ctx, full_ptr.?, full_len) };
    if (jsIsException(cloned_ab)) return cloned_ab;
    JS_DetachArrayBuffer(ctx, ab);

    if (bpe == 0) bpe = 1;
    const is_dv = !isArrayBufferViewNonDataView(ctx, view);
    const out_elems = if (is_dv) byte_count else (byte_count / bpe);
    const ctor = unsafe { JS_GetPropertyStr(ctx, view, "constructor") };
    if (jsIsException(ctor) || !JS_IsFunction(ctx, ctor)) {
        JS_FreeValue(ctx, ctor);
        JS_FreeValue(ctx, cloned_ab);
        return webidlThrowTypeError(ctx, "Invalid view constructor");
    }
    let args: [3]JSValue = [
        cloned_ab,
        jsFloat(@as(f64, @floatFromInt(off))),
        jsFloat(@as(f64, @floatFromInt(out_elems))),
    ];
    const new_view = JS_CallConstructor(ctx, ctor, 3, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, ctor);
    JS_FreeValue(ctx, cloned_ab);
    return new_view;
}

fn cloneChunkIfViewOrAB(ctx: *JSContext, chunk: JSValue): JSValue {
    let ab_len: usize = 0;
    if (ab_ptr := JS_GetArrayBuffer(ctx, &ab_len, chunk)) {
        return unsafe { JS_NewArrayBufferCopy(ctx, ab_ptr, ab_len) };
    }
    if (isAnyArrayBufferView(ctx, chunk)) {
        let off: usize = 0;
        let blen: usize = 0;
        let bpe: usize = 1;
        const ab = getViewByteInfo(ctx, chunk, &off, &blen, &bpe);
        if (jsIsException(ab)) return jsDupOrUndefined(ctx, chunk);
        let full_len: usize = 0;
        let cloned_ab = jsUndefined();
        if (full_ptr := JS_GetArrayBuffer(ctx, &full_len, ab)) {
            cloned_ab = unsafe { JS_NewArrayBufferCopy(ctx, full_ptr, full_len) };
        }
        JS_FreeValue(ctx, ab);
        if (jsIsUndefined(cloned_ab) || jsIsException(cloned_ab)) {
            JS_FreeValue(ctx, cloned_ab);
            return JS_DupValue(ctx, chunk);
        }
        if (bpe == 0) bpe = 1;
        const ctor = unsafe { JS_GetPropertyStr(ctx, chunk, "constructor") };
        let args: [3]JSValue = [
            cloned_ab,
            jsFloat(@as(f64, @floatFromInt(off))),
            jsFloat(@as(f64, @floatFromInt(blen / bpe))),
        ];
        const new_view = JS_CallConstructor(ctx, ctor, 3, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, ctor);
        JS_FreeValue(ctx, cloned_ab);
        if (jsIsException(new_view)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
            return JS_DupValue(ctx, chunk);
        }
        return new_view;
    }
    return JS_DupValue(ctx, chunk);
}

fn cloneAsUint8Array(ctx: *JSContext, view: JSValue): JSValue {
    if (!isAnyArrayBufferView(ctx, view)) return cloneChunkIfViewOrAB(ctx, view);
    let off: usize = 0;
    let blen: usize = 0;
    let bpe: usize = 1;
    const ab = getViewByteInfo(ctx, view, &off, &blen, &bpe);
    if (jsIsException(ab)) return cloneChunkIfViewOrAB(ctx, view);
    let full_len: usize = 0;
    let out = jsUndefined();
    if (full_ptr := JS_GetArrayBuffer(ctx, &full_len, ab)) {
        if (off + blen <= full_len) {
            out = unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(&full_ptr[off]), blen) };
        }
    }
    JS_FreeValue(ctx, ab);
    if (jsIsUndefined(out) || jsIsException(out)) {
        if (jsIsException(out)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        }
        return cloneChunkIfViewOrAB(ctx, view);
    }
    return out;
}

fn jsDupOrUndefined(ctx: *JSContext, v: JSValue): JSValue {
    return JS_DupValue(ctx, v);
}

// ---------------------------------------------------------------------------
// ReadableStream Internal Logic
// ---------------------------------------------------------------------------

fn rsGetData(ctx: *JSContext, obj: JSValue): (*ReadableStreamData)? {
    const ptr = webidlCheckBrand(ctx, obj, g_rs_class_id);
    if (ptr == null) return null;
    return unsafe { @as(*ReadableStreamData, @ptrCast(ptr.?)) };
}

fn rsGetDataRaw(obj: JSValue): (*ReadableStreamData)? {
    const ptr = JS_GetOpaque(obj, g_rs_class_id);
    if (ptr == null) return null;
    return unsafe { @as(*ReadableStreamData, @ptrCast(ptr.?)) };
}

fn rsClearQueue(ctx: *JSContext, data: *ReadableStreamData) {
    let i: usize = 0;
    while (i < data.queue.items.len) : (i += 1) {
        JS_FreeValue(ctx, data.queue.items[i].value);
    }
    data.queue.items.len = 0;
    data.queue_total_size = 0.0;
}

fn rsFinishClose(ctx: *JSContext, data: *ReadableStreamData) {
    if (data.state != .readable) return;
    data.state = .closed;
    if (!jsIsNull(data.reader_obj) && !jsIsUndefined(data.reader_obj)) {
        if (rptr := JS_GetOpaque(data.reader_obj, g_rs_reader_class_id)) {
            let rd = unsafe { @as(*RSDefaultReaderData, @ptrCast(rptr)) };
            if (!rd.closed_settled) {
                rd.closed_settled = true;
                resolveFnCall(ctx, rd.closed_resolve, jsUndefined());
            }
        } else if (bptr := JS_GetOpaque(data.reader_obj, g_rs_byob_reader_class_id)) {
            let brd = unsafe { @as(*RSBYOBReaderData, @ptrCast(bptr)) };
            if (!brd.closed_settled) {
                brd.closed_settled = true;
                resolveFnCall(ctx, brd.closed_resolve, jsUndefined());
            }
        }
    }
    let i: usize = 0;
    while (i < data.read_requests.items.len) : (i += 1) {
        const req = data.read_requests.items[i];
        const res = makeReadResult(ctx, jsUndefined(), true);
        resolveFnCall(ctx, req.resolve_fn, res);
        JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, req.resolve_fn);
        JS_FreeValue(ctx, req.reject_fn);
    }
    data.read_requests.items.len = 0;

    let j: usize = 0;
    while (j < data.byob_requests.items.len) {
        if (data.was_canceled) {
            const breq = data.byob_requests.orderedRemove(j).?;
            const res = makeReadResult(ctx, jsUndefined(), true);
            resolveFnCall(ctx, breq.resolve_fn, res);
            JS_FreeValue(ctx, res);
            JS_FreeValue(ctx, breq.view_obj);
            JS_FreeValue(ctx, breq.resolve_fn);
            JS_FreeValue(ctx, breq.reject_fn);
        } else if (data.byob_requests.items[j].is_auto_alloc) {
            if (!jsIsUndefined(data.byob_requests.items[j].resolve_fn)) {
                const res = makeReadResult(ctx, jsUndefined(), true);
                resolveFnCall(ctx, data.byob_requests.items[j].resolve_fn, res);
                JS_FreeValue(ctx, res);
                JS_FreeValue(ctx, data.byob_requests.items[j].resolve_fn);
                data.byob_requests.items[j].resolve_fn = jsUndefined();
            }
            if (!jsIsUndefined(data.byob_requests.items[j].reject_fn)) {
                JS_FreeValue(ctx, data.byob_requests.items[j].reject_fn);
                data.byob_requests.items[j].reject_fn = jsUndefined();
            }
            j += 1;
        } else {
            j += 1;
        }
    }
    if (data.byob_requests.items.len == 0) {
        rsInvalidatePendingByobReq(ctx, data);
    }
}

fn rsInvalidatePendingByobReq(ctx: *JSContext, data: *ReadableStreamData) {
    if (!jsIsNull(data.pending_byob_req_obj) && !jsIsUndefined(data.pending_byob_req_obj)) {
        if (rptr := JS_GetOpaque(data.pending_byob_req_obj, g_rs_byob_req_class_id)) {
            let br = unsafe { @as(*RSBYOBRequestData, @ptrCast(rptr)) };
            JS_FreeValue(ctx, br.controller_obj);
            br.controller_obj = jsNull();
            JS_FreeValue(ctx, br.view_obj);
            br.view_obj = jsNull();
        }
        JS_FreeValue(ctx, data.pending_byob_req_obj);
        data.pending_byob_req_obj = jsNull();
    }
}

fn rsErrorInternal(ctx: *JSContext, data: *ReadableStreamData, err_val: JSValue) {
    if (data.state != .readable) return;
    data.state = .errored;
    JS_FreeValue(ctx, data.stored_error);
    data.stored_error = JS_DupValue(ctx, err_val);
    rsClearQueue(ctx, data);
    if (!jsIsNull(data.reader_obj) && !jsIsUndefined(data.reader_obj)) {
        if (rptr := JS_GetOpaque(data.reader_obj, g_rs_reader_class_id)) {
            let rd = unsafe { @as(*RSDefaultReaderData, @ptrCast(rptr)) };
            if (!rd.closed_settled) {
                rd.closed_settled = true;
                resolveFnCall(ctx, rd.closed_reject, err_val);
                markPromiseHandled(ctx, rd.closed_promise);
            }
        } else if (bptr := JS_GetOpaque(data.reader_obj, g_rs_byob_reader_class_id)) {
            let brd = unsafe { @as(*RSBYOBReaderData, @ptrCast(bptr)) };
            if (!brd.closed_settled) {
                brd.closed_settled = true;
                resolveFnCall(ctx, brd.closed_reject, err_val);
                markPromiseHandled(ctx, brd.closed_promise);
            }
        }
    }
    let i: usize = 0;
    while (i < data.read_requests.items.len) : (i += 1) {
        const req = data.read_requests.items[i];
        resolveFnCall(ctx, req.reject_fn, err_val);
        JS_FreeValue(ctx, req.resolve_fn);
        JS_FreeValue(ctx, req.reject_fn);
    }
    data.read_requests.items.len = 0;

    let j: usize = 0;
    while (j < data.byob_requests.items.len) : (j += 1) {
        const breq = data.byob_requests.items[j];
        resolveFnCall(ctx, breq.reject_fn, err_val);
        JS_FreeValue(ctx, breq.view_obj);
        JS_FreeValue(ctx, breq.resolve_fn);
        JS_FreeValue(ctx, breq.reject_fn);
    }
    data.byob_requests.items.len = 0;
    rsInvalidatePendingByobReq(ctx, data);
}

@c fn qjs_rs_pull_fulfilled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const stream_obj = unsafe { func_data[0] };
    const data_opt = rsGetDataRaw(stream_obj);
    if (data_opt == null) return jsUndefined();
    let data = data_opt.?;
    data.pulling = false;
    if (data.pull_again) {
        data.pull_again = false;
        rsCallPullIfNeeded(ctx, stream_obj, data);
    }
    return jsUndefined();
}

@c fn qjs_rs_pull_rejected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const stream_obj = unsafe { func_data[0] };
    const data_opt = rsGetDataRaw(stream_obj);
    if (data_opt == null) return jsUndefined();
    let data = data_opt.?;
    data.pulling = false;
    const err_val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    rsErrorInternal(ctx, data, err_val);
    return jsUndefined();
}

fn rsCallPullIfNeeded(ctx: *JSContext, stream_obj: JSValue, data: *ReadableStreamData) {
    if (!data.started || data.state != .readable || data.close_requested) return;
    if (!JS_IsFunction(ctx, data.pull_fn)) return;
    const desired = data.high_water_mark - data.queue_total_size;
    const has_requests = data.read_requests.items.len > 0 || data.byob_requests.items.len > 0;
    if (desired <= 0.0 && !has_requests) return;
    if (data.pulling) {
        data.pull_again = true;
        return;
    }
    data.pulling = true;
    const res = callFn1(ctx, data.pull_fn, data.underlying_source, data.controller_obj);
    let pull_prom = jsUndefined();
    if (jsIsException(res)) {
        const exc = JS_GetException(ctx);
        pull_prom = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
    } else {
        pull_prom = promiseResolveVal(ctx, res);
        JS_FreeValue(ctx, res);
    }
    let fdata: [1]JSValue = [stream_obj];
    const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_rs_pull_fulfilled, "", 1, 0, 1, @ptrCast(&fdata[0])) };
    const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_rs_pull_rejected, "", 1, 0, 1, @ptrCast(&fdata[0])) };
    const chained = promiseThen(ctx, pull_prom, on_ok, on_err);
    JS_FreeValue(ctx, chained);
    JS_FreeValue(ctx, on_ok);
    JS_FreeValue(ctx, on_err);
    JS_FreeValue(ctx, pull_prom);
}

@c fn qjs_rs_start_fulfilled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const stream_obj = unsafe { func_data[0] };
    const data_opt = rsGetDataRaw(stream_obj);
    if (data_opt == null) return jsUndefined();
    let data = data_opt.?;
    data.started = true;
    rsCallPullIfNeeded(ctx, stream_obj, data);
    return jsUndefined();
}

@c fn qjs_rs_start_rejected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const stream_obj = unsafe { func_data[0] };
    const data_opt = rsGetDataRaw(stream_obj);
    if (data_opt == null) return jsUndefined();
    let data = data_opt.?;
    const err_val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    rsErrorInternal(ctx, data, err_val);
    return jsUndefined();
}

@c fn qjs_rs_return_undefined(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = this_val; * = argc; * = argv;
    return jsUndefined();
}

fn rsCancelInternal(ctx: *JSContext, data: *ReadableStreamData, reason: JSValue): JSValue {
    data.disturbed = true;
    data.was_canceled = true;
    if (data.state == .closed) return promiseResolveVal(ctx, jsUndefined());
    if (data.state == .errored) return promiseRejectVal(ctx, data.stored_error);
    rsClearQueue(ctx, data);
    rsFinishClose(ctx, data);
    if (JS_IsFunction(ctx, data.cancel_fn)) {
        const res = callFn1(ctx, data.cancel_fn, data.underlying_source, reason);
        if (jsIsException(res)) {
            const exc = JS_GetException(ctx);
            const rej = promiseRejectVal(ctx, exc);
            JS_FreeValue(ctx, exc);
            return rej;
        }
        const prom = promiseResolveVal(ctx, res);
        JS_FreeValue(ctx, res);
        const ret_undef = unsafe { JS_NewCFunction2(ctx, qjs_rs_return_undefined, "", 0, 0, 0) };
        const out = promiseThen(ctx, prom, ret_undef, jsUndefined());
        JS_FreeValue(ctx, ret_undef);
        JS_FreeValue(ctx, prom);
        return out;
    }
    return promiseResolveVal(ctx, jsUndefined());
}

// ---------------------------------------------------------------------------
// ReadableStream GC & Finalizer
// ---------------------------------------------------------------------------

@c fn qjs_rs_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_rs_class_id);
    if (ptr == null) return;
    const data = unsafe { @as(*ReadableStreamData, @ptrCast(ptr.?)) };
    JS_MarkValue(rt, data.underlying_source, mark_func);
    JS_MarkValue(rt, data.pull_fn, mark_func);
    JS_MarkValue(rt, data.cancel_fn, mark_func);
    JS_MarkValue(rt, data.size_fn, mark_func);
    JS_MarkValue(rt, data.controller_obj, mark_func);
    JS_MarkValue(rt, data.reader_obj, mark_func);
    JS_MarkValue(rt, data.stored_error, mark_func);
    JS_MarkValue(rt, data.pending_byob_req_obj, mark_func);
    let i: usize = 0;
    while (i < data.queue.items.len) : (i += 1) {
        JS_MarkValue(rt, data.queue.items[i].value, mark_func);
    }
    let j: usize = 0;
    while (j < data.read_requests.items.len) : (j += 1) {
        JS_MarkValue(rt, data.read_requests.items[j].resolve_fn, mark_func);
        JS_MarkValue(rt, data.read_requests.items[j].reject_fn, mark_func);
    }
    let k: usize = 0;
    while (k < data.byob_requests.items.len) : (k += 1) {
        JS_MarkValue(rt, data.byob_requests.items[k].view_obj, mark_func);
        JS_MarkValue(rt, data.byob_requests.items[k].resolve_fn, mark_func);
        JS_MarkValue(rt, data.byob_requests.items[k].reject_fn, mark_func);
    }
}

@c fn qjs_rs_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_rs_class_id);
    if (ptr == null) return;
    let data = unsafe { @as(*ReadableStreamData, @ptrCast(ptr.?)) };
    JS_FreeValueRT(rt, data.underlying_source);
    JS_FreeValueRT(rt, data.pull_fn);
    JS_FreeValueRT(rt, data.cancel_fn);
    JS_FreeValueRT(rt, data.size_fn);
    JS_FreeValueRT(rt, data.controller_obj);
    JS_FreeValueRT(rt, data.reader_obj);
    JS_FreeValueRT(rt, data.stored_error);
    JS_FreeValueRT(rt, data.pending_byob_req_obj);
    let i: usize = 0;
    while (i < data.queue.items.len) : (i += 1) {
        JS_FreeValueRT(rt, data.queue.items[i].value);
    }
    data.queue.deinit();
    let j: usize = 0;
    while (j < data.read_requests.items.len) : (j += 1) {
        JS_FreeValueRT(rt, data.read_requests.items[j].resolve_fn);
        JS_FreeValueRT(rt, data.read_requests.items[j].reject_fn);
    }
    data.read_requests.deinit();
    let k: usize = 0;
    while (k < data.byob_requests.items.len) : (k += 1) {
        JS_FreeValueRT(rt, data.byob_requests.items[k].view_obj);
        JS_FreeValueRT(rt, data.byob_requests.items[k].resolve_fn);
        JS_FreeValueRT(rt, data.byob_requests.items[k].reject_fn);
    }
    data.byob_requests.deinit();
    // QuickJS GC finalizer releases opaque Stream state.
    unsafe { std.heap.c_allocator.destroy(data); }
    * = JS_SetOpaque(val, null);
}

// ---------------------------------------------------------------------------
// ReadableStreamDefaultController
// ---------------------------------------------------------------------------

@c fn qjs_rs_ctrl_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_rs_ctrl_class_id);
    if (ptr == null) return;
    const data = unsafe { @as(*RSDefaultControllerData, @ptrCast(ptr.?)) };
    JS_MarkValue(rt, data.stream_obj, mark_func);
}

@c fn qjs_rs_ctrl_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_rs_ctrl_class_id);
    if (ptr == null) return;
    let data = unsafe { @as(*RSDefaultControllerData, @ptrCast(ptr.?)) };
    JS_FreeValueRT(rt, data.stream_obj);
    // QuickJS GC finalizer releases opaque Stream state.
    unsafe { std.heap.c_allocator.destroy(data); }
    * = JS_SetOpaque(val, null);
}

@c fn qjs_rs_ctrl_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_rs_ctrl_get_desired_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_rs_ctrl_class_id);
    if (ptr == null) return jsException();
    const ctrl = unsafe { @as(*RSDefaultControllerData, @ptrCast(ptr.?)) };
    const sdata_opt = rsGetDataRaw(ctrl.stream_obj);
    if (sdata_opt == null) return jsNull();
    const s = sdata_opt.?;
    if (s.state == .errored) return jsNull();
    if (s.state == .closed) return jsFloat(0.0);
    return jsFloat(s.high_water_mark - s.queue_total_size);
}

@c fn qjs_rs_ctrl_enqueue(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_rs_ctrl_class_id);
    if (ptr == null) return jsException();
    const ctrl = unsafe { @as(*RSDefaultControllerData, @ptrCast(ptr.?)) };
    const sdata_opt = rsGetDataRaw(ctrl.stream_obj);
    if (sdata_opt == null) return webidlThrowTypeError(ctx, "Invalid controller");
    let s = sdata_opt.?;
    if (s.close_requested || s.state != .readable) {
        return webidlThrowTypeError(ctx, "Cannot enqueue into a closed or errored ReadableStream");
    }
    const chunk = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    if (s.read_requests.items.len > 0) {
        const req = s.read_requests.orderedRemove(0).?;
        const res = makeReadResultForStream(ctx, ctrl.stream_obj, chunk, false);
        resolveFnCall(ctx, req.resolve_fn, res);
        JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, req.resolve_fn);
        JS_FreeValue(ctx, req.reject_fn);
        rsCallPullIfNeeded(ctx, ctrl.stream_obj, s);
        return jsUndefined();
    }
    let chunk_size: f64 = 1.0;
    if (!computeChunkSize(ctx, s.size_fn, chunk, &chunk_size)) {
        const exc = JS_GetException(ctx);
        rsErrorInternal(ctx, s, exc);
        return JS_Throw(ctx, exc);
    }
    if (s.state != .readable) return jsUndefined();
    s.queue.push(QueueItem{
        value: JS_DupValue(ctx, chunk),
        size: chunk_size,
    }) catch return webidlThrowTypeError(ctx, "Out of memory");
    s.queue_total_size += chunk_size;
    rsCallPullIfNeeded(ctx, ctrl.stream_obj, s);
    return jsUndefined();
}

@c fn qjs_rs_ctrl_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_rs_ctrl_class_id);
    if (ptr == null) return jsException();
    const ctrl = unsafe { @as(*RSDefaultControllerData, @ptrCast(ptr.?)) };
    const sdata_opt = rsGetDataRaw(ctrl.stream_obj);
    if (sdata_opt == null) return webidlThrowTypeError(ctx, "Invalid controller");
    let s = sdata_opt.?;
    if (s.close_requested || s.state != .readable) {
        return webidlThrowTypeError(ctx, "Cannot close a ReadableStream that is not readable");
    }
    if (s.queue.items.len == 0 && s.byob_requests.items.len > 0) {
        const head_breq = s.byob_requests.items[0];
        if (head_breq.filled_bytes > 0) {
            let hoff: usize = 0;
            let hblen: usize = 0;
            let hbpe: usize = 1;
            const hab = getViewByteInfo(ctx, head_breq.view_obj, &hoff, &hblen, &hbpe);
            if (!jsIsException(hab)) {
                JS_FreeValue(ctx, hab);
            } else {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            }
            const eff_bpe = if (hbpe > 0 && isArrayBufferViewNonDataView(ctx, head_breq.view_obj)) hbpe else 1;
            if ((head_breq.filled_bytes % eff_bpe) != 0) {
                const err_obj = makeTypeErrorObj(ctx, "Insufficient bytes to fill elements in the given buffer");
                rsErrorInternal(ctx, s, err_obj);
                JS_FreeValue(ctx, err_obj);
                return webidlThrowTypeError(ctx, "Insufficient bytes to fill elements in the given buffer");
            }
        }
    }
    s.close_requested = true;
    if (s.queue.items.len == 0) {
        rsFinishClose(ctx, s);
    }
    return jsUndefined();
}

@c fn qjs_rs_ctrl_error(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_rs_ctrl_class_id);
    if (ptr == null) return jsException();
    const ctrl = unsafe { @as(*RSDefaultControllerData, @ptrCast(ptr.?)) };
    const sdata_opt = rsGetDataRaw(ctrl.stream_obj);
    if (sdata_opt == null) return jsUndefined();
    let s = sdata_opt.?;
    if (s.state != .readable) return jsUndefined();
    const err_val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    rsErrorInternal(ctx, s, err_val);
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// ReadableByteStreamController & ReadableStreamBYOBRequest
// ---------------------------------------------------------------------------

@c fn qjs_rs_byte_ctrl_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_rs_byte_ctrl_class_id);
    if (ptr == null) return;
    const data = unsafe { @as(*RSByteControllerData, @ptrCast(ptr.?)) };
    JS_MarkValue(rt, data.stream_obj, mark_func);
}

@c fn qjs_rs_byte_ctrl_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_rs_byte_ctrl_class_id);
    if (ptr == null) return;
    let data = unsafe { @as(*RSByteControllerData, @ptrCast(ptr.?)) };
    JS_FreeValueRT(rt, data.stream_obj);
    // QuickJS GC finalizer releases opaque Stream state.
    unsafe { std.heap.c_allocator.destroy(data); }
    * = JS_SetOpaque(val, null);
}

@c fn qjs_rs_byob_req_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_rs_byob_req_class_id);
    if (ptr == null) return;
    const data = unsafe { @as(*RSBYOBRequestData, @ptrCast(ptr.?)) };
    JS_MarkValue(rt, data.controller_obj, mark_func);
    JS_MarkValue(rt, data.view_obj, mark_func);
}

@c fn qjs_rs_byob_req_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_rs_byob_req_class_id);
    if (ptr == null) return;
    let data = unsafe { @as(*RSBYOBRequestData, @ptrCast(ptr.?)) };
    JS_FreeValueRT(rt, data.controller_obj);
    JS_FreeValueRT(rt, data.view_obj);
    // QuickJS GC finalizer releases opaque Stream state.
    unsafe { std.heap.c_allocator.destroy(data); }
    * = JS_SetOpaque(val, null);
}

@c fn qjs_rs_byte_ctrl_get_byob_req(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_rs_byte_ctrl_class_id);
    if (ptr == null) return jsException();
    const ctrl = unsafe { @as(*RSByteControllerData, @ptrCast(ptr.?)) };
    const sdata_opt = rsGetDataRaw(ctrl.stream_obj);
    if (sdata_opt == null) return jsNull();
    let s = sdata_opt.?;
    if (!jsIsNull(s.pending_byob_req_obj) && !jsIsUndefined(s.pending_byob_req_obj)) {
        return JS_DupValue(ctx, s.pending_byob_req_obj);
    }
    if (s.byob_requests.items.len > 0) {
        const breq = s.byob_requests.items[0];
        const req_obj = JS_NewObjectClass(ctx, g_rs_byob_req_class_id);
        if (jsIsException(req_obj)) return req_obj;
        // QuickJS opaque Stream state; released in GC finalizer.
        let bdata = unsafe { std.heap.c_allocator.create(RSBYOBRequestData) } catch {
            JS_FreeValue(ctx, req_obj);
            return webidlThrowTypeError(ctx, "Out of memory");
        };
        let req_view = JS_DupValue(ctx, breq.view_obj);
        let voff: usize = 0;
        let vlen: usize = 0;
        let vbpe: usize = 1;
        const vab = getViewByteInfo(ctx, breq.view_obj, &voff, &vlen, &vbpe);
        if (!jsIsException(vab)) {
            const rem_bytes = if (vlen > breq.filled_bytes) (vlen - breq.filled_bytes) else 0;
            const g = JS_GetGlobalObject(ctx);
            const u8_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Uint8Array") };
            JS_FreeValue(ctx, g);
            let u8_args: [3]JSValue = [vab, jsFloat(@as(f64, @floatFromInt(voff + breq.filled_bytes))), jsFloat(@as(f64, @floatFromInt(rem_bytes)))];
            const sub_v = JS_CallConstructor(ctx, u8_ctor, 3, unsafe { @ptrCast(&u8_args[0]) });
            JS_FreeValue(ctx, u8_ctor);
            if (!jsIsException(sub_v)) {
                JS_FreeValue(ctx, req_view);
                req_view = sub_v;
            } else {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            }
            JS_FreeValue(ctx, vab);
        } else {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        }
        bdata.* = RSBYOBRequestData{
            controller_obj: JS_DupValue(ctx, this_val),
            view_obj: req_view,
        };
        * = JS_SetOpaque(req_obj, bdata);
        s.pending_byob_req_obj = JS_DupValue(ctx, req_obj);
        return req_obj;
    }
    return jsNull();
}

@c fn qjs_rs_byte_ctrl_get_desired_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_rs_byte_ctrl_class_id);
    if (ptr == null) return jsException();
    const ctrl = unsafe { @as(*RSByteControllerData, @ptrCast(ptr.?)) };
    const sdata_opt = rsGetDataRaw(ctrl.stream_obj);
    if (sdata_opt == null) return jsNull();
    const s = sdata_opt.?;
    if (s.state == .errored) return jsNull();
    if (s.state == .closed) return jsFloat(0.0);
    return jsFloat(s.high_water_mark - s.queue_total_size);
}

@c fn qjs_rs_byte_ctrl_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_rs_byte_ctrl_class_id);
    if (ptr == null) return jsException();
    const ctrl = unsafe { @as(*RSByteControllerData, @ptrCast(ptr.?)) };
    const sdata_opt = rsGetDataRaw(ctrl.stream_obj);
    if (sdata_opt == null) return webidlThrowTypeError(ctx, "Invalid controller");
    let s = sdata_opt.?;
    if (s.close_requested || s.state != .readable) {
        return webidlThrowTypeError(ctx, "Cannot close a ReadableStream that is not readable");
    }
    if (s.queue.items.len == 0 && s.byob_requests.items.len > 0) {
        const head_breq = s.byob_requests.items[0];
        if (head_breq.filled_bytes > 0) {
            let hoff: usize = 0;
            let hblen: usize = 0;
            let hbpe: usize = 1;
            const hab = getViewByteInfo(ctx, head_breq.view_obj, &hoff, &hblen, &hbpe);
            if (!jsIsException(hab)) {
                JS_FreeValue(ctx, hab);
            } else {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            }
            const eff_bpe = if (hbpe > 0 && isArrayBufferViewNonDataView(ctx, head_breq.view_obj)) hbpe else 1;
            if ((head_breq.filled_bytes % eff_bpe) != 0) {
                const err_obj = makeTypeErrorObj(ctx, "Insufficient bytes to fill elements in the given buffer");
                rsErrorInternal(ctx, s, err_obj);
                JS_FreeValue(ctx, err_obj);
                return webidlThrowTypeError(ctx, "Insufficient bytes to fill elements in the given buffer");
            }
        }
    }
    s.close_requested = true;
    if (s.queue.items.len == 0) {
        rsFinishClose(ctx, s);
    }
    return jsUndefined();
}

fn copyBytesIntoViewAtOffset(
    ctx: *JSContext,
    dst_view: JSValue,
    dst_filled: usize,
    src_chunk: JSValue,
    out_remainder: *JSValue,
    out_copied: *usize,
    out_dst_blen: *usize,
): bool {
    out_remainder.* = jsUndefined();
    out_copied.* = 0;
    out_dst_blen.* = 0;

    let dst_off: usize = 0;
    let dst_len: usize = 0;
    let dst_bpe: usize = 1;
    const dst_ab = getViewByteInfo(ctx, dst_view, &dst_off, &dst_len, &dst_bpe);
    if (jsIsException(dst_ab)) return false;
    defer JS_FreeValue(ctx, dst_ab);
    if (!isTransferableAB(ctx, dst_ab)) {
        * = webidlThrowTypeError(ctx, "Cannot fill a non-transferable or detached ArrayBuffer");
        return false;
    }
    out_dst_blen.* = dst_len;

    let src_off: usize = 0;
    let src_len: usize = 0;
    let src_bpe: usize = 1;
    let src_ab = jsUndefined();
    let ab_len: usize = 0;
    if (ab_p := JS_GetArrayBuffer(ctx, &ab_len, src_chunk)) {
        * = ab_p;
        src_ab = JS_DupValue(ctx, src_chunk);
        src_off = 0;
        src_len = ab_len;
    } else {
        src_ab = getViewByteInfo(ctx, src_chunk, &src_off, &src_len, &src_bpe);
        if (jsIsException(src_ab)) return false;
    }
    defer JS_FreeValue(ctx, src_ab);

    let dst_full_len: usize = 0;
    const dst_ptr_opt = JS_GetArrayBuffer(ctx, &dst_full_len, dst_ab);
    let src_full_len: usize = 0;
    const src_ptr_opt = JS_GetArrayBuffer(ctx, &src_full_len, src_ab);
    if (dst_ptr_opt == null || src_ptr_opt == null) {
        * = webidlThrowTypeError(ctx, "Detached ArrayBuffer");
        return false;
    }
    const dst_ptr = dst_ptr_opt.?;
    const src_ptr = src_ptr_opt.?;
    const avail = if (dst_len > dst_filled) (dst_len - dst_filled) else 0;
    const n_copy = if (avail < src_len) avail else src_len;
    if (n_copy > 0) {
        const write_off = dst_off + dst_filled;
        unsafe {
            @memcpy(dst_ptr[write_off .. write_off + n_copy], src_ptr[src_off .. src_off + n_copy]);
        }
    }
    if (n_copy < src_len) {
        const rem_len = src_len - n_copy;
        const g = JS_GetGlobalObject(ctx);
        const u8_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Uint8Array") };
        JS_FreeValue(ctx, g);
        let u8_args: [3]JSValue = [
            src_ab,
            jsFloat(@as(f64, @floatFromInt(src_off + n_copy))),
            jsFloat(@as(f64, @floatFromInt(rem_len))),
        ];
        out_remainder.* = JS_CallConstructor(ctx, u8_ctor, 3, unsafe { @ptrCast(&u8_args[0]) });
        JS_FreeValue(ctx, u8_ctor);
    } else {
        out_remainder.* = jsUndefined();
    }
    out_copied.* = n_copy;
    return true;
}

@c fn qjs_rs_byte_ctrl_enqueue(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_rs_byte_ctrl_class_id);
    if (ptr == null) return jsException();
    const ctrl = unsafe { @as(*RSByteControllerData, @ptrCast(ptr.?)) };
    const sdata_opt = rsGetDataRaw(ctrl.stream_obj);
    if (sdata_opt == null) return webidlThrowTypeError(ctx, "Invalid controller");
    let s = sdata_opt.?;
    if (s.close_requested || s.state != .readable) {
        return webidlThrowTypeError(ctx, "Cannot enqueue into a closed or errored ReadableStream");
    }
    const chunk = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    if (!isAnyArrayBufferView(ctx, chunk)) {
        return webidlThrowTypeError(ctx, "chunk must be an ArrayBufferView");
    }
    let coff: usize = 0;
    let cblen: usize = 0;
    let cbpe: usize = 1;
    const chunk_ab = getViewByteInfo(ctx, chunk, &coff, &cblen, &cbpe);
    if (jsIsException(chunk_ab)) return chunk_ab;
    const chunk_tr = isTransferableAB(ctx, chunk_ab);
    if (!chunk_tr) {
        JS_FreeValue(ctx, chunk_ab);
        return webidlThrowTypeError(ctx, "chunk ArrayBuffer is detached or non-transferable");
    }
    if (cblen == 0) {
        JS_FreeValue(ctx, chunk_ab);
        return webidlThrowTypeError(ctx, "Cannot enqueue a zero-length ArrayBufferView");
    }

    const cloned_chunk = cloneChunkIfViewOrAB(ctx, chunk);
    JS_DetachArrayBuffer(ctx, chunk_ab);
    JS_FreeValue(ctx, chunk_ab);

    while (s.byob_requests.items.len > 0 && s.byob_requests.items[0].is_auto_alloc) {
        rsInvalidatePendingByobReq(ctx, s);
        const auto_breq = s.byob_requests.orderedRemove(0).?;
        JS_FreeValue(ctx, auto_breq.view_obj);
        if (!jsIsUndefined(auto_breq.resolve_fn)) {
            let u8_chunk = cloned_chunk;
            let qoff: usize = 0;
            let qlen: usize = 0;
            let qbpe: usize = 1;
            const qab = getViewByteInfo(ctx, cloned_chunk, &qoff, &qlen, &qbpe);
            if (!jsIsException(qab)) {
                const g = JS_GetGlobalObject(ctx);
                const u8_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Uint8Array") };
                JS_FreeValue(ctx, g);
                let u8_args: [3]JSValue = [qab, jsFloat(@as(f64, @floatFromInt(qoff))), jsFloat(@as(f64, @floatFromInt(qlen)))];
                const nv = JS_CallConstructor(ctx, u8_ctor, 3, unsafe { @ptrCast(&u8_args[0]) });
                JS_FreeValue(ctx, u8_ctor);
                if (!jsIsException(nv)) {
                    JS_FreeValue(ctx, cloned_chunk);
                    u8_chunk = nv;
                }
            }
            JS_FreeValue(ctx, qab);
            const res = makeReadResult(ctx, u8_chunk, false);
            JS_FreeValue(ctx, u8_chunk);
            resolveFnCall(ctx, auto_breq.resolve_fn, res);
            JS_FreeValue(ctx, res);
            JS_FreeValue(ctx, auto_breq.resolve_fn);
            JS_FreeValue(ctx, auto_breq.reject_fn);
            rsCallPullIfNeeded(ctx, ctrl.stream_obj, s);
            return jsUndefined();
        }
        JS_FreeValue(ctx, auto_breq.resolve_fn);
        JS_FreeValue(ctx, auto_breq.reject_fn);
    }

    while (s.byob_requests.items.len > 0 && s.read_requests.items.len > 0 && jsIsUndefined(s.byob_requests.items[0].resolve_fn)) {
        const rel_breq = s.byob_requests.orderedRemove(0).?;
        rsInvalidatePendingByobReq(ctx, s);
        if (rel_breq.filled_bytes > 0) {
            rsEnqueueViewPrefixToQueue(ctx, s, rel_breq.view_obj, rel_breq.filled_bytes);
            rsDrainQueueToDefaultReads(ctx, s);
        }
        JS_FreeValue(ctx, rel_breq.view_obj);
        JS_FreeValue(ctx, rel_breq.resolve_fn);
        JS_FreeValue(ctx, rel_breq.reject_fn);
    }

    if (s.byob_requests.items.len > 0) {
        // Verify head pull-into descriptor buffer is not detached before proceeding
        const head_breq = s.byob_requests.items[0];
        let hoff: usize = 0;
        let hblen: usize = 0;
        let hbpe: usize = 1;
        const head_ab = getViewByteInfo(ctx, head_breq.view_obj, &hoff, &hblen, &hbpe);
        if (jsIsException(head_ab)) {
            JS_FreeValue(ctx, cloned_chunk);
            return head_ab;
        }
        const head_tr = isTransferableAB(ctx, head_ab);
        JS_FreeValue(ctx, head_ab);
        if (!head_tr) {
            JS_FreeValue(ctx, cloned_chunk);
            return webidlThrowTypeError(ctx, "Cannot enqueue into a detached BYOB request buffer");
        }

        let pending_resolutions = ManagedVec<ByobReadRequest>.init(std.heap.c_allocator);
        let pending_vals = ManagedVec<JSValue>.init(std.heap.c_allocator);
        let pending_errs = ManagedVec<bool>.init(std.heap.c_allocator);

        let cur_chunk = cloned_chunk;
        while (!jsIsUndefined(cur_chunk) && s.byob_requests.items.len > 0) {
            let rem = jsUndefined();
            let n_copied: usize = 0;
            let dst_blen: usize = 0;
            const cur_filled = s.byob_requests.items[0].filled_bytes;
            const ok = copyBytesIntoViewAtOffset(
                ctx,
                s.byob_requests.items[0].view_obj,
                cur_filled,
                cur_chunk,
                &rem,
                &n_copied,
                &dst_blen,
            );
            JS_FreeValue(ctx, cur_chunk);
            cur_chunk = rem;
            if (!ok) {
                const exc = JS_GetException(ctx);
                const removed = s.byob_requests.orderedRemove(0).?;
                pending_resolutions.push(removed) catch {};
                pending_vals.push(exc) catch {};
                pending_errs.push(true) catch {};
                continue;
            }
            s.byob_requests.items[0].filled_bytes = cur_filled + n_copied;
            const total_filled = s.byob_requests.items[0].filled_bytes;
            if (total_filled >= s.byob_requests.items[0].min_bytes || total_filled >= dst_blen) {
                const removed = s.byob_requests.orderedRemove(0).?;
                const commit_bytes = enqueueOddRemainder(ctx, s, removed.view_obj, total_filled);
                const filled_view = makeViewSliceCopy(ctx, removed.view_obj, commit_bytes);
                if (jsIsException(filled_view)) {
                    const exc = JS_GetException(ctx);
                    pending_resolutions.push(removed) catch {};
                    pending_vals.push(exc) catch {};
                    pending_errs.push(true) catch {};
                } else {
                    pending_resolutions.push(removed) catch {};
                    pending_vals.push(filled_view) catch {};
                    pending_errs.push(false) catch {};
                }
            } else {
                let breq_off: usize = 0;
                let breq_len: usize = 0;
                let breq_bpe: usize = 1;
                const breq_ab = getViewByteInfo(ctx, s.byob_requests.items[0].view_obj, &breq_off, &breq_len, &breq_bpe);
                if (!jsIsException(breq_ab)) {
                    let breq_ab_sz: usize = 0;
                    const breq_ab_ptr = JS_GetArrayBuffer(ctx, &breq_ab_sz, breq_ab);
                    if (breq_ab_ptr != null) {
                        cloneAndRebuildHeadByobView(ctx, s, breq_ab_ptr.?, breq_ab_sz, breq_off, breq_len, breq_bpe);
                    }
                    JS_DetachArrayBuffer(ctx, breq_ab);
                    JS_FreeValue(ctx, breq_ab);
                } else {
                    const exc = JS_GetException(ctx);
                    JS_FreeValue(ctx, exc);
                }
            }
        }
        rsInvalidatePendingByobReq(ctx, s);

        let ri: usize = 0;
        let enqueued_released = false;
        while (ri < pending_resolutions.items.len) : (ri += 1) {
            const breq = pending_resolutions.items[ri];
            const val = pending_vals.items[ri];
            if (jsIsUndefined(breq.resolve_fn)) {
                if (!pending_errs.items[ri]) {
                    rsEnqueueViewPrefixToQueue(ctx, s, val, 0xFFFFFFFF);
                    enqueued_released = true;
                }
            } else if (pending_errs.items[ri]) {
                resolveFnCall(ctx, breq.reject_fn, val);
            } else {
                const res = makeReadResult(ctx, val, false);
                resolveFnCall(ctx, breq.resolve_fn, res);
                JS_FreeValue(ctx, res);
            }
            JS_FreeValue(ctx, val);
            JS_FreeValue(ctx, breq.view_obj);
            JS_FreeValue(ctx, breq.resolve_fn);
            JS_FreeValue(ctx, breq.reject_fn);
        }
        if (enqueued_released) {
            rsDrainQueueToByobRequests(ctx, s);
        }

        if (!jsIsUndefined(cur_chunk)) {
            let off: usize = 0;
            let rlen: usize = 0;
            let rbpe: usize = 1;
            const rab = getViewByteInfo(ctx, cur_chunk, &off, &rlen, &rbpe);
            JS_FreeValue(ctx, rab);
            const rsz = @as(f64, @floatFromInt(rlen));
            s.queue.push(QueueItem{ value: cur_chunk, size: rsz }) catch {
                JS_FreeValue(ctx, cur_chunk);
                return webidlThrowTypeError(ctx, "Out of memory");
            };
            s.queue_total_size += rsz;
        }
        rsDrainQueueToDefaultReads(ctx, s);
        rsCallPullIfNeeded(ctx, ctrl.stream_obj, s);
        return jsUndefined();
    }
    // Convert to Uint8Array for default reader / queue
    let u8_chunk = cloned_chunk;
    let qoff: usize = 0;
    let qlen: usize = 0;
    let qbpe: usize = 1;
    const qab = getViewByteInfo(ctx, cloned_chunk, &qoff, &qlen, &qbpe);
    if (!jsIsException(qab)) {
        const g = JS_GetGlobalObject(ctx);
        const u8_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Uint8Array") };
        JS_FreeValue(ctx, g);
        let u8_args: [3]JSValue = [qab, jsFloat(@as(f64, @floatFromInt(qoff))), jsFloat(@as(f64, @floatFromInt(qlen)))];
        const nv = JS_CallConstructor(ctx, u8_ctor, 3, unsafe { @ptrCast(&u8_args[0]) });
        JS_FreeValue(ctx, u8_ctor);
        if (!jsIsException(nv)) {
            JS_FreeValue(ctx, cloned_chunk);
            u8_chunk = nv;
        }
    }
    JS_FreeValue(ctx, qab);

    if (s.read_requests.items.len > 0) {
        const req = s.read_requests.orderedRemove(0).?;
        const res = makeReadResult(ctx, u8_chunk, false);
        JS_FreeValue(ctx, u8_chunk);
        resolveFnCall(ctx, req.resolve_fn, res);
        JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, req.resolve_fn);
        JS_FreeValue(ctx, req.reject_fn);
        rsCallPullIfNeeded(ctx, ctrl.stream_obj, s);
        return jsUndefined();
    }
    const sz = @as(f64, @floatFromInt(qlen));
    s.queue.push(QueueItem{
        value: u8_chunk,
        size: sz,
    }) catch {
        JS_FreeValue(ctx, u8_chunk);
        return webidlThrowTypeError(ctx, "Out of memory");
    };
    s.queue_total_size += sz;
    rsCallPullIfNeeded(ctx, ctrl.stream_obj, s);
    return jsUndefined();
}

@c fn qjs_rs_byte_ctrl_error(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_rs_byte_ctrl_class_id);
    if (ptr == null) return jsException();
    const ctrl = unsafe { @as(*RSByteControllerData, @ptrCast(ptr.?)) };
    const sdata_opt = rsGetDataRaw(ctrl.stream_obj);
    if (sdata_opt == null) return jsUndefined();
    let s = sdata_opt.?;
    if (s.state != .readable) return jsUndefined();
    const err_val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    rsErrorInternal(ctx, s, err_val);
    return jsUndefined();
}

@c fn qjs_rs_byob_req_get_view(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_rs_byob_req_class_id);
    if (ptr == null) return jsException();
    const br = unsafe { @as(*RSBYOBRequestData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, br.view_obj);
}

@c fn qjs_rs_byob_req_respond(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_rs_byob_req_class_id);
    if (ptr == null) return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'respond' on 'ReadableStreamBYOBRequest': 1 argument required, but only 0 present.");
    }
    const br = unsafe { @as(*RSBYOBRequestData, @ptrCast(ptr.?)) };
    if (jsIsNull(br.controller_obj) || jsIsUndefined(br.controller_obj)) {
        return webidlThrowTypeError(ctx, "This BYOB request has been invalidated");
    }
    const cptr = JS_GetOpaque(br.controller_obj, g_rs_byte_ctrl_class_id);
    if (cptr == null) return webidlThrowTypeError(ctx, "Invalid controller");
    const ctrl = unsafe { @as(*RSByteControllerData, @ptrCast(cptr.?)) };
    const sdata_opt = rsGetDataRaw(ctrl.stream_obj);
    if (sdata_opt == null) return webidlThrowTypeError(ctx, "Invalid stream");
    let s = sdata_opt.?;

    let bw_f: f64 = 0.0;
    const bw_arg = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    if (JS_ToFloat64(ctx, &bw_f, bw_arg) < 0) return jsException();
    if (std.math.isNan(bw_f) || bw_f < 0.0 || std.math.isInf(bw_f)) {
        return webidlThrowRangeError(ctx, "Invalid bytesWritten");
    }
    const bw = @as(usize, @intFromFloat(bw_f));

    let off: usize = 0;
    let blen: usize = 0;
    let bpe: usize = 1;
    const ab = getViewByteInfo(ctx, br.view_obj, &off, &blen, &bpe);
    if (jsIsException(ab)) return ab;
    let ab_sz: usize = 0;
    * = JS_GetArrayBuffer(ctx, &ab_sz, ab);
    const is_tr = isTransferableAB(ctx, ab);
    JS_FreeValue(ctx, ab);
    if (!is_tr) {
        return webidlThrowTypeError(ctx, "BYOB request buffer has been detached");
    }
    if (bw > blen) {
        return webidlThrowRangeError(ctx, "bytesWritten exceeds view byteLength");
    }
    if (s.byob_requests.items.len == 0) {
        return webidlThrowTypeError(ctx, "No pending BYOB read request");
    }
    if (s.state == .closed) {
        if (bw != 0) {
            return webidlThrowTypeError(ctx, "Cannot respond with non-zero bytesWritten when stream is closed");
        }
        const breq = s.byob_requests.orderedRemove(0).?;
        rsInvalidatePendingByobReq(ctx, s);
        if (breq.filled_bytes > 0) {
            let hoff: usize = 0;
            let hblen: usize = 0;
            let hbpe: usize = 1;
            const hab = getViewByteInfo(ctx, breq.view_obj, &hoff, &hblen, &hbpe);
            if (!jsIsException(hab)) {
                JS_FreeValue(ctx, hab);
            } else {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            }
            const eff_bpe = getViewEffectiveBpe(ctx, breq.view_obj, hbpe);
            if ((breq.filled_bytes % eff_bpe) != 0) {
                const err_obj = makeTypeErrorObj(ctx, "Insufficient bytes filled before stream closed");
                rsErrorInternal(ctx, s, err_obj);
                resolveFnCall(ctx, breq.reject_fn, err_obj);
                JS_FreeValue(ctx, err_obj);
                JS_FreeValue(ctx, breq.view_obj);
                JS_FreeValue(ctx, breq.resolve_fn);
                JS_FreeValue(ctx, breq.reject_fn);
                return webidlThrowTypeError(ctx, "Insufficient bytes filled before stream closed");
            }
        }
        if (!jsIsUndefined(breq.resolve_fn)) {
            const out_view = makeViewSliceCopy(ctx, breq.view_obj, breq.filled_bytes);
            if (jsIsException(out_view)) {
                const exc = JS_GetException(ctx);
                resolveFnCall(ctx, breq.reject_fn, exc);
                JS_FreeValue(ctx, exc);
            } else {
                const res = makeReadResult(ctx, out_view, true);
                resolveFnCall(ctx, breq.resolve_fn, res);
                JS_FreeValue(ctx, res);
                JS_FreeValue(ctx, out_view);
            }
        }
        JS_FreeValue(ctx, breq.view_obj);
        JS_FreeValue(ctx, breq.resolve_fn);
        JS_FreeValue(ctx, breq.reject_fn);
        while (s.byob_requests.items.len > 0) {
            const next_breq = s.byob_requests.orderedRemove(0).?;
            if (next_breq.is_auto_alloc || s.was_canceled) {
                const nres = makeReadResult(ctx, jsUndefined(), true);
                resolveFnCall(ctx, next_breq.resolve_fn, nres);
                JS_FreeValue(ctx, nres);
            } else {
                const next_out = makeViewSliceCopy(ctx, next_breq.view_obj, next_breq.filled_bytes);
                if (jsIsException(next_out)) {
                    const exc = JS_GetException(ctx);
                    resolveFnCall(ctx, next_breq.reject_fn, exc);
                    JS_FreeValue(ctx, exc);
                } else {
                    const nres = makeReadResult(ctx, next_out, true);
                    resolveFnCall(ctx, next_breq.resolve_fn, nres);
                    JS_FreeValue(ctx, nres);
                    JS_FreeValue(ctx, next_out);
                }
            }
            JS_FreeValue(ctx, next_breq.view_obj);
            JS_FreeValue(ctx, next_breq.resolve_fn);
            JS_FreeValue(ctx, next_breq.reject_fn);
        }
        return jsUndefined();
    }
    if (bw == 0) {
        return webidlThrowTypeError(ctx, "Cannot respond with 0 bytesWritten when stream is not closed");
    }
    const total_filled = s.byob_requests.items[0].filled_bytes + bw;
    if (total_filled < s.byob_requests.items[0].min_bytes && bw > 0) {
        let breq_off: usize = 0;
        let breq_len: usize = 0;
        let breq_bpe: usize = 1;
        const breq_ab = getViewByteInfo(ctx, s.byob_requests.items[0].view_obj, &breq_off, &breq_len, &breq_bpe);
        if (!jsIsException(breq_ab)) {
            let breq_ab_sz: usize = 0;
            const breq_ab_ptr = JS_GetArrayBuffer(ctx, &breq_ab_sz, breq_ab);
            if (breq_ab_ptr != null) {
                cloneAndRebuildHeadByobView(ctx, s, breq_ab_ptr.?, breq_ab_sz, breq_off, breq_len, breq_bpe);
            }
            JS_DetachArrayBuffer(ctx, breq_ab);
            JS_FreeValue(ctx, breq_ab);
        } else {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        }
        s.byob_requests.items[0].filled_bytes = total_filled;
        rsInvalidatePendingByobReq(ctx, s);
        rsCallPullIfNeeded(ctx, ctrl.stream_obj, s);
        return jsUndefined();
    }
    const breq = s.byob_requests.orderedRemove(0).?;
    rsInvalidatePendingByobReq(ctx, s);
    if (jsIsUndefined(breq.resolve_fn)) {
        rsEnqueueViewPrefixToQueue(ctx, s, breq.view_obj, total_filled);
    } else {
        const commit_bytes = enqueueOddRemainder(ctx, s, breq.view_obj, total_filled);
        const out_view = makeViewSliceCopy(ctx, breq.view_obj, commit_bytes);
        if (jsIsException(out_view)) {
            const exc = JS_GetException(ctx);
            resolveFnCall(ctx, breq.reject_fn, exc);
            JS_FreeValue(ctx, exc);
        } else {
            const res = makeReadResult(ctx, out_view, false);
            resolveFnCall(ctx, breq.resolve_fn, res);
            JS_FreeValue(ctx, res);
            JS_FreeValue(ctx, out_view);
        }
    }
    JS_FreeValue(ctx, breq.view_obj);
    JS_FreeValue(ctx, breq.resolve_fn);
    JS_FreeValue(ctx, breq.reject_fn);
    rsDrainQueueToByobRequests(ctx, s);
    rsDrainQueueToDefaultReads(ctx, s);
    if (s.close_requested && s.queue.items.len == 0) {
        rsFinishClose(ctx, s);
    } else {
        rsCallPullIfNeeded(ctx, ctrl.stream_obj, s);
    }
    return jsUndefined();
}

fn rsDrainQueueToDefaultReads(ctx: *JSContext, s: *ReadableStreamData) {
    while (s.queue.items.len > 0 && s.read_requests.items.len > 0) {
        const item = s.queue.orderedRemove(0).?;
        s.queue_total_size -= item.size;
        if (s.queue_total_size < 0.0) s.queue_total_size = 0.0;
        const req = s.read_requests.orderedRemove(0).?;
        const res = makeReadResult(ctx, item.value, false);
        JS_FreeValue(ctx, item.value);
        resolveFnCall(ctx, req.resolve_fn, res);
        JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, req.resolve_fn);
        JS_FreeValue(ctx, req.reject_fn);
    }
}

fn rsDrainQueueToByobRequests(ctx: *JSContext, s: *ReadableStreamData) {
    let pending_resolutions = ManagedVec<ByobReadRequest>.init(std.heap.c_allocator);
    let pending_vals = ManagedVec<JSValue>.init(std.heap.c_allocator);
    let pending_errs = ManagedVec<bool>.init(std.heap.c_allocator);

    while (s.queue.items.len > 0 && s.byob_requests.items.len > 0) {
        if (s.read_requests.items.len > 0 && s.byob_requests.items[0].is_auto_alloc) break;
        const item = s.queue.orderedRemove(0).?;
        s.queue_total_size -= item.size;
        if (s.queue_total_size < 0.0) s.queue_total_size = 0.0;

        let rem = jsUndefined();
        let n_copied: usize = 0;
        let dst_blen: usize = 0;
        const cur_filled = s.byob_requests.items[0].filled_bytes;
        const ok = copyBytesIntoViewAtOffset(
            ctx,
            s.byob_requests.items[0].view_obj,
            cur_filled,
            item.value,
            &rem,
            &n_copied,
            &dst_blen,
        );
        JS_FreeValue(ctx, item.value);
        if (!ok) {
            if (!jsIsUndefined(rem)) JS_FreeValue(ctx, rem);
            const exc = JS_GetException(ctx);
            const removed = s.byob_requests.orderedRemove(0).?;
            pending_resolutions.push(removed) catch {};
            pending_vals.push(exc) catch {};
            pending_errs.push(true) catch {};
            continue;
        }
        if (!jsIsUndefined(rem)) {
            let roff: usize = 0;
            let rlen: usize = 0;
            let rbpe: usize = 1;
            const rab = getViewByteInfo(ctx, rem, &roff, &rlen, &rbpe);
            if (!jsIsException(rab)) {
                JS_FreeValue(ctx, rab);
            } else {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            }
            const rsz = @as(f64, @floatFromInt(rlen));
            s.queue.insert(0, QueueItem{ value: rem, size: rsz }) catch {
                JS_FreeValue(ctx, rem);
            };
            s.queue_total_size += rsz;
        }
        s.byob_requests.items[0].filled_bytes = cur_filled + n_copied;
        const total_filled = s.byob_requests.items[0].filled_bytes;
        if (total_filled >= s.byob_requests.items[0].min_bytes || total_filled >= dst_blen) {
            const removed = s.byob_requests.orderedRemove(0).?;
            const commit_bytes = enqueueOddRemainder(ctx, s, removed.view_obj, total_filled);
            const filled_view = makeViewSliceCopy(ctx, removed.view_obj, commit_bytes);
            if (jsIsException(filled_view)) {
                const exc = JS_GetException(ctx);
                pending_resolutions.push(removed) catch {};
                pending_vals.push(exc) catch {};
                pending_errs.push(true) catch {};
            } else {
                pending_resolutions.push(removed) catch {};
                pending_vals.push(filled_view) catch {};
                pending_errs.push(false) catch {};
            }
        }
    }
    rsInvalidatePendingByobReq(ctx, s);

    let ri: usize = 0;
    while (ri < pending_resolutions.items.len) : (ri += 1) {
        const breq = pending_resolutions.items[ri];
        const val = pending_vals.items[ri];
        if (pending_errs.items[ri]) {
            resolveFnCall(ctx, breq.reject_fn, val);
        } else {
            const res = makeReadResult(ctx, val, false);
            resolveFnCall(ctx, breq.resolve_fn, res);
            JS_FreeValue(ctx, res);
        }
        JS_FreeValue(ctx, val);
        JS_FreeValue(ctx, breq.view_obj);
        JS_FreeValue(ctx, breq.resolve_fn);
        JS_FreeValue(ctx, breq.reject_fn);
    }
}

@c fn qjs_rs_byob_req_respond_with_new_view(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_rs_byob_req_class_id);
    if (ptr == null) return jsException();
    const br = unsafe { @as(*RSBYOBRequestData, @ptrCast(ptr.?)) };
    if (jsIsNull(br.controller_obj) || jsIsUndefined(br.controller_obj)) {
        return webidlThrowTypeError(ctx, "This BYOB request has been invalidated");
    }
    const new_view = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    if (!isAnyArrayBufferView(ctx, new_view)) {
        return webidlThrowTypeError(ctx, "view must be an ArrayBufferView");
    }
    let nv_off: usize = 0;
    let nv_len: usize = 0;
    let nv_bpe: usize = 1;
    const nv_ab = getViewByteInfo(ctx, new_view, &nv_off, &nv_len, &nv_bpe);
    if (jsIsException(nv_ab)) return nv_ab;
    defer JS_FreeValue(ctx, nv_ab);
    let nv_ab_sz: usize = 0;
    const nv_ab_ptr = JS_GetArrayBuffer(ctx, &nv_ab_sz, nv_ab);
    const nv_tr = isTransferableAB(ctx, nv_ab);
    if (!nv_tr || nv_ab_ptr == null) {
        return webidlThrowTypeError(ctx, "Cannot respondWithNewView using a non-transferable or detached buffer");
    }
    const cptr = JS_GetOpaque(br.controller_obj, g_rs_byte_ctrl_class_id);
    if (cptr == null) return webidlThrowTypeError(ctx, "Invalid controller");
    const ctrl = unsafe { @as(*RSByteControllerData, @ptrCast(cptr.?)) };
    const sdata_opt = rsGetDataRaw(ctrl.stream_obj);
    if (sdata_opt == null) return webidlThrowTypeError(ctx, "Invalid stream");
    let s = sdata_opt.?;
    if (s.byob_requests.items.len == 0) {
        return webidlThrowTypeError(ctx, "No pending BYOB read request");
    }
    const head_filled = s.byob_requests.items[0].filled_bytes;
    const expected_off = s.byob_requests.items[0].byte_offset + head_filled;
    const orig_len = s.byob_requests.items[0].byte_length;
    const orig_buf_len = s.byob_requests.items[0].buffer_byte_length;
    if (s.state == .closed) {
        if (nv_len != 0) {
            return webidlThrowTypeError(ctx, "Cannot respondWithNewView with non-empty view when stream is closed");
        }
        if (nv_off != expected_off) {
            return webidlThrowRangeError(ctx, "Cannot respondWithNewView with a view at a different byteOffset");
        }
        if (nv_ab_sz != orig_buf_len) {
            return webidlThrowRangeError(ctx, "Cannot respondWithNewView with a view whose buffer has a different byteLength");
        }
        const breq = s.byob_requests.orderedRemove(0).?;
        rsInvalidatePendingByobReq(ctx, s);
        if (breq.filled_bytes > 0) {
            let hoff: usize = 0;
            let hblen: usize = 0;
            let hbpe: usize = 1;
            const hab = getViewByteInfo(ctx, breq.view_obj, &hoff, &hblen, &hbpe);
            if (!jsIsException(hab)) {
                JS_FreeValue(ctx, hab);
            } else {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            }
            const eff_bpe = getViewEffectiveBpe(ctx, breq.view_obj, hbpe);
            if ((breq.filled_bytes % eff_bpe) != 0) {
                const err_obj = makeTypeErrorObj(ctx, "Insufficient bytes filled before stream closed");
                rsErrorInternal(ctx, s, err_obj);
                resolveFnCall(ctx, breq.reject_fn, err_obj);
                JS_FreeValue(ctx, err_obj);
                JS_FreeValue(ctx, breq.view_obj);
                JS_FreeValue(ctx, breq.resolve_fn);
                JS_FreeValue(ctx, breq.reject_fn);
                return webidlThrowTypeError(ctx, "Insufficient bytes filled before stream closed");
            }
        }
        if (!jsIsUndefined(breq.resolve_fn)) {
            const out_view = makeViewSliceCopy(ctx, new_view, 0);
            if (jsIsException(out_view)) {
                const exc = JS_GetException(ctx);
                resolveFnCall(ctx, breq.reject_fn, exc);
                JS_FreeValue(ctx, exc);
            } else {
                const res = makeReadResult(ctx, out_view, true);
                resolveFnCall(ctx, breq.resolve_fn, res);
                JS_FreeValue(ctx, res);
                JS_FreeValue(ctx, out_view);
            }
        }
        JS_FreeValue(ctx, breq.view_obj);
        JS_FreeValue(ctx, breq.resolve_fn);
        JS_FreeValue(ctx, breq.reject_fn);
        while (s.byob_requests.items.len > 0) {
            const next_breq = s.byob_requests.orderedRemove(0).?;
            if (next_breq.is_auto_alloc || s.was_canceled) {
                const nres = makeReadResult(ctx, jsUndefined(), true);
                resolveFnCall(ctx, next_breq.resolve_fn, nres);
                JS_FreeValue(ctx, nres);
            } else {
                const next_out = makeViewSliceCopy(ctx, next_breq.view_obj, next_breq.filled_bytes);
                if (jsIsException(next_out)) {
                    const exc = JS_GetException(ctx);
                    resolveFnCall(ctx, next_breq.reject_fn, exc);
                    JS_FreeValue(ctx, exc);
                } else {
                    const nres = makeReadResult(ctx, next_out, true);
                    resolveFnCall(ctx, next_breq.resolve_fn, nres);
                    JS_FreeValue(ctx, nres);
                    JS_FreeValue(ctx, next_out);
                }
            }
            JS_FreeValue(ctx, next_breq.view_obj);
            JS_FreeValue(ctx, next_breq.resolve_fn);
            JS_FreeValue(ctx, next_breq.reject_fn);
        }
        return jsUndefined();
    }
    if (nv_len == 0) {
        return webidlThrowTypeError(ctx, "Cannot respondWithNewView with a zero-length view when stream is readable");
    }
    if (nv_off != expected_off) {
        return webidlThrowRangeError(ctx, "Cannot respondWithNewView with a view at a different byteOffset");
    }
    if (nv_ab_sz != orig_buf_len) {
        return webidlThrowRangeError(ctx, "Cannot respondWithNewView with a view whose buffer has a different byteLength");
    }
    if (nv_len > orig_len || head_filled + nv_len > orig_len) {
        return webidlThrowRangeError(ctx, "Cannot respondWithNewView with a view larger than the original view");
    }
    const total_filled = head_filled + nv_len;
    if (total_filled < s.byob_requests.items[0].min_bytes) {
        let breq_off: usize = 0;
        let breq_len: usize = 0;
        let breq_bpe: usize = 1;
        const breq_ab = getViewByteInfo(ctx, s.byob_requests.items[0].view_obj, &breq_off, &breq_len, &breq_bpe);
        if (!jsIsException(breq_ab)) {
            let breq_ab_sz: usize = 0;
            const breq_ab_ptr = JS_GetArrayBuffer(ctx, &breq_ab_sz, breq_ab);
            if (breq_ab_ptr == null) {
                const orig_off = s.byob_requests.items[0].byte_offset;
                const orig_vlen = s.byob_requests.items[0].byte_length;
                cloneAndRebuildHeadByobView(ctx, s, nv_ab_ptr.?, nv_ab_sz, orig_off, orig_vlen, breq_bpe);
            } else if (unsafe { @intFromPtr(breq_ab_ptr.?) == @intFromPtr(nv_ab_ptr.?) }) {
                cloneAndRebuildHeadByobView(ctx, s, breq_ab_ptr.?, breq_ab_sz, breq_off, breq_len, breq_bpe);
            } else if (breq_off + head_filled + nv_len <= breq_ab_sz && nv_off + nv_len <= nv_ab_sz) {
                unsafe {
                    @memcpy(breq_ab_ptr.?[breq_off + head_filled .. breq_off + head_filled + nv_len], nv_ab_ptr.?[nv_off .. nv_off + nv_len]);
                }
            }
            JS_FreeValue(ctx, breq_ab);
        } else {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        }
        JS_DetachArrayBuffer(ctx, nv_ab);
        s.byob_requests.items[0].filled_bytes = total_filled;
        rsInvalidatePendingByobReq(ctx, s);
        rsCallPullIfNeeded(ctx, ctrl.stream_obj, s);
        return jsUndefined();
    }
    let breq = s.byob_requests.orderedRemove(0).?;
    let out_view = jsUndefined();
    if (head_filled == 0) {
        const commit_bytes = enqueueOddRemainder(ctx, s, new_view, nv_len);
        out_view = makeViewSliceCopy(ctx, new_view, commit_bytes);
    } else {
        let breq_off: usize = 0;
        let breq_len: usize = 0;
        let breq_bpe: usize = 1;
        const breq_ab = getViewByteInfo(ctx, breq.view_obj, &breq_off, &breq_len, &breq_bpe);
        if (!jsIsException(breq_ab)) {
            let breq_ab_sz: usize = 0;
            const breq_ab_ptr = JS_GetArrayBuffer(ctx, &breq_ab_sz, breq_ab);
            if (breq_ab_ptr == null) {
                const cloned_ab = unsafe { JS_NewArrayBufferCopy(ctx, nv_ab_ptr.?, nv_ab_sz) };
                if (!jsIsException(cloned_ab)) {
                    const is_dv = !isArrayBufferViewNonDataView(ctx, breq.view_obj);
                    const eff_bpe = if (is_dv) @as(usize, 1) else getViewEffectiveBpe(ctx, breq.view_obj, breq_bpe);
                    const out_elems = if (is_dv) breq.byte_length else (breq.byte_length / eff_bpe);
                    const ctor = unsafe { JS_GetPropertyStr(ctx, breq.view_obj, "constructor") };
                    if (!jsIsException(ctor) && JS_IsFunction(ctx, ctor)) {
                        let cargs: [3]JSValue = [
                            cloned_ab,
                            jsFloat(@as(f64, @floatFromInt(breq.byte_offset))),
                            jsFloat(@as(f64, @floatFromInt(out_elems))),
                        ];
                        const new_breq_view = JS_CallConstructor(ctx, ctor, 3, unsafe { @ptrCast(&cargs[0]) });
                        if (!jsIsException(new_breq_view)) {
                            JS_FreeValue(ctx, breq.view_obj);
                            breq.view_obj = new_breq_view;
                        } else {
                            const exc = JS_GetException(ctx);
                            JS_FreeValue(ctx, exc);
                        }
                    } else if (jsIsException(ctor)) {
                        const exc = JS_GetException(ctx);
                        JS_FreeValue(ctx, exc);
                    }
                    JS_FreeValue(ctx, ctor);
                    JS_FreeValue(ctx, cloned_ab);
                } else {
                    const exc = JS_GetException(ctx);
                    JS_FreeValue(ctx, exc);
                }
                JS_DetachArrayBuffer(ctx, nv_ab);
            } else if (unsafe { @intFromPtr(breq_ab_ptr.?) != @intFromPtr(nv_ab_ptr.?) } && breq_off + head_filled + nv_len <= breq_ab_sz && nv_off + nv_len <= nv_ab_sz) {
                unsafe {
                    @memcpy(breq_ab_ptr.?[breq_off + head_filled .. breq_off + head_filled + nv_len], nv_ab_ptr.?[nv_off .. nv_off + nv_len]);
                }
                JS_DetachArrayBuffer(ctx, nv_ab);
            }
            JS_FreeValue(ctx, breq_ab);
        } else {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        }
        const commit_bytes = enqueueOddRemainder(ctx, s, breq.view_obj, total_filled);
        out_view = makeViewSliceCopy(ctx, breq.view_obj, commit_bytes);
    }
    rsInvalidatePendingByobReq(ctx, s);
    if (jsIsException(out_view)) {
        const exc = JS_GetException(ctx);
        if (!jsIsUndefined(breq.reject_fn)) {
            resolveFnCall(ctx, breq.reject_fn, exc);
        }
        JS_FreeValue(ctx, exc);
    } else if (jsIsUndefined(breq.resolve_fn)) {
        rsEnqueueViewPrefixToQueue(ctx, s, out_view, total_filled);
        JS_FreeValue(ctx, out_view);
    } else {
        const res = makeReadResult(ctx, out_view, false);
        resolveFnCall(ctx, breq.resolve_fn, res);
        JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, out_view);
    }
    JS_FreeValue(ctx, breq.view_obj);
    JS_FreeValue(ctx, breq.resolve_fn);
    JS_FreeValue(ctx, breq.reject_fn);
    rsDrainQueueToByobRequests(ctx, s);
    rsDrainQueueToDefaultReads(ctx, s);
    if (s.close_requested && s.queue.items.len == 0) {
        rsFinishClose(ctx, s);
    } else {
        rsCallPullIfNeeded(ctx, ctrl.stream_obj, s);
    }
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// ReadableStreamDefaultReader
// ---------------------------------------------------------------------------

@c fn qjs_rs_reader_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_rs_reader_class_id);
    if (ptr == null) return;
    const rd = unsafe { @as(*RSDefaultReaderData, @ptrCast(ptr.?)) };
    JS_MarkValue(rt, rd.stream_obj, mark_func);
    JS_MarkValue(rt, rd.closed_promise, mark_func);
    JS_MarkValue(rt, rd.closed_resolve, mark_func);
    JS_MarkValue(rt, rd.closed_reject, mark_func);
}

@c fn qjs_rs_reader_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_rs_reader_class_id);
    if (ptr == null) return;
    let rd = unsafe { @as(*RSDefaultReaderData, @ptrCast(ptr.?)) };
    JS_FreeValueRT(rt, rd.stream_obj);
    JS_FreeValueRT(rt, rd.closed_promise);
    JS_FreeValueRT(rt, rd.closed_resolve);
    JS_FreeValueRT(rt, rd.closed_reject);
    // QuickJS GC finalizer releases opaque Stream state.
    unsafe { std.heap.c_allocator.destroy(rd); }
    * = JS_SetOpaque(val, null);
}

fn createDefaultReader(ctx: *JSContext, stream_obj: JSValue, s: *ReadableStreamData): JSValue {
    if (!jsIsNull(s.reader_obj) && !jsIsUndefined(s.reader_obj)) {
        return webidlThrowTypeError(ctx, "ReadableStream is locked");
    }
    const reader_obj = JS_NewObjectClass(ctx, g_rs_reader_class_id);
    if (jsIsException(reader_obj)) return reader_obj;
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const closed_prom = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    if (jsIsException(closed_prom)) {
        JS_FreeValue(ctx, reader_obj);
        return closed_prom;
    }
    // QuickJS opaque Stream state; released in GC finalizer.
    let rd = unsafe { std.heap.c_allocator.create(RSDefaultReaderData) } catch {
        JS_FreeValue(ctx, closed_prom);
        JS_FreeValue(ctx, funcs[0]);
        JS_FreeValue(ctx, funcs[1]);
        JS_FreeValue(ctx, reader_obj);
        return webidlThrowTypeError(ctx, "Out of memory");
    };
    rd.* = RSDefaultReaderData{
        stream_obj: JS_DupValue(ctx, stream_obj),
        closed_promise: closed_prom,
        closed_resolve: funcs[0],
        closed_reject: funcs[1],
        closed_settled: false,
    };
    * = JS_SetOpaque(reader_obj, rd);
    s.reader_obj = JS_DupValue(ctx, reader_obj);
    if (s.state == .closed) {
        rd.closed_settled = true;
        resolveFnCall(ctx, rd.closed_resolve, jsUndefined());
    } else if (s.state == .errored) {
        rd.closed_settled = true;
        resolveFnCall(ctx, rd.closed_reject, s.stored_error);
        markPromiseHandled(ctx, rd.closed_promise);
    }
    return reader_obj;
}

@c fn qjs_rs_reader_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    if (argc < 1) return webidlThrowTypeError(ctx, "Illegal constructor");
    const stream_obj = unsafe { argv[0] };
    const sdata_opt = rsGetData(ctx, stream_obj);
    if (sdata_opt == null) return jsException();
    return createDefaultReader(ctx, stream_obj, sdata_opt.?);
}

@c fn qjs_rs_reader_get_closed(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_rs_reader_class_id);
    if (ptr == null) {
        const exc = JS_GetException(ctx);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    const rd = unsafe { @as(*RSDefaultReaderData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, rd.closed_promise);
}

@c fn qjs_rs_reader_read(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_rs_reader_class_id);
    if (ptr == null) {
        const exc = JS_GetException(ctx);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    const rd = unsafe { @as(*RSDefaultReaderData, @ptrCast(ptr.?)) };
    if (jsIsNull(rd.stream_obj) || jsIsUndefined(rd.stream_obj)) {
        return promiseRejectTypeError(ctx, "Reader is released");
    }
    const sdata_opt = rsGetDataRaw(rd.stream_obj);
    if (sdata_opt == null) return promiseRejectTypeError(ctx, "Reader is released");
    let s = sdata_opt.?;
    s.disturbed = true;
    if (s.state == .errored) {
        return promiseRejectVal(ctx, s.stored_error);
    }
    if (s.queue.items.len > 0) {
        const item = s.queue.orderedRemove(0).?;
        s.queue_total_size -= item.size;
        if (s.queue_total_size < 0.0) s.queue_total_size = 0.0;
        if (s.close_requested && s.queue.items.len == 0) {
            rsFinishClose(ctx, s);
        } else {
            rsCallPullIfNeeded(ctx, rd.stream_obj, s);
        }
        const res = makeReadResultForStream(ctx, rd.stream_obj, item.value, false);
        JS_FreeValue(ctx, item.value);
        const prom = promiseResolveVal(ctx, res);
        JS_FreeValue(ctx, res);
        return prom;
    }
    if (s.state == .closed) {
        const res = makeReadResultForStream(ctx, rd.stream_obj, jsUndefined(), true);
        const prom = promiseResolveVal(ctx, res);
        JS_FreeValue(ctx, res);
        return prom;
    }
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const prom = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    if (jsIsException(prom)) return prom;
    if (s.is_byte_stream && s.auto_allocate_chunk_size > 0.0) {
        if (s.byob_requests.items.len > 0 && s.byob_requests.items[0].is_auto_alloc && jsIsUndefined(s.byob_requests.items[0].resolve_fn)) {
            s.byob_requests.items[0].resolve_fn = funcs[0];
            s.byob_requests.items[0].reject_fn = funcs[1];
            rsCallPullIfNeeded(ctx, rd.stream_obj, s);
            return prom;
        }
        const alloc_sz = @as(usize, @intFromFloat(s.auto_allocate_chunk_size));
        const g = JS_GetGlobalObject(ctx);
        const u8_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Uint8Array") };
        JS_FreeValue(ctx, g);
        let u8_args: [1]JSValue = [jsFloat(@as(f64, @floatFromInt(alloc_sz)))];
        const auto_view = JS_CallConstructor(ctx, u8_ctor, 1, unsafe { @ptrCast(&u8_args[0]) });
        JS_FreeValue(ctx, u8_ctor);
        if (jsIsException(auto_view)) {
            JS_FreeValue(ctx, funcs[0]);
            JS_FreeValue(ctx, funcs[1]);
            JS_FreeValue(ctx, prom);
            return jsException();
        }
        s.byob_requests.push(ByobReadRequest{
            view_obj: auto_view,
            resolve_fn: funcs[0],
            reject_fn: funcs[1],
            is_auto_alloc: true,
            byte_offset: 0,
            byte_length: alloc_sz,
            buffer_byte_length: alloc_sz,
        }) catch {
            JS_FreeValue(ctx, auto_view);
            JS_FreeValue(ctx, funcs[0]);
            JS_FreeValue(ctx, funcs[1]);
            JS_FreeValue(ctx, prom);
            return promiseRejectTypeError(ctx, "Out of memory");
        };
        rsCallPullIfNeeded(ctx, rd.stream_obj, s);
        return prom;
    }
    s.read_requests.push(ReadRequest{
        resolve_fn: funcs[0],
        reject_fn: funcs[1],
    }) catch {
        JS_FreeValue(ctx, funcs[0]);
        JS_FreeValue(ctx, funcs[1]);
        JS_FreeValue(ctx, prom);
        return promiseRejectTypeError(ctx, "Out of memory");
    };
    rsCallPullIfNeeded(ctx, rd.stream_obj, s);
    return prom;
}

@c fn qjs_rs_reader_release_lock(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_rs_reader_class_id);
    if (ptr == null) return jsException();
    let rd = unsafe { @as(*RSDefaultReaderData, @ptrCast(ptr.?)) };
    if (jsIsNull(rd.stream_obj) || jsIsUndefined(rd.stream_obj)) return jsUndefined();
    const sdata_opt = rsGetDataRaw(rd.stream_obj);
    if (sdata_opt != null) {
        let s = sdata_opt.?;
        const rel_err = makeTypeErrorObj(ctx, "Reader lock released");
        while (s.read_requests.items.len > 0) {
            const req = s.read_requests.orderedRemove(0).?;
            resolveFnCall(ctx, req.reject_fn, rel_err);
            JS_FreeValue(ctx, req.resolve_fn);
            JS_FreeValue(ctx, req.reject_fn);
        }
        if (s.byob_requests.items.len > 0) {
            if (!jsIsUndefined(s.byob_requests.items[0].reject_fn)) {
                resolveFnCall(ctx, s.byob_requests.items[0].reject_fn, rel_err);
                JS_FreeValue(ctx, s.byob_requests.items[0].resolve_fn);
                JS_FreeValue(ctx, s.byob_requests.items[0].reject_fn);
                s.byob_requests.items[0].resolve_fn = jsUndefined();
                s.byob_requests.items[0].reject_fn = jsUndefined();
            }
            while (s.byob_requests.items.len > 1) {
                const extra_breq = s.byob_requests.orderedRemove(1).?;
                if (!jsIsUndefined(extra_breq.reject_fn)) {
                    resolveFnCall(ctx, extra_breq.reject_fn, rel_err);
                }
                JS_FreeValue(ctx, extra_breq.view_obj);
                JS_FreeValue(ctx, extra_breq.resolve_fn);
                JS_FreeValue(ctx, extra_breq.reject_fn);
            }
        }
        JS_FreeValue(ctx, s.reader_obj);
        s.reader_obj = jsNull();
        if (s.state != .readable) {
            let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
            const nprom = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
            JS_FreeValue(ctx, rd.closed_promise);
            JS_FreeValue(ctx, rd.closed_resolve);
            JS_FreeValue(ctx, rd.closed_reject);
            rd.closed_promise = nprom;
            rd.closed_resolve = funcs[0];
            rd.closed_reject = funcs[1];
        }
        rd.closed_settled = true;
        resolveFnCall(ctx, rd.closed_reject, rel_err);
        markPromiseHandled(ctx, rd.closed_promise);
        JS_FreeValue(ctx, rel_err);
    }
    JS_FreeValue(ctx, rd.stream_obj);
    rd.stream_obj = jsNull();
    return jsUndefined();
}

@c fn qjs_rs_reader_cancel(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_rs_reader_class_id);
    if (ptr == null) {
        const exc = JS_GetException(ctx);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    const rd = unsafe { @as(*RSDefaultReaderData, @ptrCast(ptr.?)) };
    if (jsIsNull(rd.stream_obj) || jsIsUndefined(rd.stream_obj)) {
        return promiseRejectTypeError(ctx, "Reader is released");
    }
    const sdata_opt = rsGetDataRaw(rd.stream_obj);
    if (sdata_opt == null) return promiseRejectTypeError(ctx, "Reader is released");
    const reason = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    return rsCancelInternal(ctx, sdata_opt.?, reason);
}

// ---------------------------------------------------------------------------
// ReadableStreamBYOBReader
// ---------------------------------------------------------------------------

@c fn qjs_rs_byob_reader_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_rs_byob_reader_class_id);
    if (ptr == null) return;
    const brd = unsafe { @as(*RSBYOBReaderData, @ptrCast(ptr.?)) };
    JS_MarkValue(rt, brd.stream_obj, mark_func);
    JS_MarkValue(rt, brd.closed_promise, mark_func);
    JS_MarkValue(rt, brd.closed_resolve, mark_func);
    JS_MarkValue(rt, brd.closed_reject, mark_func);
}

@c fn qjs_rs_byob_reader_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_rs_byob_reader_class_id);
    if (ptr == null) return;
    let brd = unsafe { @as(*RSBYOBReaderData, @ptrCast(ptr.?)) };
    JS_FreeValueRT(rt, brd.stream_obj);
    JS_FreeValueRT(rt, brd.closed_promise);
    JS_FreeValueRT(rt, brd.closed_resolve);
    JS_FreeValueRT(rt, brd.closed_reject);
    // QuickJS GC finalizer releases opaque Stream state.
    unsafe { std.heap.c_allocator.destroy(brd); }
    * = JS_SetOpaque(val, null);
}

fn createBYOBReader(ctx: *JSContext, stream_obj: JSValue, s: *ReadableStreamData): JSValue {
    if (!s.is_byte_stream) {
        return webidlThrowTypeError(ctx, "Cannot get BYOB reader for a non-byte stream.");
    }
    if (!jsIsNull(s.reader_obj) && !jsIsUndefined(s.reader_obj)) {
        return webidlThrowTypeError(ctx, "ReadableStream is locked");
    }
    const reader_obj = JS_NewObjectClass(ctx, g_rs_byob_reader_class_id);
    if (jsIsException(reader_obj)) return reader_obj;
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const closed_prom = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    if (jsIsException(closed_prom)) {
        JS_FreeValue(ctx, reader_obj);
        return closed_prom;
    }
    // QuickJS opaque Stream state; released in GC finalizer.
    let brd = unsafe { std.heap.c_allocator.create(RSBYOBReaderData) } catch {
        JS_FreeValue(ctx, closed_prom);
        JS_FreeValue(ctx, funcs[0]);
        JS_FreeValue(ctx, funcs[1]);
        JS_FreeValue(ctx, reader_obj);
        return webidlThrowTypeError(ctx, "Out of memory");
    };
    brd.* = RSBYOBReaderData{
        stream_obj: JS_DupValue(ctx, stream_obj),
        closed_promise: closed_prom,
        closed_resolve: funcs[0],
        closed_reject: funcs[1],
        closed_settled: false,
    };
    * = JS_SetOpaque(reader_obj, brd);
    s.reader_obj = JS_DupValue(ctx, reader_obj);
    if (s.state == .closed) {
        brd.closed_settled = true;
        resolveFnCall(ctx, brd.closed_resolve, jsUndefined());
    } else if (s.state == .errored) {
        brd.closed_settled = true;
        resolveFnCall(ctx, brd.closed_reject, s.stored_error);
        markPromiseHandled(ctx, brd.closed_promise);
    }
    return reader_obj;
}

@c fn qjs_rs_byob_reader_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    if (argc < 1) return webidlThrowTypeError(ctx, "ReadableStreamBYOBReader requires a ReadableStream.");
    const stream_obj = unsafe { argv[0] };
    const sdata_opt = rsGetData(ctx, stream_obj);
    if (sdata_opt == null) return jsException();
    return createBYOBReader(ctx, stream_obj, sdata_opt.?);
}

@c fn qjs_rs_byob_reader_get_closed(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_rs_byob_reader_class_id);
    if (ptr == null) {
        const exc = JS_GetException(ctx);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    const brd = unsafe { @as(*RSBYOBReaderData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, brd.closed_promise);
}

@c fn qjs_rs_byob_reader_read(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_rs_byob_reader_class_id);
    if (ptr == null) {
        const exc = JS_GetException(ctx);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    const brd = unsafe { @as(*RSBYOBReaderData, @ptrCast(ptr.?)) };
    if (jsIsNull(brd.stream_obj) || jsIsUndefined(brd.stream_obj)) {
        return promiseRejectTypeError(ctx, "Reader is released.");
    }
    const view = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    if (!isAnyArrayBufferView(ctx, view)) {
        return promiseRejectTypeError(ctx, "parameter 1 is not of type 'ArrayBufferView'.");
    }
    let off: usize = 0;
    let blen: usize = 0;
    let bpe: usize = 1;
    const ab = getViewByteInfo(ctx, view, &off, &blen, &bpe);
    if (jsIsException(ab)) {
        const exc = JS_GetException(ctx);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    let ab_sz: usize = 0;
    * = JS_GetArrayBuffer(ctx, &ab_sz, ab);
    const is_tr = isTransferableAB(ctx, ab);
    JS_FreeValue(ctx, ab);
    if (!is_tr) {
        return promiseRejectTypeError(ctx, "ArrayBuffer is detached or non-transferable.");
    }
    if (blen == 0) {
        return promiseRejectTypeError(ctx, "view must have non-zero byteLength.");
    }
    const is_dv = !isArrayBufferViewNonDataView(ctx, view);
    const eff_bpe = if (bpe > 0) bpe else 1;
    let min_bytes: usize = if (is_dv) 1 else eff_bpe;
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] }) && !jsIsNull(unsafe { argv[1] })) {
        const opts = unsafe { argv[1] };
        if (!isObjectOrFn(opts)) {
            return promiseRejectTypeError(ctx, "parameter 2 is not of type 'ReadableStreamBYOBReaderReadOptions'.");
        }
        const min_v = unsafe { JS_GetPropertyStr(ctx, opts, "min") };
        if (jsIsException(min_v)) {
            const exc = JS_GetException(ctx);
            const rej = promiseRejectVal(ctx, exc);
            JS_FreeValue(ctx, exc);
            return rej;
        }
        if (!jsIsUndefined(min_v)) {
            let min_f: f64 = 0.0;
            const rc = JS_ToFloat64(ctx, &min_f, min_v);
            JS_FreeValue(ctx, min_v);
            if (rc < 0 || !std.math.isFinite(min_f) || min_f < 1.0 || min_f > 9007199254740991.0) {
                return promiseRejectTypeError(ctx, "min must be a positive integer.");
            }
            const min_elems = @as(usize, @intFromFloat(@trunc(min_f)));
            const view_elems = if (is_dv) blen else (blen / eff_bpe);
            if (min_elems > view_elems) {
                return promiseRejectRangeError(ctx, "min exceeds view length.");
            }
            min_bytes = if (is_dv) min_elems else (min_elems * eff_bpe);
        } else {
            JS_FreeValue(ctx, min_v);
        }
    }

    const sdata_opt = rsGetDataRaw(brd.stream_obj);
    if (sdata_opt == null) return promiseRejectTypeError(ctx, "Reader is released.");
    let s = sdata_opt.?;
    s.disturbed = true;
    if (s.state == .errored) {
        return promiseRejectVal(ctx, s.stored_error);
    }
    if (s.queue.items.len > 0) {
        let filled_bytes: usize = 0;
        while (s.queue.items.len > 0 && filled_bytes < blen) {
            const item = s.queue.orderedRemove(0).?;
            s.queue_total_size -= item.size;
            if (s.queue_total_size < 0.0) s.queue_total_size = 0.0;
            let rem = jsUndefined();
            let n_copied: usize = 0;
            let dst_blen: usize = 0;
            const ok = copyBytesIntoViewAtOffset(ctx, view, filled_bytes, item.value, &rem, &n_copied, &dst_blen);
            JS_FreeValue(ctx, item.value);
            if (!ok) {
                if (!jsIsUndefined(rem)) JS_FreeValue(ctx, rem);
                const exc = JS_GetException(ctx);
                const rej = promiseRejectVal(ctx, exc);
                JS_FreeValue(ctx, exc);
                return rej;
            }
            filled_bytes += n_copied;
            if (!jsIsUndefined(rem)) {
                let roff: usize = 0;
                let rlen: usize = 0;
                let rbpe: usize = 1;
                const rab = getViewByteInfo(ctx, rem, &roff, &rlen, &rbpe);
                JS_FreeValue(ctx, rab);
                const rsz = @as(f64, @floatFromInt(rlen));
                s.queue.insert(0, QueueItem{ value: rem, size: rsz }) catch {
                    JS_FreeValue(ctx, rem);
                };
                s.queue_total_size += rsz;
            }
        }
        if (filled_bytes >= min_bytes || filled_bytes >= blen) {
            const commit_bytes = enqueueOddRemainder(ctx, s, view, filled_bytes);
            if (s.close_requested && s.queue.items.len == 0) {
                rsFinishClose(ctx, s);
            } else {
                rsCallPullIfNeeded(ctx, brd.stream_obj, s);
            }
            const filled = makeViewSliceCopy(ctx, view, commit_bytes);
            if (jsIsException(filled)) {
                const exc = JS_GetException(ctx);
                const rej = promiseRejectVal(ctx, exc);
                JS_FreeValue(ctx, exc);
                return rej;
            }
            const res = makeReadResult(ctx, filled, false);
            JS_FreeValue(ctx, filled);
            const prom = promiseResolveVal(ctx, res);
            JS_FreeValue(ctx, res);
            return prom;
        }
        if (s.close_requested) {
            if (filled_bytes > 0) {
                const err_obj = makeTypeErrorObj(ctx, "Stream closed before min bytes were read");
                rsErrorInternal(ctx, s, err_obj);
                const rej = promiseRejectVal(ctx, err_obj);
                JS_FreeValue(ctx, err_obj);
                return rej;
            }
            rsFinishClose(ctx, s);
            const empty_view = makeViewSliceCopy(ctx, view, 0);
            if (jsIsException(empty_view)) {
                const exc = JS_GetException(ctx);
                const rej = promiseRejectVal(ctx, exc);
                JS_FreeValue(ctx, exc);
                return rej;
            }
            const res = makeReadResult(ctx, empty_view, true);
            JS_FreeValue(ctx, empty_view);
            const prom = promiseResolveVal(ctx, res);
            JS_FreeValue(ctx, res);
            return prom;
        }
        let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
        const prom = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
        if (jsIsException(prom)) return prom;
        s.byob_requests.push(ByobReadRequest{
            view_obj: JS_DupValue(ctx, view),
            resolve_fn: funcs[0],
            reject_fn: funcs[1],
            min_bytes: min_bytes,
            filled_bytes: filled_bytes,
            byte_offset: off,
            byte_length: blen,
            buffer_byte_length: ab_sz,
        }) catch {
            JS_FreeValue(ctx, funcs[0]);
            JS_FreeValue(ctx, funcs[1]);
            JS_FreeValue(ctx, prom);
            return promiseRejectTypeError(ctx, "Out of memory");
        };
        rsCallPullIfNeeded(ctx, brd.stream_obj, s);
        return prom;
    }
    if (s.state == .closed) {
        if (s.was_canceled) {
            const res = makeReadResult(ctx, jsUndefined(), true);
            const prom = promiseResolveVal(ctx, res);
            JS_FreeValue(ctx, res);
            return prom;
        }
        const empty_view = makeViewSliceCopy(ctx, view, 0);
        if (jsIsException(empty_view)) {
            const exc = JS_GetException(ctx);
            const rej = promiseRejectVal(ctx, exc);
            JS_FreeValue(ctx, exc);
            return rej;
        }
        const res = makeReadResult(ctx, empty_view, true);
        JS_FreeValue(ctx, empty_view);
        const prom = promiseResolveVal(ctx, res);
        JS_FreeValue(ctx, res);
        return prom;
    }
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const prom = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    if (jsIsException(prom)) return prom;
    s.byob_requests.push(ByobReadRequest{
        view_obj: JS_DupValue(ctx, view),
        resolve_fn: funcs[0],
        reject_fn: funcs[1],
        min_bytes: min_bytes,
        byte_offset: off,
        byte_length: blen,
        buffer_byte_length: ab_sz,
    }) catch {
        JS_FreeValue(ctx, funcs[0]);
        JS_FreeValue(ctx, funcs[1]);
        JS_FreeValue(ctx, prom);
        return promiseRejectTypeError(ctx, "Out of memory");
    };
    rsCallPullIfNeeded(ctx, brd.stream_obj, s);
    return prom;
}

@c fn qjs_rs_byob_reader_release_lock(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_rs_byob_reader_class_id);
    if (ptr == null) return jsException();
    let brd = unsafe { @as(*RSBYOBReaderData, @ptrCast(ptr.?)) };
    if (jsIsNull(brd.stream_obj) || jsIsUndefined(brd.stream_obj)) return jsUndefined();
    const sdata_opt = rsGetDataRaw(brd.stream_obj);
    if (sdata_opt != null) {
        let s = sdata_opt.?;
        const rel_err = makeTypeErrorObj(ctx, "Reader lock released");
        if (s.byob_requests.items.len > 0) {
            if (!jsIsUndefined(s.byob_requests.items[0].reject_fn)) {
                resolveFnCall(ctx, s.byob_requests.items[0].reject_fn, rel_err);
                JS_FreeValue(ctx, s.byob_requests.items[0].resolve_fn);
                JS_FreeValue(ctx, s.byob_requests.items[0].reject_fn);
                s.byob_requests.items[0].resolve_fn = jsUndefined();
                s.byob_requests.items[0].reject_fn = jsUndefined();
            }
            while (s.byob_requests.items.len > 1) {
                const extra_breq = s.byob_requests.orderedRemove(1).?;
                if (!jsIsUndefined(extra_breq.reject_fn)) {
                    resolveFnCall(ctx, extra_breq.reject_fn, rel_err);
                }
                JS_FreeValue(ctx, extra_breq.view_obj);
                JS_FreeValue(ctx, extra_breq.resolve_fn);
                JS_FreeValue(ctx, extra_breq.reject_fn);
            }
        }
        JS_FreeValue(ctx, s.reader_obj);
        s.reader_obj = jsNull();
        if (s.state != .readable) {
            let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
            const nprom = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
            JS_FreeValue(ctx, brd.closed_promise);
            JS_FreeValue(ctx, brd.closed_resolve);
            JS_FreeValue(ctx, brd.closed_reject);
            brd.closed_promise = nprom;
            brd.closed_resolve = funcs[0];
            brd.closed_reject = funcs[1];
        }
        brd.closed_settled = true;
        resolveFnCall(ctx, brd.closed_reject, rel_err);
        markPromiseHandled(ctx, brd.closed_promise);
        JS_FreeValue(ctx, rel_err);
    }
    JS_FreeValue(ctx, brd.stream_obj);
    brd.stream_obj = jsNull();
    return jsUndefined();
}

@c fn qjs_rs_byob_reader_cancel(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_rs_byob_reader_class_id);
    if (ptr == null) {
        const exc = JS_GetException(ctx);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    const brd = unsafe { @as(*RSBYOBReaderData, @ptrCast(ptr.?)) };
    if (jsIsNull(brd.stream_obj) || jsIsUndefined(brd.stream_obj)) {
        return promiseRejectTypeError(ctx, "Reader is released.");
    }
    const sdata_opt = rsGetDataRaw(brd.stream_obj);
    if (sdata_opt == null) return promiseRejectTypeError(ctx, "Reader is released.");
    const reason = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    return rsCancelInternal(ctx, sdata_opt.?, reason);
}

// ---------------------------------------------------------------------------
// ReadableStream Constructor & Methods
// ---------------------------------------------------------------------------

@c fn qjs_rs_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    let us_arg = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const strat_arg = if (argc > 1) unsafe { argv[1] } else jsUndefined();

    if (jsIsNull(us_arg)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'ReadableStream': parameter 1 is not an object.");
    }
    let owned_us = false;
    if (jsIsUndefined(us_arg)) {
        us_arg = JS_NewObject(ctx);
        owned_us = true;
    } else if (!isObjectOrFn(us_arg)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'ReadableStream': parameter 1 is not an object.");
    } else {
        us_arg = JS_DupValue(ctx, us_arg);
        owned_us = true;
    }
    * = owned_us;

    let is_byte = false;
    const raw_type = unsafe { JS_GetPropertyStr(ctx, us_arg, "type") };
    if (jsIsException(raw_type)) {
        JS_FreeValue(ctx, us_arg);
        return jsException();
    }
    if (!jsIsUndefined(raw_type)) {
        let len: usize = 0;
        const cstr = JS_ToCStringLen2(ctx, &len, raw_type, 0);
        JS_FreeValue(ctx, raw_type);
        if (cstr == null) {
            JS_FreeValue(ctx, us_arg);
            return jsException();
        }
        const type_slice = unsafe { cstr.?[0..len] };
        const eq_bytes = std.mem.eql(u8, type_slice, "bytes");
        JS_FreeCString(ctx, cstr);
        if (!eq_bytes) {
            JS_FreeValue(ctx, us_arg);
            return webidlThrowTypeError(ctx, "Failed to construct 'ReadableStream': Invalid type.");
        }
        is_byte = true;
    } else {
        JS_FreeValue(ctx, raw_type);
    }

    let hwm: f64 = if (is_byte) 0.0 else 1.0;
    let size_fn = jsUndefined();
    if (!extractQueuingStrategy(ctx, strat_arg, hwm, is_byte, &hwm, &size_fn)) {
        JS_FreeValue(ctx, us_arg);
        return jsException();
    }

    const start_fn = unsafe { JS_GetPropertyStr(ctx, us_arg, "start") };
    if (jsIsException(start_fn)) { JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg); return jsException(); }
    if (!jsIsUndefined(start_fn) && !JS_IsFunction(ctx, start_fn)) {
        JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg);
        return webidlThrowTypeError(ctx, "Failed to construct 'ReadableStream': 'start' is not a function.");
    }

    const pull_fn = unsafe { JS_GetPropertyStr(ctx, us_arg, "pull") };
    if (jsIsException(pull_fn)) { JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg); return jsException(); }
    if (!jsIsUndefined(pull_fn) && !JS_IsFunction(ctx, pull_fn)) {
        JS_FreeValue(ctx, pull_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg);
        return webidlThrowTypeError(ctx, "Failed to construct 'ReadableStream': 'pull' is not a function.");
    }

    const cancel_fn = unsafe { JS_GetPropertyStr(ctx, us_arg, "cancel") };
    if (jsIsException(cancel_fn)) { JS_FreeValue(ctx, pull_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg); return jsException(); }
    if (!jsIsUndefined(cancel_fn) && !JS_IsFunction(ctx, cancel_fn)) {
        JS_FreeValue(ctx, cancel_fn); JS_FreeValue(ctx, pull_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg);
        return webidlThrowTypeError(ctx, "Failed to construct 'ReadableStream': 'cancel' is not a function.");
    }

    let auto_alloc_sz: f64 = 0.0;
    if (is_byte) {
        const aac_v = unsafe { JS_GetPropertyStr(ctx, us_arg, "autoAllocateChunkSize") };
        if (jsIsException(aac_v)) {
            JS_FreeValue(ctx, cancel_fn); JS_FreeValue(ctx, pull_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg);
            return jsException();
        }
        if (!jsIsUndefined(aac_v)) {
            let aac_f: f64 = 0.0;
            const rc = JS_ToFloat64(ctx, &aac_f, aac_v);
            JS_FreeValue(ctx, aac_v);
            if (rc < 0 || !std.math.isFinite(aac_f) || aac_f <= 0.0 || aac_f > 9007199254740991.0) {
                JS_FreeValue(ctx, cancel_fn); JS_FreeValue(ctx, pull_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg);
                return webidlThrowTypeError(ctx, "autoAllocateChunkSize must be a positive integer");
            }
            auto_alloc_sz = @trunc(aac_f);
        } else {
            JS_FreeValue(ctx, aac_v);
        }
    }

    const stream_obj = JS_NewObjectClass(ctx, g_rs_class_id);
    if (jsIsException(stream_obj)) {
        JS_FreeValue(ctx, cancel_fn); JS_FreeValue(ctx, pull_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg);
        return stream_obj;
    }

    let ctrl_obj = jsNull();
    if (is_byte) {
        ctrl_obj = JS_NewObjectClass(ctx, g_rs_byte_ctrl_class_id);
        // QuickJS opaque Stream state; released in GC finalizer.
        let cdata = unsafe { std.heap.c_allocator.create(RSByteControllerData) } catch {
            JS_FreeValue(ctx, ctrl_obj);
            JS_FreeValue(ctx, stream_obj);
            JS_FreeValue(ctx, cancel_fn); JS_FreeValue(ctx, pull_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg);
            return webidlThrowTypeError(ctx, "Out of memory");
        };
        cdata.* = RSByteControllerData{ stream_obj: JS_DupValue(ctx, stream_obj) };
        * = JS_SetOpaque(ctrl_obj, cdata);
    } else {
        ctrl_obj = JS_NewObjectClass(ctx, g_rs_ctrl_class_id);
        // QuickJS opaque Stream state; released in GC finalizer.
        let cdata = unsafe { std.heap.c_allocator.create(RSDefaultControllerData) } catch {
            JS_FreeValue(ctx, ctrl_obj);
            JS_FreeValue(ctx, stream_obj);
            JS_FreeValue(ctx, cancel_fn); JS_FreeValue(ctx, pull_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg);
            return webidlThrowTypeError(ctx, "Out of memory");
        };
        cdata.* = RSDefaultControllerData{ stream_obj: JS_DupValue(ctx, stream_obj) };
        * = JS_SetOpaque(ctrl_obj, cdata);
    }

    // QuickJS opaque Stream state; released in GC finalizer.

    let sdata = unsafe { std.heap.c_allocator.create(ReadableStreamData) } catch {
        JS_FreeValue(ctx, ctrl_obj);
        JS_FreeValue(ctx, stream_obj);
        JS_FreeValue(ctx, cancel_fn); JS_FreeValue(ctx, pull_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg);
        return webidlThrowTypeError(ctx, "Out of memory");
    };
    sdata.* = ReadableStreamData{
        underlying_source: us_arg,
        pull_fn: pull_fn,
        cancel_fn: cancel_fn,
        size_fn: size_fn,
        controller_obj: ctrl_obj,
        reader_obj: jsNull(),
        stored_error: jsUndefined(),
        pending_byob_req_obj: jsNull(),
        high_water_mark: hwm,
        queue_total_size: 0.0,
        auto_allocate_chunk_size: auto_alloc_sz,
        state: .readable,
        is_byte_stream: is_byte,
        disturbed: false,
        close_requested: false,
        started: false,
        pulling: false,
        pull_again: false,
    };
    * = JS_SetOpaque(stream_obj, sdata);

    let start_prom = jsUndefined();
    if (JS_IsFunction(ctx, start_fn)) {
        const sres = callFn1(ctx, start_fn, us_arg, ctrl_obj);
        JS_FreeValue(ctx, start_fn);
        if (jsIsException(sres)) {
            JS_FreeValue(ctx, stream_obj);
            return jsException();
        }
        start_prom = promiseResolveVal(ctx, sres);
        JS_FreeValue(ctx, sres);
    } else {
        JS_FreeValue(ctx, start_fn);
        start_prom = promiseResolveVal(ctx, jsUndefined());
    }

    let fdata: [1]JSValue = [stream_obj];
    const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_rs_start_fulfilled, "", 1, 0, 1, @ptrCast(&fdata[0])) };
    const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_rs_start_rejected, "", 1, 0, 1, @ptrCast(&fdata[0])) };
    const chained = promiseThen(ctx, start_prom, on_ok, on_err);
    JS_FreeValue(ctx, chained);
    JS_FreeValue(ctx, on_ok);
    JS_FreeValue(ctx, on_err);
    JS_FreeValue(ctx, start_prom);

    return stream_obj;
}

@c fn qjs_rs_get_locked(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const sdata_opt = rsGetData(ctx, this_val);
    if (sdata_opt == null) return jsException();
    const s = sdata_opt.?;
    return jsBool(!jsIsNull(s.reader_obj) && !jsIsUndefined(s.reader_obj));
}

@c fn qjs_rs_cancel(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const sdata_opt = rsGetData(ctx, this_val);
    if (sdata_opt == null) {
        const exc = JS_GetException(ctx);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    const s = sdata_opt.?;
    if (!jsIsNull(s.reader_obj) && !jsIsUndefined(s.reader_obj)) {
        return promiseRejectTypeError(ctx, "Cannot cancel a locked ReadableStream");
    }
    const reason = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    return rsCancelInternal(ctx, s, reason);
}

@c fn qjs_rs_get_reader(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const sdata_opt = rsGetData(ctx, this_val);
    if (sdata_opt == null) return jsException();
    const s = sdata_opt.?;
    const opts = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    if (!jsIsUndefined(opts) && !jsIsNull(opts)) {
        if (!isObjectOrFn(opts)) {
            return webidlThrowTypeError(ctx, "Failed to execute 'getReader' on 'ReadableStream': parameter 1 is not an object.");
        }
        const mode_val = unsafe { JS_GetPropertyStr(ctx, opts, "mode") };
        if (jsIsException(mode_val)) return jsException();
        if (!jsIsUndefined(mode_val)) {
            let mlen: usize = 0;
            const mcstr = JS_ToCStringLen2(ctx, &mlen, mode_val, 0);
            JS_FreeValue(ctx, mode_val);
            if (mcstr == null) return jsException();
            const is_byob = std.mem.eql(u8, unsafe { mcstr.?[0..mlen] }, "byob");
            JS_FreeCString(ctx, mcstr);
            if (!is_byob) {
                return webidlThrowTypeError(ctx, "Failed to execute 'getReader' on 'ReadableStream': Invalid mode.");
            }
            return createBYOBReader(ctx, this_val, s);
        }
        JS_FreeValue(ctx, mode_val);
    }
    return createDefaultReader(ctx, this_val, s);
}

// ---------------------------------------------------------------------------
// ReadableStream.prototype.tee()
// ---------------------------------------------------------------------------

@c fn qjs_tee_state_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_tee_state_class_id);
    if (ptr == null) return;
    const t = unsafe { @as(*TeeStateData, @ptrCast(ptr.?)) };
    JS_MarkValue(rt, t.stream_obj, mark_func);
    JS_MarkValue(rt, t.reader_obj, mark_func);
    JS_MarkValue(rt, t.ctrl1_obj, mark_func);
    JS_MarkValue(rt, t.ctrl2_obj, mark_func);
    JS_MarkValue(rt, t.cancel_promise, mark_func);
    JS_MarkValue(rt, t.cancel_resolve, mark_func);
    JS_MarkValue(rt, t.cancel_reject, mark_func);
    JS_MarkValue(rt, t.reason1, mark_func);
    JS_MarkValue(rt, t.reason2, mark_func);
    JS_MarkValue(rt, t.closed_error, mark_func);
}

@c fn qjs_tee_state_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_tee_state_class_id);
    if (ptr == null) return;
    let t = unsafe { @as(*TeeStateData, @ptrCast(ptr.?)) };
    JS_FreeValueRT(rt, t.stream_obj);
    JS_FreeValueRT(rt, t.reader_obj);
    JS_FreeValueRT(rt, t.ctrl1_obj);
    JS_FreeValueRT(rt, t.ctrl2_obj);
    JS_FreeValueRT(rt, t.cancel_promise);
    JS_FreeValueRT(rt, t.cancel_resolve);
    JS_FreeValueRT(rt, t.cancel_reject);
    JS_FreeValueRT(rt, t.reason1);
    JS_FreeValueRT(rt, t.reason2);
    JS_FreeValueRT(rt, t.closed_error);
    // QuickJS GC finalizer releases opaque Stream state.
    unsafe { std.heap.c_allocator.destroy(t); }
    * = JS_SetOpaque(val, null);
}

fn teeCallCtrlMethod1(ctx: *JSContext, ctrl: JSValue, method: [*c]const u8, arg0: JSValue) {
    const fn_val = unsafe { JS_GetPropertyStr(ctx, ctrl, method) };
    if (JS_IsFunction(ctx, fn_val)) {
        const res = callFn1(ctx, fn_val, ctrl, arg0);
        if (jsIsException(res)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        } else {
            JS_FreeValue(ctx, res);
        }
    }
    JS_FreeValue(ctx, fn_val);
}

fn teeCallCtrlMethod0(ctx: *JSContext, ctrl: JSValue, method: [*c]const u8) {
    const fn_val = unsafe { JS_GetPropertyStr(ctx, ctrl, method) };
    if (JS_IsFunction(ctx, fn_val)) {
        const res = callFn0(ctx, fn_val, ctrl);
        if (jsIsException(res)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        } else {
            JS_FreeValue(ctx, res);
        }
    }
    JS_FreeValue(ctx, fn_val);
}

@c fn qjs_tee_closed_rejected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const t_obj = unsafe { func_data[0] };
    const this_reader = unsafe { func_data[1] };
    const ptr = JS_GetOpaque(t_obj, g_tee_state_class_id);
    if (ptr == null) return jsUndefined();
    let t = unsafe { @as(*TeeStateData, @ptrCast(ptr.?)) };
    if (!JS_IsSameValue(ctx, this_reader, t.reader_obj)) {
        return jsUndefined();
    }
    const err_val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    if (t.reading) {
        t.has_closed_error = true;
        JS_FreeValue(ctx, t.closed_error);
        t.closed_error = JS_DupValue(ctx, err_val);
        return jsUndefined();
    }
    teeCallCtrlMethod1(ctx, t.ctrl1_obj, "error", err_val);
    teeCallCtrlMethod1(ctx, t.ctrl2_obj, "error", err_val);
    if (!t.canceled1 || !t.canceled2) {
        resolveFnCall(ctx, t.cancel_resolve, jsUndefined());
    }
    return jsUndefined();
}

fn teeAttachReaderClosed(ctx: *JSContext, t_obj: JSValue, reader_obj: JSValue) {
    let fdata: [2]JSValue = [t_obj, reader_obj];
    const r_closed = unsafe { JS_GetPropertyStr(ctx, reader_obj, "closed") };
    const on_closed_err = unsafe { JS_NewCFunctionData2(ctx, qjs_tee_closed_rejected, "", 1, 0, 2, @ptrCast(&fdata[0])) };
    const c_chained = promiseThen(ctx, r_closed, jsUndefined(), on_closed_err);
    JS_FreeValue(ctx, c_chained);
    JS_FreeValue(ctx, on_closed_err);
    JS_FreeValue(ctx, r_closed);
}

fn teeSwitchReader(ctx: *JSContext, t_obj: JSValue, t: *TeeStateData, to_byob: bool): bool {
    if (t.is_byob_reader == to_byob) return true;
    const rel_fn = unsafe { JS_GetPropertyStr(ctx, t.reader_obj, "releaseLock") };
    if (JS_IsFunction(ctx, rel_fn)) {
        const res = callFn0(ctx, rel_fn, t.reader_obj);
        if (jsIsException(res)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        } else {
            JS_FreeValue(ctx, res);
        }
    }
    JS_FreeValue(ctx, rel_fn);
    JS_FreeValue(ctx, t.reader_obj);
    t.reader_obj = jsNull();

    const sdata_opt = rsGetDataRaw(t.stream_obj);
    if (sdata_opt == null) return false;
    const s = sdata_opt.?;
    const new_reader = if (to_byob) createBYOBReader(ctx, t.stream_obj, s) else createDefaultReader(ctx, t.stream_obj, s);
    if (jsIsException(new_reader)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    t.reader_obj = new_reader;
    t.is_byob_reader = to_byob;
    teeAttachReaderClosed(ctx, t_obj, new_reader);
    return true;
}

@c fn qjs_tee_read_fulfilled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    const t_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(t_obj, g_tee_state_class_id);
    if (ptr == null) return jsUndefined();
    let t = unsafe { @as(*TeeStateData, @ptrCast(ptr.?)) };
    const res_obj = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const done_val = unsafe { JS_GetPropertyStr(ctx, res_obj, "done") };
    const is_done = jsToBool(ctx, done_val);
    JS_FreeValue(ctx, done_val);
    t.read_again_1 = false;
    t.read_again_2 = false;
    if (is_done) {
        t.reading = false;
        if (!t.canceled1) teeCallCtrlMethod0(ctx, t.ctrl1_obj, "close");
        if (!t.canceled2) teeCallCtrlMethod0(ctx, t.ctrl2_obj, "close");
        let responded1 = false;
        let responded2 = false;
        if (magic == 1 || magic == 2) {
            const val = unsafe { JS_GetPropertyStr(ctx, res_obj, "value") };
            if (!jsIsUndefined(val)) {
                const this_ctrl = if (magic == 1) t.ctrl1_obj else t.ctrl2_obj;
                const this_canceled = if (magic == 1) t.canceled1 else t.canceled2;
                if (!this_canceled) {
                    const byob_req = unsafe { JS_GetPropertyStr(ctx, this_ctrl, "byobRequest") };
                    if (!jsIsNull(byob_req) && !jsIsUndefined(byob_req)) {
                        teeCallCtrlMethod1(ctx, byob_req, "respondWithNewView", val);
                        if (magic == 1) { responded1 = true; } else { responded2 = true; }
                    }
                    JS_FreeValue(ctx, byob_req);
                }
            }
            JS_FreeValue(ctx, val);
        }
        if (!t.canceled1 && !responded1) {
            const byob_req1 = unsafe { JS_GetPropertyStr(ctx, t.ctrl1_obj, "byobRequest") };
            if (!jsIsNull(byob_req1) && !jsIsUndefined(byob_req1)) {
                teeCallCtrlMethod1(ctx, byob_req1, "respond", jsInt(0));
            }
            JS_FreeValue(ctx, byob_req1);
        }
        if (!t.canceled2 && !responded2) {
            const byob_req2 = unsafe { JS_GetPropertyStr(ctx, t.ctrl2_obj, "byobRequest") };
            if (!jsIsNull(byob_req2) && !jsIsUndefined(byob_req2)) {
                teeCallCtrlMethod1(ctx, byob_req2, "respond", jsInt(0));
            }
            JS_FreeValue(ctx, byob_req2);
        }
        if (!t.canceled1 || !t.canceled2) {
            resolveFnCall(ctx, t.cancel_resolve, jsUndefined());
        }
        return jsUndefined();
    }
    const val = unsafe { JS_GetPropertyStr(ctx, res_obj, "value") };
    if (magic == 1) {
        if (!t.canceled2) {
            const val2 = cloneAsUint8Array(ctx, val);
            teeCallCtrlMethod1(ctx, t.ctrl2_obj, "enqueue", val2);
            JS_FreeValue(ctx, val2);
        }
        if (!t.canceled1) {
            const byob_req = unsafe { JS_GetPropertyStr(ctx, t.ctrl1_obj, "byobRequest") };
            if (!jsIsNull(byob_req) && !jsIsUndefined(byob_req)) {
                teeCallCtrlMethod1(ctx, byob_req, "respondWithNewView", val);
            } else {
                teeCallCtrlMethod1(ctx, t.ctrl1_obj, "enqueue", val);
            }
            JS_FreeValue(ctx, byob_req);
        }
    } else if (magic == 2) {
        if (!t.canceled1) {
            const val1 = cloneAsUint8Array(ctx, val);
            teeCallCtrlMethod1(ctx, t.ctrl1_obj, "enqueue", val1);
            JS_FreeValue(ctx, val1);
        }
        if (!t.canceled2) {
            const byob_req = unsafe { JS_GetPropertyStr(ctx, t.ctrl2_obj, "byobRequest") };
            if (!jsIsNull(byob_req) && !jsIsUndefined(byob_req)) {
                teeCallCtrlMethod1(ctx, byob_req, "respondWithNewView", val);
            } else {
                teeCallCtrlMethod1(ctx, t.ctrl2_obj, "enqueue", val);
            }
            JS_FreeValue(ctx, byob_req);
        }
    } else {
        if (!t.canceled1) {
            const val1 = cloneChunkIfViewOrAB(ctx, val);
            teeCallCtrlMethod1(ctx, t.ctrl1_obj, "enqueue", val1);
            JS_FreeValue(ctx, val1);
        }
        if (!t.canceled2) {
            const val2 = if (t.is_byte_stream && !t.canceled1) cloneAsUint8Array(ctx, val) else cloneChunkIfViewOrAB(ctx, val);
            teeCallCtrlMethod1(ctx, t.ctrl2_obj, "enqueue", val2);
            JS_FreeValue(ctx, val2);
        }
    }
    JS_FreeValue(ctx, val);
    t.reading = false;
    if (t.has_closed_error) {
        teeCallCtrlMethod1(ctx, t.ctrl1_obj, "error", t.closed_error);
        teeCallCtrlMethod1(ctx, t.ctrl2_obj, "error", t.closed_error);
        if (!t.canceled1 || !t.canceled2) {
            resolveFnCall(ctx, t.cancel_resolve, jsUndefined());
        }
        return jsUndefined();
    }
    if (t.read_again_1) {
        t.read_again_1 = false;
        teeStartPull(ctx, t_obj, t, 1);
    } else if (t.read_again_2) {
        t.read_again_2 = false;
        teeStartPull(ctx, t_obj, t, 2);
    }
    return jsUndefined();
}

@c fn qjs_tee_read_rejected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const t_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(t_obj, g_tee_state_class_id);
    if (ptr == null) return jsUndefined();
    let t = unsafe { @as(*TeeStateData, @ptrCast(ptr.?)) };
    const err_val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    t.reading = false;
    teeCallCtrlMethod1(ctx, t.ctrl1_obj, "error", err_val);
    teeCallCtrlMethod1(ctx, t.ctrl2_obj, "error", err_val);
    if (!t.canceled1 || !t.canceled2) {
        resolveFnCall(ctx, t.cancel_resolve, jsUndefined());
    }
    return jsUndefined();
}

fn teeStartPull(ctx: *JSContext, t_obj: JSValue, t: *TeeStateData, branch: i32) {
    if (t.reading) {
        if (branch == 2) {
            t.read_again_2 = true;
        } else {
            t.read_again_1 = true;
        }
        return;
    }
    if (t.is_byte_stream) {
        const ctrl = if (branch == 2) t.ctrl2_obj else t.ctrl1_obj;
        const byob_req = unsafe { JS_GetPropertyStr(ctx, ctrl, "byobRequest") };
        if (!jsIsNull(byob_req) && !jsIsUndefined(byob_req)) {
            const view = unsafe { JS_GetPropertyStr(ctx, byob_req, "view") };
            JS_FreeValue(ctx, byob_req);
            if (!teeSwitchReader(ctx, t_obj, t, true)) {
                JS_FreeValue(ctx, view);
                return;
            }
            t.reading = true;
            const read_fn = unsafe { JS_GetPropertyStr(ctx, t.reader_obj, "read") };
            const read_prom = callFn1(ctx, read_fn, t.reader_obj, view);
            JS_FreeValue(ctx, read_fn);
            JS_FreeValue(ctx, view);
            let fdata: [1]JSValue = [t_obj];
            const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_tee_read_fulfilled, "", 1, branch, 1, @ptrCast(&fdata[0])) };
            const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_tee_read_rejected, "", 1, branch, 1, @ptrCast(&fdata[0])) };
            const chained = promiseThen(ctx, read_prom, on_ok, on_err);
            JS_FreeValue(ctx, chained);
            JS_FreeValue(ctx, on_ok);
            JS_FreeValue(ctx, on_err);
            JS_FreeValue(ctx, read_prom);
            return;
        }
        JS_FreeValue(ctx, byob_req);
        if (!teeSwitchReader(ctx, t_obj, t, false)) return;
    }
    t.reading = true;
    const read_fn = unsafe { JS_GetPropertyStr(ctx, t.reader_obj, "read") };
    const read_prom = callFn0(ctx, read_fn, t.reader_obj);
    JS_FreeValue(ctx, read_fn);
    let fdata: [1]JSValue = [t_obj];
    const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_tee_read_fulfilled, "", 1, 0, 1, @ptrCast(&fdata[0])) };
    const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_tee_read_rejected, "", 1, 0, 1, @ptrCast(&fdata[0])) };
    const chained = promiseThen(ctx, read_prom, on_ok, on_err);
    JS_FreeValue(ctx, chained);
    JS_FreeValue(ctx, on_ok);
    JS_FreeValue(ctx, on_err);
    JS_FreeValue(ctx, read_prom);
}

@c fn qjs_tee_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    const t_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(t_obj, g_tee_state_class_id);
    if (ptr == null) return jsUndefined();
    let t = unsafe { @as(*TeeStateData, @ptrCast(ptr.?)) };
    const ctrl = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    if (magic == 1) {
        JS_FreeValue(ctx, t.ctrl1_obj);
        t.ctrl1_obj = JS_DupValue(ctx, ctrl);
    } else {
        JS_FreeValue(ctx, t.ctrl2_obj);
        t.ctrl2_obj = JS_DupValue(ctx, ctrl);
    }
    return jsUndefined();
}

@c fn qjs_tee_pull(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const t_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(t_obj, g_tee_state_class_id);
    if (ptr == null) return promiseResolveVal(ctx, jsUndefined());
    let t = unsafe { @as(*TeeStateData, @ptrCast(ptr.?)) };
    teeStartPull(ctx, t_obj, t, magic);
    return promiseResolveVal(ctx, jsUndefined());
}

@c fn qjs_tee_cancel(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    const t_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(t_obj, g_tee_state_class_id);
    if (ptr == null) return promiseResolveVal(ctx, jsUndefined());
    let t = unsafe { @as(*TeeStateData, @ptrCast(ptr.?)) };
    const reason = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    if (magic == 1) {
        t.canceled1 = true;
        JS_FreeValue(ctx, t.reason1);
        t.reason1 = JS_DupValue(ctx, reason);
    } else {
        t.canceled2 = true;
        JS_FreeValue(ctx, t.reason2);
        t.reason2 = JS_DupValue(ctx, reason);
    }
    if (t.canceled1 && t.canceled2) {
        const arr = JS_NewArray(ctx);
        unsafe {
            * = JS_SetPropertyUint32(ctx, arr, 0, JS_DupValue(ctx, t.reason1));
            * = JS_SetPropertyUint32(ctx, arr, 1, JS_DupValue(ctx, t.reason2));
        }
        const cancel_fn = unsafe { JS_GetPropertyStr(ctx, t.reader_obj, "cancel") };
        const cp = callFn1(ctx, cancel_fn, t.reader_obj, arr);
        JS_FreeValue(ctx, cancel_fn);
        JS_FreeValue(ctx, arr);
        const chained = promiseThen(ctx, cp, t.cancel_resolve, t.cancel_reject);
        JS_FreeValue(ctx, chained);
        JS_FreeValue(ctx, cp);
    }
    return JS_DupValue(ctx, t.cancel_promise);
}

@c fn qjs_rs_tee(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const sdata_opt = rsGetData(ctx, this_val);
    if (sdata_opt == null) return jsException();
    let s = sdata_opt.?;
    const reader_obj = createDefaultReader(ctx, this_val, s);
    if (jsIsException(reader_obj)) return reader_obj;

    const t_obj = JS_NewObjectClass(ctx, g_tee_state_class_id);
    if (jsIsException(t_obj)) { JS_FreeValue(ctx, reader_obj); return t_obj; }
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const c_prom = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    if (jsIsException(c_prom)) {
        JS_FreeValue(ctx, t_obj);
        JS_FreeValue(ctx, reader_obj);
        return c_prom;
    }
    // QuickJS opaque Stream state; released in GC finalizer.
    let t = unsafe { std.heap.c_allocator.create(TeeStateData) } catch {
        JS_FreeValue(ctx, c_prom); JS_FreeValue(ctx, funcs[0]); JS_FreeValue(ctx, funcs[1]);
        JS_FreeValue(ctx, t_obj); JS_FreeValue(ctx, reader_obj);
        return webidlThrowTypeError(ctx, "Out of memory");
    };
    t.* = TeeStateData{
        stream_obj: JS_DupValue(ctx, this_val),
        reader_obj: reader_obj,
        ctrl1_obj: jsUndefined(),
        ctrl2_obj: jsUndefined(),
        cancel_promise: c_prom,
        cancel_resolve: funcs[0],
        cancel_reject: funcs[1],
        reason1: jsUndefined(),
        reason2: jsUndefined(),
        closed_error: jsUndefined(),
        canceled1: false,
        canceled2: false,
        reading: false,
        read_again_1: false,
        read_again_2: false,
        has_closed_error: false,
        is_byte_stream: s.is_byte_stream,
        is_byob_reader: false,
    };
    * = JS_SetOpaque(t_obj, t);

    teeAttachReaderClosed(ctx, t_obj, reader_obj);

    const g = JS_GetGlobalObject(ctx);
    const rs_ctor = unsafe { JS_GetPropertyStr(ctx, g, "ReadableStream") };
    JS_FreeValue(ctx, g);

    let fdata: [1]JSValue = [t_obj];
    const us1 = JS_NewObject(ctx);
    unsafe {
        if (s.is_byte_stream) {
            * = JS_SetPropertyStr(ctx, us1, "type", jsNewString(ctx, "bytes"));
        }
        * = JS_SetPropertyStr(ctx, us1, "start", JS_NewCFunctionData2(ctx, qjs_tee_start, "start", 1, 1, 1, @ptrCast(&fdata[0])));
        * = JS_SetPropertyStr(ctx, us1, "pull", JS_NewCFunctionData2(ctx, qjs_tee_pull, "pull", 0, 1, 1, @ptrCast(&fdata[0])));
        * = JS_SetPropertyStr(ctx, us1, "cancel", JS_NewCFunctionData2(ctx, qjs_tee_cancel, "cancel", 1, 1, 1, @ptrCast(&fdata[0])));
    }
    let a1: [1]JSValue = [us1];
    const s1 = JS_CallConstructor(ctx, rs_ctor, 1, unsafe { @ptrCast(&a1[0]) });
    JS_FreeValue(ctx, us1);
    if (jsIsException(s1)) { JS_FreeValue(ctx, rs_ctor); JS_FreeValue(ctx, t_obj); return s1; }

    const us2 = JS_NewObject(ctx);
    unsafe {
        if (s.is_byte_stream) {
            * = JS_SetPropertyStr(ctx, us2, "type", jsNewString(ctx, "bytes"));
        }
        * = JS_SetPropertyStr(ctx, us2, "start", JS_NewCFunctionData2(ctx, qjs_tee_start, "start", 1, 2, 1, @ptrCast(&fdata[0])));
        * = JS_SetPropertyStr(ctx, us2, "pull", JS_NewCFunctionData2(ctx, qjs_tee_pull, "pull", 0, 2, 1, @ptrCast(&fdata[0])));
        * = JS_SetPropertyStr(ctx, us2, "cancel", JS_NewCFunctionData2(ctx, qjs_tee_cancel, "cancel", 1, 2, 1, @ptrCast(&fdata[0])));
    }
    let a2: [1]JSValue = [us2];
    const s2 = JS_CallConstructor(ctx, rs_ctor, 1, unsafe { @ptrCast(&a2[0]) });
    JS_FreeValue(ctx, us2);
    JS_FreeValue(ctx, rs_ctor);
    JS_FreeValue(ctx, t_obj);
    if (jsIsException(s2)) { JS_FreeValue(ctx, s1); return s2; }

    const pair = JS_NewArray(ctx);
    unsafe {
        * = JS_SetPropertyUint32(ctx, pair, 0, s1);
        * = JS_SetPropertyUint32(ctx, pair, 1, s2);
    }
    return pair;
}

// ---------------------------------------------------------------------------
// ReadableStream.prototype.pipeTo() & pipeThrough()
// ---------------------------------------------------------------------------

@c fn qjs_pipe_state_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_pipe_state_class_id);
    if (ptr == null) return;
    const p = unsafe { @as(*PipeStateData, @ptrCast(ptr.?)) };
    JS_MarkValue(rt, p.source_obj, mark_func);
    JS_MarkValue(rt, p.dest_obj, mark_func);
    JS_MarkValue(rt, p.reader_obj, mark_func);
    JS_MarkValue(rt, p.writer_obj, mark_func);
    JS_MarkValue(rt, p.signal_obj, mark_func);
    JS_MarkValue(rt, p.abort_listener, mark_func);
    JS_MarkValue(rt, p.pipe_promise, mark_func);
    JS_MarkValue(rt, p.pipe_resolve, mark_func);
    JS_MarkValue(rt, p.pipe_reject, mark_func);
    JS_MarkValue(rt, p.current_write, mark_func);
    JS_MarkValue(rt, p.pending_err, mark_func);
}

@c fn qjs_pipe_state_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_pipe_state_class_id);
    if (ptr == null) return;
    let p = unsafe { @as(*PipeStateData, @ptrCast(ptr.?)) };
    JS_FreeValueRT(rt, p.source_obj);
    JS_FreeValueRT(rt, p.dest_obj);
    JS_FreeValueRT(rt, p.reader_obj);
    JS_FreeValueRT(rt, p.writer_obj);
    JS_FreeValueRT(rt, p.signal_obj);
    JS_FreeValueRT(rt, p.abort_listener);
    JS_FreeValueRT(rt, p.pipe_promise);
    JS_FreeValueRT(rt, p.pipe_resolve);
    JS_FreeValueRT(rt, p.pipe_reject);
    JS_FreeValueRT(rt, p.current_write);
    JS_FreeValueRT(rt, p.pending_err);
    // QuickJS GC finalizer releases opaque Stream state.
    unsafe { std.heap.c_allocator.destroy(p); }
    * = JS_SetOpaque(val, null);
}

fn pipeCleanupSignal(ctx: *JSContext, p: *PipeStateData) {
    if (!jsIsUndefined(p.signal_obj) && !jsIsNull(p.signal_obj) && !jsIsNull(p.abort_listener)) {
        const rem_fn = unsafe { JS_GetPropertyStr(ctx, p.signal_obj, "removeEventListener") };
        if (JS_IsFunction(ctx, rem_fn)) {
            const ev_name = jsNewString(ctx, "abort");
            const r = callFn2(ctx, rem_fn, p.signal_obj, ev_name, p.abort_listener);
            JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, ev_name);
        }
        JS_FreeValue(ctx, rem_fn);
        JS_FreeValue(ctx, p.abort_listener);
        p.abort_listener = jsNull();
    }
}

fn pipeFinalize(ctx: *JSContext, p: *PipeStateData, is_error: bool, err_val: JSValue) {
    const rel_r = unsafe { JS_GetPropertyStr(ctx, p.reader_obj, "releaseLock") };
    if (JS_IsFunction(ctx, rel_r)) {
        const res = callFn0(ctx, rel_r, p.reader_obj);
        JS_FreeValue(ctx, res);
    }
    JS_FreeValue(ctx, rel_r);

    const rel_w = unsafe { JS_GetPropertyStr(ctx, p.writer_obj, "releaseLock") };
    if (JS_IsFunction(ctx, rel_w)) {
        const res = callFn0(ctx, rel_w, p.writer_obj);
        JS_FreeValue(ctx, res);
    }
    JS_FreeValue(ctx, rel_w);

    if (is_error) {
        resolveFnCall(ctx, p.pipe_reject, err_val);
    } else {
        resolveFnCall(ctx, p.pipe_resolve, jsUndefined());
    }
}

@c fn qjs_pipe_after_write_finalize(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const p_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(p_obj, g_pipe_state_class_id);
    if (ptr == null) return jsUndefined();
    let p = unsafe { @as(*PipeStateData, @ptrCast(ptr.?)) };
    pipeFinalize(ctx, p, p.original_is_error, p.pending_err);
    return jsUndefined();
}

fn pipeShutdown(ctx: *JSContext, p_obj: JSValue, p: *PipeStateData, is_error: bool, err_val: JSValue) {
    if (p.shutting_down) return;
    p.shutting_down = true;
    pipeCleanupSignal(ctx, p);
    p.original_is_error = is_error;
    JS_FreeValue(ctx, p.pending_err);
    p.pending_err = JS_DupValue(ctx, err_val);
    if (!p.in_flight_write) {
        pipeFinalize(ctx, p, is_error, err_val);
    } else {
        let fdata: [1]JSValue = [p_obj];
        const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_pipe_after_write_finalize, "", 0, 0, 1, @ptrCast(&fdata[0])) };
        const ch = promiseThen(ctx, p.current_write, cb, cb);
        JS_FreeValue(ctx, ch);
        JS_FreeValue(ctx, cb);
    }
}

@c fn qjs_pipe_action_done(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const p_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(p_obj, g_pipe_state_class_id);
    if (ptr == null) return jsUndefined();
    let p = unsafe { @as(*PipeStateData, @ptrCast(ptr.?)) };
    pipeFinalize(ctx, p, p.original_is_error, p.pending_err);
    return jsUndefined();
}

@c fn qjs_pipe_action_err(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const p_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(p_obj, g_pipe_state_class_id);
    if (ptr == null) return jsUndefined();
    let p = unsafe { @as(*PipeStateData, @ptrCast(ptr.?)) };
    const new_err = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    pipeFinalize(ctx, p, true, new_err);
    return jsUndefined();
}

fn pipeRunActionPromise(ctx: *JSContext, p_obj: JSValue, action_prom: JSValue) {
    let fdata: [1]JSValue = [p_obj];
    const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_pipe_action_done, "", 0, 0, 1, @ptrCast(&fdata[0])) };
    const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_pipe_action_err, "", 1, 0, 1, @ptrCast(&fdata[0])) };
    const ch = promiseThen(ctx, action_prom, on_ok, on_err);
    JS_FreeValue(ctx, ch);
    JS_FreeValue(ctx, on_ok);
    JS_FreeValue(ctx, on_err);
    JS_FreeValue(ctx, action_prom);
}

// magic: 1 = closeDest, 2 = writer.abort(pending_err), 3 = reader.cancel(pending_err), 4 = abortAction(pending_err)
@c fn qjs_pipe_run_deferred_action(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const p_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(p_obj, g_pipe_state_class_id);
    if (ptr == null) return jsUndefined();
    let p = unsafe { @as(*PipeStateData, @ptrCast(ptr.?)) };
    let ap = jsUndefined();
    if (magic == 1) {
        const w_opt = wsGetDataRaw(p.dest_obj);
        if (w_opt != null) {
            const w = w_opt.?;
            if (w.state == .closed || w.has_close_req || w.in_flight_close) {
                ap = promiseResolveVal(ctx, jsUndefined());
            } else if (w.state == .errored) {
                ap = promiseRejectVal(ctx, w.stored_error);
            } else {
                const close_fn = unsafe { JS_GetPropertyStr(ctx, p.writer_obj, "close") };
                ap = callFn0(ctx, close_fn, p.writer_obj);
                JS_FreeValue(ctx, close_fn);
            }
        } else {
            ap = promiseResolveVal(ctx, jsUndefined());
        }
    } else if (magic == 2) {
        const abort_fn = unsafe { JS_GetPropertyStr(ctx, p.writer_obj, "abort") };
        ap = callFn1(ctx, abort_fn, p.writer_obj, p.pending_err);
        JS_FreeValue(ctx, abort_fn);
    } else if (magic == 3) {
        const cancel_fn = unsafe { JS_GetPropertyStr(ctx, p.reader_obj, "cancel") };
        ap = callFn1(ctx, cancel_fn, p.reader_obj, p.pending_err);
        JS_FreeValue(ctx, cancel_fn);
    } else {
        ap = pipeAbortActionPromise(ctx, p_obj, p, p.pending_err);
    }
    pipeRunActionPromise(ctx, p_obj, ap);
    return jsUndefined();
}

@c fn qjs_pipe_abort_then_cancel(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const p_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(p_obj, g_pipe_state_class_id);
    if (ptr == null) return promiseResolveVal(ctx, jsUndefined());
    let p = unsafe { @as(*PipeStateData, @ptrCast(ptr.?)) };
    if (magic == 1) {
        // abort succeeded -> run cancel if not preventCancel
        if (p.prevent_cancel) return promiseResolveVal(ctx, jsUndefined());
        const cancel_fn = unsafe { JS_GetPropertyStr(ctx, p.reader_obj, "cancel") };
        const cp = callFn1(ctx, cancel_fn, p.reader_obj, p.pending_err);
        JS_FreeValue(ctx, cancel_fn);
        return cp;
    }
    return promiseResolveVal(ctx, jsUndefined());
}

fn pipeAbortActionPromise(ctx: *JSContext, p_obj: JSValue, p: *PipeStateData, err_val: JSValue): JSValue {
    let abort_prom = promiseResolveVal(ctx, jsUndefined());
    if (!p.prevent_abort) {
        const abort_fn = unsafe { JS_GetPropertyStr(ctx, p.writer_obj, "abort") };
        const ap = callFn1(ctx, abort_fn, p.writer_obj, err_val);
        JS_FreeValue(ctx, abort_fn);
        JS_FreeValue(ctx, abort_prom);
        abort_prom = ap;
    }
    let fdata: [1]JSValue = [p_obj];
    const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_pipe_abort_then_cancel, "", 0, 1, 1, @ptrCast(&fdata[0])) };
    const out = promiseThen(ctx, abort_prom, on_ok, jsUndefined());
    JS_FreeValue(ctx, on_ok);
    JS_FreeValue(ctx, abort_prom);
    return out;
}

fn pipeShutdownWithAction(ctx: *JSContext, p_obj: JSValue, p: *PipeStateData, magic: i32, is_error: bool, err_val: JSValue) {
    if (p.shutting_down) return;
    p.shutting_down = true;
    pipeCleanupSignal(ctx, p);
    p.original_is_error = is_error;
    JS_FreeValue(ctx, p.pending_err);
    p.pending_err = JS_DupValue(ctx, err_val);
    let fdata: [1]JSValue = [p_obj];
    const run_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_pipe_run_deferred_action, "", 0, magic, 1, @ptrCast(&fdata[0])) };
    if (!p.in_flight_write) {
        const res = callFn0(ctx, run_cb, jsUndefined());
        JS_FreeValue(ctx, res);
    } else {
        const ch = promiseThen(ctx, p.current_write, run_cb, run_cb);
        JS_FreeValue(ctx, ch);
    }
    JS_FreeValue(ctx, run_cb);
}

@c fn qjs_pipe_write_settled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const p_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(p_obj, g_pipe_state_class_id);
    if (ptr == null) return jsUndefined();
    let p = unsafe { @as(*PipeStateData, @ptrCast(ptr.?)) };
    p.in_flight_write = false;
    return jsUndefined();
}

@c fn qjs_pipe_read_fulfilled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const p_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(p_obj, g_pipe_state_class_id);
    if (ptr == null) return jsUndefined();
    let p = unsafe { @as(*PipeStateData, @ptrCast(ptr.?)) };
    p.reading = false;
    if (p.shutting_down) return jsUndefined();
    const res_obj = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const done_val = unsafe { JS_GetPropertyStr(ctx, res_obj, "done") };
    const is_done = jsToBool(ctx, done_val);
    JS_FreeValue(ctx, done_val);
    if (is_done) {
        if (!p.prevent_close) {
            pipeShutdownWithAction(ctx, p_obj, p, 1, false, jsUndefined());
        } else {
            pipeShutdown(ctx, p_obj, p, false, jsUndefined());
        }
        return jsUndefined();
    }
    const chunk = unsafe { JS_GetPropertyStr(ctx, res_obj, "value") };
    p.in_flight_write = true;
    const write_fn = unsafe { JS_GetPropertyStr(ctx, p.writer_obj, "write") };
    const wp = callFn1(ctx, write_fn, p.writer_obj, chunk);
    JS_FreeValue(ctx, write_fn);
    JS_FreeValue(ctx, chunk);
    let fdata: [1]JSValue = [p_obj];
    const settled_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_pipe_write_settled, "", 0, 0, 1, @ptrCast(&fdata[0])) };
    JS_FreeValue(ctx, p.current_write);
    p.current_write = promiseThen(ctx, wp, settled_cb, settled_cb);
    markPromiseHandled(ctx, p.current_write);
    JS_FreeValue(ctx, settled_cb);
    JS_FreeValue(ctx, wp);
    pipePump(ctx, p_obj, p);
    return jsUndefined();
}

@c fn qjs_pipe_read_rejected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const p_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(p_obj, g_pipe_state_class_id);
    if (ptr == null) return jsUndefined();
    let p = unsafe { @as(*PipeStateData, @ptrCast(ptr.?)) };
    p.reading = false;
    if (p.shutting_down) return jsUndefined();
    const err_val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    if (!p.prevent_abort) {
        pipeShutdownWithAction(ctx, p_obj, p, 2, true, err_val);
    } else {
        pipeShutdown(ctx, p_obj, p, true, err_val);
    }
    return jsUndefined();
}

@c fn qjs_pipe_ready_fulfilled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const p_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(p_obj, g_pipe_state_class_id);
    if (ptr == null) return jsUndefined();
    let p = unsafe { @as(*PipeStateData, @ptrCast(ptr.?)) };
    if (p.shutting_down) return jsUndefined();
    p.reading = true;
    const read_fn = unsafe { JS_GetPropertyStr(ctx, p.reader_obj, "read") };
    const rp = callFn0(ctx, read_fn, p.reader_obj);
    JS_FreeValue(ctx, read_fn);
    let fdata: [1]JSValue = [p_obj];
    const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_pipe_read_fulfilled, "", 1, 0, 1, @ptrCast(&fdata[0])) };
    const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_pipe_read_rejected, "", 1, 0, 1, @ptrCast(&fdata[0])) };
    const ch = promiseThen(ctx, rp, on_ok, on_err);
    JS_FreeValue(ctx, ch);
    JS_FreeValue(ctx, on_ok);
    JS_FreeValue(ctx, on_err);
    JS_FreeValue(ctx, rp);
    return jsUndefined();
}

fn pipePump(ctx: *JSContext, p_obj: JSValue, p: *PipeStateData) {
    if (p.shutting_down) return;
    const ready_prom = unsafe { JS_GetPropertyStr(ctx, p.writer_obj, "ready") };
    let fdata: [1]JSValue = [p_obj];
    const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_pipe_ready_fulfilled, "", 0, 0, 1, @ptrCast(&fdata[0])) };
    const ch = promiseThen(ctx, ready_prom, on_ok, jsUndefined());
    JS_FreeValue(ctx, ch);
    JS_FreeValue(ctx, on_ok);
    JS_FreeValue(ctx, ready_prom);
}

@c fn qjs_pipe_on_abort(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const p_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(p_obj, g_pipe_state_class_id);
    if (ptr == null) return jsUndefined();
    let p = unsafe { @as(*PipeStateData, @ptrCast(ptr.?)) };
    let err_val = unsafe { JS_GetPropertyStr(ctx, p.signal_obj, "reason") };
    if (jsIsUndefined(err_val)) {
        JS_FreeValue(ctx, err_val);
        err_val = makeTypeErrorObj(ctx, "The operation was aborted.");
    }
    pipeShutdownWithAction(ctx, p_obj, p, 4, true, err_val);
    JS_FreeValue(ctx, err_val);
    return jsUndefined();
}

@c fn qjs_pipe_reader_closed_ok(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const p_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(p_obj, g_pipe_state_class_id);
    if (ptr == null) return jsUndefined();
    let p = unsafe { @as(*PipeStateData, @ptrCast(ptr.?)) };
    if (p.reading || p.shutting_down) return jsUndefined();
    if (!p.prevent_close) {
        pipeShutdownWithAction(ctx, p_obj, p, 1, false, jsUndefined());
    } else {
        pipeShutdown(ctx, p_obj, p, false, jsUndefined());
    }
    return jsUndefined();
}

@c fn qjs_pipe_reader_closed_err(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const p_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(p_obj, g_pipe_state_class_id);
    if (ptr == null) return jsUndefined();
    let p = unsafe { @as(*PipeStateData, @ptrCast(ptr.?)) };
    if (p.shutting_down) return jsUndefined();
    const err_val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    if (!p.prevent_abort) {
        pipeShutdownWithAction(ctx, p_obj, p, 2, true, err_val);
    } else {
        pipeShutdown(ctx, p_obj, p, true, err_val);
    }
    return jsUndefined();
}

@c fn qjs_pipe_writer_closed_ok(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const p_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(p_obj, g_pipe_state_class_id);
    if (ptr == null) return jsUndefined();
    let p = unsafe { @as(*PipeStateData, @ptrCast(ptr.?)) };
    if (p.shutting_down) return jsUndefined();
    const err_val = makeTypeErrorObj(ctx, "Cannot pipe to a closing or closed WritableStream");
    if (!p.prevent_cancel) {
        pipeShutdownWithAction(ctx, p_obj, p, 3, true, err_val);
    } else {
        pipeShutdown(ctx, p_obj, p, true, err_val);
    }
    JS_FreeValue(ctx, err_val);
    return jsUndefined();
}

@c fn qjs_pipe_writer_closed_err(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const p_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(p_obj, g_pipe_state_class_id);
    if (ptr == null) return jsUndefined();
    let p = unsafe { @as(*PipeStateData, @ptrCast(ptr.?)) };
    if (p.shutting_down) return jsUndefined();
    const err_val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    if (!p.prevent_cancel) {
        pipeShutdownWithAction(ctx, p_obj, p, 3, true, err_val);
    } else {
        pipeShutdown(ctx, p_obj, p, true, err_val);
    }
    return jsUndefined();
}

fn parsePipeOptions(
    ctx: *JSContext,
    options: JSValue,
    out_prevent_abort: *bool,
    out_prevent_cancel: *bool,
    out_prevent_close: *bool,
    out_signal: *JSValue,
): bool {
    out_prevent_abort.* = false;
    out_prevent_cancel.* = false;
    out_prevent_close.* = false;
    out_signal.* = jsUndefined();
    if (jsIsUndefined(options) || jsIsNull(options)) return true;
    if (!isObjectOrFn(options)) {
        * = webidlThrowTypeError(ctx, "options must be an object");
        return false;
    }
    const pa = unsafe { JS_GetPropertyStr(ctx, options, "preventAbort") };
    if (jsIsException(pa)) return false;
    out_prevent_abort.* = jsToBool(ctx, pa);
    JS_FreeValue(ctx, pa);

    const pc = unsafe { JS_GetPropertyStr(ctx, options, "preventCancel") };
    if (jsIsException(pc)) return false;
    out_prevent_cancel.* = jsToBool(ctx, pc);
    JS_FreeValue(ctx, pc);

    const pcl = unsafe { JS_GetPropertyStr(ctx, options, "preventClose") };
    if (jsIsException(pcl)) return false;
    out_prevent_close.* = jsToBool(ctx, pcl);
    JS_FreeValue(ctx, pcl);

    const sig = unsafe { JS_GetPropertyStr(ctx, options, "signal") };
    if (jsIsException(sig)) return false;
    if (!jsIsUndefined(sig)) {
        let is_sig = false;
        if (isObjectOrFn(sig)) {
            const ab_val = unsafe { JS_GetPropertyStr(ctx, sig, "aborted") };
            if (!jsIsException(ab_val) && !jsIsUndefined(ab_val)) {
                is_sig = true;
            }
            JS_FreeValue(ctx, ab_val);
        }
        if (!is_sig) {
            JS_FreeValue(ctx, sig);
            * = webidlThrowTypeError(ctx, "signal must be an AbortSignal");
            return false;
        }
    }
    out_signal.* = sig;
    return true;
}

fn pipeToImpl(
    ctx: *JSContext,
    source_obj: JSValue,
    dest_obj: JSValue,
    prevent_abort: bool,
    prevent_cancel: bool,
    prevent_close: bool,
    signal_obj: JSValue,
): JSValue {
    const sdata_opt = rsGetDataRaw(source_obj);
    const wdata_opt = wsGetDataRaw(dest_obj);
    if (sdata_opt == null || wdata_opt == null) {
        return promiseRejectTypeError(ctx, "Invalid stream");
    }
    let s = sdata_opt.?;
    let w = wdata_opt.?;
    if (!jsIsNull(s.reader_obj) && !jsIsUndefined(s.reader_obj)) {
        return promiseRejectTypeError(ctx, "ReadableStream is locked");
    }
    if (!jsIsNull(w.writer_obj) && !jsIsUndefined(w.writer_obj)) {
        return promiseRejectTypeError(ctx, "WritableStream is locked");
    }
    const reader_obj = createDefaultReader(ctx, source_obj, s);
    if (jsIsException(reader_obj)) {
        const exc = JS_GetException(ctx);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    const writer_obj = createDefaultWriter(ctx, dest_obj, w);
    if (jsIsException(writer_obj)) {
        const rel_r = unsafe { JS_GetPropertyStr(ctx, reader_obj, "releaseLock") };
        if (JS_IsFunction(ctx, rel_r)) {
            const r = callFn0(ctx, rel_r, reader_obj);
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, rel_r);
        JS_FreeValue(ctx, reader_obj);
        const exc = JS_GetException(ctx);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    s.disturbed = true;

    const p_obj = JS_NewObjectClass(ctx, g_pipe_state_class_id);
    if (jsIsException(p_obj)) {
        JS_FreeValue(ctx, reader_obj);
        JS_FreeValue(ctx, writer_obj);
        return p_obj;
    }
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const pipe_prom = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    if (jsIsException(pipe_prom)) {
        JS_FreeValue(ctx, p_obj);
        JS_FreeValue(ctx, reader_obj);
        JS_FreeValue(ctx, writer_obj);
        return pipe_prom;
    }

    // QuickJS opaque Stream state; released in GC finalizer.

    let p = unsafe { std.heap.c_allocator.create(PipeStateData) } catch {
        JS_FreeValue(ctx, pipe_prom); JS_FreeValue(ctx, funcs[0]); JS_FreeValue(ctx, funcs[1]);
        JS_FreeValue(ctx, p_obj); JS_FreeValue(ctx, reader_obj); JS_FreeValue(ctx, writer_obj);
        return promiseRejectTypeError(ctx, "Out of memory");
    };
    p.* = PipeStateData{
        source_obj: JS_DupValue(ctx, source_obj),
        dest_obj: JS_DupValue(ctx, dest_obj),
        reader_obj: reader_obj,
        writer_obj: writer_obj,
        signal_obj: JS_DupValue(ctx, signal_obj),
        abort_listener: jsNull(),
        pipe_promise: JS_DupValue(ctx, pipe_prom),
        pipe_resolve: funcs[0],
        pipe_reject: funcs[1],
        current_write: promiseResolveVal(ctx, jsUndefined()),
        pending_err: jsUndefined(),
        prevent_abort: prevent_abort,
        prevent_cancel: prevent_cancel,
        prevent_close: prevent_close,
        shutting_down: false,
        reading: false,
        in_flight_write: false,
        original_is_error: false,
    };
    * = JS_SetOpaque(p_obj, p);

    let fdata: [1]JSValue = [p_obj];
    if (!jsIsUndefined(signal_obj) && !jsIsNull(signal_obj)) {
        const abort_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_pipe_on_abort, "", 0, 0, 1, @ptrCast(&fdata[0])) };
        p.abort_listener = abort_cb;
        const ab_val = unsafe { JS_GetPropertyStr(ctx, signal_obj, "aborted") };
        const is_aborted = jsToBool(ctx, ab_val);
        JS_FreeValue(ctx, ab_val);
        if (is_aborted) {
            const res = callFn0(ctx, abort_cb, jsUndefined());
            JS_FreeValue(ctx, res);
            JS_FreeValue(ctx, p_obj);
            return pipe_prom;
        }
        const add_fn = unsafe { JS_GetPropertyStr(ctx, signal_obj, "addEventListener") };
        if (JS_IsFunction(ctx, add_fn)) {
            const ev_name = jsNewString(ctx, "abort");
            const opts = JS_NewObject(ctx);
            unsafe { * = JS_SetPropertyStr(ctx, opts, "once", jsBool(true)); }
            let args: [3]JSValue = [ev_name, abort_cb, opts];
            const r = JS_Call(ctx, add_fn, signal_obj, 3, unsafe { @ptrCast(&args[0]) });
            JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, opts);
            JS_FreeValue(ctx, ev_name);
        }
        JS_FreeValue(ctx, add_fn);
    }

    if (s.state == .errored) {
        if (!p.prevent_abort) {
            pipeShutdownWithAction(ctx, p_obj, p, 2, true, s.stored_error);
        } else {
            pipeShutdown(ctx, p_obj, p, true, s.stored_error);
        }
        JS_FreeValue(ctx, p_obj);
        return pipe_prom;
    }
    if (w.state == .errored || w.state == .erroring) {
        if (!p.prevent_cancel) {
            pipeShutdownWithAction(ctx, p_obj, p, 3, true, w.stored_error);
        } else {
            pipeShutdown(ctx, p_obj, p, true, w.stored_error);
        }
        JS_FreeValue(ctx, p_obj);
        return pipe_prom;
    }
    if (s.state == .closed) {
        if (!p.prevent_close) {
            pipeShutdownWithAction(ctx, p_obj, p, 1, false, jsUndefined());
        } else {
            pipeShutdown(ctx, p_obj, p, false, jsUndefined());
        }
        JS_FreeValue(ctx, p_obj);
        return pipe_prom;
    }
    if (w.state == .closed || w.has_close_req || w.in_flight_close) {
        const err_val = makeTypeErrorObj(ctx, "Cannot pipe to a closing or closed WritableStream");
        if (!p.prevent_cancel) {
            pipeShutdownWithAction(ctx, p_obj, p, 3, true, err_val);
        } else {
            pipeShutdown(ctx, p_obj, p, true, err_val);
        }
        JS_FreeValue(ctx, err_val);
        JS_FreeValue(ctx, p_obj);
        return pipe_prom;
    }

    const r_closed = unsafe { JS_GetPropertyStr(ctx, reader_obj, "closed") };
    const rc_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_pipe_reader_closed_ok, "", 0, 0, 1, @ptrCast(&fdata[0])) };
    const rc_err = unsafe { JS_NewCFunctionData2(ctx, qjs_pipe_reader_closed_err, "", 1, 0, 1, @ptrCast(&fdata[0])) };
    const rch = promiseThen(ctx, r_closed, rc_ok, rc_err);
    JS_FreeValue(ctx, rch);
    JS_FreeValue(ctx, rc_ok);
    JS_FreeValue(ctx, rc_err);
    JS_FreeValue(ctx, r_closed);

    const w_closed = unsafe { JS_GetPropertyStr(ctx, writer_obj, "closed") };
    const wc_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_pipe_writer_closed_ok, "", 0, 0, 1, @ptrCast(&fdata[0])) };
    const wc_err = unsafe { JS_NewCFunctionData2(ctx, qjs_pipe_writer_closed_err, "", 1, 0, 1, @ptrCast(&fdata[0])) };
    const wch = promiseThen(ctx, w_closed, wc_ok, wc_err);
    JS_FreeValue(ctx, wch);
    JS_FreeValue(ctx, wc_ok);
    JS_FreeValue(ctx, wc_err);
    JS_FreeValue(ctx, w_closed);

    pipePump(ctx, p_obj, p);
    JS_FreeValue(ctx, p_obj);
    return pipe_prom;
}

@c fn qjs_rs_pipe_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (rsGetDataRaw(this_val) == null) {
        return promiseRejectTypeError(ctx, "Illegal invocation");
    }
    const dest = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    if (wsGetDataRaw(dest) == null) {
        return promiseRejectTypeError(ctx, "dest must be a WritableStream");
    }
    const opts = if (argc > 1) unsafe { argv[1] } else jsUndefined();
    let pa = false;
    let pc = false;
    let pcl = false;
    let sig = jsUndefined();
    if (!parsePipeOptions(ctx, opts, &pa, &pc, &pcl, &sig)) {
        const exc = JS_GetException(ctx);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    const out = pipeToImpl(ctx, this_val, dest, pa, pc, pcl, sig);
    JS_FreeValue(ctx, sig);
    return out;
}

@c fn qjs_rs_pipe_through(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const sdata_opt = rsGetData(ctx, this_val);
    if (sdata_opt == null) return jsException();
    const s = sdata_opt.?;
    const transform = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    if (!isObjectOrFn(transform)) {
        return webidlThrowTypeError(ctx, "pipeThrough requires a TransformStream");
    }
    const readable = unsafe { JS_GetPropertyStr(ctx, transform, "readable") };
    if (jsIsException(readable)) return jsException();
    if (rsGetDataRaw(readable) == null) {
        JS_FreeValue(ctx, readable);
        return webidlThrowTypeError(ctx, "readable must be a ReadableStream");
    }
    const writable = unsafe { JS_GetPropertyStr(ctx, transform, "writable") };
    if (jsIsException(writable)) { JS_FreeValue(ctx, readable); return jsException(); }
    const wdata_opt = wsGetDataRaw(writable);
    if (wdata_opt == null) {
        JS_FreeValue(ctx, writable);
        JS_FreeValue(ctx, readable);
        return webidlThrowTypeError(ctx, "writable must be a WritableStream");
    }
    const w = wdata_opt.?;
    const opts = if (argc > 1) unsafe { argv[1] } else jsUndefined();
    let pa = false;
    let pc = false;
    let pcl = false;
    let sig = jsUndefined();
    if (!parsePipeOptions(ctx, opts, &pa, &pc, &pcl, &sig)) {
        JS_FreeValue(ctx, writable);
        JS_FreeValue(ctx, readable);
        return jsException();
    }
    if (!jsIsNull(s.reader_obj) && !jsIsUndefined(s.reader_obj)) {
        JS_FreeValue(ctx, sig); JS_FreeValue(ctx, writable); JS_FreeValue(ctx, readable);
        return webidlThrowTypeError(ctx, "ReadableStream is locked");
    }
    if (!jsIsNull(w.writer_obj) && !jsIsUndefined(w.writer_obj)) {
        JS_FreeValue(ctx, sig); JS_FreeValue(ctx, writable); JS_FreeValue(ctx, readable);
        return webidlThrowTypeError(ctx, "WritableStream is locked");
    }
    const p = pipeToImpl(ctx, this_val, writable, pa, pc, pcl, sig);
    markPromiseHandled(ctx, p);
    JS_FreeValue(ctx, p);
    JS_FreeValue(ctx, sig);
    JS_FreeValue(ctx, writable);
    return readable;
}

// ---------------------------------------------------------------------------
// ReadableStream.prototype.values() & [Symbol.asyncIterator]
// ---------------------------------------------------------------------------

@c fn qjs_rs_async_iter_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_rs_async_iter_class_id);
    if (ptr == null) return;
    const it = unsafe { @as(*RSAsyncIterData, @ptrCast(ptr.?)) };
    JS_MarkValue(rt, it.reader_obj, mark_func);
    JS_MarkValue(rt, it.ongoing_promise, mark_func);
}

@c fn qjs_rs_async_iter_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_rs_async_iter_class_id);
    if (ptr == null) return;
    let it = unsafe { @as(*RSAsyncIterData, @ptrCast(ptr.?)) };
    JS_FreeValueRT(rt, it.reader_obj);
    JS_FreeValueRT(rt, it.ongoing_promise);
    // QuickJS GC finalizer releases opaque Stream state.
    unsafe { std.heap.c_allocator.destroy(it); }
    * = JS_SetOpaque(val, null);
}

@c fn qjs_rs_async_iter_next_res(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const it_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(it_obj, g_rs_async_iter_class_id);
    if (ptr == null) return jsUndefined();
    let it = unsafe { @as(*RSAsyncIterData, @ptrCast(ptr.?)) };
    const res = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const done_val = unsafe { JS_GetPropertyStr(ctx, res, "done") };
    const is_done = jsToBool(ctx, done_val);
    JS_FreeValue(ctx, done_val);
    if (is_done) {
        it.is_finished = true;
        const rel = unsafe { JS_GetPropertyStr(ctx, it.reader_obj, "releaseLock") };
        if (JS_IsFunction(ctx, rel)) {
            const r = callFn0(ctx, rel, it.reader_obj);
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, rel);
    }
    return JS_DupValue(ctx, res);
}

@c fn qjs_rs_async_iter_next_err(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const it_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(it_obj, g_rs_async_iter_class_id);
    if (ptr != null) {
        let it = unsafe { @as(*RSAsyncIterData, @ptrCast(ptr.?)) };
        it.is_finished = true;
        const rel = unsafe { JS_GetPropertyStr(ctx, it.reader_obj, "releaseLock") };
        if (JS_IsFunction(ctx, rel)) {
            const r = callFn0(ctx, rel, it.reader_obj);
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, rel);
    }
    const err_val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    return JS_Throw(ctx, JS_DupValue(ctx, err_val));
}

@c fn qjs_rs_async_iter_do_next(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const it_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(it_obj, g_rs_async_iter_class_id);
    if (ptr == null) return promiseRejectTypeError(ctx, "Illegal invocation");
    const it = unsafe { @as(*RSAsyncIterData, @ptrCast(ptr.?)) };
    if (it.is_finished) {
        const res = makeReadResult(ctx, jsUndefined(), true);
        const prom = promiseResolveVal(ctx, res);
        JS_FreeValue(ctx, res);
        return prom;
    }
    const read_fn = unsafe { JS_GetPropertyStr(ctx, it.reader_obj, "read") };
    const rp = callFn0(ctx, read_fn, it.reader_obj);
    JS_FreeValue(ctx, read_fn);
    let fdata: [1]JSValue = [it_obj];
    const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_rs_async_iter_next_res, "", 1, 0, 1, @ptrCast(&fdata[0])) };
    const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_rs_async_iter_next_err, "", 1, 0, 1, @ptrCast(&fdata[0])) };
    const out = promiseThen(ctx, rp, on_ok, on_err);
    JS_FreeValue(ctx, on_ok);
    JS_FreeValue(ctx, on_err);
    JS_FreeValue(ctx, rp);
    return out;
}

@c fn qjs_rs_async_iter_next(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_rs_async_iter_class_id);
    if (ptr == null) {
        const exc = JS_GetException(ctx);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    let it = unsafe { @as(*RSAsyncIterData, @ptrCast(ptr.?)) };
    let fdata: [1]JSValue = [this_val];
    const do_next = unsafe { JS_NewCFunctionData2(ctx, qjs_rs_async_iter_do_next, "", 0, 0, 1, @ptrCast(&fdata[0])) };
    let p = jsUndefined();
    if (!jsIsNull(it.ongoing_promise) && !jsIsUndefined(it.ongoing_promise)) {
        p = promiseThen(ctx, it.ongoing_promise, do_next, do_next);
    } else {
        p = callFn0(ctx, do_next, jsUndefined());
    }
    JS_FreeValue(ctx, do_next);
    const noop = unsafe { JS_NewCFunction2(ctx, qjs_streams_noop, "", 0, 0, 0) };
    JS_FreeValue(ctx, it.ongoing_promise);
    it.ongoing_promise = promiseThen(ctx, p, noop, noop);
    JS_FreeValue(ctx, noop);
    return p;
}

@c fn qjs_rs_async_iter_ret_val(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const val = unsafe { func_data[0] };
    return makeReadResult(ctx, val, true);
}

@c fn qjs_rs_async_iter_do_return(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const it_obj = unsafe { func_data[0] };
    const ret_val = unsafe { func_data[1] };
    const ptr = JS_GetOpaque(it_obj, g_rs_async_iter_class_id);
    if (ptr == null) return promiseRejectTypeError(ctx, "Illegal invocation");
    let it = unsafe { @as(*RSAsyncIterData, @ptrCast(ptr.?)) };
    if (it.is_finished) {
        const res = makeReadResult(ctx, ret_val, true);
        const prom = promiseResolveVal(ctx, res);
        JS_FreeValue(ctx, res);
        return prom;
    }
    it.is_finished = true;
    if (!it.prevent_cancel) {
        const cancel_fn = unsafe { JS_GetPropertyStr(ctx, it.reader_obj, "cancel") };
        const cp = callFn1(ctx, cancel_fn, it.reader_obj, ret_val);
        JS_FreeValue(ctx, cancel_fn);
        const rel = unsafe { JS_GetPropertyStr(ctx, it.reader_obj, "releaseLock") };
        if (JS_IsFunction(ctx, rel)) {
            const r = callFn0(ctx, rel, it.reader_obj);
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, rel);
        let rdata: [1]JSValue = [ret_val];
        const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_rs_async_iter_ret_val, "", 0, 0, 1, @ptrCast(&rdata[0])) };
        const out = promiseThen(ctx, cp, on_ok, jsUndefined());
        JS_FreeValue(ctx, on_ok);
        JS_FreeValue(ctx, cp);
        return out;
    }
    const rel = unsafe { JS_GetPropertyStr(ctx, it.reader_obj, "releaseLock") };
    if (JS_IsFunction(ctx, rel)) {
        const r = callFn0(ctx, rel, it.reader_obj);
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, rel);
    const res = makeReadResult(ctx, ret_val, true);
    const prom = promiseResolveVal(ctx, res);
    JS_FreeValue(ctx, res);
    return prom;
}

@c fn qjs_rs_async_iter_return(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_rs_async_iter_class_id);
    if (ptr == null) {
        const exc = JS_GetException(ctx);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    let it = unsafe { @as(*RSAsyncIterData, @ptrCast(ptr.?)) };
    const ret_val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    let fdata: [2]JSValue = [this_val, ret_val];
    const do_ret = unsafe { JS_NewCFunctionData2(ctx, qjs_rs_async_iter_do_return, "", 0, 0, 2, @ptrCast(&fdata[0])) };
    let p = jsUndefined();
    if (!jsIsNull(it.ongoing_promise) && !jsIsUndefined(it.ongoing_promise)) {
        p = promiseThen(ctx, it.ongoing_promise, do_ret, do_ret);
    } else {
        p = callFn0(ctx, do_ret, jsUndefined());
    }
    JS_FreeValue(ctx, do_ret);
    const noop = unsafe { JS_NewCFunction2(ctx, qjs_streams_noop, "", 0, 0, 0) };
    JS_FreeValue(ctx, it.ongoing_promise);
    it.ongoing_promise = promiseThen(ctx, p, noop, noop);
    JS_FreeValue(ctx, noop);
    return p;
}

@c fn qjs_rs_async_iter_self(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return JS_DupValue(ctx, this_val);
}

@c fn qjs_rs_values(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const sdata_opt = rsGetData(ctx, this_val);
    if (sdata_opt == null) return jsException();
    const s = sdata_opt.?;
    let prevent_cancel = false;
    if (argc > 0 && !jsIsUndefined(unsafe { argv[0] }) && !jsIsNull(unsafe { argv[0] })) {
        const pc = unsafe { JS_GetPropertyStr(ctx, argv[0], "preventCancel") };
        if (jsIsException(pc)) return jsException();
        prevent_cancel = jsToBool(ctx, pc);
        JS_FreeValue(ctx, pc);
    }
    const reader_obj = createDefaultReader(ctx, this_val, s);
    if (jsIsException(reader_obj)) return reader_obj;
    const it_obj = JS_NewObjectClass(ctx, g_rs_async_iter_class_id);
    if (jsIsException(it_obj)) { JS_FreeValue(ctx, reader_obj); return it_obj; }
    // QuickJS opaque Stream state; released in GC finalizer.
    let it = unsafe { std.heap.c_allocator.create(RSAsyncIterData) } catch {
        JS_FreeValue(ctx, it_obj);
        JS_FreeValue(ctx, reader_obj);
        return webidlThrowTypeError(ctx, "Out of memory");
    };
    it.* = RSAsyncIterData{
        reader_obj: reader_obj,
        ongoing_promise: jsNull(),
        prevent_cancel: prevent_cancel,
        is_finished: false,
    };
    * = JS_SetOpaque(it_obj, it);
    return it_obj;
}

// ---------------------------------------------------------------------------
// ReadableStream.from(asyncIterable)
// ---------------------------------------------------------------------------

@c fn qjs_from_iter_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_from_iter_state_class_id);
    if (ptr == null) return;
    const f = unsafe { @as(*FromIterStateData, @ptrCast(ptr.?)) };
    JS_MarkValue(rt, f.iter_obj, mark_func);
}

@c fn qjs_from_iter_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_from_iter_state_class_id);
    if (ptr == null) return;
    let f = unsafe { @as(*FromIterStateData, @ptrCast(ptr.?)) };
    JS_FreeValueRT(rt, f.iter_obj);
    // QuickJS GC finalizer releases opaque Stream state.
    unsafe { std.heap.c_allocator.destroy(f); }
    * = JS_SetOpaque(val, null);
}

@c fn qjs_from_enqueue_val(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const ctrl = unsafe { func_data[0] };
    const val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const enq_fn = unsafe { JS_GetPropertyStr(ctx, ctrl, "enqueue") };
    const res = callFn1(ctx, enq_fn, ctrl, val);
    JS_FreeValue(ctx, enq_fn);
    return res;
}

@c fn qjs_from_next_res(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const ctrl = unsafe { func_data[0] };
    const res = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    if (!isObjectOrFn(res)) {
        return webidlThrowTypeError(ctx, "Iterator result is not an object");
    }
    const done_val = unsafe { JS_GetPropertyStr(ctx, res, "done") };
    const is_done = jsToBool(ctx, done_val);
    JS_FreeValue(ctx, done_val);
    if (is_done) {
        const close_fn = unsafe { JS_GetPropertyStr(ctx, ctrl, "close") };
        const cr = callFn0(ctx, close_fn, ctrl);
        JS_FreeValue(ctx, close_fn);
        return cr;
    }
    const val = unsafe { JS_GetPropertyStr(ctx, res, "value") };
    const vp = promiseResolveVal(ctx, val);
    JS_FreeValue(ctx, val);
    let fdata: [1]JSValue = [ctrl];
    const enq_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_from_enqueue_val, "", 1, 0, 1, @ptrCast(&fdata[0])) };
    const out = promiseThen(ctx, vp, enq_cb, jsUndefined());
    JS_FreeValue(ctx, enq_cb);
    JS_FreeValue(ctx, vp);
    return out;
}

@c fn qjs_from_call_next(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const f_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(f_obj, g_from_iter_state_class_id);
    if (ptr == null) return jsUndefined();
    const f = unsafe { @as(*FromIterStateData, @ptrCast(ptr.?)) };
    const next_fn = unsafe { JS_GetPropertyStr(ctx, f.iter_obj, "next") };
    const res = callFn0(ctx, next_fn, f.iter_obj);
    JS_FreeValue(ctx, next_fn);
    return res;
}

@c fn qjs_from_pull(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const f_obj = unsafe { func_data[0] };
    const ctrl = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const p0 = promiseResolveVal(ctx, jsUndefined());
    let fdata1: [1]JSValue = [f_obj];
    const call_next = unsafe { JS_NewCFunctionData2(ctx, qjs_from_call_next, "", 0, 0, 1, @ptrCast(&fdata1[0])) };
    const p1 = promiseThen(ctx, p0, call_next, jsUndefined());
    JS_FreeValue(ctx, call_next);
    JS_FreeValue(ctx, p0);
    let fdata2: [1]JSValue = [ctrl];
    const on_res = unsafe { JS_NewCFunctionData2(ctx, qjs_from_next_res, "", 1, 0, 1, @ptrCast(&fdata2[0])) };
    const out = promiseThen(ctx, p1, on_res, jsUndefined());
    JS_FreeValue(ctx, on_res);
    JS_FreeValue(ctx, p1);
    return out;
}

@c fn qjs_from_check_ret_obj(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const res = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    if (!isObjectOrFn(res)) {
        return webidlThrowTypeError(ctx, "Iterator result is not an object");
    }
    return jsUndefined();
}

@c fn qjs_from_cancel(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const f_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(f_obj, g_from_iter_state_class_id);
    if (ptr == null) return promiseResolveVal(ctx, jsUndefined());
    const f = unsafe { @as(*FromIterStateData, @ptrCast(ptr.?)) };
    const ret_fn = unsafe { JS_GetPropertyStr(ctx, f.iter_obj, "return") };
    if (jsIsException(ret_fn)) {
        const exc = JS_GetException(ctx);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    if (jsIsUndefined(ret_fn) || jsIsNull(ret_fn)) {
        JS_FreeValue(ctx, ret_fn);
        return promiseResolveVal(ctx, jsUndefined());
    }
    if (!JS_IsFunction(ctx, ret_fn)) {
        JS_FreeValue(ctx, ret_fn);
        return promiseRejectTypeError(ctx, "Iterator return is not a function");
    }
    const reason = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const res = callFn1(ctx, ret_fn, f.iter_obj, reason);
    JS_FreeValue(ctx, ret_fn);
    if (jsIsException(res)) {
        const exc = JS_GetException(ctx);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    const rp = promiseResolveVal(ctx, res);
    JS_FreeValue(ctx, res);
    const chk = unsafe { JS_NewCFunction2(ctx, qjs_from_check_ret_obj, "", 1, 0, 0) };
    const out = promiseThen(ctx, rp, chk, jsUndefined());
    JS_FreeValue(ctx, chk);
    JS_FreeValue(ctx, rp);
    return out;
}

@c fn qjs_rs_from(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const iterable = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    if (!isObjectOrFn(iterable)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'from' on 'ReadableStream': parameter 1 is not an object.");
    }
    const async_atom = getSymbolAtom(ctx, "asyncIterator");
    let iter_method = jsUndefined();
    if (async_atom != 0) {
        iter_method = JS_GetProperty(ctx, iterable, async_atom);
        JS_FreeAtom(ctx, async_atom);
        if (jsIsException(iter_method)) return iter_method;
    }
    if (jsIsUndefined(iter_method) || jsIsNull(iter_method)) {
        JS_FreeValue(ctx, iter_method);
        const sync_atom = getSymbolAtom(ctx, "iterator");
        if (sync_atom != 0) {
            iter_method = JS_GetProperty(ctx, iterable, sync_atom);
            JS_FreeAtom(ctx, sync_atom);
            if (jsIsException(iter_method)) return iter_method;
        }
    }
    if (!JS_IsFunction(ctx, iter_method)) {
        JS_FreeValue(ctx, iter_method);
        return webidlThrowTypeError(ctx, "Failed to execute 'from' on 'ReadableStream': object is not iterable.");
    }
    const iter_obj = callFn0(ctx, iter_method, iterable);
    JS_FreeValue(ctx, iter_method);
    if (jsIsException(iter_obj)) return iter_obj;
    if (!isObjectOrFn(iter_obj)) {
        JS_FreeValue(ctx, iter_obj);
        return webidlThrowTypeError(ctx, "Failed to execute 'from' on 'ReadableStream': iterator is not an object.");
    }

    const f_obj = JS_NewObjectClass(ctx, g_from_iter_state_class_id);
    if (jsIsException(f_obj)) { JS_FreeValue(ctx, iter_obj); return f_obj; }
    // QuickJS opaque Stream state; released in GC finalizer.
    let f = unsafe { std.heap.c_allocator.create(FromIterStateData) } catch {
        JS_FreeValue(ctx, f_obj); JS_FreeValue(ctx, iter_obj);
        return webidlThrowTypeError(ctx, "Out of memory");
    };
    f.* = FromIterStateData{ iter_obj: iter_obj };
    * = JS_SetOpaque(f_obj, f);

    let fdata: [1]JSValue = [f_obj];
    const us = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, us, "pull", JS_NewCFunctionData2(ctx, qjs_from_pull, "pull", 1, 0, 1, @ptrCast(&fdata[0])));
        * = JS_SetPropertyStr(ctx, us, "cancel", JS_NewCFunctionData2(ctx, qjs_from_cancel, "cancel", 1, 0, 1, @ptrCast(&fdata[0])));
    }
    const strat = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, strat, "highWaterMark", jsFloat(0.0)); }

    const g = JS_GetGlobalObject(ctx);
    const rs_ctor = unsafe { JS_GetPropertyStr(ctx, g, "ReadableStream") };
    JS_FreeValue(ctx, g);
    let args: [2]JSValue = [us, strat];
    const rs = JS_CallConstructor(ctx, rs_ctor, 2, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, rs_ctor);
    JS_FreeValue(ctx, strat);
    JS_FreeValue(ctx, us);
    JS_FreeValue(ctx, f_obj);
    return rs;
}

// ---------------------------------------------------------------------------
// WritableStream Internal Logic
// ---------------------------------------------------------------------------

fn wsGetData(ctx: *JSContext, obj: JSValue): (*WritableStreamData)? {
    const ptr = webidlCheckBrand(ctx, obj, g_ws_class_id);
    if (ptr == null) return null;
    return unsafe { @as(*WritableStreamData, @ptrCast(ptr.?)) };
}

fn wsGetDataRaw(obj: JSValue): (*WritableStreamData)? {
    const ptr = JS_GetOpaque(obj, g_ws_class_id);
    if (ptr == null) return null;
    return unsafe { @as(*WritableStreamData, @ptrCast(ptr.?)) };
}

fn wsEnsureReadyRejected(ctx: *JSContext, w: *WritableStreamData, err_val: JSValue) {
    if (jsIsNull(w.writer_obj) || jsIsUndefined(w.writer_obj)) return;
    const wptr = JS_GetOpaque(w.writer_obj, g_ws_writer_class_id);
    if (wptr == null) return;
    let wd = unsafe { @as(*WSDefaultWriterData, @ptrCast(wptr.?)) };
    if (wd.ready_settled) {
        if (wd.ready_rejected) return;
        let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
        const np = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
        JS_FreeValue(ctx, wd.ready_promise);
        JS_FreeValue(ctx, wd.ready_resolve);
        JS_FreeValue(ctx, wd.ready_reject);
        wd.ready_promise = np;
        wd.ready_resolve = funcs[0];
        wd.ready_reject = funcs[1];
    }
    wd.ready_settled = true;
    wd.ready_rejected = true;
    resolveFnCall(ctx, wd.ready_reject, err_val);
    markPromiseHandled(ctx, wd.ready_promise);
}

fn wsRejectCloseAndClosedIfNeeded(ctx: *JSContext, w: *WritableStreamData, err_val: JSValue) {
    if (w.has_close_req) {
        w.has_close_req = false;
        resolveFnCall(ctx, w.close_req_reject, err_val);
        JS_FreeValue(ctx, w.close_req_resolve);
        JS_FreeValue(ctx, w.close_req_reject);
        w.close_req_resolve = jsUndefined();
        w.close_req_reject = jsUndefined();
    }
    if (!jsIsNull(w.writer_obj) && !jsIsUndefined(w.writer_obj)) {
        if (wptr := JS_GetOpaque(w.writer_obj, g_ws_writer_class_id)) {
            let wd = unsafe { @as(*WSDefaultWriterData, @ptrCast(wptr)) };
            if (!wd.closed_settled) {
                wd.closed_settled = true;
                resolveFnCall(ctx, wd.closed_reject, err_val);
                markPromiseHandled(ctx, wd.closed_promise);
            }
        }
    }
}

@c fn qjs_ws_abort_fn_ok(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const stream_obj = unsafe { func_data[0] };
    const w_opt = wsGetDataRaw(stream_obj);
    if (w_opt == null) return jsUndefined();
    let w = w_opt.?;
    if (w.has_pending_abort) {
        w.has_pending_abort = false;
        resolveFnCall(ctx, w.pending_abort_resolve, jsUndefined());
        JS_FreeValue(ctx, w.pending_abort_reason);
        JS_FreeValue(ctx, w.pending_abort_promise);
        JS_FreeValue(ctx, w.pending_abort_resolve);
        JS_FreeValue(ctx, w.pending_abort_reject);
        w.pending_abort_reason = jsUndefined();
        w.pending_abort_promise = jsUndefined();
        w.pending_abort_resolve = jsUndefined();
        w.pending_abort_reject = jsUndefined();
    }
    wsRejectCloseAndClosedIfNeeded(ctx, w, w.stored_error);
    return jsUndefined();
}

@c fn qjs_ws_abort_fn_err(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const stream_obj = unsafe { func_data[0] };
    const w_opt = wsGetDataRaw(stream_obj);
    if (w_opt == null) return jsUndefined();
    let w = w_opt.?;
    const abort_err = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    if (w.has_pending_abort) {
        w.has_pending_abort = false;
        resolveFnCall(ctx, w.pending_abort_reject, abort_err);
        JS_FreeValue(ctx, w.pending_abort_reason);
        JS_FreeValue(ctx, w.pending_abort_promise);
        JS_FreeValue(ctx, w.pending_abort_resolve);
        JS_FreeValue(ctx, w.pending_abort_reject);
        w.pending_abort_reason = jsUndefined();
        w.pending_abort_promise = jsUndefined();
        w.pending_abort_resolve = jsUndefined();
        w.pending_abort_reject = jsUndefined();
    }
    wsRejectCloseAndClosedIfNeeded(ctx, w, w.stored_error);
    return jsUndefined();
}

fn wsFinishErroring(ctx: *JSContext, stream_obj: JSValue, w: *WritableStreamData) {
    if (w.state == .errored || w.state == .closed) return;
    w.state = .errored;
    wsEnsureReadyRejected(ctx, w, w.stored_error);
    let i: usize = 0;
    while (i < w.write_queue.items.len) : (i += 1) {
        const it = w.write_queue.items[i];
        if (!it.is_close) {
            resolveFnCall(ctx, it.reject_fn, w.stored_error);
        }
        JS_FreeValue(ctx, it.chunk);
        JS_FreeValue(ctx, it.resolve_fn);
        JS_FreeValue(ctx, it.reject_fn);
    }
    w.write_queue.items.len = 0;

    if (w.has_pending_abort) {
        if (w.pending_abort_was_erroring) {
            w.has_pending_abort = false;
            resolveFnCall(ctx, w.pending_abort_reject, w.stored_error);
            JS_FreeValue(ctx, w.pending_abort_reason);
            JS_FreeValue(ctx, w.pending_abort_promise);
            JS_FreeValue(ctx, w.pending_abort_resolve);
            JS_FreeValue(ctx, w.pending_abort_reject);
            w.pending_abort_reason = jsUndefined();
            w.pending_abort_promise = jsUndefined();
            w.pending_abort_resolve = jsUndefined();
            w.pending_abort_reject = jsUndefined();
            wsRejectCloseAndClosedIfNeeded(ctx, w, w.stored_error);
        } else if (JS_IsFunction(ctx, w.abort_fn)) {
            const res = callFn1(ctx, w.abort_fn, w.underlying_sink, w.pending_abort_reason);
            let ap = jsUndefined();
            if (jsIsException(res)) {
                const exc = JS_GetException(ctx);
                ap = promiseRejectVal(ctx, exc);
                JS_FreeValue(ctx, exc);
            } else {
                ap = promiseResolveVal(ctx, res);
                JS_FreeValue(ctx, res);
            }
            let fdata: [1]JSValue = [stream_obj];
            const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_ws_abort_fn_ok, "", 0, 0, 1, @ptrCast(&fdata[0])) };
            const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_ws_abort_fn_err, "", 1, 0, 1, @ptrCast(&fdata[0])) };
            const ch = promiseThen(ctx, ap, on_ok, on_err);
            JS_FreeValue(ctx, ch);
            JS_FreeValue(ctx, on_ok);
            JS_FreeValue(ctx, on_err);
            JS_FreeValue(ctx, ap);
        } else {
            w.has_pending_abort = false;
            resolveFnCall(ctx, w.pending_abort_resolve, jsUndefined());
            JS_FreeValue(ctx, w.pending_abort_reason);
            JS_FreeValue(ctx, w.pending_abort_promise);
            JS_FreeValue(ctx, w.pending_abort_resolve);
            JS_FreeValue(ctx, w.pending_abort_reject);
            w.pending_abort_reason = jsUndefined();
            w.pending_abort_promise = jsUndefined();
            w.pending_abort_resolve = jsUndefined();
            w.pending_abort_reject = jsUndefined();
            wsRejectCloseAndClosedIfNeeded(ctx, w, w.stored_error);
        }
    } else {
        wsRejectCloseAndClosedIfNeeded(ctx, w, w.stored_error);
    }
}

fn wsStartErroring(ctx: *JSContext, stream_obj: JSValue, w: *WritableStreamData, err_val: JSValue) {
    if (w.state == .errored || w.state == .closed || w.state == .erroring) return;
    JS_FreeValue(ctx, w.stored_error);
    w.stored_error = JS_DupValue(ctx, err_val);
    if (!w.in_flight && w.started) {
        wsFinishErroring(ctx, stream_obj, w);
        return;
    }
    w.state = .erroring;
    wsEnsureReadyRejected(ctx, w, err_val);
}

fn wsFinishErroringWith(ctx: *JSContext, stream_obj: JSValue, w: *WritableStreamData, err_val: JSValue) {
    JS_FreeValue(ctx, w.stored_error);
    w.stored_error = JS_DupValue(ctx, err_val);
    wsFinishErroring(ctx, stream_obj, w);
}

@c fn qjs_ws_close_fulfilled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const stream_obj = unsafe { func_data[0] };
    const res_fn = unsafe { func_data[1] };
    const w_opt = wsGetDataRaw(stream_obj);
    if (w_opt == null) return jsUndefined();
    let w = w_opt.?;
    w.in_flight = false;
    w.in_flight_close = false;
    if (w.has_close_req) {
        w.has_close_req = false;
        JS_FreeValue(ctx, w.close_req_resolve);
        JS_FreeValue(ctx, w.close_req_reject);
        w.close_req_resolve = jsUndefined();
        w.close_req_reject = jsUndefined();
    }
    resolveFnCall(ctx, res_fn, jsUndefined());
    if (w.state == .erroring) {
        JS_FreeValue(ctx, w.stored_error);
        w.stored_error = jsUndefined();
    }
    w.state = .closed;
    if (w.has_pending_abort) {
        w.has_pending_abort = false;
        resolveFnCall(ctx, w.pending_abort_resolve, jsUndefined());
        JS_FreeValue(ctx, w.pending_abort_reason);
        JS_FreeValue(ctx, w.pending_abort_promise);
        JS_FreeValue(ctx, w.pending_abort_resolve);
        JS_FreeValue(ctx, w.pending_abort_reject);
        w.pending_abort_reason = jsUndefined();
        w.pending_abort_promise = jsUndefined();
        w.pending_abort_resolve = jsUndefined();
        w.pending_abort_reject = jsUndefined();
    }
    if (!jsIsNull(w.writer_obj) && !jsIsUndefined(w.writer_obj)) {
        if (wptr := JS_GetOpaque(w.writer_obj, g_ws_writer_class_id)) {
            let wd = unsafe { @as(*WSDefaultWriterData, @ptrCast(wptr)) };
            if (!wd.closed_settled) {
                wd.closed_settled = true;
                resolveFnCall(ctx, wd.closed_resolve, jsUndefined());
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_ws_close_rejected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const stream_obj = unsafe { func_data[0] };
    const rej_fn = unsafe { func_data[1] };
    const w_opt = wsGetDataRaw(stream_obj);
    if (w_opt == null) return jsUndefined();
    let w = w_opt.?;
    const err_val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    w.in_flight = false;
    w.in_flight_close = false;
    resolveFnCall(ctx, rej_fn, err_val);
    if (w.has_pending_abort && !w.pending_abort_was_erroring) {
        w.has_pending_abort = false;
        resolveFnCall(ctx, w.pending_abort_reject, err_val);
        JS_FreeValue(ctx, w.pending_abort_reason);
        JS_FreeValue(ctx, w.pending_abort_promise);
        JS_FreeValue(ctx, w.pending_abort_resolve);
        JS_FreeValue(ctx, w.pending_abort_reject);
        w.pending_abort_reason = jsUndefined();
        w.pending_abort_promise = jsUndefined();
        w.pending_abort_resolve = jsUndefined();
        w.pending_abort_reject = jsUndefined();
    }
    if (w.state == .erroring) {
        wsFinishErroring(ctx, stream_obj, w);
    } else {
        wsFinishErroringWith(ctx, stream_obj, w, err_val);
    }
    return jsUndefined();
}

@c fn qjs_ws_write_fulfilled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const stream_obj = unsafe { func_data[0] };
    const res_fn = unsafe { func_data[1] };
    const sz_val = unsafe { func_data[2] };
    const w_opt = wsGetDataRaw(stream_obj);
    if (w_opt == null) return jsUndefined();
    let w = w_opt.?;
    let item_sz: f64 = 0.0;
    * = JS_ToFloat64(ctx, &item_sz, sz_val);
    w.in_flight = false;
    w.queue_total_size -= item_sz;
    if (w.queue_total_size < 0.0) w.queue_total_size = 0.0;
    if (w.state == .erroring) {
        resolveFnCall(ctx, res_fn, jsUndefined());
        wsFinishErroring(ctx, stream_obj, w);
        return jsUndefined();
    }
    resolveFnCall(ctx, res_fn, jsUndefined());
    if (!jsIsNull(w.writer_obj) && !jsIsUndefined(w.writer_obj)) {
        if (wptr := JS_GetOpaque(w.writer_obj, g_ws_writer_class_id)) {
            let wd = unsafe { @as(*WSDefaultWriterData, @ptrCast(wptr)) };
            if (!wd.ready_settled && (w.high_water_mark - w.queue_total_size > 0.0)) {
                wd.ready_settled = true;
                resolveFnCall(ctx, wd.ready_resolve, jsUndefined());
            }
        }
    }
    wsAdvanceQueue(ctx, stream_obj, w);
    return jsUndefined();
}

@c fn qjs_ws_write_rejected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const stream_obj = unsafe { func_data[0] };
    const rej_fn = unsafe { func_data[1] };
    const w_opt = wsGetDataRaw(stream_obj);
    if (w_opt == null) return jsUndefined();
    let w = w_opt.?;
    const err_val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    w.in_flight = false;
    resolveFnCall(ctx, rej_fn, err_val);
    if (w.state == .erroring) {
        wsFinishErroring(ctx, stream_obj, w);
    } else {
        wsFinishErroringWith(ctx, stream_obj, w, err_val);
    }
    return jsUndefined();
}

fn wsAdvanceQueue(ctx: *JSContext, stream_obj: JSValue, w: *WritableStreamData) {
    if (!w.started || w.in_flight || w.state != .writable) return;
    if (w.write_queue.items.len == 0) return;
    const item = w.write_queue.orderedRemove(0).?;
    w.in_flight = true;
    if (item.is_close) {
        w.in_flight_close = true;
        let cp = jsUndefined();
        if (JS_IsFunction(ctx, w.close_fn)) {
            const res = callFn0(ctx, w.close_fn, w.underlying_sink);
            if (jsIsException(res)) {
                const exc = JS_GetException(ctx);
                cp = promiseRejectVal(ctx, exc);
                JS_FreeValue(ctx, exc);
            } else {
                cp = promiseResolveVal(ctx, res);
                JS_FreeValue(ctx, res);
            }
        } else {
            cp = promiseResolveVal(ctx, jsUndefined());
        }
        let ok_data: [2]JSValue = [stream_obj, item.resolve_fn];
        let err_data: [2]JSValue = [stream_obj, item.reject_fn];
        const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_ws_close_fulfilled, "", 0, 0, 2, @ptrCast(&ok_data[0])) };
        const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_ws_close_rejected, "", 1, 0, 2, @ptrCast(&err_data[0])) };
        const ch = promiseThen(ctx, cp, on_ok, on_err);
        JS_FreeValue(ctx, ch);
        JS_FreeValue(ctx, on_ok);
        JS_FreeValue(ctx, on_err);
        JS_FreeValue(ctx, cp);
        JS_FreeValue(ctx, item.chunk);
        JS_FreeValue(ctx, item.resolve_fn);
        JS_FreeValue(ctx, item.reject_fn);
        return;
    }
    let wp = jsUndefined();
    if (JS_IsFunction(ctx, w.write_fn)) {
        const res = callFn2(ctx, w.write_fn, w.underlying_sink, item.chunk, w.controller_obj);
        if (jsIsException(res)) {
            const exc = JS_GetException(ctx);
            wp = promiseRejectVal(ctx, exc);
            JS_FreeValue(ctx, exc);
        } else {
            wp = promiseResolveVal(ctx, res);
            JS_FreeValue(ctx, res);
        }
    } else {
        wp = promiseResolveVal(ctx, jsUndefined());
    }
    const sz_val = jsFloat(item.size);
    let ok_data: [3]JSValue = [stream_obj, item.resolve_fn, sz_val];
    let err_data: [2]JSValue = [stream_obj, item.reject_fn];
    const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_ws_write_fulfilled, "", 0, 0, 3, @ptrCast(&ok_data[0])) };
    const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_ws_write_rejected, "", 1, 0, 2, @ptrCast(&err_data[0])) };
    const ch = promiseThen(ctx, wp, on_ok, on_err);
    JS_FreeValue(ctx, ch);
    JS_FreeValue(ctx, on_ok);
    JS_FreeValue(ctx, on_err);
    JS_FreeValue(ctx, wp);
    JS_FreeValue(ctx, sz_val);
    JS_FreeValue(ctx, item.chunk);
    JS_FreeValue(ctx, item.resolve_fn);
    JS_FreeValue(ctx, item.reject_fn);
}

fn wsAbortInternal(ctx: *JSContext, stream_obj: JSValue, w: *WritableStreamData, reason: JSValue): JSValue {
    if (w.state == .closed || w.state == .errored) return promiseResolveVal(ctx, jsUndefined());
    if (w.has_pending_abort) return JS_DupValue(ctx, w.pending_abort_promise);
    const was_erroring = w.state == .erroring;
    const err_val = if (was_erroring) w.stored_error else reason;
    if (!jsIsNull(w.controller_obj) && !jsIsUndefined(w.controller_obj)) {
        if (cptr := JS_GetOpaque(w.controller_obj, g_ws_ctrl_class_id)) {
            const ctrl = unsafe { @as(*WSDefaultControllerData, @ptrCast(cptr)) };
            if (!jsIsUndefined(ctrl.abort_ctrl_obj) && !jsIsNull(ctrl.abort_ctrl_obj)) {
                const ab_fn = unsafe { JS_GetPropertyStr(ctx, ctrl.abort_ctrl_obj, "abort") };
                if (JS_IsFunction(ctx, ab_fn)) {
                    const r = callFn1(ctx, ab_fn, ctrl.abort_ctrl_obj, err_val);
                    if (jsIsException(r)) {
                        const exc = JS_GetException(ctx);
                        JS_FreeValue(ctx, exc);
                    } else {
                        JS_FreeValue(ctx, r);
                    }
                }
                JS_FreeValue(ctx, ab_fn);
                if (w.state == .closed || w.state == .errored) return promiseResolveVal(ctx, jsUndefined());
                if (w.has_pending_abort) return JS_DupValue(ctx, w.pending_abort_promise);
            }
        }
    }
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const aprom = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    if (jsIsException(aprom)) return aprom;
    w.has_pending_abort = true;
    w.pending_abort_was_erroring = was_erroring;
    w.pending_abort_reason = JS_DupValue(ctx, err_val);
    w.pending_abort_promise = JS_DupValue(ctx, aprom);
    w.pending_abort_resolve = funcs[0];
    w.pending_abort_reject = funcs[1];
    if (!was_erroring) {
        wsStartErroring(ctx, stream_obj, w, err_val);
    }
    return aprom;
}

// ---------------------------------------------------------------------------
// WritableStream GC, Finalizer & Constructor
// ---------------------------------------------------------------------------

@c fn qjs_ws_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_ws_class_id);
    if (ptr == null) return;
    const w = unsafe { @as(*WritableStreamData, @ptrCast(ptr.?)) };
    JS_MarkValue(rt, w.underlying_sink, mark_func);
    JS_MarkValue(rt, w.write_fn, mark_func);
    JS_MarkValue(rt, w.close_fn, mark_func);
    JS_MarkValue(rt, w.abort_fn, mark_func);
    JS_MarkValue(rt, w.size_fn, mark_func);
    JS_MarkValue(rt, w.controller_obj, mark_func);
    JS_MarkValue(rt, w.writer_obj, mark_func);
    JS_MarkValue(rt, w.stored_error, mark_func);
    JS_MarkValue(rt, w.close_req_resolve, mark_func);
    JS_MarkValue(rt, w.close_req_reject, mark_func);
    JS_MarkValue(rt, w.pending_abort_reason, mark_func);
    JS_MarkValue(rt, w.pending_abort_promise, mark_func);
    JS_MarkValue(rt, w.pending_abort_resolve, mark_func);
    JS_MarkValue(rt, w.pending_abort_reject, mark_func);
    let i: usize = 0;
    while (i < w.write_queue.items.len) : (i += 1) {
        JS_MarkValue(rt, w.write_queue.items[i].chunk, mark_func);
        JS_MarkValue(rt, w.write_queue.items[i].resolve_fn, mark_func);
        JS_MarkValue(rt, w.write_queue.items[i].reject_fn, mark_func);
    }
}

@c fn qjs_ws_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_ws_class_id);
    if (ptr == null) return;
    let w = unsafe { @as(*WritableStreamData, @ptrCast(ptr.?)) };
    JS_FreeValueRT(rt, w.underlying_sink);
    JS_FreeValueRT(rt, w.write_fn);
    JS_FreeValueRT(rt, w.close_fn);
    JS_FreeValueRT(rt, w.abort_fn);
    JS_FreeValueRT(rt, w.size_fn);
    JS_FreeValueRT(rt, w.controller_obj);
    JS_FreeValueRT(rt, w.writer_obj);
    JS_FreeValueRT(rt, w.stored_error);
    JS_FreeValueRT(rt, w.close_req_resolve);
    JS_FreeValueRT(rt, w.close_req_reject);
    JS_FreeValueRT(rt, w.pending_abort_reason);
    JS_FreeValueRT(rt, w.pending_abort_promise);
    JS_FreeValueRT(rt, w.pending_abort_resolve);
    JS_FreeValueRT(rt, w.pending_abort_reject);
    let i: usize = 0;
    while (i < w.write_queue.items.len) : (i += 1) {
        JS_FreeValueRT(rt, w.write_queue.items[i].chunk);
        JS_FreeValueRT(rt, w.write_queue.items[i].resolve_fn);
        JS_FreeValueRT(rt, w.write_queue.items[i].reject_fn);
    }
    w.write_queue.deinit();
    // QuickJS GC finalizer releases opaque Stream state.
    unsafe { std.heap.c_allocator.destroy(w); }
    * = JS_SetOpaque(val, null);
}

@c fn qjs_ws_start_fulfilled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const stream_obj = unsafe { func_data[0] };
    const w_opt = wsGetDataRaw(stream_obj);
    if (w_opt == null) return jsUndefined();
    let w = w_opt.?;
    w.started = true;
    if (w.state == .erroring) {
        wsFinishErroring(ctx, stream_obj, w);
    } else {
        wsAdvanceQueue(ctx, stream_obj, w);
    }
    return jsUndefined();
}

@c fn qjs_ws_start_rejected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const stream_obj = unsafe { func_data[0] };
    const w_opt = wsGetDataRaw(stream_obj);
    if (w_opt == null) return jsUndefined();
    let w = w_opt.?;
    w.started = true;
    if (w.state == .erroring) {
        wsFinishErroring(ctx, stream_obj, w);
    } else {
        const err_val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
        wsStartErroring(ctx, stream_obj, w, err_val);
    }
    return jsUndefined();
}

@c fn qjs_ws_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    let us_arg = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const strat_arg = if (argc > 1) unsafe { argv[1] } else jsUndefined();
    if (jsIsNull(us_arg)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'WritableStream': parameter 1 is not an object.");
    }
    if (jsIsUndefined(us_arg)) {
        us_arg = JS_NewObject(ctx);
    } else if (!isObjectOrFn(us_arg)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'WritableStream': parameter 1 is not an object.");
    } else {
        us_arg = JS_DupValue(ctx, us_arg);
    }

    const type_val = unsafe { JS_GetPropertyStr(ctx, us_arg, "type") };
    if (jsIsException(type_val)) { JS_FreeValue(ctx, us_arg); return jsException(); }
    if (!jsIsUndefined(type_val)) {
        JS_FreeValue(ctx, type_val);
        JS_FreeValue(ctx, us_arg);
        return webidlThrowRangeError(ctx, "Failed to construct 'WritableStream': Invalid type is specified");
    }
    JS_FreeValue(ctx, type_val);

    let hwm: f64 = 1.0;
    let size_fn = jsUndefined();
    if (!extractQueuingStrategy(ctx, strat_arg, 1.0, false, &hwm, &size_fn)) {
        JS_FreeValue(ctx, us_arg);
        return jsException();
    }

    const start_fn = unsafe { JS_GetPropertyStr(ctx, us_arg, "start") };
    if (jsIsException(start_fn)) { JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg); return jsException(); }
    if (!jsIsUndefined(start_fn) && !JS_IsFunction(ctx, start_fn)) {
        JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg);
        return webidlThrowTypeError(ctx, "Failed to construct 'WritableStream': 'start' is not a function.");
    }

    const write_fn = unsafe { JS_GetPropertyStr(ctx, us_arg, "write") };
    if (jsIsException(write_fn)) { JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg); return jsException(); }
    if (!jsIsUndefined(write_fn) && !JS_IsFunction(ctx, write_fn)) {
        JS_FreeValue(ctx, write_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg);
        return webidlThrowTypeError(ctx, "Failed to construct 'WritableStream': 'write' is not a function.");
    }

    const close_fn = unsafe { JS_GetPropertyStr(ctx, us_arg, "close") };
    if (jsIsException(close_fn)) { JS_FreeValue(ctx, write_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg); return jsException(); }
    if (!jsIsUndefined(close_fn) && !JS_IsFunction(ctx, close_fn)) {
        JS_FreeValue(ctx, close_fn); JS_FreeValue(ctx, write_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg);
        return webidlThrowTypeError(ctx, "Failed to construct 'WritableStream': 'close' is not a function.");
    }

    const abort_fn = unsafe { JS_GetPropertyStr(ctx, us_arg, "abort") };
    if (jsIsException(abort_fn)) { JS_FreeValue(ctx, close_fn); JS_FreeValue(ctx, write_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg); return jsException(); }
    if (!jsIsUndefined(abort_fn) && !JS_IsFunction(ctx, abort_fn)) {
        JS_FreeValue(ctx, abort_fn); JS_FreeValue(ctx, close_fn); JS_FreeValue(ctx, write_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg);
        return webidlThrowTypeError(ctx, "Failed to construct 'WritableStream': 'abort' is not a function.");
    }

    const stream_obj = JS_NewObjectClass(ctx, g_ws_class_id);
    if (jsIsException(stream_obj)) {
        JS_FreeValue(ctx, abort_fn); JS_FreeValue(ctx, close_fn); JS_FreeValue(ctx, write_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg);
        return stream_obj;
    }

    const ctrl_obj = JS_NewObjectClass(ctx, g_ws_ctrl_class_id);
    let abort_ctrl = jsUndefined();
    let sig_obj = jsUndefined();
    const g = JS_GetGlobalObject(ctx);
    const ac_ctor = unsafe { JS_GetPropertyStr(ctx, g, "AbortController") };
    JS_FreeValue(ctx, g);
    if (JS_IsFunction(ctx, ac_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        abort_ctrl = JS_CallConstructor(ctx, ac_ctor, 0, unsafe { @ptrCast(&dummy[0]) });
        if (!jsIsException(abort_ctrl)) {
            sig_obj = unsafe { JS_GetPropertyStr(ctx, abort_ctrl, "signal") };
        } else {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
            abort_ctrl = jsUndefined();
        }
    }
    JS_FreeValue(ctx, ac_ctor);
    // QuickJS opaque Stream state; released in GC finalizer.
    let cdata = unsafe { std.heap.c_allocator.create(WSDefaultControllerData) } catch {
        JS_FreeValue(ctx, sig_obj); JS_FreeValue(ctx, abort_ctrl); JS_FreeValue(ctx, ctrl_obj); JS_FreeValue(ctx, stream_obj);
        JS_FreeValue(ctx, abort_fn); JS_FreeValue(ctx, close_fn); JS_FreeValue(ctx, write_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg);
        return webidlThrowTypeError(ctx, "Out of memory");
    };
    cdata.* = WSDefaultControllerData{
        stream_obj: JS_DupValue(ctx, stream_obj),
        abort_ctrl_obj: abort_ctrl,
        signal_obj: sig_obj,
    };
    * = JS_SetOpaque(ctrl_obj, cdata);

    // QuickJS opaque Stream state; released in GC finalizer.

    let w = unsafe { std.heap.c_allocator.create(WritableStreamData) } catch {
        JS_FreeValue(ctx, ctrl_obj); JS_FreeValue(ctx, stream_obj);
        JS_FreeValue(ctx, abort_fn); JS_FreeValue(ctx, close_fn); JS_FreeValue(ctx, write_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, size_fn); JS_FreeValue(ctx, us_arg);
        return webidlThrowTypeError(ctx, "Out of memory");
    };
    w.* = WritableStreamData{
        underlying_sink: us_arg,
        write_fn: write_fn,
        close_fn: close_fn,
        abort_fn: abort_fn,
        size_fn: size_fn,
        controller_obj: ctrl_obj,
        writer_obj: jsNull(),
        stored_error: jsUndefined(),
        close_req_resolve: jsUndefined(),
        close_req_reject: jsUndefined(),
        pending_abort_reason: jsUndefined(),
        pending_abort_promise: jsUndefined(),
        pending_abort_resolve: jsUndefined(),
        pending_abort_reject: jsUndefined(),
        high_water_mark: hwm,
        queue_total_size: 0.0,
        state: .writable,
        started: false,
        in_flight: false,
        in_flight_close: false,
        has_close_req: false,
        has_pending_abort: false,
        pending_abort_was_erroring: false,
    };
    * = JS_SetOpaque(stream_obj, w);

    let start_prom = jsUndefined();
    if (JS_IsFunction(ctx, start_fn)) {
        const sres = callFn1(ctx, start_fn, us_arg, ctrl_obj);
        JS_FreeValue(ctx, start_fn);
        if (jsIsException(sres)) {
            JS_FreeValue(ctx, stream_obj);
            return jsException();
        }
        start_prom = promiseResolveVal(ctx, sres);
        JS_FreeValue(ctx, sres);
    } else {
        JS_FreeValue(ctx, start_fn);
        start_prom = promiseResolveVal(ctx, jsUndefined());
    }

    let fdata: [1]JSValue = [stream_obj];
    const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_ws_start_fulfilled, "", 0, 0, 1, @ptrCast(&fdata[0])) };
    const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_ws_start_rejected, "", 1, 0, 1, @ptrCast(&fdata[0])) };
    const ch = promiseThen(ctx, start_prom, on_ok, on_err);
    JS_FreeValue(ctx, ch);
    JS_FreeValue(ctx, on_ok);
    JS_FreeValue(ctx, on_err);
    JS_FreeValue(ctx, start_prom);
    return stream_obj;
}

@c fn qjs_ws_get_locked(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const w_opt = wsGetData(ctx, this_val);
    if (w_opt == null) return jsException();
    const w = w_opt.?;
    return jsBool(!jsIsNull(w.writer_obj) && !jsIsUndefined(w.writer_obj));
}

@c fn qjs_ws_abort(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const w_opt = wsGetData(ctx, this_val);
    if (w_opt == null) {
        const exc = JS_GetException(ctx);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    let w = w_opt.?;
    if (!jsIsNull(w.writer_obj) && !jsIsUndefined(w.writer_obj)) {
        return promiseRejectTypeError(ctx, "Cannot abort a locked WritableStream");
    }
    const reason = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    return wsAbortInternal(ctx, this_val, w, reason);
}

@c fn qjs_ws_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const w_opt = wsGetData(ctx, this_val);
    if (w_opt == null) {
        const exc = JS_GetException(ctx);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    let w = w_opt.?;
    if (!jsIsNull(w.writer_obj) && !jsIsUndefined(w.writer_obj)) {
        return promiseRejectTypeError(ctx, "Cannot close a locked WritableStream");
    }
    if (w.has_close_req || w.state == .closed) {
        return promiseRejectTypeError(ctx, "WritableStream is already closed");
    }
    if (w.state == .errored) {
        return promiseRejectTypeError(ctx, "Cannot close an errored WritableStream");
    }
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const prom = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    if (jsIsException(prom)) return prom;
    w.has_close_req = true;
    w.close_req_resolve = JS_DupValue(ctx, funcs[0]);
    w.close_req_reject = JS_DupValue(ctx, funcs[1]);
    w.write_queue.push(WriteQueueItem{
        is_close: true,
        chunk: jsUndefined(),
        size: 0.0,
        resolve_fn: funcs[0],
        reject_fn: funcs[1],
    }) catch {
        JS_FreeValue(ctx, funcs[0]);
        JS_FreeValue(ctx, funcs[1]);
        JS_FreeValue(ctx, prom);
        return promiseRejectTypeError(ctx, "Out of memory");
    };
    wsAdvanceQueue(ctx, this_val, w);
    return prom;
}

@c fn qjs_ws_get_writer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const w_opt = wsGetData(ctx, this_val);
    if (w_opt == null) return jsException();
    return createDefaultWriter(ctx, this_val, w_opt.?);
}

// ---------------------------------------------------------------------------
// WritableStreamDefaultController
// ---------------------------------------------------------------------------

@c fn qjs_ws_ctrl_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_ws_ctrl_class_id);
    if (ptr == null) return;
    const c = unsafe { @as(*WSDefaultControllerData, @ptrCast(ptr.?)) };
    JS_MarkValue(rt, c.stream_obj, mark_func);
    JS_MarkValue(rt, c.abort_ctrl_obj, mark_func);
    JS_MarkValue(rt, c.signal_obj, mark_func);
}

@c fn qjs_ws_ctrl_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_ws_ctrl_class_id);
    if (ptr == null) return;
    let c = unsafe { @as(*WSDefaultControllerData, @ptrCast(ptr.?)) };
    JS_FreeValueRT(rt, c.stream_obj);
    JS_FreeValueRT(rt, c.abort_ctrl_obj);
    JS_FreeValueRT(rt, c.signal_obj);
    // QuickJS GC finalizer releases opaque Stream state.
    unsafe { std.heap.c_allocator.destroy(c); }
    * = JS_SetOpaque(val, null);
}

@c fn qjs_ws_ctrl_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_ws_ctrl_get_signal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_ws_ctrl_class_id);
    if (ptr == null) return jsException();
    const c = unsafe { @as(*WSDefaultControllerData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, c.signal_obj);
}

@c fn qjs_ws_ctrl_error(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_ws_ctrl_class_id);
    if (ptr == null) return jsException();
    const c = unsafe { @as(*WSDefaultControllerData, @ptrCast(ptr.?)) };
    const w_opt = wsGetDataRaw(c.stream_obj);
    if (w_opt == null) return jsUndefined();
    let w = w_opt.?;
    if (w.state != .writable) return jsUndefined();
    const err_val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    wsStartErroring(ctx, c.stream_obj, w, err_val);
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// WritableStreamDefaultWriter
// ---------------------------------------------------------------------------

@c fn qjs_ws_writer_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_ws_writer_class_id);
    if (ptr == null) return;
    const wd = unsafe { @as(*WSDefaultWriterData, @ptrCast(ptr.?)) };
    JS_MarkValue(rt, wd.stream_obj, mark_func);
    JS_MarkValue(rt, wd.ready_promise, mark_func);
    JS_MarkValue(rt, wd.ready_resolve, mark_func);
    JS_MarkValue(rt, wd.ready_reject, mark_func);
    JS_MarkValue(rt, wd.closed_promise, mark_func);
    JS_MarkValue(rt, wd.closed_resolve, mark_func);
    JS_MarkValue(rt, wd.closed_reject, mark_func);
}

@c fn qjs_ws_writer_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_ws_writer_class_id);
    if (ptr == null) return;
    let wd = unsafe { @as(*WSDefaultWriterData, @ptrCast(ptr.?)) };
    JS_FreeValueRT(rt, wd.stream_obj);
    JS_FreeValueRT(rt, wd.ready_promise);
    JS_FreeValueRT(rt, wd.ready_resolve);
    JS_FreeValueRT(rt, wd.ready_reject);
    JS_FreeValueRT(rt, wd.closed_promise);
    JS_FreeValueRT(rt, wd.closed_resolve);
    JS_FreeValueRT(rt, wd.closed_reject);
    // QuickJS GC finalizer releases opaque Stream state.
    unsafe { std.heap.c_allocator.destroy(wd); }
    * = JS_SetOpaque(val, null);
}

fn createDefaultWriter(ctx: *JSContext, stream_obj: JSValue, w: *WritableStreamData): JSValue {
    if (!jsIsNull(w.writer_obj) && !jsIsUndefined(w.writer_obj)) {
        return webidlThrowTypeError(ctx, "WritableStream is locked");
    }
    const writer_obj = JS_NewObjectClass(ctx, g_ws_writer_class_id);
    if (jsIsException(writer_obj)) return writer_obj;
    let r_funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const ready_prom = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&r_funcs[0]) });
    if (jsIsException(ready_prom)) { JS_FreeValue(ctx, writer_obj); return ready_prom; }
    let c_funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const closed_prom = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&c_funcs[0]) });
    if (jsIsException(closed_prom)) {
        JS_FreeValue(ctx, ready_prom); JS_FreeValue(ctx, r_funcs[0]); JS_FreeValue(ctx, r_funcs[1]);
        JS_FreeValue(ctx, writer_obj);
        return closed_prom;
    }
    // QuickJS opaque Stream state; released in GC finalizer.
    let wd = unsafe { std.heap.c_allocator.create(WSDefaultWriterData) } catch {
        JS_FreeValue(ctx, closed_prom); JS_FreeValue(ctx, c_funcs[0]); JS_FreeValue(ctx, c_funcs[1]);
        JS_FreeValue(ctx, ready_prom); JS_FreeValue(ctx, r_funcs[0]); JS_FreeValue(ctx, r_funcs[1]);
        JS_FreeValue(ctx, writer_obj);
        return webidlThrowTypeError(ctx, "Out of memory");
    };
    wd.* = WSDefaultWriterData{
        stream_obj: JS_DupValue(ctx, stream_obj),
        ready_promise: ready_prom,
        ready_resolve: r_funcs[0],
        ready_reject: r_funcs[1],
        closed_promise: closed_prom,
        closed_resolve: c_funcs[0],
        closed_reject: c_funcs[1],
        ready_settled: false,
        ready_rejected: false,
        closed_settled: false,
    };
    * = JS_SetOpaque(writer_obj, wd);
    w.writer_obj = JS_DupValue(ctx, writer_obj);

    if (w.state == .writable) {
        if (w.high_water_mark - w.queue_total_size > 0.0) {
            wd.ready_settled = true;
            resolveFnCall(ctx, wd.ready_resolve, jsUndefined());
        }
    } else if (w.state == .closed) {
        wd.ready_settled = true;
        resolveFnCall(ctx, wd.ready_resolve, jsUndefined());
        wd.closed_settled = true;
        resolveFnCall(ctx, wd.closed_resolve, jsUndefined());
    } else if (w.state == .errored || w.state == .erroring) {
        wd.ready_settled = true;
        wd.ready_rejected = true;
        resolveFnCall(ctx, wd.ready_reject, w.stored_error);
        markPromiseHandled(ctx, wd.ready_promise);
        if (w.state == .errored) {
            wd.closed_settled = true;
            resolveFnCall(ctx, wd.closed_reject, w.stored_error);
            markPromiseHandled(ctx, wd.closed_promise);
        }
    }
    return writer_obj;
}

@c fn qjs_ws_writer_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    if (argc < 1) return webidlThrowTypeError(ctx, "Illegal constructor");
    const stream_obj = unsafe { argv[0] };
    const w_opt = wsGetData(ctx, stream_obj);
    if (w_opt == null) return jsException();
    return createDefaultWriter(ctx, stream_obj, w_opt.?);
}

@c fn qjs_ws_writer_get_desired_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_ws_writer_class_id);
    if (ptr == null) return jsException();
    const wd = unsafe { @as(*WSDefaultWriterData, @ptrCast(ptr.?)) };
    if (jsIsNull(wd.stream_obj) || jsIsUndefined(wd.stream_obj)) {
        return webidlThrowTypeError(ctx, "Writer is released");
    }
    const w_opt = wsGetDataRaw(wd.stream_obj);
    if (w_opt == null) return webidlThrowTypeError(ctx, "Writer is released");
    const w = w_opt.?;
    if (w.state == .errored || w.state == .erroring) return jsNull();
    if (w.state == .closed) return jsFloat(0.0);
    return jsFloat(w.high_water_mark - w.queue_total_size);
}

@c fn qjs_ws_writer_get_ready(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_ws_writer_class_id);
    if (ptr == null) {
        const exc = JS_GetException(ctx);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    const wd = unsafe { @as(*WSDefaultWriterData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, wd.ready_promise);
}

@c fn qjs_ws_writer_get_closed(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_ws_writer_class_id);
    if (ptr == null) {
        const exc = JS_GetException(ctx);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    const wd = unsafe { @as(*WSDefaultWriterData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, wd.closed_promise);
}

@c fn qjs_ws_writer_write(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_ws_writer_class_id);
    if (ptr == null) {
        const exc = JS_GetException(ctx);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    let wd = unsafe { @as(*WSDefaultWriterData, @ptrCast(ptr.?)) };
    if (jsIsNull(wd.stream_obj) || jsIsUndefined(wd.stream_obj)) {
        return promiseRejectTypeError(ctx, "Writer is released");
    }
    const w_opt = wsGetDataRaw(wd.stream_obj);
    if (w_opt == null) return promiseRejectTypeError(ctx, "Writer is released");
    let w = w_opt.?;
    if (w.state == .errored || w.state == .erroring) {
        return promiseRejectVal(ctx, w.stored_error);
    }
    if (w.has_close_req || w.state == .closed) {
        return promiseRejectTypeError(ctx, "Cannot write to a closed WritableStream");
    }
    const chunk = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    let sz: f64 = 1.0;
    if (!computeChunkSize(ctx, w.size_fn, chunk, &sz)) {
        const exc = JS_GetException(ctx);
        if (w.state == .writable) {
            wsStartErroring(ctx, wd.stream_obj, w, exc);
        }
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    if (jsIsNull(wd.stream_obj) || w.state != .writable || w.has_close_req) {
        if (w.state == .errored || w.state == .erroring) {
            return promiseRejectVal(ctx, w.stored_error);
        }
        return promiseRejectTypeError(ctx, "Cannot write to a closed or released WritableStream");
    }
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const prom = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    if (jsIsException(prom)) return prom;
    w.write_queue.push(WriteQueueItem{
        is_close: false,
        chunk: JS_DupValue(ctx, chunk),
        size: sz,
        resolve_fn: funcs[0],
        reject_fn: funcs[1],
    }) catch {
        JS_FreeValue(ctx, funcs[0]); JS_FreeValue(ctx, funcs[1]); JS_FreeValue(ctx, prom);
        return promiseRejectTypeError(ctx, "Out of memory");
    };
    w.queue_total_size += sz;
    if ((w.high_water_mark - w.queue_total_size <= 0.0) && wd.ready_settled) {
        let rfuncs: [2]JSValue = [jsUndefined(), jsUndefined()];
        const rprom = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&rfuncs[0]) });
        JS_FreeValue(ctx, wd.ready_promise);
        JS_FreeValue(ctx, wd.ready_resolve);
        JS_FreeValue(ctx, wd.ready_reject);
        wd.ready_promise = rprom;
        wd.ready_resolve = rfuncs[0];
        wd.ready_reject = rfuncs[1];
        wd.ready_settled = false;
        wd.ready_rejected = false;
    }
    wsAdvanceQueue(ctx, wd.stream_obj, w);
    return prom;
}

@c fn qjs_ws_writer_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_ws_writer_class_id);
    if (ptr == null) {
        const exc = JS_GetException(ctx);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    let wd = unsafe { @as(*WSDefaultWriterData, @ptrCast(ptr.?)) };
    if (jsIsNull(wd.stream_obj) || jsIsUndefined(wd.stream_obj)) {
        return promiseRejectTypeError(ctx, "Writer is released");
    }
    const w_opt = wsGetDataRaw(wd.stream_obj);
    if (w_opt == null) return promiseRejectTypeError(ctx, "Writer is released");
    let w = w_opt.?;
    if (w.has_close_req || w.state == .closed) {
        return promiseRejectTypeError(ctx, "WritableStream is already closed");
    }
    if (w.state == .errored) {
        return promiseRejectTypeError(ctx, "Cannot close an errored WritableStream");
    }
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const prom = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    if (jsIsException(prom)) return prom;
    w.has_close_req = true;
    w.close_req_resolve = JS_DupValue(ctx, funcs[0]);
    w.close_req_reject = JS_DupValue(ctx, funcs[1]);
    w.write_queue.push(WriteQueueItem{
        is_close: true,
        chunk: jsUndefined(),
        size: 0.0,
        resolve_fn: funcs[0],
        reject_fn: funcs[1],
    }) catch {
        JS_FreeValue(ctx, funcs[0]); JS_FreeValue(ctx, funcs[1]); JS_FreeValue(ctx, prom);
        return promiseRejectTypeError(ctx, "Out of memory");
    };
    if (w.state == .writable && !wd.ready_settled) {
        wd.ready_settled = true;
        resolveFnCall(ctx, wd.ready_resolve, jsUndefined());
    }
    wsAdvanceQueue(ctx, wd.stream_obj, w);
    return prom;
}

@c fn qjs_ws_writer_abort(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_ws_writer_class_id);
    if (ptr == null) {
        const exc = JS_GetException(ctx);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    const wd = unsafe { @as(*WSDefaultWriterData, @ptrCast(ptr.?)) };
    if (jsIsNull(wd.stream_obj) || jsIsUndefined(wd.stream_obj)) {
        return promiseRejectTypeError(ctx, "Writer is released");
    }
    const w_opt = wsGetDataRaw(wd.stream_obj);
    if (w_opt == null) return promiseRejectTypeError(ctx, "Writer is released");
    const reason = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    return wsAbortInternal(ctx, wd.stream_obj, w_opt.?, reason);
}

@c fn qjs_ws_writer_release_lock(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_ws_writer_class_id);
    if (ptr == null) return jsException();
    let wd = unsafe { @as(*WSDefaultWriterData, @ptrCast(ptr.?)) };
    if (jsIsNull(wd.stream_obj) || jsIsUndefined(wd.stream_obj)) return jsUndefined();
    const rel_err = makeTypeErrorObj(ctx, "Writer lock released");
    if (wd.ready_settled) {
        let rfuncs: [2]JSValue = [jsUndefined(), jsUndefined()];
        const rprom = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&rfuncs[0]) });
        JS_FreeValue(ctx, wd.ready_promise);
        JS_FreeValue(ctx, wd.ready_resolve);
        JS_FreeValue(ctx, wd.ready_reject);
        wd.ready_promise = rprom;
        wd.ready_resolve = rfuncs[0];
        wd.ready_reject = rfuncs[1];
    }
    wd.ready_settled = true;
    wd.ready_rejected = true;
    resolveFnCall(ctx, wd.ready_reject, rel_err);
    markPromiseHandled(ctx, wd.ready_promise);

    if (wd.closed_settled) {
        let cfuncs: [2]JSValue = [jsUndefined(), jsUndefined()];
        const cprom = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&cfuncs[0]) });
        JS_FreeValue(ctx, wd.closed_promise);
        JS_FreeValue(ctx, wd.closed_resolve);
        JS_FreeValue(ctx, wd.closed_reject);
        wd.closed_promise = cprom;
        wd.closed_resolve = cfuncs[0];
        wd.closed_reject = cfuncs[1];
    }
    wd.closed_settled = true;
    resolveFnCall(ctx, wd.closed_reject, rel_err);
    markPromiseHandled(ctx, wd.closed_promise);
    JS_FreeValue(ctx, rel_err);

    if (w_opt := wsGetDataRaw(wd.stream_obj)) {
        let w = w_opt;
        JS_FreeValue(ctx, w.writer_obj);
        w.writer_obj = jsNull();
    }
    JS_FreeValue(ctx, wd.stream_obj);
    wd.stream_obj = jsNull();
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// TransformStream & TransformStreamDefaultController
// ---------------------------------------------------------------------------

fn tsGetData(ctx: *JSContext, obj: JSValue): (*TransformStreamData)? {
    const ptr = webidlCheckBrand(ctx, obj, g_ts_class_id);
    if (ptr == null) return null;
    return unsafe { @as(*TransformStreamData, @ptrCast(ptr.?)) };
}

fn tsGetDataRaw(obj: JSValue): (*TransformStreamData)? {
    const ptr = JS_GetOpaque(obj, g_ts_class_id);
    if (ptr == null) return null;
    return unsafe { @as(*TransformStreamData, @ptrCast(ptr.?)) };
}

@c fn qjs_ts_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_ts_class_id);
    if (ptr == null) return;
    const ts = unsafe { @as(*TransformStreamData, @ptrCast(ptr.?)) };
    JS_MarkValue(rt, ts.transformer, mark_func);
    JS_MarkValue(rt, ts.transform_fn, mark_func);
    JS_MarkValue(rt, ts.flush_fn, mark_func);
    JS_MarkValue(rt, ts.cancel_fn, mark_func);
    JS_MarkValue(rt, ts.readable_obj, mark_func);
    JS_MarkValue(rt, ts.writable_obj, mark_func);
    JS_MarkValue(rt, ts.controller_obj, mark_func);
    JS_MarkValue(rt, ts.readable_ctrl_obj, mark_func);
    JS_MarkValue(rt, ts.writable_ctrl_obj, mark_func);
    JS_MarkValue(rt, ts.backpressure_change_promise, mark_func);
    JS_MarkValue(rt, ts.backpressure_change_resolve, mark_func);
    JS_MarkValue(rt, ts.cancel_promise, mark_func);
    JS_MarkValue(rt, ts.flush_promise, mark_func);
    JS_MarkValue(rt, ts.finish_promise, mark_func);
    JS_MarkValue(rt, ts.start_resolve, mark_func);
    JS_MarkValue(rt, ts.controller_error, mark_func);
}

@c fn qjs_ts_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_ts_class_id);
    if (ptr == null) return;
    let ts = unsafe { @as(*TransformStreamData, @ptrCast(ptr.?)) };
    JS_FreeValueRT(rt, ts.transformer);
    JS_FreeValueRT(rt, ts.transform_fn);
    JS_FreeValueRT(rt, ts.flush_fn);
    JS_FreeValueRT(rt, ts.cancel_fn);
    JS_FreeValueRT(rt, ts.readable_obj);
    JS_FreeValueRT(rt, ts.writable_obj);
    JS_FreeValueRT(rt, ts.controller_obj);
    JS_FreeValueRT(rt, ts.readable_ctrl_obj);
    JS_FreeValueRT(rt, ts.writable_ctrl_obj);
    JS_FreeValueRT(rt, ts.backpressure_change_promise);
    JS_FreeValueRT(rt, ts.backpressure_change_resolve);
    JS_FreeValueRT(rt, ts.cancel_promise);
    JS_FreeValueRT(rt, ts.flush_promise);
    JS_FreeValueRT(rt, ts.finish_promise);
    JS_FreeValueRT(rt, ts.start_resolve);
    JS_FreeValueRT(rt, ts.controller_error);
    // QuickJS GC finalizer releases opaque Stream state.
    unsafe { std.heap.c_allocator.destroy(ts); }
    * = JS_SetOpaque(val, null);
}

@c fn qjs_ts_ctrl_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_ts_ctrl_class_id);
    if (ptr == null) return;
    const c = unsafe { @as(*TSDefaultControllerData, @ptrCast(ptr.?)) };
    JS_MarkValue(rt, c.ts_obj, mark_func);
}

@c fn qjs_ts_ctrl_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_ts_ctrl_class_id);
    if (ptr == null) return;
    let c = unsafe { @as(*TSDefaultControllerData, @ptrCast(ptr.?)) };
    JS_FreeValueRT(rt, c.ts_obj);
    // QuickJS GC finalizer releases opaque Stream state.
    unsafe { std.heap.c_allocator.destroy(c); }
    * = JS_SetOpaque(val, null);
}

fn tsSetBackpressure(ctx: *JSContext, ts: *TransformStreamData, backpressure: bool) {
    if (ts.backpressure_set && ts.backpressure == backpressure) return;
    if (!jsIsUndefined(ts.backpressure_change_resolve) && JS_IsFunction(ctx, ts.backpressure_change_resolve)) {
        resolveFnCall(ctx, ts.backpressure_change_resolve, jsUndefined());
    }
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const p = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    JS_FreeValue(ctx, ts.backpressure_change_promise);
    JS_FreeValue(ctx, ts.backpressure_change_resolve);
    JS_FreeValue(ctx, funcs[1]);
    ts.backpressure_change_promise = p;
    ts.backpressure_change_resolve = funcs[0];
    ts.backpressure_set = true;
    ts.backpressure = backpressure;
}

fn tsDefaultCtrlError(ctx: *JSContext, ts: *TransformStreamData, reason: JSValue) {
    if (!ts.has_controller_error) {
        ts.has_controller_error = true;
        JS_FreeValue(ctx, ts.controller_error);
        ts.controller_error = JS_DupValue(ctx, reason);
    }
    teeCallCtrlMethod1(ctx, ts.readable_ctrl_obj, "error", reason);
    teeCallCtrlMethod1(ctx, ts.writable_ctrl_obj, "error", reason);
    tsSetBackpressure(ctx, ts, false);
}

@c fn qjs_ts_ctrl_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_ts_ctrl_get_desired_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_ts_ctrl_class_id);
    if (ptr == null) return jsException();
    const c = unsafe { @as(*TSDefaultControllerData, @ptrCast(ptr.?)) };
    const ts_opt = tsGetDataRaw(c.ts_obj);
    if (ts_opt == null) return jsNull();
    const ts = ts_opt.?;
    return unsafe { JS_GetPropertyStr(ctx, ts.readable_ctrl_obj, "desiredSize") };
}

@c fn qjs_ts_ctrl_enqueue(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_ts_ctrl_class_id);
    if (ptr == null) return jsException();
    const c = unsafe { @as(*TSDefaultControllerData, @ptrCast(ptr.?)) };
    const ts_opt = tsGetDataRaw(c.ts_obj);
    if (ts_opt == null) return webidlThrowTypeError(ctx, "Invalid controller");
    let ts = ts_opt.?;
    const r_opt = rsGetDataRaw(ts.readable_obj);
    if (r_opt == null) return webidlThrowTypeError(ctx, "TransformStream is not readable");
    const r = r_opt.?;
    if (r.state != .readable || r.close_requested) {
        return webidlThrowTypeError(ctx, "TransformStream is not readable");
    }
    const chunk = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const enq_fn = unsafe { JS_GetPropertyStr(ctx, ts.readable_ctrl_obj, "enqueue") };
    const res = callFn1(ctx, enq_fn, ts.readable_ctrl_obj, chunk);
    JS_FreeValue(ctx, enq_fn);
    if (jsIsException(res)) {
        const exc = JS_GetException(ctx);
        teeCallCtrlMethod1(ctx, ts.writable_ctrl_obj, "error", exc);
        tsSetBackpressure(ctx, ts, false);
        if (r.state == .errored) {
            JS_FreeValue(ctx, exc);
            return JS_Throw(ctx, JS_DupValue(ctx, r.stored_error));
        }
        return JS_Throw(ctx, exc);
    }
    JS_FreeValue(ctx, res);
    if (r.state == .readable) {
        const ds_val = unsafe { JS_GetPropertyStr(ctx, ts.readable_ctrl_obj, "desiredSize") };
        if (!jsIsNull(ds_val) && !jsIsUndefined(ds_val)) {
            let ds: f64 = 0.0;
            * = JS_ToFloat64(ctx, &ds, ds_val);
            if (ts.backpressure_set && !ts.backpressure && ds <= 0.0) {
                tsSetBackpressure(ctx, ts, true);
            }
        }
        JS_FreeValue(ctx, ds_val);
    }
    return jsUndefined();
}

@c fn qjs_ts_ctrl_terminate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_ts_ctrl_class_id);
    if (ptr == null) return jsException();
    const c = unsafe { @as(*TSDefaultControllerData, @ptrCast(ptr.?)) };
    const ts_opt = tsGetDataRaw(c.ts_obj);
    if (ts_opt == null) return jsUndefined();
    let ts = ts_opt.?;
    if (r_opt := rsGetDataRaw(ts.readable_obj)) {
        if (r_opt.state == .readable && !r_opt.close_requested) {
            teeCallCtrlMethod0(ctx, ts.readable_ctrl_obj, "close");
        }
    }
    const err_val = makeTypeErrorObj(ctx, "TransformStream terminated");
    teeCallCtrlMethod1(ctx, ts.writable_ctrl_obj, "error", err_val);
    JS_FreeValue(ctx, err_val);
    tsSetBackpressure(ctx, ts, false);
    return jsUndefined();
}

@c fn qjs_ts_ctrl_error(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_ts_ctrl_class_id);
    if (ptr == null) return jsException();
    const c = unsafe { @as(*TSDefaultControllerData, @ptrCast(ptr.?)) };
    const ts_opt = tsGetDataRaw(c.ts_obj);
    if (ts_opt == null) return jsUndefined();
    const reason = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    tsDefaultCtrlError(ctx, ts_opt.?, reason);
    return jsUndefined();
}

fn tsRunCancelOnce(ctx: *JSContext, ts: *TransformStreamData, reason: JSValue): JSValue {
    if (!jsIsNull(ts.flush_promise) && !jsIsUndefined(ts.flush_promise)) {
        return JS_DupValue(ctx, ts.flush_promise);
    }
    if (!jsIsNull(ts.cancel_promise) && !jsIsUndefined(ts.cancel_promise)) {
        return JS_DupValue(ctx, ts.cancel_promise);
    }
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const cp = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    JS_FreeValue(ctx, ts.cancel_promise);
    ts.cancel_promise = JS_DupValue(ctx, cp);
    if (JS_IsFunction(ctx, ts.cancel_fn)) {
        const res = callFn1(ctx, ts.cancel_fn, ts.transformer, reason);
        if (jsIsException(res)) {
            const exc = JS_GetException(ctx);
            resolveFnCall(ctx, funcs[1], exc);
            JS_FreeValue(ctx, exc);
        } else {
            const p = promiseResolveVal(ctx, res);
            JS_FreeValue(ctx, res);
            const ch = promiseThen(ctx, p, funcs[0], funcs[1]);
            JS_FreeValue(ctx, ch);
            JS_FreeValue(ctx, p);
        }
    } else {
        resolveFnCall(ctx, funcs[0], jsUndefined());
    }
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return cp;
}

@c fn qjs_ts_r_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const ts_obj = unsafe { func_data[0] };
    const start_prom = unsafe { func_data[1] };
    const ts_opt = tsGetDataRaw(ts_obj);
    if (ts_opt == null) return jsUndefined();
    let ts = ts_opt.?;
    const ctrl = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    JS_FreeValue(ctx, ts.readable_ctrl_obj);
    ts.readable_ctrl_obj = JS_DupValue(ctx, ctrl);
    return JS_DupValue(ctx, start_prom);
}

@c fn qjs_ts_r_pull(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const ts_obj = unsafe { func_data[0] };
    const ts_opt = tsGetDataRaw(ts_obj);
    if (ts_opt == null) return promiseResolveVal(ctx, jsUndefined());
    tsSetBackpressure(ctx, ts_opt.?, false);
    return promiseResolveVal(ctx, jsUndefined());
}

@c fn qjs_ts_r_cancel_settled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    const ts_obj = unsafe { func_data[0] };
    const res_fn = unsafe { func_data[1] };
    const rej_fn = unsafe { func_data[2] };
    const reason = unsafe { func_data[3] };
    const abort_before = magic != 0;
    const ts_opt = tsGetDataRaw(ts_obj);
    if (ts_opt == null) return jsUndefined();
    let ts = ts_opt.?;
    if (argc > 0 && !jsIsUndefined(unsafe { argv[0] })) {
        // Might be rejected path if magic == 2
    }
    const w_opt = wsGetDataRaw(ts.writable_obj);
    const r_opt = rsGetDataRaw(ts.readable_obj);
    if (!abort_before && w_opt != null && (w_opt.?.state == .errored || (ts.abort_called && w_opt.?.state == .erroring))) {
        resolveFnCall(ctx, rej_fn, w_opt.?.stored_error);
        return jsUndefined();
    }
    if (r_opt != null && r_opt.?.state == .errored) {
        resolveFnCall(ctx, rej_fn, r_opt.?.stored_error);
        return jsUndefined();
    }
    teeCallCtrlMethod1(ctx, ts.writable_ctrl_obj, "error", reason);
    tsSetBackpressure(ctx, ts, false);
    resolveFnCall(ctx, res_fn, jsUndefined());
    return jsUndefined();
}

@c fn qjs_ts_cancel_rejected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const ts_obj = unsafe { func_data[0] };
    const rej_fn = unsafe { func_data[1] };
    const err_val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    if (ts_opt := tsGetDataRaw(ts_obj)) {
        tsDefaultCtrlError(ctx, ts_opt, err_val);
    }
    resolveFnCall(ctx, rej_fn, err_val);
    return jsUndefined();
}

@c fn qjs_ts_r_cancel(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const ts_obj = unsafe { func_data[0] };
    const ts_opt = tsGetDataRaw(ts_obj);
    if (ts_opt == null) return promiseResolveVal(ctx, jsUndefined());
    let ts = ts_opt.?;
    if (!jsIsNull(ts.finish_promise) && !jsIsUndefined(ts.finish_promise)) {
        return JS_DupValue(ctx, ts.finish_promise);
    }
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const fp = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    JS_FreeValue(ctx, ts.finish_promise);
    ts.finish_promise = JS_DupValue(ctx, fp);
    const reason = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    let abort_before: i32 = 0;
    if (w_opt := wsGetDataRaw(ts.writable_obj)) {
        if (w_opt.state == .erroring || w_opt.state == .errored) abort_before = 1;
    }
    const cp = tsRunCancelOnce(ctx, ts, reason);
    let ok_data: [4]JSValue = [ts_obj, funcs[0], funcs[1], reason];
    let err_data: [2]JSValue = [ts_obj, funcs[1]];
    const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_ts_r_cancel_settled, "", 0, abort_before, 4, @ptrCast(&ok_data[0])) };
    const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_ts_cancel_rejected, "", 1, 0, 2, @ptrCast(&err_data[0])) };
    const ch = promiseThen(ctx, cp, on_ok, on_err);
    JS_FreeValue(ctx, ch);
    JS_FreeValue(ctx, on_ok);
    JS_FreeValue(ctx, on_err);
    JS_FreeValue(ctx, cp);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return fp;
}

@c fn qjs_ts_w_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const ts_obj = unsafe { func_data[0] };
    const start_prom = unsafe { func_data[1] };
    const ts_opt = tsGetDataRaw(ts_obj);
    if (ts_opt == null) return jsUndefined();
    let ts = ts_opt.?;
    const ctrl = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    JS_FreeValue(ctx, ts.writable_ctrl_obj);
    ts.writable_ctrl_obj = JS_DupValue(ctx, ctrl);
    return JS_DupValue(ctx, start_prom);
}

@c fn qjs_ts_transform_err(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const ts_obj = unsafe { func_data[0] };
    const err_val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    if (ts_opt := tsGetDataRaw(ts_obj)) {
        tsDefaultCtrlError(ctx, ts_opt, err_val);
    }
    return JS_Throw(ctx, JS_DupValue(ctx, err_val));
}

fn tsDoTransform(ctx: *JSContext, ts_obj: JSValue, ts: *TransformStreamData, chunk: JSValue): JSValue {
    const w_opt = wsGetDataRaw(ts.writable_obj);
    const r_opt = rsGetDataRaw(ts.readable_obj);
    if (w_opt != null && r_opt != null) {
        if (w_opt.?.state == .erroring && r_opt.?.state == .closed) {
            return promiseResolveVal(ctx, jsUndefined());
        }
        if (w_opt.?.state != .writable || r_opt.?.state != .readable) {
            return promiseRejectVal(ctx, w_opt.?.stored_error);
        }
    }
    if (JS_IsFunction(ctx, ts.transform_fn)) {
        const res = callFn2(ctx, ts.transform_fn, ts.transformer, chunk, ts.controller_obj);
        if (jsIsException(res)) {
            const exc = JS_GetException(ctx);
            tsDefaultCtrlError(ctx, ts, exc);
            const rej = promiseRejectVal(ctx, exc);
            JS_FreeValue(ctx, exc);
            return rej;
        }
        const p = promiseResolveVal(ctx, res);
        JS_FreeValue(ctx, res);
        let fdata: [1]JSValue = [ts_obj];
        const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_ts_transform_err, "", 1, 0, 1, @ptrCast(&fdata[0])) };
        const out = promiseThen(ctx, p, jsUndefined(), on_err);
        JS_FreeValue(ctx, on_err);
        JS_FreeValue(ctx, p);
        return out;
    }
    const enq_fn = unsafe { JS_GetPropertyStr(ctx, ts.controller_obj, "enqueue") };
    const er = callFn1(ctx, enq_fn, ts.controller_obj, chunk);
    JS_FreeValue(ctx, enq_fn);
    if (jsIsException(er)) {
        const exc = JS_GetException(ctx);
        tsDefaultCtrlError(ctx, ts, exc);
        const rej = promiseRejectVal(ctx, exc);
        JS_FreeValue(ctx, exc);
        return rej;
    }
    JS_FreeValue(ctx, er);
    return promiseResolveVal(ctx, jsUndefined());
}

@c fn qjs_ts_w_write_after_bp(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const ts_obj = unsafe { func_data[0] };
    const chunk = unsafe { func_data[1] };
    const ts_opt = tsGetDataRaw(ts_obj);
    if (ts_opt == null) return promiseResolveVal(ctx, jsUndefined());
    return tsDoTransform(ctx, ts_obj, ts_opt.?, chunk);
}

@c fn qjs_ts_w_write(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const ts_obj = unsafe { func_data[0] };
    const ts_opt = tsGetDataRaw(ts_obj);
    if (ts_opt == null) return promiseResolveVal(ctx, jsUndefined());
    let ts = ts_opt.?;
    const chunk = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    if (ts.backpressure_set && ts.backpressure && !jsIsUndefined(ts.backpressure_change_promise)) {
        let fdata: [2]JSValue = [ts_obj, chunk];
        const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_ts_w_write_after_bp, "", 0, 0, 2, @ptrCast(&fdata[0])) };
        const out = promiseThen(ctx, ts.backpressure_change_promise, cb, jsUndefined());
        JS_FreeValue(ctx, cb);
        return out;
    }
    return tsDoTransform(ctx, ts_obj, ts, chunk);
}

@c fn qjs_ts_w_close_after_cancel(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const ts_obj = unsafe { func_data[0] };
    const ts_opt = tsGetDataRaw(ts_obj);
    if (ts_opt == null) return jsUndefined();
    const ts = ts_opt.?;
    if (r_opt := rsGetDataRaw(ts.readable_obj)) {
        if (r_opt.state == .errored) {
            return JS_Throw(ctx, JS_DupValue(ctx, r_opt.stored_error));
        }
    }
    if (ts.has_controller_error) {
        return JS_Throw(ctx, JS_DupValue(ctx, ts.controller_error));
    }
    return jsUndefined();
}

@c fn qjs_ts_w_close_after_flush(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const ts_obj = unsafe { func_data[0] };
    const ts_opt = tsGetDataRaw(ts_obj);
    if (ts_opt == null) return jsUndefined();
    const ts = ts_opt.?;
    if (r_opt := rsGetDataRaw(ts.readable_obj)) {
        if (r_opt.state == .errored) {
            return JS_Throw(ctx, JS_DupValue(ctx, r_opt.stored_error));
        }
        if (r_opt.state == .readable && !r_opt.close_requested) {
            teeCallCtrlMethod0(ctx, ts.readable_ctrl_obj, "close");
        }
    }
    return jsUndefined();
}

@c fn qjs_ts_w_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const ts_obj = unsafe { func_data[0] };
    const ts_opt = tsGetDataRaw(ts_obj);
    if (ts_opt == null) return promiseResolveVal(ctx, jsUndefined());
    let ts = ts_opt.?;
    if (!jsIsNull(ts.cancel_promise) && !jsIsUndefined(ts.cancel_promise)) {
        let fdata: [1]JSValue = [ts_obj];
        const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_ts_w_close_after_cancel, "", 0, 0, 1, @ptrCast(&fdata[0])) };
        const out = promiseThen(ctx, ts.cancel_promise, cb, jsUndefined());
        JS_FreeValue(ctx, cb);
        return out;
    }
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const fp = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    JS_FreeValue(ctx, ts.flush_promise);
    ts.flush_promise = JS_DupValue(ctx, fp);
    if (JS_IsFunction(ctx, ts.flush_fn)) {
        const res = callFn1(ctx, ts.flush_fn, ts.transformer, ts.controller_obj);
        if (jsIsException(res)) {
            const exc = JS_GetException(ctx);
            tsDefaultCtrlError(ctx, ts, exc);
            resolveFnCall(ctx, funcs[1], exc);
            JS_FreeValue(ctx, exc);
            JS_FreeValue(ctx, funcs[0]);
            JS_FreeValue(ctx, funcs[1]);
            return fp;
        }
        const p = promiseResolveVal(ctx, res);
        JS_FreeValue(ctx, res);
        const ch = promiseThen(ctx, p, funcs[0], funcs[1]);
        JS_FreeValue(ctx, ch);
        JS_FreeValue(ctx, p);
    } else {
        resolveFnCall(ctx, funcs[0], jsUndefined());
    }
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    let fdata: [1]JSValue = [ts_obj];
    const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_ts_w_close_after_flush, "", 0, 0, 1, @ptrCast(&fdata[0])) };
    const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_ts_transform_err, "", 1, 0, 1, @ptrCast(&fdata[0])) };
    const out = promiseThen(ctx, fp, on_ok, on_err);
    JS_FreeValue(ctx, on_ok);
    JS_FreeValue(ctx, on_err);
    JS_FreeValue(ctx, fp);
    return out;
}

@c fn qjs_ts_w_abort_settled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const ts_obj = unsafe { func_data[0] };
    const res_fn = unsafe { func_data[1] };
    const rej_fn = unsafe { func_data[2] };
    const reason = unsafe { func_data[3] };
    const ts_opt = tsGetDataRaw(ts_obj);
    if (ts_opt == null) return jsUndefined();
    let ts = ts_opt.?;
    if (r_opt := rsGetDataRaw(ts.readable_obj)) {
        if (r_opt.state == .errored) {
            resolveFnCall(ctx, rej_fn, r_opt.stored_error);
            return jsUndefined();
        }
    }
    teeCallCtrlMethod1(ctx, ts.readable_ctrl_obj, "error", reason);
    tsSetBackpressure(ctx, ts, false);
    resolveFnCall(ctx, res_fn, jsUndefined());
    return jsUndefined();
}

@c fn qjs_ts_w_abort(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const ts_obj = unsafe { func_data[0] };
    const ts_opt = tsGetDataRaw(ts_obj);
    if (ts_opt == null) return promiseResolveVal(ctx, jsUndefined());
    let ts = ts_opt.?;
    ts.abort_called = true;
    if (!jsIsNull(ts.finish_promise) && !jsIsUndefined(ts.finish_promise)) {
        return JS_DupValue(ctx, ts.finish_promise);
    }
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const fp = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    JS_FreeValue(ctx, ts.finish_promise);
    ts.finish_promise = JS_DupValue(ctx, fp);
    const reason = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const cp = tsRunCancelOnce(ctx, ts, reason);
    let ok_data: [4]JSValue = [ts_obj, funcs[0], funcs[1], reason];
    let err_data: [2]JSValue = [ts_obj, funcs[1]];
    const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_ts_w_abort_settled, "", 0, 0, 4, @ptrCast(&ok_data[0])) };
    const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_ts_cancel_rejected, "", 1, 0, 2, @ptrCast(&err_data[0])) };
    const ch = promiseThen(ctx, cp, on_ok, on_err);
    JS_FreeValue(ctx, ch);
    JS_FreeValue(ctx, on_ok);
    JS_FreeValue(ctx, on_err);
    JS_FreeValue(ctx, cp);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return fp;
}

@c fn qjs_ts_start_rejected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const ts_obj = unsafe { func_data[0] };
    const err_val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    if (ts_opt := tsGetDataRaw(ts_obj)) {
        tsDefaultCtrlError(ctx, ts_opt, err_val);
        resolveFnCall(ctx, ts_opt.start_resolve, jsUndefined());
    }
    return jsUndefined();
}

@c fn qjs_ts_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    let tf_arg = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const w_strat = if (argc > 1) unsafe { argv[1] } else jsUndefined();
    const r_strat = if (argc > 2) unsafe { argv[2] } else jsUndefined();
    if (jsIsNull(tf_arg)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'TransformStream': parameter 1 is not an object.");
    }
    if (jsIsUndefined(tf_arg)) {
        tf_arg = JS_NewObject(ctx);
    } else if (!isObjectOrFn(tf_arg)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'TransformStream': parameter 1 is not an object.");
    } else {
        tf_arg = JS_DupValue(ctx, tf_arg);
    }

    const rtype = unsafe { JS_GetPropertyStr(ctx, tf_arg, "readableType") };
    if (jsIsException(rtype)) { JS_FreeValue(ctx, tf_arg); return jsException(); }
    const wtype = unsafe { JS_GetPropertyStr(ctx, tf_arg, "writableType") };
    if (jsIsException(wtype)) { JS_FreeValue(ctx, rtype); JS_FreeValue(ctx, tf_arg); return jsException(); }
    if (!jsIsUndefined(rtype) || !jsIsUndefined(wtype)) {
        JS_FreeValue(ctx, rtype); JS_FreeValue(ctx, wtype); JS_FreeValue(ctx, tf_arg);
        return webidlThrowRangeError(ctx, "Failed to construct 'TransformStream': Invalid type is specified");
    }
    JS_FreeValue(ctx, rtype);
    JS_FreeValue(ctx, wtype);

    const start_fn = unsafe { JS_GetPropertyStr(ctx, tf_arg, "start") };
    if (jsIsException(start_fn)) { JS_FreeValue(ctx, tf_arg); return jsException(); }
    if (!jsIsUndefined(start_fn) && !JS_IsFunction(ctx, start_fn)) {
        JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, tf_arg);
        return webidlThrowTypeError(ctx, "Failed to construct 'TransformStream': 'start' is not a function.");
    }
    const transform_fn = unsafe { JS_GetPropertyStr(ctx, tf_arg, "transform") };
    if (jsIsException(transform_fn)) { JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, tf_arg); return jsException(); }
    if (!jsIsUndefined(transform_fn) && !JS_IsFunction(ctx, transform_fn)) {
        JS_FreeValue(ctx, transform_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, tf_arg);
        return webidlThrowTypeError(ctx, "Failed to construct 'TransformStream': 'transform' is not a function.");
    }
    const flush_fn = unsafe { JS_GetPropertyStr(ctx, tf_arg, "flush") };
    if (jsIsException(flush_fn)) { JS_FreeValue(ctx, transform_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, tf_arg); return jsException(); }
    if (!jsIsUndefined(flush_fn) && !JS_IsFunction(ctx, flush_fn)) {
        JS_FreeValue(ctx, flush_fn); JS_FreeValue(ctx, transform_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, tf_arg);
        return webidlThrowTypeError(ctx, "Failed to construct 'TransformStream': 'flush' is not a function.");
    }
    const cancel_fn = unsafe { JS_GetPropertyStr(ctx, tf_arg, "cancel") };
    if (jsIsException(cancel_fn)) { JS_FreeValue(ctx, flush_fn); JS_FreeValue(ctx, transform_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, tf_arg); return jsException(); }
    if (!jsIsUndefined(cancel_fn) && !JS_IsFunction(ctx, cancel_fn)) {
        JS_FreeValue(ctx, cancel_fn); JS_FreeValue(ctx, flush_fn); JS_FreeValue(ctx, transform_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, tf_arg);
        return webidlThrowTypeError(ctx, "Failed to construct 'TransformStream': 'cancel' is not a function.");
    }

    let w_hwm: f64 = 1.0;
    let w_size_fn = jsUndefined();
    if (!extractQueuingStrategy(ctx, w_strat, 1.0, false, &w_hwm, &w_size_fn)) {
        JS_FreeValue(ctx, cancel_fn); JS_FreeValue(ctx, flush_fn); JS_FreeValue(ctx, transform_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, tf_arg);
        return jsException();
    }
    JS_FreeValue(ctx, w_size_fn);
    let r_hwm: f64 = 0.0;
    let r_size_fn = jsUndefined();
    if (!extractQueuingStrategy(ctx, r_strat, 0.0, false, &r_hwm, &r_size_fn)) {
        JS_FreeValue(ctx, cancel_fn); JS_FreeValue(ctx, flush_fn); JS_FreeValue(ctx, transform_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, tf_arg);
        return jsException();
    }
    JS_FreeValue(ctx, r_size_fn);
    * = w_hwm;
    * = r_hwm;

    const ts_obj = JS_NewObjectClass(ctx, g_ts_class_id);
    if (jsIsException(ts_obj)) {
        JS_FreeValue(ctx, cancel_fn); JS_FreeValue(ctx, flush_fn); JS_FreeValue(ctx, transform_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, tf_arg);
        return ts_obj;
    }

    const ctrl_obj = JS_NewObjectClass(ctx, g_ts_ctrl_class_id);
    // QuickJS opaque Stream state; released in GC finalizer.
    let cdata = unsafe { std.heap.c_allocator.create(TSDefaultControllerData) } catch {
        JS_FreeValue(ctx, ctrl_obj); JS_FreeValue(ctx, ts_obj);
        JS_FreeValue(ctx, cancel_fn); JS_FreeValue(ctx, flush_fn); JS_FreeValue(ctx, transform_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, tf_arg);
        return webidlThrowTypeError(ctx, "Out of memory");
    };
    cdata.* = TSDefaultControllerData{ ts_obj: JS_DupValue(ctx, ts_obj) };
    * = JS_SetOpaque(ctrl_obj, cdata);

    let s_funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const start_prom = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&s_funcs[0]) });
    JS_FreeValue(ctx, s_funcs[1]);

    // QuickJS opaque Stream state; released in GC finalizer.

    let ts = unsafe { std.heap.c_allocator.create(TransformStreamData) } catch {
        JS_FreeValue(ctx, start_prom); JS_FreeValue(ctx, s_funcs[0]); JS_FreeValue(ctx, ctrl_obj); JS_FreeValue(ctx, ts_obj);
        JS_FreeValue(ctx, cancel_fn); JS_FreeValue(ctx, flush_fn); JS_FreeValue(ctx, transform_fn); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, tf_arg);
        return webidlThrowTypeError(ctx, "Out of memory");
    };
    ts.* = TransformStreamData{
        transformer: tf_arg,
        transform_fn: transform_fn,
        flush_fn: flush_fn,
        cancel_fn: cancel_fn,
        readable_obj: jsNull(),
        writable_obj: jsNull(),
        controller_obj: ctrl_obj,
        readable_ctrl_obj: jsNull(),
        writable_ctrl_obj: jsNull(),
        backpressure_change_promise: jsUndefined(),
        backpressure_change_resolve: jsUndefined(),
        cancel_promise: jsNull(),
        flush_promise: jsNull(),
        finish_promise: jsNull(),
        start_resolve: s_funcs[0],
        controller_error: jsUndefined(),
        backpressure_set: false,
        backpressure: false,
        abort_called: false,
        has_controller_error: false,
    };
    * = JS_SetOpaque(ts_obj, ts);

    const g = JS_GetGlobalObject(ctx);
    const rs_ctor = unsafe { JS_GetPropertyStr(ctx, g, "ReadableStream") };
    const ws_ctor = unsafe { JS_GetPropertyStr(ctx, g, "WritableStream") };
    JS_FreeValue(ctx, g);

    let r_sdata: [2]JSValue = [ts_obj, start_prom];
    let ts_data: [1]JSValue = [ts_obj];

    const r_us = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, r_us, "start", JS_NewCFunctionData2(ctx, qjs_ts_r_start, "start", 1, 0, 2, @ptrCast(&r_sdata[0])));
        * = JS_SetPropertyStr(ctx, r_us, "pull", JS_NewCFunctionData2(ctx, qjs_ts_r_pull, "pull", 0, 0, 1, @ptrCast(&ts_data[0])));
        * = JS_SetPropertyStr(ctx, r_us, "cancel", JS_NewCFunctionData2(ctx, qjs_ts_r_cancel, "cancel", 1, 0, 1, @ptrCast(&ts_data[0])));
    }
    let r_eff_strat = r_strat;
    let r_default_strat = jsUndefined();
    if (jsIsUndefined(r_strat)) {
        r_default_strat = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, r_default_strat, "highWaterMark", jsFloat(0.0)); }
        r_eff_strat = r_default_strat;
    }
    let r_args: [2]JSValue = [r_us, r_eff_strat];
    const readable = JS_CallConstructor(ctx, rs_ctor, 2, unsafe { @ptrCast(&r_args[0]) });
    JS_FreeValue(ctx, r_default_strat);
    JS_FreeValue(ctx, r_us);
    JS_FreeValue(ctx, rs_ctor);
    if (jsIsException(readable)) {
        JS_FreeValue(ctx, ws_ctor); JS_FreeValue(ctx, start_prom); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, ts_obj);
        return readable;
    }
    ts.readable_obj = readable;

    const ds_val = unsafe { JS_GetPropertyStr(ctx, ts.readable_ctrl_obj, "desiredSize") };
    let ds: f64 = 1.0;
    if (!jsIsNull(ds_val) && !jsIsUndefined(ds_val)) {
        * = JS_ToFloat64(ctx, &ds, ds_val);
    }
    JS_FreeValue(ctx, ds_val);
    tsSetBackpressure(ctx, ts, ds <= 0.0);

    const w_us = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, w_us, "start", JS_NewCFunctionData2(ctx, qjs_ts_w_start, "start", 1, 0, 2, @ptrCast(&r_sdata[0])));
        * = JS_SetPropertyStr(ctx, w_us, "write", JS_NewCFunctionData2(ctx, qjs_ts_w_write, "write", 1, 0, 1, @ptrCast(&ts_data[0])));
        * = JS_SetPropertyStr(ctx, w_us, "close", JS_NewCFunctionData2(ctx, qjs_ts_w_close, "close", 0, 0, 1, @ptrCast(&ts_data[0])));
        * = JS_SetPropertyStr(ctx, w_us, "abort", JS_NewCFunctionData2(ctx, qjs_ts_w_abort, "abort", 1, 0, 1, @ptrCast(&ts_data[0])));
    }
    let w_args: [2]JSValue = [w_us, w_strat];
    const writable = JS_CallConstructor(ctx, ws_ctor, 2, unsafe { @ptrCast(&w_args[0]) });
    JS_FreeValue(ctx, w_us);
    JS_FreeValue(ctx, ws_ctor);
    if (jsIsException(writable)) {
        JS_FreeValue(ctx, start_prom); JS_FreeValue(ctx, start_fn); JS_FreeValue(ctx, ts_obj);
        return writable;
    }
    ts.writable_obj = writable;
    JS_FreeValue(ctx, start_prom);

    if (JS_IsFunction(ctx, start_fn)) {
        const sres = callFn1(ctx, start_fn, tf_arg, ctrl_obj);
        JS_FreeValue(ctx, start_fn);
        if (jsIsException(sres)) {
            JS_FreeValue(ctx, ts_obj);
            return jsException();
        }
        const sp = promiseResolveVal(ctx, sres);
        JS_FreeValue(ctx, sres);
        const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_ts_start_rejected, "", 1, 0, 1, @ptrCast(&ts_data[0])) };
        const ch = promiseThen(ctx, sp, ts.start_resolve, on_err);
        JS_FreeValue(ctx, ch);
        JS_FreeValue(ctx, on_err);
        JS_FreeValue(ctx, sp);
    } else {
        JS_FreeValue(ctx, start_fn);
        resolveFnCall(ctx, ts.start_resolve, jsUndefined());
    }

    return ts_obj;
}

@c fn qjs_ts_get_readable(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ts_opt = tsGetData(ctx, this_val);
    if (ts_opt == null) return jsException();
    return JS_DupValue(ctx, ts_opt.?.readable_obj);
}

@c fn qjs_ts_get_writable(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ts_opt = tsGetData(ctx, this_val);
    if (ts_opt == null) return jsException();
    return JS_DupValue(ctx, ts_opt.?.writable_obj);
}

// ---------------------------------------------------------------------------
// Class Registration
// ---------------------------------------------------------------------------

pub fn registerStreamsCoreClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // Internal helper classes
    if (g_tee_state_class_id == 0) * = JS_NewClassID(rt, &g_tee_state_class_id);
    let tee_def = JSClassDef{ class_name: "TeeState", finalizer: qjs_tee_state_finalizer, gc_mark: qjs_tee_state_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_tee_state_class_id, &tee_def);

    if (g_pipe_state_class_id == 0) * = JS_NewClassID(rt, &g_pipe_state_class_id);
    let pipe_def = JSClassDef{ class_name: "PipeState", finalizer: qjs_pipe_state_finalizer, gc_mark: qjs_pipe_state_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_pipe_state_class_id, &pipe_def);

    if (g_from_iter_state_class_id == 0) * = JS_NewClassID(rt, &g_from_iter_state_class_id);
    let from_def = JSClassDef{ class_name: "FromIterState", finalizer: qjs_from_iter_finalizer, gc_mark: qjs_from_iter_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_from_iter_state_class_id, &from_def);

    // ReadableStreamDefaultController
    if (g_rs_ctrl_class_id == 0) * = JS_NewClassID(rt, &g_rs_ctrl_class_id);
    let rsc_def = JSClassDef{ class_name: "ReadableStreamDefaultController", finalizer: qjs_rs_ctrl_finalizer, gc_mark: qjs_rs_ctrl_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_rs_ctrl_class_id, &rsc_def);
    webidlRegisterDescriptor(g_rs_ctrl_class_id, 0, "ReadableStreamDefaultController");
    const rsc_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, rsc_proto, "desiredSize", qjs_rs_ctrl_get_desired_size, null);
    webidlDefineMethod(ctx, rsc_proto, "enqueue", qjs_rs_ctrl_enqueue, 0);
    webidlDefineMethod(ctx, rsc_proto, "close", qjs_rs_ctrl_close, 0);
    webidlDefineMethod(ctx, rsc_proto, "error", qjs_rs_ctrl_error, 0);
    webidlDefineToStringTag(ctx, rsc_proto, "ReadableStreamDefaultController");
    JS_SetClassProto(ctx, g_rs_ctrl_class_id, JS_DupValue(ctx, rsc_proto));
    const rsc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_rs_ctrl_ctor, "ReadableStreamDefaultController", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, rsc_ctor, rsc_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "ReadableStreamDefaultController", rsc_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, rsc_proto);

    // ReadableByteStreamController
    if (g_rs_byte_ctrl_class_id == 0) * = JS_NewClassID(rt, &g_rs_byte_ctrl_class_id);
    let rsbc_def = JSClassDef{ class_name: "ReadableByteStreamController", finalizer: qjs_rs_byte_ctrl_finalizer, gc_mark: qjs_rs_byte_ctrl_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_rs_byte_ctrl_class_id, &rsbc_def);
    webidlRegisterDescriptor(g_rs_byte_ctrl_class_id, 0, "ReadableByteStreamController");
    const rsbc_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, rsbc_proto, "byobRequest", qjs_rs_byte_ctrl_get_byob_req, null);
    webidlDefineGetterSetter(ctx, rsbc_proto, "desiredSize", qjs_rs_byte_ctrl_get_desired_size, null);
    webidlDefineMethod(ctx, rsbc_proto, "close", qjs_rs_byte_ctrl_close, 0);
    webidlDefineMethod(ctx, rsbc_proto, "enqueue", qjs_rs_byte_ctrl_enqueue, 1);
    webidlDefineMethod(ctx, rsbc_proto, "error", qjs_rs_byte_ctrl_error, 0);
    webidlDefineToStringTag(ctx, rsbc_proto, "ReadableByteStreamController");
    JS_SetClassProto(ctx, g_rs_byte_ctrl_class_id, JS_DupValue(ctx, rsbc_proto));
    const rsbc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_rs_ctrl_ctor, "ReadableByteStreamController", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, rsbc_ctor, rsbc_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "ReadableByteStreamController", rsbc_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, rsbc_proto);

    // ReadableStreamBYOBRequest
    if (g_rs_byob_req_class_id == 0) * = JS_NewClassID(rt, &g_rs_byob_req_class_id);
    let rsb_req_def = JSClassDef{ class_name: "ReadableStreamBYOBRequest", finalizer: qjs_rs_byob_req_finalizer, gc_mark: qjs_rs_byob_req_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_rs_byob_req_class_id, &rsb_req_def);
    webidlRegisterDescriptor(g_rs_byob_req_class_id, 0, "ReadableStreamBYOBRequest");
    const rsb_req_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, rsb_req_proto, "view", qjs_rs_byob_req_get_view, null);
    webidlDefineMethod(ctx, rsb_req_proto, "respond", qjs_rs_byob_req_respond, 1);
    webidlDefineMethod(ctx, rsb_req_proto, "respondWithNewView", qjs_rs_byob_req_respond_with_new_view, 1);
    webidlDefineToStringTag(ctx, rsb_req_proto, "ReadableStreamBYOBRequest");
    JS_SetClassProto(ctx, g_rs_byob_req_class_id, JS_DupValue(ctx, rsb_req_proto));
    const rsb_req_ctor = unsafe { JS_NewCFunction2(ctx, qjs_rs_ctrl_ctor, "ReadableStreamBYOBRequest", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, rsb_req_ctor, rsb_req_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "ReadableStreamBYOBRequest", rsb_req_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, rsb_req_proto);

    // ReadableStreamDefaultReader
    if (g_rs_reader_class_id == 0) * = JS_NewClassID(rt, &g_rs_reader_class_id);
    let rsr_def = JSClassDef{ class_name: "ReadableStreamDefaultReader", finalizer: qjs_rs_reader_finalizer, gc_mark: qjs_rs_reader_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_rs_reader_class_id, &rsr_def);
    webidlRegisterDescriptor(g_rs_reader_class_id, 0, "ReadableStreamDefaultReader");
    const rsr_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, rsr_proto, "closed", qjs_rs_reader_get_closed, null);
    webidlDefineMethod(ctx, rsr_proto, "read", qjs_rs_reader_read, 0);
    webidlDefineMethod(ctx, rsr_proto, "releaseLock", qjs_rs_reader_release_lock, 0);
    webidlDefineMethod(ctx, rsr_proto, "cancel", qjs_rs_reader_cancel, 0);
    webidlDefineToStringTag(ctx, rsr_proto, "ReadableStreamDefaultReader");
    JS_SetClassProto(ctx, g_rs_reader_class_id, JS_DupValue(ctx, rsr_proto));
    const rsr_ctor = unsafe { JS_NewCFunction2(ctx, qjs_rs_reader_ctor, "ReadableStreamDefaultReader", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, rsr_ctor, rsr_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "ReadableStreamDefaultReader", rsr_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, rsr_proto);

    // ReadableStreamBYOBReader
    if (g_rs_byob_reader_class_id == 0) * = JS_NewClassID(rt, &g_rs_byob_reader_class_id);
    let rsbr_def = JSClassDef{ class_name: "ReadableStreamBYOBReader", finalizer: qjs_rs_byob_reader_finalizer, gc_mark: qjs_rs_byob_reader_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_rs_byob_reader_class_id, &rsbr_def);
    webidlRegisterDescriptor(g_rs_byob_reader_class_id, 0, "ReadableStreamBYOBReader");
    const rsbr_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, rsbr_proto, "closed", qjs_rs_byob_reader_get_closed, null);
    webidlDefineMethod(ctx, rsbr_proto, "read", qjs_rs_byob_reader_read, 1);
    webidlDefineMethod(ctx, rsbr_proto, "releaseLock", qjs_rs_byob_reader_release_lock, 0);
    webidlDefineMethod(ctx, rsbr_proto, "cancel", qjs_rs_byob_reader_cancel, 0);
    webidlDefineToStringTag(ctx, rsbr_proto, "ReadableStreamBYOBReader");
    JS_SetClassProto(ctx, g_rs_byob_reader_class_id, JS_DupValue(ctx, rsbr_proto));
    const rsbr_ctor = unsafe { JS_NewCFunction2(ctx, qjs_rs_byob_reader_ctor, "ReadableStreamBYOBReader", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, rsbr_ctor, rsbr_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "ReadableStreamBYOBReader", rsbr_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, rsbr_proto);

    // ReadableStreamAsyncIterator
    if (g_rs_async_iter_class_id == 0) * = JS_NewClassID(rt, &g_rs_async_iter_class_id);
    let rsai_def = JSClassDef{ class_name: "ReadableStreamAsyncIterator", finalizer: qjs_rs_async_iter_finalizer, gc_mark: qjs_rs_async_iter_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_rs_async_iter_class_id, &rsai_def);
    webidlRegisterDescriptor(g_rs_async_iter_class_id, 0, "ReadableStreamAsyncIterator");
    const rsai_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, rsai_proto, "next", qjs_rs_async_iter_next, 0);
    webidlDefineMethod(ctx, rsai_proto, "return", qjs_rs_async_iter_return, 1);
    const async_atom = getSymbolAtom(ctx, "asyncIterator");
    if (async_atom != 0) {
        const self_fn = unsafe { JS_NewCFunction2(ctx, qjs_rs_async_iter_self, "[Symbol.asyncIterator]", 0, 0, 0) };
        * = JS_DefinePropertyValue(ctx, rsai_proto, async_atom, self_fn, JS_PROP_C_W_E);
    }
    JS_SetClassProto(ctx, g_rs_async_iter_class_id, rsai_proto);

    // ReadableStream
    if (g_rs_class_id == 0) * = JS_NewClassID(rt, &g_rs_class_id);
    let rs_def = JSClassDef{ class_name: "ReadableStream", finalizer: qjs_rs_finalizer, gc_mark: qjs_rs_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_rs_class_id, &rs_def);
    webidlRegisterDescriptor(g_rs_class_id, 0, "ReadableStream");
    const rs_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, rs_proto, "locked", qjs_rs_get_locked, null);
    webidlDefineMethod(ctx, rs_proto, "cancel", qjs_rs_cancel, 0);
    webidlDefineMethod(ctx, rs_proto, "getReader", qjs_rs_get_reader, 0);
    webidlDefineMethod(ctx, rs_proto, "pipeThrough", qjs_rs_pipe_through, 1);
    webidlDefineMethod(ctx, rs_proto, "pipeTo", qjs_rs_pipe_to, 1);
    webidlDefineMethod(ctx, rs_proto, "tee", qjs_rs_tee, 0);
    webidlDefineMethod(ctx, rs_proto, "values", qjs_rs_values, 0);
    if (async_atom != 0) {
        const values_fn = unsafe { JS_GetPropertyStr(ctx, rs_proto, "values") };
        * = JS_DefinePropertyValue(ctx, rs_proto, async_atom, values_fn, JS_PROP_C_W_E);
        JS_FreeAtom(ctx, async_atom);
    }
    webidlDefineToStringTag(ctx, rs_proto, "ReadableStream");
    JS_SetClassProto(ctx, g_rs_class_id, JS_DupValue(ctx, rs_proto));
    const rs_ctor = unsafe { JS_NewCFunction2(ctx, qjs_rs_ctor, "ReadableStream", 0, JS_CFUNC_constructor, 0) };
    webidlDefineMethod(ctx, rs_ctor, "from", qjs_rs_from, 1);
    * = JS_SetConstructor(ctx, rs_ctor, rs_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "ReadableStream", rs_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, rs_proto);

    // WritableStreamDefaultController
    if (g_ws_ctrl_class_id == 0) * = JS_NewClassID(rt, &g_ws_ctrl_class_id);
    let wsc_def = JSClassDef{ class_name: "WritableStreamDefaultController", finalizer: qjs_ws_ctrl_finalizer, gc_mark: qjs_ws_ctrl_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_ws_ctrl_class_id, &wsc_def);
    webidlRegisterDescriptor(g_ws_ctrl_class_id, 0, "WritableStreamDefaultController");
    const wsc_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, wsc_proto, "signal", qjs_ws_ctrl_get_signal, null);
    webidlDefineMethod(ctx, wsc_proto, "error", qjs_ws_ctrl_error, 0);
    webidlDefineToStringTag(ctx, wsc_proto, "WritableStreamDefaultController");
    JS_SetClassProto(ctx, g_ws_ctrl_class_id, JS_DupValue(ctx, wsc_proto));
    const wsc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_ws_ctrl_ctor, "WritableStreamDefaultController", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, wsc_ctor, wsc_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "WritableStreamDefaultController", wsc_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, wsc_proto);

    // WritableStreamDefaultWriter
    if (g_ws_writer_class_id == 0) * = JS_NewClassID(rt, &g_ws_writer_class_id);
    let wsw_def = JSClassDef{ class_name: "WritableStreamDefaultWriter", finalizer: qjs_ws_writer_finalizer, gc_mark: qjs_ws_writer_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_ws_writer_class_id, &wsw_def);
    webidlRegisterDescriptor(g_ws_writer_class_id, 0, "WritableStreamDefaultWriter");
    const wsw_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, wsw_proto, "closed", qjs_ws_writer_get_closed, null);
    webidlDefineGetterSetter(ctx, wsw_proto, "desiredSize", qjs_ws_writer_get_desired_size, null);
    webidlDefineGetterSetter(ctx, wsw_proto, "ready", qjs_ws_writer_get_ready, null);
    webidlDefineMethod(ctx, wsw_proto, "abort", qjs_ws_writer_abort, 0);
    webidlDefineMethod(ctx, wsw_proto, "close", qjs_ws_writer_close, 0);
    webidlDefineMethod(ctx, wsw_proto, "write", qjs_ws_writer_write, 0);
    webidlDefineMethod(ctx, wsw_proto, "releaseLock", qjs_ws_writer_release_lock, 0);
    webidlDefineToStringTag(ctx, wsw_proto, "WritableStreamDefaultWriter");
    JS_SetClassProto(ctx, g_ws_writer_class_id, JS_DupValue(ctx, wsw_proto));
    const wsw_ctor = unsafe { JS_NewCFunction2(ctx, qjs_ws_writer_ctor, "WritableStreamDefaultWriter", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, wsw_ctor, wsw_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "WritableStreamDefaultWriter", wsw_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, wsw_proto);

    // WritableStream
    if (g_ws_class_id == 0) * = JS_NewClassID(rt, &g_ws_class_id);
    let ws_def = JSClassDef{ class_name: "WritableStream", finalizer: qjs_ws_finalizer, gc_mark: qjs_ws_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_ws_class_id, &ws_def);
    webidlRegisterDescriptor(g_ws_class_id, 0, "WritableStream");
    const ws_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, ws_proto, "locked", qjs_ws_get_locked, null);
    webidlDefineMethod(ctx, ws_proto, "abort", qjs_ws_abort, 0);
    webidlDefineMethod(ctx, ws_proto, "close", qjs_ws_close, 0);
    webidlDefineMethod(ctx, ws_proto, "getWriter", qjs_ws_get_writer, 0);
    webidlDefineToStringTag(ctx, ws_proto, "WritableStream");
    JS_SetClassProto(ctx, g_ws_class_id, JS_DupValue(ctx, ws_proto));
    const ws_ctor = unsafe { JS_NewCFunction2(ctx, qjs_ws_ctor, "WritableStream", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ws_ctor, ws_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "WritableStream", ws_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, ws_proto);

    // TransformStreamDefaultController
    if (g_ts_ctrl_class_id == 0) * = JS_NewClassID(rt, &g_ts_ctrl_class_id);
    let tsc_def = JSClassDef{ class_name: "TransformStreamDefaultController", finalizer: qjs_ts_ctrl_finalizer, gc_mark: qjs_ts_ctrl_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_ts_ctrl_class_id, &tsc_def);
    webidlRegisterDescriptor(g_ts_ctrl_class_id, 0, "TransformStreamDefaultController");
    const tsc_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, tsc_proto, "desiredSize", qjs_ts_ctrl_get_desired_size, null);
    webidlDefineMethod(ctx, tsc_proto, "enqueue", qjs_ts_ctrl_enqueue, 0);
    webidlDefineMethod(ctx, tsc_proto, "error", qjs_ts_ctrl_error, 0);
    webidlDefineMethod(ctx, tsc_proto, "terminate", qjs_ts_ctrl_terminate, 0);
    webidlDefineToStringTag(ctx, tsc_proto, "TransformStreamDefaultController");
    JS_SetClassProto(ctx, g_ts_ctrl_class_id, JS_DupValue(ctx, tsc_proto));
    const tsc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_ts_ctrl_ctor, "TransformStreamDefaultController", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, tsc_ctor, tsc_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "TransformStreamDefaultController", tsc_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, tsc_proto);

    // TransformStream
    if (g_ts_class_id == 0) * = JS_NewClassID(rt, &g_ts_class_id);
    let ts_def = JSClassDef{ class_name: "TransformStream", finalizer: qjs_ts_finalizer, gc_mark: qjs_ts_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_ts_class_id, &ts_def);
    webidlRegisterDescriptor(g_ts_class_id, 0, "TransformStream");
    const ts_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, ts_proto, "readable", qjs_ts_get_readable, null);
    webidlDefineGetterSetter(ctx, ts_proto, "writable", qjs_ts_get_writable, null);
    webidlDefineToStringTag(ctx, ts_proto, "TransformStream");
    JS_SetClassProto(ctx, g_ts_class_id, JS_DupValue(ctx, ts_proto));
    const ts_ctor = unsafe { JS_NewCFunction2(ctx, qjs_ts_ctor, "TransformStream", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ts_ctor, ts_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "TransformStream", ts_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, ts_proto);
}

pub fn getReadableStreamClassId(): u32 {
    return g_rs_class_id;
}

pub fn transferReadableStreamJS(ctx: *JSContext, val: JSValue): JSValue {
    const ptr = JS_GetOpaque(val, g_rs_class_id);
    if (ptr == null) return jsUndefined();
    let src = unsafe { @as(*ReadableStreamData, @ptrCast(ptr.?)) };
    if (!jsIsNull(src.reader_obj) && !jsIsUndefined(src.reader_obj)) {
        return webidlThrowDOMException(ctx, "Cannot transfer a locked ReadableStream.", "DataCloneError");
    }
    const cloned = JS_NewObjectClass(ctx, g_rs_class_id);
    if (jsIsException(cloned)) return cloned;
    // QuickJS opaque Stream state; released in GC finalizer.
    let dst = unsafe { std.heap.c_allocator.create(ReadableStreamData) } catch {
        JS_FreeValue(ctx, cloned);
        return webidlThrowTypeError(ctx, "Out of memory");
    };
    dst.* = ReadableStreamData{
        underlying_source: src.underlying_source,
        pull_fn: src.pull_fn,
        cancel_fn: src.cancel_fn,
        size_fn: src.size_fn,
        controller_obj: src.controller_obj,
        reader_obj: jsNull(),
        stored_error: src.stored_error,
        pending_byob_req_obj: src.pending_byob_req_obj,
        queue: src.queue,
        read_requests: src.read_requests,
        byob_requests: src.byob_requests,
        high_water_mark: src.high_water_mark,
        queue_total_size: src.queue_total_size,
        auto_allocate_chunk_size: src.auto_allocate_chunk_size,
        state: src.state,
        is_byte_stream: src.is_byte_stream,
        disturbed: src.disturbed,
        close_requested: src.close_requested,
        started: src.started,
        pulling: src.pulling,
        pull_again: src.pull_again,
        was_canceled: src.was_canceled,
    };
    if (!jsIsNull(dst.controller_obj) && !jsIsUndefined(dst.controller_obj)) {
        if (cptr := JS_GetOpaque(dst.controller_obj, g_rs_byte_ctrl_class_id)) {
            let cdata = unsafe { @as(*RSByteControllerData, @ptrCast(cptr)) };
            JS_FreeValue(ctx, cdata.stream_obj);
            cdata.stream_obj = JS_DupValue(ctx, cloned);
        } else if (cptr2 := JS_GetOpaque(dst.controller_obj, g_rs_ctrl_class_id)) {
            let cdata2 = unsafe { @as(*RSDefaultControllerData, @ptrCast(cptr2)) };
            JS_FreeValue(ctx, cdata2.stream_obj);
            cdata2.stream_obj = JS_DupValue(ctx, cloned);
        }
    }
    src.underlying_source = jsUndefined();
    src.pull_fn = jsUndefined();
    src.cancel_fn = jsUndefined();
    src.size_fn = jsUndefined();
    src.controller_obj = jsNull();
    src.reader_obj = jsBool(true);
    src.stored_error = jsUndefined();
    src.pending_byob_req_obj = jsNull();
    src.queue = ManagedVec<QueueItem>.init(std.heap.c_allocator);
    src.read_requests = ManagedVec<ReadRequest>.init(std.heap.c_allocator);
    src.byob_requests = ManagedVec<ByobReadRequest>.init(std.heap.c_allocator);
    src.queue_total_size = 0.0;
    src.state = .closed;
    src.disturbed = true;
    * = JS_SetOpaque(cloned, dst);
    return cloned;
}
