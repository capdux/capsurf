// src/js/impl/collections_impl.cp
// Native CP implementation for DOMTokenList (Phase 1325A)

import { OwnedBytes, ManagedVec } from "cap:col";

import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSClassExoticMethods,
    JSPropertyDescriptor,
    JSPropertyEnum,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_SetClassProto,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_GetProperty,
    JS_SetPropertyStr,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_ValueToAtom,
    JS_FreeAtom,
    JS_NewCFunction2,
    JS_CFUNC_constructor,
    JS_Call,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_NewAtomUInt32,
    JS_AtomToCStringLen,
    JS_ToInt32,
    JS_GetException,
    JS_IsFunction,
    js_malloc,
    JS_PROP_C_W_E,
    JS_PROP_ENUMERABLE,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    jsInt,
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

pub let g_domtokenlist_class_id: u32 = 0;

struct DomTokenListData {
    getter: JSValue;
    setter: JSValue;
    supported_set: JSValue;
}

@c fn qjs_dtl_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_domtokenlist_class_id)) {
        const data = unsafe { @as(*DomTokenListData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.getter);
        JS_FreeValueRT(rt, data.setter);
        JS_FreeValueRT(rt, data.supported_set);
        // QuickJS opaque state object released by GC finalizer.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_dtl_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_domtokenlist_class_id)) {
        const data = unsafe { @as(*DomTokenListData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.getter, mark_func);
        JS_MarkValue(rt, data.setter, mark_func);
        JS_MarkValue(rt, data.supported_set, mark_func);
    }
}

fn dtlCallGetterOwned(ctx: *JSContext, data: *const DomTokenListData): OwnedBytes {
    const alloc = std.heap.c_allocator;
    let out = OwnedBytes.init(alloc);
    if (jsIsUndefined(data.getter) || jsIsNull(data.getter)) {
        return out;
    }
    let dummy: [1]JSValue = [jsUndefined()];
    const res = JS_Call(ctx, data.getter, jsUndefined(), 0, unsafe { @ptrCast(&dummy[0]) });
    if (jsIsException(res)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return out;
    }
    defer JS_FreeValue(ctx, res);
    if (jsIsNull(res) || jsIsUndefined(res)) {
        return out;
    }
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, res, 0);
    if (cstr == null || len == 0) {
        if (cstr != null) JS_FreeCString(ctx, cstr);
        return out;
    }
    defer JS_FreeCString(ctx, cstr);
    out.appendSlice(unsafe { cstr.?[0..len] }) catch {};
    return out;
}

fn dtlCallSetter(ctx: *JSContext, data: *const DomTokenListData, val_str: []const u8) {
    if (jsIsUndefined(data.setter) || jsIsNull(data.setter)) return;
    let args: [1]JSValue = [jsNewString(ctx, val_str)];
    const res = JS_Call(ctx, data.setter, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, args[0]);
    JS_FreeValue(ctx, res);
}

fn isHtmlSpace(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0C;
}

fn dtlParseTokens(raw: []const u8, list: *ManagedVec<[]const u8>) {
    let i: usize = 0;
    while (i < raw.len) {
        while (i < raw.len && isHtmlSpace(raw[i])) i += 1;
        if (i >= raw.len) break;
        const start = i;
        while (i < raw.len && !isHtmlSpace(raw[i])) i += 1;
        const tok = raw[start..i];
        let dup = false;
        for (existing of list.items) {
            if (std.mem.eql(u8, existing, tok)) {
                dup = true;
                break;
            }
        }
        if (!dup) {
            list.push(tok) catch {};
        }
    }
}

fn dtlSerializeAndSet(ctx: *JSContext, data: *const DomTokenListData, tokens: []const []const u8) {
    if (tokens.len == 0) {
        dtlCallSetter(ctx, data, "");
        return;
    }
    let out = OwnedBytes.init(std.heap.c_allocator);
    defer out.deinit();
    let i: usize = 0;
    while (i < tokens.len) : (i += 1) {
        if (i > 0) out.appendByte(' ') catch return;
        out.appendSlice(tokens[i]) catch return;
    }
    dtlCallSetter(ctx, data, out.asSlice());
}

fn validateDomTokenOwned(ctx: *JSContext, val: JSValue): OwnedBytes? {
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (cstr == null) return null;
    defer JS_FreeCString(ctx, cstr);
    const s = unsafe { cstr.?[0..len] };
    if (s.len == 0) {
        * = webidlThrowDOMException(ctx, "The token provided must not be empty.", "SyntaxError");
        return null;
    }
    for (c of s) {
        if (isHtmlSpace(c)) {
            * = webidlThrowDOMException(ctx, "The token provided contains HTML space characters, which are not valid in tokens.", "InvalidCharacterError");
            return null;
        }
    }
    return OwnedBytes.fromSlice(std.heap.c_allocator, s) catch return null;
}

fn parseArrayIndexAtom(ctx: *JSContext, atom: u32): usize? {
    let len: usize = 0;
    const cstr = JS_AtomToCStringLen(ctx, &len, atom);
    if (cstr == null) return null;
    defer JS_FreeCString(ctx, cstr);
    const s = unsafe { cstr.?[0..len] };
    if (s.len == 0) return null;
    if (s.len > 1 && s[0] == '0') return null;
    for (c of s) {
        if (c < '0' || c > '9') return null;
    }
    return std.fmt.parseInt(usize, s, 10) catch null;
}

@c fn qjs_dtl_get_own_property(ctx: *JSContext, desc: (*JSPropertyDescriptor)?, obj: JSValue, prop: u32): i32 {
    const idx = parseArrayIndexAtom(ctx, prop) orelse return 0;
    const ptr = JS_GetOpaque(obj, g_domtokenlist_class_id);
    if (ptr == null) return 0;
    const data = unsafe { @as(*const DomTokenListData, @ptrCast(ptr.?)) };
    let raw = dtlCallGetterOwned(ctx, data);
    defer raw.deinit();
    let list = ManagedVec<[]const u8>.init(std.heap.c_allocator);
    defer list.deinit();
    dtlParseTokens(raw.asSlice(), &list);
    if (idx >= list.items.len) return 0;
    if (d := desc) {
        d.flags = JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE;
        d.value = jsNewString(ctx, list.items[idx]);
        d.getter = jsUndefined();
        d.setter = jsUndefined();
    }
    return 1;
}

@c fn qjs_dtl_get_own_property_names(ctx: *JSContext, ptab: *([*]JSPropertyEnum!?), plen: *u32, obj: JSValue): i32 {
    const ptr = JS_GetOpaque(obj, g_domtokenlist_class_id);
    if (ptr == null) {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    }
    const data = unsafe { @as(*const DomTokenListData, @ptrCast(ptr.?)) };
    let raw = dtlCallGetterOwned(ctx, data);
    defer raw.deinit();
    let list = ManagedVec<[]const u8>.init(std.heap.c_allocator);
    defer list.deinit();
    dtlParseTokens(raw.asSlice(), &list);
    const n: u32 = @as(u32, @intCast(list.items.len));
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
        unsafe {
            tab[i] = JSPropertyEnum {
                is_enumerable: true,
                atom: JS_NewAtomUInt32(ctx, i),
            };
        }
    }
    unsafe { ptab.* = tab; }
    return 0;
}

let DTL_EXOTIC: JSClassExoticMethods = JSClassExoticMethods {
    get_own_property: qjs_dtl_get_own_property,
    get_own_property_names: qjs_dtl_get_own_property_names,
    delete_property: null,
    define_own_property: null,
    has_property: null,
    get_property: null,
    set_property: null,
};

@c fn qjs_dtl_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    if (argc < 2 || !JS_IsFunction(ctx, unsafe { argv[0] }) || !JS_IsFunction(ctx, unsafe { argv[1] })) {
        return webidlThrowTypeError(ctx, "Illegal constructor");
    }
    const alloc = std.heap.c_allocator;
    // QuickJS opaque state object released by GC finalizer (`qjs_dtl_finalizer`).
    let data = unsafe { alloc.create(DomTokenListData) } catch return jsException();
    data.* = DomTokenListData {
        getter: if (argc >= 1) JS_DupValue(ctx, unsafe { argv[0] }) else jsUndefined(),
        setter: if (argc >= 2) JS_DupValue(ctx, unsafe { argv[1] }) else jsUndefined(),
        supported_set: if (argc >= 3) JS_DupValue(ctx, unsafe { argv[2] }) else jsUndefined(),
    };
    const obj = JS_NewObjectClass(ctx, g_domtokenlist_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, data.getter);
        JS_FreeValue(ctx, data.setter);
        JS_FreeValue(ctx, data.supported_set);
        unsafe { alloc.destroy(data); }
        return obj;
    }
    * = JS_SetOpaque(obj, data);
    return obj;
}

@c fn qjs_dtl_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_domtokenlist_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const DomTokenListData, @ptrCast(ptr.?)) };
    let raw = dtlCallGetterOwned(ctx, data);
    defer raw.deinit();
    let list = ManagedVec<[]const u8>.init(std.heap.c_allocator);
    defer list.deinit();
    dtlParseTokens(raw.asSlice(), &list);
    return jsInt(@as(i32, @intCast(list.items.len)));
}

@c fn qjs_dtl_get_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_domtokenlist_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const DomTokenListData, @ptrCast(ptr.?)) };
    let raw = dtlCallGetterOwned(ctx, data);
    defer raw.deinit();
    return jsNewString(ctx, raw.asSlice());
}

@c fn qjs_dtl_set_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_domtokenlist_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const DomTokenListData, @ptrCast(ptr.?)) };
    if (argc < 1 || jsIsNull(unsafe { argv[0] }) || jsIsUndefined(unsafe { argv[0] })) {
        dtlCallSetter(ctx, data, "");
        return jsUndefined();
    }
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (cstr == null) return jsException();
    defer JS_FreeCString(ctx, cstr);
    dtlCallSetter(ctx, data, unsafe { cstr.?[0..len] });
    return jsUndefined();
}

@c fn qjs_dtl_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_domtokenlist_class_id);
    if (ptr == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'item' on 'DOMTokenList': 1 argument required, but only 0 present.");
    const data = unsafe { @as(*const DomTokenListData, @ptrCast(ptr.?)) };
    let idx: i32 = 0;
    if (argc >= 1) * = JS_ToInt32(ctx, &idx, unsafe { argv[0] });
    if (idx < 0) return jsNull();
    let raw = dtlCallGetterOwned(ctx, data);
    defer raw.deinit();
    let list = ManagedVec<[]const u8>.init(std.heap.c_allocator);
    defer list.deinit();
    dtlParseTokens(raw.asSlice(), &list);
    const uidx = @as(usize, @intCast(idx));
    if (uidx >= list.items.len) return jsNull();
    return jsNewString(ctx, list.items[uidx]);
}

@c fn qjs_dtl_contains(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_domtokenlist_class_id);
    if (ptr == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'contains' on 'DOMTokenList': 1 argument required, but only 0 present.");
    const data = unsafe { @as(*const DomTokenListData, @ptrCast(ptr.?)) };
    let t_len: usize = 0;
    const t_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const t_ptr = JS_ToCStringLen2(ctx, &t_len, t_val, 0);
    if (t_ptr == null) return jsException();
    defer JS_FreeCString(ctx, t_ptr);
    const tok = unsafe { t_ptr.?[0..t_len] };

    let raw = dtlCallGetterOwned(ctx, data);
    defer raw.deinit();
    let list = ManagedVec<[]const u8>.init(std.heap.c_allocator);
    defer list.deinit();
    dtlParseTokens(raw.asSlice(), &list);
    for (item of list.items) {
        if (std.mem.eql(u8, item, tok)) return jsBool(true);
    }
    return jsBool(false);
}

@c fn qjs_dtl_add(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_domtokenlist_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const DomTokenListData, @ptrCast(ptr.?)) };
    const alloc = std.heap.c_allocator;

    let validated = ManagedVec<[]u8>.init(alloc);
    defer {
        for (v of validated.items) {
            unsafe { alloc.free(v); }
        }
        validated.deinit();
    }
    let i: usize = 0;
    while (i < @as(usize, @intCast(argc))) : (i += 1) {
        let sob = validateDomTokenOwned(ctx, unsafe { argv[i] }) orelse return jsException();
        const s = sob.toOwnedSlice() catch { sob.deinit(); return jsException(); };
        validated.push(s) catch { unsafe { alloc.free(s); } return jsException(); };
    }

    let raw = dtlCallGetterOwned(ctx, data);
    defer raw.deinit();
    let list = ManagedVec<[]const u8>.init(alloc);
    defer list.deinit();
    dtlParseTokens(raw.asSlice(), &list);

    if (validated.items.len == 0) {
        const el_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_el") };
        const attr_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_attr") };
        defer JS_FreeValue(ctx, el_v);
        defer JS_FreeValue(ctx, attr_v);
        if (el_v.tag == JS_TAG_OBJECT && !jsIsUndefined(attr_v)) {
            const has_fn = unsafe { JS_GetPropertyStr(ctx, el_v, "hasAttribute") };
            defer JS_FreeValue(ctx, has_fn);
            if (!jsIsUndefined(has_fn)) {
                let args: [1]JSValue = [attr_v];
                const hr = JS_Call(ctx, has_fn, el_v, 1, unsafe { @ptrCast(&args[0]) });
                const has_attr = jsToBool(ctx, hr);
                JS_FreeValue(ctx, hr);
                if (has_attr) dtlSerializeAndSet(ctx, data, list.items);
            }
        }
        return jsUndefined();
    }

    for (v of validated.items) {
        let found = false;
        for (item of list.items) {
            if (std.mem.eql(u8, item, v)) { found = true; break; }
        }
        if (!found) list.push(v) catch {};
    }
    dtlSerializeAndSet(ctx, data, list.items);
    return jsUndefined();
}

@c fn qjs_dtl_remove(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_domtokenlist_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const DomTokenListData, @ptrCast(ptr.?)) };
    const alloc = std.heap.c_allocator;

    let validated = ManagedVec<[]u8>.init(alloc);
    defer {
        for (v of validated.items) {
            unsafe { alloc.free(v); }
        }
        validated.deinit();
    }
    let i: usize = 0;
    while (i < @as(usize, @intCast(argc))) : (i += 1) {
        let sob = validateDomTokenOwned(ctx, unsafe { argv[i] }) orelse return jsException();
        const s = sob.toOwnedSlice() catch { sob.deinit(); return jsException(); };
        validated.push(s) catch { unsafe { alloc.free(s); } return jsException(); };
    }

    const el_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_el") };
    const attr_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_attr") };
    defer JS_FreeValue(ctx, el_v);
    defer JS_FreeValue(ctx, attr_v);
    if (el_v.tag == JS_TAG_OBJECT && !jsIsUndefined(attr_v)) {
        const get_fn = unsafe { JS_GetPropertyStr(ctx, el_v, "getAttribute") };
        defer JS_FreeValue(ctx, get_fn);
        if (!jsIsUndefined(get_fn)) {
            let args: [1]JSValue = [attr_v];
            const gr = JS_Call(ctx, get_fn, el_v, 1, unsafe { @ptrCast(&args[0]) });
            const is_null = jsIsNull(gr);
            JS_FreeValue(ctx, gr);
            if (is_null) return jsUndefined();
        }
    }

    let raw = dtlCallGetterOwned(ctx, data);
    defer raw.deinit();
    let list = ManagedVec<[]const u8>.init(alloc);
    defer list.deinit();
    dtlParseTokens(raw.asSlice(), &list);

    for (v of validated.items) {
        let j: usize = 0;
        while (j < list.items.len) {
            if (std.mem.eql(u8, list.items[j], v)) {
                * = list.orderedRemove(j);
            } else {
                j += 1;
            }
        }
    }
    dtlSerializeAndSet(ctx, data, list.items);
    return jsUndefined();
}

@c fn qjs_dtl_toggle(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_domtokenlist_class_id);
    if (ptr == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'toggle' on 'DOMTokenList': 1 argument required, but only 0 present.");
    let s = validateDomTokenOwned(ctx, unsafe { argv[0] }) orelse return jsException();
    defer s.deinit();

    const has_v = qjs_dtl_contains(ctx, this_val, argc, argv);
    if (jsIsException(has_v)) return has_v;
    const has = jsToBool(ctx, has_v);

    if (argc >= 2 && unsafe { argv[1] }.tag == 1) {
        const force = jsToBool(ctx, unsafe { argv[1] });
        if (force) {
            if (!has) * = qjs_dtl_add(ctx, this_val, 1, argv);
            return jsBool(true);
        } else {
            if (has) * = qjs_dtl_remove(ctx, this_val, 1, argv);
            return jsBool(false);
        }
    }
    if (has) {
        * = qjs_dtl_remove(ctx, this_val, 1, argv);
        return jsBool(false);
    } else {
        * = qjs_dtl_add(ctx, this_val, 1, argv);
        return jsBool(true);
    }
}

@c fn qjs_dtl_replace(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_domtokenlist_class_id);
    if (ptr == null) return jsException();
    if (argc < 2) {
        const msg = if (argc == 0)
            "Failed to execute 'replace' on 'DOMTokenList': 2 arguments required, but only 0 present."
        else
            "Failed to execute 'replace' on 'DOMTokenList': 2 arguments required, but only 1 present.";
        return webidlThrowTypeError(ctx, msg);
    }
    const data = unsafe { @as(*const DomTokenListData, @ptrCast(ptr.?)) };
    const alloc = std.heap.c_allocator;

    const old_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const new_val = if (argc >= 2) unsafe { argv[1] } else jsUndefined();

    let old_len: usize = 0;
    const old_cstr = JS_ToCStringLen2(ctx, &old_len, old_val, 0);
    if (old_cstr == null) return jsException();
    let old_ob = OwnedBytes.fromSlice(alloc, unsafe { old_cstr.?[0..old_len] }) catch {
        JS_FreeCString(ctx, old_cstr);
        return jsException();
    };
    JS_FreeCString(ctx, old_cstr);
    defer old_ob.deinit();
    const old_s = old_ob.asSlice();

    let new_len: usize = 0;
    const new_cstr = JS_ToCStringLen2(ctx, &new_len, new_val, 0);
    if (new_cstr == null) return jsException();
    let new_ob = OwnedBytes.fromSlice(alloc, unsafe { new_cstr.?[0..new_len] }) catch {
        JS_FreeCString(ctx, new_cstr);
        return jsException();
    };
    JS_FreeCString(ctx, new_cstr);
    defer new_ob.deinit();
    const new_s = new_ob.asSlice();

    if (old_s.len == 0 || new_s.len == 0) {
        return webidlThrowDOMException(ctx, "The token provided must not be empty.", "SyntaxError");
    }
    for (c of old_s) {
        if (isHtmlSpace(c)) {
            return webidlThrowDOMException(ctx, "The token provided contains HTML space characters, which are not valid in tokens.", "InvalidCharacterError");
        }
    }
    for (c of new_s) {
        if (isHtmlSpace(c)) {
            return webidlThrowDOMException(ctx, "The token provided contains HTML space characters, which are not valid in tokens.", "InvalidCharacterError");
        }
    }

    let raw = dtlCallGetterOwned(ctx, data);
    defer raw.deinit();
    let list = ManagedVec<[]const u8>.init(alloc);
    defer list.deinit();
    dtlParseTokens(raw.asSlice(), &list);

    let found_idx: usize? = null;
    let i: usize = 0;
    while (i < list.items.len) : (i += 1) {
        if (std.mem.eql(u8, list.items[i], old_s)) {
            found_idx = i;
            break;
        }
    }
    if (found_idx == null) return jsBool(false);
    list.items[found_idx.?] = new_s;

    let deduped = ManagedVec<[]const u8>.init(alloc);
    defer deduped.deinit();
    for (item of list.items) {
        let seen = false;
        for (d of deduped.items) {
            if (std.mem.eql(u8, d, item)) { seen = true; break; }
        }
        if (!seen) deduped.push(item) catch {};
    }
    dtlSerializeAndSet(ctx, data, deduped.items);
    return jsBool(true);
}

@c fn qjs_dtl_supports(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_domtokenlist_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const DomTokenListData, @ptrCast(ptr.?)) };
    if (jsIsUndefined(data.supported_set) || jsIsNull(data.supported_set)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'supports' on 'DOMTokenList': DOMTokenList has no supported tokens.");
    }
    let len: usize = 0;
    const t_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const cstr = JS_ToCStringLen2(ctx, &len, t_val, 0);
    if (cstr == null) return jsException();
    defer JS_FreeCString(ctx, cstr);
    const s = unsafe { cstr.?[0..len] };
    let lower = OwnedBytes.init(std.heap.c_allocator);
    defer lower.deinit();
    lower.reserve(s.len) catch return jsBool(false);
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        lower.appendByte(std.ascii.toLower(s[i])) catch return jsBool(false);
    }
    const has_fn = unsafe { JS_GetPropertyStr(ctx, data.supported_set, "has") };
    defer JS_FreeValue(ctx, has_fn);
    if (jsIsUndefined(has_fn)) return jsBool(false);
    let args: [1]JSValue = [jsNewString(ctx, lower.asSlice())];
    const r = JS_Call(ctx, has_fn, data.supported_set, 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, args[0]);
    const res = jsToBool(ctx, r);
    JS_FreeValue(ctx, r);
    return jsBool(res);
}

pub fn registerCollectionClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    if (g_domtokenlist_class_id == 0) * = JS_NewClassID(rt, &g_domtokenlist_class_id);
    let dtl_def = JSClassDef {
        class_name: "DOMTokenList",
        finalizer: qjs_dtl_finalizer,
        gc_mark: qjs_dtl_gc_mark,
        call_fn: null,
        exotic: unsafe { @ptrCast(&DTL_EXOTIC) },
    };
    * = JS_NewClass(rt, g_domtokenlist_class_id, &dtl_def);
    webidlRegisterDescriptor(g_domtokenlist_class_id, 0, "DOMTokenList");

    const proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, proto, "length", qjs_dtl_get_length, null);
    webidlDefineGetterSetter(ctx, proto, "value", qjs_dtl_get_value, qjs_dtl_set_value);
    webidlDefineMethod(ctx, proto, "item", qjs_dtl_item, 1);
    webidlDefineMethod(ctx, proto, "contains", qjs_dtl_contains, 1);
    webidlDefineMethod(ctx, proto, "add", qjs_dtl_add, 0);
    webidlDefineMethod(ctx, proto, "remove", qjs_dtl_remove, 0);
    webidlDefineMethod(ctx, proto, "toggle", qjs_dtl_toggle, 1);
    webidlDefineMethod(ctx, proto, "replace", qjs_dtl_replace, 2);
    webidlDefineMethod(ctx, proto, "toString", qjs_dtl_get_value, 0);
    webidlDefineMethod(ctx, proto, "supports", qjs_dtl_supports, 1);
    webidlDefineToStringTag(ctx, proto, "DOMTokenList");

    // Reuse Array.prototype.{forEach, keys, values, entries, [Symbol.iterator]}
    const g = JS_GetGlobalObject(ctx);
    const arr_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Array") };
    const arr_proto = unsafe { JS_GetPropertyStr(ctx, arr_ctor, "prototype") };
    if (!jsIsUndefined(arr_proto)) {
        unsafe {
            * = JS_SetPropertyStr(ctx, proto, "forEach", JS_GetPropertyStr(ctx, arr_proto, "forEach"));
            * = JS_SetPropertyStr(ctx, proto, "keys", JS_GetPropertyStr(ctx, arr_proto, "keys"));
            * = JS_SetPropertyStr(ctx, proto, "values", JS_GetPropertyStr(ctx, arr_proto, "values"));
            * = JS_SetPropertyStr(ctx, proto, "entries", JS_GetPropertyStr(ctx, arr_proto, "entries"));
        }
        const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") };
        const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
        const sym_atom = JS_ValueToAtom(ctx, sym_iter);
        const arr_iter = unsafe { JS_GetProperty(ctx, arr_proto, sym_atom) };
        * = unsafe { JS_DefinePropertyValue(ctx, proto, sym_atom, arr_iter, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
        JS_FreeAtom(ctx, sym_atom);
        JS_FreeValue(ctx, sym_iter);
        JS_FreeValue(ctx, sym_ctor);
    }
    JS_FreeValue(ctx, arr_proto);
    JS_FreeValue(ctx, arr_ctor);
    JS_FreeValue(ctx, g);

    JS_SetClassProto(ctx, g_domtokenlist_class_id, JS_DupValue(ctx, proto));
    const ctor = unsafe { JS_NewCFunction2(ctx, qjs_dtl_ctor, "DOMTokenList", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ctor, proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "DOMTokenList", ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, proto);
}
