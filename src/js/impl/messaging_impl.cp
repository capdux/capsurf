// src/js/impl/messaging_impl.cp
// Native CP implementation for structuredClone, MessagePort, MessageChannel, and BroadcastChannel.

import { OwnedBytes, ManagedVec } from "cap:col";
import {
    MessagePortId,
    MessagePortOwnerId,
    MessagePortPollKind,
    MessagePortRegistry,
} from "cap:web/messaging";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSPropertyEnum,
    JSValue,
    JSValueUnion,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_BOOL,
    JS_TAG_NULL,
    JS_TAG_UNDEFINED,
    JS_TAG_EXCEPTION,
    JS_TAG_FLOAT64,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_GetProperty,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_constructor,
    JS_CFUNC_generic,
    JS_Call,
    JS_CallConstructor,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_ToFloat64,
    JS_ToInt32,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_FreeAtom,
    JS_ValueToAtom,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_IsArray,
    JS_IsFunction,
    JS_GetArrayBuffer,
    JS_NewArrayBufferCopy,
    JS_GetTypedArrayBuffer,
    JS_GetTypedArrayType,
    JS_JSONStringify,
    JS_ParseJSON,
    JS_GetException,
    JS_Throw,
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
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";
import { cloneBlobOrFileJS, encodeBlobToPayloadJS, createFileListJS } from "./blob_file_impl.cp";
import { getImageBitmapClassId, transferImageBitmapJS, cloneImageBitmapJS } from "./canvas2d_impl.cp";
import { getReadableStreamClassId, transferReadableStreamJS } from "./streams_core_impl.cp";

@c {
    fn JS_GetOwnPropertyNames(ctx: *JSContext, ptab: *([*]JSPropertyEnum!?), plen: *u32, obj: JSValue, flags: i32): i32;
    fn JS_FreePropertyEnum(ctx: *JSContext, tab: [*]JSPropertyEnum!?, len: u32);
    fn JS_DetachArrayBuffer(ctx: *JSContext, obj: JSValue);
    fn JS_IsArrayBuffer(obj: JSValue): bool;
    fn JS_IsDataView(val: JSValue): bool;
    fn JS_IsDate(v: JSValue): bool;
    fn JS_NewDate(ctx: *JSContext, epoch_ms: f64): JSValue;
    fn JS_IsRegExp(val: JSValue): bool;
    fn JS_IsMap(val: JSValue): bool;
    fn JS_IsSet(val: JSValue): bool;
    fn JS_IsError(val: JSValue): bool;
}

const JS_TAG_BIG_INT_VAL: i64 = -9;
const JS_TAG_SYMBOL_VAL: i64 = -8;
const JS_TAG_SHORT_BIG_INT_VAL: i64 = 7;
const JS_GPN_STRING_MASK: i32 = 1;
const JS_GPN_ENUM_ONLY: i32 = 16;

pub let g_messageport_class_id: u32 = 0;
pub let g_messagechannel_class_id: u32 = 0;
pub let g_broadcastchannel_class_id: u32 = 0;

// ---------------------------------------------------------------------------
// Shared Helpers
// ---------------------------------------------------------------------------

fn newJsStr(ctx: *JSContext, s: []const u8): JSValue {
    if (s.len == 0) return unsafe { JS_NewStringLen(ctx, "", 0) };
    return unsafe { JS_NewStringLen(ctx, @ptrCast(s.ptr), s.len) };
}

let empty_msg_u8: [0]u8 = [];

fn freeOptSlice(alloc: std.mem.Allocator, s: []u8) {
    // Owned slices stored inside QuickJS opaque BroadcastChannelData (freed in finalizer).
    if (s.len > 0) {
        unsafe { alloc.free(s); }
    }
}

fn dupeSlice(alloc: std.mem.Allocator, s: []const u8): []u8 {
    if (s.len == 0) {
        return empty_msg_u8[0..0];
    }
    const out = unsafe { alloc.alloc(u8, s.len) } catch {
        return empty_msg_u8[0..0];
    };
    @memcpy(out, s);
    return out;
}

fn clearPendingException(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn isInstanceOfCtor(ctx: *JSContext, val: JSValue, ctor: JSValue): bool {
    if (val.tag != JS_TAG_OBJECT) return false;
    if (jsIsUndefined(ctor) || jsIsNull(ctor) || jsIsException(ctor)) return false;
    // Check via prototype chain walk: Object.getPrototypeOf vs ctor.prototype
    const ctor_proto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
    defer JS_FreeValue(ctx, ctor_proto);
    if (ctor_proto.tag != JS_TAG_OBJECT) return false;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const get_proto = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "getPrototypeOf") };
    defer JS_FreeValue(ctx, get_proto);
    if (!JS_IsFunction(ctx, get_proto)) return false;

    let cur = JS_DupValue(ctx, val);
    let guard: usize = 0;
    while (cur.tag == JS_TAG_OBJECT && guard < 32) : (guard += 1) {
        let args: [1]JSValue = [cur];
        const next_proto = unsafe { JS_Call(ctx, get_proto, obj_ctor, 1, @ptrCast(&args)) };
        JS_FreeValue(ctx, cur);
        if (jsIsException(next_proto)) {
            clearPendingException(ctx);
            return false;
        }
        if (next_proto.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, next_proto);
            return false;
        }
        if (next_proto.u.uint64 == ctor_proto.u.uint64) {
            JS_FreeValue(ctx, next_proto);
            return true;
        }
        cur = next_proto;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn isInstanceOfGlobal(ctx: *JSContext, val: JSValue, ctor_name: [*c]const u8): bool {
    if (val.tag != JS_TAG_OBJECT) return false;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    return isInstanceOfCtor(ctx, val, ctor);
}

fn enqueueMessageTask(ctx: *JSContext, task_fn: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const enq = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_enqueue_message_task") };
    defer JS_FreeValue(ctx, enq);
    if (JS_IsFunction(ctx, enq)) {
        let args: [1]JSValue = [task_fn];
        const res = unsafe { JS_Call(ctx, enq, global, 1, @ptrCast(&args)) };
        if (jsIsException(res)) clearPendingException(ctx) else JS_FreeValue(ctx, res);
        return;
    }
    // Fallback: Promise.resolve().then(task_fn)
    const prom_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Promise") };
    defer JS_FreeValue(ctx, prom_ctor);
    const res_fn = unsafe { JS_GetPropertyStr(ctx, prom_ctor, "resolve") };
    defer JS_FreeValue(ctx, res_fn);
    if (JS_IsFunction(ctx, res_fn)) {
        let empty_args: [0]JSValue = [];
        const p = unsafe { JS_Call(ctx, res_fn, prom_ctor, 0, @ptrCast(&empty_args)) };
        defer JS_FreeValue(ctx, p);
        if (!jsIsException(p)) {
            const then_fn = unsafe { JS_GetPropertyStr(ctx, p, "then") };
            defer JS_FreeValue(ctx, then_fn);
            if (JS_IsFunction(ctx, then_fn)) {
                let args: [1]JSValue = [task_fn];
                const r = unsafe { JS_Call(ctx, then_fn, p, 1, @ptrCast(&args)) };
                if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
            }
        } else {
            clearPendingException(ctx);
        }
    }
}

fn dispatchEventOnTarget(ctx: *JSContext, target: JSValue, evt: JSValue) {
    * = unsafe { JS_SetPropertyStr(ctx, evt, "target", JS_DupValue(ctx, target)) };
    * = unsafe { JS_SetPropertyStr(ctx, evt, "currentTarget", JS_DupValue(ctx, target)) };

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const dte = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_dispatchTrustedEvent") };
    defer JS_FreeValue(ctx, dte);
    if (JS_IsFunction(ctx, dte)) {
        let args: [2]JSValue = [target, evt];
        const res = unsafe { JS_Call(ctx, dte, global, 2, @ptrCast(&args)) };
        if (jsIsException(res)) clearPendingException(ctx) else JS_FreeValue(ctx, res);
        return;
    }
    const disp = unsafe { JS_GetPropertyStr(ctx, target, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp);
    if (JS_IsFunction(ctx, disp)) {
        let args: [1]JSValue = [evt];
        const res = unsafe { JS_Call(ctx, disp, target, 1, @ptrCast(&args)) };
        if (jsIsException(res)) clearPendingException(ctx) else JS_FreeValue(ctx, res);
    }
}

fn freezePortsArray(ctx: *JSContext, arr: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    if (!jsIsUndefined(obj_ctor) && !jsIsException(obj_ctor)) {
        const freeze_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "freeze") };
        defer JS_FreeValue(ctx, freeze_fn);
        if (JS_IsFunction(ctx, freeze_fn)) {
            let args: [1]JSValue = [arr];
            const res = unsafe { JS_Call(ctx, freeze_fn, obj_ctor, 1, @ptrCast(&args)) };
            if (!jsIsException(res)) {
                JS_FreeValue(ctx, res);
            } else {
                clearPendingException(ctx);
            }
        }
    }
    return arr;
}

fn createMessageEventObj(ctx: *JSContext, evt_type: []const u8, data: JSValue, ports: JSValue, origin: []const u8, include_ua: bool): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const me_ctor = unsafe { JS_GetPropertyStr(ctx, global, "MessageEvent") };
    defer JS_FreeValue(ctx, me_ctor);

    const type_val = newJsStr(ctx, evt_type);
    if (JS_IsFunction(ctx, me_ctor)) {
        const init_obj = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, init_obj, "data", JS_DupValue(ctx, data)) };
        if (!jsIsUndefined(ports)) {
            * = unsafe { JS_SetPropertyStr(ctx, init_obj, "ports", JS_DupValue(ctx, ports)) };
        }
        if (origin.len > 0) {
            * = unsafe { JS_SetPropertyStr(ctx, init_obj, "origin", newJsStr(ctx, origin)) };
        }
        * = unsafe { JS_SetPropertyStr(ctx, init_obj, "_preserveUndefinedData", jsBool(true)) };
        if (include_ua) {
            const ua = JS_NewObject(ctx);
            * = unsafe { JS_SetPropertyStr(ctx, ua, "isActive", jsBool(false)) };
            * = unsafe { JS_SetPropertyStr(ctx, ua, "hasBeenActive", jsBool(false)) };
            * = unsafe { JS_SetPropertyStr(ctx, init_obj, "userActivation", ua) };
        }
        let args: [2]JSValue = [type_val, init_obj];
        const evt = unsafe { JS_CallConstructor(ctx, me_ctor, 2, @ptrCast(&args)) };
        JS_FreeValue(ctx, type_val);
        JS_FreeValue(ctx, init_obj);
        if (!jsIsException(evt)) return evt;
        clearPendingException(ctx);
    } else {
        JS_FreeValue(ctx, type_val);
    }

    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);
    const t2 = newJsStr(ctx, evt_type);
    let args2: [1]JSValue = [t2];
    const evt2 = unsafe { JS_CallConstructor(ctx, ev_ctor, 1, @ptrCast(&args2)) };
    JS_FreeValue(ctx, t2);
    if (jsIsException(evt2)) {
        clearPendingException(ctx);
        return JS_NewObject(ctx);
    }
    * = unsafe { JS_SetPropertyStr(ctx, evt2, "data", JS_DupValue(ctx, data)) };
    if (!jsIsUndefined(ports)) {
        * = unsafe { JS_SetPropertyStr(ctx, evt2, "ports", JS_DupValue(ctx, ports)) };
    } else {
        * = unsafe { JS_SetPropertyStr(ctx, evt2, "ports", freezePortsArray(ctx, JS_NewArray(ctx))) };
    }
    if (origin.len > 0) {
        * = unsafe { JS_SetPropertyStr(ctx, evt2, "origin", newJsStr(ctx, origin)) };
    }
    return evt2;
}

fn createSimpleEventObj(ctx: *JSContext, evt_type: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);
    const t = newJsStr(ctx, evt_type);
    let args: [1]JSValue = [t];
    const evt = unsafe { JS_CallConstructor(ctx, ev_ctor, 1, @ptrCast(&args)) };
    JS_FreeValue(ctx, t);
    if (jsIsException(evt)) {
        clearPendingException(ctx);
        const obj = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, obj, "type", newJsStr(ctx, evt_type)) };
        return obj;
    }
    return evt;
}

// ---------------------------------------------------------------------------
// MessagePort Slot Table & Data
// ---------------------------------------------------------------------------

struct QueuedPortMessage {
    data: JSValue,
    ports: JSValue,
    include_ua: bool,
}

struct MessagePortData {
    slot_id: u32,
    entangled_slot: u32,
    reg_port_id: MessagePortId,
    owner_id: MessagePortOwnerId,
    bridge_worker_id: i32,
    bridge_port_id: u32,
    started: bool,
    closed: bool,
    flush_scheduled: bool,
    pending_close: bool,
    owner_win: JSValue,
    onmessage: JSValue,
    onmessageerror: JSValue,
    onclose: JSValue,
    queue: ManagedVec<QueuedPortMessage>,
}

struct PortSlot {
    active: bool,
    ctx: (*JSContext)?,
    port_obj: JSValue,
    data_ptr: (*MessagePortData)?,
}

@tls let g_port_slots: ManagedVec<PortSlot> = ManagedVec<PortSlot>.init(std.heap.c_allocator);
@tls let g_mp_registry: MessagePortRegistry = MessagePortRegistry.init(std.heap.c_allocator);
const ZERO_PORT_ID: MessagePortId = @as(MessagePortId, 0);
const ZERO_OWNER_ID: MessagePortOwnerId = @as(MessagePortOwnerId, 0);

fn ctxOwnerId(ctx: *JSContext): MessagePortOwnerId {
    const addr: usize = unsafe { @intFromPtr(ctx) };
    return @as(u64, addr);
}

fn closeRegistryPort(port_id: MessagePortId) {
    if (port_id == 0) return;
    let res = g_mp_registry.closeMessagePort(port_id) catch return;
    * = res;
}

fn syncPendingCloseFromRegistry(data: *MessagePortData) {
    if (data.pending_close || data.reg_port_id == 0) return;
    let poll = g_mp_registry.pollMessagePort(data.reg_port_id, data.started);
    if (poll.kind == MessagePortPollKind.Close) {
        data.pending_close = true;
    }
}

fn allocPortSlot(ctx: *JSContext, port_obj: JSValue, data: *MessagePortData): u32 {
    if (g_port_slots.items.len == 0) {
        // Slot 0 is reserved sentinel
        g_port_slots.push(PortSlot{
            active: false,
            ctx: null,
            port_obj: jsUndefined(),
            data_ptr: null,
        }) catch return 0;
    }
    let i: usize = 1;
    while (i < g_port_slots.items.len) : (i += 1) {
        if (!g_port_slots.items[i].active) {
            g_port_slots.items[i] = PortSlot{
                active: true,
                ctx: ctx,
                port_obj: port_obj,
                data_ptr: data,
            };
            return @intCast(i);
        }
    }
    const id: u32 = @intCast(g_port_slots.items.len);
    g_port_slots.push(PortSlot{
        active: true,
        ctx: ctx,
        port_obj: port_obj,
        data_ptr: data,
    }) catch return 0;
    return id;
}

fn freePortSlot(slot_id: u32) {
    if (slot_id == 0 || slot_id >= g_port_slots.items.len) return;
    g_port_slots.items[slot_id].active = false;
    g_port_slots.items[slot_id].ctx = null;
    g_port_slots.items[slot_id].port_obj = jsUndefined();
    g_port_slots.items[slot_id].data_ptr = null;
}

fn getPortSlot(slot_id: u32): (*PortSlot)? {
    if (slot_id == 0 || slot_id >= g_port_slots.items.len) return null;
    if (!g_port_slots.items[slot_id].active) return null;
    return &g_port_slots.items[slot_id];
}

fn createInternalMessagePort(ctx: *JSContext): JSValue {
    const alloc = std.heap.c_allocator;
    const obj = JS_NewObjectClass(ctx, g_messageport_class_id);
    if (jsIsException(obj)) return obj;

    // QuickJS opaque MessagePortData owned by JS GC finalizer.
    let data = unsafe { alloc.create(MessagePortData) } catch {
        JS_FreeValue(ctx, obj);
        return webidlThrowTypeError(ctx, "Out of memory");
    };
    data.* = MessagePortData{
        slot_id: 0,
        entangled_slot: 0,
        reg_port_id: ZERO_PORT_ID,
        owner_id: ctxOwnerId(ctx),
        bridge_worker_id: 0,
        bridge_port_id: 0,
        started: false,
        closed: false,
        flush_scheduled: false,
        pending_close: false,
        owner_win: getBcOwnerWindow(ctx),
        onmessage: jsNull(),
        onmessageerror: jsNull(),
        onclose: jsNull(),
        queue: ManagedVec<QueuedPortMessage>.init(alloc),
    };
    data.slot_id = allocPortSlot(ctx, obj, data);
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

// ---------------------------------------------------------------------------
// MessagePort Finalizer, GC Mark, Flush, Methods & Accessors
// ---------------------------------------------------------------------------

@c fn qjs_messageport_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_messageport_class_id)) {
        const data = unsafe { @as(*MessagePortData, @ptrCast(ptr)) };
        const peer_slot_id = data.entangled_slot;
        data.entangled_slot = 0;
        freePortSlot(data.slot_id);
        if (data.reg_port_id != 0) {
            closeRegistryPort(data.reg_port_id);
            data.reg_port_id = ZERO_PORT_ID;
        }
        if (slot := getPortSlot(peer_slot_id)) {
            if (peer_data := slot.data_ptr) {
                if (!peer_data.closed) {
                    peer_data.entangled_slot = 0;
                    peer_data.pending_close = true;
                }
            }
        }
        JS_FreeValueRT(rt, data.owner_win);
        JS_FreeValueRT(rt, data.onmessage);
        JS_FreeValueRT(rt, data.onmessageerror);
        JS_FreeValueRT(rt, data.onclose);
        for (item of data.queue.items) {
            JS_FreeValueRT(rt, item.data);
            JS_FreeValueRT(rt, item.ports);
        }
        data.queue.deinit();
        // QuickJS opaque MessagePortData freed by GC finalizer.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_messageport_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_messageport_class_id)) {
        const data = unsafe { @as(*MessagePortData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.owner_win, mark_func);
        JS_MarkValue(rt, data.onmessage, mark_func);
        JS_MarkValue(rt, data.onmessageerror, mark_func);
        JS_MarkValue(rt, data.onclose, mark_func);
        for (item of data.queue.items) {
            JS_MarkValue(rt, item.data, mark_func);
            JS_MarkValue(rt, item.ports, mark_func);
        }
    }
}

@c fn qjs_messageport_flush_task(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const port_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(port_obj, g_messageport_class_id);
    if (ptr == null) return jsUndefined();
    const data = unsafe { @as(*MessagePortData, @ptrCast(ptr.?)) };
    data.flush_scheduled = false;

    if (data.started && !data.closed && data.queue.items.len > 0) {
        const item = data.queue.orderedRemove(0).?;
        const evt = createMessageEventObj(ctx, "message", item.data, item.ports, "", item.include_ua);
        JS_FreeValue(ctx, item.data);
        JS_FreeValue(ctx, item.ports);
        dispatchEventOnTarget(ctx, port_obj, evt);
        JS_FreeValue(ctx, evt);
    }
    if (data.started && !data.closed && data.queue.items.len == 0) {
        syncPendingCloseFromRegistry(data);
        if (data.pending_close) {
            data.pending_close = false;
            const close_evt = createSimpleEventObj(ctx, "close");
            dispatchEventOnTarget(ctx, port_obj, close_evt);
            JS_FreeValue(ctx, close_evt);
        }
    }
    if (data.started && !data.closed && (data.queue.items.len > 0 || data.pending_close)) {
        schedulePortFlush(ctx, port_obj, data);
    }
    return jsUndefined();
}

fn schedulePortFlush(ctx: *JSContext, port_obj: JSValue, data: *MessagePortData) {
    if (data.flush_scheduled || !data.started || data.closed) return;
    if (data.queue.items.len == 0 && !data.pending_close) return;
    data.flush_scheduled = true;
    let fdata: [1]JSValue = [port_obj];
    const task_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_messageport_flush_task, "portFlush", 0, 0, 1, @ptrCast(&fdata)) };
    enqueueMessageTask(ctx, task_fn);
    JS_FreeValue(ctx, task_fn);
}

fn getBridgePortsTable(ctx: *JSContext, create: bool): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    let tbl = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_bridge_ports") };
    if (jsIsException(tbl)) {
        clearPendingException(ctx);
        tbl = jsUndefined();
    }
    if (tbl.tag != JS_TAG_OBJECT || jsIsNull(tbl)) {
        JS_FreeValue(ctx, tbl);
        if (!create) return jsUndefined();
        tbl = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, global, "__capsurf_bridge_ports", JS_DupValue(ctx, tbl)) };
    }
    return tbl;
}

fn callBridgePortPost(ctx: *JSContext, wid: i32, bridge_id: u32, is_close: bool, payload_val: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const post_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_port_post") };
    defer JS_FreeValue(ctx, post_fn);
    if (JS_IsFunction(ctx, post_fn)) {
        let args: [4]JSValue = [jsInt(wid), jsInt(@intCast(bridge_id)), jsBool(is_close), payload_val];
        const r = unsafe { JS_Call(ctx, post_fn, global, 4, @ptrCast(&args)) };
        if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
    }
}

fn notifyBridgePortClose(ctx: *JSContext, data: *MessagePortData) {
    if (data.bridge_port_id == 0) return;
    const bwid = data.bridge_worker_id;
    const bpid = data.bridge_port_id;
    data.bridge_worker_id = 0;
    data.bridge_port_id = 0;
    const empty_str = newJsStr(ctx, "");
    callBridgePortPost(ctx, bwid, bpid, true, empty_str);
    JS_FreeValue(ctx, empty_str);
    const tbl = getBridgePortsTable(ctx, false);
    if (tbl.tag == JS_TAG_OBJECT && !jsIsNull(tbl)) {
        * = JS_SetPropertyUint32(ctx, tbl, bpid, jsUndefined());
    }
    JS_FreeValue(ctx, tbl);
}

pub fn attachMessagePortBridge(ctx: *JSContext, port_obj: JSValue, wid: i32, bridge_id: u32): bool {
    if (bridge_id == 0) return false;
    const ptr = JS_GetOpaque(port_obj, g_messageport_class_id);
    if (ptr == null) return false;
    const data = unsafe { @as(*MessagePortData, @ptrCast(ptr.?)) };
    const peer_slot_id = data.entangled_slot;
    let slot_opt = getPortSlot(peer_slot_id);
    if (slot_opt == null) return false;
    const slot = slot_opt.?;
    let peer_data_opt = slot.data_ptr;
    if (peer_data_opt == null) return false;
    const peer_data = peer_data_opt.?;
    data.closed = true;
    data.entangled_slot = 0;
    peer_data.entangled_slot = 0;
    peer_data.bridge_worker_id = wid;
    peer_data.bridge_port_id = bridge_id;
    const tbl = getBridgePortsTable(ctx, true);
    defer JS_FreeValue(ctx, tbl);
    if (tbl.tag == JS_TAG_OBJECT && !jsIsNull(tbl)) {
        * = JS_SetPropertyUint32(ctx, tbl, bridge_id, JS_DupValue(ctx, slot.port_obj));
    }
    return true;
}

pub fn deliverBridgedPortMessage(ctx: *JSContext, bridge_id: u32, data_val: JSValue): bool {
    if (bridge_id == 0) return false;
    const tbl = getBridgePortsTable(ctx, false);
    defer JS_FreeValue(ctx, tbl);
    if (tbl.tag != JS_TAG_OBJECT || jsIsNull(tbl)) return false;
    const peer_obj = JS_GetPropertyUint32(ctx, tbl, bridge_id);
    defer JS_FreeValue(ctx, peer_obj);
    if (peer_obj.tag != JS_TAG_OBJECT || jsIsNull(peer_obj)) return false;
    const ptr = JS_GetOpaque(peer_obj, g_messageport_class_id);
    if (ptr == null) return false;
    const peer_data = unsafe { @as(*MessagePortData, @ptrCast(ptr.?)) };
    if (peer_data.closed) return false;
    const dup_data = JS_DupValue(ctx, data_val);
    const empty_ports = JS_NewArray(ctx);
    peer_data.queue.push(QueuedPortMessage{
        data: dup_data,
        ports: empty_ports,
        include_ua: false,
    }) catch {
        JS_FreeValue(ctx, dup_data);
        JS_FreeValue(ctx, empty_ports);
        return false;
    };
    if (peer_data.started) {
        schedulePortFlush(ctx, peer_obj, peer_data);
    }
    return true;
}

pub fn closeBridgedPort(ctx: *JSContext, bridge_id: u32) {
    if (bridge_id == 0) return;
    const tbl = getBridgePortsTable(ctx, false);
    defer JS_FreeValue(ctx, tbl);
    if (tbl.tag != JS_TAG_OBJECT || jsIsNull(tbl)) return;
    const peer_obj = JS_GetPropertyUint32(ctx, tbl, bridge_id);
    defer JS_FreeValue(ctx, peer_obj);
    if (peer_obj.tag == JS_TAG_OBJECT && !jsIsNull(peer_obj)) {
        if (ptr := JS_GetOpaque(peer_obj, g_messageport_class_id)) {
            const peer_data = unsafe { @as(*MessagePortData, @ptrCast(ptr)) };
            peer_data.bridge_worker_id = 0;
            peer_data.bridge_port_id = 0;
            if (!peer_data.closed) {
                peer_data.pending_close = true;
                if (peer_data.started) {
                    schedulePortFlush(ctx, peer_obj, peer_data);
                }
            }
        }
    }
    * = JS_SetPropertyUint32(ctx, tbl, bridge_id, jsUndefined());
}

fn closeMessagePortData(ctx: *JSContext, data: *MessagePortData) {
    if (data.closed && data.reg_port_id == 0 && data.entangled_slot == 0 && data.bridge_port_id == 0) return;
    data.closed = true;
    for (item of data.queue.items) {
        JS_FreeValue(ctx, item.data);
        JS_FreeValue(ctx, item.ports);
    }
    data.queue.clearRetainingCapacity();
    if (data.reg_port_id != 0) {
        closeRegistryPort(data.reg_port_id);
        data.reg_port_id = ZERO_PORT_ID;
    }
    notifyBridgePortClose(ctx, data);
    const peer_slot_id = data.entangled_slot;
    data.entangled_slot = 0;
    if (peer_slot := getPortSlot(peer_slot_id)) {
        if (peer_data := peer_slot.data_ptr) {
            if (!peer_data.closed) {
                peer_data.entangled_slot = 0;
                peer_data.pending_close = true;
                if (peer_data.started) {
                    const target_ctx = peer_slot.ctx ?? ctx;
                    schedulePortFlush(target_ctx, peer_slot.port_obj, peer_data);
                }
            }
        }
    }
}

pub fn flushPendingMessagePortCloses(ctx: *JSContext) {
    if (g_port_slots.items.len <= 1) return;
    let i: usize = 1;
    while (i < g_port_slots.items.len) : (i += 1) {
        const slot = g_port_slots.items[i];
        if (!slot.active) continue;
        if (sctx := slot.ctx) {
            if (sctx != ctx) continue;
            if (peer_data := slot.data_ptr) {
                if (!peer_data.closed && peer_data.owner_win.tag == JS_TAG_OBJECT && !jsIsNull(peer_data.owner_win)) {
                    if (isBcWindowDetached(ctx, peer_data.owner_win)) {
                        closeMessagePortData(ctx, peer_data);
                        continue;
                    }
                }
                if (peer_data.started && !peer_data.closed) {
                    syncPendingCloseFromRegistry(peer_data);
                    if (peer_data.pending_close) {
                        schedulePortFlush(ctx, slot.port_obj, peer_data);
                    }
                }
            }
        }
    }
}

pub fn closeMessagePortsForWindow(ctx: *JSContext, win: JSValue) {
    if (win.tag != JS_TAG_OBJECT || jsIsNull(win)) return;
    if (g_port_slots.items.len <= 1) return;
    const win_key = win.u.uint64;
    let i: usize = 1;
    while (i < g_port_slots.items.len) : (i += 1) {
        const slot = g_port_slots.items[i];
        if (!slot.active) continue;
        if (sctx := slot.ctx) {
            if (sctx != ctx) continue;
            if (data := slot.data_ptr) {
                if (data.owner_win.tag == JS_TAG_OBJECT && !jsIsNull(data.owner_win) && data.owner_win.u.uint64 == win_key) {
                    closeMessagePortData(ctx, data);
                }
            }
        }
    }
}

@c fn qjs_capsurf_close_message_ports_for_window(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc >= 1) {
        closeMessagePortsForWindow(ctx, unsafe { argv[0] });
    }
    return jsUndefined();
}

pub fn closeMessagePortsForContext(ctx: *JSContext) {
    if (g_port_slots.items.len <= 1) return;
    const owner = ctxOwnerId(ctx);
    let i: usize = 1;
    while (i < g_port_slots.items.len) : (i += 1) {
        const slot = g_port_slots.items[i];
        if (!slot.active) continue;
        if (sctx := slot.ctx) {
            if (sctx != ctx) continue;
            if (data := slot.data_ptr) {
                if (data.owner_id != 0 && data.owner_id != owner) continue;
                closeMessagePortData(ctx, data);
            }
        }
    }
}

@c fn qjs_messageport_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_messageport_get_onmessage(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_messageport_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*MessagePortData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.onmessage);
}

fn syncEventHandlerSlot(ctx: *JSContext, target: JSValue, evt_name: []const u8, handler: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const set_slot = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_setEventHandlerSlot") };
    defer JS_FreeValue(ctx, set_slot);
    if (JS_IsFunction(ctx, set_slot)) {
        const msg_str = newJsStr(ctx, evt_name);
        let args: [3]JSValue = [target, msg_str, handler];
        const r = unsafe { JS_Call(ctx, set_slot, global, 3, @ptrCast(&args)) };
        JS_FreeValue(ctx, msg_str);
        if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
    }
}

@c fn qjs_messageport_set_onmessage(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_messageport_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*MessagePortData, @ptrCast(ptr.?)) };
    JS_FreeValue(ctx, data.onmessage);
    if (argc >= 1 && JS_IsFunction(ctx, unsafe { argv[0] })) {
        data.onmessage = JS_DupValue(ctx, unsafe { argv[0] });
    } else {
        data.onmessage = jsNull();
    }
    syncEventHandlerSlot(ctx, this_val, "message", data.onmessage);
    if (!data.started) {
        data.started = true;
        syncPendingCloseFromRegistry(data);
        schedulePortFlush(ctx, this_val, data);
    }
    return jsUndefined();
}

@c fn qjs_messageport_get_onmessageerror(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_messageport_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*MessagePortData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.onmessageerror);
}

@c fn qjs_messageport_set_onmessageerror(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_messageport_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*MessagePortData, @ptrCast(ptr.?)) };
    JS_FreeValue(ctx, data.onmessageerror);
    if (argc >= 1 && JS_IsFunction(ctx, unsafe { argv[0] })) {
        data.onmessageerror = JS_DupValue(ctx, unsafe { argv[0] });
    } else {
        data.onmessageerror = jsNull();
    }
    syncEventHandlerSlot(ctx, this_val, "messageerror", data.onmessageerror);
    return jsUndefined();
}

@c fn qjs_messageport_get_onclose(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_messageport_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*MessagePortData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.onclose);
}

@c fn qjs_messageport_set_onclose(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_messageport_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*MessagePortData, @ptrCast(ptr.?)) };
    JS_FreeValue(ctx, data.onclose);
    if (argc >= 1 && JS_IsFunction(ctx, unsafe { argv[0] })) {
        data.onclose = JS_DupValue(ctx, unsafe { argv[0] });
    } else {
        data.onclose = jsNull();
    }
    syncEventHandlerSlot(ctx, this_val, "close", data.onclose);
    return jsUndefined();
}

@c fn qjs_messageport_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_messageport_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*MessagePortData, @ptrCast(ptr.?)) };
    if (data.started) return jsUndefined();
    data.started = true;
    syncPendingCloseFromRegistry(data);
    schedulePortFlush(ctx, this_val, data);
    return jsUndefined();
}

@c fn qjs_messageport_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_messageport_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*MessagePortData, @ptrCast(ptr.?)) };
    if (data.closed) return jsUndefined();
    data.closed = true;
    for (item of data.queue.items) {
        JS_FreeValue(ctx, item.data);
        JS_FreeValue(ctx, item.ports);
    }
    data.queue.clearRetainingCapacity();

    if (data.reg_port_id != 0) {
        closeRegistryPort(data.reg_port_id);
        data.reg_port_id = ZERO_PORT_ID;
    }
    notifyBridgePortClose(ctx, data);

    const peer_slot_id = data.entangled_slot;
    data.entangled_slot = 0;
    if (slot := getPortSlot(peer_slot_id)) {
        if (peer_data := slot.data_ptr) {
            if (!peer_data.closed) {
                peer_data.entangled_slot = 0;
                peer_data.pending_close = true;
                if (peer_data.started) {
                    const target_ctx = slot.ctx ?? ctx;
                    schedulePortFlush(target_ctx, slot.port_obj, peer_data);
                }
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_messageport_postmessage(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_messageport_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*MessagePortData, @ptrCast(ptr.?)) };

    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'postMessage' on 'MessagePort': 1 argument required, but only 0 present.");
    }

    let transfer_list = jsUndefined();
    let include_ua = false;
    if (argc >= 2) {
        const opt = unsafe { argv[1] };
        if (!jsIsUndefined(opt) && !jsIsNull(opt)) {
            if (JS_IsArray(opt)) {
                transfer_list = JS_DupValue(ctx, opt);
            } else if (opt.tag == JS_TAG_OBJECT && !jsIsNull(opt)) {
                // Check Symbol.iterator first
                let is_iterable = false;
                const global = JS_GetGlobalObject(ctx);
                const sym_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Symbol") };
                const iter_sym = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
                if (!jsIsUndefined(iter_sym) && !jsIsException(iter_sym)) {
                    const iter_atom = JS_ValueToAtom(ctx, iter_sym);
                    const iter_fn = JS_GetProperty(ctx, opt, iter_atom);
                    is_iterable = JS_IsFunction(ctx, iter_fn);
                    JS_FreeValue(ctx, iter_fn);
                    JS_FreeAtom(ctx, iter_atom);
                }
                JS_FreeValue(ctx, iter_sym);
                JS_FreeValue(ctx, sym_ctor);
                JS_FreeValue(ctx, global);

                if (is_iterable) {
                    transfer_list = JS_DupValue(ctx, opt);
                } else {
                    const t_prop = unsafe { JS_GetPropertyStr(ctx, opt, "transfer") };
                    if (jsIsException(t_prop)) return jsException();
                    transfer_list = t_prop;
                    const ua_prop = unsafe { JS_GetPropertyStr(ctx, opt, "includeUserActivation") };
                    if (jsIsException(ua_prop)) {
                        JS_FreeValue(ctx, transfer_list);
                        return jsException();
                    }
                    include_ua = jsToBool(ctx, ua_prop);
                    JS_FreeValue(ctx, ua_prop);
                }
            } else {
                transfer_list = JS_DupValue(ctx, opt);
            }
        }
    }
    defer JS_FreeValue(ctx, transfer_list);

    const clone_res = structuredCloneInternal(ctx, unsafe { argv[0] }, transfer_list, this_val, jsUndefined());
    if (!clone_res.ok) return jsException();

    if (data.closed) {
        JS_FreeValue(ctx, clone_res.data);
        JS_FreeValue(ctx, clone_res.ports);
        return jsUndefined();
    }

    if (data.bridge_port_id > 0) {
        let payload_val = jsUndefined();
        const global = JS_GetGlobalObject(ctx);
        const enc_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_encodeForWorker") };
        if (JS_IsFunction(ctx, enc_fn)) {
            let enc_args: [1]JSValue = [clone_res.data];
            let enc_res = unsafe { JS_Call(ctx, enc_fn, global, 1, @ptrCast(&enc_args)) };
            if (jsIsException(enc_res)) {
                clearPendingException(ctx);
                enc_res = jsUndefined();
            }
            payload_val = enc_res;
        }
        JS_FreeValue(ctx, enc_fn);
        JS_FreeValue(ctx, global);

        if (jsIsUndefined(payload_val)) {
            let json_val = JS_JSONStringify(ctx, clone_res.data, jsUndefined(), jsUndefined());
            if (jsIsException(json_val)) {
                clearPendingException(ctx);
                json_val = newJsStr(ctx, "null");
            } else if (jsIsUndefined(json_val)) {
                json_val = newJsStr(ctx, "null");
            }
            payload_val = json_val;
        }
        callBridgePortPost(ctx, data.bridge_worker_id, data.bridge_port_id, false, payload_val);
        JS_FreeValue(ctx, payload_val);
        JS_FreeValue(ctx, clone_res.data);
        JS_FreeValue(ctx, clone_res.ports);
        return jsUndefined();
    }

    if (slot := getPortSlot(data.entangled_slot)) {
        if (peer_data := slot.data_ptr) {
            if (!peer_data.closed) {
                peer_data.queue.push(QueuedPortMessage{
                    data: clone_res.data,
                    ports: clone_res.ports,
                    include_ua: include_ua,
                }) catch {
                    JS_FreeValue(ctx, clone_res.data);
                    JS_FreeValue(ctx, clone_res.ports);
                    return webidlThrowTypeError(ctx, "Out of memory");
                };
                if (peer_data.started) {
                    const target_ctx = slot.ctx ?? ctx;
                    schedulePortFlush(target_ctx, slot.port_obj, peer_data);
                }
                return jsUndefined();
            }
        }
    }

    JS_FreeValue(ctx, clone_res.data);
    JS_FreeValue(ctx, clone_res.ports);
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// MessageChannel Data & Constructor
// ---------------------------------------------------------------------------

struct MessageChannelData {
    port1: JSValue,
    port2: JSValue,
}

@c fn qjs_messagechannel_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_messagechannel_class_id)) {
        const data = unsafe { @as(*MessageChannelData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.port1);
        JS_FreeValueRT(rt, data.port2);
        // QuickJS opaque MessageChannelData freed by GC finalizer.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_messagechannel_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_messagechannel_class_id)) {
        const data = unsafe { @as(*MessageChannelData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.port1, mark_func);
        JS_MarkValue(rt, data.port2, mark_func);
    }
}

@c fn qjs_messagechannel_get_port1(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_messagechannel_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*MessageChannelData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.port1);
}

@c fn qjs_messagechannel_get_port2(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_messagechannel_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*MessageChannelData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.port2);
}

@c fn qjs_messagechannel_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'MessageChannel': Please use the 'new' operator.");
    }
    const obj = JS_NewObjectClass(ctx, g_messagechannel_class_id);
    if (jsIsException(obj)) return obj;

    const nt_proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (!jsIsUndefined(nt_proto) && !jsIsException(nt_proto) && nt_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);

    const p1 = createInternalMessagePort(ctx);
    if (jsIsException(p1)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }
    const p2 = createInternalMessagePort(ctx);
    if (jsIsException(p2)) {
        JS_FreeValue(ctx, p1);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const ptr1 = JS_GetOpaque(p1, g_messageport_class_id);
    const ptr2 = JS_GetOpaque(p2, g_messageport_class_id);
    if (ptr1 != null && ptr2 != null) {
        const d1 = unsafe { @as(*MessagePortData, @ptrCast(ptr1.?)) };
        const d2 = unsafe { @as(*MessagePortData, @ptrCast(ptr2.?)) };
        d1.entangled_slot = d2.slot_id;
        d2.entangled_slot = d1.slot_id;
        const owner = ctxOwnerId(ctx);
        d1.owner_id = owner;
        d2.owner_id = owner;
        const pair_opt = g_mp_registry.createEntangledMessagePortPair(owner) catch null;
        if (pair := pair_opt) {
            d1.reg_port_id = pair.port1;
            d2.reg_port_id = pair.port2;
        }
    }

    // QuickJS opaque MessageChannelData owned by JS GC finalizer.
    let data = unsafe { std.heap.c_allocator.create(MessageChannelData) } catch {
        JS_FreeValue(ctx, p1);
        JS_FreeValue(ctx, p2);
        JS_FreeValue(ctx, obj);
        return webidlThrowTypeError(ctx, "Out of memory");
    };
    data.* = MessageChannelData{
        port1: p1,
        port2: p2,
    };
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

// ---------------------------------------------------------------------------
// Structured Clone Engine (with memo, transferList, ArrayBuffer & MessagePort)
// ---------------------------------------------------------------------------

struct ClonePair {
    key_ptr: u64,
    val: JSValue,
}

struct PortTransferPair {
    orig: JSValue,
    cloned: JSValue,
}

struct CloneResult {
    ok: bool,
    data: JSValue,
    ports: JSValue,
}

struct CloneState {
    ctx: *JSContext,
    memo: ManagedVec<ClonePair>,
    transfer_map: ManagedVec<ClonePair>,
    transferred_ports: ManagedVec<JSValue>,
    port_transfers: ManagedVec<PortTransferPair>,
}

fn findClonePair(list: *ManagedVec<ClonePair>, key_ptr: u64): (*ClonePair)? {
    let i: usize = 0;
    while (i < list.items.len) : (i += 1) {
        if (list.items[i].key_ptr == key_ptr) return &list.items[i];
    }
    return null;
}

fn freeCloneState(state: *CloneState) {
    for (entry of state.memo.items) {
        JS_FreeValue(state.ctx, entry.val);
    }
    state.memo.deinit();
    for (entry of state.transfer_map.items) {
        JS_FreeValue(state.ctx, entry.val);
    }
    state.transfer_map.deinit();
    for (p of state.transferred_ports.items) {
        JS_FreeValue(state.ctx, p);
    }
    state.transferred_ports.deinit();
    for (pt of state.port_transfers.items) {
        JS_FreeValue(state.ctx, pt.orig);
        JS_FreeValue(state.ctx, pt.cloned);
    }
    state.port_transfers.deinit();
}

fn copyArrayBufferPreservingResizable(ctx: *JSContext, ab: JSValue, ab_ptr: [*]u8!, ab_len: usize): JSValue {
    const res_val = unsafe { JS_GetPropertyStr(ctx, ab, "resizable") };
    let is_resizable = false;
    if (jsIsException(res_val)) {
        clearPendingException(ctx);
    } else {
        is_resizable = jsToBool(ctx, res_val);
        JS_FreeValue(ctx, res_val);
    }
    if (is_resizable) {
        const mbl_val = unsafe { JS_GetPropertyStr(ctx, ab, "maxByteLength") };
        if (jsIsException(mbl_val)) {
            clearPendingException(ctx);
        } else {
            const global = JS_GetGlobalObject(ctx);
            const ab_ctor = unsafe { JS_GetPropertyStr(ctx, global, "ArrayBuffer") };
            const opts = JS_NewObject(ctx);
            * = unsafe { JS_SetPropertyStr(ctx, opts, "maxByteLength", mbl_val) };
            let args: [2]JSValue = [jsInt(@intCast(ab_len)), opts];
            const copy = unsafe { JS_CallConstructor(ctx, ab_ctor, 2, @ptrCast(&args)) };
            JS_FreeValue(ctx, opts);
            JS_FreeValue(ctx, ab_ctor);
            JS_FreeValue(ctx, global);
            if (jsIsException(copy)) return jsException();
            if (ab_len > 0) {
                let dst_len: usize = 0;
                let dst_ptr = JS_GetArrayBuffer(ctx, &dst_len, copy);
                if (dst_ptr != null && dst_len >= ab_len) {
                    unsafe {
                        let k: usize = 0;
                        while (k < ab_len) : (k += 1) {
                            dst_ptr.?[k] = ab_ptr[k];
                        }
                    }
                }
            }
            return copy;
        }
    }
    if (ab_len == 0) {
        let empty: [1]u8 = [0];
        return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&empty), 0) };
    }
    return JS_NewArrayBufferCopy(ctx, ab_ptr, ab_len);
}

fn isSharedArrayBufferJS(ctx: *JSContext, v: JSValue): bool {
    if (v.tag != JS_TAG_OBJECT) return false;
    if (isInstanceOfGlobal(ctx, v, "SharedArrayBuffer")) return true;
    const g_val = unsafe { JS_GetPropertyStr(ctx, v, "growable") };
    if (jsIsException(g_val)) {
        clearPendingException(ctx);
        return false;
    }
    const is_growable = g_val.tag == JS_TAG_BOOL && jsToBool(ctx, g_val);
    JS_FreeValue(ctx, g_val);
    return is_growable;
}

fn isResizableArrayBufferJS(ctx: *JSContext, ab: JSValue): bool {
    const res_val = unsafe { JS_GetPropertyStr(ctx, ab, "resizable") };
    if (jsIsException(res_val)) {
        clearPendingException(ctx);
        return false;
    }
    const r = jsToBool(ctx, res_val);
    JS_FreeValue(ctx, res_val);
    return r;
}

fn getArrayBufferByteLenJS(ctx: *JSContext, ab: JSValue): usize {
    let len: usize = 0;
    if (JS_GetArrayBuffer(ctx, &len, ab) == null) {
        clearPendingException(ctx);
        return 0;
    }
    return len;
}

fn detachAndCopyArrayBuffer(ctx: *JSContext, ab: JSValue): JSValue {
    let ab_len: usize = 0;
    const ab_ptr = JS_GetArrayBuffer(ctx, &ab_len, ab);
    if (ab_ptr == null) {
        clearPendingException(ctx);
        return webidlThrowDOMException(ctx, "ArrayBuffer is already detached.", "DataCloneError");
    }
    const copy = copyArrayBufferPreservingResizable(ctx, ab, ab_ptr.?, ab_len);
    if (!jsIsException(copy)) {
        JS_DetachArrayBuffer(ctx, ab);
    }
    return copy;
}

fn cloneValueRec(state: *CloneState, v: JSValue, depth: usize): JSValue {
    const ctx = state.ctx;
    if (depth > 2048) {
        return webidlThrowDOMException(ctx, "Maximum structuredClone depth exceeded.", "DataCloneError");
    }

    if (v.tag == JS_TAG_NULL || v.tag == JS_TAG_UNDEFINED || v.tag == JS_TAG_BOOL || v.tag == JS_TAG_INT || v.tag == JS_TAG_FLOAT64 || v.tag == JS_TAG_STRING || v.tag == JS_TAG_BIG_INT_VAL || v.tag == JS_TAG_SHORT_BIG_INT_VAL) {
        return JS_DupValue(ctx, v);
    }
    if (v.tag == JS_TAG_SYMBOL_VAL || JS_IsFunction(ctx, v)) {
        return webidlThrowDOMException(ctx, "Failed to clone value of non-cloneable type.", "DataCloneError");
    }
    if (v.tag != JS_TAG_OBJECT) {
        return webidlThrowDOMException(ctx, "Failed to clone unsupported value.", "DataCloneError");
    }

    const alloc = std.heap.c_allocator;
    const key = v.u.uint64;

    if (tentry := findClonePair(&state.transfer_map, key)) {
        if (!jsIsNull(tentry.val)) {
            return JS_DupValue(ctx, tentry.val);
        }
        const transferred = detachAndCopyArrayBuffer(ctx, v);
        if (jsIsException(transferred)) return jsException();
        tentry.val = JS_DupValue(ctx, transferred);
        return transferred;
    }

    if (mentry := findClonePair(&state.memo, key)) {
        return JS_DupValue(ctx, mentry.val);
    }

    if (JS_GetOpaque(v, g_messageport_class_id) != null) {
        return webidlThrowDOMException(ctx, "MessagePort must be in transfer list to be cloned.", "DataCloneError");
    }

    if (isSharedArrayBufferJS(ctx, v)) {
        return webidlThrowDOMException(ctx, "SharedArrayBuffer cannot be cloned.", "DataCloneError");
    }
    if (isInstanceOfGlobal(ctx, v, "URL") || isInstanceOfGlobal(ctx, v, "URLSearchParams")) {
        return webidlThrowDOMException(ctx, "URL and URLSearchParams objects cannot be cloned.", "DataCloneError");
    }
    if (isInstanceOfGlobal(ctx, v, "Response") || isInstanceOfGlobal(ctx, v, "Request") || isInstanceOfGlobal(ctx, v, "Headers") || isInstanceOfGlobal(ctx, v, "Node")) {
        return webidlThrowDOMException(ctx, "Platform object cannot be cloned.", "DataCloneError");
    }
    {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const wasm_ns = unsafe { JS_GetPropertyStr(ctx, global, "WebAssembly") };
        defer JS_FreeValue(ctx, wasm_ns);
        if (wasm_ns.tag == JS_TAG_OBJECT) {
            const mod_ctor = unsafe { JS_GetPropertyStr(ctx, wasm_ns, "Module") };
            defer JS_FreeValue(ctx, mod_ctor);
            if (isInstanceOfCtor(ctx, v, mod_ctor)) {
                return webidlThrowDOMException(ctx, "WebAssembly.Module cannot be cloned.", "DataCloneError");
            }
        }
    }

    // ArrayBuffer
    if (JS_IsArrayBuffer(v)) {
        let ab_len: usize = 0;
        const ab_ptr = JS_GetArrayBuffer(ctx, &ab_len, v);
        if (ab_ptr == null) {
            clearPendingException(ctx);
            return webidlThrowDOMException(ctx, "Cannot clone a detached ArrayBuffer.", "DataCloneError");
        }
        const copy = copyArrayBufferPreservingResizable(ctx, v, ab_ptr.?, ab_len);
        if (jsIsException(copy)) return jsException();
        state.memo.push(ClonePair{ key_ptr: key, val: JS_DupValue(ctx, copy) }) catch {};
        return copy;
    }

    // DataView
    if (JS_IsDataView(v)) {
        const bl_val = unsafe { JS_GetPropertyStr(ctx, v, "byteLength") };
        if (jsIsException(bl_val)) {
            clearPendingException(ctx);
            return webidlThrowDOMException(ctx, "Cannot clone an out-of-bounds or detached DataView.", "DataCloneError");
        }
        let byte_len_i32: i32 = 0;
        * = JS_ToInt32(ctx, &byte_len_i32, bl_val);
        JS_FreeValue(ctx, bl_val);

        const bo_val = unsafe { JS_GetPropertyStr(ctx, v, "byteOffset") };
        if (jsIsException(bo_val)) {
            clearPendingException(ctx);
            return webidlThrowDOMException(ctx, "Cannot clone an out-of-bounds or detached DataView.", "DataCloneError");
        }
        let offset_i32: i32 = 0;
        * = JS_ToInt32(ctx, &offset_i32, bo_val);
        JS_FreeValue(ctx, bo_val);

        const view_ab = unsafe { JS_GetPropertyStr(ctx, v, "buffer") };
        if (jsIsException(view_ab)) {
            clearPendingException(ctx);
            return webidlThrowDOMException(ctx, "Cannot clone DataView buffer.", "DataCloneError");
        }
        defer JS_FreeValue(ctx, view_ab);
        if (isSharedArrayBufferJS(ctx, view_ab)) {
            return webidlThrowDOMException(ctx, "SharedArrayBuffer cannot be cloned.", "DataCloneError");
        }
        const orig_ab_len = getArrayBufferByteLenJS(ctx, view_ab);
        const orig_resizable = isResizableArrayBufferJS(ctx, view_ab);
        const offset: usize = if (offset_i32 < 0) 0 else @intCast(offset_i32);
        const byte_len: usize = if (byte_len_i32 < 0) 0 else @intCast(byte_len_i32);

        const cloned_buf = cloneValueRec(state, view_ab, depth + 1);
        if (jsIsException(cloned_buf)) return jsException();
        defer JS_FreeValue(ctx, cloned_buf);

        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const dv_ctor = unsafe { JS_GetPropertyStr(ctx, global, "DataView") };
        defer JS_FreeValue(ctx, dv_ctor);

        let dv = jsUndefined();
        if (orig_resizable && offset + byte_len == orig_ab_len) {
            if (offset == 0) {
                let args: [1]JSValue = [cloned_buf];
                dv = unsafe { JS_CallConstructor(ctx, dv_ctor, 1, @ptrCast(&args)) };
            } else {
                let args: [2]JSValue = [cloned_buf, jsInt(@intCast(offset))];
                dv = unsafe { JS_CallConstructor(ctx, dv_ctor, 2, @ptrCast(&args)) };
            }
        } else {
            let args: [3]JSValue = [cloned_buf, jsInt(@intCast(offset)), jsInt(@intCast(byte_len))];
            dv = unsafe { JS_CallConstructor(ctx, dv_ctor, 3, @ptrCast(&args)) };
        }
        if (jsIsException(dv)) return jsException();
        state.memo.push(ClonePair{ key_ptr: key, val: JS_DupValue(ctx, dv) }) catch {};
        return dv;
    }

    // TypedArray
    if (JS_GetTypedArrayType(v) >= 0) {
        let offset: usize = 0;
        let byte_len: usize = 0;
        let bpe: usize = 0;
        const view_ab = JS_GetTypedArrayBuffer(ctx, v, &offset, &byte_len, &bpe);
        if (jsIsException(view_ab)) {
            clearPendingException(ctx);
            return webidlThrowDOMException(ctx, "Cannot clone an out-of-bounds or detached TypedArray.", "DataCloneError");
        }
        defer JS_FreeValue(ctx, view_ab);
        if (isSharedArrayBufferJS(ctx, view_ab)) {
            return webidlThrowDOMException(ctx, "SharedArrayBuffer cannot be cloned.", "DataCloneError");
        }
        const orig_ab_len = getArrayBufferByteLenJS(ctx, view_ab);
        const orig_resizable = isResizableArrayBufferJS(ctx, view_ab);

        const cloned_buf = cloneValueRec(state, view_ab, depth + 1);
        if (jsIsException(cloned_buf)) return jsException();
        defer JS_FreeValue(ctx, cloned_buf);

        const ctor = unsafe { JS_GetPropertyStr(ctx, v, "constructor") };
        defer JS_FreeValue(ctx, ctor);
        const count = if (bpe > 0) byte_len / bpe else byte_len;

        let ta = jsUndefined();
        if (orig_resizable && offset + byte_len == orig_ab_len) {
            if (offset == 0) {
                let args: [1]JSValue = [cloned_buf];
                ta = unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args)) };
            } else {
                let args: [2]JSValue = [cloned_buf, jsInt(@intCast(offset))];
                ta = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args)) };
            }
        } else {
            let args: [3]JSValue = [cloned_buf, jsInt(@intCast(offset)), jsInt(@intCast(count))];
            ta = unsafe { JS_CallConstructor(ctx, ctor, 3, @ptrCast(&args)) };
        }
        if (jsIsException(ta)) return jsException();
        state.memo.push(ClonePair{ key_ptr: key, val: JS_DupValue(ctx, ta) }) catch {};
        return ta;
    }

    // Date
    if (JS_IsDate(v)) {
        const get_time = unsafe { JS_GetPropertyStr(ctx, v, "getTime") };
        defer JS_FreeValue(ctx, get_time);
        let empty_args: [0]JSValue = [];
        const ts_val = unsafe { JS_Call(ctx, get_time, v, 0, @ptrCast(&empty_args)) };
        if (jsIsException(ts_val)) return jsException();
        let ms: f64 = 0.0;
        * = JS_ToFloat64(ctx, &ms, ts_val);
        JS_FreeValue(ctx, ts_val);
        const d = JS_NewDate(ctx, ms);
        if (jsIsException(d)) return jsException();
        state.memo.push(ClonePair{ key_ptr: key, val: JS_DupValue(ctx, d) }) catch {};
        return d;
    }

    // RegExp
    if (JS_IsRegExp(v)) {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const re_ctor = unsafe { JS_GetPropertyStr(ctx, global, "RegExp") };
        defer JS_FreeValue(ctx, re_ctor);
        const src = unsafe { JS_GetPropertyStr(ctx, v, "source") };
        const flags = unsafe { JS_GetPropertyStr(ctx, v, "flags") };
        let args: [2]JSValue = [src, flags];
        const re = unsafe { JS_CallConstructor(ctx, re_ctor, 2, @ptrCast(&args)) };
        JS_FreeValue(ctx, src);
        JS_FreeValue(ctx, flags);
        if (jsIsException(re)) {
            return jsException();
        }
        * = unsafe { JS_SetPropertyStr(ctx, re, "lastIndex", jsInt(0)) };
        state.memo.push(ClonePair{ key_ptr: key, val: JS_DupValue(ctx, re) }) catch {};
        return re;
    }

    // Map
    if (JS_IsMap(v)) {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const map_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Map") };
        defer JS_FreeValue(ctx, map_ctor);
        let empty_args: [0]JSValue = [];
        const m = unsafe { JS_CallConstructor(ctx, map_ctor, 0, @ptrCast(&empty_args)) };
        if (jsIsException(m)) return jsException();
        state.memo.push(ClonePair{ key_ptr: key, val: JS_DupValue(ctx, m) }) catch {};

        const arr_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Array") };
        defer JS_FreeValue(ctx, arr_ctor);
        const from_fn = unsafe { JS_GetPropertyStr(ctx, arr_ctor, "from") };
        defer JS_FreeValue(ctx, from_fn);
        const entries_fn = unsafe { JS_GetPropertyStr(ctx, v, "entries") };
        defer JS_FreeValue(ctx, entries_fn);
        const it = unsafe { JS_Call(ctx, entries_fn, v, 0, @ptrCast(&empty_args)) };
        if (jsIsException(it)) {
            JS_FreeValue(ctx, m);
            return jsException();
        }
        let from_args: [1]JSValue = [it];
        const pairs = unsafe { JS_Call(ctx, from_fn, arr_ctor, 1, @ptrCast(&from_args)) };
        JS_FreeValue(ctx, it);
        if (jsIsException(pairs)) {
            JS_FreeValue(ctx, m);
            return jsException();
        }
        defer JS_FreeValue(ctx, pairs);

        const len_val = unsafe { JS_GetPropertyStr(ctx, pairs, "length") };
        let plen: i32 = 0;
        * = JS_ToInt32(ctx, &plen, len_val);
        JS_FreeValue(ctx, len_val);

        const set_fn = unsafe { JS_GetPropertyStr(ctx, m, "set") };
        defer JS_FreeValue(ctx, set_fn);

        let i: i32 = 0;
        while (i < plen) : (i += 1) {
            const pair = JS_GetPropertyUint32(ctx, pairs, @intCast(i));
            const mk = JS_GetPropertyUint32(ctx, pair, 0);
            const mv = JS_GetPropertyUint32(ctx, pair, 1);
            JS_FreeValue(ctx, pair);
            const ck = cloneValueRec(state, mk, depth + 1);
            JS_FreeValue(ctx, mk);
            if (jsIsException(ck)) {
                JS_FreeValue(ctx, mv);
                JS_FreeValue(ctx, m);
                return jsException();
            }
            const cv = cloneValueRec(state, mv, depth + 1);
            JS_FreeValue(ctx, mv);
            if (jsIsException(cv)) {
                JS_FreeValue(ctx, ck);
                JS_FreeValue(ctx, m);
                return jsException();
            }
            let set_args: [2]JSValue = [ck, cv];
            const sr = unsafe { JS_Call(ctx, set_fn, m, 2, @ptrCast(&set_args)) };
            JS_FreeValue(ctx, ck);
            JS_FreeValue(ctx, cv);
            if (jsIsException(sr)) {
                JS_FreeValue(ctx, m);
                return jsException();
            }
            JS_FreeValue(ctx, sr);
        }
        return m;
    }

    // Set
    if (JS_IsSet(v)) {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const set_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Set") };
        defer JS_FreeValue(ctx, set_ctor);
        let empty_args: [0]JSValue = [];
        const s = unsafe { JS_CallConstructor(ctx, set_ctor, 0, @ptrCast(&empty_args)) };
        if (jsIsException(s)) return jsException();
        state.memo.push(ClonePair{ key_ptr: key, val: JS_DupValue(ctx, s) }) catch {};

        const arr_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Array") };
        defer JS_FreeValue(ctx, arr_ctor);
        const from_fn = unsafe { JS_GetPropertyStr(ctx, arr_ctor, "from") };
        defer JS_FreeValue(ctx, from_fn);
        const vals_fn = unsafe { JS_GetPropertyStr(ctx, v, "values") };
        defer JS_FreeValue(ctx, vals_fn);
        const it = unsafe { JS_Call(ctx, vals_fn, v, 0, @ptrCast(&empty_args)) };
        if (jsIsException(it)) {
            JS_FreeValue(ctx, s);
            return jsException();
        }
        let from_args: [1]JSValue = [it];
        const elems = unsafe { JS_Call(ctx, from_fn, arr_ctor, 1, @ptrCast(&from_args)) };
        JS_FreeValue(ctx, it);
        if (jsIsException(elems)) {
            JS_FreeValue(ctx, s);
            return jsException();
        }
        defer JS_FreeValue(ctx, elems);

        const len_val = unsafe { JS_GetPropertyStr(ctx, elems, "length") };
        let slen: i32 = 0;
        * = JS_ToInt32(ctx, &slen, len_val);
        JS_FreeValue(ctx, len_val);

        const add_fn = unsafe { JS_GetPropertyStr(ctx, s, "add") };
        defer JS_FreeValue(ctx, add_fn);

        let i: i32 = 0;
        while (i < slen) : (i += 1) {
            const sv = JS_GetPropertyUint32(ctx, elems, @intCast(i));
            const cv = cloneValueRec(state, sv, depth + 1);
            JS_FreeValue(ctx, sv);
            if (jsIsException(cv)) {
                JS_FreeValue(ctx, s);
                return jsException();
            }
            let add_args: [1]JSValue = [cv];
            const ar = unsafe { JS_Call(ctx, add_fn, s, 1, @ptrCast(&add_args)) };
            JS_FreeValue(ctx, cv);
            if (jsIsException(ar)) {
                JS_FreeValue(ctx, s);
                return jsException();
            }
            JS_FreeValue(ctx, ar);
        }
        return s;
    }

    // Array
    if (JS_IsArray(v)) {
        const arr = JS_NewArray(ctx);
        if (jsIsException(arr)) return jsException();
        const len_val = unsafe { JS_GetPropertyStr(ctx, v, "length") };
        * = unsafe { JS_SetPropertyStr(ctx, arr, "length", len_val) };
        state.memo.push(ClonePair{ key_ptr: key, val: JS_DupValue(ctx, arr) }) catch {};

        let ptab: [*]JSPropertyEnum!? = null;
        let plen: u32 = 0;
        if (JS_GetOwnPropertyNames(ctx, &ptab, &plen, v, JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) < 0) {
            JS_FreeValue(ctx, arr);
            return jsException();
        }
        defer JS_FreePropertyEnum(ctx, ptab, plen);

        let i: u32 = 0;
        while (i < plen) : (i += 1) {
            const atom = unsafe { ptab.?[i].atom };
            const prop_val = JS_GetProperty(ctx, v, atom);
            if (jsIsException(prop_val)) {
                JS_FreeValue(ctx, arr);
                return jsException();
            }
            const cloned_prop = cloneValueRec(state, prop_val, depth + 1);
            JS_FreeValue(ctx, prop_val);
            if (jsIsException(cloned_prop)) {
                JS_FreeValue(ctx, arr);
                return jsException();
            }
            * = JS_DefinePropertyValue(ctx, arr, atom, cloned_prop, JS_PROP_C_W_E);
        }
        return arr;
    }

    // Blob / File
    const cloned_blob = cloneBlobOrFileJS(ctx, v);
    if (!jsIsUndefined(cloned_blob)) {
        if (jsIsException(cloned_blob)) return jsException();
        state.memo.push(ClonePair{ key_ptr: key, val: JS_DupValue(ctx, cloned_blob) }) catch {};
        return cloned_blob;
    }

    // FileList
    if (isInstanceOfGlobal(ctx, v, "FileList")) {
        const len_val = unsafe { JS_GetPropertyStr(ctx, v, "length") };
        let fl_len: i32 = 0;
        * = JS_ToInt32(ctx, &fl_len, len_val);
        JS_FreeValue(ctx, len_val);
        let cloned_files = ManagedVec<JSValue>.init(alloc);
        defer {
            for (cf of cloned_files.items) {
                JS_FreeValue(ctx, cf);
            }
        }
        let fi: i32 = 0;
        while (fi < fl_len) : (fi += 1) {
            const fv = JS_GetPropertyUint32(ctx, v, @intCast(fi));
            const cfv = cloneValueRec(state, fv, depth + 1);
            JS_FreeValue(ctx, fv);
            if (jsIsException(cfv)) return jsException();
            cloned_files.push(cfv) catch {
                JS_FreeValue(ctx, cfv);
            };
        }
        const fl = createFileListJS(ctx, cloned_files.items);
        if (jsIsException(fl)) return jsException();
        state.memo.push(ClonePair{ key_ptr: key, val: JS_DupValue(ctx, fl) }) catch {};
        return fl;
    }

    // ImageBitmap
    const ib_cid = getImageBitmapClassId();
    if (ib_cid != 0 && JS_GetOpaque(v, ib_cid) != null) {
        const ib_clone = cloneImageBitmapJS(ctx, v);
        if (jsIsException(ib_clone)) return jsException();
        state.memo.push(ClonePair{ key_ptr: key, val: JS_DupValue(ctx, ib_clone) }) catch {};
        return ib_clone;
    }

    // ImageData
    if (isInstanceOfGlobal(ctx, v, "ImageData")) {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const ctor = unsafe { JS_GetPropertyStr(ctx, global, "ImageData") };
        defer JS_FreeValue(ctx, ctor);
        if (JS_IsFunction(ctx, ctor)) {
            const raw_data = unsafe { JS_GetPropertyStr(ctx, v, "data") };
            if (jsIsException(raw_data)) return jsException();
            const cloned_data = cloneValueRec(state, raw_data, depth + 1);
            JS_FreeValue(ctx, raw_data);
            if (jsIsException(cloned_data)) return jsException();
            defer JS_FreeValue(ctx, cloned_data);

            const w_val = unsafe { JS_GetPropertyStr(ctx, v, "width") };
            const h_val = unsafe { JS_GetPropertyStr(ctx, v, "height") };
            let args: [3]JSValue = [cloned_data, w_val, h_val];
            const img = unsafe { JS_CallConstructor(ctx, ctor, 3, @ptrCast(&args)) };
            JS_FreeValue(ctx, w_val);
            JS_FreeValue(ctx, h_val);
            if (jsIsException(img)) return jsException();
            state.memo.push(ClonePair{ key_ptr: key, val: JS_DupValue(ctx, img) }) catch {};
            return img;
        }
    }

    // DOMRect / DOMRectReadOnly (x/y/width/height/top/left/right/bottom are prototype getters)
    {
        const is_dr = isInstanceOfGlobal(ctx, v, "DOMRect");
        const is_drro = !is_dr && isInstanceOfGlobal(ctx, v, "DOMRectReadOnly");
        if (is_dr || is_drro) {
            const global = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, global);
            const ctor = if (is_dr) unsafe { JS_GetPropertyStr(ctx, global, "DOMRect") } else unsafe { JS_GetPropertyStr(ctx, global, "DOMRectReadOnly") };
            defer JS_FreeValue(ctx, ctor);
            if (JS_IsFunction(ctx, ctor)) {
                const xv = unsafe { JS_GetPropertyStr(ctx, v, "x") };
                if (jsIsException(xv)) return jsException();
                const yv = unsafe { JS_GetPropertyStr(ctx, v, "y") };
                if (jsIsException(yv)) {
                    JS_FreeValue(ctx, xv);
                    return jsException();
                }
                const wv = unsafe { JS_GetPropertyStr(ctx, v, "width") };
                if (jsIsException(wv)) {
                    JS_FreeValue(ctx, xv);
                    JS_FreeValue(ctx, yv);
                    return jsException();
                }
                const hv = unsafe { JS_GetPropertyStr(ctx, v, "height") };
                if (jsIsException(hv)) {
                    JS_FreeValue(ctx, xv);
                    JS_FreeValue(ctx, yv);
                    JS_FreeValue(ctx, wv);
                    return jsException();
                }
                let args: [4]JSValue = [xv, yv, wv, hv];
                const rect = unsafe { JS_CallConstructor(ctx, ctor, 4, @ptrCast(&args)) };
                JS_FreeValue(ctx, xv);
                JS_FreeValue(ctx, yv);
                JS_FreeValue(ctx, wv);
                JS_FreeValue(ctx, hv);
                if (jsIsException(rect)) return jsException();
                state.memo.push(ClonePair{ key_ptr: key, val: JS_DupValue(ctx, rect) }) catch {};
                return rect;
            }
        }
    }

    // DOMException
    if (isInstanceOfGlobal(ctx, v, "DOMException")) {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const ctor = unsafe { JS_GetPropertyStr(ctx, global, "DOMException") };
        defer JS_FreeValue(ctx, ctor);
        const msg = unsafe { JS_GetPropertyStr(ctx, v, "message") };
        const name = unsafe { JS_GetPropertyStr(ctx, v, "name") };
        let args: [2]JSValue = [msg, name];
        const de = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args)) };
        JS_FreeValue(ctx, msg);
        JS_FreeValue(ctx, name);
        if (jsIsException(de)) return jsException();
        state.memo.push(ClonePair{ key_ptr: key, val: JS_DupValue(ctx, de) }) catch {};
        return de;
    }

    // Error
    if (JS_IsError(v)) {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const name_val = unsafe { JS_GetPropertyStr(ctx, v, "name") };
        let err_ctor = jsUndefined();
        if (name_val.tag == JS_TAG_STRING) {
            let nlen: usize = 0;
            if (nptr := JS_ToCStringLen2(ctx, &nlen, name_val, 0)) {
                err_ctor = unsafe { JS_GetPropertyStr(ctx, global, @ptrCast(nptr)) };
                JS_FreeCString(ctx, nptr);
            }
        }
        if (!JS_IsFunction(ctx, err_ctor)) {
            JS_FreeValue(ctx, err_ctor);
            err_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Error") };
        }
        JS_FreeValue(ctx, name_val);

        const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
        defer JS_FreeValue(ctx, obj_ctor);
        const obj_proto = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "prototype") };
        defer JS_FreeValue(ctx, obj_proto);
        const has_own_fn = unsafe { JS_GetPropertyStr(ctx, obj_proto, "hasOwnProperty") };
        defer JS_FreeValue(ctx, has_own_fn);

        let has_msg = false;
        let has_cause = false;
        if (JS_IsFunction(ctx, has_own_fn)) {
            const msg_key = JS_NewStringLen(ctx, "message", 7);
            let hm_args: [1]JSValue = [msg_key];
            const hm_res = unsafe { JS_Call(ctx, has_own_fn, v, 1, @ptrCast(&hm_args)) };
            JS_FreeValue(ctx, msg_key);
            if (!jsIsException(hm_res)) {
                has_msg = jsToBool(ctx, hm_res);
                JS_FreeValue(ctx, hm_res);
            } else {
                clearPendingException(ctx);
            }

            const cause_key = JS_NewStringLen(ctx, "cause", 5);
            let hc_args: [1]JSValue = [cause_key];
            const hc_res = unsafe { JS_Call(ctx, has_own_fn, v, 1, @ptrCast(&hc_args)) };
            JS_FreeValue(ctx, cause_key);
            if (!jsIsException(hc_res)) {
                has_cause = jsToBool(ctx, hc_res);
                JS_FreeValue(ctx, hc_res);
            } else {
                clearPendingException(ctx);
            }
        }

        let err_obj = jsUndefined();
        if (has_msg) {
            const msg_val = unsafe { JS_GetPropertyStr(ctx, v, "message") };
            if (jsIsException(msg_val)) {
                JS_FreeValue(ctx, err_ctor);
                return jsException();
            }
            let args: [1]JSValue = [msg_val];
            err_obj = unsafe { JS_CallConstructor(ctx, err_ctor, 1, @ptrCast(&args)) };
            JS_FreeValue(ctx, msg_val);
        } else {
            let empty_args: [0]JSValue = [];
            err_obj = unsafe { JS_CallConstructor(ctx, err_ctor, 0, @ptrCast(&empty_args)) };
        }
        JS_FreeValue(ctx, err_ctor);
        if (jsIsException(err_obj)) return jsException();
        state.memo.push(ClonePair{ key_ptr: key, val: JS_DupValue(ctx, err_obj) }) catch {};

        if (has_cause) {
            const cause_val = unsafe { JS_GetPropertyStr(ctx, v, "cause") };
            if (jsIsException(cause_val)) {
                JS_FreeValue(ctx, err_obj);
                return jsException();
            }
            const cloned_cause = cloneValueRec(state, cause_val, depth + 1);
            JS_FreeValue(ctx, cause_val);
            if (jsIsException(cloned_cause)) {
                JS_FreeValue(ctx, err_obj);
                return jsException();
            }
            * = unsafe { JS_DefinePropertyValueStr(ctx, err_obj, "cause", cloned_cause, 1 | 2) };
        }
        return err_obj;
    }

    // Boxed primitives (Boolean, String, Number, BigInt)
    {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        let bi: usize = 0;
        while (bi < 4) : (bi += 1) {
            const b_ctor = switch (bi) {
                0 => unsafe { JS_GetPropertyStr(ctx, global, "Boolean") },
                1 => unsafe { JS_GetPropertyStr(ctx, global, "String") },
                2 => unsafe { JS_GetPropertyStr(ctx, global, "Number") },
                * => unsafe { JS_GetPropertyStr(ctx, global, "BigInt") },
            };
            const is_inst = isInstanceOfCtor(ctx, v, b_ctor);
            if (is_inst) {
                const b_proto = unsafe { JS_GetPropertyStr(ctx, b_ctor, "prototype") };
                const valof_fn = unsafe { JS_GetPropertyStr(ctx, b_proto, "valueOf") };
                JS_FreeValue(ctx, b_proto);
                JS_FreeValue(ctx, b_ctor);
                if (JS_IsFunction(ctx, valof_fn)) {
                    let empty_args: [0]JSValue = [];
                    const prim = unsafe { JS_Call(ctx, valof_fn, v, 0, @ptrCast(&empty_args)) };
                    JS_FreeValue(ctx, valof_fn);
                    if (!jsIsException(prim)) {
                        const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
                        defer JS_FreeValue(ctx, obj_ctor);
                        let oargs: [1]JSValue = [prim];
                        const boxed = unsafe { JS_Call(ctx, obj_ctor, jsUndefined(), 1, @ptrCast(&oargs)) };
                        JS_FreeValue(ctx, prim);
                        if (jsIsException(boxed)) return jsException();
                        state.memo.push(ClonePair{ key_ptr: key, val: JS_DupValue(ctx, boxed) }) catch {};
                        return boxed;
                    }
                    clearPendingException(ctx);
                } else {
                    JS_FreeValue(ctx, valof_fn);
                }
                break;
            }
            JS_FreeValue(ctx, b_ctor);
        }
    }

    // Plain object (own enumerable string properties)
    const out = JS_NewObject(ctx);
    if (jsIsException(out)) return jsException();
    state.memo.push(ClonePair{ key_ptr: key, val: JS_DupValue(ctx, out) }) catch {};

    let ptab: [*]JSPropertyEnum!? = null;
    let plen: u32 = 0;
    if (JS_GetOwnPropertyNames(ctx, &ptab, &plen, v, JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) < 0) {
        JS_FreeValue(ctx, out);
        return jsException();
    }
    defer JS_FreePropertyEnum(ctx, ptab, plen);

    let i: u32 = 0;
    while (i < plen) : (i += 1) {
        const atom = unsafe { ptab.?[i].atom };
        const prop_val = JS_GetProperty(ctx, v, atom);
        if (jsIsException(prop_val)) {
            JS_FreeValue(ctx, out);
            return jsException();
        }
        const cloned_prop = cloneValueRec(state, prop_val, depth + 1);
        JS_FreeValue(ctx, prop_val);
        if (jsIsException(cloned_prop)) {
            JS_FreeValue(ctx, out);
            return jsException();
        }
        * = JS_DefinePropertyValue(ctx, out, atom, cloned_prop, JS_PROP_C_W_E);
    }
    return out;
}

fn structuredCloneInternal(ctx: *JSContext, value: JSValue, transfer_list: JSValue, source_port: JSValue, target_win: JSValue): CloneResult {
    const alloc = std.heap.c_allocator;
    let state = CloneState{
        ctx: ctx,
        memo: ManagedVec<ClonePair>.init(alloc),
        transfer_map: ManagedVec<ClonePair>.init(alloc),
        transferred_ports: ManagedVec<JSValue>.init(alloc),
        port_transfers: ManagedVec<PortTransferPair>.init(alloc),
    };
    defer freeCloneState(&state);

    let ab_transfers = ManagedVec<JSValue>.init(alloc);
    defer {
        for (ab of ab_transfers.items) {
            JS_FreeValue(ctx, ab);
        }
    }

    if (!jsIsUndefined(transfer_list)) {
        if (jsIsNull(transfer_list) || transfer_list.tag != JS_TAG_OBJECT) {
            * = webidlThrowTypeError(ctx, "Transfer list must be iterable");
            return CloneResult{ ok: false, data: jsException(), ports: jsUndefined() };
        }
        const global = JS_GetGlobalObject(ctx);
        const sym_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Symbol") };
        const iter_sym = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
        let is_iterable = false;
        if (!jsIsUndefined(iter_sym) && !jsIsException(iter_sym)) {
            const iter_atom = JS_ValueToAtom(ctx, iter_sym);
            const iter_fn = JS_GetProperty(ctx, transfer_list, iter_atom);
            if (jsIsException(iter_fn)) {
                JS_FreeAtom(ctx, iter_atom);
                JS_FreeValue(ctx, iter_sym);
                JS_FreeValue(ctx, sym_ctor);
                JS_FreeValue(ctx, global);
                return CloneResult{ ok: false, data: jsException(), ports: jsUndefined() };
            }
            is_iterable = JS_IsFunction(ctx, iter_fn);
            JS_FreeValue(ctx, iter_fn);
            JS_FreeAtom(ctx, iter_atom);
        }
        JS_FreeValue(ctx, iter_sym);
        JS_FreeValue(ctx, sym_ctor);
        if (!is_iterable) {
            JS_FreeValue(ctx, global);
            * = webidlThrowTypeError(ctx, "The provided value cannot be converted to a sequence.");
            return CloneResult{ ok: false, data: jsException(), ports: jsUndefined() };
        }
        const arr_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Array") };
        const from_fn = unsafe { JS_GetPropertyStr(ctx, arr_ctor, "from") };
        let from_args: [1]JSValue = [transfer_list];
        const items = unsafe { JS_Call(ctx, from_fn, arr_ctor, 1, @ptrCast(&from_args)) };
        JS_FreeValue(ctx, from_fn);
        JS_FreeValue(ctx, arr_ctor);
        JS_FreeValue(ctx, global);

        if (jsIsException(items)) {
            return CloneResult{ ok: false, data: jsException(), ports: jsUndefined() };
        }
        defer JS_FreeValue(ctx, items);

        const len_val = unsafe { JS_GetPropertyStr(ctx, items, "length") };
        let tlen: i32 = 0;
        * = JS_ToInt32(ctx, &tlen, len_val);
        JS_FreeValue(ctx, len_val);

        let i: i32 = 0;
        while (i < tlen) : (i += 1) {
            const item = JS_GetPropertyUint32(ctx, items, @intCast(i));
            if (jsIsNull(item) || item.tag != JS_TAG_OBJECT) {
                JS_FreeValue(ctx, item);
                * = webidlThrowDOMException(ctx, "Value in transfer list is not transferable.", "DataCloneError");
                return CloneResult{ ok: false, data: jsException(), ports: jsUndefined() };
            }
            const key = item.u.uint64;
            if (findClonePair(&state.transfer_map, key) != null) {
                JS_FreeValue(ctx, item);
                * = webidlThrowDOMException(ctx, "Transfer list contains duplicate object.", "DataCloneError");
                return CloneResult{ ok: false, data: jsException(), ports: jsUndefined() };
            }

            if (pptr := JS_GetOpaque(item, g_messageport_class_id)) {
                if (source_port.tag == JS_TAG_OBJECT && source_port.u.uint64 == key) {
                    JS_FreeValue(ctx, item);
                    * = webidlThrowDOMException(ctx, "Port in transfer list is the source port.", "DataCloneError");
                    return CloneResult{ ok: false, data: jsException(), ports: jsUndefined() };
                }
                const pdata = unsafe { @as(*MessagePortData, @ptrCast(pptr)) };
                if (pdata.closed) {
                    JS_FreeValue(ctx, item);
                    * = webidlThrowDOMException(ctx, "Port in transfer list is already closed.", "DataCloneError");
                    return CloneResult{ ok: false, data: jsException(), ports: jsUndefined() };
                }
                const cloned_port = createInternalMessagePort(ctx);
                if (jsIsException(cloned_port)) {
                    JS_FreeValue(ctx, item);
                    return CloneResult{ ok: false, data: jsException(), ports: jsUndefined() };
                }
                state.port_transfers.push(PortTransferPair{
                    orig: JS_DupValue(ctx, item),
                    cloned: JS_DupValue(ctx, cloned_port),
                }) catch {};
                state.transferred_ports.push(JS_DupValue(ctx, cloned_port)) catch {};
                state.transfer_map.push(ClonePair{ key_ptr: key, val: cloned_port }) catch {};
                JS_FreeValue(ctx, item);
            } else if (JS_IsArrayBuffer(item)) {
                let ab_len: usize = 0;
                if (JS_GetArrayBuffer(ctx, &ab_len, item) == null) {
                    clearPendingException(ctx);
                    JS_FreeValue(ctx, item);
                    * = webidlThrowDOMException(ctx, "ArrayBuffer in transfer list is already detached.", "DataCloneError");
                    return CloneResult{ ok: false, data: jsException(), ports: jsUndefined() };
                }
                state.transfer_map.push(ClonePair{ key_ptr: key, val: jsNull() }) catch {};
                ab_transfers.push(item) catch {
                    JS_FreeValue(ctx, item);
                };
            } else if (getImageBitmapClassId() != 0 && JS_GetOpaque(item, getImageBitmapClassId()) != null) {
                const cloned_ib = transferImageBitmapJS(ctx, item);
                JS_FreeValue(ctx, item);
                if (jsIsException(cloned_ib)) {
                    return CloneResult{ ok: false, data: jsException(), ports: jsUndefined() };
                }
                state.transfer_map.push(ClonePair{ key_ptr: key, val: cloned_ib }) catch {
                    JS_FreeValue(ctx, cloned_ib);
                };
            } else if (getReadableStreamClassId() != 0 && JS_GetOpaque(item, getReadableStreamClassId()) != null) {
                const cloned_rs = transferReadableStreamJS(ctx, item);
                JS_FreeValue(ctx, item);
                if (jsIsException(cloned_rs)) {
                    return CloneResult{ ok: false, data: jsException(), ports: jsUndefined() };
                }
                state.transfer_map.push(ClonePair{ key_ptr: key, val: cloned_rs }) catch {
                    JS_FreeValue(ctx, cloned_rs);
                };
            } else if (isInstanceOfGlobal(ctx, item, "OffscreenCanvas")) {
                const w_val = unsafe { JS_GetPropertyStr(ctx, item, "width") };
                const h_val = unsafe { JS_GetPropertyStr(ctx, item, "height") };
                const global_oc = JS_GetGlobalObject(ctx);
                const oc_ctor = unsafe { JS_GetPropertyStr(ctx, global_oc, "OffscreenCanvas") };
                let oc_args: [2]JSValue = [w_val, h_val];
                const cloned_oc = unsafe { JS_CallConstructor(ctx, oc_ctor, 2, @ptrCast(&oc_args)) };
                JS_FreeValue(ctx, oc_ctor);
                JS_FreeValue(ctx, global_oc);
                JS_FreeValue(ctx, w_val);
                JS_FreeValue(ctx, h_val);
                JS_FreeValue(ctx, item);
                if (jsIsException(cloned_oc)) {
                    return CloneResult{ ok: false, data: jsException(), ports: jsUndefined() };
                }
                state.transfer_map.push(ClonePair{ key_ptr: key, val: cloned_oc }) catch {
                    JS_FreeValue(ctx, cloned_oc);
                };
            } else {
                JS_FreeValue(ctx, item);
                * = webidlThrowDOMException(ctx, "Value in transfer list cannot be transferred.", "DataCloneError");
                return CloneResult{ ok: false, data: jsException(), ports: jsUndefined() };
            }
        }
    }

    const cloned_data = cloneValueRec(&state, value, 0);
    if (jsIsException(cloned_data)) {
        return CloneResult{ ok: false, data: jsException(), ports: jsUndefined() };
    }

    // Detach any transferred ArrayBuffers that were not referenced inside value
    for (ab of ab_transfers.items) {
        if (tentry := findClonePair(&state.transfer_map, ab.u.uint64)) {
            if (jsIsNull(tentry.val)) {
                const detached_copy = detachAndCopyArrayBuffer(ctx, ab);
                if (!jsIsException(detached_copy)) {
                    tentry.val = detached_copy;
                } else {
                    clearPendingException(ctx);
                }
            }
        }
    }

    // Finalize transferred MessagePorts
    for (pt of state.port_transfers.items) {
        const optr = JS_GetOpaque(pt.orig, g_messageport_class_id);
        const cptr = JS_GetOpaque(pt.cloned, g_messageport_class_id);
        if (optr != null && cptr != null) {
            const odata = unsafe { @as(*MessagePortData, @ptrCast(optr.?)) };
            const cdata = unsafe { @as(*MessagePortData, @ptrCast(cptr.?)) };
            for (qitem of odata.queue.items) {
                cdata.queue.push(qitem) catch {};
            }
            odata.queue.clearRetainingCapacity();
            if (odata.pending_close) {
                cdata.pending_close = true;
                odata.pending_close = false;
            }
            if (target_win.tag == JS_TAG_OBJECT && !jsIsNull(target_win)) {
                JS_FreeValue(ctx, cdata.owner_win);
                cdata.owner_win = JS_DupValue(ctx, target_win);
            }
            if (odata.reg_port_id != 0) {
                g_mp_registry.detachMessagePortOwnerForTransfer(odata.reg_port_id);
                cdata.reg_port_id = odata.reg_port_id;
                odata.reg_port_id = ZERO_PORT_ID;
                odata.owner_id = ZERO_OWNER_ID;
                cdata.owner_id = ctxOwnerId(ctx);
                if (peer_wake := g_mp_registry.attachMessagePortOwner(cdata.reg_port_id, cdata.owner_id)) {
                    if (peer_wake.task_val.includes_close) {
                        cdata.pending_close = true;
                    }
                    if (cdata.started) {
                        if (cslot := getPortSlot(cdata.slot_id)) {
                            const target_ctx = cslot.ctx ?? ctx;
                            schedulePortFlush(target_ctx, cslot.port_obj, cdata);
                        } else {
                            schedulePortFlush(ctx, pt.cloned, cdata);
                        }
                    }
                }
            }
            const peer_slot_id = odata.entangled_slot;
            if (pslot := getPortSlot(peer_slot_id)) {
                if (pdata := pslot.data_ptr) {
                    if (!pdata.closed) {
                        pdata.entangled_slot = cdata.slot_id;
                        cdata.entangled_slot = pdata.slot_id;
                    }
                }
            }
            if (odata.bridge_port_id > 0) {
                cdata.bridge_worker_id = odata.bridge_worker_id;
                cdata.bridge_port_id = odata.bridge_port_id;
                const btbl = getBridgePortsTable(ctx, true);
                if (btbl.tag == JS_TAG_OBJECT && !jsIsNull(btbl)) {
                    * = JS_SetPropertyUint32(ctx, btbl, cdata.bridge_port_id, JS_DupValue(ctx, pt.cloned));
                }
                JS_FreeValue(ctx, btbl);
                odata.bridge_worker_id = 0;
                odata.bridge_port_id = 0;
            }
            odata.entangled_slot = 0;
            odata.closed = true;
        }
    }

    const ports_arr = JS_NewArray(ctx);
    let idx: u32 = 0;
    for (tp of state.transferred_ports.items) {
        * = JS_SetPropertyUint32(ctx, ports_arr, idx, JS_DupValue(ctx, tp));
        idx += 1;
    }

    return CloneResult{ ok: true, data: cloned_data, ports: freezePortsArray(ctx, ports_arr) };
}

@c fn qjs_structured_clone(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let transfer = jsUndefined();
    if (argc >= 2) {
        const opt = unsafe { argv[1] };
        if (opt.tag == JS_TAG_OBJECT && !jsIsNull(opt)) {
            transfer = unsafe { JS_GetPropertyStr(ctx, opt, "transfer") };
            if (jsIsException(transfer)) return jsException();
        }
    }
    defer JS_FreeValue(ctx, transfer);

    const res = structuredCloneInternal(ctx, val, transfer, jsUndefined(), jsUndefined());
    if (!res.ok) return jsException();
    JS_FreeValue(ctx, res.ports);
    return res.data;
}

@c fn qjs_capsurf_structured_clone(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const transfer = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const src_port = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    const target_win = if (argc >= 4) unsafe { argv[3] } else jsUndefined();

    const res = structuredCloneInternal(ctx, val, transfer, src_port, target_win);
    if (!res.ok) return jsException();

    const out = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, out, "data", res.data) };
    * = unsafe { JS_SetPropertyStr(ctx, out, "ports", res.ports) };
    return out;
}

// ---------------------------------------------------------------------------
// BroadcastChannel
// ---------------------------------------------------------------------------

struct BroadcastChannelData {
    slot_id: u32,
    bc_id: i64,
    seq: u64,
    name: []u8,
    origin: []u8,
    partition_key: []u8,
    closed: bool,
    has_event_listener: bool,
    owner_win: JSValue,
    onmessage: JSValue,
    onmessageerror: JSValue,
}

struct BcSlot {
    active: bool,
    ctx: (*JSContext)?,
    bc_obj: JSValue,
    data_ptr: (*BroadcastChannelData)?,
}

@tls let g_bc_slots: ManagedVec<BcSlot> = ManagedVec<BcSlot>.init(std.heap.c_allocator);
@tls let g_bc_next_seq: u64 = 1;

fn allocBcSlot(ctx: *JSContext, bc_obj: JSValue, data: *BroadcastChannelData): u32 {
    if (g_bc_slots.items.len == 0) {
        g_bc_slots.push(BcSlot{
            active: false,
            ctx: null,
            bc_obj: jsUndefined(),
            data_ptr: null,
        }) catch return 0;
    }
    let i: usize = 1;
    while (i < g_bc_slots.items.len) : (i += 1) {
        if (!g_bc_slots.items[i].active) {
            g_bc_slots.items[i] = BcSlot{
                active: true,
                ctx: ctx,
                bc_obj: bc_obj,
                data_ptr: data,
            };
            return @intCast(i);
        }
    }
    const id: u32 = @intCast(g_bc_slots.items.len);
    g_bc_slots.push(BcSlot{
        active: true,
        ctx: ctx,
        bc_obj: bc_obj,
        data_ptr: data,
    }) catch return 0;
    return id;
}

fn freeBcSlot(slot_id: u32) {
    if (slot_id == 0 || slot_id >= g_bc_slots.items.len) return;
    g_bc_slots.items[slot_id].active = false;
    g_bc_slots.items[slot_id].ctx = null;
    g_bc_slots.items[slot_id].bc_obj = jsUndefined();
    g_bc_slots.items[slot_id].data_ptr = null;
}

@c fn qjs_broadcastchannel_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_broadcastchannel_class_id)) {
        const data = unsafe { @as(*BroadcastChannelData, @ptrCast(ptr)) };
        freeBcSlot(data.slot_id);
        JS_FreeValueRT(rt, data.owner_win);
        JS_FreeValueRT(rt, data.onmessage);
        JS_FreeValueRT(rt, data.onmessageerror);
        const alloc = std.heap.c_allocator;
        freeOptSlice(alloc, data.name);
        freeOptSlice(alloc, data.origin);
        freeOptSlice(alloc, data.partition_key);
        // QuickJS opaque BroadcastChannelData freed by GC finalizer.
        unsafe { alloc.destroy(data); }
    }
}

@c fn qjs_broadcastchannel_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_broadcastchannel_class_id)) {
        const data = unsafe { @as(*BroadcastChannelData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.owner_win, mark_func);
        JS_MarkValue(rt, data.onmessage, mark_func);
        JS_MarkValue(rt, data.onmessageerror, mark_func);
    }
}

fn getBcOwnerWindow(ctx: *JSContext): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor_win = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_bc_ctor_win") };
    if (ctor_win.tag == JS_TAG_OBJECT && !jsIsNull(ctor_win)) {
        return ctor_win;
    }
    JS_FreeValue(ctx, ctor_win);
    const stk = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_active_window_stack") };
    defer JS_FreeValue(ctx, stk);
    if (JS_IsArray(stk)) {
        const lval = unsafe { JS_GetPropertyStr(ctx, stk, "length") };
        let slen: i32 = 0;
        if (JS_ToInt32(ctx, &slen, lval) < 0) clearPendingException(ctx);
        JS_FreeValue(ctx, lval);
        if (slen > 0) {
            const top_win = JS_GetPropertyUint32(ctx, stk, @intCast(slen - 1));
            if (top_win.tag == JS_TAG_OBJECT && !jsIsNull(top_win) && top_win.u.uint64 != global.u.uint64) {
                return top_win;
            }
            JS_FreeValue(ctx, top_win);
        }
    }
    return jsUndefined();
}

fn isBcWindowDetached(ctx: *JSContext, win: JSValue): bool {
    if (win.tag != JS_TAG_OBJECT || jsIsNull(win)) return false;
    const det = unsafe { JS_GetPropertyStr(ctx, win, "_detached") };
    const is_det = !jsIsException(det) && jsToBool(ctx, det);
    if (jsIsException(det)) clearPendingException(ctx) else JS_FreeValue(ctx, det);
    if (is_det) return true;

    const cl = unsafe { JS_GetPropertyStr(ctx, win, "closed") };
    const is_cl = !jsIsException(cl) && jsToBool(ctx, cl);
    if (jsIsException(cl)) clearPendingException(ctx) else JS_FreeValue(ctx, cl);
    if (is_cl) return true;

    const fe = unsafe { JS_GetPropertyStr(ctx, win, "_frameElement") };
    if (jsIsException(fe)) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, fe);
    if (fe.tag == JS_TAG_OBJECT && !jsIsNull(fe)) {
        const conn = unsafe { JS_GetPropertyStr(ctx, fe, "isConnected") };
        if (jsIsException(conn)) {
            clearPendingException(ctx);
            return false;
        }
        const disconn = conn.tag == JS_TAG_BOOL && !jsToBool(ctx, conn);
        JS_FreeValue(ctx, conn);
        if (disconn) return true;
    }
    return false;
}

fn isBcOwnerDetached(ctx: *JSContext, data: *BroadcastChannelData): bool {
    return isBcWindowDetached(ctx, data.owner_win);
}

fn isAboutBlankOrSrcdoc(href: []const u8): bool {
    if (std.mem.eql(u8, href, "about:blank") || std.mem.eql(u8, href, "about:srcdoc")) return true;
    if (std.mem.startsWith(u8, href, "about:blank?") || std.mem.startsWith(u8, href, "about:blank#")) return true;
    return false;
}

fn unwrapRawWindow(ctx: *JSContext, win: JSValue): JSValue {
    if (win.tag != JS_TAG_OBJECT || jsIsNull(win)) return JS_DupValue(ctx, win);
    let cur = JS_DupValue(ctx, win);
    let step: u32 = 0;
    while (step < 4) : (step += 1) {
        const raw = unsafe { JS_GetPropertyStr(ctx, cur, "__capsurf_raw_win") };
        if (jsIsException(raw)) {
            clearPendingException(ctx);
            break;
        }
        if (raw.tag == JS_TAG_OBJECT && !jsIsNull(raw) && raw.u.uint64 != cur.u.uint64) {
            JS_FreeValue(ctx, cur);
            cur = raw;
            continue;
        }
        JS_FreeValue(ctx, raw);
        break;
    }
    return cur;
}

fn isTopLevelPopupWindow(ctx: *JSContext, raw_win: JSValue): bool {
    if (raw_win.tag != JS_TAG_OBJECT || jsIsNull(raw_win)) return false;
    const direct_pop = unsafe { JS_GetPropertyStr(ctx, raw_win, "_isTopLevelPopup") };
    const is_direct = !jsIsException(direct_pop) && jsToBool(ctx, direct_pop);
    if (jsIsException(direct_pop)) clearPendingException(ctx) else JS_FreeValue(ctx, direct_pop);
    if (is_direct) return true;

    const fe = unsafe { JS_GetPropertyStr(ctx, raw_win, "_frameElement") };
    if (jsIsException(fe)) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, fe);
    if (fe.tag == JS_TAG_OBJECT && !jsIsNull(fe)) {
        const fe_pop = unsafe { JS_GetPropertyStr(ctx, fe, "_isTopLevelPopup") };
        const is_fe_pop = !jsIsException(fe_pop) && jsToBool(ctx, fe_pop);
        if (jsIsException(fe_pop)) clearPendingException(ctx) else JS_FreeValue(ctx, fe_pop);
        if (is_fe_pop) return true;
    }
    return false;
}

fn getWindowParentUnwrapped(ctx: *JSContext, raw_cur: JSValue): JSValue {
    if (raw_cur.tag != JS_TAG_OBJECT || jsIsNull(raw_cur)) return jsUndefined();
    if (isTopLevelPopupWindow(ctx, raw_cur)) return jsUndefined();

    const pw = unsafe { JS_GetPropertyStr(ctx, raw_cur, "_capsurf_parentWin") };
    if (!jsIsException(pw)) {
        if (pw.tag == JS_TAG_OBJECT && !jsIsNull(pw)) {
            const raw_pw = unwrapRawWindow(ctx, pw);
            JS_FreeValue(ctx, pw);
            if (raw_pw.tag == JS_TAG_OBJECT && !jsIsNull(raw_pw) && raw_pw.u.uint64 != raw_cur.u.uint64) {
                return raw_pw;
            }
            JS_FreeValue(ctx, raw_pw);
            return jsUndefined();
        }
        JS_FreeValue(ctx, pw);
    } else {
        clearPendingException(ctx);
    }

    const parent = unsafe { JS_GetPropertyStr(ctx, raw_cur, "parent") };
    if (jsIsException(parent)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    if (parent.tag != JS_TAG_OBJECT || jsIsNull(parent)) {
        JS_FreeValue(ctx, parent);
        return jsUndefined();
    }
    const raw_parent = unwrapRawWindow(ctx, parent);
    JS_FreeValue(ctx, parent);
    if (raw_parent.tag != JS_TAG_OBJECT || jsIsNull(raw_parent) || raw_parent.u.uint64 == raw_cur.u.uint64) {
        JS_FreeValue(ctx, raw_parent);
        return jsUndefined();
    }
    return raw_parent;
}

fn getWindowOriginOwned(ctx: *JSContext, win_in: JSValue): []u8 {
    const alloc = std.heap.c_allocator;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let cur = if (win_in.tag == JS_TAG_OBJECT && !jsIsNull(win_in)) unwrapRawWindow(ctx, win_in) else JS_DupValue(ctx, global);
    let depth: u32 = 0;
    while (depth < 32) : (depth += 1) {
        // Check opaque sandbox first (both on window and its frameElement)
        const opq = unsafe { JS_GetPropertyStr(ctx, cur, "_opaqueSandbox") };
        let is_opq = !jsIsException(opq) && jsToBool(ctx, opq);
        if (jsIsException(opq)) clearPendingException(ctx) else JS_FreeValue(ctx, opq);
        if (!is_opq) {
            const fe = unsafe { JS_GetPropertyStr(ctx, cur, "_frameElement") };
            if (!jsIsException(fe) && fe.tag == JS_TAG_OBJECT && !jsIsNull(fe)) {
                const fe_opq = unsafe { JS_GetPropertyStr(ctx, fe, "_opaqueSandbox") };
                is_opq = !jsIsException(fe_opq) && jsToBool(ctx, fe_opq);
                if (jsIsException(fe_opq)) clearPendingException(ctx) else JS_FreeValue(ctx, fe_opq);
            }
            if (jsIsException(fe)) clearPendingException(ctx) else JS_FreeValue(ctx, fe);
        }
        if (is_opq) {
            JS_FreeValue(ctx, cur);
            return dupeSlice(alloc, "null");
        }

        const win_orig = unsafe { JS_GetPropertyStr(ctx, cur, "origin") };
        if (!jsIsException(win_orig) && win_orig.tag == JS_TAG_STRING) {
            let olen: usize = 0;
            if (optr := JS_ToCStringLen2(ctx, &olen, win_orig, 0)) {
                const oslice = unsafe { optr[0..olen] };
                if (oslice.len > 0 && !std.mem.eql(u8, oslice, "null")) {
                    const res = dupeSlice(alloc, oslice);
                    JS_FreeCString(ctx, optr);
                    JS_FreeValue(ctx, win_orig);
                    JS_FreeValue(ctx, cur);
                    return res;
                }
                JS_FreeCString(ctx, optr);
            }
        }
        if (jsIsException(win_orig)) clearPendingException(ctx) else JS_FreeValue(ctx, win_orig);

        const priv_orig = unsafe { JS_GetPropertyStr(ctx, cur, "_origin") };
        if (!jsIsException(priv_orig) && priv_orig.tag == JS_TAG_STRING) {
            let olen: usize = 0;
            if (optr := JS_ToCStringLen2(ctx, &olen, priv_orig, 0)) {
                const oslice = unsafe { optr[0..olen] };
                if (oslice.len > 0 && !std.mem.eql(u8, oslice, "null")) {
                    const res = dupeSlice(alloc, oslice);
                    JS_FreeCString(ctx, optr);
                    JS_FreeValue(ctx, priv_orig);
                    JS_FreeValue(ctx, cur);
                    return res;
                }
                JS_FreeCString(ctx, optr);
            }
        }
        if (jsIsException(priv_orig)) clearPendingException(ctx) else JS_FreeValue(ctx, priv_orig);

        let inherit_parent = false;
        let is_data_url = false;
        const loc = unsafe { JS_GetPropertyStr(ctx, cur, "location") };
        if (!jsIsException(loc) && loc.tag == JS_TAG_OBJECT && !jsIsNull(loc)) {
            const orig = unsafe { JS_GetPropertyStr(ctx, loc, "origin") };
            if (!jsIsException(orig) && orig.tag == JS_TAG_STRING) {
                let olen: usize = 0;
                if (optr := JS_ToCStringLen2(ctx, &olen, orig, 0)) {
                    const oslice = unsafe { optr[0..olen] };
                    if (oslice.len > 0 && !std.mem.eql(u8, oslice, "null")) {
                        const res = dupeSlice(alloc, oslice);
                        JS_FreeCString(ctx, optr);
                        JS_FreeValue(ctx, orig);
                        JS_FreeValue(ctx, loc);
                        JS_FreeValue(ctx, cur);
                        return res;
                    }
                    JS_FreeCString(ctx, optr);
                }
            }
            if (jsIsException(orig)) clearPendingException(ctx) else JS_FreeValue(ctx, orig);

            const href = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
            if (!jsIsException(href) && href.tag == JS_TAG_STRING) {
                let hlen: usize = 0;
                if (hptr := JS_ToCStringLen2(ctx, &hlen, href, 0)) {
                    const hslice = unsafe { hptr[0..hlen] };
                    if (isAboutBlankOrSrcdoc(hslice)) {
                        inherit_parent = true;
                    } else if (std.mem.startsWith(u8, hslice, "data:")) {
                        is_data_url = true;
                    }
                    JS_FreeCString(ctx, hptr);
                }
            }
            if (jsIsException(href)) clearPendingException(ctx) else JS_FreeValue(ctx, href);
        }
        if (jsIsException(loc)) clearPendingException(ctx) else JS_FreeValue(ctx, loc);

        if (!inherit_parent && !is_data_url) {
            const doc_orig = unsafe { JS_GetPropertyStr(ctx, cur, "__capsurf_doc_origin") };
            if (!jsIsException(doc_orig) && doc_orig.tag == JS_TAG_STRING) {
                let olen: usize = 0;
                if (optr := JS_ToCStringLen2(ctx, &olen, doc_orig, 0)) {
                    const oslice = unsafe { optr[0..olen] };
                    if (oslice.len > 0 && !std.mem.eql(u8, oslice, "null")) {
                        const res = dupeSlice(alloc, oslice);
                        JS_FreeCString(ctx, optr);
                        JS_FreeValue(ctx, doc_orig);
                        JS_FreeValue(ctx, cur);
                        return res;
                    }
                    JS_FreeCString(ctx, optr);
                }
            }
            if (jsIsException(doc_orig)) clearPendingException(ctx) else JS_FreeValue(ctx, doc_orig);
        }

        if (!inherit_parent) {
            JS_FreeValue(ctx, cur);
            return dupeSlice(alloc, "null");
        }
        const parent = getWindowParentUnwrapped(ctx, cur);
        if (parent.tag != JS_TAG_OBJECT || jsIsNull(parent)) {
            JS_FreeValue(ctx, parent);
            JS_FreeValue(ctx, cur);
            return dupeSlice(alloc, "null");
        }
        JS_FreeValue(ctx, cur);
        cur = parent;
    }
    JS_FreeValue(ctx, cur);
    return dupeSlice(alloc, "null");
}

fn isIpv4Host(host: []const u8): bool {
    if (host.len == 0) return false;
    let has_dot = false;
    for (c of host) {
        if (c == '.') {
            has_dot = true;
        } else if (c < '0' || c > '9') {
            return false;
        }
    }
    return has_dot;
}

fn computeSchemefulSite(alloc: std.mem.Allocator, origin: []const u8): []u8 {
    if (std.mem.eql(u8, origin, "null")) return dupeSlice(alloc, "null");
    const sep = std.mem.indexOf(u8, origin, "://") orelse return dupeSlice(alloc, origin);
    const scheme = origin[0..sep];
    const rest = origin[sep + 3..];
    let host_end: usize = rest.len;
    if (rest.len > 0 && rest[0] == '[') {
        if (rb := std.mem.indexOfScalar(u8, rest, ']')) {
            host_end = rb + 1;
        }
    } else {
        let i: usize = 0;
        while (i < rest.len) : (i += 1) {
            if (rest[i] == ':' || rest[i] == '/') {
                host_end = i;
                break;
            }
        }
    }
    const host = rest[0..host_end];
    let reg_domain = host;
    if (host.len > 0 && host[0] != '[' && !isIpv4Host(host)) {
        if (last_dot := std.mem.lastIndexOfScalar(u8, host, '.')) {
            if (prev_dot := std.mem.lastIndexOfScalar(u8, host[0..last_dot], '.')) {
                reg_domain = host[prev_dot + 1..];
            }
        }
    }
    return std.fmt.allocPrint(alloc, "{s}://{s}", .{ scheme, reg_domain }) catch dupeSlice(alloc, origin);
}

fn computeBcPartitionKey(ctx: *JSContext, owner_win: JSValue, origin: []const u8): []u8 {
    const alloc = std.heap.c_allocator;
    const raw_owner = if (owner_win.tag == JS_TAG_OBJECT && !jsIsNull(owner_win)) unwrapRawWindow(ctx, owner_win) else jsUndefined();
    defer JS_FreeValue(ctx, raw_owner);

    if (std.mem.eql(u8, origin, "null")) {
        if (raw_owner.tag == JS_TAG_OBJECT && !jsIsNull(raw_owner)) {
            return std.fmt.allocPrint(alloc, "opaque:{x}", .{raw_owner.u.uint64}) catch dupeSlice(alloc, "opaque:0");
        }
        const ctx_addr: usize = unsafe { @intFromPtr(ctx) };
        return std.fmt.allocPrint(alloc, "opaque:ctx:{x}", .{ctx_addr}) catch dupeSlice(alloc, "opaque:ctx:0");
    }
    const my_site = computeSchemefulSite(alloc, origin);
    defer {
        unsafe { alloc.free(my_site); }
    }

    if (raw_owner.tag != JS_TAG_OBJECT || jsIsNull(raw_owner)) {
        return std.fmt.allocPrint(alloc, "{s}|{s}|0", .{ origin, my_site }) catch dupeSlice(alloc, origin);
    }

    let top_site = dupeSlice(alloc, my_site);
    defer {
        unsafe { alloc.free(top_site); }
    }
    let has_cross_site = false;

    let cur = JS_DupValue(ctx, raw_owner);
    let depth: u32 = 0;
    while (depth < 32) : (depth += 1) {
        const parent = getWindowParentUnwrapped(ctx, cur);
        if (parent.tag != JS_TAG_OBJECT || jsIsNull(parent)) {
            JS_FreeValue(ctx, parent);
            break;
        }
        const anc_origin = getWindowOriginOwned(ctx, parent);
        const anc_site = computeSchemefulSite(alloc, anc_origin);
        freeOptSlice(alloc, anc_origin);
        if (!std.mem.eql(u8, anc_site, my_site)) {
            has_cross_site = true;
        }
        unsafe { alloc.free(top_site); }
        top_site = anc_site;
        JS_FreeValue(ctx, cur);
        cur = parent;
    }
    JS_FreeValue(ctx, cur);

    const cross_flag: []const u8 = if (has_cross_site) "1" else "0";
    return std.fmt.allocPrint(alloc, "{s}|{s}|{s}", .{ origin, top_site, cross_flag }) catch dupeSlice(alloc, origin);
}

pub fn computeWindowStorageKey(ctx: *JSContext, explicit_win: JSValue, out_buf: []u8): []const u8 {
    const alloc = std.heap.c_allocator;
    const owner_win = if (explicit_win.tag == JS_TAG_OBJECT && !jsIsNull(explicit_win))
        JS_DupValue(ctx, explicit_win)
    else
        getBcOwnerWindow(ctx);
    defer JS_FreeValue(ctx, owner_win);
    const origin_owned = getWindowOriginOwned(ctx, owner_win);
    defer freeOptSlice(alloc, origin_owned);
    const part_key_owned = computeBcPartitionKey(ctx, owner_win, origin_owned);
    defer freeOptSlice(alloc, part_key_owned);
    const copy_len = @min(part_key_owned.len, out_buf.len);
    if (copy_len > 0) @memcpy(out_buf[0..copy_len], part_key_owned[0..copy_len]);
    return out_buf[0..copy_len];
}

pub fn computeActiveWindowStorageKey(ctx: *JSContext, out_buf: []u8): []const u8 {
    return computeWindowStorageKey(ctx, jsUndefined(), out_buf);
}

@c fn qjs_broadcastchannel_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'BroadcastChannel': Please use the 'new' operator, this DOM object constructor cannot be called as a function.");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to construct 'BroadcastChannel': 1 argument required, but only 0 present.");
    }

    let nlen: usize = 0;
    const nptr = JS_ToCStringLen2(ctx, &nlen, unsafe { argv[0] }, 0);
    if (nptr == null) return jsException();
    const alloc = std.heap.c_allocator;
    const name_owned = dupeSlice(alloc, unsafe { nptr.?[0..nlen] });
    JS_FreeCString(ctx, nptr);

    const owner_win = getBcOwnerWindow(ctx);
    const origin_owned = getWindowOriginOwned(ctx, owner_win);
    const part_key_owned = computeBcPartitionKey(ctx, owner_win, origin_owned);
    const detached_at_ctor = isBcWindowDetached(ctx, owner_win);

    let bc_id: i64 = 0;
    if (!detached_at_ctor) {
        const global = JS_GetGlobalObject(ctx);
        const bc_open = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_bc_open") };
        if (JS_IsFunction(ctx, bc_open)) {
            const orig_val = newJsStr(ctx, part_key_owned);
            const name_val = newJsStr(ctx, name_owned);
            let args: [2]JSValue = [orig_val, name_val];
            const id_val = unsafe { JS_Call(ctx, bc_open, global, 2, @ptrCast(&args)) };
            JS_FreeValue(ctx, orig_val);
            JS_FreeValue(ctx, name_val);
            if (!jsIsException(id_val)) {
                let id32: i32 = 0;
                * = JS_ToInt32(ctx, &id32, id_val);
                bc_id = @intCast(id32);
                JS_FreeValue(ctx, id_val);
            } else {
                clearPendingException(ctx);
            }
        }
        JS_FreeValue(ctx, bc_open);
        JS_FreeValue(ctx, global);
    }

    const obj = JS_NewObjectClass(ctx, g_broadcastchannel_class_id);
    if (jsIsException(obj)) {
        freeOptSlice(alloc, name_owned);
        freeOptSlice(alloc, origin_owned);
        freeOptSlice(alloc, part_key_owned);
        JS_FreeValue(ctx, owner_win);
        return obj;
    }

    const nt_proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (!jsIsUndefined(nt_proto) && !jsIsException(nt_proto) && nt_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);

    // QuickJS opaque BroadcastChannelData owned by JS GC finalizer.
    let data = unsafe { alloc.create(BroadcastChannelData) } catch {
        freeOptSlice(alloc, name_owned);
        freeOptSlice(alloc, origin_owned);
        freeOptSlice(alloc, part_key_owned);
        JS_FreeValue(ctx, owner_win);
        JS_FreeValue(ctx, obj);
        return webidlThrowTypeError(ctx, "Out of memory");
    };
    const my_seq = g_bc_next_seq;
    g_bc_next_seq += 1;
    data.* = BroadcastChannelData{
        slot_id: 0,
        bc_id: bc_id,
        seq: my_seq,
        name: name_owned,
        origin: origin_owned,
        partition_key: part_key_owned,
        closed: false,
        has_event_listener: false,
        owner_win: owner_win,
        onmessage: jsNull(),
        onmessageerror: jsNull(),
    };
    data.slot_id = allocBcSlot(ctx, obj, data);
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

@c fn qjs_broadcastchannel_add_event_listener(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const orig_fn = unsafe { func_data[0] };
    const r = JS_Call(ctx, orig_fn, this_val, argc, argv);
    if (jsIsException(r)) return r;
    if (argc >= 2) {
        if (ptr := JS_GetOpaque(this_val, g_broadcastchannel_class_id)) {
            let tlen: usize = 0;
            const tp = JS_ToCStringLen2(ctx, &tlen, unsafe { argv[0] }, 0);
            if (tp != null) {
                const ts = unsafe { tp.?[0..tlen] };
                const is_msg = std.mem.eql(u8, ts, "message") || std.mem.eql(u8, ts, "messageerror");
                JS_FreeCString(ctx, tp);
                if (is_msg) {
                    const data = unsafe { @as(*BroadcastChannelData, @ptrCast(ptr)) };
                    data.has_event_listener = true;
                    updateBcKeepalive(ctx, this_val, data);
                }
            }
        }
    }
    return r;
}

@c fn qjs_broadcastchannel_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_broadcastchannel_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*BroadcastChannelData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, data.name);
}

@c fn qjs_broadcastchannel_get_onmessage(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_broadcastchannel_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*BroadcastChannelData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.onmessage);
}

fn updateBcKeepalive(ctx: *JSContext, bc_obj: JSValue, data: *BroadcastChannelData) {
    const keep = !data.closed && (data.has_event_listener || JS_IsFunction(ctx, data.onmessage) || JS_IsFunction(ctx, data.onmessageerror));
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    let set_obj = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_bc_keepalive") };
    if (jsIsUndefined(set_obj) || jsIsNull(set_obj) || jsIsException(set_obj)) {
        if (jsIsException(set_obj)) clearPendingException(ctx) else JS_FreeValue(ctx, set_obj);
        if (!keep) return;
        const set_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Set") };
        if (!JS_IsFunction(ctx, set_ctor)) {
            JS_FreeValue(ctx, set_ctor);
            return;
        }
        let empty_args: [1]JSValue = [jsUndefined()];
        set_obj = unsafe { JS_CallConstructor(ctx, set_ctor, 0, @ptrCast(&empty_args[0])) };
        JS_FreeValue(ctx, set_ctor);
        if (jsIsException(set_obj)) {
            clearPendingException(ctx);
            return;
        }
        * = unsafe { JS_SetPropertyStr(ctx, global, "__capsurf_bc_keepalive", JS_DupValue(ctx, set_obj)) };
    }
    defer JS_FreeValue(ctx, set_obj);
    const method_name = if (keep) "add" else "delete";
    const m = unsafe { JS_GetPropertyStr(ctx, set_obj, method_name) };
    defer JS_FreeValue(ctx, m);
    if (JS_IsFunction(ctx, m)) {
        let args: [1]JSValue = [bc_obj];
        const r = unsafe { JS_Call(ctx, m, set_obj, 1, @ptrCast(&args)) };
        if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
    }
}

@c fn qjs_broadcastchannel_set_onmessage(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_broadcastchannel_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*BroadcastChannelData, @ptrCast(ptr.?)) };
    JS_FreeValue(ctx, data.onmessage);
    if (argc >= 1 && JS_IsFunction(ctx, unsafe { argv[0] })) {
        data.onmessage = JS_DupValue(ctx, unsafe { argv[0] });
    } else {
        data.onmessage = jsNull();
    }
    updateBcKeepalive(ctx, this_val, data);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const set_slot = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_setEventHandlerSlot") };
    defer JS_FreeValue(ctx, set_slot);
    if (JS_IsFunction(ctx, set_slot)) {
        const msg_str = newJsStr(ctx, "message");
        let args: [3]JSValue = [this_val, msg_str, data.onmessage];
        const r = unsafe { JS_Call(ctx, set_slot, global, 3, @ptrCast(&args)) };
        JS_FreeValue(ctx, msg_str);
        if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn qjs_broadcastchannel_get_onmessageerror(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_broadcastchannel_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*BroadcastChannelData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.onmessageerror);
}

@c fn qjs_broadcastchannel_set_onmessageerror(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_broadcastchannel_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*BroadcastChannelData, @ptrCast(ptr.?)) };
    JS_FreeValue(ctx, data.onmessageerror);
    if (argc >= 1 && JS_IsFunction(ctx, unsafe { argv[0] })) {
        data.onmessageerror = JS_DupValue(ctx, unsafe { argv[0] });
    } else {
        data.onmessageerror = jsNull();
    }
    updateBcKeepalive(ctx, this_val, data);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const set_slot = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_setEventHandlerSlot") };
    defer JS_FreeValue(ctx, set_slot);
    if (JS_IsFunction(ctx, set_slot)) {
        const msg_str = newJsStr(ctx, "messageerror");
        let args: [3]JSValue = [this_val, msg_str, data.onmessageerror];
        const r = unsafe { JS_Call(ctx, set_slot, global, 3, @ptrCast(&args)) };
        JS_FreeValue(ctx, msg_str);
        if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn qjs_bc_deliver_task(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const peer_obj = unsafe { func_data[0] };
    const peer_data_val = unsafe { func_data[1] };
    const origin_val = unsafe { func_data[2] };

    const ptr = JS_GetOpaque(peer_obj, g_broadcastchannel_class_id);
    if (ptr == null) return jsUndefined();
    const pdata = unsafe { @as(*BroadcastChannelData, @ptrCast(ptr.?)) };
    if (pdata.closed || isBcOwnerDetached(ctx, pdata)) return jsUndefined();

    let olen: usize = 0;
    let origin_slice: []const u8 = "null";
    let optr: [*]const u8!? = null;
    if (origin_val.tag == JS_TAG_STRING) {
        optr = JS_ToCStringLen2(ctx, &olen, origin_val, 0);
        if (optr != null) {
            origin_slice = unsafe { optr.?[0..olen] };
        }
    }
    const evt = createMessageEventObj(ctx, "message", peer_data_val, jsUndefined(), origin_slice, false);
    if (optr != null) JS_FreeCString(ctx, optr);
    dispatchEventOnTarget(ctx, peer_obj, evt);
    JS_FreeValue(ctx, evt);
    return jsUndefined();
}

fn encodeBcCrossCtxValue(ctx: *JSContext, v: JSValue, depth: u32): JSValue {
    if (depth > 16) return JS_DupValue(ctx, v);
    const blob_enc = encodeBlobToPayloadJS(ctx, v);
    if (!jsIsUndefined(blob_enc)) return blob_enc;
    if (jsIsUndefined(v)) {
        const obj = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, obj, "__t", newJsStr(ctx, "undef")) };
        return obj;
    }
    if (v.tag == JS_TAG_FLOAT64) {
        let num: f64 = 0.0;
        * = JS_ToFloat64(ctx, &num, v);
        if (std.math.isNan(num)) {
            const obj = JS_NewObject(ctx);
            * = unsafe { JS_SetPropertyStr(ctx, obj, "__t", newJsStr(ctx, "num")) };
            * = unsafe { JS_SetPropertyStr(ctx, obj, "v", newJsStr(ctx, "NaN")) };
            return obj;
        }
        if (std.math.isPositiveInf(num)) {
            const obj = JS_NewObject(ctx);
            * = unsafe { JS_SetPropertyStr(ctx, obj, "__t", newJsStr(ctx, "num")) };
            * = unsafe { JS_SetPropertyStr(ctx, obj, "v", newJsStr(ctx, "Inf")) };
            return obj;
        }
        if (std.math.isNegativeInf(num)) {
            const obj = JS_NewObject(ctx);
            * = unsafe { JS_SetPropertyStr(ctx, obj, "__t", newJsStr(ctx, "num")) };
            * = unsafe { JS_SetPropertyStr(ctx, obj, "v", newJsStr(ctx, "-Inf")) };
            return obj;
        }
        if (num == 0.0 && std.math.signbit(num)) {
            const obj = JS_NewObject(ctx);
            * = unsafe { JS_SetPropertyStr(ctx, obj, "__t", newJsStr(ctx, "num")) };
            * = unsafe { JS_SetPropertyStr(ctx, obj, "v", newJsStr(ctx, "-0")) };
            return obj;
        }
        return JS_DupValue(ctx, v);
    }
    if (JS_IsArrayBuffer(v)) {
        let ab_len: usize = 0;
        const ab_ptr = JS_GetArrayBuffer(ctx, &ab_len, v);
        const obj = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, obj, "__t", newJsStr(ctx, "ab")) };
        const arr = JS_NewArray(ctx);
        if (ab_ptr != null) {
            const bytes = unsafe { ab_ptr.?[0..ab_len] };
            let i: usize = 0;
            while (i < bytes.len) : (i += 1) {
                * = JS_SetPropertyUint32(ctx, arr, @intCast(i), jsInt(@intCast(bytes[i])));
            }
        }
        * = unsafe { JS_SetPropertyStr(ctx, obj, "d", arr) };
        return obj;
    }
    if (JS_IsDate(v)) {
        const get_time = unsafe { JS_GetPropertyStr(ctx, v, "getTime") };
        defer JS_FreeValue(ctx, get_time);
        let empty_args: [0]JSValue = [];
        const ts_val = unsafe { JS_Call(ctx, get_time, v, 0, @ptrCast(&empty_args)) };
        const obj = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, obj, "__t", newJsStr(ctx, "date")) };
        if (!jsIsException(ts_val)) {
            let ms: f64 = 0.0;
            * = JS_ToFloat64(ctx, &ms, ts_val);
            JS_FreeValue(ctx, ts_val);
            if (std.math.isNan(ms)) {
                * = unsafe { JS_SetPropertyStr(ctx, obj, "v", jsNull()) };
            } else {
                * = unsafe { JS_SetPropertyStr(ctx, obj, "v", jsFloat(ms)) };
            }
        } else {
            clearPendingException(ctx);
            * = unsafe { JS_SetPropertyStr(ctx, obj, "v", jsNull()) };
        }
        return obj;
    }
    if (JS_IsRegExp(v)) {
        const obj = JS_NewObject(ctx);
        const s_val = unsafe { JS_GetPropertyStr(ctx, v, "source") };
        const f_val = unsafe { JS_GetPropertyStr(ctx, v, "flags") };
        * = unsafe { JS_SetPropertyStr(ctx, obj, "__t", newJsStr(ctx, "re")) };
        * = unsafe { JS_SetPropertyStr(ctx, obj, "s", s_val) };
        * = unsafe { JS_SetPropertyStr(ctx, obj, "f", f_val) };
        return obj;
    }
    if (JS_IsArray(v)) {
        const len_val = unsafe { JS_GetPropertyStr(ctx, v, "length") };
        let alen_i: i32 = 0;
        if (JS_ToInt32(ctx, &alen_i, len_val) < 0) clearPendingException(ctx);
        JS_FreeValue(ctx, len_val);
        const alen: u32 = if (alen_i > 0) @intCast(alen_i) else 0;
        const out = JS_NewArray(ctx);
        let i: u32 = 0;
        while (i < alen) : (i += 1) {
            const elem = JS_GetPropertyUint32(ctx, v, i);
            const enc_elem = encodeBcCrossCtxValue(ctx, elem, depth + 1);
            JS_FreeValue(ctx, elem);
            * = JS_SetPropertyUint32(ctx, out, i, enc_elem);
        }
        return out;
    }
    if (v.tag == JS_TAG_OBJECT && !jsIsNull(v)) {
        let ptab: [*]JSPropertyEnum!? = null;
        let plen: u32 = 0;
        if (JS_GetOwnPropertyNames(ctx, &ptab, &plen, v, JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) < 0) {
            clearPendingException(ctx);
            return JS_DupValue(ctx, v);
        }
        const out = JS_NewObject(ctx);
        let i: u32 = 0;
        while (i < plen) : (i += 1) {
            const atom = unsafe { ptab.?[i].atom };
            const pv = JS_GetProperty(ctx, v, atom);
            if (!jsIsException(pv)) {
                const enc_pv = encodeBcCrossCtxValue(ctx, pv, depth + 1);
                JS_FreeValue(ctx, pv);
                * = JS_DefinePropertyValue(ctx, out, atom, enc_pv, JS_PROP_C_W_E);
            } else {
                clearPendingException(ctx);
            }
        }
        JS_FreePropertyEnum(ctx, ptab, plen);
        return out;
    }
    return JS_DupValue(ctx, v);
}

fn decodeBcCrossCtxValue(ctx: *JSContext, v: JSValue, depth: u32): JSValue {
    if (depth > 16) return JS_DupValue(ctx, v);
    if (JS_IsArray(v)) {
        const len_val = unsafe { JS_GetPropertyStr(ctx, v, "length") };
        let alen_i: i32 = 0;
        if (JS_ToInt32(ctx, &alen_i, len_val) < 0) clearPendingException(ctx);
        JS_FreeValue(ctx, len_val);
        const alen: u32 = if (alen_i > 0) @intCast(alen_i) else 0;
        const out = JS_NewArray(ctx);
        let i: u32 = 0;
        while (i < alen) : (i += 1) {
            const elem = JS_GetPropertyUint32(ctx, v, i);
            const dec_elem = decodeBcCrossCtxValue(ctx, elem, depth + 1);
            JS_FreeValue(ctx, elem);
            * = JS_SetPropertyUint32(ctx, out, i, dec_elem);
        }
        return out;
    }
    if (v.tag == JS_TAG_OBJECT && !jsIsNull(v)) {
        const tag_val = unsafe { JS_GetPropertyStr(ctx, v, "__t") };
        if (tag_val.tag == JS_TAG_STRING) {
            let tlen: usize = 0;
            if (tptr := JS_ToCStringLen2(ctx, &tlen, tag_val, 0)) {
                const tslice = unsafe { tptr[0..tlen] };
                if (std.mem.eql(u8, tslice, "undef")) {
                    JS_FreeCString(ctx, tptr);
                    JS_FreeValue(ctx, tag_val);
                    return jsUndefined();
                }
                if (std.mem.eql(u8, tslice, "blob")) {
                    JS_FreeCString(ctx, tptr);
                    JS_FreeValue(ctx, tag_val);
                    const d_val = unsafe { JS_GetPropertyStr(ctx, v, "d") };
                    let blen: u32 = 0;
                    if (JS_IsArray(d_val)) {
                        const lval = unsafe { JS_GetPropertyStr(ctx, d_val, "length") };
                        let blen_i: i32 = 0;
                        if (JS_ToInt32(ctx, &blen_i, lval) < 0) clearPendingException(ctx);
                        if (blen_i > 0) blen = @intCast(blen_i);
                        JS_FreeValue(ctx, lval);
                    }
                    const alloc = std.heap.c_allocator;
                    let bytes = OwnedBytes.init(alloc);
                    if (blen > 0) {
                        let reserved = true;
                        bytes.reserve(blen) catch { reserved = false; };
                        if (reserved) {
                            let bi: u32 = 0;
                            while (bi < blen) : (bi += 1) {
                                const bv = JS_GetPropertyUint32(ctx, d_val, bi);
                                let bnum: i32 = 0;
                                if (JS_ToInt32(ctx, &bnum, bv) < 0) clearPendingException(ctx);
                                JS_FreeValue(ctx, bv);
                                bytes.appendByte(@intCast(bnum & 0xff)) catch break;
                            }
                        }
                    }
                    JS_FreeValue(ctx, d_val);
                    let empty_byte: [1]u8 = [0];
                    const ab = if (bytes.items.len > 0)
                        JS_NewArrayBufferCopy(ctx, bytes.items.ptr, bytes.items.len)
                    else
                        unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&empty_byte), 0) };

                    const mime_val = unsafe { JS_GetPropertyStr(ctx, v, "t") };
                    const opts = JS_NewObject(ctx);
                    if (mime_val.tag == JS_TAG_STRING) {
                        * = unsafe { JS_SetPropertyStr(ctx, opts, "type", JS_DupValue(ctx, mime_val)) };
                    }
                    JS_FreeValue(ctx, mime_val);

                    const parts = JS_NewArray(ctx);
                    * = JS_SetPropertyUint32(ctx, parts, 0, ab);

                    const global = JS_GetGlobalObject(ctx);
                    const blob_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Blob") };
                    JS_FreeValue(ctx, global);
                    let blob_obj = jsUndefined();
                    if (JS_IsFunction(ctx, blob_ctor)) {
                        let ctor_args: [2]JSValue = [parts, opts];
                        blob_obj = unsafe { JS_CallConstructor(ctx, blob_ctor, 2, @ptrCast(&ctor_args)) };
                        if (jsIsException(blob_obj)) {
                            clearPendingException(ctx);
                            blob_obj = jsUndefined();
                        }
                    }
                    JS_FreeValue(ctx, blob_ctor);
                    JS_FreeValue(ctx, parts);
                    JS_FreeValue(ctx, opts);
                    return blob_obj;
                }
                if (std.mem.eql(u8, tslice, "num")) {
                    JS_FreeCString(ctx, tptr);
                    JS_FreeValue(ctx, tag_val);
                    const nv = unsafe { JS_GetPropertyStr(ctx, v, "v") };
                    let nlen: usize = 0;
                    let out_num = jsFloat(std.math.nan(f64));
                    if (nptr := JS_ToCStringLen2(ctx, &nlen, nv, 0)) {
                        const nslice = unsafe { nptr[0..nlen] };
                        if (std.mem.eql(u8, nslice, "Inf")) out_num = jsFloat(std.math.inf(f64))
                        else if (std.mem.eql(u8, nslice, "-Inf")) out_num = jsFloat(-std.math.inf(f64))
                        else if (std.mem.eql(u8, nslice, "-0")) out_num = jsFloat(-0.0);
                        JS_FreeCString(ctx, nptr);
                    }
                    JS_FreeValue(ctx, nv);
                    return out_num;
                }
                if (std.mem.eql(u8, tslice, "ab")) {
                    JS_FreeCString(ctx, tptr);
                    JS_FreeValue(ctx, tag_val);
                    const d_val = unsafe { JS_GetPropertyStr(ctx, v, "d") };
                    let blen: u32 = 0;
                    if (JS_IsArray(d_val)) {
                        const lval = unsafe { JS_GetPropertyStr(ctx, d_val, "length") };
                        let blen_i: i32 = 0;
                        if (JS_ToInt32(ctx, &blen_i, lval) < 0) clearPendingException(ctx);
                        if (blen_i > 0) blen = @intCast(blen_i);
                        JS_FreeValue(ctx, lval);
                    }
                    const alloc = std.heap.c_allocator;
                    let bytes = OwnedBytes.init(alloc);
                    if (blen > 0) {
                        let reserved = true;
                        bytes.reserve(blen) catch { reserved = false; };
                        if (reserved) {
                            let bi: u32 = 0;
                            while (bi < blen) : (bi += 1) {
                                const bv = JS_GetPropertyUint32(ctx, d_val, bi);
                                let bnum: i32 = 0;
                                if (JS_ToInt32(ctx, &bnum, bv) < 0) clearPendingException(ctx);
                                JS_FreeValue(ctx, bv);
                                bytes.appendByte(@intCast(bnum & 0xff)) catch break;
                            }
                        }
                    }
                    JS_FreeValue(ctx, d_val);
                    let empty_byte: [1]u8 = [0];
                    const ab = if (bytes.items.len > 0)
                        JS_NewArrayBufferCopy(ctx, bytes.items.ptr, bytes.items.len)
                    else
                        unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&empty_byte), 0) };
                    return ab;
                }
                if (std.mem.eql(u8, tslice, "date")) {
                    JS_FreeCString(ctx, tptr);
                    JS_FreeValue(ctx, tag_val);
                    const dv = unsafe { JS_GetPropertyStr(ctx, v, "v") };
                    defer JS_FreeValue(ctx, dv);
                    if (jsIsNull(dv) || jsIsUndefined(dv)) {
                        return JS_NewDate(ctx, std.math.nan(f64));
                    }
                    let ms: f64 = 0.0;
                    if (JS_ToFloat64(ctx, &ms, dv) < 0) clearPendingException(ctx);
                    return JS_NewDate(ctx, ms);
                }
                if (std.mem.eql(u8, tslice, "re")) {
                    JS_FreeCString(ctx, tptr);
                    JS_FreeValue(ctx, tag_val);
                    const sv = unsafe { JS_GetPropertyStr(ctx, v, "s") };
                    const fv = unsafe { JS_GetPropertyStr(ctx, v, "f") };
                    const global = JS_GetGlobalObject(ctx);
                    const re_ctor = unsafe { JS_GetPropertyStr(ctx, global, "RegExp") };
                    JS_FreeValue(ctx, global);
                    let re_obj = jsUndefined();
                    if (JS_IsFunction(ctx, re_ctor)) {
                        let args: [2]JSValue = [sv, fv];
                        re_obj = unsafe { JS_CallConstructor(ctx, re_ctor, 2, @ptrCast(&args)) };
                        if (jsIsException(re_obj)) {
                            clearPendingException(ctx);
                            re_obj = jsUndefined();
                        }
                    }
                    JS_FreeValue(ctx, re_ctor);
                    JS_FreeValue(ctx, sv);
                    JS_FreeValue(ctx, fv);
                    return re_obj;
                }
                JS_FreeCString(ctx, tptr);
            }
        }
        JS_FreeValue(ctx, tag_val);

        let ptab: [*]JSPropertyEnum!? = null;
        let plen: u32 = 0;
        if (JS_GetOwnPropertyNames(ctx, &ptab, &plen, v, JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) < 0) {
            clearPendingException(ctx);
            return JS_DupValue(ctx, v);
        }
        const out = JS_NewObject(ctx);
        let i: u32 = 0;
        while (i < plen) : (i += 1) {
            const atom = unsafe { ptab.?[i].atom };
            const pv = JS_GetProperty(ctx, v, atom);
            if (!jsIsException(pv)) {
                const dec_pv = decodeBcCrossCtxValue(ctx, pv, depth + 1);
                JS_FreeValue(ctx, pv);
                * = JS_DefinePropertyValue(ctx, out, atom, dec_pv, JS_PROP_C_W_E);
            } else {
                clearPendingException(ctx);
            }
        }
        JS_FreePropertyEnum(ctx, ptab, plen);
        return out;
    }
    return JS_DupValue(ctx, v);
}

@c fn qjs_broadcastchannel_postmessage(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_broadcastchannel_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*BroadcastChannelData, @ptrCast(ptr.?)) };

    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'postMessage' on 'BroadcastChannel': 1 argument required, but only 0 present.");
    }
    if (data.closed) {
        return webidlThrowDOMException(ctx, "Failed to execute 'postMessage' on 'BroadcastChannel': Channel is closed", "InvalidStateError");
    }
    if (isBcOwnerDetached(ctx, data)) {
        return jsUndefined();
    }

    const clone_res = structuredCloneInternal(ctx, unsafe { argv[0] }, jsUndefined(), jsUndefined(), jsUndefined());
    if (!clone_res.ok) return jsException();
    JS_FreeValue(ctx, clone_res.ports);
    const cloned_base = clone_res.data;
    defer JS_FreeValue(ctx, cloned_base);

    // Cross-context bridge via __capsurf_bc_post
    if (data.bc_id > 0) {
        const global = JS_GetGlobalObject(ctx);
        const bc_post = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_bc_post") };
        if (JS_IsFunction(ctx, bc_post)) {
            const encoded_base = encodeBcCrossCtxValue(ctx, cloned_base, 0);
            let json_val = JS_JSONStringify(ctx, encoded_base, jsUndefined(), jsUndefined());
            JS_FreeValue(ctx, encoded_base);
            if (jsIsException(json_val)) {
                clearPendingException(ctx);
                json_val = newJsStr(ctx, "null");
            } else if (jsIsUndefined(json_val)) {
                json_val = newJsStr(ctx, "null");
            }
            let args: [2]JSValue = [jsInt(@intCast(data.bc_id)), json_val];
            const r = unsafe { JS_Call(ctx, bc_post, global, 2, @ptrCast(&args)) };
            JS_FreeValue(ctx, json_val);
            if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, bc_post);
        JS_FreeValue(ctx, global);
    }

    // Same-context peers (delivered in strict creation order, oldest first)
    const origin_val = newJsStr(ctx, data.origin);
    defer JS_FreeValue(ctx, origin_val);

    let peer_indices = ManagedVec<usize>.init(std.heap.c_allocator);
    let si: usize = 0;
    while (si < g_bc_slots.items.len) : (si += 1) {
        const slot = g_bc_slots.items[si];
        if (!slot.active) continue;
        if (slot_ctx := slot.ctx) {
            if (slot_ctx != ctx) continue;
        } else {
            continue;
        }
        if (pdata := slot.data_ptr) {
            if (pdata.slot_id == data.slot_id || pdata.closed) continue;
            if (isBcOwnerDetached(ctx, pdata)) continue;
            if (!std.mem.eql(u8, pdata.partition_key, data.partition_key)) continue;
            if (!std.mem.eql(u8, pdata.name, data.name)) continue;
            peer_indices.push(si) catch {};
        }
    }
    // Insertion sort by creation seq ascending (peer count is typically tiny)
    let pi: usize = 1;
    while (pi < peer_indices.items.len) : (pi += 1) {
        const cur_idx = peer_indices.items[pi];
        const cur_seq = g_bc_slots.items[cur_idx].data_ptr.?.seq;
        let pj = pi;
        while (pj > 0 && g_bc_slots.items[peer_indices.items[pj - 1]].data_ptr.?.seq > cur_seq) : (pj -= 1) {
            peer_indices.items[pj] = peer_indices.items[pj - 1];
        }
        peer_indices.items[pj] = cur_idx;
    }

    let first_peer = true;
    for (idx of peer_indices.items) {
        const slot = g_bc_slots.items[idx];
        let peer_data = jsUndefined();
        if (first_peer) {
            peer_data = JS_DupValue(ctx, cloned_base);
            first_peer = false;
        } else {
            const c2 = structuredCloneInternal(ctx, cloned_base, jsUndefined(), jsUndefined(), jsUndefined());
            if (!c2.ok) {
                clearPendingException(ctx);
                continue;
            }
            JS_FreeValue(ctx, c2.ports);
            peer_data = c2.data;
        }
        let fdata: [3]JSValue = [slot.bc_obj, peer_data, origin_val];
        const task_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_bc_deliver_task, "bcDeliver", 0, 0, 3, @ptrCast(&fdata)) };
        JS_FreeValue(ctx, peer_data);
        enqueueMessageTask(ctx, task_fn);
        JS_FreeValue(ctx, task_fn);
    }

    return jsUndefined();
}

@c fn qjs_broadcastchannel_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_broadcastchannel_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*BroadcastChannelData, @ptrCast(ptr.?)) };
    if (data.closed) return jsUndefined();
    data.closed = true;
    updateBcKeepalive(ctx, this_val, data);
    if (data.bc_id > 0) {
        const global = JS_GetGlobalObject(ctx);
        const bc_close = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_bc_close") };
        if (JS_IsFunction(ctx, bc_close)) {
            let args: [1]JSValue = [jsInt(@intCast(data.bc_id))];
            const r = unsafe { JS_Call(ctx, bc_close, global, 1, @ptrCast(&args)) };
            if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, bc_close);
        JS_FreeValue(ctx, global);
    }
    return jsUndefined();
}

@c fn qjs_capsurf_bc_deliver(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    let ch_id32: i32 = 0;
    if (JS_ToInt32(ctx, &ch_id32, unsafe { argv[0] }) < 0) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    const ch_id: i64 = @intCast(ch_id32);

    let target_obj = jsUndefined();
    let found = false;
    for (slot of g_bc_slots.items) {
        if (!slot.active) continue;
        if (slot_ctx := slot.ctx) {
            if (slot_ctx != ctx) continue;
        } else {
            continue;
        }
        if (pdata := slot.data_ptr) {
            if (pdata.bc_id == ch_id && !pdata.closed) {
                if (isBcOwnerDetached(ctx, pdata)) return jsUndefined();
                target_obj = slot.bc_obj;
                found = true;
                break;
            }
        }
    }
    if (!found) return jsUndefined();

    const origin_arg = unsafe { argv[1] };
    let olen: usize = 0;
    let origin_slice: []const u8 = "null";
    let optr: [*]const u8!? = null;
    if (!jsIsUndefined(origin_arg) && !jsIsNull(origin_arg)) {
        optr = JS_ToCStringLen2(ctx, &olen, origin_arg, 0);
        if (optr != null) {
            origin_slice = unsafe { optr.?[0..olen] };
            if (std.mem.startsWith(u8, origin_slice, "opaque:")) {
                origin_slice = "null";
            } else if (pipe_idx := std.mem.indexOfScalar(u8, origin_slice, '|')) {
                origin_slice = origin_slice[0..pipe_idx];
            }
        }
    }

    const json_arg = unsafe { argv[2] };
    let msg_data = jsUndefined();
    let jlen: usize = 0;
    if (jptr := JS_ToCStringLen2(ctx, &jlen, json_arg, 0)) {
        const parsed = unsafe { JS_ParseJSON(ctx, @ptrCast(jptr), jlen, "<bc>") };
        if (jsIsException(parsed)) {
            clearPendingException(ctx);
            msg_data = JS_DupValue(ctx, json_arg);
        } else {
            msg_data = decodeBcCrossCtxValue(ctx, parsed, 0);
            JS_FreeValue(ctx, parsed);
        }
        JS_FreeCString(ctx, jptr);
    } else {
        clearPendingException(ctx);
        msg_data = JS_DupValue(ctx, json_arg);
    }

    const evt = createMessageEventObj(ctx, "message", msg_data, jsUndefined(), origin_slice, false);
    if (optr != null) JS_FreeCString(ctx, optr);
    JS_FreeValue(ctx, msg_data);
    dispatchEventOnTarget(ctx, target_obj, evt);
    JS_FreeValue(ctx, evt);
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// Registration Entry Point
// ---------------------------------------------------------------------------

pub fn registerMessagingClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // Resolve EventTarget.prototype
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "EventTarget") };
    defer JS_FreeValue(ctx, et_ctor);
    let et_proto = jsUndefined();
    if (!jsIsUndefined(et_ctor) && !jsIsException(et_ctor)) {
        et_proto = unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") };
    }
    defer JS_FreeValue(ctx, et_proto);

    // 1. structuredClone & __capsurf_structured_clone
    webidlDefineMethod(ctx, global_obj, "structuredClone", qjs_structured_clone, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_structured_clone", qjs_capsurf_structured_clone, 4);
    webidlDefineMethod(ctx, global_obj, "__capsurf_close_message_ports_for_window", qjs_capsurf_close_message_ports_for_window, 1);

    // 2. MessagePort (inherits EventTarget.prototype)
    if (g_messageport_class_id == 0) * = JS_NewClassID(rt, &g_messageport_class_id);
    let mp_def = JSClassDef{
        class_name: "MessagePort",
        finalizer: qjs_messageport_finalizer,
        gc_mark: qjs_messageport_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_messageport_class_id, &mp_def);
    webidlRegisterDescriptor(g_messageport_class_id, 0, "MessagePort");
    const mp_proto = JS_NewObject(ctx);
    if (!jsIsUndefined(et_proto) && !jsIsException(et_proto) && et_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, mp_proto, et_proto);
    }
    webidlDefineGetterSetter(ctx, mp_proto, "onmessage", qjs_messageport_get_onmessage, qjs_messageport_set_onmessage);
    webidlDefineGetterSetter(ctx, mp_proto, "onmessageerror", qjs_messageport_get_onmessageerror, qjs_messageport_set_onmessageerror);
    webidlDefineGetterSetter(ctx, mp_proto, "onclose", qjs_messageport_get_onclose, qjs_messageport_set_onclose);
    webidlDefineMethod(ctx, mp_proto, "start", qjs_messageport_start, 0);
    webidlDefineMethod(ctx, mp_proto, "close", qjs_messageport_close, 0);
    webidlDefineMethod(ctx, mp_proto, "postMessage", qjs_messageport_postmessage, 1);
    webidlDefineToStringTag(ctx, mp_proto, "MessagePort");
    JS_SetClassProto(ctx, g_messageport_class_id, JS_DupValue(ctx, mp_proto));
    const mp_ctor = unsafe { JS_NewCFunction2(ctx, qjs_messageport_ctor, "MessagePort", 0, JS_CFUNC_constructor, 0) };
    if (!jsIsUndefined(et_ctor) && !jsIsException(et_ctor) && JS_IsFunction(ctx, et_ctor)) {
        * = JS_SetPrototype(ctx, mp_ctor, et_ctor);
    }
    * = JS_SetConstructor(ctx, mp_ctor, mp_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "MessagePort", mp_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, mp_proto);

    // 3. MessageChannel
    if (g_messagechannel_class_id == 0) * = JS_NewClassID(rt, &g_messagechannel_class_id);
    let mc_def = JSClassDef{
        class_name: "MessageChannel",
        finalizer: qjs_messagechannel_finalizer,
        gc_mark: qjs_messagechannel_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_messagechannel_class_id, &mc_def);
    webidlRegisterDescriptor(g_messagechannel_class_id, 0, "MessageChannel");
    const mc_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, mc_proto, "port1", qjs_messagechannel_get_port1, null);
    webidlDefineGetterSetter(ctx, mc_proto, "port2", qjs_messagechannel_get_port2, null);
    webidlDefineToStringTag(ctx, mc_proto, "MessageChannel");
    JS_SetClassProto(ctx, g_messagechannel_class_id, JS_DupValue(ctx, mc_proto));
    const mc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_messagechannel_ctor, "MessageChannel", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, mc_ctor, mc_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "MessageChannel", mc_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, mc_proto);

    // 4. BroadcastChannel (inherits EventTarget.prototype)
    if (g_broadcastchannel_class_id == 0) * = JS_NewClassID(rt, &g_broadcastchannel_class_id);
    let bc_def = JSClassDef{
        class_name: "BroadcastChannel",
        finalizer: qjs_broadcastchannel_finalizer,
        gc_mark: qjs_broadcastchannel_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_broadcastchannel_class_id, &bc_def);
    webidlRegisterDescriptor(g_broadcastchannel_class_id, 0, "BroadcastChannel");
    const bc_proto = JS_NewObject(ctx);
    if (!jsIsUndefined(et_proto) && !jsIsException(et_proto) && et_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, bc_proto, et_proto);
    }
    webidlDefineGetterSetter(ctx, bc_proto, "name", qjs_broadcastchannel_get_name, null);
    webidlDefineGetterSetter(ctx, bc_proto, "onmessage", qjs_broadcastchannel_get_onmessage, qjs_broadcastchannel_set_onmessage);
    webidlDefineGetterSetter(ctx, bc_proto, "onmessageerror", qjs_broadcastchannel_get_onmessageerror, qjs_broadcastchannel_set_onmessageerror);
    webidlDefineMethod(ctx, bc_proto, "postMessage", qjs_broadcastchannel_postmessage, 1);
    webidlDefineMethod(ctx, bc_proto, "close", qjs_broadcastchannel_close, 0);
    if (!jsIsUndefined(et_proto) && !jsIsException(et_proto) && et_proto.tag == JS_TAG_OBJECT) {
        const orig_ael = unsafe { JS_GetPropertyStr(ctx, et_proto, "addEventListener") };
        if (JS_IsFunction(ctx, orig_ael)) {
            let fdata: [1]JSValue = [orig_ael];
            const bc_ael = unsafe { JS_NewCFunctionData2(ctx, qjs_broadcastchannel_add_event_listener, "addEventListener", 2, 0, 1, @ptrCast(&fdata[0])) };
            unsafe { * = JS_DefinePropertyValueStr(ctx, bc_proto, "addEventListener", bc_ael, JS_PROP_C_W_E); }
        }
        JS_FreeValue(ctx, orig_ael);
    }
    webidlDefineToStringTag(ctx, bc_proto, "BroadcastChannel");
    JS_SetClassProto(ctx, g_broadcastchannel_class_id, JS_DupValue(ctx, bc_proto));
    const bc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_broadcastchannel_ctor, "BroadcastChannel", 1, JS_CFUNC_constructor, 0) };
    if (!jsIsUndefined(et_ctor) && !jsIsException(et_ctor) && JS_IsFunction(ctx, et_ctor)) {
        * = JS_SetPrototype(ctx, bc_ctor, et_ctor);
    }
    * = JS_SetConstructor(ctx, bc_ctor, bc_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "BroadcastChannel", bc_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, bc_proto);

    webidlDefineMethod(ctx, global_obj, "__capsurf_bc_deliver", qjs_capsurf_bc_deliver, 3);
}
