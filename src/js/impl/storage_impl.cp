// src/js/impl/storage_impl.cp
// Native CP implementation for Web Storage (Storage, localStorage, sessionStorage)

import { OwnedBytes, ManagedVec } from "cap:col";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSClassExoticMethods,
    JSPropertyDescriptor,
    JSPropertyEnum,
    JSValue,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_SetClassProto,
    JS_SetConstructor,
    JS_DefinePropertyValueStr,
    JS_AtomToCStringLen,
    JS_NewCFunction2,
    JS_CFUNC_constructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_ToInt32,
    js_malloc,
    JS_PROP_C_W_E,
    JS_PROP_WRITABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_CONFIGURABLE,
    jsInt,
    jsNewString,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsException,
} from "../qjs_engine.cp";
import {
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

@c {
    fn JS_NewAtomLen(ctx: *JSContext, str: [*c]const u8, len: usize): u32;
    fn JS_AtomToValue(ctx: *JSContext, atom: u32): JSValue;
}

pub let g_storage_class_id: u32 = 0;

const STORAGE_QUOTA_BYTES: usize = 5 * 1024 * 1024;
const JS_TAG_SYMBOL_VAL: i64 = -8;

struct StorageEntry {
    key: OwnedBytes;
    val: OwnedBytes;
}

struct StorageData {
    entries: ManagedVec<StorageEntry>;
    total_bytes: usize;
}

fn isSymbolAtom(ctx: *JSContext, atom: u32): bool {
    const val = JS_AtomToValue(ctx, atom);
    const is_sym = val.tag == JS_TAG_SYMBOL_VAL;
    JS_FreeValue(ctx, val);
    return is_sym;
}

fn isStorageProtoProp(k: []const u8): bool {
    if (std.mem.eql(u8, k, "length")) return true;
    if (std.mem.eql(u8, k, "key")) return true;
    if (std.mem.eql(u8, k, "getItem")) return true;
    if (std.mem.eql(u8, k, "setItem")) return true;
    if (std.mem.eql(u8, k, "removeItem")) return true;
    if (std.mem.eql(u8, k, "clear")) return true;
    return false;
}

fn storageFindIndex(data: *const StorageData, k: []const u8): usize? {
    let i: usize = 0;
    while (i < data.entries.items.len) : (i += 1) {
        if (std.mem.eql(u8, data.entries.items[i].key.asSlice(), k)) {
            return i;
        }
    }
    return null;
}

fn storageSetItemInternal(ctx: *JSContext, data: *StorageData, k: []const u8, v: []const u8): bool {
    const alloc = std.heap.c_allocator;
    const existing_idx = storageFindIndex(data, k);
    let new_total: usize = data.total_bytes + v.len;
    if (idx := existing_idx) {
        new_total = data.total_bytes - data.entries.items[idx].val.length() + v.len;
    }

    if (new_total > STORAGE_QUOTA_BYTES) {
        const prefix = "Failed to execute 'setItem' on 'Storage': Setting the value of '";
        const suffix = "' exceeded the quota.";
        let msg_buf = OwnedBytes.init(alloc);
        msg_buf.appendSlice(prefix) catch {
            * = webidlThrowDOMException(ctx, "Setting the value exceeded the quota.", "QuotaExceededError");
            return false;
        };
        msg_buf.appendSlice(k) catch {
            * = webidlThrowDOMException(ctx, "Setting the value exceeded the quota.", "QuotaExceededError");
            return false;
        };
        msg_buf.appendSlice(suffix) catch {
            * = webidlThrowDOMException(ctx, "Setting the value exceeded the quota.", "QuotaExceededError");
            return false;
        };
        * = webidlThrowDOMException(ctx, msg_buf.asSlice(), "QuotaExceededError");
        return false;
    }

    if (idx := existing_idx) {
        let v_copy = OwnedBytes.fromSlice(alloc, v) catch {
            * = webidlThrowDOMException(ctx, "Out of memory", "QuotaExceededError");
            return false;
        };
        data.entries.items[idx].val.deinit();
        data.entries.items[idx].val = move v_copy;
        data.total_bytes = new_total;
        return true;
    }

    let k_copy = OwnedBytes.fromSlice(alloc, k) catch {
        * = webidlThrowDOMException(ctx, "Out of memory", "QuotaExceededError");
        return false;
    };
    let v_copy2 = OwnedBytes.fromSlice(alloc, v) catch {
        * = webidlThrowDOMException(ctx, "Out of memory", "QuotaExceededError");
        return false;
    };

    data.entries.push(StorageEntry { key: move k_copy, val: move v_copy2 }) catch {
        * = webidlThrowDOMException(ctx, "Out of memory", "QuotaExceededError");
        return false;
    };
    data.total_bytes = new_total;
    return true;
}

fn storageRemoveItemInternal(data: *StorageData, k: []const u8) {
    if (idx := storageFindIndex(data, k)) {
        const removed_len = data.entries.items[idx].val.length();
        data.entries.items[idx].key.deinit();
        data.entries.items[idx].val.deinit();
        * = data.entries.orderedRemove(idx);
        data.total_bytes -= removed_len;
    }
}

fn storageClearInternal(data: *StorageData) {
    for (*entry of data.entries.items) {
        entry.key.deinit();
        entry.val.deinit();
    }
    data.entries.clearRetainingCapacity();
    data.total_bytes = 0;
}

@c fn qjs_storage_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_storage_class_id)) {
        const data = unsafe { @as(*StorageData, @ptrCast(ptr)) };
        for (*entry of data.entries.items) {
            entry.key.deinit();
            entry.val.deinit();
        }
        data.entries.deinit();
        // QuickJS opaque StorageData is heap-allocated and released in GC finalizer
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_storage_get_own_property(ctx: *JSContext, desc: (*JSPropertyDescriptor)?, obj: JSValue, prop: u32): i32 {
    if (isSymbolAtom(ctx, prop)) return 0;
    const ptr = JS_GetOpaque(obj, g_storage_class_id);
    if (ptr == null) return 0;
    const data = unsafe { @as(*const StorageData, @ptrCast(ptr.?)) };

    let klen: usize = 0;
    const kcstr = JS_AtomToCStringLen(ctx, &klen, prop);
    if (kcstr == null) return 0;
    defer JS_FreeCString(ctx, kcstr);
    const k = unsafe { kcstr.?[0..klen] };

    if (isStorageProtoProp(k)) return 0;

    if (idx := storageFindIndex(data, k)) {
        if (d := desc) {
            d.flags = JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE;
            d.value = jsNewString(ctx, data.entries.items[idx].val.asSlice());
            d.getter = jsUndefined();
            d.setter = jsUndefined();
        }
        return 1;
    }
    return 0;
}

@c fn qjs_storage_get_own_property_names(ctx: *JSContext, ptab: *([*]JSPropertyEnum!?), plen: *u32, obj: JSValue): i32 {
    const ptr = JS_GetOpaque(obj, g_storage_class_id);
    if (ptr == null) {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    }
    const data = unsafe { @as(*const StorageData, @ptrCast(ptr.?)) };
    const n: u32 = @as(u32, @intCast(data.entries.items.len));
    unsafe { plen.* = n; }
    if (n == 0) {
        unsafe { ptab.* = null; }
        return 0;
    }
    const tab_ptr = js_malloc(ctx, @sizeOf(JSPropertyEnum) * @as(usize, n));
    if (tab_ptr == null) {
        unsafe { plen.* = 0; ptab.* = null; }
        return -1;
    }
    let tab = unsafe { @as([*]JSPropertyEnum, @ptrCast(tab_ptr.?)) };
    let i: u32 = 0;
    while (i < n) : (i += 1) {
        const key_slice = data.entries.items[@as(usize, i)].key.asSlice();
        unsafe {
            tab[i] = JSPropertyEnum {
                is_enumerable: true,
                atom: JS_NewAtomLen(ctx, @ptrCast(key_slice.ptr), key_slice.len),
            };
        }
    }
    unsafe { ptab.* = tab; }
    return 0;
}

@c fn qjs_storage_set_property(ctx: *JSContext, obj: JSValue, atom: u32, value: JSValue, receiver: JSValue, flags: i32): i32 {
    * = receiver;
    * = flags;
    if (isSymbolAtom(ctx, atom)) return 1;
    const ptr = JS_GetOpaque(obj, g_storage_class_id);
    if (ptr == null) return 0;
    const data = unsafe { @as(*StorageData, @ptrCast(ptr.?)) };

    let klen: usize = 0;
    const kcstr = JS_AtomToCStringLen(ctx, &klen, atom);
    if (kcstr == null) return -1;
    defer JS_FreeCString(ctx, kcstr);
    const k = unsafe { kcstr.?[0..klen] };

    let vlen: usize = 0;
    const vcstr = JS_ToCStringLen2(ctx, &vlen, value, 0);
    if (vcstr == null) return -1;
    defer JS_FreeCString(ctx, vcstr);
    const v = unsafe { vcstr.?[0..vlen] };

    if (!storageSetItemInternal(ctx, data, k, v)) return -1;
    return 1;
}

@c fn qjs_storage_define_own_property(
    ctx: *JSContext,
    this_obj: JSValue,
    prop: u32,
    val: JSValue,
    getter: JSValue,
    setter: JSValue,
    flags: i32,
): i32 {
    * = flags;
    if (isSymbolAtom(ctx, prop)) return 0;
    if (!jsIsUndefined(getter) || !jsIsUndefined(setter)) return 0;
    const ptr = JS_GetOpaque(this_obj, g_storage_class_id);
    if (ptr == null) return 0;
    const data = unsafe { @as(*StorageData, @ptrCast(ptr.?)) };

    let klen: usize = 0;
    const kcstr = JS_AtomToCStringLen(ctx, &klen, prop);
    if (kcstr == null) return -1;
    defer JS_FreeCString(ctx, kcstr);
    const k = unsafe { kcstr.?[0..klen] };

    let vlen: usize = 0;
    const vcstr = JS_ToCStringLen2(ctx, &vlen, val, 0);
    if (vcstr == null) return -1;
    defer JS_FreeCString(ctx, vcstr);
    const v = unsafe { vcstr.?[0..vlen] };

    if (!storageSetItemInternal(ctx, data, k, v)) return -1;
    return 1;
}

@c fn qjs_storage_delete_property(ctx: *JSContext, obj: JSValue, prop: u32): i32 {
    if (isSymbolAtom(ctx, prop)) return 1;
    const ptr = JS_GetOpaque(obj, g_storage_class_id);
    if (ptr == null) return 1;
    const data = unsafe { @as(*StorageData, @ptrCast(ptr.?)) };

    let klen: usize = 0;
    const kcstr = JS_AtomToCStringLen(ctx, &klen, prop);
    if (kcstr == null) return 1;
    defer JS_FreeCString(ctx, kcstr);
    const k = unsafe { kcstr.?[0..klen] };

    storageRemoveItemInternal(data, k);
    return 1;
}

let STORAGE_EXOTIC: JSClassExoticMethods = JSClassExoticMethods {
    get_own_property: qjs_storage_get_own_property,
    get_own_property_names: qjs_storage_get_own_property_names,
    delete_property: unsafe { @ptrCast(@constCast(&qjs_storage_delete_property)) },
    define_own_property: unsafe { @ptrCast(@constCast(&qjs_storage_define_own_property)) },
    has_property: null,
    get_property: null,
    set_property: unsafe { @ptrCast(@constCast(&qjs_storage_set_property)) },
};

fn createStorageInstance(ctx: *JSContext): JSValue {
    const alloc = std.heap.c_allocator;
    // QuickJS opaque StorageData is heap-allocated and released in qjs_storage_finalizer
    let data = unsafe { alloc.create(StorageData) } catch return jsException();
    data.* = StorageData {
        entries: ManagedVec<StorageEntry>.init(alloc),
        total_bytes: 0,
    };
    const obj = JS_NewObjectClass(ctx, g_storage_class_id);
    if (jsIsException(obj)) {
        unsafe { alloc.destroy(data); }
        return obj;
    }
    * = JS_SetOpaque(obj, data);
    return obj;
}

@c fn qjs_storage_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return createStorageInstance(ctx);
}

@c fn qjs_storage_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_storage_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const StorageData, @ptrCast(ptr.?)) };
    return jsInt(@as(i32, @intCast(data.entries.items.len)));
}

@c fn qjs_storage_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_storage_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const StorageData, @ptrCast(ptr.?)) };
    let idx: i32 = 0;
    if (argc >= 1) {
        if (JS_ToInt32(ctx, &idx, unsafe { argv[0] }) < 0) return jsException();
    }
    if (idx < 0 || @as(usize, @intCast(idx)) >= data.entries.items.len) {
        return jsNull();
    }
    return jsNewString(ctx, data.entries.items[@as(usize, @intCast(idx))].key.asSlice());
}

@c fn qjs_storage_get_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_storage_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const StorageData, @ptrCast(ptr.?)) };

    let k: []const u8 = "undefined";
    let kcstr: [*]const u8!? = null;
    let klen: usize = 0;
    if (argc >= 1) {
        kcstr = JS_ToCStringLen2(ctx, &klen, unsafe { argv[0] }, 0);
        if (kcstr == null) return jsException();
        k = unsafe { kcstr.?[0..klen] };
    }
    defer if (kcstr != null) JS_FreeCString(ctx, kcstr);

    if (idx := storageFindIndex(data, k)) {
        return jsNewString(ctx, data.entries.items[idx].val.asSlice());
    }
    return jsNull();
}

@c fn qjs_storage_set_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_storage_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*StorageData, @ptrCast(ptr.?)) };

    let k: []const u8 = "undefined";
    let kcstr: [*]const u8!? = null;
    let klen: usize = 0;
    if (argc >= 1) {
        kcstr = JS_ToCStringLen2(ctx, &klen, unsafe { argv[0] }, 0);
        if (kcstr == null) return jsException();
        k = unsafe { kcstr.?[0..klen] };
    }
    defer if (kcstr != null) JS_FreeCString(ctx, kcstr);

    let v: []const u8 = "undefined";
    let vcstr: [*]const u8!? = null;
    let vlen: usize = 0;
    if (argc >= 2) {
        vcstr = JS_ToCStringLen2(ctx, &vlen, unsafe { argv[1] }, 0);
        if (vcstr == null) return jsException();
        v = unsafe { vcstr.?[0..vlen] };
    }
    defer if (vcstr != null) JS_FreeCString(ctx, vcstr);

    if (!storageSetItemInternal(ctx, data, k, v)) return jsException();
    return jsUndefined();
}

@c fn qjs_storage_remove_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_storage_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*StorageData, @ptrCast(ptr.?)) };

    let k: []const u8 = "undefined";
    let kcstr: [*]const u8!? = null;
    let klen: usize = 0;
    if (argc >= 1) {
        kcstr = JS_ToCStringLen2(ctx, &klen, unsafe { argv[0] }, 0);
        if (kcstr == null) return jsException();
        k = unsafe { kcstr.?[0..klen] };
    }
    defer if (kcstr != null) JS_FreeCString(ctx, kcstr);

    storageRemoveItemInternal(data, k);
    return jsUndefined();
}

@c fn qjs_storage_clear(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_storage_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*StorageData, @ptrCast(ptr.?)) };
    storageClearInternal(data);
    return jsUndefined();
}

pub fn registerStorageClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    if (g_storage_class_id == 0) * = JS_NewClassID(rt, &g_storage_class_id);
    let storage_def = JSClassDef {
        class_name: "Storage",
        finalizer: qjs_storage_finalizer,
        gc_mark: null,
        call_fn: null,
        exotic: unsafe { @ptrCast(&STORAGE_EXOTIC) },
    };
    * = JS_NewClass(rt, g_storage_class_id, &storage_def);
    webidlRegisterDescriptor(g_storage_class_id, 0, "Storage");

    const proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, proto, "length", qjs_storage_get_length, null);
    webidlDefineMethod(ctx, proto, "key", qjs_storage_key, 1);
    webidlDefineMethod(ctx, proto, "getItem", qjs_storage_get_item, 1);
    webidlDefineMethod(ctx, proto, "setItem", qjs_storage_set_item, 2);
    webidlDefineMethod(ctx, proto, "removeItem", qjs_storage_remove_item, 1);
    webidlDefineMethod(ctx, proto, "clear", qjs_storage_clear, 0);
    webidlDefineToStringTag(ctx, proto, "Storage");

    JS_SetClassProto(ctx, g_storage_class_id, JS_DupValue(ctx, proto));
    const ctor = unsafe { JS_NewCFunction2(ctx, qjs_storage_ctor, "Storage", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ctor, proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "Storage", ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, proto);

    const local_st = createStorageInstance(ctx);
    if (!jsIsException(local_st)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "localStorage", local_st, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE); }
    }
    const session_st = createStorageInstance(ctx);
    if (!jsIsException(session_st)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "sessionStorage", session_st, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE); }
    }
}
