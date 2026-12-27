// src/js/impl/idb_impl.cp
// Native CP implementation for W3C IndexedDB 3.0 backed by cap:web/idb (SQLite)

import std from "std";
import { OwnedBytes, ManagedVec } from "cap:col";
import {
    IDBError,
    IDBTransactionMode,
    IDBTransactionState,
    IDBOpenStatus,
    IDBCursorDirection,
    ObjectStoreOptions,
    IndexOptions,
    IDBKeyKind,
    IDBKey,
    IDBRecord,
    IDBKeyRange,
    IDBCursor,
    IDBIndex,
    IDBObjectStore,
    IDBTransaction,
    IDBDatabase,
    freeRecords,
    freeKeys,
} from "cap:web/idb";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_TAG_STRING,
    JS_TAG_UNDEFINED,
    JS_TAG_NULL,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_IsArray,
    JS_IsFunction,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_ToFloat64,
    JS_ToInt32,
    JS_ToBool,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_GetArrayBuffer,
    JS_GetTypedArrayBuffer,
    JS_NewArrayBufferCopy,
    JS_JSONStringify,
    JS_ParseJSON,
    JS_GetException,
    JS_NewPromiseCapability,
    JS_PROP_C_W_E,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    jsInt,
    jsFloat,
    jsBool,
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
    webidlRequireArgc,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";
import { computeActiveWindowStorageKey } from "./messaging_impl.cp";

@c {
    "quickjs.h",
    fn JS_EnqueueJob(
        ctx: *JSContext,
        job_func: (@c fn(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue),
        argc: i32,
        argv: [*]const JSValue!,
    ): i32;
}

type CStrPtr = [*]const u8!?;

// ---------------------------------------------------------------------------
// Class IDs
// ---------------------------------------------------------------------------

pub let g_idb_key_range_class_id: u32 = 0;
pub let g_idb_factory_class_id: u32 = 0;
pub let g_idb_database_class_id: u32 = 0;
pub let g_idb_transaction_class_id: u32 = 0;
pub let g_idb_object_store_class_id: u32 = 0;
pub let g_idb_index_class_id: u32 = 0;
pub let g_idb_cursor_class_id: u32 = 0;
pub let g_idb_cursor_with_value_class_id: u32 = 0;
pub let g_idb_request_class_id: u32 = 0;
pub let g_idb_open_db_request_class_id: u32 = 0;
pub let g_idb_version_change_event_class_id: u32 = 0;

// ---------------------------------------------------------------------------
// Internal Data Structures
// ---------------------------------------------------------------------------

struct KeyRangeData {
    range: IDBKeyRange,
}

struct DbEntry {
    origin: []u8,
    name: []u8,
    db: IDBDatabase,
    closed: bool,
    active_upgrade_tx_count: i32 = 0,
}

struct DbListNode {
    entry: *DbEntry,
    next: (*DbListNode)?,
}

let g_db_registry_head: (*DbListNode)? = null;

struct FactoryData {
    dummy: u8,
}

struct DatabaseData {
    entry: *DbEntry,
    listeners: JSValue,
}

struct TransactionData {
    tx: IDBTransaction,
    db_entry: *DbEntry,
    db_js: JSValue,
    mode_str: []u8,
    store_names: [][]u8,
    pending_count: i32,
    finished: bool,
    aborted: bool,
    owns_sqlite_tx: bool = true,
    error_val: JSValue,
    listeners: JSValue,
}

struct ObjectStoreData {
    store: IDBObjectStore,
    name: []u8,
    tx_js: JSValue,
    tx_data: *TransactionData,
    auto_increment: bool,
    key_path_val: JSValue,
}

struct IndexData {
    index: IDBIndex,
    name: []u8,
    store_js: JSValue,
    store_data: *ObjectStoreData,
    key_path_val: JSValue,
    unique: bool,
    multi_entry: bool,
}

struct CursorData {
    cursor: IDBCursor,
    source_js: JSValue,
    request_js: JSValue,
    direction_str: []u8,
    key_only: bool,
    got_value: bool,
    tx_data: *TransactionData,
}

struct RequestData {
    ready_state: u8, // 0 = pending, 1 = done
    result: JSValue,
    error_val: JSValue,
    source: JSValue,
    transaction: JSValue,
    listeners: JSValue,
}

struct VersionChangeEventData {
    event_type: []u8,
    old_version: u64,
    new_version: u64,
    has_new_version: bool,
    target: JSValue,
    current_target: JSValue,
}

// ---------------------------------------------------------------------------
// Helpers: String, Error, DOMException, Event Dispatch
// ---------------------------------------------------------------------------

fn dupSlice(alloc: std.mem.Allocator, s: []const u8): ([]u8)? {
    // Low-level heap copy for QuickJS GC-finalizer-owned opaque structs and cap:web/idb APIs.
    const out = unsafe { alloc.alloc(u8, s.len) } catch return null;
    if (s.len > 0) @memcpy(out, s);
    return out;
}

fn freeStringList(alloc: std.mem.Allocator, list: [][]u8) {
    let i: usize = 0;
    while (i < list.len) : (i += 1) {
        if (list[i].len > 0) unsafe { alloc.free(list[i]); }
    }
    if (list.len > 0) unsafe { alloc.free(list); }
}

fn jsValToSlice(ctx: *JSContext, val: JSValue): ([]const u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    return unsafe { ptr.?[0..len] };
}

fn makeJsString(ctx: *JSContext, s: []const u8): JSValue {
    if (s.len == 0) {
        return unsafe { JS_NewStringLen(ctx, @ptrCast(""), 0) };
    }
    return unsafe { JS_NewStringLen(ctx, @ptrCast(s.ptr), s.len) };
}

fn createDomExceptionVal(ctx: *JSContext, msg: []const u8, dom_name: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "DOMException") };
    defer JS_FreeValue(ctx, ctor);

    if (jsIsUndefined(ctor) || jsIsException(ctor)) {
        const err_obj = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, err_obj, "name", makeJsString(ctx, dom_name)) };
        * = unsafe { JS_SetPropertyStr(ctx, err_obj, "message", makeJsString(ctx, msg)) };
        return err_obj;
    }

    const msg_val = makeJsString(ctx, msg);
    const name_val = makeJsString(ctx, dom_name);
    let args: [2]JSValue = [msg_val, name_val];
    const obj = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args)) };
    JS_FreeValue(ctx, msg_val);
    JS_FreeValue(ctx, name_val);
    if (jsIsException(obj)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        const fallback = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, fallback, "name", makeJsString(ctx, dom_name)) };
        * = unsafe { JS_SetPropertyStr(ctx, fallback, "message", makeJsString(ctx, msg)) };
        return fallback;
    }
    return obj;
}

fn idbErrorToName(e: anyerror): []const u8 {
    if (e == IDBError.ConstraintError) return "ConstraintError";
    if (e == IDBError.NotFoundError) return "NotFoundError";
    if (e == IDBError.ReadOnlyError) return "ReadOnlyError";
    if (e == IDBError.InvalidStateError) return "InvalidStateError";
    if (e == IDBError.TransactionInactiveError) return "TransactionInactiveError";
    if (e == IDBError.VersionError) return "VersionError";
    if (e == IDBError.AbortError) return "AbortError";
    if (e == IDBError.DataCloneError) return "DataCloneError";
    if (e == IDBError.BlockedError) return "BlockedError";
    if (e == IDBError.DataError || e == IDBError.InvalidKey || e == IDBError.InvalidKeyRange) return "DataError";
    if (e == IDBError.OutOfMemory) return "QuotaExceededError";
    return "UnknownError";
}

fn throwIdbError(ctx: *JSContext, e: anyerror, msg: []const u8): JSValue {
    return webidlThrowDOMException(ctx, msg, idbErrorToName(e));
}

fn createIdbEvent(ctx: *JSContext, ev_type: []const u8, target: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);

    let ev = jsUndefined();
    if (!jsIsUndefined(ev_ctor) && !jsIsException(ev_ctor)) {
        const tval = makeJsString(ctx, ev_type);
        let args: [1]JSValue = [tval];
        ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 1, @ptrCast(&args)) };
        JS_FreeValue(ctx, tval);
        if (jsIsException(ev)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
            ev = jsUndefined();
        }
    }
    if (jsIsUndefined(ev)) {
        ev = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, ev, "type", makeJsString(ctx, ev_type)) };
    }
    * = unsafe { JS_DefinePropertyValueStr(ctx, ev, "target", JS_DupValue(ctx, target), JS_PROP_C_W_E) };
    * = unsafe { JS_DefinePropertyValueStr(ctx, ev, "currentTarget", JS_DupValue(ctx, target), JS_PROP_C_W_E) };
    return ev;
}

fn addEventListenerToObj(ctx: *JSContext, listeners: JSValue, ev_type: []const u8, fn_val: JSValue) {
    if (!JS_IsFunction(ctx, fn_val)) return;
    let name_buf: [64]u8 = [0; 64];
    const nlen = @min(ev_type.len, name_buf.len - 1);
    @memcpy(name_buf[0..nlen], ev_type[0..nlen]);
    name_buf[nlen] = 0;

    let arr = unsafe { JS_GetPropertyStr(ctx, listeners, @ptrCast(&name_buf)) };
    if (!JS_IsArray(arr)) {
        JS_FreeValue(ctx, arr);
        arr = JS_NewArray(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, listeners, @ptrCast(&name_buf), JS_DupValue(ctx, arr)) };
    }
    const len_val = unsafe { JS_GetPropertyStr(ctx, arr, "length") };
    let len_i: i32 = 0;
    * = JS_ToInt32(ctx, &len_i, len_val);
    JS_FreeValue(ctx, len_val);
    * = JS_SetPropertyUint32(ctx, arr, @intCast(len_i), JS_DupValue(ctx, fn_val));
    JS_FreeValue(ctx, arr);
}

fn removeEventListenerFromObj(ctx: *JSContext, listeners: JSValue, ev_type: []const u8, fn_val: JSValue) {
    let name_buf: [64]u8 = [0; 64];
    const nlen = @min(ev_type.len, name_buf.len - 1);
    @memcpy(name_buf[0..nlen], ev_type[0..nlen]);
    name_buf[nlen] = 0;

    const arr = unsafe { JS_GetPropertyStr(ctx, listeners, @ptrCast(&name_buf)) };
    defer JS_FreeValue(ctx, arr);
    if (!JS_IsArray(arr)) return;

    const len_val = unsafe { JS_GetPropertyStr(ctx, arr, "length") };
    let len_i: i32 = 0;
    * = JS_ToInt32(ctx, &len_i, len_val);
    JS_FreeValue(ctx, len_val);

    const new_arr = JS_NewArray(ctx);
    let out_idx: u32 = 0;
    let i: i32 = 0;
    while (i < len_i) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, arr, @intCast(i));
        if (item.tag == fn_val.tag && item.u.uint64 == fn_val.u.uint64) {
            JS_FreeValue(ctx, item);
        } else {
            * = JS_SetPropertyUint32(ctx, new_arr, out_idx, item);
            out_idx += 1;
        }
    }
    * = unsafe { JS_SetPropertyStr(ctx, listeners, @ptrCast(&name_buf), new_arr) };
}

fn dispatchEventOnObj(ctx: *JSContext, target: JSValue, listeners: JSValue, ev: JSValue) {
    const type_val = unsafe { JS_GetPropertyStr(ctx, ev, "type") };
    defer JS_FreeValue(ctx, type_val);
    let tlen: usize = 0;
    const tptr = JS_ToCStringLen2(ctx, &tlen, type_val, 0);
    if (tptr == null) return;
    defer JS_FreeCString(ctx, tptr);
    const ev_type = unsafe { tptr.?[0..tlen] };

    // Snapshot registered listeners before invoking on<type> handler so
    // listeners added during dispatch do not receive the current event.
    let name_buf: [64]u8 = [0; 64];
    const nlen = @min(ev_type.len, name_buf.len - 1);
    @memcpy(name_buf[0..nlen], ev_type[0..nlen]);
    name_buf[nlen] = 0;

    let snap_arr = jsUndefined();
    let snap_len: i32 = 0;
    const arr = unsafe { JS_GetPropertyStr(ctx, listeners, @ptrCast(&name_buf)) };
    if (JS_IsArray(arr)) {
        const len_val = unsafe { JS_GetPropertyStr(ctx, arr, "length") };
        * = JS_ToInt32(ctx, &snap_len, len_val);
        JS_FreeValue(ctx, len_val);
        if (snap_len > 0) {
            snap_arr = JS_NewArray(ctx);
            let si: i32 = 0;
            while (si < snap_len) : (si += 1) {
                const item = JS_GetPropertyUint32(ctx, arr, @intCast(si));
                * = JS_SetPropertyUint32(ctx, snap_arr, @intCast(si), item);
            }
        }
    }
    JS_FreeValue(ctx, arr);
    defer JS_FreeValue(ctx, snap_arr);

    // 1. Call on<type> handler if present
    let on_buf: [70]u8 = [0; 70];
    on_buf[0] = 'o';
    on_buf[1] = 'n';
    const copy_len = @min(ev_type.len, on_buf.len - 3);
    @memcpy(on_buf[2 .. 2 + copy_len], ev_type[0..copy_len]);
    on_buf[2 + copy_len] = 0;

    const on_fn = unsafe { JS_GetPropertyStr(ctx, target, @ptrCast(&on_buf)) };
    if (JS_IsFunction(ctx, on_fn)) {
        let args: [1]JSValue = [ev];
        const res = unsafe { JS_Call(ctx, on_fn, target, 1, @ptrCast(&args)) };
        if (jsIsException(res)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        } else {
            JS_FreeValue(ctx, res);
        }
    }
    JS_FreeValue(ctx, on_fn);

    // 2. Call snapshotted listeners
    if (!JS_IsArray(snap_arr)) return;
    let i: i32 = 0;
    while (i < snap_len) : (i += 1) {
        const fn_item = JS_GetPropertyUint32(ctx, snap_arr, @intCast(i));
        if (JS_IsFunction(ctx, fn_item)) {
            let args: [1]JSValue = [ev];
            const res = unsafe { JS_Call(ctx, fn_item, target, 1, @ptrCast(&args)) };
            if (jsIsException(res)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            } else {
                JS_FreeValue(ctx, res);
            }
        }
        JS_FreeValue(ctx, fn_item);
    }
}

// ---------------------------------------------------------------------------
// DOMStringList-like Array Helper
// ---------------------------------------------------------------------------

@c fn qjs_domstringlist_contains(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsBool(false);
    let qlen: usize = 0;
    const qptr = JS_ToCStringLen2(ctx, &qlen, unsafe { argv[0] }, 0);
    if (qptr == null) return jsException();
    defer JS_FreeCString(ctx, qptr);
    const target = unsafe { qptr.?[0..qlen] };

    const len_val = unsafe { JS_GetPropertyStr(ctx, this_val, "length") };
    let len_i: i32 = 0;
    * = JS_ToInt32(ctx, &len_i, len_val);
    JS_FreeValue(ctx, len_val);

    let i: i32 = 0;
    while (i < len_i) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, this_val, @intCast(i));
        let ilen: usize = 0;
        const iptr = JS_ToCStringLen2(ctx, &ilen, item, 0);
        if (iptr != null) {
            const is_eq = std.mem.eql(u8, unsafe { iptr.?[0..ilen] }, target);
            JS_FreeCString(ctx, iptr);
            JS_FreeValue(ctx, item);
            if (is_eq) return jsBool(true);
        } else {
            JS_FreeValue(ctx, item);
        }
    }
    return jsBool(false);
}

@c fn qjs_domstringlist_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsNull();
    let idx: i32 = 0;
    if (JS_ToInt32(ctx, &idx, unsafe { argv[0] }) < 0) return jsException();
    if (idx < 0) return jsNull();

    const len_val = unsafe { JS_GetPropertyStr(ctx, this_val, "length") };
    let len_i: i32 = 0;
    * = JS_ToInt32(ctx, &len_i, len_val);
    JS_FreeValue(ctx, len_val);

    if (idx >= len_i) return jsNull();
    return JS_GetPropertyUint32(ctx, this_val, @intCast(idx));
}

fn makeDomStringList(ctx: *JSContext, names: [][]u8): JSValue {
    const arr = JS_NewArray(ctx);
    let i: usize = 0;
    while (i < names.len) : (i += 1) {
        * = JS_SetPropertyUint32(ctx, arr, @intCast(i), makeJsString(ctx, names[i]));
    }
    webidlDefineMethod(ctx, arr, "contains", qjs_domstringlist_contains, 1);
    webidlDefineMethod(ctx, arr, "item", qjs_domstringlist_item, 1);
    return arr;
}

// ---------------------------------------------------------------------------
// Key & KeyRange Conversion
// ---------------------------------------------------------------------------

fn isJsDate(ctx: *JSContext, val: JSValue): bool {
    if (val.tag != JS_TAG_OBJECT) return false;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const date_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Date") };
    defer JS_FreeValue(ctx, date_ctor);
    if (jsIsUndefined(date_ctor)) return false;
    const get_time = unsafe { JS_GetPropertyStr(ctx, val, "getTime") };
    defer JS_FreeValue(ctx, get_time);
    if (!JS_IsFunction(ctx, get_time)) return false;

    const obj_proto = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
    defer JS_FreeValue(ctx, obj_proto);
    const proto = unsafe { JS_GetPropertyStr(ctx, obj_proto, "prototype") };
    defer JS_FreeValue(ctx, proto);
    const to_str = unsafe { JS_GetPropertyStr(ctx, proto, "toString") };
    defer JS_FreeValue(ctx, to_str);
    const res = unsafe { JS_Call(ctx, to_str, val, 0, @ptrCast(&val)) };
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    let slen: usize = 0;
    const sptr = JS_ToCStringLen2(ctx, &slen, res, 0);
    if (sptr == null) return false;
    defer JS_FreeCString(ctx, sptr);
    return std.mem.eql(u8, unsafe { sptr.?[0..slen] }, "[object Date]");
}

fn jsToIdbKey(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): IDBKey! {
    if (val.tag == JS_TAG_INT || val.tag == JS_TAG_FLOAT64) {
        let num: f64 = 0.0;
        if (JS_ToFloat64(ctx, &num, val) < 0) return IDBError.DataError;
        return IDBKey.number(num);
    }
    if (val.tag == JS_TAG_STRING) {
        let slen: usize = 0;
        const sptr = JS_ToCStringLen2(ctx, &slen, val, 0);
        if (sptr == null) return IDBError.DataError;
        defer JS_FreeCString(ctx, sptr);
        return IDBKey.fromString(alloc, unsafe { sptr.?[0..slen] });
    }
    if (val.tag == JS_TAG_OBJECT) {
        if (JS_IsArray(val)) {
            const len_val = unsafe { JS_GetPropertyStr(ctx, val, "length") };
            let len_i: i32 = 0;
            * = JS_ToInt32(ctx, &len_i, len_val);
            JS_FreeValue(ctx, len_val);
            if (len_i < 0) return IDBError.DataError;
            const n: usize = @intCast(len_i);
            if (n == 0) {
                let empty: [0]IDBKey = [];
                return IDBKey.fromArray(alloc, empty[0..0]);
            }
            let items = ManagedVec<IDBKey>.init(alloc);
            items.reserve(n) catch return IDBError.OutOfMemory;
            errdefer {
                let j: usize = 0;
                while (j < items.items.len) : (j += 1) {
                    items.items[j].deinit(alloc);
                }
            }
            let i: usize = 0;
            while (i < n) : (i += 1) {
                const elem = JS_GetPropertyUint32(ctx, val, @intCast(i));
                const k = jsToIdbKey(ctx, alloc, elem) catch |e| {
                    JS_FreeValue(ctx, elem);
                    return e;
                };
                JS_FreeValue(ctx, elem);
                items.push(k) catch {
                    let mk = k;
                    mk.deinit(alloc);
                    return IDBError.OutOfMemory;
                };
            }
            const res = IDBKey.fromArray(alloc, items.items)?;
            let j: usize = 0;
            while (j < items.items.len) : (j += 1) {
                items.items[j].deinit(alloc);
            }
            return res;
        }

        if (isJsDate(ctx, val)) {
            const get_time = unsafe { JS_GetPropertyStr(ctx, val, "getTime") };
            defer JS_FreeValue(ctx, get_time);
            const t_val = unsafe { JS_Call(ctx, get_time, val, 0, @ptrCast(&val)) };
            defer JS_FreeValue(ctx, t_val);
            if (jsIsException(t_val)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
                return IDBError.DataError;
            }
            let ms: f64 = 0.0;
            if (JS_ToFloat64(ctx, &ms, t_val) < 0) return IDBError.DataError;
            return IDBKey.date(ms);
        }

        let ab_len: usize = 0;
        if (ab_ptr := JS_GetArrayBuffer(ctx, &ab_len, val)) {
            return IDBKey.fromBinary(alloc, unsafe { ab_ptr[0..ab_len] });
        }

        let offset: usize = 0;
        let byte_len: usize = 0;
        let bpe: usize = 0;
        const view_ab = JS_GetTypedArrayBuffer(ctx, val, &offset, &byte_len, &bpe);
        if (!jsIsException(view_ab)) {
            defer JS_FreeValue(ctx, view_ab);
            let full_len: usize = 0;
            if (full_ptr := JS_GetArrayBuffer(ctx, &full_len, view_ab)) {
                if (offset + byte_len <= full_len) {
                    return IDBKey.fromBinary(alloc, unsafe { full_ptr[offset .. offset + byte_len] });
                }
            }
        } else {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        }
    }
    return IDBError.DataError;
}

fn idbKeyToJs(ctx: *JSContext, key: IDBKey): JSValue {
    if (key.kind == IDBKeyKind.Number) {
        return jsFloat(key.num);
    }
    if (key.kind == IDBKeyKind.String) {
        return makeJsString(ctx, key.bytes);
    }
    if (key.kind == IDBKeyKind.Date) {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const date_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Date") };
        defer JS_FreeValue(ctx, date_ctor);
        const ms_val = jsFloat(key.num);
        let args: [1]JSValue = [ms_val];
        return unsafe { JS_CallConstructor(ctx, date_ctor, 1, @ptrCast(&args)) };
    }
    if (key.kind == IDBKeyKind.Binary) {
        if (key.bytes.len == 0) {
            return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(""), 0) };
        }
        return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(key.bytes.ptr), key.bytes.len) };
    }
    if (key.kind == IDBKeyKind.Array) {
        const arr = JS_NewArray(ctx);
        let i: usize = 0;
        while (i < key.items.len) : (i += 1) {
            * = JS_SetPropertyUint32(ctx, arr, @intCast(i), idbKeyToJs(ctx, key.items[i]));
        }
        return arr;
    }
    return jsUndefined();
}

fn cloneKeyRange(alloc: std.mem.Allocator, src: IDBKeyRange): IDBKeyRange! {
    let lo_copy: IDBKey? = null;
    if (lo := src.lower) {
        lo_copy = lo.clone(alloc)?;
    }
    errdefer {
        if (l := lo_copy) {
            let mut_l = l;
            mut_l.deinit(alloc);
        }
    }
    let hi_copy: IDBKey? = null;
    if (hi := src.upper) {
        hi_copy = hi.clone(alloc)?;
    }
    return IDBKeyRange {
        lower: lo_copy,
        upper: hi_copy,
        lower_open: src.lower_open,
        upper_open: src.upper_open,
    };
}

fn makeOnlyKeyRange(alloc: std.mem.Allocator, k: IDBKey): IDBKeyRange! {
    k.validate()?;
    const k_upper = k.clone(alloc)?;
    return IDBKeyRange {
        lower: k,
        upper: k_upper,
        lower_open: false,
        upper_open: false,
    };
}

fn freeKeyRange(alloc: std.mem.Allocator, r: *IDBKeyRange) {
    if (lo := r.lower) {
        let mut_l = lo;
        mut_l.deinit(alloc);
        r.lower = null;
    }
    if (hi := r.upper) {
        let mut_h = hi;
        mut_h.deinit(alloc);
        r.upper = null;
    }
}

fn jsToIdbKeyRange(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): (IDBKeyRange?)! {
    if (jsIsUndefined(val) || jsIsNull(val)) {
        return null;
    }
    if (val.tag == JS_TAG_OBJECT) {
        if (ptr := JS_GetOpaque(val, g_idb_key_range_class_id)) {
            const kr = unsafe { @as(*KeyRangeData, @ptrCast(ptr)) };
            return cloneKeyRange(alloc, kr.range)?;
        }
    }
    let k = jsToIdbKey(ctx, alloc, val)?;
    const res = makeOnlyKeyRange(alloc, k) catch |e| {
        k.deinit(alloc);
        return e;
    };
    return res;
}

fn parseDirection(ctx: *JSContext, val: JSValue): IDBCursorDirection! {
    if (jsIsUndefined(val)) return IDBCursorDirection.Next;
    let dlen: usize = 0;
    const dptr = JS_ToCStringLen2(ctx, &dlen, val, 0);
    if (dptr == null) return IDBError.DataError;
    defer JS_FreeCString(ctx, dptr);
    const s = unsafe { dptr.?[0..dlen] };
    if (std.mem.eql(u8, s, "next")) return IDBCursorDirection.Next;
    if (std.mem.eql(u8, s, "nextunique")) return IDBCursorDirection.NextUnique;
    if (std.mem.eql(u8, s, "prev")) return IDBCursorDirection.Prev;
    if (std.mem.eql(u8, s, "prevunique")) return IDBCursorDirection.PrevUnique;
    return IDBError.DataError;
}

fn directionToStr(dir: IDBCursorDirection): []const u8 {
    if (dir == IDBCursorDirection.Next) return "next";
    if (dir == IDBCursorDirection.NextUnique) return "nextunique";
    if (dir == IDBCursorDirection.Prev) return "prev";
    return "prevunique";
}

fn stringifyJsValue(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): ([]u8)! {
    if (jsIsUndefined(val)) {
        return dupSlice(alloc, "null") ?? return IDBError.OutOfMemory;
    }
    let target_val = JS_DupValue(ctx, val);
    defer JS_FreeValue(ctx, target_val);
    if (val.tag == JS_TAG_OBJECT) {
        if (JS_IsFunction(ctx, val)) return IDBError.DataCloneError;
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const sc_fn = JS_GetPropertyStr(ctx, g, "structuredClone");
        defer JS_FreeValue(ctx, sc_fn);
        if (JS_IsFunction(ctx, sc_fn)) {
            let sc_args: [1]JSValue = [val];
            const cloned = unsafe { JS_Call(ctx, sc_fn, jsUndefined(), 1, @ptrCast(&sc_args[0])) };
            if (jsIsException(cloned)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
                return IDBError.DataCloneError;
            }
            JS_FreeValue(ctx, target_val);
            target_val = cloned;
        }
    }
    const jstr = JS_JSONStringify(ctx, target_val, jsUndefined(), jsUndefined());
    if (jsIsException(jstr)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return IDBError.DataCloneError;
    }
    defer JS_FreeValue(ctx, jstr);
    if (jsIsUndefined(jstr)) {
        return dupSlice(alloc, "null") ?? return IDBError.OutOfMemory;
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, jstr, 0);
    if (ptr == null) return IDBError.DataCloneError;
    defer JS_FreeCString(ctx, ptr);
    return dupSlice(alloc, unsafe { ptr.?[0..len] }) ?? return IDBError.OutOfMemory;
}

fn parseJsValue(ctx: *JSContext, json_bytes: []const u8): JSValue {
    if (json_bytes.len == 0) return jsUndefined();
    const alloc = std.heap.c_allocator;
    let zbuf = OwnedBytes.init(alloc);
    zbuf.appendSlice(json_bytes) catch return jsUndefined();
    zbuf.appendByte(0) catch return jsUndefined();
    const res = unsafe { JS_ParseJSON(ctx, @ptrCast(zbuf.asSlice().ptr), json_bytes.len, "idb") };
    if (jsIsException(res)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return jsUndefined();
    }
    return res;
}

// ---------------------------------------------------------------------------
// IDBKeyRange Implementation
// ---------------------------------------------------------------------------

@c fn qjs_idb_key_range_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_idb_key_range_class_id)) {
        const data = unsafe { @as(*KeyRangeData, @ptrCast(ptr)) };
        freeKeyRange(std.heap.c_allocator, &data.range);
        unsafe { std.heap.c_allocator.destroy(data); } // QuickJS GC finalizer
    }
}

@c fn qjs_idb_key_range_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn wrapKeyRange(ctx: *JSContext, r: IDBKeyRange): JSValue {
    const alloc = std.heap.c_allocator;
    // QuickJS opaque state freed by qjs_idb_key_range_finalizer
    let data = unsafe { alloc.create(KeyRangeData) } catch {
        let mr = r;
        freeKeyRange(alloc, &mr);
        return jsException();
    };
    data.range = r;
    const obj = JS_NewObjectClass(ctx, g_idb_key_range_class_id);
    if (jsIsException(obj)) {
        freeKeyRange(alloc, &data.range);
        unsafe { alloc.destroy(data); }
        return jsException();
    }
    unsafe { * = JS_SetOpaque(obj, @ptrCast(data)); }
    return obj;
}

@c fn qjs_idb_key_range_only(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (!webidlRequireArgc(ctx, argc, 1, "IDBKeyRange", "only")) return jsException();
    const alloc = std.heap.c_allocator;
    let key = jsToIdbKey(ctx, alloc, unsafe { argv[0] }) catch |e| {
        return throwIdbError(ctx, e, "The parameter is not a valid key.");
    };
    const r = makeOnlyKeyRange(alloc, key) catch |e| {
        key.deinit(alloc);
        return throwIdbError(ctx, e, "Invalid key for IDBKeyRange.only");
    };
    return wrapKeyRange(ctx, r);
}

@c fn qjs_idb_key_range_lower_bound(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (!webidlRequireArgc(ctx, argc, 1, "IDBKeyRange", "lowerBound")) return jsException();
    const alloc = std.heap.c_allocator;
    let key = jsToIdbKey(ctx, alloc, unsafe { argv[0] }) catch |e| {
        return throwIdbError(ctx, e, "The parameter is not a valid key.");
    };
    const open = if (argc >= 2) (JS_ToBool(ctx, unsafe { argv[1] }) > 0) else false;
    const r = IDBKeyRange.lowerBound(key, open) catch |e| {
        key.deinit(alloc);
        return throwIdbError(ctx, e, "Invalid key for IDBKeyRange.lowerBound");
    };
    return wrapKeyRange(ctx, r);
}

@c fn qjs_idb_key_range_upper_bound(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (!webidlRequireArgc(ctx, argc, 1, "IDBKeyRange", "upperBound")) return jsException();
    const alloc = std.heap.c_allocator;
    let key = jsToIdbKey(ctx, alloc, unsafe { argv[0] }) catch |e| {
        return throwIdbError(ctx, e, "The parameter is not a valid key.");
    };
    const open = if (argc >= 2) (JS_ToBool(ctx, unsafe { argv[1] }) > 0) else false;
    const r = IDBKeyRange.upperBound(key, open) catch |e| {
        key.deinit(alloc);
        return throwIdbError(ctx, e, "Invalid key for IDBKeyRange.upperBound");
    };
    return wrapKeyRange(ctx, r);
}

@c fn qjs_idb_key_range_bound(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (!webidlRequireArgc(ctx, argc, 2, "IDBKeyRange", "bound")) return jsException();
    const alloc = std.heap.c_allocator;
    let lo = jsToIdbKey(ctx, alloc, unsafe { argv[0] }) catch |e| {
        return throwIdbError(ctx, e, "The lower parameter is not a valid key.");
    };
    let hi = jsToIdbKey(ctx, alloc, unsafe { argv[1] }) catch |e| {
        lo.deinit(alloc);
        return throwIdbError(ctx, e, "The upper parameter is not a valid key.");
    };
    const lo_open = if (argc >= 3) (JS_ToBool(ctx, unsafe { argv[2] }) > 0) else false;
    const hi_open = if (argc >= 4) (JS_ToBool(ctx, unsafe { argv[3] }) > 0) else false;
    const r = IDBKeyRange.bound(lo, hi, lo_open, hi_open) catch |e| {
        lo.deinit(alloc);
        hi.deinit(alloc);
        return throwIdbError(ctx, e, "The lower key is greater than the upper key.");
    };
    return wrapKeyRange(ctx, r);
}

@c fn qjs_idb_key_range_includes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_key_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*KeyRangeData, @ptrCast(ptr.?)) };
    if (!webidlRequireArgc(ctx, argc, 1, "IDBKeyRange", "includes")) return jsException();
    const alloc = std.heap.c_allocator;
    let key = jsToIdbKey(ctx, alloc, unsafe { argv[0] }) catch |e| {
        return throwIdbError(ctx, e, "The parameter is not a valid key.");
    };
    defer key.deinit(alloc);
    const incFn = IDBKeyRange.includes;
    return jsBool(incFn(data.range, key));
}

@c fn qjs_idb_key_range_get_lower(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_key_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*KeyRangeData, @ptrCast(ptr.?)) };
    if (lo := data.range.lower) return idbKeyToJs(ctx, lo);
    return jsUndefined();
}

@c fn qjs_idb_key_range_get_upper(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_key_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*KeyRangeData, @ptrCast(ptr.?)) };
    if (hi := data.range.upper) return idbKeyToJs(ctx, hi);
    return jsUndefined();
}

@c fn qjs_idb_key_range_get_lower_open(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_key_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*KeyRangeData, @ptrCast(ptr.?)) };
    return jsBool(data.range.lower_open);
}

@c fn qjs_idb_key_range_get_upper_open(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_key_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*KeyRangeData, @ptrCast(ptr.?)) };
    return jsBool(data.range.upper_open);
}

// ---------------------------------------------------------------------------
// IDBVersionChangeEvent
// ---------------------------------------------------------------------------

@c fn qjs_idb_vce_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_idb_version_change_event_class_id)) {
        const data = unsafe { @as(*VersionChangeEventData, @ptrCast(ptr)) };
        if (data.event_type.len > 0) unsafe { std.heap.c_allocator.free(data.event_type); }
        JS_FreeValueRT(rt, data.target);
        JS_FreeValueRT(rt, data.current_target);
        unsafe { std.heap.c_allocator.destroy(data); } // QuickJS GC finalizer
    }
}

@c fn qjs_idb_vce_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_idb_version_change_event_class_id)) {
        const data = unsafe { @as(*VersionChangeEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.target, mark_func);
        JS_MarkValue(rt, data.current_target, mark_func);
    }
}

@c fn qjs_idb_vce_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'IDBVersionChangeEvent': Please use the 'new' operator.");
    }
    if (!webidlRequireArgc(ctx, argc, 1, "IDBVersionChangeEvent", "constructor")) return jsException();
    const type_slice = jsValToSlice(ctx, unsafe { argv[0] }) ?? return jsException();
    const alloc = std.heap.c_allocator;
    const type_copy = dupSlice(alloc, type_slice) ?? return jsException();
    unsafe { JS_FreeCString(ctx, @ptrCast(type_slice.ptr)); }

    let old_v: u64 = 0;
    let new_v: u64 = 0;
    let has_new = false;
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] }) && !jsIsNull(unsafe { argv[1] })) {
        const init_obj = unsafe { argv[1] };
        const ov = unsafe { JS_GetPropertyStr(ctx, init_obj, "oldVersion") };
        if (!jsIsUndefined(ov)) {
            let f: f64 = 0.0;
            * = JS_ToFloat64(ctx, &f, ov);
            if (f >= 0.0) old_v = @intFromFloat(f);
        }
        JS_FreeValue(ctx, ov);
        const nv = unsafe { JS_GetPropertyStr(ctx, init_obj, "newVersion") };
        if (!jsIsUndefined(nv) && !jsIsNull(nv)) {
            let f: f64 = 0.0;
            * = JS_ToFloat64(ctx, &f, nv);
            if (f >= 0.0) {
                new_v = @intFromFloat(f);
                has_new = true;
            }
        }
        JS_FreeValue(ctx, nv);
    }

    // QuickJS opaque state freed by qjs_idb_vce_finalizer
    let data = unsafe { alloc.create(VersionChangeEventData) } catch {
        if (type_copy.len > 0) unsafe { alloc.free(type_copy); }
        return jsException();
    };
    data.* = VersionChangeEventData {
        event_type: type_copy,
        old_version: old_v,
        new_version: new_v,
        has_new_version: has_new,
        target: jsNull(),
        current_target: jsNull(),
    };
    const obj = JS_NewObjectClass(ctx, g_idb_version_change_event_class_id);
    if (jsIsException(obj)) {
        if (type_copy.len > 0) unsafe { alloc.free(type_copy); }
        unsafe { alloc.destroy(data); }
        return jsException();
    }
    unsafe { * = JS_SetOpaque(obj, @ptrCast(data)); }
    return obj;
}

@c fn qjs_idb_vce_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_version_change_event_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*VersionChangeEventData, @ptrCast(ptr.?)) };
    return makeJsString(ctx, data.event_type);
}

@c fn qjs_idb_vce_get_old_version(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_version_change_event_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*VersionChangeEventData, @ptrCast(ptr.?)) };
    return jsFloat(@floatFromInt(data.old_version));
}

@c fn qjs_idb_vce_get_new_version(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_version_change_event_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*VersionChangeEventData, @ptrCast(ptr.?)) };
    if (!data.has_new_version) return jsNull();
    return jsFloat(@floatFromInt(data.new_version));
}

@c fn qjs_idb_vce_get_target(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_version_change_event_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*VersionChangeEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.target);
}

@c fn qjs_idb_vce_get_current_target(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_version_change_event_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*VersionChangeEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.current_target);
}

fn createVersionChangeEvent(ctx: *JSContext, ev_type: []const u8, old_v: u64, new_v: u64, has_new: bool, target: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    const type_copy = dupSlice(alloc, ev_type) ?? return jsException();
    // QuickJS opaque state freed by qjs_idb_vce_finalizer
    let data = unsafe { alloc.create(VersionChangeEventData) } catch {
        if (type_copy.len > 0) unsafe { alloc.free(type_copy); }
        return jsException();
    };
    data.* = VersionChangeEventData {
        event_type: type_copy,
        old_version: old_v,
        new_version: new_v,
        has_new_version: has_new,
        target: JS_DupValue(ctx, target),
        current_target: JS_DupValue(ctx, target),
    };
    const obj = JS_NewObjectClass(ctx, g_idb_version_change_event_class_id);
    if (jsIsException(obj)) {
        if (type_copy.len > 0) unsafe { alloc.free(type_copy); }
        JS_FreeValue(ctx, data.target);
        JS_FreeValue(ctx, data.current_target);
        unsafe { alloc.destroy(data); }
        return jsException();
    }
    unsafe { * = JS_SetOpaque(obj, @ptrCast(data)); }
    return obj;
}

// ---------------------------------------------------------------------------
// IDBRequest & IDBOpenDBRequest
// ---------------------------------------------------------------------------

@c fn qjs_idb_request_finalizer(rt: *JSRuntime, val: JSValue) {
    let ptr = JS_GetOpaque(val, g_idb_request_class_id);
    if (ptr == null) {
        ptr = JS_GetOpaque(val, g_idb_open_db_request_class_id);
    }
    if (p := ptr) {
        const data = unsafe { @as(*RequestData, @ptrCast(p)) };
        JS_FreeValueRT(rt, data.result);
        JS_FreeValueRT(rt, data.error_val);
        JS_FreeValueRT(rt, data.source);
        JS_FreeValueRT(rt, data.transaction);
        JS_FreeValueRT(rt, data.listeners);
        unsafe { std.heap.c_allocator.destroy(data); } // QuickJS GC finalizer
    }
}

@c fn qjs_idb_request_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    let ptr = JS_GetOpaque(val, g_idb_request_class_id);
    if (ptr == null) {
        ptr = JS_GetOpaque(val, g_idb_open_db_request_class_id);
    }
    if (p := ptr) {
        const data = unsafe { @as(*RequestData, @ptrCast(p)) };
        JS_MarkValue(rt, data.result, mark_func);
        JS_MarkValue(rt, data.error_val, mark_func);
        JS_MarkValue(rt, data.source, mark_func);
        JS_MarkValue(rt, data.transaction, mark_func);
        JS_MarkValue(rt, data.listeners, mark_func);
    }
}

@c fn qjs_idb_request_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn getRequestData(ctx: *JSContext, val: JSValue): (*RequestData)? {
    if (val.tag != JS_TAG_OBJECT) {
        * = webidlThrowTypeError(ctx, "Illegal invocation");
        return null;
    }
    if (ptr := JS_GetOpaque(val, g_idb_request_class_id)) {
        return unsafe { @as(*RequestData, @ptrCast(ptr)) };
    }
    if (ptr := JS_GetOpaque(val, g_idb_open_db_request_class_id)) {
        return unsafe { @as(*RequestData, @ptrCast(ptr)) };
    }
    * = webidlThrowTypeError(ctx, "Illegal invocation");
    return null;
}

fn createRequestObject(ctx: *JSContext, is_open_req: bool, source: JSValue, tx_js: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    // QuickJS opaque state freed by qjs_idb_request_finalizer
    let data = unsafe { alloc.create(RequestData) } catch return jsException();
    data.* = RequestData {
        ready_state: 0,
        result: jsUndefined(),
        error_val: jsNull(),
        source: JS_DupValue(ctx, source),
        transaction: JS_DupValue(ctx, tx_js),
        listeners: JS_NewObject(ctx),
    };
    const cid = if (is_open_req) g_idb_open_db_request_class_id else g_idb_request_class_id;
    const obj = JS_NewObjectClass(ctx, cid);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, data.source);
        JS_FreeValue(ctx, data.transaction);
        JS_FreeValue(ctx, data.listeners);
        unsafe { alloc.destroy(data); }
        return jsException();
    }
    unsafe { * = JS_SetOpaque(obj, @ptrCast(data)); }
    * = unsafe { JS_DefinePropertyValueStr(ctx, obj, "onsuccess", jsNull(), JS_PROP_C_W_E) };
    * = unsafe { JS_DefinePropertyValueStr(ctx, obj, "onerror", jsNull(), JS_PROP_C_W_E) };
    if (is_open_req) {
        * = unsafe { JS_DefinePropertyValueStr(ctx, obj, "onupgradeneeded", jsNull(), JS_PROP_C_W_E) };
        * = unsafe { JS_DefinePropertyValueStr(ctx, obj, "onblocked", jsNull(), JS_PROP_C_W_E) };
    }
    return obj;
}

@c fn qjs_idb_request_get_result(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const data = getRequestData(ctx, this_val) ?? return jsException();
    if (data.ready_state == 0) {
        return webidlThrowDOMException(ctx, "The request has not finished.", "InvalidStateError");
    }
    return JS_DupValue(ctx, data.result);
}

@c fn qjs_idb_request_get_error(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const data = getRequestData(ctx, this_val) ?? return jsException();
    if (data.ready_state == 0) {
        return webidlThrowDOMException(ctx, "The request has not finished.", "InvalidStateError");
    }
    return JS_DupValue(ctx, data.error_val);
}

@c fn qjs_idb_request_get_source(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const data = getRequestData(ctx, this_val) ?? return jsException();
    return JS_DupValue(ctx, data.source);
}

@c fn qjs_idb_request_get_transaction(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const data = getRequestData(ctx, this_val) ?? return jsException();
    return JS_DupValue(ctx, data.transaction);
}

@c fn qjs_idb_request_get_ready_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const data = getRequestData(ctx, this_val) ?? return jsException();
    if (data.ready_state == 0) return makeJsString(ctx, "pending");
    return makeJsString(ctx, "done");
}

@c fn qjs_idb_request_add_listener(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const data = getRequestData(ctx, this_val) ?? return jsException();
    if (argc < 2) return jsUndefined();
    const s = jsValToSlice(ctx, unsafe { argv[0] }) ?? return jsException();
    addEventListenerToObj(ctx, data.listeners, s, unsafe { argv[1] });
    unsafe { JS_FreeCString(ctx, @ptrCast(s.ptr)); }
    return jsUndefined();
}

@c fn qjs_idb_request_remove_listener(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const data = getRequestData(ctx, this_val) ?? return jsException();
    if (argc < 2) return jsUndefined();
    const s = jsValToSlice(ctx, unsafe { argv[0] }) ?? return jsException();
    removeEventListenerFromObj(ctx, data.listeners, s, unsafe { argv[1] });
    unsafe { JS_FreeCString(ctx, @ptrCast(s.ptr)); }
    return jsUndefined();
}

@c fn qjs_idb_request_dispatch_event(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const data = getRequestData(ctx, this_val) ?? return jsException();
    if (argc < 1) return jsBool(false);
    dispatchEventOnObj(ctx, this_val, data.listeners, unsafe { argv[0] });
    return jsBool(true);
}

// Microtask job for completing a standard IDBRequest: argv = [req_obj, is_error_bool, payload]
@c fn qjs_idb_request_finish_job(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 3) return jsUndefined();
    const req_obj = unsafe { argv[0] };
    const is_err = JS_ToBool(ctx, unsafe { argv[1] }) > 0;
    const payload = unsafe { argv[2] };

    const data = getRequestData(ctx, req_obj) ?? return jsUndefined();
    data.ready_state = 1;
    if (is_err) {
        JS_FreeValue(ctx, data.error_val);
        data.error_val = JS_DupValue(ctx, payload);
        const ev = createIdbEvent(ctx, "error", req_obj);
        dispatchEventOnObj(ctx, req_obj, data.listeners, ev);
        JS_FreeValue(ctx, ev);
    } else {
        JS_FreeValue(ctx, data.result);
        data.result = JS_DupValue(ctx, payload);
        const ev = createIdbEvent(ctx, "success", req_obj);
        dispatchEventOnObj(ctx, req_obj, data.listeners, ev);
        JS_FreeValue(ctx, ev);
    }

    // Decrement pending count on transaction if present
    if (data.transaction.tag == JS_TAG_OBJECT) {
        if (tx_ptr := JS_GetOpaque(data.transaction, g_idb_transaction_class_id)) {
            const tx_data = unsafe { @as(*TransactionData, @ptrCast(tx_ptr)) };
            tx_data.pending_count -= 1;
            if (tx_data.pending_count <= 0 && !tx_data.finished) {
                let job_args: [1]JSValue = [data.transaction];
                * = unsafe { JS_EnqueueJob(ctx, qjs_idb_tx_autocommit_job, 1, @ptrCast(&job_args)) };
            }
        }
    }
    return jsUndefined();
}

fn scheduleRequestSuccess(ctx: *JSContext, req_obj: JSValue, tx_data: (*TransactionData)?, result_val: JSValue) {
    if (td := tx_data) {
        td.pending_count += 1;
    }
    let job_args: [3]JSValue = [req_obj, jsBool(false), result_val];
    * = unsafe { JS_EnqueueJob(ctx, qjs_idb_request_finish_job, 3, @ptrCast(&job_args)) };
    JS_FreeValue(ctx, result_val);
}

fn scheduleRequestError(ctx: *JSContext, req_obj: JSValue, tx_data: (*TransactionData)?, err_name: []const u8, msg: []const u8) {
    if (td := tx_data) {
        td.pending_count += 1;
    }
    const err_obj = createDomExceptionVal(ctx, msg, err_name);
    let job_args: [3]JSValue = [req_obj, jsBool(true), err_obj];
    * = unsafe { JS_EnqueueJob(ctx, qjs_idb_request_finish_job, 3, @ptrCast(&job_args)) };
    JS_FreeValue(ctx, err_obj);
}

// ---------------------------------------------------------------------------
// IDBTransaction
// ---------------------------------------------------------------------------

fn decUpgradeTxCount(data: *TransactionData) {
    if (data.owns_sqlite_tx && data.tx.mode == IDBTransactionMode.VersionChange && data.db_entry.active_upgrade_tx_count > 0) {
        data.db_entry.active_upgrade_tx_count -= 1;
    }
}

@c fn qjs_idb_tx_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_idb_transaction_class_id)) {
        const data = unsafe { @as(*TransactionData, @ptrCast(ptr)) };
        if (data.owns_sqlite_tx && !data.finished && !data.aborted) {
            decUpgradeTxCount(data);
            * = data.tx.commit() catch {};
        }
        const alloc = std.heap.c_allocator;
        if (data.mode_str.len > 0) unsafe { alloc.free(data.mode_str); }
        freeStringList(alloc, data.store_names);
        JS_FreeValueRT(rt, data.db_js);
        JS_FreeValueRT(rt, data.error_val);
        JS_FreeValueRT(rt, data.listeners);
        unsafe { alloc.destroy(data); } // QuickJS GC finalizer
    }
}

@c fn qjs_idb_tx_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_idb_transaction_class_id)) {
        const data = unsafe { @as(*TransactionData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.db_js, mark_func);
        JS_MarkValue(rt, data.error_val, mark_func);
        JS_MarkValue(rt, data.listeners, mark_func);
    }
}

@c fn qjs_idb_tx_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_idb_tx_autocommit_job(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsUndefined();
    const tx_obj = unsafe { argv[0] };
    const ptr = JS_GetOpaque(tx_obj, g_idb_transaction_class_id) ?? return jsUndefined();
    const data = unsafe { @as(*TransactionData, @ptrCast(ptr)) };
    if (data.finished || data.aborted || data.pending_count > 0) return jsUndefined();

    data.finished = true;
    decUpgradeTxCount(data);
    if (data.owns_sqlite_tx) {
        data.tx.commit() catch |e| {
            JS_FreeValue(ctx, data.error_val);
            data.error_val = createDomExceptionVal(ctx, "Transaction commit failed", idbErrorToName(e));
            const ev = createIdbEvent(ctx, "error", tx_obj);
            dispatchEventOnObj(ctx, tx_obj, data.listeners, ev);
            JS_FreeValue(ctx, ev);
            return jsUndefined();
        };
    }
    const ev = createIdbEvent(ctx, "complete", tx_obj);
    dispatchEventOnObj(ctx, tx_obj, data.listeners, ev);
    JS_FreeValue(ctx, ev);
    return jsUndefined();
}

fn txHasStoreScope(data: *const TransactionData, store_name: []const u8): bool {
    if (data.tx.mode == IDBTransactionMode.VersionChange) return true;
    let i: usize = 0;
    while (i < data.store_names.len) : (i += 1) {
        if (std.mem.eql(u8, data.store_names[i], store_name)) return true;
    }
    return false;
}

@c fn qjs_idb_tx_object_store(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_transaction_class_id);
    if (ptr == null) return jsException();
    const tx_data = unsafe { @as(*TransactionData, @ptrCast(ptr.?)) };
    if (!webidlRequireArgc(ctx, argc, 1, "IDBTransaction", "objectStore")) return jsException();

    if (tx_data.finished || tx_data.aborted) {
        return webidlThrowDOMException(ctx, "The transaction has finished.", "InvalidStateError");
    }

    const s_slice = jsValToSlice(ctx, unsafe { argv[0] }) ?? return jsException();
    defer unsafe { JS_FreeCString(ctx, @ptrCast(s_slice.ptr)); }

    if (!txHasStoreScope(tx_data, s_slice)) {
        return webidlThrowDOMException(ctx, "Object store not found in transaction scope.", "NotFoundError");
    }

    const store = tx_data.tx.objectStore(s_slice) catch |e| {
        return throwIdbError(ctx, e, "Failed to open object store.");
    };
    return wrapObjectStore(ctx, store, s_slice, this_val, tx_data);
}

@c fn qjs_idb_tx_abort(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_transaction_class_id);
    if (ptr == null) return jsException();
    const tx_data = unsafe { @as(*TransactionData, @ptrCast(ptr.?)) };
    if (tx_data.finished || tx_data.aborted) {
        return webidlThrowDOMException(ctx, "The transaction has already finished.", "InvalidStateError");
    }
    tx_data.aborted = true;
    tx_data.finished = true;
    decUpgradeTxCount(tx_data);
    if (tx_data.owns_sqlite_tx) {
        * = tx_data.tx.abort() catch {};
    }
    const ev = createIdbEvent(ctx, "abort", this_val);
    dispatchEventOnObj(ctx, this_val, tx_data.listeners, ev);
    JS_FreeValue(ctx, ev);
    return jsUndefined();
}

@c fn qjs_idb_tx_commit(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_transaction_class_id);
    if (ptr == null) return jsException();
    const tx_data = unsafe { @as(*TransactionData, @ptrCast(ptr.?)) };
    if (tx_data.finished || tx_data.aborted) return jsUndefined();
    tx_data.finished = true;
    decUpgradeTxCount(tx_data);
    if (tx_data.owns_sqlite_tx) {
        tx_data.tx.commit() catch |e| {
            return throwIdbError(ctx, e, "Failed to commit transaction.");
        };
    }
    const ev = createIdbEvent(ctx, "complete", this_val);
    dispatchEventOnObj(ctx, this_val, tx_data.listeners, ev);
    JS_FreeValue(ctx, ev);
    return jsUndefined();
}

@c fn qjs_idb_tx_get_db(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_transaction_class_id);
    if (ptr == null) return jsException();
    const tx_data = unsafe { @as(*TransactionData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, tx_data.db_js);
}

@c fn qjs_idb_tx_get_mode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_transaction_class_id);
    if (ptr == null) return jsException();
    const tx_data = unsafe { @as(*TransactionData, @ptrCast(ptr.?)) };
    return makeJsString(ctx, tx_data.mode_str);
}

@c fn qjs_idb_tx_get_error(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_transaction_class_id);
    if (ptr == null) return jsException();
    const tx_data = unsafe { @as(*TransactionData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, tx_data.error_val);
}

@c fn qjs_idb_tx_get_store_names(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_transaction_class_id);
    if (ptr == null) return jsException();
    const tx_data = unsafe { @as(*TransactionData, @ptrCast(ptr.?)) };
    return makeDomStringList(ctx, tx_data.store_names);
}

@c fn qjs_idb_tx_add_listener(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_transaction_class_id);
    if (ptr == null) return jsException();
    const tx_data = unsafe { @as(*TransactionData, @ptrCast(ptr.?)) };
    if (argc < 2) return jsUndefined();
    const s = jsValToSlice(ctx, unsafe { argv[0] }) ?? return jsException();
    addEventListenerToObj(ctx, tx_data.listeners, s, unsafe { argv[1] });
    unsafe { JS_FreeCString(ctx, @ptrCast(s.ptr)); }
    return jsUndefined();
}

@c fn qjs_idb_tx_remove_listener(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_transaction_class_id);
    if (ptr == null) return jsException();
    const tx_data = unsafe { @as(*TransactionData, @ptrCast(ptr.?)) };
    if (argc < 2) return jsUndefined();
    const s = jsValToSlice(ctx, unsafe { argv[0] }) ?? return jsException();
    removeEventListenerFromObj(ctx, tx_data.listeners, s, unsafe { argv[1] });
    unsafe { JS_FreeCString(ctx, @ptrCast(s.ptr)); }
    return jsUndefined();
}

@c fn qjs_idb_tx_dispatch_event(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_transaction_class_id);
    if (ptr == null) return jsException();
    const tx_data = unsafe { @as(*TransactionData, @ptrCast(ptr.?)) };
    if (argc < 1) return jsBool(false);
    dispatchEventOnObj(ctx, this_val, tx_data.listeners, unsafe { argv[0] });
    return jsBool(true);
}

// ---------------------------------------------------------------------------
// IDBObjectStore
// ---------------------------------------------------------------------------

@c fn qjs_idb_store_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_idb_object_store_class_id)) {
        const data = unsafe { @as(*ObjectStoreData, @ptrCast(ptr)) };
        if (data.name.len > 0) unsafe { std.heap.c_allocator.free(data.name); }
        JS_FreeValueRT(rt, data.tx_js);
        JS_FreeValueRT(rt, data.key_path_val);
        unsafe { std.heap.c_allocator.destroy(data); } // QuickJS GC finalizer
    }
}

@c fn qjs_idb_store_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_idb_object_store_class_id)) {
        const data = unsafe { @as(*ObjectStoreData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.tx_js, mark_func);
        JS_MarkValue(rt, data.key_path_val, mark_func);
    }
}

@c fn qjs_idb_store_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn wrapObjectStore(
    ctx: *JSContext,
    store: IDBObjectStore,
    name: []const u8,
    tx_js: JSValue,
    tx_data: *TransactionData,
): JSValue {
    const alloc = std.heap.c_allocator;
    const name_copy = dupSlice(alloc, name) ?? return jsException();
    let kp_val = jsNull();
    if (kp := store.keyPath()) {
        kp_val = makeJsString(ctx, kp);
    }
    // QuickJS opaque state freed by qjs_idb_store_finalizer
    let data = unsafe { alloc.create(ObjectStoreData) } catch {
        if (name_copy.len > 0) unsafe { alloc.free(name_copy); }
        JS_FreeValue(ctx, kp_val);
        return jsException();
    };
    data.* = ObjectStoreData {
        store: store,
        name: name_copy,
        tx_js: JS_DupValue(ctx, tx_js),
        tx_data: tx_data,
        auto_increment: store.auto_increment,
        key_path_val: kp_val,
    };
    const obj = JS_NewObjectClass(ctx, g_idb_object_store_class_id);
    if (jsIsException(obj)) {
        if (name_copy.len > 0) unsafe { alloc.free(name_copy); }
        JS_FreeValue(ctx, data.tx_js);
        JS_FreeValue(ctx, data.key_path_val);
        unsafe { alloc.destroy(data); }
        return jsException();
    }
    unsafe { * = JS_SetOpaque(obj, @ptrCast(data)); }
    return obj;
}

fn storeWriteImpl(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, is_add: bool): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_object_store_class_id);
    if (ptr == null) return jsException();
    const sdata = unsafe { @as(*ObjectStoreData, @ptrCast(ptr.?)) };
    const method_name: []const u8 = if (is_add) "add" else "put";
    if (!webidlRequireArgc(ctx, argc, 1, "IDBObjectStore", method_name)) return jsException();

    if (sdata.tx_data.finished || sdata.tx_data.aborted) {
        return webidlThrowDOMException(ctx, "The transaction is not active.", "TransactionInactiveError");
    }
    if (sdata.store.readonly) {
        return webidlThrowDOMException(ctx, "The transaction is read-only.", "ReadOnlyError");
    }

    const alloc = std.heap.c_allocator;
    const req = createRequestObject(ctx, false, this_val, sdata.tx_js);
    if (jsIsException(req)) return jsException();

    const json_bytes = stringifyJsValue(ctx, alloc, unsafe { argv[0] }) catch |e| {
        if (e == IDBError.DataCloneError) {
            JS_FreeValue(ctx, req);
            return webidlThrowDOMException(ctx, "Value could not be cloned.", "DataCloneError");
        }
        scheduleRequestError(ctx, req, sdata.tx_data, idbErrorToName(e), "Value could not be cloned.");
        return req;
    };
    defer unsafe { alloc.free(json_bytes); } // Owned slice returned by stringifyJsValue/dupSlice

    let key_opt: IDBKey? = null;
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] })) {
        key_opt = jsToIdbKey(ctx, alloc, unsafe { argv[1] }) catch |e| {
            scheduleRequestError(ctx, req, sdata.tx_data, idbErrorToName(e), "The key is not valid.");
            return req;
        };
    }
    defer {
        if (k := key_opt) {
            let mk = k;
            mk.deinit(alloc);
        }
    }

    let res_key = if (is_add)
        (sdata.store.add(alloc, key_opt, json_bytes) catch |e| {
            scheduleRequestError(ctx, req, sdata.tx_data, idbErrorToName(e), "Failed to add record.");
            return req;
        })
    else
        (sdata.store.put(alloc, key_opt, json_bytes) catch |e| {
            scheduleRequestError(ctx, req, sdata.tx_data, idbErrorToName(e), "Failed to put record.");
            return req;
        });
    defer res_key.deinit(alloc);

    const js_key = idbKeyToJs(ctx, res_key);
    scheduleRequestSuccess(ctx, req, sdata.tx_data, js_key);
    return req;
}

@c fn qjs_idb_store_put(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return storeWriteImpl(ctx, this_val, argc, argv, false);
}

@c fn qjs_idb_store_add(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return storeWriteImpl(ctx, this_val, argc, argv, true);
}

@c fn qjs_idb_store_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_object_store_class_id);
    if (ptr == null) return jsException();
    const sdata = unsafe { @as(*ObjectStoreData, @ptrCast(ptr.?)) };
    if (!webidlRequireArgc(ctx, argc, 1, "IDBObjectStore", "get")) return jsException();
    if (sdata.tx_data.finished || sdata.tx_data.aborted) {
        return webidlThrowDOMException(ctx, "The transaction is not active.", "TransactionInactiveError");
    }

    const alloc = std.heap.c_allocator;
    const req = createRequestObject(ctx, false, this_val, sdata.tx_js);
    if (jsIsException(req)) return jsException();

    let range_opt = jsToIdbKeyRange(ctx, alloc, unsafe { argv[0] }) catch |e| {
        scheduleRequestError(ctx, req, sdata.tx_data, idbErrorToName(e), "Invalid key or range.");
        return req;
    };
    defer {
        if (r := range_opt) {
            let mr = r;
            freeKeyRange(alloc, &mr);
        }
    }

    const recs = sdata.store.queryRecords(alloc, range_opt, IDBCursorDirection.Next, 1) catch |e| {
        scheduleRequestError(ctx, req, sdata.tx_data, idbErrorToName(e), "Failed to get record.");
        return req;
    };
    defer freeRecords(alloc, recs);

    if (recs.len == 0) {
        scheduleRequestSuccess(ctx, req, sdata.tx_data, jsUndefined());
    } else {
        scheduleRequestSuccess(ctx, req, sdata.tx_data, parseJsValue(ctx, recs[0].value));
    }
    return req;
}

@c fn qjs_idb_store_get_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_object_store_class_id);
    if (ptr == null) return jsException();
    const sdata = unsafe { @as(*ObjectStoreData, @ptrCast(ptr.?)) };
    if (!webidlRequireArgc(ctx, argc, 1, "IDBObjectStore", "getKey")) return jsException();
    if (sdata.tx_data.finished || sdata.tx_data.aborted) {
        return webidlThrowDOMException(ctx, "The transaction is not active.", "TransactionInactiveError");
    }

    const alloc = std.heap.c_allocator;
    const req = createRequestObject(ctx, false, this_val, sdata.tx_js);
    if (jsIsException(req)) return jsException();

    let range_opt = jsToIdbKeyRange(ctx, alloc, unsafe { argv[0] }) catch |e| {
        scheduleRequestError(ctx, req, sdata.tx_data, idbErrorToName(e), "Invalid key or range.");
        return req;
    };
    defer {
        if (r := range_opt) {
            let mr = r;
            freeKeyRange(alloc, &mr);
        }
    }

    const recs = sdata.store.queryRecords(alloc, range_opt, IDBCursorDirection.Next, 1) catch |e| {
        scheduleRequestError(ctx, req, sdata.tx_data, idbErrorToName(e), "Failed to get key.");
        return req;
    };
    defer freeRecords(alloc, recs);

    if (recs.len == 0) {
        scheduleRequestSuccess(ctx, req, sdata.tx_data, jsUndefined());
    } else {
        scheduleRequestSuccess(ctx, req, sdata.tx_data, idbKeyToJs(ctx, recs[0].primary_key));
    }
    return req;
}

fn storeGetAllImpl(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, keys_only: bool): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_object_store_class_id);
    if (ptr == null) return jsException();
    const sdata = unsafe { @as(*ObjectStoreData, @ptrCast(ptr.?)) };
    if (sdata.tx_data.finished || sdata.tx_data.aborted) {
        return webidlThrowDOMException(ctx, "The transaction is not active.", "TransactionInactiveError");
    }

    const alloc = std.heap.c_allocator;
    const req = createRequestObject(ctx, false, this_val, sdata.tx_js);
    if (jsIsException(req)) return jsException();

    let range_opt: IDBKeyRange? = null;
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] }) && !jsIsNull(unsafe { argv[0] })) {
        range_opt = jsToIdbKeyRange(ctx, alloc, unsafe { argv[0] }) catch |e| {
            scheduleRequestError(ctx, req, sdata.tx_data, idbErrorToName(e), "Invalid key range.");
            return req;
        };
    }
    defer {
        if (r := range_opt) {
            let mr = r;
            freeKeyRange(alloc, &mr);
        }
    }

    let limit: usize = 0;
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] })) {
        let cnt_i: i32 = 0;
        if (JS_ToInt32(ctx, &cnt_i, unsafe { argv[1] }) >= 0 && cnt_i > 0) {
            limit = @intCast(cnt_i);
        }
    }

    const recs = sdata.store.queryRecords(alloc, range_opt, IDBCursorDirection.Next, limit) catch |e| {
        scheduleRequestError(ctx, req, sdata.tx_data, idbErrorToName(e), "Failed to query records.");
        return req;
    };
    defer freeRecords(alloc, recs);

    const arr = JS_NewArray(ctx);
    let i: usize = 0;
    while (i < recs.len) : (i += 1) {
        const item = if (keys_only) idbKeyToJs(ctx, recs[i].primary_key) else parseJsValue(ctx, recs[i].value);
        * = JS_SetPropertyUint32(ctx, arr, @intCast(i), item);
    }
    scheduleRequestSuccess(ctx, req, sdata.tx_data, arr);
    return req;
}

@c fn qjs_idb_store_get_all(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return storeGetAllImpl(ctx, this_val, argc, argv, false);
}

@c fn qjs_idb_store_get_all_keys(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return storeGetAllImpl(ctx, this_val, argc, argv, true);
}

@c fn qjs_idb_store_delete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_object_store_class_id);
    if (ptr == null) return jsException();
    const sdata = unsafe { @as(*ObjectStoreData, @ptrCast(ptr.?)) };
    if (!webidlRequireArgc(ctx, argc, 1, "IDBObjectStore", "delete")) return jsException();
    if (sdata.tx_data.finished || sdata.tx_data.aborted) {
        return webidlThrowDOMException(ctx, "The transaction is not active.", "TransactionInactiveError");
    }
    if (sdata.store.readonly) {
        return webidlThrowDOMException(ctx, "The transaction is read-only.", "ReadOnlyError");
    }

    const alloc = std.heap.c_allocator;
    const req = createRequestObject(ctx, false, this_val, sdata.tx_js);
    if (jsIsException(req)) return jsException();

    let range_opt = jsToIdbKeyRange(ctx, alloc, unsafe { argv[0] }) catch |e| {
        scheduleRequestError(ctx, req, sdata.tx_data, idbErrorToName(e), "Invalid key or range.");
        return req;
    };
    defer {
        if (r := range_opt) {
            let mr = r;
            freeKeyRange(alloc, &mr);
        }
    }

    if (range_opt != null) {
        const recs = sdata.store.queryRecords(alloc, range_opt, IDBCursorDirection.Next, 0) catch |e| {
            scheduleRequestError(ctx, req, sdata.tx_data, idbErrorToName(e), "Failed to delete records.");
            return req;
        };
        defer freeRecords(alloc, recs);
        let i: usize = 0;
        while (i < recs.len) : (i += 1) {
            sdata.store.delete(alloc, recs[i].key) catch |e| {
                scheduleRequestError(ctx, req, sdata.tx_data, idbErrorToName(e), "Failed to delete record.");
                return req;
            };
        }
    }
    scheduleRequestSuccess(ctx, req, sdata.tx_data, jsUndefined());
    return req;
}

@c fn qjs_idb_store_clear(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_object_store_class_id);
    if (ptr == null) return jsException();
    const sdata = unsafe { @as(*ObjectStoreData, @ptrCast(ptr.?)) };
    if (sdata.tx_data.finished || sdata.tx_data.aborted) {
        return webidlThrowDOMException(ctx, "The transaction is not active.", "TransactionInactiveError");
    }
    if (sdata.store.readonly) {
        return webidlThrowDOMException(ctx, "The transaction is read-only.", "ReadOnlyError");
    }
    const req = createRequestObject(ctx, false, this_val, sdata.tx_js);
    if (jsIsException(req)) return jsException();
    sdata.store.clear() catch |e| {
        scheduleRequestError(ctx, req, sdata.tx_data, idbErrorToName(e), "Failed to clear store.");
        return req;
    };
    scheduleRequestSuccess(ctx, req, sdata.tx_data, jsUndefined());
    return req;
}

@c fn qjs_idb_store_count(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_object_store_class_id);
    if (ptr == null) return jsException();
    const sdata = unsafe { @as(*ObjectStoreData, @ptrCast(ptr.?)) };
    if (sdata.tx_data.finished || sdata.tx_data.aborted) {
        return webidlThrowDOMException(ctx, "The transaction is not active.", "TransactionInactiveError");
    }

    const alloc = std.heap.c_allocator;
    const req = createRequestObject(ctx, false, this_val, sdata.tx_js);
    if (jsIsException(req)) return jsException();

    let range_opt: IDBKeyRange? = null;
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] }) && !jsIsNull(unsafe { argv[0] })) {
        range_opt = jsToIdbKeyRange(ctx, alloc, unsafe { argv[0] }) catch |e| {
            scheduleRequestError(ctx, req, sdata.tx_data, idbErrorToName(e), "Invalid key range.");
            return req;
        };
    }
    defer {
        if (r := range_opt) {
            let mr = r;
            freeKeyRange(alloc, &mr);
        }
    }

    const cnt = sdata.store.count(alloc, range_opt) catch |e| {
        scheduleRequestError(ctx, req, sdata.tx_data, idbErrorToName(e), "Failed to count records.");
        return req;
    };
    scheduleRequestSuccess(ctx, req, sdata.tx_data, jsFloat(@floatFromInt(cnt)));
    return req;
}

@c fn qjs_idb_store_create_index(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_object_store_class_id);
    if (ptr == null) return jsException();
    const sdata = unsafe { @as(*ObjectStoreData, @ptrCast(ptr.?)) };
    if (!webidlRequireArgc(ctx, argc, 2, "IDBObjectStore", "createIndex")) return jsException();

    if (sdata.tx_data.tx.mode != IDBTransactionMode.VersionChange) {
        return webidlThrowDOMException(ctx, "createIndex is only allowed during a versionchange transaction.", "InvalidStateError");
    }

    const idx_name = jsValToSlice(ctx, unsafe { argv[0] }) ?? return jsException();
    defer unsafe { JS_FreeCString(ctx, @ptrCast(idx_name.ptr)); }

    let unique = false;
    let multi_entry = false;
    if (argc >= 3 && !jsIsUndefined(unsafe { argv[2] }) && !jsIsNull(unsafe { argv[2] })) {
        const opts_val = unsafe { argv[2] };
        const u_val = unsafe { JS_GetPropertyStr(ctx, opts_val, "unique") };
        unique = JS_ToBool(ctx, u_val) > 0;
        JS_FreeValue(ctx, u_val);
        const m_val = unsafe { JS_GetPropertyStr(ctx, opts_val, "multiEntry") };
        multi_entry = JS_ToBool(ctx, m_val) > 0;
        JS_FreeValue(ctx, m_val);
    }

    const alloc = std.heap.c_allocator;
    const opts = IndexOptions { unique: unique, multi_entry: multi_entry };
    const kp_arg = unsafe { argv[1] };

    if (JS_IsArray(kp_arg)) {
        const len_val = unsafe { JS_GetPropertyStr(ctx, kp_arg, "length") };
        let len_i: i32 = 0;
        * = JS_ToInt32(ctx, &len_i, len_val);
        JS_FreeValue(ctx, len_val);
        const n: usize = if (len_i > 0) @intCast(len_i) else 0;
        let paths = ManagedVec<[]const u8>.init(alloc);
        paths.reserve(n) catch return jsException();
        let cstrs = ManagedVec<CStrPtr>.init(alloc);
        cstrs.reserve(n) catch return jsException();
        defer {
            let j: usize = 0;
            while (j < cstrs.items.len) : (j += 1) {
                if (cstrs.items[j] != null) JS_FreeCString(ctx, cstrs.items[j]);
            }
        }
        let i: usize = 0;
        while (i < n) : (i += 1) {
            const elem = JS_GetPropertyUint32(ctx, kp_arg, @intCast(i));
            let plen: usize = 0;
            const pptr = JS_ToCStringLen2(ctx, &plen, elem, 0);
            JS_FreeValue(ctx, elem);
            cstrs.push(pptr) catch return jsException();
            if (pptr == null) return jsException();
            paths.push(unsafe { pptr.?[0..plen] }) catch return jsException();
        }
        const idx = sdata.store.createIndexCompound(alloc, idx_name, paths.items, opts) catch |e| {
            return throwIdbError(ctx, e, "Failed to create compound index.");
        };
        return wrapIndex(ctx, idx, idx_name, this_val, sdata, kp_arg, unique, multi_entry);
    }

    const kp_slice = jsValToSlice(ctx, kp_arg) ?? return jsException();
    defer unsafe { JS_FreeCString(ctx, @ptrCast(kp_slice.ptr)); }
    const idx = sdata.store.createIndex(alloc, idx_name, kp_slice, opts) catch |e| {
        return throwIdbError(ctx, e, "Failed to create index.");
    };
    return wrapIndex(ctx, idx, idx_name, this_val, sdata, kp_arg, unique, multi_entry);
}

@c fn qjs_idb_store_delete_index(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_object_store_class_id);
    if (ptr == null) return jsException();
    const sdata = unsafe { @as(*ObjectStoreData, @ptrCast(ptr.?)) };
    if (!webidlRequireArgc(ctx, argc, 1, "IDBObjectStore", "deleteIndex")) return jsException();
    if (sdata.tx_data.tx.mode != IDBTransactionMode.VersionChange) {
        return webidlThrowDOMException(ctx, "deleteIndex is only allowed during a versionchange transaction.", "InvalidStateError");
    }
    const idx_name = jsValToSlice(ctx, unsafe { argv[0] }) ?? return jsException();
    defer unsafe { JS_FreeCString(ctx, @ptrCast(idx_name.ptr)); }
    sdata.store.deleteIndex(idx_name) catch |e| {
        return throwIdbError(ctx, e, "Failed to delete index.");
    };
    return jsUndefined();
}

@c fn qjs_idb_store_index(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_object_store_class_id);
    if (ptr == null) return jsException();
    const sdata = unsafe { @as(*ObjectStoreData, @ptrCast(ptr.?)) };
    if (!webidlRequireArgc(ctx, argc, 1, "IDBObjectStore", "index")) return jsException();
    const idx_name = jsValToSlice(ctx, unsafe { argv[0] }) ?? return jsException();
    defer unsafe { JS_FreeCString(ctx, @ptrCast(idx_name.ptr)); }

    const idx = sdata.store.index(idx_name) catch |e| {
        return throwIdbError(ctx, e, "Index not found.");
    };
    return wrapIndex(ctx, idx, idx_name, this_val, sdata, jsNull(), idx.is_unique, idx.multi_entry);
}

fn storeOpenCursorImpl(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, key_only: bool): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_object_store_class_id);
    if (ptr == null) return jsException();
    const sdata = unsafe { @as(*ObjectStoreData, @ptrCast(ptr.?)) };
    if (sdata.tx_data.finished || sdata.tx_data.aborted) {
        return webidlThrowDOMException(ctx, "The transaction is not active.", "TransactionInactiveError");
    }

    const alloc = std.heap.c_allocator;
    const req = createRequestObject(ctx, false, this_val, sdata.tx_js);
    if (jsIsException(req)) return jsException();

    let range_opt: IDBKeyRange? = null;
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] }) && !jsIsNull(unsafe { argv[0] })) {
        range_opt = jsToIdbKeyRange(ctx, alloc, unsafe { argv[0] }) catch |e| {
            scheduleRequestError(ctx, req, sdata.tx_data, idbErrorToName(e), "Invalid key range.");
            return req;
        };
    }
    defer {
        if (r := range_opt) {
            let mr = r;
            freeKeyRange(alloc, &mr);
        }
    }

    const dir = if (argc >= 2) (parseDirection(ctx, unsafe { argv[1] }) catch |e| {
        scheduleRequestError(ctx, req, sdata.tx_data, idbErrorToName(e), "Invalid cursor direction.");
        return req;
    }) else IDBCursorDirection.Next;

    let cur = sdata.store.openCursor(alloc, range_opt, dir) catch |e| {
        scheduleRequestError(ctx, req, sdata.tx_data, idbErrorToName(e), "Failed to open cursor.");
        return req;
    };

    if (!cur.hasValue()) {
        cur.deinit();
        scheduleRequestSuccess(ctx, req, sdata.tx_data, jsNull());
        return req;
    }

    const cur_js = wrapCursor(ctx, move cur, this_val, req, directionToStr(dir), key_only, sdata.tx_data);
    scheduleRequestSuccess(ctx, req, sdata.tx_data, cur_js);
    return req;
}

@c fn qjs_idb_store_open_cursor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return storeOpenCursorImpl(ctx, this_val, argc, argv, false);
}

@c fn qjs_idb_store_open_key_cursor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return storeOpenCursorImpl(ctx, this_val, argc, argv, true);
}

@c fn qjs_idb_store_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_object_store_class_id);
    if (ptr == null) return jsException();
    const sdata = unsafe { @as(*ObjectStoreData, @ptrCast(ptr.?)) };
    return makeJsString(ctx, sdata.name);
}

@c fn qjs_idb_store_get_key_path(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_object_store_class_id);
    if (ptr == null) return jsException();
    const sdata = unsafe { @as(*ObjectStoreData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, sdata.key_path_val);
}

@c fn qjs_idb_store_get_auto_increment(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_object_store_class_id);
    if (ptr == null) return jsException();
    const sdata = unsafe { @as(*ObjectStoreData, @ptrCast(ptr.?)) };
    return jsBool(sdata.auto_increment);
}

@c fn qjs_idb_store_get_transaction(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_object_store_class_id);
    if (ptr == null) return jsException();
    const sdata = unsafe { @as(*ObjectStoreData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, sdata.tx_js);
}

@c fn qjs_idb_store_get_index_names(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_object_store_class_id);
    if (ptr == null) return jsException();
    const sdata = unsafe { @as(*ObjectStoreData, @ptrCast(ptr.?)) };
    const alloc = std.heap.c_allocator;
    const names = sdata.store.indexNames(alloc) catch |e| {
        return throwIdbError(ctx, e, "Failed to read index names.");
    };
    defer freeStringList(alloc, names);
    return makeDomStringList(ctx, names);
}

// ---------------------------------------------------------------------------
// IDBIndex
// ---------------------------------------------------------------------------

@c fn qjs_idb_index_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_idb_index_class_id)) {
        const data = unsafe { @as(*IndexData, @ptrCast(ptr)) };
        if (data.name.len > 0) unsafe { std.heap.c_allocator.free(data.name); }
        JS_FreeValueRT(rt, data.store_js);
        JS_FreeValueRT(rt, data.key_path_val);
        unsafe { std.heap.c_allocator.destroy(data); } // QuickJS GC finalizer
    }
}

@c fn qjs_idb_index_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_idb_index_class_id)) {
        const data = unsafe { @as(*IndexData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.store_js, mark_func);
        JS_MarkValue(rt, data.key_path_val, mark_func);
    }
}

@c fn qjs_idb_index_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn wrapIndex(
    ctx: *JSContext,
    index: IDBIndex,
    name: []const u8,
    store_js: JSValue,
    store_data: *ObjectStoreData,
    key_path_val: JSValue,
    unique: bool,
    multi_entry: bool,
): JSValue {
    const alloc = std.heap.c_allocator;
    const name_copy = dupSlice(alloc, name) ?? return jsException();
    // QuickJS opaque state freed by qjs_idb_index_finalizer
    let data = unsafe { alloc.create(IndexData) } catch {
        if (name_copy.len > 0) unsafe { alloc.free(name_copy); }
        return jsException();
    };
    data.* = IndexData {
        index: index,
        name: name_copy,
        store_js: JS_DupValue(ctx, store_js),
        store_data: store_data,
        key_path_val: JS_DupValue(ctx, key_path_val),
        unique: unique,
        multi_entry: multi_entry,
    };
    const obj = JS_NewObjectClass(ctx, g_idb_index_class_id);
    if (jsIsException(obj)) {
        if (name_copy.len > 0) unsafe { alloc.free(name_copy); }
        JS_FreeValue(ctx, data.store_js);
        JS_FreeValue(ctx, data.key_path_val);
        unsafe { alloc.destroy(data); }
        return jsException();
    }
    unsafe { * = JS_SetOpaque(obj, @ptrCast(data)); }
    return obj;
}

@c fn qjs_idb_index_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_index_class_id);
    if (ptr == null) return jsException();
    const idata = unsafe { @as(*IndexData, @ptrCast(ptr.?)) };
    if (!webidlRequireArgc(ctx, argc, 1, "IDBIndex", "get")) return jsException();

    const alloc = std.heap.c_allocator;
    const tx_data = idata.store_data.tx_data;
    const req = createRequestObject(ctx, false, this_val, idata.store_data.tx_js);
    if (jsIsException(req)) return jsException();

    let range_opt = jsToIdbKeyRange(ctx, alloc, unsafe { argv[0] }) catch |e| {
        scheduleRequestError(ctx, req, tx_data, idbErrorToName(e), "Invalid key.");
        return req;
    };
    defer {
        if (r := range_opt) {
            let mr = r;
            freeKeyRange(alloc, &mr);
        }
    }

    const recs = idata.index.queryRecords(alloc, range_opt, IDBCursorDirection.Next, 1) catch |e| {
        scheduleRequestError(ctx, req, tx_data, idbErrorToName(e), "Failed to query index.");
        return req;
    };
    defer freeRecords(alloc, recs);

    if (recs.len == 0) {
        scheduleRequestSuccess(ctx, req, tx_data, jsUndefined());
    } else {
        scheduleRequestSuccess(ctx, req, tx_data, parseJsValue(ctx, recs[0].value));
    }
    return req;
}

@c fn qjs_idb_index_get_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_index_class_id);
    if (ptr == null) return jsException();
    const idata = unsafe { @as(*IndexData, @ptrCast(ptr.?)) };
    if (!webidlRequireArgc(ctx, argc, 1, "IDBIndex", "getKey")) return jsException();

    const alloc = std.heap.c_allocator;
    const tx_data = idata.store_data.tx_data;
    const req = createRequestObject(ctx, false, this_val, idata.store_data.tx_js);
    if (jsIsException(req)) return jsException();

    let range_opt = jsToIdbKeyRange(ctx, alloc, unsafe { argv[0] }) catch |e| {
        scheduleRequestError(ctx, req, tx_data, idbErrorToName(e), "Invalid key.");
        return req;
    };
    defer {
        if (r := range_opt) {
            let mr = r;
            freeKeyRange(alloc, &mr);
        }
    }

    const recs = idata.index.queryRecords(alloc, range_opt, IDBCursorDirection.Next, 1) catch |e| {
        scheduleRequestError(ctx, req, tx_data, idbErrorToName(e), "Failed to query index.");
        return req;
    };
    defer freeRecords(alloc, recs);

    if (recs.len == 0) {
        scheduleRequestSuccess(ctx, req, tx_data, jsUndefined());
    } else {
        scheduleRequestSuccess(ctx, req, tx_data, idbKeyToJs(ctx, recs[0].primary_key));
    }
    return req;
}

fn indexGetAllImpl(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, keys_only: bool): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_index_class_id);
    if (ptr == null) return jsException();
    const idata = unsafe { @as(*IndexData, @ptrCast(ptr.?)) };

    const alloc = std.heap.c_allocator;
    const tx_data = idata.store_data.tx_data;
    const req = createRequestObject(ctx, false, this_val, idata.store_data.tx_js);
    if (jsIsException(req)) return jsException();

    let range_opt: IDBKeyRange? = null;
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] }) && !jsIsNull(unsafe { argv[0] })) {
        range_opt = jsToIdbKeyRange(ctx, alloc, unsafe { argv[0] }) catch |e| {
            scheduleRequestError(ctx, req, tx_data, idbErrorToName(e), "Invalid key range.");
            return req;
        };
    }
    defer {
        if (r := range_opt) {
            let mr = r;
            freeKeyRange(alloc, &mr);
        }
    }

    let limit: usize = 0;
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] })) {
        let cnt_i: i32 = 0;
        if (JS_ToInt32(ctx, &cnt_i, unsafe { argv[1] }) >= 0 && cnt_i > 0) {
            limit = @intCast(cnt_i);
        }
    }

    const recs = idata.index.queryRecords(alloc, range_opt, IDBCursorDirection.Next, limit) catch |e| {
        scheduleRequestError(ctx, req, tx_data, idbErrorToName(e), "Failed to query index.");
        return req;
    };
    defer freeRecords(alloc, recs);

    const arr = JS_NewArray(ctx);
    let i: usize = 0;
    while (i < recs.len) : (i += 1) {
        const item = if (keys_only) idbKeyToJs(ctx, recs[i].primary_key) else parseJsValue(ctx, recs[i].value);
        * = JS_SetPropertyUint32(ctx, arr, @intCast(i), item);
    }
    scheduleRequestSuccess(ctx, req, tx_data, arr);
    return req;
}

@c fn qjs_idb_index_get_all(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return indexGetAllImpl(ctx, this_val, argc, argv, false);
}

@c fn qjs_idb_index_get_all_keys(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return indexGetAllImpl(ctx, this_val, argc, argv, true);
}

@c fn qjs_idb_index_count(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_index_class_id);
    if (ptr == null) return jsException();
    const idata = unsafe { @as(*IndexData, @ptrCast(ptr.?)) };

    const alloc = std.heap.c_allocator;
    const tx_data = idata.store_data.tx_data;
    const req = createRequestObject(ctx, false, this_val, idata.store_data.tx_js);
    if (jsIsException(req)) return jsException();

    let range_opt: IDBKeyRange? = null;
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] }) && !jsIsNull(unsafe { argv[0] })) {
        range_opt = jsToIdbKeyRange(ctx, alloc, unsafe { argv[0] }) catch |e| {
            scheduleRequestError(ctx, req, tx_data, idbErrorToName(e), "Invalid key range.");
            return req;
        };
    }
    defer {
        if (r := range_opt) {
            let mr = r;
            freeKeyRange(alloc, &mr);
        }
    }

    const cnt = idata.index.count(alloc, range_opt) catch |e| {
        scheduleRequestError(ctx, req, tx_data, idbErrorToName(e), "Failed to count index.");
        return req;
    };
    scheduleRequestSuccess(ctx, req, tx_data, jsFloat(@floatFromInt(cnt)));
    return req;
}

fn indexOpenCursorImpl(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, key_only: bool): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_index_class_id);
    if (ptr == null) return jsException();
    const idata = unsafe { @as(*IndexData, @ptrCast(ptr.?)) };

    const alloc = std.heap.c_allocator;
    const tx_data = idata.store_data.tx_data;
    const req = createRequestObject(ctx, false, this_val, idata.store_data.tx_js);
    if (jsIsException(req)) return jsException();

    let range_opt: IDBKeyRange? = null;
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] }) && !jsIsNull(unsafe { argv[0] })) {
        range_opt = jsToIdbKeyRange(ctx, alloc, unsafe { argv[0] }) catch |e| {
            scheduleRequestError(ctx, req, tx_data, idbErrorToName(e), "Invalid key range.");
            return req;
        };
    }
    defer {
        if (r := range_opt) {
            let mr = r;
            freeKeyRange(alloc, &mr);
        }
    }

    const dir = if (argc >= 2) (parseDirection(ctx, unsafe { argv[1] }) catch |e| {
        scheduleRequestError(ctx, req, tx_data, idbErrorToName(e), "Invalid cursor direction.");
        return req;
    }) else IDBCursorDirection.Next;

    let cur_val = idata.index.openCursor(alloc, range_opt, dir) catch |e| {
        scheduleRequestError(ctx, req, tx_data, idbErrorToName(e), "Failed to open index cursor.");
        return req;
    };

    if (!cur_val.hasValue()) {
        cur_val.deinit();
        scheduleRequestSuccess(ctx, req, tx_data, jsNull());
        return req;
    }

    const cur_js = wrapCursor(ctx, move cur_val, this_val, req, directionToStr(dir), key_only, tx_data);
    scheduleRequestSuccess(ctx, req, tx_data, cur_js);
    return req;
}

@c fn qjs_idb_index_open_cursor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return indexOpenCursorImpl(ctx, this_val, argc, argv, false);
}

@c fn qjs_idb_index_open_key_cursor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return indexOpenCursorImpl(ctx, this_val, argc, argv, true);
}

@c fn qjs_idb_index_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_index_class_id);
    if (ptr == null) return jsException();
    const idata = unsafe { @as(*IndexData, @ptrCast(ptr.?)) };
    return makeJsString(ctx, idata.name);
}

@c fn qjs_idb_index_get_object_store(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_index_class_id);
    if (ptr == null) return jsException();
    const idata = unsafe { @as(*IndexData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, idata.store_js);
}

@c fn qjs_idb_index_get_key_path(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_index_class_id);
    if (ptr == null) return jsException();
    const idata = unsafe { @as(*IndexData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, idata.key_path_val);
}

@c fn qjs_idb_index_get_unique(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_index_class_id);
    if (ptr == null) return jsException();
    const idata = unsafe { @as(*IndexData, @ptrCast(ptr.?)) };
    return jsBool(idata.unique);
}

@c fn qjs_idb_index_get_multi_entry(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_index_class_id);
    if (ptr == null) return jsException();
    const idata = unsafe { @as(*IndexData, @ptrCast(ptr.?)) };
    return jsBool(idata.multi_entry);
}

// ---------------------------------------------------------------------------
// IDBCursor & IDBCursorWithValue
// ---------------------------------------------------------------------------

@c fn qjs_idb_cursor_finalizer(rt: *JSRuntime, val: JSValue) {
    let ptr = JS_GetOpaque(val, g_idb_cursor_with_value_class_id);
    if (ptr == null) {
        ptr = JS_GetOpaque(val, g_idb_cursor_class_id);
    }
    if (p := ptr) {
        const data = unsafe { @as(*CursorData, @ptrCast(p)) };
        data.cursor.deinit();
        if (data.direction_str.len > 0) unsafe { std.heap.c_allocator.free(data.direction_str); }
        JS_FreeValueRT(rt, data.source_js);
        JS_FreeValueRT(rt, data.request_js);
        unsafe { std.heap.c_allocator.destroy(data); } // QuickJS GC finalizer
    }
}

@c fn qjs_idb_cursor_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    let ptr = JS_GetOpaque(val, g_idb_cursor_with_value_class_id);
    if (ptr == null) {
        ptr = JS_GetOpaque(val, g_idb_cursor_class_id);
    }
    if (p := ptr) {
        const data = unsafe { @as(*CursorData, @ptrCast(p)) };
        JS_MarkValue(rt, data.source_js, mark_func);
        JS_MarkValue(rt, data.request_js, mark_func);
    }
}

@c fn qjs_idb_cursor_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn getCursorData(ctx: *JSContext, val: JSValue): (*CursorData)? {
    if (val.tag != JS_TAG_OBJECT) {
        * = webidlThrowTypeError(ctx, "Illegal invocation");
        return null;
    }
    if (ptr := JS_GetOpaque(val, g_idb_cursor_with_value_class_id)) {
        return unsafe { @as(*CursorData, @ptrCast(ptr)) };
    }
    if (ptr := JS_GetOpaque(val, g_idb_cursor_class_id)) {
        return unsafe { @as(*CursorData, @ptrCast(ptr)) };
    }
    * = webidlThrowTypeError(ctx, "Illegal invocation");
    return null;
}

fn wrapCursor(
    ctx: *JSContext,
    move cur_arg: IDBCursor,
    source_js: JSValue,
    request_js: JSValue,
    dir_str: []const u8,
    key_only: bool,
    tx_data: *TransactionData,
): JSValue {
    const alloc = std.heap.c_allocator;
    const dir_copy = dupSlice(alloc, dir_str) ?? return jsException();
    // QuickJS opaque state freed by qjs_idb_cursor_finalizer
    let data = unsafe { alloc.create(CursorData) } catch {
        if (dir_copy.len > 0) unsafe { alloc.free(dir_copy); }
        return jsException();
    };
    data.* = CursorData {
        cursor: move cur_arg,
        source_js: JS_DupValue(ctx, source_js),
        request_js: JS_DupValue(ctx, request_js),
        direction_str: dir_copy,
        key_only: key_only,
        got_value: true,
        tx_data: tx_data,
    };
    const cid = if (key_only) g_idb_cursor_class_id else g_idb_cursor_with_value_class_id;
    const obj = JS_NewObjectClass(ctx, cid);
    if (jsIsException(obj)) {
        data.cursor.deinit();
        if (dir_copy.len > 0) unsafe { alloc.free(dir_copy); }
        JS_FreeValue(ctx, data.source_js);
        JS_FreeValue(ctx, data.request_js);
        unsafe { alloc.destroy(data); }
        return jsException();
    }
    unsafe { * = JS_SetOpaque(obj, @ptrCast(data)); }
    return obj;
}

@c fn qjs_idb_cursor_advance(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const cdata = getCursorData(ctx, this_val) ?? return jsException();
    if (!webidlRequireArgc(ctx, argc, 1, "IDBCursor", "advance")) return jsException();
    let cnt_i: i32 = 0;
    if (JS_ToInt32(ctx, &cnt_i, unsafe { argv[0] }) < 0) return jsException();
    if (cnt_i <= 0) {
        return webidlThrowTypeError(ctx, "Count must be greater than zero.");
    }
    if (!cdata.got_value) {
        return webidlThrowDOMException(ctx, "Cursor is not currently iterating.", "InvalidStateError");
    }
    cdata.got_value = false;
    const has_more = cdata.cursor.advance(@intCast(cnt_i));
    if (has_more) {
        cdata.got_value = true;
        scheduleRequestSuccess(ctx, cdata.request_js, cdata.tx_data, JS_DupValue(ctx, this_val));
    } else {
        scheduleRequestSuccess(ctx, cdata.request_js, cdata.tx_data, jsNull());
    }
    return jsUndefined();
}

@c fn qjs_idb_cursor_continue(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const cdata = getCursorData(ctx, this_val) ?? return jsException();
    if (!cdata.got_value) {
        return webidlThrowDOMException(ctx, "Cursor is not currently iterating.", "InvalidStateError");
    }
    const alloc = std.heap.c_allocator;
    let has_more = false;
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] })) {
        let target_k = jsToIdbKey(ctx, alloc, unsafe { argv[0] }) catch |e| {
            return throwIdbError(ctx, e, "Invalid key for cursor.continue().");
        };
        defer target_k.deinit(alloc);
        has_more = cdata.cursor.continueTo(target_k);
    } else {
        has_more = cdata.cursor.next();
    }
    cdata.got_value = false;
    if (has_more) {
        cdata.got_value = true;
        scheduleRequestSuccess(ctx, cdata.request_js, cdata.tx_data, JS_DupValue(ctx, this_val));
    } else {
        scheduleRequestSuccess(ctx, cdata.request_js, cdata.tx_data, jsNull());
    }
    return jsUndefined();
}

@c fn qjs_idb_cursor_continue_pk(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const cdata = getCursorData(ctx, this_val) ?? return jsException();
    if (!webidlRequireArgc(ctx, argc, 2, "IDBCursor", "continuePrimaryKey")) return jsException();
    if (!cdata.got_value) {
        return webidlThrowDOMException(ctx, "Cursor is not currently iterating.", "InvalidStateError");
    }
    const alloc = std.heap.c_allocator;
    let target_k = jsToIdbKey(ctx, alloc, unsafe { argv[0] }) catch |e| {
        return throwIdbError(ctx, e, "Invalid key.");
    };
    defer target_k.deinit(alloc);
    let target_pk = jsToIdbKey(ctx, alloc, unsafe { argv[1] }) catch |e| {
        return throwIdbError(ctx, e, "Invalid primaryKey.");
    };
    defer target_pk.deinit(alloc);

    const has_more = cdata.cursor.continuePrimaryKey(target_k, target_pk) catch |e| {
        return throwIdbError(ctx, e, "Failed to continuePrimaryKey.");
    };
    cdata.got_value = false;
    if (has_more) {
        cdata.got_value = true;
        scheduleRequestSuccess(ctx, cdata.request_js, cdata.tx_data, JS_DupValue(ctx, this_val));
    } else {
        scheduleRequestSuccess(ctx, cdata.request_js, cdata.tx_data, jsNull());
    }
    return jsUndefined();
}

@c fn qjs_idb_cursor_update(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const cdata = getCursorData(ctx, this_val) ?? return jsException();
    if (!webidlRequireArgc(ctx, argc, 1, "IDBCursor", "update")) return jsException();
    const alloc = std.heap.c_allocator;
    const req = createRequestObject(ctx, false, this_val, jsNull());
    if (jsIsException(req)) return jsException();

    const json_bytes = stringifyJsValue(ctx, alloc, unsafe { argv[0] }) catch |e| {
        scheduleRequestError(ctx, req, cdata.tx_data, idbErrorToName(e), "Value could not be cloned.");
        return req;
    };
    defer unsafe { alloc.free(json_bytes); } // Owned slice returned by stringifyJsValue/dupSlice

    let out_key = cdata.cursor.update(json_bytes) catch |e| {
        scheduleRequestError(ctx, req, cdata.tx_data, idbErrorToName(e), "Failed to update cursor record.");
        return req;
    };
    defer out_key.deinit(alloc);
    scheduleRequestSuccess(ctx, req, cdata.tx_data, idbKeyToJs(ctx, out_key));
    return req;
}

@c fn qjs_idb_cursor_delete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const cdata = getCursorData(ctx, this_val) ?? return jsException();
    const req = createRequestObject(ctx, false, this_val, jsNull());
    if (jsIsException(req)) return jsException();

    cdata.cursor.delete() catch |e| {
        scheduleRequestError(ctx, req, cdata.tx_data, idbErrorToName(e), "Failed to delete cursor record.");
        return req;
    };
    scheduleRequestSuccess(ctx, req, cdata.tx_data, jsUndefined());
    return req;
}

@c fn qjs_idb_cursor_get_source(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const cdata = getCursorData(ctx, this_val) ?? return jsException();
    return JS_DupValue(ctx, cdata.source_js);
}

@c fn qjs_idb_cursor_get_direction(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const cdata = getCursorData(ctx, this_val) ?? return jsException();
    return makeJsString(ctx, cdata.direction_str);
}

@c fn qjs_idb_cursor_get_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const cdata = getCursorData(ctx, this_val) ?? return jsException();
    if (k := cdata.cursor.key()) return idbKeyToJs(ctx, k);
    return jsUndefined();
}

@c fn qjs_idb_cursor_get_primary_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const cdata = getCursorData(ctx, this_val) ?? return jsException();
    if (pk := cdata.cursor.primaryKey()) return idbKeyToJs(ctx, pk);
    return jsUndefined();
}

@c fn qjs_idb_cursor_get_request(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const cdata = getCursorData(ctx, this_val) ?? return jsException();
    return JS_DupValue(ctx, cdata.request_js);
}

@c fn qjs_idb_cursor_get_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const cdata = getCursorData(ctx, this_val) ?? return jsException();
    if (v := cdata.cursor.value()) return parseJsValue(ctx, v);
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// IDBDatabase
// ---------------------------------------------------------------------------

@c fn qjs_idb_db_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_idb_database_class_id)) {
        const data = unsafe { @as(*DatabaseData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.listeners);
        unsafe { std.heap.c_allocator.destroy(data); } // QuickJS GC finalizer
    }
}

@c fn qjs_idb_db_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_idb_database_class_id)) {
        const data = unsafe { @as(*DatabaseData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.listeners, mark_func);
    }
}

@c fn qjs_idb_db_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn wrapDatabase(ctx: *JSContext, entry: *DbEntry): JSValue {
    const alloc = std.heap.c_allocator;
    // QuickJS opaque state freed by qjs_idb_db_finalizer
    let data = unsafe { alloc.create(DatabaseData) } catch return jsException();
    data.* = DatabaseData {
        entry: entry,
        listeners: JS_NewObject(ctx),
    };
    const obj = JS_NewObjectClass(ctx, g_idb_database_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, data.listeners);
        unsafe { alloc.destroy(data); }
        return jsException();
    }
    unsafe { * = JS_SetOpaque(obj, @ptrCast(data)); }
    * = unsafe { JS_DefinePropertyValueStr(ctx, obj, "onabort", jsNull(), JS_PROP_C_W_E) };
    * = unsafe { JS_DefinePropertyValueStr(ctx, obj, "onclose", jsNull(), JS_PROP_C_W_E) };
    * = unsafe { JS_DefinePropertyValueStr(ctx, obj, "onerror", jsNull(), JS_PROP_C_W_E) };
    * = unsafe { JS_DefinePropertyValueStr(ctx, obj, "onversionchange", jsNull(), JS_PROP_C_W_E) };
    return obj;
}

@c fn qjs_idb_db_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_database_class_id);
    if (ptr == null) return jsException();
    const ddata = unsafe { @as(*DatabaseData, @ptrCast(ptr.?)) };
    return makeJsString(ctx, ddata.entry.name);
}

@c fn qjs_idb_db_get_version(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_database_class_id);
    if (ptr == null) return jsException();
    const ddata = unsafe { @as(*DatabaseData, @ptrCast(ptr.?)) };
    return jsFloat(@floatFromInt(ddata.entry.db.getVersion()));
}

@c fn qjs_idb_db_get_store_names(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_database_class_id);
    if (ptr == null) return jsException();
    const ddata = unsafe { @as(*DatabaseData, @ptrCast(ptr.?)) };
    const alloc = std.heap.c_allocator;
    const names = ddata.entry.db.objectStoreNames(alloc) catch |e| {
        return throwIdbError(ctx, e, "Failed to read objectStoreNames.");
    };
    defer freeStringList(alloc, names);
    return makeDomStringList(ctx, names);
}

@c fn qjs_idb_db_create_object_store(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_database_class_id);
    if (ptr == null) return jsException();
    const ddata = unsafe { @as(*DatabaseData, @ptrCast(ptr.?)) };
    if (!webidlRequireArgc(ctx, argc, 1, "IDBDatabase", "createObjectStore")) return jsException();

    const s_name = jsValToSlice(ctx, unsafe { argv[0] }) ?? return jsException();
    defer unsafe { JS_FreeCString(ctx, @ptrCast(s_name.ptr)); }

    let opts = ObjectStoreOptions {};
    let kp_cstr: [*]const u8!? = null;
    defer if (kp_cstr != null) JS_FreeCString(ctx, kp_cstr);

    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] }) && !jsIsNull(unsafe { argv[1] })) {
        const opts_val = unsafe { argv[1] };
        const ai_val = unsafe { JS_GetPropertyStr(ctx, opts_val, "autoIncrement") };
        opts.auto_increment = JS_ToBool(ctx, ai_val) > 0;
        JS_FreeValue(ctx, ai_val);

        const kp_val = unsafe { JS_GetPropertyStr(ctx, opts_val, "keyPath") };
        if (!jsIsUndefined(kp_val) && !jsIsNull(kp_val)) {
            let klen: usize = 0;
            kp_cstr = JS_ToCStringLen2(ctx, &klen, kp_val, 0);
            if (kp_cstr != null) {
                opts.key_path = unsafe { kp_cstr.?[0..klen] };
            }
        }
        JS_FreeValue(ctx, kp_val);
    }

    const store = ddata.entry.db.createObjectStore(s_name, opts) catch |e| {
        return throwIdbError(ctx, e, "Failed to create object store.");
    };

    // Wrap in an ephemeral VersionChange TransactionData for direct usage.
    // When an outer upgrade transaction is already active, reuse its SQLite tx
    // without starting a nested BEGIN IMMEDIATE.
    const alloc = std.heap.c_allocator;
    const owns_sqlite_tx = ddata.entry.active_upgrade_tx_count == 0;
    let tx = IDBTransaction {
        db: &ddata.entry.db.db,
        mode: IDBTransactionMode.VersionChange,
        state: IDBTransactionState.Active,
        active: true,
        committed: false,
        aborted: false,
        auto_commit: false,
        alloc: std.heap.page_allocator,
    };
    if (owns_sqlite_tx) {
        tx = IDBTransaction.begin(&ddata.entry.db.db, IDBTransactionMode.VersionChange) catch |e| {
            return throwIdbError(ctx, e, "Failed to start versionchange transaction.");
        };
    }
    const mode_copy = dupSlice(alloc, "versionchange") ?? return jsException();
    const sname_copy = dupSlice(alloc, s_name) ?? return jsException();
    // QuickJS opaque state freed by qjs_idb_tx_finalizer
    let snames = unsafe { alloc.alloc([]u8, 1) } catch return jsException();
    snames[0] = sname_copy;

    let tx_data = unsafe { alloc.create(TransactionData) } catch return jsException();
    tx_data.* = TransactionData {
        tx: tx,
        db_entry: ddata.entry,
        db_js: JS_DupValue(ctx, this_val),
        mode_str: mode_copy,
        store_names: snames,
        pending_count: 0,
        finished: false,
        aborted: false,
        owns_sqlite_tx: owns_sqlite_tx,
        error_val: jsNull(),
        listeners: JS_NewObject(ctx),
    };
    const tx_obj = JS_NewObjectClass(ctx, g_idb_transaction_class_id);
    if (jsIsException(tx_obj)) return jsException();
    unsafe { * = JS_SetOpaque(tx_obj, @ptrCast(tx_data)); }
    if (owns_sqlite_tx) {
        ddata.entry.active_upgrade_tx_count += 1;
        let job_args: [1]JSValue = [tx_obj];
        * = unsafe { JS_EnqueueJob(ctx, qjs_idb_tx_autocommit_job, 1, @ptrCast(&job_args)) };
    }

    const res_store = wrapObjectStore(ctx, store, s_name, tx_obj, tx_data);
    JS_FreeValue(ctx, tx_obj);
    return res_store;
}

@c fn qjs_idb_db_delete_object_store(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_database_class_id);
    if (ptr == null) return jsException();
    const ddata = unsafe { @as(*DatabaseData, @ptrCast(ptr.?)) };
    if (!webidlRequireArgc(ctx, argc, 1, "IDBDatabase", "deleteObjectStore")) return jsException();
    const s_name = jsValToSlice(ctx, unsafe { argv[0] }) ?? return jsException();
    defer unsafe { JS_FreeCString(ctx, @ptrCast(s_name.ptr)); }
    ddata.entry.db.deleteObjectStore(s_name) catch |e| {
        return throwIdbError(ctx, e, "Failed to delete object store.");
    };
    return jsUndefined();
}

@c fn qjs_idb_db_transaction(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_database_class_id);
    if (ptr == null) return jsException();
    const ddata = unsafe { @as(*DatabaseData, @ptrCast(ptr.?)) };
    if (!webidlRequireArgc(ctx, argc, 1, "IDBDatabase", "transaction")) return jsException();
    if (ddata.entry.closed) {
        return webidlThrowDOMException(ctx, "The database connection is closing.", "InvalidStateError");
    }

    const alloc = std.heap.c_allocator;
    let mode = IDBTransactionMode.ReadOnly;
    let mode_slice: []const u8 = "readonly";
    let mode_cstr: [*]const u8!? = null;
    defer if (mode_cstr != null) JS_FreeCString(ctx, mode_cstr);

    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] })) {
        let mlen: usize = 0;
        mode_cstr = JS_ToCStringLen2(ctx, &mlen, unsafe { argv[1] }, 0);
        if (mode_cstr == null) return jsException();
        const ms = unsafe { mode_cstr.?[0..mlen] };
        if (std.mem.eql(u8, ms, "readonly")) {
            mode = IDBTransactionMode.ReadOnly;
            mode_slice = "readonly";
        } else if (std.mem.eql(u8, ms, "readwrite")) {
            mode = IDBTransactionMode.ReadWrite;
            mode_slice = "readwrite";
        } else {
            return webidlThrowTypeError(ctx, "Invalid transaction mode.");
        }
    }

    const scope_arg = unsafe { argv[0] };
    let snames: [][]u8 = undefined;
    if (JS_IsArray(scope_arg)) {
        const len_val = unsafe { JS_GetPropertyStr(ctx, scope_arg, "length") };
        let len_i: i32 = 0;
        * = JS_ToInt32(ctx, &len_i, len_val);
        JS_FreeValue(ctx, len_val);
        if (len_i <= 0) {
            return webidlThrowDOMException(ctx, "The storeNames sequence is empty.", "InvalidAccessError");
        }
        const n: usize = @intCast(len_i);
        snames = unsafe { alloc.alloc([]u8, n) } catch return jsException();
        let i: usize = 0;
        while (i < n) : (i += 1) {
            const item = JS_GetPropertyUint32(ctx, scope_arg, @intCast(i));
            let ilen: usize = 0;
            const iptr = JS_ToCStringLen2(ctx, &ilen, item, 0);
            JS_FreeValue(ctx, item);
            if (iptr == null) {
                snames = snames[0..i];
                freeStringList(alloc, snames);
                return jsException();
            }
            const s = unsafe { iptr.?[0..ilen] };
            const exists = ddata.entry.db.hasObjectStore(s) catch false;
            if (!exists) {
                JS_FreeCString(ctx, iptr);
                snames = snames[0..i];
                freeStringList(alloc, snames);
                return webidlThrowDOMException(ctx, "Object store not found.", "NotFoundError");
            }
            if (d := dupSlice(alloc, s)) {
                snames[i] = d;
            } else {
                JS_FreeCString(ctx, iptr);
                snames = snames[0..i];
                freeStringList(alloc, snames);
                return jsException();
            }
            JS_FreeCString(ctx, iptr);
        }
    } else {
        const s = jsValToSlice(ctx, scope_arg) ?? return jsException();
        const exists = ddata.entry.db.hasObjectStore(s) catch false;
        if (!exists) {
            unsafe { JS_FreeCString(ctx, @ptrCast(s.ptr)); }
            return webidlThrowDOMException(ctx, "Object store not found.", "NotFoundError");
        }
        snames = unsafe { alloc.alloc([]u8, 1) } catch {
            unsafe { JS_FreeCString(ctx, @ptrCast(s.ptr)); }
            return jsException();
        };
        if (d := dupSlice(alloc, s)) {
            snames[0] = d;
        } else {
            unsafe { JS_FreeCString(ctx, @ptrCast(s.ptr)); }
            unsafe { alloc.free(snames); }
            return jsException();
        }
        unsafe { JS_FreeCString(ctx, @ptrCast(s.ptr)); }
    }

    const tx = ddata.entry.db.transaction(mode) catch |e| {
        freeStringList(alloc, snames);
        return throwIdbError(ctx, e, "Failed to start transaction.");
    };

    const mode_copy = dupSlice(alloc, mode_slice) ?? return jsException();
    // QuickJS opaque state freed by qjs_idb_tx_finalizer
    let tx_data = unsafe { alloc.create(TransactionData) } catch {
        freeStringList(alloc, snames);
        return jsException();
    };
    tx_data.* = TransactionData {
        tx: tx,
        db_entry: ddata.entry,
        db_js: JS_DupValue(ctx, this_val),
        mode_str: mode_copy,
        store_names: snames,
        pending_count: 0,
        finished: false,
        aborted: false,
        error_val: jsNull(),
        listeners: JS_NewObject(ctx),
    };

    const tx_obj = JS_NewObjectClass(ctx, g_idb_transaction_class_id);
    if (jsIsException(tx_obj)) {
        freeStringList(alloc, snames);
        JS_FreeValue(ctx, tx_data.db_js);
        JS_FreeValue(ctx, tx_data.listeners);
        unsafe { alloc.destroy(tx_data); }
        return jsException();
    }
    unsafe { * = JS_SetOpaque(tx_obj, @ptrCast(tx_data)); }
    * = unsafe { JS_DefinePropertyValueStr(ctx, tx_obj, "oncomplete", jsNull(), JS_PROP_C_W_E) };
    * = unsafe { JS_DefinePropertyValueStr(ctx, tx_obj, "onerror", jsNull(), JS_PROP_C_W_E) };
    * = unsafe { JS_DefinePropertyValueStr(ctx, tx_obj, "onabort", jsNull(), JS_PROP_C_W_E) };

    let job_args: [1]JSValue = [tx_obj];
    * = unsafe { JS_EnqueueJob(ctx, qjs_idb_tx_autocommit_job, 1, @ptrCast(&job_args)) };
    return tx_obj;
}

@c fn qjs_idb_db_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_database_class_id);
    if (ptr == null) return jsException();
    const ddata = unsafe { @as(*DatabaseData, @ptrCast(ptr.?)) };
    ddata.entry.closed = true;
    return jsUndefined();
}

@c fn qjs_idb_db_add_listener(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_database_class_id);
    if (ptr == null) return jsException();
    const ddata = unsafe { @as(*DatabaseData, @ptrCast(ptr.?)) };
    if (argc < 2) return jsUndefined();
    const s = jsValToSlice(ctx, unsafe { argv[0] }) ?? return jsException();
    addEventListenerToObj(ctx, ddata.listeners, s, unsafe { argv[1] });
    unsafe { JS_FreeCString(ctx, @ptrCast(s.ptr)); }
    return jsUndefined();
}

@c fn qjs_idb_db_remove_listener(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_database_class_id);
    if (ptr == null) return jsException();
    const ddata = unsafe { @as(*DatabaseData, @ptrCast(ptr.?)) };
    if (argc < 2) return jsUndefined();
    const s = jsValToSlice(ctx, unsafe { argv[0] }) ?? return jsException();
    removeEventListenerFromObj(ctx, ddata.listeners, s, unsafe { argv[1] });
    unsafe { JS_FreeCString(ctx, @ptrCast(s.ptr)); }
    return jsUndefined();
}

@c fn qjs_idb_db_dispatch_event(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_idb_database_class_id);
    if (ptr == null) return jsException();
    const ddata = unsafe { @as(*DatabaseData, @ptrCast(ptr.?)) };
    if (argc < 1) return jsBool(false);
    dispatchEventOnObj(ctx, this_val, ddata.listeners, unsafe { argv[0] });
    return jsBool(true);
}

// ---------------------------------------------------------------------------
// Database Registry & IDBFactory
// ---------------------------------------------------------------------------

fn findDbEntry(origin: []const u8, name: []const u8): (*DbEntry)? {
    let it_node = g_db_registry_head;
    while (it_node != null) {
        const node = it_node.?;
        if (std.mem.eql(u8, node.entry.origin, origin) && std.mem.eql(u8, node.entry.name, name)) {
            return node.entry;
        }
        it_node = node.next;
    }
    return null;
}

fn registerDbEntry(alloc: std.mem.Allocator, entry: *DbEntry): bool {
    // Intrusive global registry list node freed by removeDbEntry
    let node = unsafe { alloc.create(DbListNode) } catch return false;
    node.* = DbListNode {
        entry: entry,
        next: g_db_registry_head,
    };
    g_db_registry_head = node;
    return true;
}

fn removeDbEntry(alloc: std.mem.Allocator, origin: []const u8, name: []const u8) {
    let prev: (*DbListNode)? = null;
    let it_node = g_db_registry_head;
    while (it_node != null) {
        const node = it_node.?;
        if (std.mem.eql(u8, node.entry.origin, origin) && std.mem.eql(u8, node.entry.name, name)) {
            if (p := prev) {
                p.next = node.next;
            } else {
                g_db_registry_head = node.next;
            }
            node.entry.db.close();
            if (node.entry.origin.len > 0) unsafe { alloc.free(node.entry.origin); }
            if (node.entry.name.len > 0) unsafe { alloc.free(node.entry.name); }
            unsafe { alloc.destroy(node.entry); }
            unsafe { alloc.destroy(node); }
            return;
        }
        const next_node = node.next;
        prev = node;
        it_node = next_node;
    }
}

@c fn qjs_idb_factory_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_idb_factory_class_id)) {
        const data = unsafe { @as(*FactoryData, @ptrCast(ptr)) };
        unsafe { std.heap.c_allocator.destroy(data); } // QuickJS GC finalizer
    }
}

@c fn qjs_idb_factory_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

// Microtask job for IDBFactory.open: argv = [req_obj, name_str, version_num, origin_str?]
@c fn qjs_idb_factory_open_job(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 3) return jsUndefined();
    const req_obj = unsafe { argv[0] };
    const req_data = getRequestData(ctx, req_obj) ?? return jsUndefined();

    const db_name = jsValToSlice(ctx, unsafe { argv[1] }) ?? return jsUndefined();
    defer unsafe { JS_FreeCString(ctx, @ptrCast(db_name.ptr)); }

    const origin_opt = if (argc >= 4) jsValToSlice(ctx, unsafe { argv[3] }) else null;
    defer if (o := origin_opt) unsafe { JS_FreeCString(ctx, @ptrCast(o.ptr)); }
    const db_origin = origin_opt ?? "";

    let req_ver: u64 = 0;
    if (!jsIsUndefined(unsafe { argv[2] })) {
        let vf: f64 = 0.0;
        * = JS_ToFloat64(ctx, &vf, unsafe { argv[2] });
        if (vf >= 1.0) req_ver = @intFromFloat(vf);
    }

    const alloc = std.heap.c_allocator;
    let entry_opt = findDbEntry(db_origin, db_name);
    let is_new = false;
    let is_upgrade = false;
    let old_ver: u64 = 0;

    if (entry_opt == null) {
        is_new = true;
        is_upgrade = true;
        const target_v: u64 = if (req_ver == 0) 1 else req_ver;
        let db = IDBDatabase.openMemory(alloc, db_name, target_v) catch |e| {
            req_data.ready_state = 1;
            JS_FreeValue(ctx, req_data.error_val);
            req_data.error_val = createDomExceptionVal(ctx, "Failed to open database.", idbErrorToName(e));
            const ev = createIdbEvent(ctx, "error", req_obj);
            dispatchEventOnObj(ctx, req_obj, req_data.listeners, ev);
            JS_FreeValue(ctx, ev);
            return jsUndefined();
        };
        const name_copy = dupSlice(alloc, db_name) ?? return jsUndefined();
        const origin_copy = dupSlice(alloc, db_origin) ?? {
            if (name_copy.len > 0) unsafe { alloc.free(name_copy); }
            return jsUndefined();
        };
        // Global DB registry entry freed by removeDbEntry
        let new_entry = unsafe { alloc.create(DbEntry) } catch {
            if (origin_copy.len > 0) unsafe { alloc.free(origin_copy); }
            if (name_copy.len > 0) unsafe { alloc.free(name_copy); }
            return jsUndefined();
        };
        new_entry.* = DbEntry {
            origin: origin_copy,
            name: name_copy,
            db: move db,
            closed: false,
            active_upgrade_tx_count: 0,
        };
        * = registerDbEntry(alloc, new_entry);
        entry_opt = new_entry;
    } else {
        const existing = entry_opt.?;
        existing.closed = false;
        old_ver = existing.db.getVersion();
        if (req_ver != 0 && req_ver < old_ver) {
            req_data.ready_state = 1;
            JS_FreeValue(ctx, req_data.error_val);
            req_data.error_val = createDomExceptionVal(ctx, "Requested version is lower than existing version.", "VersionError");
            const ev = createIdbEvent(ctx, "error", req_obj);
            dispatchEventOnObj(ctx, req_obj, req_data.listeners, ev);
            JS_FreeValue(ctx, ev);
            return jsUndefined();
        }
        if (req_ver > old_ver) {
            is_upgrade = true;
            let upd = existing.db.db.prepare("UPDATE _idb_meta SET version = ?1 WHERE singleton = 1") catch {
                return jsUndefined();
            };
            defer upd.close();
            * = upd.bindInt(1, @intCast(req_ver)) catch {};
            * = upd.run() catch {};
            existing.db.version = req_ver;
        }
    }

    const entry = entry_opt.?;
    const db_js = wrapDatabase(ctx, entry);
    req_data.ready_state = 1;
    JS_FreeValue(ctx, req_data.result);
    req_data.result = JS_DupValue(ctx, db_js);

    if (is_upgrade) {
        const upg_tx_obj = createUpgradeTxObj(ctx, entry, db_js);
        const has_upg_tx = upg_tx_obj.tag == JS_TAG_OBJECT;
        if (has_upg_tx) {
            JS_FreeValue(ctx, req_data.transaction);
            req_data.transaction = JS_DupValue(ctx, upg_tx_obj);
        }

        const ev = createVersionChangeEvent(ctx, "upgradeneeded", old_ver, entry.db.getVersion(), true, req_obj);
        dispatchEventOnObj(ctx, req_obj, req_data.listeners, ev);
        JS_FreeValue(ctx, ev);
        if (has_upg_tx) {
            let targs: [1]JSValue = [upg_tx_obj];
            * = unsafe { JS_EnqueueJob(ctx, qjs_idb_tx_autocommit_job, 1, @ptrCast(&targs[0])) };
            JS_FreeValue(ctx, upg_tx_obj);
        }
        // Defer 'success' to a microtask so any versionchange autocommit job queued in upgradeneeded commits first.
        let sargs: [1]JSValue = [req_obj];
        * = unsafe { JS_EnqueueJob(ctx, qjs_idb_open_success_job, 1, @ptrCast(&sargs[0])) };
        JS_FreeValue(ctx, db_js);
        return jsUndefined();
    }

    const sev = createIdbEvent(ctx, "success", req_obj);
    dispatchEventOnObj(ctx, req_obj, req_data.listeners, sev);
    JS_FreeValue(ctx, sev);
    JS_FreeValue(ctx, db_js);
    return jsUndefined();
}

let g_empty_idb_slices: [0][]u8 = [];

fn createUpgradeTxObj(ctx: *JSContext, entry: *DbEntry, db_js: JSValue): JSValue {
    const tx_res = IDBTransaction.begin(&entry.db.db, IDBTransactionMode.VersionChange) catch {
        return jsNull();
    };
    const tx_alloc = std.heap.c_allocator;
    const mode_copy = dupSlice(tx_alloc, "versionchange") ?? {
        return jsNull();
    };
    let upg_snames: [][]u8 = g_empty_idb_slices[0..0];
    let tx_data = unsafe { tx_alloc.create(TransactionData) } catch {
        unsafe { tx_alloc.free(mode_copy); }
        return jsNull();
    };
    tx_data.* = TransactionData {
        tx: tx_res,
        db_entry: entry,
        db_js: JS_DupValue(ctx, db_js),
        mode_str: mode_copy,
        store_names: upg_snames,
        pending_count: 0,
        finished: false,
        aborted: false,
        owns_sqlite_tx: true,
        error_val: jsNull(),
        listeners: JS_NewObject(ctx),
    };
    const candidate = JS_NewObjectClass(ctx, g_idb_transaction_class_id);
    if (jsIsException(candidate)) {
        unsafe { tx_alloc.free(mode_copy); }
        JS_FreeValue(ctx, tx_data.db_js);
        JS_FreeValue(ctx, tx_data.listeners);
        unsafe { tx_alloc.destroy(tx_data); }
        return jsNull();
    }
    unsafe { * = JS_SetOpaque(candidate, @ptrCast(tx_data)); }
    * = unsafe { JS_DefinePropertyValueStr(ctx, candidate, "oncomplete", jsNull(), JS_PROP_C_W_E) };
    * = unsafe { JS_DefinePropertyValueStr(ctx, candidate, "onerror", jsNull(), JS_PROP_C_W_E) };
    * = unsafe { JS_DefinePropertyValueStr(ctx, candidate, "onabort", jsNull(), JS_PROP_C_W_E) };
    entry.active_upgrade_tx_count += 1;
    return candidate;
}

@c fn qjs_idb_open_success_job(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsUndefined();
    const req_obj = unsafe { argv[0] };
    const req_data = getRequestData(ctx, req_obj) ?? return jsUndefined();
    let retry_count: i32 = 0;
    if (argc >= 2) {
        * = JS_ToInt32(ctx, &retry_count, unsafe { argv[1] });
    }
    if (retry_count < 1024) {
        if (db_ptr := JS_GetOpaque(req_data.result, g_idb_database_class_id)) {
            const ddata = unsafe { @as(*DatabaseData, @ptrCast(db_ptr)) };
            if (ddata.entry.active_upgrade_tx_count > 0) {
                let sargs: [2]JSValue = [req_obj, jsInt(retry_count + 1)];
                * = unsafe { JS_EnqueueJob(ctx, qjs_idb_open_success_job, 2, @ptrCast(&sargs[0])) };
                return jsUndefined();
            }
        }
    }
    JS_FreeValue(ctx, req_data.transaction);
    req_data.transaction = jsNull();
    const sev = createIdbEvent(ctx, "success", req_obj);
    dispatchEventOnObj(ctx, req_obj, req_data.listeners, sev);
    JS_FreeValue(ctx, sev);
    return jsUndefined();
}

// Microtask job for IDBFactory.deleteDatabase: argv = [req_obj, name_str, origin_str?]
@c fn qjs_idb_factory_delete_job(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 2) return jsUndefined();
    const req_obj = unsafe { argv[0] };
    const req_data = getRequestData(ctx, req_obj) ?? return jsUndefined();

    const db_name = jsValToSlice(ctx, unsafe { argv[1] }) ?? return jsUndefined();
    defer unsafe { JS_FreeCString(ctx, @ptrCast(db_name.ptr)); }

    const origin_opt = if (argc >= 3) jsValToSlice(ctx, unsafe { argv[2] }) else null;
    defer if (o := origin_opt) unsafe { JS_FreeCString(ctx, @ptrCast(o.ptr)); }
    const db_origin = origin_opt ?? "";

    removeDbEntry(std.heap.c_allocator, db_origin, db_name);
    req_data.ready_state = 1;
    JS_FreeValue(ctx, req_data.result);
    req_data.result = jsUndefined();

    const sev = createIdbEvent(ctx, "success", req_obj);
    dispatchEventOnObj(ctx, req_obj, req_data.listeners, sev);
    JS_FreeValue(ctx, sev);
    return jsUndefined();
}

fn idbClearExc(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn idbObjIsOpaque(ctx: *JSContext, obj: JSValue): bool {
    if (obj.tag != JS_TAG_OBJECT) return false;
    const osb = unsafe { JS_GetPropertyStr(ctx, obj, "_opaqueSandbox") };
    if (jsIsException(osb)) {
        idbClearExc(ctx);
    } else {
        const flag = JS_ToBool(ctx, osb) > 0;
        JS_FreeValue(ctx, osb);
        if (flag) return true;
    }
    const fe = unsafe { JS_GetPropertyStr(ctx, obj, "_frameElement") };
    if (jsIsException(fe)) {
        idbClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, fe);
    if (fe.tag != JS_TAG_OBJECT) return false;
    const fosb = unsafe { JS_GetPropertyStr(ctx, fe, "_opaqueSandbox") };
    if (jsIsException(fosb)) {
        idbClearExc(ctx);
        return false;
    }
    const fflag = JS_ToBool(ctx, fosb) > 0;
    JS_FreeValue(ctx, fosb);
    return fflag;
}

fn idbIsOpaqueOrigin(ctx: *JSContext): bool {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const stk = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_active_window_stack") };
    if (jsIsException(stk)) {
        idbClearExc(ctx);
    } else {
        defer JS_FreeValue(ctx, stk);
        if (JS_IsArray(stk)) {
            const len_v = unsafe { JS_GetPropertyStr(ctx, stk, "length") };
            if (jsIsException(len_v)) {
                idbClearExc(ctx);
            } else {
                let len_i: i32 = 0;
                * = JS_ToInt32(ctx, &len_i, len_v);
                JS_FreeValue(ctx, len_v);
                if (len_i > 0) {
                    const top_win = JS_GetPropertyUint32(ctx, stk, @intCast(len_i - 1));
                    if (jsIsException(top_win)) {
                        idbClearExc(ctx);
                    } else {
                        defer JS_FreeValue(ctx, top_win);
                        return idbObjIsOpaque(ctx, top_win);
                    }
                }
            }
        }
    }

    if (idbObjIsOpaque(ctx, global)) return true;

    const loc = unsafe { JS_GetPropertyStr(ctx, global, "location") };
    if (jsIsException(loc)) {
        idbClearExc(ctx);
    } else {
        defer JS_FreeValue(ctx, loc);
        if (loc.tag == JS_TAG_OBJECT) {
            const href = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
            if (jsIsException(href)) {
                idbClearExc(ctx);
            } else {
                defer JS_FreeValue(ctx, href);
                if (href.tag == JS_TAG_STRING) {
                    if (hs := jsValToSlice(ctx, href)) {
                        defer unsafe { JS_FreeCString(ctx, @ptrCast(hs.ptr)); }
                        if (hs.len >= 5 && std.mem.eql(u8, hs[0..5], "data:")) return true;
                    }
                }
            }
        }
    }
    return false;
}

fn idbExtractOriginFromHref(href: []const u8): []const u8 {
    const scheme_pos = std.mem.indexOf(u8, href, "://") ?? return "";
    const after_scheme = scheme_pos + 3;
    let i: usize = after_scheme;
    while (i < href.len) : (i += 1) {
        const ch = href[i];
        if (ch == '/' || ch == '?' || ch == '#') {
            return href[0..i];
        }
    }
    return href;
}

fn idbReadObjOriginJs(ctx: *JSContext, obj: JSValue): JSValue {
    if (obj.tag != JS_TAG_OBJECT) return jsNull();
    const loc = unsafe { JS_GetPropertyStr(ctx, obj, "location") };
    if (jsIsException(loc)) {
        idbClearExc(ctx);
        return jsNull();
    }
    defer JS_FreeValue(ctx, loc);
    if (loc.tag != JS_TAG_OBJECT) return jsNull();

    const origin_v = unsafe { JS_GetPropertyStr(ctx, loc, "origin") };
    if (jsIsException(origin_v)) {
        idbClearExc(ctx);
    } else if (origin_v.tag == JS_TAG_STRING) {
        if (os := jsValToSlice(ctx, origin_v)) {
            const valid = os.len > 0 && !std.mem.eql(u8, os, "null");
            unsafe { JS_FreeCString(ctx, @ptrCast(os.ptr)); }
            if (valid) return origin_v;
        }
        JS_FreeValue(ctx, origin_v);
    } else {
        JS_FreeValue(ctx, origin_v);
    }

    const href_v = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
    if (jsIsException(href_v)) {
        idbClearExc(ctx);
        return jsNull();
    }
    defer JS_FreeValue(ctx, href_v);
    if (href_v.tag == JS_TAG_STRING) {
        if (hs := jsValToSlice(ctx, href_v)) {
            defer unsafe { JS_FreeCString(ctx, @ptrCast(hs.ptr)); }
            const extracted = idbExtractOriginFromHref(hs);
            if (extracted.len > 0) return makeJsString(ctx, extracted);
        }
    }
    return jsNull();
}

fn idbGetOriginJsValue(ctx: *JSContext): JSValue {
    let key_buf: [512]u8 = [0; 512];
    const storage_key = computeActiveWindowStorageKey(ctx, key_buf[0..]);
    if (storage_key.len > 0 && storage_key[0] != '|') {
        return makeJsString(ctx, storage_key);
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const stk = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_active_window_stack") };
    if (jsIsException(stk)) {
        idbClearExc(ctx);
    } else {
        defer JS_FreeValue(ctx, stk);
        if (JS_IsArray(stk)) {
            const len_v = unsafe { JS_GetPropertyStr(ctx, stk, "length") };
            if (jsIsException(len_v)) {
                idbClearExc(ctx);
            } else {
                let len_i: i32 = 0;
                * = JS_ToInt32(ctx, &len_i, len_v);
                JS_FreeValue(ctx, len_v);
                if (len_i > 0) {
                    const top_win = JS_GetPropertyUint32(ctx, stk, @intCast(len_i - 1));
                    if (jsIsException(top_win)) {
                        idbClearExc(ctx);
                    } else {
                        defer JS_FreeValue(ctx, top_win);
                        const o = idbReadObjOriginJs(ctx, top_win);
                        if (o.tag == JS_TAG_STRING) return o;
                        JS_FreeValue(ctx, o);
                    }
                }
            }
        }
    }

    const go = idbReadObjOriginJs(ctx, global);
    if (go.tag == JS_TAG_STRING) return go;
    JS_FreeValue(ctx, go);
    return makeJsString(ctx, "");
}

@c fn qjs_idb_factory_open(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (!webidlRequireArgc(ctx, argc, 1, "IDBFactory", "open")) return jsException();
    if (idbIsOpaqueOrigin(ctx)) {
        return webidlThrowDOMException(ctx, "The user denied permission to access the database.", "SecurityError");
    }
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] })) {
        let vf: f64 = 0.0;
        if (JS_ToFloat64(ctx, &vf, unsafe { argv[1] }) < 0) return jsException();
        if (!std.math.isFinite(vf) || vf < 1.0) {
            return webidlThrowTypeError(ctx, "Value is outside the 'unsigned long long' value range.");
        }
    }
    const req = createRequestObject(ctx, true, jsNull(), jsNull());
    if (jsIsException(req)) return jsException();

    const origin_val = idbGetOriginJsValue(ctx);
    const ver_arg = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    let job_args: [4]JSValue = [req, unsafe { argv[0] }, ver_arg, origin_val];
    * = unsafe { JS_EnqueueJob(ctx, qjs_idb_factory_open_job, 4, @ptrCast(&job_args)) };
    JS_FreeValue(ctx, origin_val);
    return req;
}

@c fn qjs_idb_factory_delete_db(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (!webidlRequireArgc(ctx, argc, 1, "IDBFactory", "deleteDatabase")) return jsException();
    if (idbIsOpaqueOrigin(ctx)) {
        return webidlThrowDOMException(ctx, "The user denied permission to access the database.", "SecurityError");
    }
    const req = createRequestObject(ctx, true, jsNull(), jsNull());
    if (jsIsException(req)) return jsException();

    const origin_val = idbGetOriginJsValue(ctx);
    let job_args: [3]JSValue = [req, unsafe { argv[0] }, origin_val];
    * = unsafe { JS_EnqueueJob(ctx, qjs_idb_factory_delete_job, 3, @ptrCast(&job_args)) };
    JS_FreeValue(ctx, origin_val);
    return req;
}

@c fn qjs_idb_databases_settle_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const settle_fn = unsafe { func_data[0] };
    const settle_val = unsafe { func_data[1] };
    let call_args: [1]JSValue = [settle_val];
    const r = unsafe { JS_Call(ctx, settle_fn, jsUndefined(), 1, @ptrCast(&call_args[0])) };
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

fn settlePromiseAsyncOrSync(ctx: *JSContext, settle_fn: JSValue, settle_val: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    const st_fn = unsafe { JS_GetPropertyStr(ctx, global, "setTimeout") };
    if (JS_IsFunction(ctx, st_fn)) {
        let fdata: [2]JSValue = [settle_fn, settle_val];
        const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_idb_databases_settle_cb, "idbDatabasesSettle", 0, 0, 2, @ptrCast(&fdata[0])) };
        let st_args: [2]JSValue = [cb, jsInt(0)];
        const tid = unsafe { JS_Call(ctx, st_fn, global, 2, @ptrCast(&st_args[0])) };
        JS_FreeValue(ctx, cb);
        JS_FreeValue(ctx, st_fn);
        JS_FreeValue(ctx, global);
        if (!jsIsException(tid)) {
            JS_FreeValue(ctx, tid);
            return;
        }
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        if (jsIsException(st_fn)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            JS_FreeValue(ctx, st_fn);
        }
        JS_FreeValue(ctx, global);
    }
    let call_args: [1]JSValue = [settle_val];
    const res = unsafe { JS_Call(ctx, settle_fn, jsUndefined(), 1, @ptrCast(&call_args[0])) };
    JS_FreeValue(ctx, res);
}

@c fn qjs_idb_factory_databases(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    let resolving: [2]JSValue = [jsUndefined(), jsUndefined()];
    const promise = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&resolving)) };
    if (jsIsException(promise)) return jsException();

    if (idbIsOpaqueOrigin(ctx)) {
        const sec_err = createDomExceptionVal(ctx, "The user denied permission to access the database.", "SecurityError");
        settlePromiseAsyncOrSync(ctx, resolving[1], sec_err);
        JS_FreeValue(ctx, sec_err);
        JS_FreeValue(ctx, resolving[0]);
        JS_FreeValue(ctx, resolving[1]);
        return promise;
    }

    const origin_val = idbGetOriginJsValue(ctx);
    defer JS_FreeValue(ctx, origin_val);
    const origin_opt = jsValToSlice(ctx, origin_val);
    defer if (o := origin_opt) unsafe { JS_FreeCString(ctx, @ptrCast(o.ptr)); }
    const db_origin = origin_opt ?? "";

    const arr = JS_NewArray(ctx);
    let idx: u32 = 0;
    let it_node = g_db_registry_head;
    while (it_node != null) {
        const node = it_node.?;
        if (std.mem.eql(u8, node.entry.origin, db_origin)) {
            const info = JS_NewObject(ctx);
            * = unsafe { JS_SetPropertyStr(ctx, info, "name", makeJsString(ctx, node.entry.name)) };
            * = unsafe { JS_SetPropertyStr(ctx, info, "version", jsFloat(@floatFromInt(node.entry.db.getVersion()))) };
            * = JS_SetPropertyUint32(ctx, arr, idx, info);
            idx += 1;
        }
        it_node = node.next;
    }

    settlePromiseAsyncOrSync(ctx, resolving[0], arr);
    JS_FreeValue(ctx, arr);
    JS_FreeValue(ctx, resolving[0]);
    JS_FreeValue(ctx, resolving[1]);
    return promise;
}

@c fn qjs_idb_factory_cmp(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (!webidlRequireArgc(ctx, argc, 2, "IDBFactory", "cmp")) return jsException();
    const alloc = std.heap.c_allocator;
    let a = jsToIdbKey(ctx, alloc, unsafe { argv[0] }) catch |e| {
        return throwIdbError(ctx, e, "First argument is not a valid key.");
    };
    defer a.deinit(alloc);
    let b = jsToIdbKey(ctx, alloc, unsafe { argv[1] }) catch |e| {
        return throwIdbError(ctx, e, "Second argument is not a valid key.");
    };
    defer b.deinit(alloc);
    return jsInt(IDBKey.compare(a, b));
}

// ---------------------------------------------------------------------------
// Registration Entrypoint
// ---------------------------------------------------------------------------

pub fn registerIndexedDBClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // 1. IDBKeyRange
    if (g_idb_key_range_class_id == 0) * = JS_NewClassID(rt, &g_idb_key_range_class_id);
    let kr_def = JSClassDef { class_name: "IDBKeyRange", finalizer: qjs_idb_key_range_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_idb_key_range_class_id, &kr_def);
    webidlRegisterDescriptor(g_idb_key_range_class_id, 0, "IDBKeyRange");
    const kr_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, kr_proto, "lower", qjs_idb_key_range_get_lower, null);
    webidlDefineGetterSetter(ctx, kr_proto, "upper", qjs_idb_key_range_get_upper, null);
    webidlDefineGetterSetter(ctx, kr_proto, "lowerOpen", qjs_idb_key_range_get_lower_open, null);
    webidlDefineGetterSetter(ctx, kr_proto, "upperOpen", qjs_idb_key_range_get_upper_open, null);
    webidlDefineMethod(ctx, kr_proto, "includes", qjs_idb_key_range_includes, 1);
    webidlDefineToStringTag(ctx, kr_proto, "IDBKeyRange");
    JS_SetClassProto(ctx, g_idb_key_range_class_id, JS_DupValue(ctx, kr_proto));
    const kr_ctor = unsafe { JS_NewCFunction2(ctx, qjs_idb_key_range_ctor, "IDBKeyRange", 0, JS_CFUNC_constructor, 0) };
    webidlDefineMethod(ctx, kr_ctor, "only", qjs_idb_key_range_only, 1);
    webidlDefineMethod(ctx, kr_ctor, "lowerBound", qjs_idb_key_range_lower_bound, 1);
    webidlDefineMethod(ctx, kr_ctor, "upperBound", qjs_idb_key_range_upper_bound, 1);
    webidlDefineMethod(ctx, kr_ctor, "bound", qjs_idb_key_range_bound, 2);
    * = JS_SetConstructor(ctx, kr_ctor, kr_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "IDBKeyRange", kr_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, kr_proto);

    // 2. IDBVersionChangeEvent
    if (g_idb_version_change_event_class_id == 0) * = JS_NewClassID(rt, &g_idb_version_change_event_class_id);
    let vce_def = JSClassDef { class_name: "IDBVersionChangeEvent", finalizer: qjs_idb_vce_finalizer, gc_mark: qjs_idb_vce_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_idb_version_change_event_class_id, &vce_def);
    webidlRegisterDescriptor(g_idb_version_change_event_class_id, 0, "IDBVersionChangeEvent");
    const vce_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, vce_proto, "type", qjs_idb_vce_get_type, null);
    webidlDefineGetterSetter(ctx, vce_proto, "oldVersion", qjs_idb_vce_get_old_version, null);
    webidlDefineGetterSetter(ctx, vce_proto, "newVersion", qjs_idb_vce_get_new_version, null);
    webidlDefineGetterSetter(ctx, vce_proto, "target", qjs_idb_vce_get_target, null);
    webidlDefineGetterSetter(ctx, vce_proto, "currentTarget", qjs_idb_vce_get_current_target, null);
    webidlDefineToStringTag(ctx, vce_proto, "IDBVersionChangeEvent");
    JS_SetClassProto(ctx, g_idb_version_change_event_class_id, JS_DupValue(ctx, vce_proto));
    const vce_ctor = unsafe { JS_NewCFunction2(ctx, qjs_idb_vce_ctor, "IDBVersionChangeEvent", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, vce_ctor, vce_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "IDBVersionChangeEvent", vce_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, vce_proto);

    // 3. IDBRequest & IDBOpenDBRequest
    if (g_idb_request_class_id == 0) * = JS_NewClassID(rt, &g_idb_request_class_id);
    let req_def = JSClassDef { class_name: "IDBRequest", finalizer: qjs_idb_request_finalizer, gc_mark: qjs_idb_request_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_idb_request_class_id, &req_def);
    webidlRegisterDescriptor(g_idb_request_class_id, 0, "IDBRequest");
    const req_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, req_proto, "result", qjs_idb_request_get_result, null);
    webidlDefineGetterSetter(ctx, req_proto, "error", qjs_idb_request_get_error, null);
    webidlDefineGetterSetter(ctx, req_proto, "source", qjs_idb_request_get_source, null);
    webidlDefineGetterSetter(ctx, req_proto, "transaction", qjs_idb_request_get_transaction, null);
    webidlDefineGetterSetter(ctx, req_proto, "readyState", qjs_idb_request_get_ready_state, null);
    webidlDefineMethod(ctx, req_proto, "addEventListener", qjs_idb_request_add_listener, 2);
    webidlDefineMethod(ctx, req_proto, "removeEventListener", qjs_idb_request_remove_listener, 2);
    webidlDefineMethod(ctx, req_proto, "dispatchEvent", qjs_idb_request_dispatch_event, 1);
    webidlDefineToStringTag(ctx, req_proto, "IDBRequest");
    JS_SetClassProto(ctx, g_idb_request_class_id, JS_DupValue(ctx, req_proto));
    const req_ctor = unsafe { JS_NewCFunction2(ctx, qjs_idb_request_ctor, "IDBRequest", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, req_ctor, req_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "IDBRequest", req_ctor, JS_PROP_C_W_E); }

    if (g_idb_open_db_request_class_id == 0) * = JS_NewClassID(rt, &g_idb_open_db_request_class_id);
    let open_req_def = JSClassDef { class_name: "IDBOpenDBRequest", finalizer: qjs_idb_request_finalizer, gc_mark: qjs_idb_request_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_idb_open_db_request_class_id, &open_req_def);
    webidlRegisterDescriptor(g_idb_open_db_request_class_id, g_idb_request_class_id, "IDBOpenDBRequest");
    const open_req_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, open_req_proto, req_proto);
    webidlDefineToStringTag(ctx, open_req_proto, "IDBOpenDBRequest");
    JS_SetClassProto(ctx, g_idb_open_db_request_class_id, JS_DupValue(ctx, open_req_proto));
    const open_req_ctor = unsafe { JS_NewCFunction2(ctx, qjs_idb_request_ctor, "IDBOpenDBRequest", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, open_req_ctor, open_req_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "IDBOpenDBRequest", open_req_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, open_req_proto);
    JS_FreeValue(ctx, req_proto);

    // 4. IDBTransaction
    if (g_idb_transaction_class_id == 0) * = JS_NewClassID(rt, &g_idb_transaction_class_id);
    let tx_def = JSClassDef { class_name: "IDBTransaction", finalizer: qjs_idb_tx_finalizer, gc_mark: qjs_idb_tx_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_idb_transaction_class_id, &tx_def);
    webidlRegisterDescriptor(g_idb_transaction_class_id, 0, "IDBTransaction");
    const tx_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, tx_proto, "db", qjs_idb_tx_get_db, null);
    webidlDefineGetterSetter(ctx, tx_proto, "mode", qjs_idb_tx_get_mode, null);
    webidlDefineGetterSetter(ctx, tx_proto, "error", qjs_idb_tx_get_error, null);
    webidlDefineGetterSetter(ctx, tx_proto, "objectStoreNames", qjs_idb_tx_get_store_names, null);
    webidlDefineMethod(ctx, tx_proto, "objectStore", qjs_idb_tx_object_store, 1);
    webidlDefineMethod(ctx, tx_proto, "abort", qjs_idb_tx_abort, 0);
    webidlDefineMethod(ctx, tx_proto, "commit", qjs_idb_tx_commit, 0);
    webidlDefineMethod(ctx, tx_proto, "addEventListener", qjs_idb_tx_add_listener, 2);
    webidlDefineMethod(ctx, tx_proto, "removeEventListener", qjs_idb_tx_remove_listener, 2);
    webidlDefineMethod(ctx, tx_proto, "dispatchEvent", qjs_idb_tx_dispatch_event, 1);
    webidlDefineToStringTag(ctx, tx_proto, "IDBTransaction");
    JS_SetClassProto(ctx, g_idb_transaction_class_id, JS_DupValue(ctx, tx_proto));
    const tx_ctor = unsafe { JS_NewCFunction2(ctx, qjs_idb_tx_ctor, "IDBTransaction", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, tx_ctor, tx_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "IDBTransaction", tx_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, tx_proto);

    // 5. IDBObjectStore
    if (g_idb_object_store_class_id == 0) * = JS_NewClassID(rt, &g_idb_object_store_class_id);
    let st_def = JSClassDef { class_name: "IDBObjectStore", finalizer: qjs_idb_store_finalizer, gc_mark: qjs_idb_store_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_idb_object_store_class_id, &st_def);
    webidlRegisterDescriptor(g_idb_object_store_class_id, 0, "IDBObjectStore");
    const st_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, st_proto, "name", qjs_idb_store_get_name, null);
    webidlDefineGetterSetter(ctx, st_proto, "keyPath", qjs_idb_store_get_key_path, null);
    webidlDefineGetterSetter(ctx, st_proto, "autoIncrement", qjs_idb_store_get_auto_increment, null);
    webidlDefineGetterSetter(ctx, st_proto, "transaction", qjs_idb_store_get_transaction, null);
    webidlDefineGetterSetter(ctx, st_proto, "indexNames", qjs_idb_store_get_index_names, null);
    webidlDefineMethod(ctx, st_proto, "put", qjs_idb_store_put, 1);
    webidlDefineMethod(ctx, st_proto, "add", qjs_idb_store_add, 1);
    webidlDefineMethod(ctx, st_proto, "get", qjs_idb_store_get, 1);
    webidlDefineMethod(ctx, st_proto, "getKey", qjs_idb_store_get_key, 1);
    webidlDefineMethod(ctx, st_proto, "getAll", qjs_idb_store_get_all, 0);
    webidlDefineMethod(ctx, st_proto, "getAllKeys", qjs_idb_store_get_all_keys, 0);
    webidlDefineMethod(ctx, st_proto, "delete", qjs_idb_store_delete, 1);
    webidlDefineMethod(ctx, st_proto, "clear", qjs_idb_store_clear, 0);
    webidlDefineMethod(ctx, st_proto, "count", qjs_idb_store_count, 0);
    webidlDefineMethod(ctx, st_proto, "createIndex", qjs_idb_store_create_index, 2);
    webidlDefineMethod(ctx, st_proto, "deleteIndex", qjs_idb_store_delete_index, 1);
    webidlDefineMethod(ctx, st_proto, "index", qjs_idb_store_index, 1);
    webidlDefineMethod(ctx, st_proto, "openCursor", qjs_idb_store_open_cursor, 0);
    webidlDefineMethod(ctx, st_proto, "openKeyCursor", qjs_idb_store_open_key_cursor, 0);
    webidlDefineToStringTag(ctx, st_proto, "IDBObjectStore");
    JS_SetClassProto(ctx, g_idb_object_store_class_id, JS_DupValue(ctx, st_proto));
    const st_ctor = unsafe { JS_NewCFunction2(ctx, qjs_idb_store_ctor, "IDBObjectStore", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, st_ctor, st_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "IDBObjectStore", st_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, st_proto);

    // 6. IDBIndex
    if (g_idb_index_class_id == 0) * = JS_NewClassID(rt, &g_idb_index_class_id);
    let idx_def = JSClassDef { class_name: "IDBIndex", finalizer: qjs_idb_index_finalizer, gc_mark: qjs_idb_index_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_idb_index_class_id, &idx_def);
    webidlRegisterDescriptor(g_idb_index_class_id, 0, "IDBIndex");
    const idx_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, idx_proto, "name", qjs_idb_index_get_name, null);
    webidlDefineGetterSetter(ctx, idx_proto, "objectStore", qjs_idb_index_get_object_store, null);
    webidlDefineGetterSetter(ctx, idx_proto, "keyPath", qjs_idb_index_get_key_path, null);
    webidlDefineGetterSetter(ctx, idx_proto, "unique", qjs_idb_index_get_unique, null);
    webidlDefineGetterSetter(ctx, idx_proto, "multiEntry", qjs_idb_index_get_multi_entry, null);
    webidlDefineMethod(ctx, idx_proto, "get", qjs_idb_index_get, 1);
    webidlDefineMethod(ctx, idx_proto, "getKey", qjs_idb_index_get_key, 1);
    webidlDefineMethod(ctx, idx_proto, "getAll", qjs_idb_index_get_all, 0);
    webidlDefineMethod(ctx, idx_proto, "getAllKeys", qjs_idb_index_get_all_keys, 0);
    webidlDefineMethod(ctx, idx_proto, "count", qjs_idb_index_count, 0);
    webidlDefineMethod(ctx, idx_proto, "openCursor", qjs_idb_index_open_cursor, 0);
    webidlDefineMethod(ctx, idx_proto, "openKeyCursor", qjs_idb_index_open_key_cursor, 0);
    webidlDefineToStringTag(ctx, idx_proto, "IDBIndex");
    JS_SetClassProto(ctx, g_idb_index_class_id, JS_DupValue(ctx, idx_proto));
    const idx_ctor = unsafe { JS_NewCFunction2(ctx, qjs_idb_index_ctor, "IDBIndex", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, idx_ctor, idx_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "IDBIndex", idx_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, idx_proto);

    // 7. IDBCursor & IDBCursorWithValue
    if (g_idb_cursor_class_id == 0) * = JS_NewClassID(rt, &g_idb_cursor_class_id);
    let cur_def = JSClassDef { class_name: "IDBCursor", finalizer: qjs_idb_cursor_finalizer, gc_mark: qjs_idb_cursor_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_idb_cursor_class_id, &cur_def);
    webidlRegisterDescriptor(g_idb_cursor_class_id, 0, "IDBCursor");
    const cur_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, cur_proto, "source", qjs_idb_cursor_get_source, null);
    webidlDefineGetterSetter(ctx, cur_proto, "direction", qjs_idb_cursor_get_direction, null);
    webidlDefineGetterSetter(ctx, cur_proto, "key", qjs_idb_cursor_get_key, null);
    webidlDefineGetterSetter(ctx, cur_proto, "primaryKey", qjs_idb_cursor_get_primary_key, null);
    webidlDefineGetterSetter(ctx, cur_proto, "request", qjs_idb_cursor_get_request, null);
    webidlDefineMethod(ctx, cur_proto, "advance", qjs_idb_cursor_advance, 1);
    webidlDefineMethod(ctx, cur_proto, "continue", qjs_idb_cursor_continue, 0);
    webidlDefineMethod(ctx, cur_proto, "continuePrimaryKey", qjs_idb_cursor_continue_pk, 2);
    webidlDefineMethod(ctx, cur_proto, "update", qjs_idb_cursor_update, 1);
    webidlDefineMethod(ctx, cur_proto, "delete", qjs_idb_cursor_delete, 0);
    webidlDefineToStringTag(ctx, cur_proto, "IDBCursor");
    JS_SetClassProto(ctx, g_idb_cursor_class_id, JS_DupValue(ctx, cur_proto));
    const cur_ctor = unsafe { JS_NewCFunction2(ctx, qjs_idb_cursor_ctor, "IDBCursor", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, cur_ctor, cur_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "IDBCursor", cur_ctor, JS_PROP_C_W_E); }

    if (g_idb_cursor_with_value_class_id == 0) * = JS_NewClassID(rt, &g_idb_cursor_with_value_class_id);
    let cwv_def = JSClassDef { class_name: "IDBCursorWithValue", finalizer: qjs_idb_cursor_finalizer, gc_mark: qjs_idb_cursor_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_idb_cursor_with_value_class_id, &cwv_def);
    webidlRegisterDescriptor(g_idb_cursor_with_value_class_id, g_idb_cursor_class_id, "IDBCursorWithValue");
    const cwv_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, cwv_proto, cur_proto);
    webidlDefineGetterSetter(ctx, cwv_proto, "value", qjs_idb_cursor_get_value, null);
    webidlDefineToStringTag(ctx, cwv_proto, "IDBCursorWithValue");
    JS_SetClassProto(ctx, g_idb_cursor_with_value_class_id, JS_DupValue(ctx, cwv_proto));
    const cwv_ctor = unsafe { JS_NewCFunction2(ctx, qjs_idb_cursor_ctor, "IDBCursorWithValue", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, cwv_ctor, cwv_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "IDBCursorWithValue", cwv_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, cwv_proto);
    JS_FreeValue(ctx, cur_proto);

    // 8. IDBDatabase
    if (g_idb_database_class_id == 0) * = JS_NewClassID(rt, &g_idb_database_class_id);
    let db_def = JSClassDef { class_name: "IDBDatabase", finalizer: qjs_idb_db_finalizer, gc_mark: qjs_idb_db_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_idb_database_class_id, &db_def);
    webidlRegisterDescriptor(g_idb_database_class_id, 0, "IDBDatabase");
    const db_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, db_proto, "name", qjs_idb_db_get_name, null);
    webidlDefineGetterSetter(ctx, db_proto, "version", qjs_idb_db_get_version, null);
    webidlDefineGetterSetter(ctx, db_proto, "objectStoreNames", qjs_idb_db_get_store_names, null);
    webidlDefineMethod(ctx, db_proto, "createObjectStore", qjs_idb_db_create_object_store, 1);
    webidlDefineMethod(ctx, db_proto, "deleteObjectStore", qjs_idb_db_delete_object_store, 1);
    webidlDefineMethod(ctx, db_proto, "transaction", qjs_idb_db_transaction, 1);
    webidlDefineMethod(ctx, db_proto, "close", qjs_idb_db_close, 0);
    webidlDefineMethod(ctx, db_proto, "addEventListener", qjs_idb_db_add_listener, 2);
    webidlDefineMethod(ctx, db_proto, "removeEventListener", qjs_idb_db_remove_listener, 2);
    webidlDefineMethod(ctx, db_proto, "dispatchEvent", qjs_idb_db_dispatch_event, 1);
    webidlDefineToStringTag(ctx, db_proto, "IDBDatabase");
    JS_SetClassProto(ctx, g_idb_database_class_id, JS_DupValue(ctx, db_proto));
    const db_ctor = unsafe { JS_NewCFunction2(ctx, qjs_idb_db_ctor, "IDBDatabase", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, db_ctor, db_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "IDBDatabase", db_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, db_proto);

    // 9. IDBFactory & global.indexedDB
    if (g_idb_factory_class_id == 0) * = JS_NewClassID(rt, &g_idb_factory_class_id);
    let fac_def = JSClassDef { class_name: "IDBFactory", finalizer: qjs_idb_factory_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_idb_factory_class_id, &fac_def);
    webidlRegisterDescriptor(g_idb_factory_class_id, 0, "IDBFactory");
    const fac_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, fac_proto, "open", qjs_idb_factory_open, 1);
    webidlDefineMethod(ctx, fac_proto, "deleteDatabase", qjs_idb_factory_delete_db, 1);
    webidlDefineMethod(ctx, fac_proto, "databases", qjs_idb_factory_databases, 0);
    webidlDefineMethod(ctx, fac_proto, "cmp", qjs_idb_factory_cmp, 2);
    webidlDefineToStringTag(ctx, fac_proto, "IDBFactory");
    JS_SetClassProto(ctx, g_idb_factory_class_id, JS_DupValue(ctx, fac_proto));
    const fac_ctor = unsafe { JS_NewCFunction2(ctx, qjs_idb_factory_ctor, "IDBFactory", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, fac_ctor, fac_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "IDBFactory", fac_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, fac_proto);

    const idb_inst = JS_NewObjectClass(ctx, g_idb_factory_class_id);
    if (!jsIsException(idb_inst)) {
        // QuickJS opaque state freed by qjs_idb_factory_finalizer
        let fdata = unsafe { std.heap.c_allocator.create(FactoryData) } catch null;
        if (fd := fdata) {
            fd.* = FactoryData { dummy: 0 };
            unsafe { * = JS_SetOpaque(idb_inst, @ptrCast(fd)); }
        }
        unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "indexedDB", idb_inst, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE); }
    }
}
