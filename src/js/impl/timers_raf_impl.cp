// src/js/impl/timers_raf_impl.cp
// Native CP implementation for Timers (setTimeout, clearTimeout, setInterval, clearInterval,
// queueMicrotask, __capsurf_pump_timers, __capsurf_enqueue_message_task)
// and AnimationFrame scheduler (requestAnimationFrame, cancelAnimationFrame,
// __capsurf_pump_raf, __capsurf_has_pending_raf, __capsurf_set_raf_driver).

import { ManagedVec, ManagedAutoMap } from "cap:col";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_GetGlobalObject,
    JS_GetRuntime,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_NewArray,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_Call,
    JS_CallConstructor,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_ToFloat64,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_NewAtom,
    JS_FreeAtom,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_IsArray,
    JS_IsFunction,
    JS_GetException,
    JS_Throw,
    JS_PROP_C_W_E,
    jsInt,
    jsFloat,
    jsBool,
    jsToBool,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
} from "../qjs_engine.cp";
import {
    webidlThrowTypeError,
    webidlDefineMethod,
} from "../webidl_runtime.cp";
import { getHostMilliTimestamp } from "../../eval/host_clock.cp";
import { flushIntersectionObserversForCtx } from "./observer_impl.cp";
import { ttRequireScript } from "./trusted_types_impl.cp";

@c {
    "quickjs.h",
    fn JS_EnqueueJob(
        ctx: *JSContext,
        job_func: (@c fn(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue),
        argc: i32,
        argv: [*]const JSValue!,
    ): i32;
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
}

pub let g_timers_raf_state_class_id: u32 = 0;

const FIRST_PAGE_TIMER_ID: i32 = 1000000000;
const MAX_PAGE_TIMER_ID: i32 = 2147483647;
const STATE_PROP_NAME: cstring = "__capsurf_timers_raf_state";

struct TimerTask {
    id: i32,
    order: u64,
    cb: JSValue,
    args: ManagedVec<JSValue>,
    delay: f64,
    due: f64,
    is_interval: bool,
    nesting_level: i32,
    is_iso: bool,
}

struct RafEntry {
    id: i32,
    cb: JSValue,
    cancelled: bool,
    is_iso: bool,
}

struct TimerRafState {
    timer_id_counter: i32,
    timer_order_counter: u64,
    active_timers: ManagedAutoMap<i32, u8>,
    active_intervals: ManagedAutoMap<i32, u8>,
    task_queue: ManagedVec<TimerTask>,
    message_task_queue: ManagedVec<JSValue>,
    is_draining_tasks: bool,
    is_executing_task: bool,
    microtask_drain_budget: i32,
    message_turn_counter: u32,
    raf_queue: ManagedVec<*RafEntry!>,
    raf_entries: ManagedAutoMap<i32, *RafEntry!>,
    raf_next_id: i32,
    raf_fallback_timer_id: i32,
    raf_driver_active: bool,
    raf_driver_interval_ms: f64,
    raf_driver_deadline_ms: f64,
    last_raf_end_ms: f64,
    raf_fallback_fn: JSValue,
    raf_wait_fn: JSValue,
}

fn nowMs(): f64 {
    return @as(f64, @floatFromInt(getHostMilliTimestamp()));
}

fn freeTimerTaskRT(rt: *JSRuntime, task: *TimerTask) {
    JS_FreeValueRT(rt, task.cb);
    for (arg of task.args.items) {
        JS_FreeValueRT(rt, arg);
    }
    task.args.deinit();
}

fn freeTimerTask(ctx: *JSContext, task: *TimerTask) {
    JS_FreeValue(ctx, task.cb);
    for (arg of task.args.items) {
        JS_FreeValue(ctx, arg);
    }
    task.args.deinit();
}

fn freeRafEntryRT(rt: *JSRuntime, entry: *RafEntry!) {
    JS_FreeValueRT(rt, entry.cb);
    // RafEntry allocated via c_allocator for stable pointer identity across queues/maps.
    unsafe { std.heap.c_allocator.destroy(entry); }
}

@c fn qjs_timers_raf_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_timers_raf_state_class_id)) {
        const state = unsafe { @as(*TimerRafState, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        let ti: usize = 0;
        while (ti < state.task_queue.items.len) : (ti += 1) {
            freeTimerTaskRT(rt, &state.task_queue.items[ti]);
        }
        state.task_queue.deinit();
        for (mt of state.message_task_queue.items) {
            JS_FreeValueRT(rt, mt);
        }
        state.message_task_queue.deinit();
        state.active_timers.deinit();
        state.active_intervals.deinit();

        for (ent of state.raf_queue.items) {
            freeRafEntryRT(rt, ent);
        }
        state.raf_queue.deinit();
        state.raf_entries.deinit();
        JS_FreeValueRT(rt, state.raf_fallback_fn);
        JS_FreeValueRT(rt, state.raf_wait_fn);
        // QuickJS opaque state freed by GC finalizer.
        unsafe { alloc.destroy(state); }
    }
}

@c fn qjs_timers_raf_state_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_timers_raf_state_class_id)) {
        const state = unsafe { @as(*TimerRafState, @ptrCast(ptr)) };
        for (t of state.task_queue.items) {
            JS_MarkValue(rt, t.cb, mark_func);
            for (arg of t.args.items) {
                JS_MarkValue(rt, arg, mark_func);
            }
        }
        for (mt of state.message_task_queue.items) {
            JS_MarkValue(rt, mt, mark_func);
        }
        for (ent of state.raf_queue.items) {
            JS_MarkValue(rt, ent.cb, mark_func);
        }
        JS_MarkValue(rt, state.raf_fallback_fn, mark_func);
        JS_MarkValue(rt, state.raf_wait_fn, mark_func);
    }
}

fn getState(ctx: *JSContext): (*TimerRafState!)? {
    if (g_timers_raf_state_class_id == 0) return null;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const holder = JS_GetPropertyStr(ctx, global, STATE_PROP_NAME.ptr);
    defer JS_FreeValue(ctx, holder);
    if (jsIsUndefined(holder) || jsIsNull(holder) || jsIsException(holder)) return null;
    if (ptr := JS_GetOpaque(holder, g_timers_raf_state_class_id)) {
        return unsafe { @as(*TimerRafState!, @ptrCast(ptr)) };
    }
    return null;
}

fn isSameJsValue(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    if (a.tag == JS_TAG_OBJECT) {
        return unsafe { a.u.uint64 == b.u.uint64 && a.tag == b.tag };
    }
    return false;
}

fn checkGlobalThis(ctx: *JSContext, this_val: JSValue): bool {
    if (jsIsUndefined(this_val) || jsIsNull(this_val)) return true;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (isSameJsValue(this_val, global)) return true;

    const gt_val = JS_GetPropertyStr(ctx, global, "globalThis");
    defer JS_FreeValue(ctx, gt_val);
    if (gt_val.tag == JS_TAG_OBJECT && isSameJsValue(this_val, gt_val)) return true;

    const win_val = JS_GetPropertyStr(ctx, global, "window");
    defer JS_FreeValue(ctx, win_val);
    if (win_val.tag == JS_TAG_OBJECT && isSameJsValue(this_val, win_val)) return true;

    return false;
}

fn getGlobalBoolProp(ctx: *JSContext, global: JSValue, prop: [*:0]const u8): bool {
    const v = JS_GetPropertyStr(ctx, global, prop);
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v) || jsIsException(v)) return false;
    return jsToBool(ctx, v);
}

fn getGlobalI32Prop(ctx: *JSContext, global: JSValue, prop: [*:0]const u8): i32 {
    const v = JS_GetPropertyStr(ctx, global, prop);
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v) || jsIsException(v)) return 0;
    let out: f64 = 0.0;
    if (JS_ToFloat64(ctx, &out, v) < 0) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return 0;
    }
    if (!std.math.isFinite(out)) return 0;
    return @intFromFloat(@trunc(out));
}

fn setGlobalBoolProp(ctx: *JSContext, global: JSValue, prop: [*:0]const u8, val: bool) {
    * = JS_SetPropertyStr(ctx, global, prop, jsBool(val));
}

fn setGlobalI32Prop(ctx: *JSContext, global: JSValue, prop: [*:0]const u8, val: i32) {
    * = JS_SetPropertyStr(ctx, global, prop, jsInt(val));
}

fn reportTimerException(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    defer JS_FreeValue(ctx, exc);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const rep = JS_GetPropertyStr(ctx, global, "__capsurf_report_exception");
    defer JS_FreeValue(ctx, rep);
    if (JS_IsFunction(ctx, rep)) {
        let args: [1]JSValue = [exc];
        const res = unsafe { JS_Call(ctx, rep, global, 1, @ptrCast(&args)) };
        if (jsIsException(res)) {
            const exc2 = JS_GetException(ctx);
            JS_FreeValue(ctx, exc2);
        } else {
            JS_FreeValue(ctx, res);
        }
        return;
    }

    const cons = JS_GetPropertyStr(ctx, global, "console");
    defer JS_FreeValue(ctx, cons);
    if (cons.tag == JS_TAG_OBJECT) {
        const err_fn = JS_GetPropertyStr(ctx, cons, "error");
        defer JS_FreeValue(ctx, err_fn);
        if (JS_IsFunction(ctx, err_fn)) {
            let args: [1]JSValue = [exc];
            const res = unsafe { JS_Call(ctx, err_fn, cons, 1, @ptrCast(&args)) };
            if (jsIsException(res)) {
                const exc2 = JS_GetException(ctx);
                JS_FreeValue(ctx, exc2);
            } else {
                JS_FreeValue(ctx, res);
            }
        }
    }
}

fn invokeTimerCallback(ctx: *JSContext, global: JSValue, task: *const TimerTask) {
    if (JS_IsFunction(ctx, task.cb)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const argv_ptr: [*]const JSValue! = if (task.args.items.len > 0) task.args.items.ptr else unsafe { @ptrCast(&dummy) };
        const res = JS_Call(ctx, task.cb, global, @intCast(task.args.items.len), argv_ptr);
        if (jsIsException(res)) {
            reportTimerException(ctx);
        } else {
            JS_FreeValue(ctx, res);
        }
        return;
    }
    if (task.cb.tag == JS_TAG_STRING) {
        let fn_ctor = JS_GetPropertyStr(ctx, global, "__capsurf_orig_Function");
        if (!JS_IsFunction(ctx, fn_ctor)) {
            JS_FreeValue(ctx, fn_ctor);
            fn_ctor = JS_GetPropertyStr(ctx, global, "Function");
        }
        defer JS_FreeValue(ctx, fn_ctor);
        if (!JS_IsFunction(ctx, fn_ctor)) return;
        let ctor_args: [1]JSValue = [task.cb];
        const compiled = unsafe { JS_CallConstructor(ctx, fn_ctor, 1, @ptrCast(&ctor_args)) };
        if (jsIsException(compiled)) {
            reportTimerException(ctx);
            return;
        }
        defer JS_FreeValue(ctx, compiled);
        let dummy: [1]JSValue = [jsUndefined()];
        const res = unsafe { JS_Call(ctx, compiled, global, 0, @ptrCast(&dummy)) };
        if (jsIsException(res)) {
            reportTimerException(ctx);
        } else {
            JS_FreeValue(ctx, res);
        }
    }
}

fn nextTimerId(state: *TimerRafState): i32 {
    while (state.active_timers.contains(state.timer_id_counter)) {
        if (state.timer_id_counter >= MAX_PAGE_TIMER_ID) {
            state.timer_id_counter = FIRST_PAGE_TIMER_ID;
        } else {
            state.timer_id_counter += 1;
        }
    }
    const id = state.timer_id_counter;
    if (state.timer_id_counter >= MAX_PAGE_TIMER_ID) {
        state.timer_id_counter = FIRST_PAGE_TIMER_ID;
    } else {
        state.timer_id_counter += 1;
    }
    return id;
}

fn insertTimerTask(state: *TimerRafState, item: TimerTask) {
    let low: usize = 0;
    let high: usize = state.task_queue.items.len;
    while (low < high) {
        const mid = low + ((high - low) / 2);
        const other = &state.task_queue.items[mid];
        if (item.due < other.due || (item.due == other.due && item.order < other.order)) {
            high = mid;
        } else {
            low = mid + 1;
        }
    }
    state.task_queue.insert(low, item) catch {};
}

fn pruneInactiveFrontTimers(ctx: *JSContext, state: *TimerRafState) {
    while (state.task_queue.items.len > 0) {
        const front_id = state.task_queue.items[0].id;
        if (state.active_timers.contains(front_id)) break;
        let removed = state.task_queue.orderedRemove(0).?;
        freeTimerTask(ctx, &removed);
    }
}

fn isDocumentBlockedForDrain(ctx: *JSContext): bool {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc = JS_GetPropertyStr(ctx, global, "document");
    defer JS_FreeValue(ctx, doc);
    if (doc.tag != JS_TAG_OBJECT) return false;

    const cur_script = JS_GetPropertyStr(ctx, doc, "_currentScript");
    defer JS_FreeValue(ctx, cur_script);
    if (jsToBool(ctx, cur_script)) return true;

    const ready_state = JS_GetPropertyStr(ctx, doc, "_readyState");
    defer JS_FreeValue(ctx, ready_state);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, ready_state, 0);
    if (ptr == null) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return true;
    }
    defer JS_FreeCString(ctx, ptr);
    const rs_slice = unsafe { ptr.?[0..len] };
    return !std.mem.eql(u8, rs_slice, "complete");
}

@c fn qjs_drain_hop_job(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue {
    let remaining_hops: i32 = 0;
    if (argc >= 1) {
        let hops_f: f64 = 0.0;
        if (JS_ToFloat64(ctx, &hops_f, unsafe { argv[0] }) == 0 && std.math.isFinite(hops_f)) {
            remaining_hops = @intFromFloat(hops_f);
        }
    }
    if (remaining_hops > 0) {
        let next_arg: [1]JSValue = [jsInt(remaining_hops - 1)];
        * = unsafe { JS_EnqueueJob(ctx, qjs_drain_hop_job, 1, @ptrCast(&next_arg)) };
        return jsUndefined();
    }
    drainOneTask(ctx);
    return jsUndefined();
}

fn scheduleTaskDrain(ctx: *JSContext, state: *TimerRafState, from_drain: bool) {
    if (state.is_executing_task) return;
    if (isDocumentBlockedForDrain(ctx)) return;
    if (!from_drain) {
        state.microtask_drain_budget = 0;
    } else if (state.microtask_drain_budget >= 32) {
        return;
    }
    if (state.is_draining_tasks) return;
    if (state.message_task_queue.items.len > 0) {
        state.is_draining_tasks = true;
        // Match task_queue hop count so Promise .then() chains settle before the next MessagePort task.
        let hop_arg: [1]JSValue = [jsInt(8)];
        * = unsafe { JS_EnqueueJob(ctx, qjs_drain_hop_job, 1, @ptrCast(&hop_arg)) };
        return;
    }
    pruneInactiveFrontTimers(ctx, state);
    if (state.task_queue.items.len == 0) return;
    if (state.task_queue.items[0].due <= nowMs()) {
        state.is_draining_tasks = true;
        let hop_arg: [1]JSValue = [jsInt(8)];
        * = unsafe { JS_EnqueueJob(ctx, qjs_drain_hop_job, 1, @ptrCast(&hop_arg)) };
    }
}

fn drainOneTask(ctx: *JSContext) {
    const state = getState(ctx) ?? return;
    state.is_draining_tasks = false;
    state.microtask_drain_budget += 1;
    pruneInactiveFrontTimers(ctx, state);
    const now = nowMs();
    const has_due_timer = state.task_queue.items.len > 0 && state.task_queue.items[0].due <= now;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    if (state.message_task_queue.items.len > 0) {
        let run_msg = !has_due_timer;
        if (!run_msg) {
            const turn = state.message_turn_counter;
            state.message_turn_counter += 1;
            if ((turn & 3) != 3) run_msg = true;
        }
        if (run_msg) {
            const msg_task = state.message_task_queue.orderedRemove(0).?;
            defer JS_FreeValue(ctx, msg_task);
            state.is_executing_task = true;
            let dummy: [1]JSValue = [jsUndefined()];
            const res = unsafe { JS_Call(ctx, msg_task, jsUndefined(), 0, @ptrCast(&dummy)) };
            if (jsIsException(res)) {
                reportTimerException(ctx);
            } else {
                JS_FreeValue(ctx, res);
            }
            state.is_executing_task = false;
            scheduleTaskDrain(ctx, state, true);
            return;
        }
    }

    if (state.task_queue.items.len == 0) return;
    if (state.task_queue.items[0].due > now) return;

    let item = state.task_queue.orderedRemove(0).?;
    if (!item.is_interval) {
        * = state.active_timers.remove(item.id);
    }

    state.is_executing_task = true;
    invokeTimerCallback(ctx, global, &item);
    state.is_executing_task = false;

    if (item.is_interval && state.active_timers.contains(item.id)) {
        item.due = nowMs() + item.delay;
        item.order = state.timer_order_counter;
        state.timer_order_counter += 1;
        insertTimerTask(state, item);
    } else {
        freeTimerTask(ctx, &item);
    }

    pruneInactiveFrontTimers(ctx, state);
    scheduleTaskDrain(ctx, state, true);
}

fn withWorkerPump(ctx: *JSContext, global: JSValue, page_delay: i32): i32 {
    let wd: i32 = -1;
    const wp = JS_GetPropertyStr(ctx, global, "__capsurf_worker_pump");
    defer JS_FreeValue(ctx, wp);
    if (JS_IsFunction(ctx, wp)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const res = unsafe { JS_Call(ctx, wp, global, 0, @ptrCast(&dummy)) };
        if (jsIsException(res)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        } else {
            let wd_f: f64 = -1.0;
            if (JS_ToFloat64(ctx, &wd_f, res) == 0 && std.math.isFinite(wd_f)) {
                wd = @intFromFloat(@trunc(wd_f));
            }
            JS_FreeValue(ctx, res);
        }
    }
    if (wd >= 0 && (page_delay < 0 || wd < page_delay)) return wd;
    return page_delay;
}

@c fn qjs_pump_timers(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const state = getState(ctx) ?? return jsInt(withWorkerPump(ctx, global, -1));

    let pumped: i32 = 0;
    const batch_now = nowMs();
    while (pumped < 32) {
        pruneInactiveFrontTimers(ctx, state);
        const has_due = state.task_queue.items.len > 0 && state.task_queue.items[0].due <= batch_now;
        if (state.message_task_queue.items.len > 0) {
            let run_msg = !has_due;
            if (!run_msg) {
                const turn = state.message_turn_counter;
                state.message_turn_counter += 1;
                if ((turn & 3) != 3) run_msg = true;
            }
            if (run_msg) {
                const msg_task = state.message_task_queue.orderedRemove(0).?;
                defer JS_FreeValue(ctx, msg_task);
                pumped += 1;
                let dummy: [1]JSValue = [jsUndefined()];
                const res = unsafe { JS_Call(ctx, msg_task, jsUndefined(), 0, @ptrCast(&dummy)) };
                if (jsIsException(res)) {
                    reportTimerException(ctx);
                } else {
                    JS_FreeValue(ctx, res);
                }
                return jsInt(withWorkerPump(ctx, global, 0));
            }
        }

        pruneInactiveFrontTimers(ctx, state);
        if (state.task_queue.items.len == 0) {
            return jsInt(withWorkerPump(ctx, global, if (pumped > 0) @as(i32, 0) else @as(i32, -1)));
        }

        if (state.task_queue.items[0].due > batch_now) {
            if (pumped > 0) return jsInt(withWorkerPump(ctx, global, 0));
            const rem_f = state.task_queue.items[0].due - batch_now;
            const rem_i: i32 = if (rem_f > 0.0) @intFromFloat(@trunc(rem_f)) else 0;
            return jsInt(withWorkerPump(ctx, global, rem_i));
        }

        let item = state.task_queue.orderedRemove(0).?;
        if (!item.is_interval) {
            * = state.active_timers.remove(item.id);
        }
        pumped += 1;

        const prev_nesting = getGlobalI32Prop(ctx, global, "__capsurf_timer_nesting");
        setGlobalI32Prop(ctx, global, "__capsurf_timer_nesting", item.nesting_level + 1);
        const prev_iso = getGlobalBoolProp(ctx, global, "__capsurf_in_isolated");
        let restored_node = false;
        if (item.is_iso) {
            setGlobalBoolProp(ctx, global, "__capsurf_in_isolated", true);
            const cur_node = JS_GetPropertyStr(ctx, global, "Node");
            const orig_node = JS_GetPropertyStr(ctx, global, "__capsurf_orig_Node");
            if (jsIsUndefined(cur_node) && !jsIsUndefined(orig_node)) {
                * = JS_SetPropertyStr(ctx, global, "Node", JS_DupValue(ctx, orig_node));
                restored_node = true;
            }
            JS_FreeValue(ctx, cur_node);
            JS_FreeValue(ctx, orig_node);
        }

        invokeTimerCallback(ctx, global, &item);

        if (restored_node) {
            const node_atom = JS_NewAtom(ctx, "Node");
            * = JS_DeleteProperty(ctx, global, node_atom, 0);
            JS_FreeAtom(ctx, node_atom);
        }
        if (item.is_iso) {
            setGlobalBoolProp(ctx, global, "__capsurf_in_isolated", prev_iso);
            setGlobalBoolProp(ctx, global, "__capsurf_iso_jobs_pending", true);
        }
        setGlobalI32Prop(ctx, global, "__capsurf_timer_nesting", prev_nesting);

        if (item.is_interval && state.active_timers.contains(item.id)) {
            item.nesting_level += 1;
            const next_delay = if (item.nesting_level > 5 && item.delay < 4.0) 4.0 else item.delay;
            item.due = nowMs() + next_delay;
            item.order = state.timer_order_counter;
            state.timer_order_counter += 1;
            insertTimerTask(state, item);
        } else {
            freeTimerTask(ctx, &item);
        }

        pruneInactiveFrontTimers(ctx, state);
        return jsInt(withWorkerPump(ctx, global, 0));
    }
    return jsInt(withWorkerPump(ctx, global, 0));
}

@c fn qjs_enqueue_message_task(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const fn_val = unsafe { argv[0] };
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    const state = getState(ctx) ?? return jsUndefined();
    state.message_task_queue.push(JS_DupValue(ctx, fn_val)) catch return jsException();
    scheduleTaskDrain(ctx, state, false);
    return jsUndefined();
}

fn scheduleTimerCommon(
    ctx: *JSContext,
    state: *TimerRafState,
    argc: i32,
    argv: [*]const JSValue!,
    is_interval: bool,
): i32! {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let handler = jsUndefined();
    if (argc >= 1) {
        const cb_arg = unsafe { argv[0] };
        if (JS_IsFunction(ctx, cb_arg)) {
            handler = JS_DupValue(ctx, cb_arg);
        } else {
            const sink_name: []const u8 = if (is_interval) "Window setInterval" else "Window setTimeout";
            const checked = ttRequireScript(ctx, cb_arg, sink_name);
            if (jsIsException(checked)) return error.JsException;
            defer JS_FreeValue(ctx, checked);
            let slen: usize = 0;
            const sptr = JS_ToCStringLen2(ctx, &slen, checked, 0);
            if (sptr == null) return error.JsException;
            defer JS_FreeCString(ctx, sptr);
            handler = unsafe { JS_NewStringLen(ctx, @ptrCast(sptr.?), slen) };
            if (jsIsException(handler)) return error.JsException;
        }
    } else {
        handler = unsafe { JS_NewStringLen(ctx, "undefined", 9) };
        if (jsIsException(handler)) return error.JsException;
    }

    let raw_delay: f64 = 0.0;
    if (argc >= 2) {
        if (JS_ToFloat64(ctx, &raw_delay, unsafe { argv[1] }) < 0) {
            JS_FreeValue(ctx, handler);
            return error.JsException;
        }
        if (!std.math.isFinite(raw_delay) || raw_delay < 0.0 || raw_delay > 2147483647.0) {
            raw_delay = 0.0;
        } else {
            raw_delay = @trunc(raw_delay);
        }
    }

    const cur_nesting = getGlobalI32Prop(ctx, global, "__capsurf_timer_nesting");
    const delay = if (cur_nesting > 5 && raw_delay < 4.0) 4.0 else raw_delay;
    const due = nowMs() + delay;

    let args_list = ManagedVec<JSValue>.init(std.heap.c_allocator);
    if (argc > 2) {
        let i: i32 = 2;
        while (i < argc) : (i += 1) {
            const a = unsafe { argv[@as(usize, @intCast(i))] };
            args_list.push(JS_DupValue(ctx, a)) catch {};
        }
    }

    const id = nextTimerId(state);
    const order = state.timer_order_counter;
    state.timer_order_counter += 1;

    const is_iso = if (is_interval) false else getGlobalBoolProp(ctx, global, "__capsurf_in_isolated");

    const task = TimerTask{
        id: id,
        order: order,
        cb: handler,
        args: args_list,
        delay: delay,
        due: due,
        is_interval: is_interval,
        nesting_level: cur_nesting,
        is_iso: is_iso,
    };

    state.active_timers.put(id, 1) catch {};
    if (is_interval && !getGlobalBoolProp(ctx, global, "__capsurf_in_internal_interval")) {
        state.active_intervals.put(id, 1) catch {};
    }
    insertTimerTask(state, task);
    scheduleTaskDrain(ctx, state, false);
    return id;
}

@c fn qjs_set_timeout(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!checkGlobalThis(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const state = getState(ctx) ?? return jsException();
    const id = scheduleTimerCommon(ctx, state, argc, argv, false) catch return jsException();
    return jsInt(id);
}

@c fn qjs_clear_timeout(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!checkGlobalThis(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const state = getState(ctx) ?? return jsUndefined();
    if (argc < 1) return jsUndefined();
    let num_id: f64 = 0.0;
    if (JS_ToFloat64(ctx, &num_id, unsafe { argv[0] }) < 0) return jsException();
    if (std.math.isFinite(num_id) && @trunc(num_id) == num_id && num_id >= -2147483648.0 && num_id <= 2147483647.0) {
        const tid: i32 = @intFromFloat(num_id);
        * = state.active_timers.remove(tid);
    }
    if (num_id > 900000.0) {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const deferred = JS_GetPropertyStr(ctx, global, "__capsurf_deferred_timers");
        defer JS_FreeValue(ctx, deferred);
        if (JS_IsArray(deferred)) {
            const len_val = JS_GetPropertyStr(ctx, deferred, "length");
            defer JS_FreeValue(ctx, len_val);
            let len_f: f64 = 0.0;
            if (JS_ToFloat64(ctx, &len_f, len_val) == 0 && std.math.isFinite(len_f)) {
                const idx_f = num_id - 900001.0;
                if (idx_f >= 0.0 && idx_f < len_f && @trunc(idx_f) == idx_f) {
                    const empty_arr = JS_NewArray(ctx);
                    * = JS_SetPropertyUint32(ctx, deferred, @intFromFloat(idx_f), empty_arr);
                }
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_set_interval(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!checkGlobalThis(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const state = getState(ctx) ?? return jsException();
    const id = scheduleTimerCommon(ctx, state, argc, argv, true) catch return jsException();
    return jsInt(id);
}

@c fn qjs_clear_interval(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!checkGlobalThis(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const state = getState(ctx) ?? return jsUndefined();
    if (argc < 1) return jsUndefined();
    let num_id: f64 = 0.0;
    if (JS_ToFloat64(ctx, &num_id, unsafe { argv[0] }) < 0) return jsException();
    if (std.math.isFinite(num_id) && @trunc(num_id) == num_id && num_id >= -2147483648.0 && num_id <= 2147483647.0) {
        const tid: i32 = @intFromFloat(num_id);
        * = state.active_timers.remove(tid);
        * = state.active_intervals.remove(tid);
    }
    return jsUndefined();
}

@c fn qjs_queue_microtask_job(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsUndefined();
    const cb = unsafe { argv[0] };
    if (!JS_IsFunction(ctx, cb)) return jsUndefined();
    let dummy: [1]JSValue = [jsUndefined()];
    const res = unsafe { JS_Call(ctx, cb, jsUndefined(), 0, @ptrCast(&dummy)) };
    if (jsIsException(res)) {
        const exc = JS_GetException(ctx);
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const rep = JS_GetPropertyStr(ctx, global, "reportError");
        defer JS_FreeValue(ctx, rep);
        if (JS_IsFunction(ctx, rep)) {
            let args: [1]JSValue = [exc];
            const r2 = unsafe { JS_Call(ctx, rep, global, 1, @ptrCast(&args)) };
            JS_FreeValue(ctx, exc);
            if (jsIsException(r2)) {
                return jsException();
            }
            JS_FreeValue(ctx, r2);
            return jsUndefined();
        }
        return JS_Throw(ctx, exc);
    }
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_queue_microtask(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1 || !JS_IsFunction(ctx, unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Failed to execute 'queueMicrotask' on 'Window': parameter 1 is not of type 'Function'.");
    }
    let job_args: [1]JSValue = [unsafe { argv[0] }];
    if (unsafe { JS_EnqueueJob(ctx, qjs_queue_microtask_job, 1, @ptrCast(&job_args)) } < 0) {
        return jsException();
    }
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// requestAnimationFrame / cancelAnimationFrame / pumpRaf
// ---------------------------------------------------------------------------

fn rafDriverGraceMs(state: *const TimerRafState): f64 {
    const twice = state.raf_driver_interval_ms * 2.0;
    return if (twice > 150.0) twice else 150.0;
}

fn clearRafFallbackTimer(state: *TimerRafState) {
    if (state.raf_fallback_timer_id != 0) {
        * = state.active_timers.remove(state.raf_fallback_timer_id);
        state.raf_fallback_timer_id = 0;
    }
}

fn scheduleInternalRafTimer(ctx: *JSContext, state: *TimerRafState, fn_val: JSValue, delay_ms: f64): i32 {
    const id = nextTimerId(state);
    const order = state.timer_order_counter;
    state.timer_order_counter += 1;
    const task = TimerTask{
        id: id,
        order: order,
        cb: JS_DupValue(ctx, fn_val),
        args: ManagedVec<JSValue>.init(std.heap.c_allocator),
        delay: delay_ms,
        due: nowMs() + delay_ms,
        is_interval: false,
        nesting_level: 0,
        is_iso: false,
    };
    state.active_timers.put(id, 1) catch {};
    insertTimerTask(state, task);
    scheduleTaskDrain(ctx, state, false);
    return id;
}

fn scheduleRafFallbackTimer(ctx: *JSContext, state: *TimerRafState) {
    if (state.raf_fallback_timer_id != 0 || state.raf_queue.items.len == 0) return;
    const delay = if (state.raf_driver_active) rafDriverGraceMs(state) else 16.0;
    state.raf_fallback_timer_id = scheduleInternalRafTimer(ctx, state, state.raf_fallback_fn, delay);
}

fn pumpRafImpl(ctx: *JSContext, state: *TimerRafState, has_ts: bool, ts_arg: f64, force: bool): i32 {
    clearRafFallbackTimer(state);
    if (state.raf_driver_active) {
        state.raf_driver_deadline_ms = nowMs() + rafDriverGraceMs(state);
    }
    if (state.raf_queue.items.len == 0) return 0;

    const now_before = nowMs();
    if (!force && state.last_raf_end_ms > 0.0 && (now_before - state.last_raf_end_ms) < 16.0) {
        const diff = 16.0 - (now_before - state.last_raf_end_ms);
        const wait_ms = if (diff > 1.0) diff else 1.0;
        if (state.raf_fallback_timer_id == 0) {
            state.raf_fallback_timer_id = scheduleInternalRafTimer(ctx, state, state.raf_wait_fn, wait_ms);
        }
        return 0;
    }

    const alloc = std.heap.c_allocator;
    let batch = ManagedVec<*RafEntry!>.init(alloc);
    defer batch.deinit();
    for (ent of state.raf_queue.items) {
        batch.push(ent) catch {};
    }
    state.raf_queue.clearRetainingCapacity();

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    // HTML §6.6.7: One-shot autofocus flush before running animation frame callbacks.
    {
        const doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
        if (doc.tag == JS_TAG_OBJECT) {
            const done_v = unsafe { JS_GetPropertyStr(ctx, doc, "_autofocusProcessed") };
            const already = jsToBool(ctx, done_v);
            JS_FreeValue(ctx, done_v);
            if (!already) {
                unsafe { * = JS_SetPropertyStr(ctx, doc, "_autofocusProcessed", jsBool(true)); }
                const qs_fn = unsafe { JS_GetPropertyStr(ctx, doc, "querySelector") };
                if (JS_IsFunction(ctx, qs_fn)) {
                    const sel_s = "[autofocus]:not([disabled])";
                    const sel = JS_NewStringLen(ctx, sel_s.ptr, sel_s.len);
                    let qargs: [1]JSValue = [sel];
                    const el = unsafe { JS_Call(ctx, qs_fn, doc, 1, @ptrCast(&qargs[0])) };
                    JS_FreeValue(ctx, sel);
                    if (el.tag == JS_TAG_OBJECT) {
                        const focus_fn = unsafe { JS_GetPropertyStr(ctx, el, "focus") };
                        if (JS_IsFunction(ctx, focus_fn)) {
                            let fargs: [1]JSValue = [jsUndefined()];
                            const fr = unsafe { JS_Call(ctx, focus_fn, el, 0, @ptrCast(&fargs[0])) };
                            if (jsIsException(fr)) JS_FreeValue(ctx, JS_GetException(ctx));
                            JS_FreeValue(ctx, fr);
                        }
                        JS_FreeValue(ctx, focus_fn);
                    } else if (jsIsException(el)) {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                    }
                    JS_FreeValue(ctx, el);
                }
                JS_FreeValue(ctx, qs_fn);
            }
        }
        JS_FreeValue(ctx, doc);
    }

    let ts: f64 = 0.0;
    if (has_ts && std.math.isFinite(ts_arg)) {
        ts = ts_arg;
    } else {
        let got_perf = false;
        const perf = JS_GetPropertyStr(ctx, global, "performance");
        defer JS_FreeValue(ctx, perf);
        if (perf.tag == JS_TAG_OBJECT) {
            const now_fn = JS_GetPropertyStr(ctx, perf, "now");
            defer JS_FreeValue(ctx, now_fn);
            if (JS_IsFunction(ctx, now_fn)) {
                let dummy: [1]JSValue = [jsUndefined()];
                const r = unsafe { JS_Call(ctx, now_fn, perf, 0, @ptrCast(&dummy)) };
                if (jsIsException(r)) {
                    const exc = JS_GetException(ctx);
                    JS_FreeValue(ctx, exc);
                } else {
                    let pf: f64 = 0.0;
                    if (JS_ToFloat64(ctx, &pf, r) == 0 && std.math.isFinite(pf)) {
                        ts = pf;
                        got_perf = true;
                    }
                    JS_FreeValue(ctx, r);
                }
            }
        }
        if (!got_perf) {
            ts = nowMs();
        }
    }

    let ran: i32 = 0;
    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };
    for (entry of batch.items) {
        * = state.raf_entries.remove(entry.id);
        if (!entry.cancelled) {
            ran += 1;
            const prev_iso = getGlobalBoolProp(ctx, global, "__capsurf_in_isolated");
            let restored_node = false;
            if (entry.is_iso) {
                setGlobalBoolProp(ctx, global, "__capsurf_in_isolated", true);
                const cur_node = JS_GetPropertyStr(ctx, global, "Node");
                const orig_node = JS_GetPropertyStr(ctx, global, "__capsurf_orig_Node");
                if (jsIsUndefined(cur_node) && !jsIsUndefined(orig_node)) {
                    * = JS_SetPropertyStr(ctx, global, "Node", JS_DupValue(ctx, orig_node));
                    restored_node = true;
                }
                JS_FreeValue(ctx, cur_node);
                JS_FreeValue(ctx, orig_node);
            }

            if (JS_IsFunction(ctx, entry.cb)) {
                let cb_args: [1]JSValue = [jsFloat(ts)];
                const res = unsafe { JS_Call(ctx, entry.cb, jsUndefined(), 1, @ptrCast(&cb_args)) };
                if (jsIsException(res)) {
                    reportTimerException(ctx);
                } else {
                    JS_FreeValue(ctx, res);
                }
            }

            if (restored_node) {
                const node_atom = JS_NewAtom(ctx, "Node");
                * = JS_DeleteProperty(ctx, global, node_atom, 0);
                JS_FreeAtom(ctx, node_atom);
            }
            if (entry.is_iso) {
                setGlobalBoolProp(ctx, global, "__capsurf_in_isolated", prev_iso);
                setGlobalBoolProp(ctx, global, "__capsurf_iso_jobs_pending", true);
            }
        }
        freeRafEntryRT(rt, entry);
    }

    if (ran > 0) {
        state.last_raf_end_ms = nowMs();
        flushIntersectionObserversForCtx(ctx);
    }
    return ran;
}

@c fn qjs_raf_fallback_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const state = getState(ctx) ?? return jsUndefined();
    state.raf_fallback_timer_id = 0;
    if (state.raf_driver_active && nowMs() < state.raf_driver_deadline_ms) {
        scheduleRafFallbackTimer(ctx, state);
        return jsUndefined();
    }
    state.raf_driver_active = false;
    state.raf_driver_interval_ms = 0.0;
    state.raf_driver_deadline_ms = 0.0;
    * = pumpRafImpl(ctx, state, false, 0.0, false);
    return jsUndefined();
}

@c fn qjs_raf_wait_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const state = getState(ctx) ?? return jsUndefined();
    state.raf_fallback_timer_id = 0;
    * = pumpRafImpl(ctx, state, false, 0.0, false);
    return jsUndefined();
}

@c fn qjs_set_raf_driver(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const state = getState(ctx) ?? return jsUndefined();
    const active = if (argc >= 1) jsToBool(ctx, unsafe { argv[0] }) else false;
    if (active) {
        state.raf_driver_active = true;
        let iv: f64 = 16.0;
        if (argc >= 2) {
            let parsed: f64 = 16.0;
            if (JS_ToFloat64(ctx, &parsed, unsafe { argv[1] }) == 0 && std.math.isFinite(parsed)) {
                iv = if (parsed > 16.0) parsed else 16.0;
            }
        }
        state.raf_driver_interval_ms = iv;
        state.raf_driver_deadline_ms = nowMs() + rafDriverGraceMs(state);
    } else {
        state.raf_driver_active = false;
        state.raf_driver_interval_ms = 0.0;
        state.raf_driver_deadline_ms = 0.0;
    }
    clearRafFallbackTimer(state);
    if (state.raf_queue.items.len > 0) {
        scheduleRafFallbackTimer(ctx, state);
    }
    return jsUndefined();
}

@c fn qjs_has_pending_raf(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const state = getState(ctx) ?? return jsBool(false);
    return jsBool(state.raf_queue.items.len > 0);
}

@c fn qjs_pump_raf(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const state = getState(ctx) ?? return jsInt(0);
    let has_ts = false;
    let ts_arg: f64 = 0.0;
    if (argc >= 1) {
        const a0 = unsafe { argv[0] };
        if (a0.tag == JS_TAG_INT || a0.tag == JS_TAG_FLOAT64) {
            let f: f64 = 0.0;
            if (JS_ToFloat64(ctx, &f, a0) == 0 && std.math.isFinite(f)) {
                has_ts = true;
                ts_arg = f;
            }
        }
    }
    let force = false;
    if (argc >= 2) {
        force = jsToBool(ctx, unsafe { argv[1] });
    }
    const ran = pumpRafImpl(ctx, state, has_ts, ts_arg, force);
    return jsInt(ran);
}

@c fn qjs_request_animation_frame(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!checkGlobalThis(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const state = getState(ctx) ?? return jsException();
    const cb = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const id = state.raf_next_id;
    state.raf_next_id += 1;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const is_iso = getGlobalBoolProp(ctx, global, "__capsurf_in_isolated");

    // RafEntry allocated via c_allocator for stable pointer identity across queues/maps.
    let entry = unsafe { std.heap.c_allocator.create(RafEntry) } catch return jsException();
    entry.* = RafEntry{
        id: id,
        cb: JS_DupValue(ctx, cb),
        cancelled: false,
        is_iso: is_iso,
    };
    state.raf_entries.put(id, entry) catch {};
    state.raf_queue.push(entry) catch {};
    scheduleRafFallbackTimer(ctx, state);
    return jsInt(id);
}

@c fn qjs_cancel_animation_frame(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!checkGlobalThis(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const state = getState(ctx) ?? return jsUndefined();
    if (argc < 1) return jsUndefined();
    let num_id: f64 = 0.0;
    if (JS_ToFloat64(ctx, &num_id, unsafe { argv[0] }) < 0) return jsException();
    if (!std.math.isFinite(num_id) || @trunc(num_id) != num_id || num_id < -2147483648.0 || num_id > 2147483647.0) {
        return jsUndefined();
    }
    const rid: i32 = @intFromFloat(num_id);
    if (entry := state.raf_entries.get(rid)) {
        entry.cancelled = true;
        * = state.raf_entries.remove(rid);
        let idx: usize = 0;
        while (idx < state.raf_queue.items.len) : (idx += 1) {
            if (state.raf_queue.items[idx] == entry) {
                * = state.raf_queue.orderedRemove(idx);
                break;
            }
        }
        const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };
        freeRafEntryRT(rt, entry);
        if (state.raf_queue.items.len == 0) {
            clearRafFallbackTimer(state);
        }
    }
    return jsUndefined();
}

@c fn qjs_idle_time_remaining(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsFloat(50.0);
}

@c fn qjs_idle_callback_thunk(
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
    const cb = unsafe { func_data[0] };
    if (!JS_IsFunction(ctx, cb)) return jsUndefined();
    const deadline = JS_NewObject(ctx);
    if (jsIsException(deadline)) return deadline;
    defer JS_FreeValue(ctx, deadline);
    * = JS_SetPropertyStr(ctx, deadline, "didTimeout", jsBool(false));
    const tr_fn = JS_NewCFunction2(ctx, qjs_idle_time_remaining, "timeRemaining", 0, 0, 0);
    * = JS_SetPropertyStr(ctx, deadline, "timeRemaining", tr_fn);
    let call_args: [1]JSValue = [deadline];
    return unsafe { JS_Call(ctx, cb, jsUndefined(), 1, @ptrCast(&call_args[0])) };
}

@c fn qjs_request_idle_callback(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!checkGlobalThis(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'requestIdleCallback' on 'Window': 1 argument required, but only 0 present.");
    }
    const cb = unsafe { argv[0] };
    if (!JS_IsFunction(ctx, cb)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'requestIdleCallback' on 'Window': parameter 1 is not of type 'Function'.");
    }
    let data: [1]JSValue = [cb];
    const thunk = unsafe { JS_NewCFunctionData2(ctx, qjs_idle_callback_thunk, "", 0, 0, 1, @ptrCast(&data[0])) };
    if (jsIsException(thunk)) return thunk;
    defer JS_FreeValue(ctx, thunk);
    let to_args: [2]JSValue = [thunk, jsInt(0)];
    return unsafe { qjs_set_timeout(ctx, this_val, 2, @ptrCast(&to_args[0])) };
}

@c fn qjs_cancel_idle_callback(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return qjs_clear_timeout(ctx, this_val, argc, argv);
}

// ---------------------------------------------------------------------------
// Public registration entrypoint
// ---------------------------------------------------------------------------

fn definePropOnTargets(
    ctx: *JSContext,
    global: JSValue,
    win_obj: JSValue,
    gt_obj: JSValue,
    name: [*:0]const u8,
    val: JSValue,
) {
    * = JS_DefinePropertyValueStr(ctx, global, name, JS_DupValue(ctx, val), JS_PROP_C_W_E);
    if (win_obj.tag == JS_TAG_OBJECT && !isSameJsValue(win_obj, global)) {
        * = JS_DefinePropertyValueStr(ctx, win_obj, name, JS_DupValue(ctx, val), JS_PROP_C_W_E);
    }
    if (gt_obj.tag == JS_TAG_OBJECT && !isSameJsValue(gt_obj, global) && !isSameJsValue(gt_obj, win_obj)) {
        * = JS_DefinePropertyValueStr(ctx, gt_obj, name, JS_DupValue(ctx, val), JS_PROP_C_W_E);
    }
}

fn definePropIfMissingOnTargets(
    ctx: *JSContext,
    global: JSValue,
    win_obj: JSValue,
    gt_obj: JSValue,
    name: [*:0]const u8,
    val: JSValue,
) {
    const cur_g = JS_GetPropertyStr(ctx, global, name);
    if (!jsToBool(ctx, cur_g)) {
        * = JS_DefinePropertyValueStr(ctx, global, name, JS_DupValue(ctx, val), JS_PROP_C_W_E);
    }
    JS_FreeValue(ctx, cur_g);

    if (win_obj.tag == JS_TAG_OBJECT && !isSameJsValue(win_obj, global)) {
        const cur_w = JS_GetPropertyStr(ctx, win_obj, name);
        if (!jsToBool(ctx, cur_w)) {
            * = JS_DefinePropertyValueStr(ctx, win_obj, name, JS_DupValue(ctx, val), JS_PROP_C_W_E);
        }
        JS_FreeValue(ctx, cur_w);
    }
    if (gt_obj.tag == JS_TAG_OBJECT && !isSameJsValue(gt_obj, global) && !isSameJsValue(gt_obj, win_obj)) {
        const cur_gt = JS_GetPropertyStr(ctx, gt_obj, name);
        if (!jsToBool(ctx, cur_gt)) {
            * = JS_DefinePropertyValueStr(ctx, gt_obj, name, JS_DupValue(ctx, val), JS_PROP_C_W_E);
        }
        JS_FreeValue(ctx, cur_gt);
    }
}

pub fn registerTimersAndRaf(ctx: *JSContext, global: JSValue) {
    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };
    if (g_timers_raf_state_class_id == 0) {
        * = JS_NewClassID(rt, &g_timers_raf_state_class_id);
    }
    let state_def = JSClassDef{
        class_name: "CapsurfTimersRafState",
        finalizer: qjs_timers_raf_state_finalizer,
        gc_mark: qjs_timers_raf_state_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_timers_raf_state_class_id, &state_def);

    if (getState(ctx) == null) {
        const holder = JS_NewObjectClass(ctx, g_timers_raf_state_class_id);
        if (!jsIsException(holder)) {
            // QuickJS opaque state owned by JS holder object and freed by qjs_timers_raf_state_finalizer.
            let state = unsafe { std.heap.c_allocator.create(TimerRafState) } catch {
                JS_FreeValue(ctx, holder);
                return;
            };
            const alloc = std.heap.c_allocator;
            state.* = TimerRafState{
                timer_id_counter: FIRST_PAGE_TIMER_ID,
                timer_order_counter: 0,
                active_timers: ManagedAutoMap<i32, u8>.init(alloc),
                active_intervals: ManagedAutoMap<i32, u8>.init(alloc),
                task_queue: ManagedVec<TimerTask>.init(alloc),
                message_task_queue: ManagedVec<JSValue>.init(alloc),
                is_draining_tasks: false,
                is_executing_task: false,
                microtask_drain_budget: 0,
                message_turn_counter: 0,
                raf_queue: ManagedVec<*RafEntry!>.init(alloc),
                raf_entries: ManagedAutoMap<i32, *RafEntry!>.init(alloc),
                raf_next_id: 1,
                raf_fallback_timer_id: 0,
                raf_driver_active: false,
                raf_driver_interval_ms: 0.0,
                raf_driver_deadline_ms: 0.0,
                last_raf_end_ms: 0.0,
                raf_fallback_fn: JS_NewCFunction2(ctx, qjs_raf_fallback_cb, "rafFallback", 0, 0, 0),
                raf_wait_fn: JS_NewCFunction2(ctx, qjs_raf_wait_cb, "rafWait", 0, 0, 0),
            };
            * = JS_SetOpaque(holder, state);
            * = JS_DefinePropertyValueStr(ctx, global, STATE_PROP_NAME.ptr, holder, 0);
        }
    }

    const win_obj = JS_GetPropertyStr(ctx, global, "window");
    defer JS_FreeValue(ctx, win_obj);
    const gt_obj = JS_GetPropertyStr(ctx, global, "globalThis");
    defer JS_FreeValue(ctx, gt_obj);

    const set_timeout_fn = JS_NewCFunction2(ctx, qjs_set_timeout, "setTimeout", 1, 0, 0);
    defer JS_FreeValue(ctx, set_timeout_fn);
    definePropOnTargets(ctx, global, win_obj, gt_obj, "setTimeout", set_timeout_fn);
    definePropOnTargets(ctx, global, win_obj, gt_obj, "__capsurf_native_setTimeout", set_timeout_fn);

    const clear_timeout_fn = JS_NewCFunction2(ctx, qjs_clear_timeout, "clearTimeout", 0, 0, 0);
    defer JS_FreeValue(ctx, clear_timeout_fn);
    definePropOnTargets(ctx, global, win_obj, gt_obj, "clearTimeout", clear_timeout_fn);

    const set_interval_fn = JS_NewCFunction2(ctx, qjs_set_interval, "setInterval", 1, 0, 0);
    defer JS_FreeValue(ctx, set_interval_fn);
    definePropOnTargets(ctx, global, win_obj, gt_obj, "setInterval", set_interval_fn);

    const clear_interval_fn = JS_NewCFunction2(ctx, qjs_clear_interval, "clearInterval", 0, 0, 0);
    defer JS_FreeValue(ctx, clear_interval_fn);
    definePropOnTargets(ctx, global, win_obj, gt_obj, "clearInterval", clear_interval_fn);

    const queue_microtask_fn = JS_NewCFunction2(ctx, qjs_queue_microtask, "queueMicrotask", 1, 0, 0);
    defer JS_FreeValue(ctx, queue_microtask_fn);
    definePropOnTargets(ctx, global, win_obj, gt_obj, "queueMicrotask", queue_microtask_fn);

    const pump_timers_fn = JS_NewCFunction2(ctx, qjs_pump_timers, "__capsurf_pump_timers", 0, 0, 0);
    defer JS_FreeValue(ctx, pump_timers_fn);
    definePropOnTargets(ctx, global, win_obj, gt_obj, "__capsurf_pump_timers", pump_timers_fn);

    const enqueue_msg_fn = JS_NewCFunction2(ctx, qjs_enqueue_message_task, "__capsurf_enqueue_message_task", 1, 0, 0);
    defer JS_FreeValue(ctx, enqueue_msg_fn);
    definePropOnTargets(ctx, global, win_obj, gt_obj, "__capsurf_enqueue_message_task", enqueue_msg_fn);

    const pump_raf_fn = JS_NewCFunction2(ctx, qjs_pump_raf, "__capsurf_pump_raf", 1, 0, 0);
    defer JS_FreeValue(ctx, pump_raf_fn);
    definePropOnTargets(ctx, global, win_obj, gt_obj, "__capsurf_pump_raf", pump_raf_fn);

    const has_pending_raf_fn = JS_NewCFunction2(ctx, qjs_has_pending_raf, "__capsurf_has_pending_raf", 0, 0, 0);
    defer JS_FreeValue(ctx, has_pending_raf_fn);
    definePropOnTargets(ctx, global, win_obj, gt_obj, "__capsurf_has_pending_raf", has_pending_raf_fn);

    const set_raf_driver_fn = JS_NewCFunction2(ctx, qjs_set_raf_driver, "__capsurf_set_raf_driver", 2, 0, 0);
    defer JS_FreeValue(ctx, set_raf_driver_fn);
    definePropOnTargets(ctx, global, win_obj, gt_obj, "__capsurf_set_raf_driver", set_raf_driver_fn);

    const req_raf_fn = JS_NewCFunction2(ctx, qjs_request_animation_frame, "requestAnimationFrame", 1, 0, 0);
    defer JS_FreeValue(ctx, req_raf_fn);
    definePropIfMissingOnTargets(ctx, global, win_obj, gt_obj, "requestAnimationFrame", req_raf_fn);

    const cancel_raf_fn = JS_NewCFunction2(ctx, qjs_cancel_animation_frame, "cancelAnimationFrame", 1, 0, 0);
    defer JS_FreeValue(ctx, cancel_raf_fn);
    definePropIfMissingOnTargets(ctx, global, win_obj, gt_obj, "cancelAnimationFrame", cancel_raf_fn);

    const req_idle_fn = JS_NewCFunction2(ctx, qjs_request_idle_callback, "requestIdleCallback", 1, 0, 0);
    defer JS_FreeValue(ctx, req_idle_fn);
    definePropIfMissingOnTargets(ctx, global, win_obj, gt_obj, "requestIdleCallback", req_idle_fn);

    const cancel_idle_fn = JS_NewCFunction2(ctx, qjs_cancel_idle_callback, "cancelIdleCallback", 1, 0, 0);
    defer JS_FreeValue(ctx, cancel_idle_fn);
    definePropIfMissingOnTargets(ctx, global, win_obj, gt_obj, "cancelIdleCallback", cancel_idle_fn);

    webidlDefineMethod(ctx, global, "__capsurf_register_timers_raf", qjs_register_timers_raf_hook, 0);
}

@c fn qjs_register_timers_raf_hook(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    registerTimersAndRaf(ctx, global);
    return jsUndefined();
}
