// src/js/qjs_engine.cp
// CapSurf QuickJS-NG Native JavaScript Engine Wrapper
// Zero-GC FFI bindings with Reductions preemptive interrupt control and memory limits.

import { OwnedBytes, ManagedVec } from "cap:col";

pub @c {
    @opaque struct JSRuntime {}
    @opaque struct JSContext {}
    @opaque struct JSModuleDef {}
    @opaque struct JSGCObjectHeader {}

    struct JSValueUnion {
        uint64: u64;
    }

    struct JSValue {
        u: JSValueUnion;
        tag: i64;
    }

    struct JSPropertyEnum {
        is_enumerable: bool;
        atom: u32;
    }

    struct JSPropertyDescriptor {
        flags: i32;
        value: JSValue;
        getter: JSValue;
        setter: JSValue;
    }

    struct JSClassExoticMethods {
        get_own_property: (@c fn(ctx: *JSContext, desc: (*JSPropertyDescriptor)?, obj: JSValue, prop: u32): i32)?;
        get_own_property_names: (@c fn(ctx: *JSContext, ptab: *([*]JSPropertyEnum!?), plen: *u32, obj: JSValue): i32)?;
        delete_property: *!?;
        define_own_property: *!?;
        has_property: *!?;
        get_property: *!?;
        set_property: *!?;
    }

    struct JSClassDef {
        class_name: [*c]const u8;
        finalizer: (@c fn(rt: *JSRuntime, val: JSValue))?;
        gc_mark: (@c fn(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?))?;
        call_fn: *!?;
        exotic: *!?;
    }

    fn JS_NewRuntime(): (*JSRuntime)?;
    fn JS_FreeRuntime(rt: *JSRuntime);
    fn JS_RunGC(rt: *JSRuntime);
    fn JS_MarkValue(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?);
    fn JS_SetMemoryLimit(rt: *JSRuntime, limit: usize);
    fn JS_SetMaxStackSize(rt: *JSRuntime, stack_size: usize);
    fn JS_UpdateStackTop(rt: *JSRuntime);
    fn JS_SetInterruptHandler(rt: *JSRuntime, cb: (@c fn(rt: *JSRuntime, opaque_ptr: *!?): i32)?, opaque_ptr: *!?);
    fn JS_SetCanBlock(rt: *JSRuntime, can_block: bool);
    fn JS_SetRuntimeOpaque(rt: *JSRuntime, opaque_ptr: *!?);
    fn JS_GetRuntimeOpaque(rt: *JSRuntime): *!?;
    fn JS_SetHostPromiseRejectionTracker(
        rt: *JSRuntime,
        cb: (@c fn(ctx: *JSContext, promise: JSValue, reason: JSValue, is_handled: bool, opaque_ptr: *!?))?,
        opaque_ptr: *!?,
    );
    fn JS_SetModuleLoaderFunc(
        rt: *JSRuntime,
        module_normalize: *!?,
        module_loader: (@c fn(ctx: *JSContext, module_name: [*c]const u8, opaque_ptr: *!?): (*JSModuleDef)?)?,
        opaque_ptr: *!?,
    );
    fn JS_GetImportMeta(ctx: *JSContext, m: *JSModuleDef): JSValue;
    fn JS_Call(ctx: *JSContext, func_obj: JSValue, this_obj: JSValue, argc: i32, argv: [*]const JSValue!): JSValue;
    fn JS_ExecutePendingJob(rt: *JSRuntime, pctx: *(*JSContext)?): i32;
    fn JS_EvalFunction(ctx: *JSContext, fun_obj: JSValue): JSValue;
    fn JS_GetRuntime(ctx: *JSContext): *JSRuntime;

    fn JS_NewContext(rt: *JSRuntime): (*JSContext)?;
    fn JS_FreeContext(ctx: *JSContext);
    fn JS_SetContextOpaque(ctx: *JSContext, opaque_ptr: *!?);
    fn JS_GetContextOpaque(ctx: *JSContext): *!?;

    fn JS_NewClass(rt: *JSRuntime, class_id: u32, class_def: *const JSClassDef): i32;
    fn JS_NewObjectClass(ctx: *JSContext, class_id: u32): JSValue;
    fn JS_SetClassProto(ctx: *JSContext, class_id: u32, proto: JSValue);
    fn JS_SetOpaque(obj: JSValue, ptr: *!?): i32;
    fn JS_GetOpaque(obj: JSValue, class_id: u32): *!?;

    fn JS_GetGlobalObject(ctx: *JSContext): JSValue;
    fn JS_SetPropertyStr(ctx: *JSContext, this_obj: JSValue, prop: [*c]const u8, val: JSValue): i32;
    fn JS_GetPropertyStr(ctx: *JSContext, this_obj: JSValue, prop: [*c]const u8): JSValue;
    fn JS_GetProperty(ctx: *JSContext, this_obj: JSValue, prop: u32): JSValue;
    fn JS_SetPropertyUint32(ctx: *JSContext, this_obj: JSValue, idx: u32, val: JSValue): i32;
    fn JS_GetPropertyUint32(ctx: *JSContext, this_obj: JSValue, idx: u32): JSValue;

    fn JS_NewAtom(ctx: *JSContext, str: [*c]const u8): u32;
    fn JS_NewAtomUInt32(ctx: *JSContext, n: u32): u32;
    fn JS_AtomToCStringLen(ctx: *const JSContext, plen: *usize, atom: u32): [*]const u8!?;
    fn JS_FreeAtom(ctx: *JSContext, v: u32);
    fn JS_ValueToAtom(ctx: *JSContext, val: JSValue): u32;
    fn js_malloc(ctx: *JSContext, size: usize): *!?;
    fn JS_DefinePropertyValue(ctx: *JSContext, this_obj: JSValue, prop: u32, val: JSValue, flags: i32): i32;
    fn JS_DefinePropertyGetSet(ctx: *JSContext, this_obj: JSValue, prop: u32, getter: JSValue, setter: JSValue, flags: i32): i32;
    fn JS_DefinePropertyValueStr(ctx: *JSContext, this_obj: JSValue, prop: [*c]const u8, val: JSValue, flags: i32): i32;

    fn JS_NewObject(ctx: *JSContext): JSValue;
    fn JS_NewArray(ctx: *JSContext): JSValue;
    fn JS_IsArray(val: JSValue): bool;
    fn JS_IsFunction(ctx: *JSContext, val: JSValue): bool;
    fn JS_NewCFunction2(
        ctx: *JSContext,
        func: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
        name: [*c]const u8,
        length: i32,
        cproto: i32,
        magic: i32,
    ): JSValue;
    fn JS_NewCFunctionData2(
        ctx: *JSContext,
        func: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue),
        name: [*c]const u8,
        length: i32,
        magic: i32,
        data_len: i32,
        data: [*]const JSValue!,
    ): JSValue;
    fn JS_NewStringLen(ctx: *const JSContext, str: [*c]const u8, len: usize): JSValue;
    fn JS_NewStringUTF16(ctx: *const JSContext, buf: [*]const u16, len: usize): JSValue;

    fn JS_Eval(ctx: *const JSContext, input: [*c]const u8, input_len: usize, filename: [*c]const u8, eval_flags: i32): JSValue;
    fn JS_GetException(ctx: *JSContext): JSValue;
    fn JS_NewError(ctx: *JSContext): JSValue;
    fn JS_ToCStringLen2(ctx: *const JSContext, plen: *usize, val: JSValue, cesu8: i32): [*]const u8!?;
    fn JS_FreeCString(ctx: *const JSContext, ptr: [*]const u8!?);
    fn JS_ToCStringLenUTF16(ctx: *const JSContext, plen: *usize, val: JSValue): [*]const u16!?;
    fn JS_FreeCStringUTF16(ctx: *const JSContext, ptr: [*]const u16!?);
    fn JS_ToString(ctx: *JSContext, val: JSValue): JSValue;
    fn JS_FreeValue(ctx: *const JSContext, v: JSValue);
    fn JS_FreeValueRT(rt: *JSRuntime, v: JSValue);
    fn JS_DupValue(ctx: *const JSContext, v: JSValue): JSValue;
    fn JS_IsPromise(val: JSValue): bool;
    fn JS_PromiseState(ctx: *JSContext, promise: JSValue): i32;
    fn JS_PromiseResult(ctx: *JSContext, promise: JSValue): JSValue;
    fn JS_JSONStringify(ctx: *JSContext, obj: JSValue, replacer: JSValue, space0: JSValue): JSValue;
    fn JS_ParseJSON(ctx: *const JSContext, buf: [*c]const u8, buf_len: usize, filename: [*c]const u8): JSValue;
    fn JS_ToBool(ctx: *JSContext, val: JSValue): i32;
    fn JS_ToInt32(ctx: *JSContext, pres: *i32, val: JSValue): i32;
    fn JS_ToInt64(ctx: *JSContext, pres: *i64, val: JSValue): i32;
    fn JS_ToFloat64(ctx: *JSContext, pres: *f64, val: JSValue): i32;
    fn JS_GetUint8Array(ctx: *const JSContext, psize: *usize, obj: JSValue): [*]u8!?;
    fn JS_NewUint8ArrayCopy(ctx: *JSContext, buf: [*]const u8, len: usize): JSValue;
    fn JS_NewArrayBufferCopy(ctx: *JSContext, buf: [*]const u8, len: usize): JSValue;
    fn JS_GetArrayBuffer(ctx: *const JSContext, psize: *usize, obj: JSValue): [*]u8!?;
    fn JS_GetTypedArrayBuffer(ctx: *JSContext, obj: JSValue, pbyte_offset: *usize, pbyte_length: *usize, pbytes_per_element: *usize): JSValue;
    fn JS_GetTypedArrayType(obj: JSValue): i32;
    fn JS_NewPromiseCapability(ctx: *JSContext, resolving_funcs: [*]JSValue!): JSValue;
    fn JS_SetPrototype(ctx: *JSContext, obj: JSValue, proto_val: JSValue): i32;
    fn JS_SetConstructor(ctx: *JSContext, func_obj: JSValue, proto: JSValue): i32;
    fn JS_SetConstructorBit(ctx: *JSContext, func_obj: JSValue, val: bool): bool;
    fn JS_SetIsHTMLDDA(ctx: *JSContext, obj: JSValue);
    fn JS_Throw(ctx: *JSContext, obj: JSValue): JSValue;
    fn JS_CallConstructor(ctx: *JSContext, func_obj: JSValue, argc: i32, argv: [*]const JSValue!): JSValue;
}

pub const JS_PROP_CONFIGURABLE: i32 = 1;
pub const JS_PROP_WRITABLE: i32 = 2;
pub const JS_PROP_ENUMERABLE: i32 = 4;
pub const JS_PROP_C_W_E: i32 = 7;
pub const JS_CFUNC_generic: i32 = 0;
pub const JS_CFUNC_constructor: i32 = 2;
pub const JS_CFUNC_getter: i32 = 8;
pub const JS_CFUNC_setter: i32 = 9;

pub const JS_TAG_FIRST: i64 = -9;
pub const JS_TAG_STRING: i64 = -7;
pub const JS_TAG_STRING_ROPE: i64 = -6;
pub const JS_TAG_OBJECT: i64 = -1;
pub const JS_TAG_INT: i64 = 0;
pub const JS_TAG_BOOL: i64 = 1;
pub const JS_TAG_NULL: i64 = 2;
pub const JS_TAG_UNDEFINED: i64 = 3;
pub const JS_TAG_EXCEPTION: i64 = 6;
pub const JS_TAG_FLOAT64: i64 = 8;

pub fn jsIsString(v: JSValue): bool {
    return v.tag == JS_TAG_STRING || v.tag == JS_TAG_STRING_ROPE;
}

pub fn jsNull(): JSValue {
    return JSValue { u: JSValueUnion { uint64: 0 }, tag: JS_TAG_NULL };
}

pub fn jsUndefined(): JSValue {
    return JSValue { u: JSValueUnion { uint64: 0 }, tag: JS_TAG_UNDEFINED };
}

pub fn jsTrue(): JSValue {
    return JSValue { u: JSValueUnion { uint64: 1 }, tag: JS_TAG_BOOL };
}

pub fn jsFalse(): JSValue {
    return JSValue { u: JSValueUnion { uint64: 0 }, tag: JS_TAG_BOOL };
}

pub fn jsBool(b: bool): JSValue {
    return if (b) jsTrue() else jsFalse();
}

pub fn jsToBool(ctx: *JSContext, val: JSValue): bool {
    return JS_ToBool(ctx, val) > 0;
}

pub fn jsInt(n: i32): JSValue {
    return JSValue { u: JSValueUnion { uint64: @as(u32, @bitCast(n)) }, tag: JS_TAG_INT };
}

pub fn jsFloat(f: f64): JSValue {
    return JSValue { u: JSValueUnion { uint64: @as(u64, @bitCast(f)) }, tag: JS_TAG_FLOAT64 };
}

pub fn jsException(): JSValue {
    return JSValue { u: JSValueUnion { uint64: 0 }, tag: JS_TAG_EXCEPTION };
}

pub fn jsIsException(v: JSValue): bool {
    return v.tag == JS_TAG_EXCEPTION;
}

pub fn jsIsNull(v: JSValue): bool {
    return v.tag == JS_TAG_NULL;
}

pub fn jsIsUndefined(v: JSValue): bool {
    return v.tag == JS_TAG_UNDEFINED;
}

pub fn jsNewString(ctx: *const JSContext, s: []const u8): JSValue {
    return JS_NewStringLen(ctx, s.ptr, s.len);
}

pub fn jsNewStringUTF16(ctx: *const JSContext, s: []const u16): JSValue {
    if (s.len == 0) return jsNewString(ctx, "");
    return JS_NewStringUTF16(ctx, s.ptr, s.len);
}

pub fn jsToSlice(ctx: *const JSContext, val: JSValue): []const u8 {
    let len: usize = 0;
    const str_ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (str_ptr != null) {
        defer JS_FreeCString(ctx, str_ptr);
        // Cross-module owned slice returned to callers (caller manages lifetime)
        return unsafe { std.heap.c_allocator.dupe(u8, str_ptr.?[0..len]) } catch "";
    }
    return "";
}

pub fn jsJsonStringify(ctx: *JSContext, val: JSValue): []const u8 {
    const jval = JS_JSONStringify(ctx, val, jsUndefined(), jsUndefined());
    let len: usize = 0;
    const str_ptr = JS_ToCStringLen2(ctx, &len, jval, 0);
    if (str_ptr != null) {
        defer JS_FreeCString(ctx, str_ptr);
        // Cross-module owned slice returned to callers (caller manages lifetime)
        const dup = unsafe { std.heap.c_allocator.dupe(u8, str_ptr.?[0..len]) } catch "";
        JS_FreeValue(ctx, jval);
        return dup;
    }
    JS_FreeValue(ctx, jval);
    return "";
}

let g_class_id_lock: std.atomic.Value(u32) = std.atomic.Value(u32).init(0);
let g_next_class_id: u32 = 256;

/// Thread-safe global JSClassID allocator across concurrent JSRuntime instances.
pub fn JS_NewClassID(rt: *JSRuntime, pclass_id: *u32): u32 {
    * = rt;
    while (g_class_id_lock.cmpxchgWeak(0, 1, .acquire, .monotonic) != null) {
        std.atomic.spinLoopHint();
    }
    defer g_class_id_lock.store(0, .release);
    if (pclass_id.* == 0) {
        pclass_id.* = g_next_class_id;
        g_next_class_id += 1;
    }
    return pclass_id.*;
}

pub fn defineMethod(
    ctx: *JSContext,
    obj: JSValue,
    method_name: [*c]const u8,
    func: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
    length: i32,
) {
    const fn_val = JS_NewCFunction2(ctx, func, method_name, length, JS_CFUNC_generic, 0);
    * = JS_SetPropertyStr(ctx, obj, method_name, fn_val);
}

fn formatAccessorName(prop_name: [*c]const u8, prefix: []const u8, buf: []u8): [*c]const u8 {
    if (prop_name == null) return prop_name;
    const span = unsafe { std.mem.span(@as([*:0]const u8, @ptrCast(prop_name))) };
    if (span.len >= prefix.len && std.mem.eql(u8, span[0..prefix.len], prefix)) {
        return prop_name;
    }
    if (prefix.len + span.len + 1 <= buf.len) {
        std.mem.copyForwards(u8, buf[0..prefix.len], prefix);
        std.mem.copyForwards(u8, buf[prefix.len .. prefix.len + span.len], span);
        buf[prefix.len + span.len] = 0;
        return unsafe { @ptrCast(&buf[0]) };
    }
    return prop_name;
}

pub fn defineGetterSetter(
    ctx: *JSContext,
    obj: JSValue,
    prop_name: [*c]const u8,
    getter_fn: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue)?,
    setter_fn: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue)?,
) {
    const atom = JS_NewAtom(ctx, prop_name);
    defer JS_FreeAtom(ctx, atom);
    let getter_val = jsUndefined();
    if (g := getter_fn) {
        let gname_buf: [160]u8 = [0; 160];
        const gname = formatAccessorName(prop_name, "get ", gname_buf[0..]);
        getter_val = JS_NewCFunction2(ctx, g, gname, 0, JS_CFUNC_generic, 0);
    }
    let setter_val = jsUndefined();
    if (s := setter_fn) {
        let sname_buf: [160]u8 = [0; 160];
        const sname = formatAccessorName(prop_name, "set ", sname_buf[0..]);
        setter_val = JS_NewCFunction2(ctx, s, sname, 1, JS_CFUNC_generic, 0);
    }
    * = JS_DefinePropertyGetSet(ctx, obj, atom, getter_val, setter_val, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
}

pub struct UnhandledRejection {
    ctx: *JSContext,
    promise: JSValue,
    reason: JSValue,
}

pub struct ReductionState {
    reduction_limit: u32 = 100000,
    reduction_count: u32 = 0,
    interrupted: bool = false,
    unhandled_rejections: ManagedVec<UnhandledRejection> = ManagedVec<UnhandledRejection>.init(std.heap.c_allocator),
}

/// Reduction counter and timeout interrupt handler preventing infinite loops.
@c fn jsInterruptHandler(rt: *JSRuntime, opaque_ptr: *!?): i32 {
    * = rt;
    if (opaque_ptr == null) return 0;
    const state: *ReductionState = unsafe { @ptrCast(@alignCast(opaque_ptr.?)) };
    state.reduction_count += 1;
    if (state.reduction_limit > 0 && state.reduction_count >= state.reduction_limit) {
        state.interrupted = true;
        return 1; // Interrupt execution in QuickJS!
    }
    return 0;
}

@c fn jsHostPromiseRejectionTracker(
    ctx: *JSContext,
    promise: JSValue,
    reason: JSValue,
    is_handled: bool,
    opaque_ptr: *!?,
) {
    if (opaque_ptr == null) return;
    const state: *ReductionState = unsafe { @ptrCast(@alignCast(opaque_ptr.?)) };
    if (is_handled) {
        let i: usize = 0;
        while (i < state.unhandled_rejections.items.len) : (i += 1) {
            const entry = state.unhandled_rejections.items[i];
            if (entry.promise.tag == promise.tag && entry.promise.u.uint64 == promise.u.uint64) {
                JS_FreeValue(entry.ctx, entry.promise);
                JS_FreeValue(entry.ctx, entry.reason);
                * = state.unhandled_rejections.orderedRemove(i);
                return;
            }
        }
        return;
    }
    let i: usize = 0;
    while (i < state.unhandled_rejections.items.len) : (i += 1) {
        const entry = state.unhandled_rejections.items[i];
        if (entry.promise.tag == promise.tag && entry.promise.u.uint64 == promise.u.uint64) {
            return;
        }
    }
    const dup_p = JS_DupValue(ctx, promise);
    const dup_r = JS_DupValue(ctx, reason);
    state.unhandled_rejections.push(UnhandledRejection {
        ctx: ctx,
        promise: dup_p,
        reason: dup_r,
    }) catch {
        JS_FreeValue(ctx, dup_p);
        JS_FreeValue(ctx, dup_r);
    };
}

fn reportUnhandledRejection(ctx: *JSContext, reason: JSValue) {
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const fn_val = JS_GetPropertyStr(ctx, global_obj, "__capsurf_report_exception");
    defer JS_FreeValue(ctx, fn_val);
    if (JS_IsFunction(ctx, fn_val)) {
        let args: [1]JSValue = [reason];
        const res = JS_Call(ctx, fn_val, global_obj, 1, unsafe { @ptrCast(&args) });
        JS_FreeValue(ctx, res);
    }
}

/// Drain all pending QuickJS microtask jobs, extracting and freeing any job exception.
pub fn drainPendingJobs(raw_rt: *JSRuntime) {
    let pctx: (*JSContext)? = null;
    let limit: u32 = 100000;
    while (limit > 0) : (limit -= 1) {
        const rc = JS_ExecutePendingJob(raw_rt, &pctx);
        if (rc > 0) {
            continue;
        }
        if (rc < 0) {
            if (ectx := pctx) {
                const exc = JS_GetException(ectx);
                JS_FreeValue(ectx, exc);
            }
        }
        break;
    }
    const rt_opaque = JS_GetRuntimeOpaque(raw_rt);
    if (rt_opaque != null) {
        const state: *ReductionState = unsafe { @ptrCast(@alignCast(rt_opaque.?)) };
        while (state.unhandled_rejections.items.len > 0) {
            const entry = state.unhandled_rejections.orderedRemove(0);
            reportUnhandledRejection(entry.ctx, entry.reason);
            JS_FreeValue(entry.ctx, entry.promise);
            JS_FreeValue(entry.ctx, entry.reason);
        }
    }
}

pub enum TaskQueueKind {
    Front,
    Immediate,
    Timed,
}

pub struct ScheduledTask {
    id: u64 = 0,
    generation: u64 = 0,
    due_ms: i64 = 0,
    seq: u64 = 0,
    interval_ms: i64 = 0,
    is_interval: bool = false,
    nesting_level: u32 = 0,
    blocks_done: bool = true,
    cb: JSValue = JSValue { u: JSValueUnion { uint64: 0 }, tag: JS_TAG_UNDEFINED },

    fn deinitValues(*_, raw_ctx: *JSContext) {
        if (!jsIsUndefined(_.cb) && !jsIsNull(_.cb)) {
            JS_FreeValue(raw_ctx, _.cb);
        }
        _.cb = JSValue { u: JSValueUnion { uint64: 0 }, tag: JS_TAG_UNDEFINED };
    }
}

pub struct TaskScheduler {
    front: ManagedVec<ScheduledTask> = ManagedVec<ScheduledTask>.init(std.heap.c_allocator),
    immediate: ManagedVec<ScheduledTask> = ManagedVec<ScheduledTask>.init(std.heap.c_allocator),
    timed: ManagedVec<ScheduledTask> = ManagedVec<ScheduledTask>.init(std.heap.c_allocator),
    generation: u64 = 1,
    next_id: u64 = 1,
    next_seq: u64 = 1,
    current_nesting: u32 = 0,
    running_task_id: u64 = 0,
    running_task_cancelled: bool = false,

    fn advanceGeneration(*_): u64 {
        _.generation += 1;
        return _.generation;
    }

    fn deinitQueue(*_, queue: *ManagedVec<ScheduledTask>, raw_ctx: *JSContext) {
        let i: usize = 0;
        while (i < queue.items.len) : (i += 1) {
            queue.items[i].deinitValues(raw_ctx);
        }
        queue.deinit();
    }

    fn deinitValues(*_, raw_ctx: *JSContext) {
        _.deinitQueue(&_.front, raw_ctx);
        _.deinitQueue(&_.immediate, raw_ctx);
        _.deinitQueue(&_.timed, raw_ctx);
    }

    fn schedule(
        *_,
        raw_ctx: *JSContext,
        kind: TaskQueueKind,
        cb: JSValue,
        delay_ms: i64,
        now_ms: i64,
        is_interval: bool,
    ): u64 {
        const nesting = _.current_nesting + 1;
        let clamped_delay = if (delay_ms < 0) @as(i64, 0) else delay_ms;
        if (nesting > 5 && clamped_delay < 4) {
            clamped_delay = 4;
        }
        const blocks_done = nesting <= 10;
        const effective_kind = if (clamped_delay > 0 || is_interval) TaskQueueKind.Timed else kind;

        const id = _.next_id;
        _.next_id += 1;
        const seq = _.next_seq;
        _.next_seq += 1;

        const task = ScheduledTask {
            id: id,
            generation: _.generation,
            due_ms: now_ms + clamped_delay,
            seq: seq,
            interval_ms: clamped_delay,
            is_interval: is_interval,
            nesting_level: nesting,
            blocks_done: blocks_done,
            cb: JS_DupValue(raw_ctx, cb),
        };

        switch (effective_kind) {
            .Front => {
                _.front.push(task) catch {
                    JS_FreeValue(raw_ctx, task.cb);
                    return 0;
                };
            },
            .Immediate => {
                _.immediate.push(task) catch {
                    JS_FreeValue(raw_ctx, task.cb);
                    return 0;
                };
            },
            .Timed => {
                _.timed.push(task) catch {
                    JS_FreeValue(raw_ctx, task.cb);
                    return 0;
                };
            },
        }
        return id;
    }

    fn cancelFromQueue(*_, queue: *ManagedVec<ScheduledTask>, raw_ctx: *JSContext, id: u64): bool {
        let i: usize = 0;
        while (i < queue.items.len) : (i += 1) {
            if (queue.items[i].id == id) {
                if (removed := queue.orderedRemove(i)) {
                    let r = removed;
                    r.deinitValues(raw_ctx);
                }
                return true;
            }
        }
        return false;
    }

    fn cancel(*_, raw_ctx: *JSContext, id: u64): bool {
        if (id == 0) return false;
        if (_.running_task_id == id) {
            _.running_task_cancelled = true;
            return true;
        }
        if (_.cancelFromQueue(&_.front, raw_ctx, id)) return true;
        if (_.cancelFromQueue(&_.immediate, raw_ctx, id)) return true;
        if (_.cancelFromQueue(&_.timed, raw_ctx, id)) return true;
        return false;
    }

    fn popFifoReady(*_, queue: *ManagedVec<ScheduledTask>, raw_ctx: *JSContext): ScheduledTask? {
        while (queue.items.len > 0) {
            if (task := queue.orderedRemove(0)) {
                if (task.generation != _.generation) {
                    let t = task;
                    t.deinitValues(raw_ctx);
                    continue;
                }
                return task;
            }
            break;
        }
        return null;
    }

    fn popNextReady(*_, raw_ctx: *JSContext, now_ms: i64): ScheduledTask? {
        if (t := _.popFifoReady(&_.front, raw_ctx)) return t;
        if (t := _.popFifoReady(&_.immediate, raw_ctx)) return t;

        // Purge stale generations in timed queue and find earliest due task.
        let i: usize = 0;
        let best_idx: usize = 0;
        let found = false;
        while (i < _.timed.items.len) {
            if (_.timed.items[i].generation != _.generation) {
                if (stale := _.timed.orderedRemove(i)) {
                    let s = stale;
                    s.deinitValues(raw_ctx);
                }
                continue;
            }
            const item = _.timed.items[i];
            if (item.due_ms <= now_ms) {
                if (!found) {
                    best_idx = i;
                    found = true;
                } else {
                    const best = _.timed.items[best_idx];
                    if (item.due_ms < best.due_ms || (item.due_ms == best.due_ms && item.seq < best.seq)) {
                        best_idx = i;
                    }
                }
            }
            i += 1;
        }
        if (found) {
            return _.timed.orderedRemove(best_idx);
        }
        return null;
    }

    fn stepScheduler(*_, raw_ctx: *JSContext, now_ms: i64): bool {
        const task_opt = _.popNextReady(raw_ctx, now_ms);
        if (task := task_opt) {
            const prev_nesting = _.current_nesting;
            const prev_running_id = _.running_task_id;
            const prev_cancelled = _.running_task_cancelled;

            _.current_nesting = task.nesting_level;
            _.running_task_id = task.id;
            _.running_task_cancelled = false;

            let dummy_args: [1]JSValue = [jsUndefined()];
            const res = JS_Call(raw_ctx, task.cb, jsUndefined(), 0, unsafe { @ptrCast(&dummy_args) });
            if (jsIsException(res)) {
                const exc = JS_GetException(raw_ctx);
                JS_FreeValue(raw_ctx, exc);
            }
            JS_FreeValue(raw_ctx, res);

            const was_cancelled = _.running_task_cancelled;
            _.current_nesting = prev_nesting;
            _.running_task_id = prev_running_id;
            _.running_task_cancelled = prev_cancelled;

            if (task.is_interval && !was_cancelled && task.generation == _.generation) {
                const seq = _.next_seq;
                _.next_seq += 1;
                const next_task = ScheduledTask {
                    id: task.id,
                    generation: task.generation,
                    due_ms: now_ms + task.interval_ms,
                    seq: seq,
                    interval_ms: task.interval_ms,
                    is_interval: true,
                    nesting_level: task.nesting_level,
                    blocks_done: task.blocks_done,
                    cb: task.cb,
                };
                _.timed.push(next_task) catch {
                    JS_FreeValue(raw_ctx, task.cb);
                };
            } else {
                JS_FreeValue(raw_ctx, task.cb);
            }

            // 1 Macrotask -> drainJobs() Microtask Checkpoint
            drainPendingJobs(JS_GetRuntime(raw_ctx));
            return true;
        }
        return false;
    }
}

pub struct JsRuntime {
    raw_rt: *JSRuntime,
    state: *ReductionState,

    static fn init(mem_limit_bytes: usize, reduction_slice: u32): JsRuntime! {
        const rt = JS_NewRuntime() orelse return error.RuntimeInitFailed;
        if (mem_limit_bytes > 0) {
            JS_SetMemoryLimit(rt, mem_limit_bytes);
        }
        JS_SetMaxStackSize(rt, 1024 * 1024); // 1MB JS stack cap (resetReductions calls JS_UpdateStackTop)
        // QuickJS opaque ReductionState is heap-allocated and destroyed in JsRuntime.deinit
        let st = unsafe { std.heap.c_allocator.create(ReductionState) } catch return error.ReductionStateAllocFailed;
        st.* = ReductionState {
            reduction_limit: reduction_slice,
            reduction_count: 0,
            interrupted: false,
        };
        unsafe {
            JS_SetRuntimeOpaque(rt, @ptrCast(st));
            JS_SetInterruptHandler(rt, jsInterruptHandler, @ptrCast(st));
            JS_SetHostPromiseRejectionTracker(rt, jsHostPromiseRejectionTracker, @ptrCast(st));
        }
        return JsRuntime {
            raw_rt: rt,
            state: st,
        };
    }

    fn deinit(*_) {
        JS_SetHostPromiseRejectionTracker(_.raw_rt, null, null);
        JS_SetInterruptHandler(_.raw_rt, null, null);
        JS_SetRuntimeOpaque(_.raw_rt, null);
        let i: usize = 0;
        while (i < _.state.unhandled_rejections.items.len) : (i += 1) {
            const entry = _.state.unhandled_rejections.items[i];
            JS_FreeValue(entry.ctx, entry.promise);
            JS_FreeValue(entry.ctx, entry.reason);
        }
        _.state.unhandled_rejections.deinit();
        JS_FreeRuntime(_.raw_rt);
        // QuickJS opaque ReductionState cleanup after runtime teardown
        unsafe { std.heap.c_allocator.destroy(_.state); }
    }

    fn runGC() {
        JS_RunGC(_.raw_rt);
    }

    fn isInterrupted(): bool {
        return _.state.interrupted;
    }

    fn setCanBlock(*_, can_block: bool) {
        JS_SetCanBlock(_.raw_rt, can_block);
    }

    fn resetReductions(*_) {
        JS_UpdateStackTop(_.raw_rt);
        _.state.reduction_count = 0;
        _.state.interrupted = false;
    }

    fn setModuleLoader(
        *_,
        loader: (@c fn(ctx: *JSContext, module_name: [*c]const u8, opaque_ptr: *!?): (*JSModuleDef)?),
        opaque_ptr: *!?,
    ) {
        JS_SetModuleLoaderFunc(_.raw_rt, null, loader, opaque_ptr);
    }

    fn createContext(*_): JsContext! {
        const ctx = JS_NewContext(_.raw_rt) orelse return error.ContextInitFailed;
        return JsContext {
            raw_ctx: ctx,
            runtime: _,
        };
    }
}

pub struct JsContext {
    raw_ctx: *JSContext,
    runtime: *JsRuntime,

    fn deinit(*_) {
        JS_FreeContext(_.raw_ctx);
    }

    fn runGC() {
        JS_RunGC(_.runtime.raw_rt);
    }

    fn getGlobal(): JSValue {
        return JS_GetGlobalObject(_.raw_ctx);
    }

    fn eval(code: []const u8): JSValue {
        return _.evalWithFilename(code, "<eval>");
    }

    fn evalWithFilename(code: []const u8, filename: [*c]const u8): JSValue {
        _.runtime.resetReductions();
        let buf: [4096]u8 = [0; 4096];
        if (code.len + 1 <= buf.len) {
            @memcpy(buf[0..code.len], code);
            buf[code.len] = 0;
            return JS_Eval(_.raw_ctx, buf[0..code.len].ptr, code.len, filename, 0);
        }
        let zbuf = OwnedBytes.init(std.heap.c_allocator);
        zbuf.appendSlice(code) catch return JS_Eval(_.raw_ctx, code.ptr, code.len, filename, 0);
        zbuf.appendByte(0) catch return JS_Eval(_.raw_ctx, code.ptr, code.len, filename, 0);
        return JS_Eval(_.raw_ctx, zbuf.asSlice()[0..code.len].ptr, code.len, filename, 0);
    }

    fn compileModule(*_, code: []const u8, module_name: [*c]const u8): (*JSModuleDef)? {
        _.runtime.resetReductions();
        let stack_buf: [4096]u8 = [0; 4096];
        let heap_buf = OwnedBytes.init(std.heap.c_allocator);
        let code_ptr = code.ptr;
        if (code.len + 1 <= stack_buf.len) {
            @memcpy(stack_buf[0..code.len], code);
            stack_buf[code.len] = 0;
            code_ptr = stack_buf[0..code.len].ptr;
        } else {
            heap_buf.appendSlice(code) catch return null;
            heap_buf.appendByte(0) catch return null;
            code_ptr = heap_buf.asSlice()[0..code.len].ptr;
        }
        const val = JS_Eval(_.raw_ctx, code_ptr, code.len, module_name, 33);
        if (jsIsException(val)) {
            return null;
        }
        const ptr_val = @as(usize, @intCast(val.u.uint64));
        const m: *JSModuleDef = unsafe { @ptrFromInt(ptr_val) };
        JS_FreeValue(_.raw_ctx, val);
        return m;
    }

    fn getException(): JSValue {
        return JS_GetException(_.raw_ctx);
    }

    fn toCString(val: JSValue): []const u8 {
        return jsToSlice(_.raw_ctx, val);
    }

    fn toInt32(val: JSValue): i32! {
        let res: i32 = 0;
        if (JS_ToInt32(_.raw_ctx, &res, val) < 0) return error.JsConversionError;
        return res;
    }

    fn toInt64(val: JSValue): i64! {
        let res: i64 = 0;
        if (JS_ToInt64(_.raw_ctx, &res, val) < 0) return error.JsConversionError;
        return res;
    }

    fn newString(s: []const u8): JSValue {
        return JS_NewStringLen(_.raw_ctx, s.ptr, s.len);
    }

    fn newArray(): JSValue {
        return JS_NewArray(_.raw_ctx);
    }

    fn freeValue(val: JSValue) {
        JS_FreeValue(_.raw_ctx, val);
    }

    fn dupValue(val: JSValue): JSValue {
        return JS_DupValue(_.raw_ctx, val);
    }

    fn executePendingJobs(*_): i32 {
        let pctx: (*JSContext)? = null;
        return JS_ExecutePendingJob(_.runtime.raw_rt, &pctx);
    }

    fn drainJobs(*_) {
        drainPendingJobs(_.runtime.raw_rt);
    }

    fn isPromise(val: JSValue): bool {
        * = _.raw_ctx;
        return JS_IsPromise(val);
    }

    fn promiseState(val: JSValue): i32 {
        return JS_PromiseState(_.raw_ctx, val);
    }

    fn promiseResult(val: JSValue): JSValue {
        return JS_PromiseResult(_.raw_ctx, val);
    }

    fn jsonStringify(val: JSValue): []const u8 {
        return jsJsonStringify(_.raw_ctx, val);
    }

    fn setPropertyStr(name: []const u8, val: JSValue) {
        let name_buf: [128]u8 = [0; 128];
        const to_copy = @min(name.len, name_buf.len - 1);
        @memcpy(name_buf[0..to_copy], name[0..to_copy]);
        name_buf[to_copy] = 0;
        unsafe { * = JS_SetPropertyStr(_.raw_ctx, _.getGlobal(), @ptrCast(&name_buf), JS_DupValue(_.raw_ctx, val)); }
    }

    fn isArray(val: JSValue): bool {
        return JS_IsArray(val);
    }

    fn isFunction(val: JSValue): bool {
        return JS_IsFunction(_.raw_ctx, val);
    }
}
