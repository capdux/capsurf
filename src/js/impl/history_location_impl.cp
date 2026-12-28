// src/js/impl/history_location_impl.cp
// Native CP implementation for History & Location

import { OwnedBytes, ManagedVec } from "cap:col";

import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_IsArray,
    JS_IsFunction,
    JS_SetClassProto,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValue,
    JS_DefinePropertyGetSet,
    JS_DefinePropertyValueStr,
    JS_NewAtom,
    JS_FreeAtom,
    JS_ValueToAtom,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_Eval,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_ToFloat64,
    JS_ToInt32,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_GetException,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_C_W_E,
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
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_BOOL,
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
import { urlExtractParts } from "./url_impl.cp";
import { ttRequireScriptForNavigation } from "./trusted_types_impl.cp";

pub let g_location_class_id: u32 = 0;
pub let g_history_class_id: u32 = 0;
pub let g_dom_string_list_class_id: u32 = 0;

struct HistoryEntry {
    state: JSValue;
    url: []u8;
}

struct NavState {
    ref_count: u32;
    current_href: []u8;
    committed_doc_url: []u8;
    document_referrer: []u8;
    refetch_on_pushstate: bool;
    scroll_restoration: u8; // 0 = "auto", 1 = "manual"
    history_stack: ManagedVec<HistoryEntry>;
    history_idx: usize;
}

fn dupBytes(s: []const u8): []u8 {
    let ob = OwnedBytes.fromSlice(std.heap.c_allocator, s) catch {
        let empty: [0]u8 = [];
        return empty[0..0];
    };
    defer ob.deinit();
    return ob.toOwnedSlice() catch {
        let empty: [0]u8 = [];
        return empty[0..0];
    };
}

fn freeBytes(s: []u8) {
    if (s.len > 0) {
        // Frees heap string slice owned by NavState / HistoryEntry.
        unsafe { std.heap.c_allocator.free(s); }
    }
}

fn createNavState(): (*NavState)? {
    const alloc = std.heap.c_allocator;
    // QuickJS opaque state object released by GC finalizer (`releaseNavState`).
    let nav = unsafe { alloc.create(NavState) } catch return null;
    nav.* = NavState {
        ref_count: 0,
        current_href: dupBytes("about:blank"),
        committed_doc_url: dupBytes("about:blank"),
        document_referrer: dupBytes(""),
        refetch_on_pushstate: false,
        scroll_restoration: 0,
        history_stack: ManagedVec<HistoryEntry>.init(alloc),
        history_idx: 0,
    };
    nav.history_stack.push(HistoryEntry {
        state: jsNull(),
        url: dupBytes("about:blank"),
    }) catch {};
    return nav;
}

fn retainNavState(nav: *NavState) {
    nav.ref_count += 1;
}

fn releaseNavState(rt: *JSRuntime, nav: *NavState) {
    if (nav.ref_count > 1) {
        nav.ref_count -= 1;
        return;
    }
    for (entry of nav.history_stack.items) {
        JS_FreeValueRT(rt, entry.state);
        freeBytes(entry.url);
    }
    nav.history_stack.deinit();
    freeBytes(nav.current_href);
    freeBytes(nav.committed_doc_url);
    freeBytes(nav.document_referrer);
    // QuickJS opaque state object freed when ref_count reaches 0.
    unsafe { std.heap.c_allocator.destroy(nav); }
}

fn hlClearException(ctx: *JSContext, val: JSValue): JSValue {
    if (jsIsException(val)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
    }
    return val;
}

fn hlGetPropStr(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): JSValue {
    return JS_GetPropertyStr(ctx, obj, name);
}

fn hlSetGlobalPropBoth(ctx: *JSContext, global: JSValue, name: [*:0]const u8, val: JSValue) {
    * = JS_SetPropertyStr(ctx, global, name, JS_DupValue(ctx, val));
    const gt = hlGetPropStr(ctx, global, "globalThis");
    defer JS_FreeValue(ctx, gt);
    if (!jsIsUndefined(gt) && !jsIsNull(gt) && !jsIsException(gt)) {
        * = JS_SetPropertyStr(ctx, gt, name, JS_DupValue(ctx, val));
    }
    JS_FreeValue(ctx, val);
}

fn hlCheckGlobalThis(ctx: *JSContext, this_val: JSValue, global: JSValue): bool {
    if (jsIsUndefined(this_val) || jsIsNull(this_val)) return true;
    if (this_val.u.uint64 == global.u.uint64 && this_val.tag == global.tag) return true;
    const gt = hlGetPropStr(ctx, global, "globalThis");
    defer JS_FreeValue(ctx, gt);
    if (!jsIsUndefined(gt) && !jsIsNull(gt) && !jsIsException(gt)) {
        if (this_val.u.uint64 == gt.u.uint64 && this_val.tag == gt.tag) return true;
    }
    const win = hlGetPropStr(ctx, global, "window");
    defer JS_FreeValue(ctx, win);
    if (!jsIsUndefined(win) && !jsIsNull(win) && !jsIsException(win)) {
        if (this_val.u.uint64 == win.u.uint64 && this_val.tag == win.tag) return true;
    }
    * = webidlThrowTypeError(ctx, "Illegal invocation");
    return false;
}

fn hlSyncDocumentUrl(ctx: *JSContext, global: JSValue, href: []const u8) {
    const doc = hlGetPropStr(ctx, global, "document");
    defer JS_FreeValue(ctx, doc);
    if (!jsIsUndefined(doc) && !jsIsNull(doc) && !jsIsException(doc)) {
        * = JS_SetPropertyStr(ctx, doc, "_url", jsNewString(ctx, href));
        * = JS_SetPropertyStr(ctx, doc, "_documentURI", jsNewString(ctx, href));
    }
}

fn hlIsDocumentStillLoading(ctx: *JSContext, global: JSValue): bool {
    const doc = hlGetPropStr(ctx, global, "document");
    defer JS_FreeValue(ctx, doc);
    if (jsIsUndefined(doc) || jsIsNull(doc) || jsIsException(doc)) return false;
    let rs = hlGetPropStr(ctx, doc, "_readyState");
    if (jsIsUndefined(rs) || jsIsNull(rs) || jsIsException(rs)) {
        JS_FreeValue(ctx, rs);
        rs = hlGetPropStr(ctx, doc, "readyState");
    }
    defer JS_FreeValue(ctx, rs);
    if (jsIsUndefined(rs) || jsIsNull(rs) || jsIsException(rs)) return false;
    let rs_len: usize = 0;
    const rs_ptr = unsafe { JS_ToCStringLen2(ctx, &rs_len, rs, 0) };
    if (rs_ptr == null) return false;
    defer unsafe { JS_FreeCString(ctx, rs_ptr); }
    const rs_slice = unsafe { rs_ptr.?[0..rs_len] };
    return std.mem.eql(u8, rs_slice, "loading") || std.mem.eql(u8, rs_slice, "interactive");
}

fn hlGetCurrentNavState(ctx: *JSContext, global: JSValue): JSValue {
    const nav_inst = hlGetPropStr(ctx, global, "navigation");
    defer JS_FreeValue(ctx, nav_inst);
    if (jsIsUndefined(nav_inst) || jsIsNull(nav_inst) || jsIsException(nav_inst)) return jsUndefined();
    const cur = hlGetPropStr(ctx, nav_inst, "currentEntry");
    defer JS_FreeValue(ctx, cur);
    if (jsIsUndefined(cur) || jsIsNull(cur) || jsIsException(cur)) return jsUndefined();
    const gs = hlGetPropStr(ctx, cur, "getState");
    defer JS_FreeValue(ctx, gs);
    if (!JS_IsFunction(ctx, gs)) return jsUndefined();
    let dummy = jsUndefined();
    const res = hlClearException(ctx, JS_Call(ctx, gs, cur, 0, unsafe { @ptrCast(&dummy) }));
    if (jsIsException(res)) {
        JS_FreeValue(ctx, res);
        return jsUndefined();
    }
    return res;
}

fn hlPushSameDocNav(ctx: *JSContext, global: JSValue, url: []const u8, nav_type: []const u8) {
    let arr = hlGetPropStr(ctx, global, "__capsurf_same_doc_nav");
    if (!JS_IsArray(arr)) {
        JS_FreeValue(ctx, arr);
        arr = JS_NewArray(ctx);
        * = JS_SetPropertyStr(ctx, global, "__capsurf_same_doc_nav", JS_DupValue(ctx, arr));
        const gt = hlGetPropStr(ctx, global, "globalThis");
        defer JS_FreeValue(ctx, gt);
        if (!jsIsUndefined(gt) && !jsIsNull(gt) && !jsIsException(gt)) {
            * = JS_SetPropertyStr(ctx, gt, "__capsurf_same_doc_nav", JS_DupValue(ctx, arr));
        }
    }
    defer JS_FreeValue(ctx, arr);

    const len_val = hlGetPropStr(ctx, arr, "length");
    let len_i32: i32 = 0;
    * = JS_ToInt32(ctx, &len_i32, len_val);
    JS_FreeValue(ctx, len_val);
    if (len_i32 < 0) len_i32 = 0;

    const item = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, item, "url", jsNewString(ctx, url));
    * = JS_SetPropertyStr(ctx, item, "type", jsNewString(ctx, nav_type));
    * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(len_i32)), item);
}

fn hlTriggerOnLocationNavigate(ctx: *JSContext, global: JSValue, target_url: []const u8) {
    const url_val = jsNewString(ctx, target_url);
    hlSetGlobalPropBoth(ctx, global, "__capsurf_pending_navigation", url_val);

    let cb = hlGetPropStr(ctx, global, "__capsurf_on_location_navigate");
    if (!JS_IsFunction(ctx, cb)) {
        JS_FreeValue(ctx, cb);
        cb = jsUndefined();
        const gt = hlGetPropStr(ctx, global, "globalThis");
        defer JS_FreeValue(ctx, gt);
        if (!jsIsUndefined(gt) && !jsIsNull(gt) && !jsIsException(gt)) {
            cb = hlGetPropStr(ctx, gt, "__capsurf_on_location_navigate");
        }
    }
    defer JS_FreeValue(ctx, cb);

    if (JS_IsFunction(ctx, cb)) {
        let arg = jsNewString(ctx, target_url);
        defer JS_FreeValue(ctx, arg);
        const res = hlClearException(ctx, JS_Call(ctx, cb, global, 1, unsafe { @ptrCast(&arg) }));
        JS_FreeValue(ctx, res);
    }
}

fn hlNewUrlObject(ctx: *JSContext, global: JSValue, input: []const u8, base: ([]const u8)?): JSValue {
    const url_ctor = hlGetPropStr(ctx, global, "URL");
    defer JS_FreeValue(ctx, url_ctor);
    if (!JS_IsFunction(ctx, url_ctor)) return jsException();

    if (b := base) {
        let args: [2]JSValue = [jsNewString(ctx, input), jsNewString(ctx, b)];
        defer {
            JS_FreeValue(ctx, args[0]);
            JS_FreeValue(ctx, args[1]);
        }
        return JS_CallConstructor(ctx, url_ctor, 2, unsafe { @ptrCast(&args[0]) });
    }
    let arg = jsNewString(ctx, input);
    defer JS_FreeValue(ctx, arg);
    return JS_CallConstructor(ctx, url_ctor, 1, unsafe { @ptrCast(&arg) });
}

fn hlGetUrlPropSlice(ctx: *JSContext, url_obj: JSValue, prop: [*:0]const u8, out_buf: *OwnedBytes): bool {
    const val = hlGetPropStr(ctx, url_obj, prop);
    if (jsIsException(val)) {
        * = hlClearException(ctx, val);
        return false;
    }
    defer JS_FreeValue(ctx, val);

    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (cstr == null) return false;
    defer JS_FreeCString(ctx, cstr);

    out_buf.clearRetainingCapacity();
    out_buf.appendSlice(unsafe { cstr.?[0..len] }) catch return false;
    return true;
}

fn hlSplitBeforeHash(s: []const u8): []const u8 {
    if (idx := std.mem.indexOfScalar(u8, s, '#')) {
        return s[0..idx];
    }
    return s;
}

fn hlHasHash(s: []const u8): bool {
    return std.mem.indexOfScalar(u8, s, '#') != null;
}

fn hlAsciiLowerEq(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        const ca = std.ascii.toLower(a[i]);
        const cb = std.ascii.toLower(b[i]);
        if (ca != cb) return false;
    }
    return true;
}

fn hlAsciiStartsWithIgnoreCase(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return hlAsciiLowerEq(s[0..prefix.len], prefix);
}

fn hlIsLoopbackHostname(host_raw: []const u8): bool {
    if (host_raw.len == 0) return false;
    let h = host_raw;
    if (h.len >= 2 && h[0] == '[' && h[h.len - 1] == ']') {
        h = h[1 .. h.len - 1];
    }
    if (hlAsciiLowerEq(h, "localhost")) return true;
    if (h.len > 10 && hlAsciiLowerEq(h[h.len - 10 .. h.len], ".localhost")) return true;
    if (std.mem.eql(u8, h, "::1") || std.mem.eql(u8, h, "0:0:0:0:0:0:0:1")) return true;
    if (std.mem.eql(u8, h, "0.0.0.0") || std.mem.eql(u8, h, "::")) return true;
    if (std.mem.eql(u8, h, "127.0.0.1")) return true;

    // Match 127.d.d.d
    if (std.mem.startsWith(u8, h, "127.")) {
        let rest = h[4..];
        let parts: u8 = 0;
        let cur_digits: u8 = 0;
        let i: usize = 0;
        while (i < rest.len) : (i += 1) {
            const ch = rest[i];
            if (ch == '.') {
                if (cur_digits == 0 || cur_digits > 3) return false;
                parts += 1;
                cur_digits = 0;
            } else if (ch >= '0' && ch <= '9') {
                cur_digits += 1;
                if (cur_digits > 3) return false;
            } else {
                return false;
            }
        }
        if (parts == 2 && cur_digits >= 1 && cur_digits <= 3) return true;
    }
    return false;
}

fn hlReplaceHistoryEntry(ctx: *JSContext, nav: *NavState, idx: usize, state_val: JSValue, url: []const u8) {
    if (idx < nav.history_stack.items.len) {
        JS_FreeValue(ctx, nav.history_stack.items[idx].state);
        freeBytes(nav.history_stack.items[idx].url);
        nav.history_stack.items[idx] = HistoryEntry {
            state: JS_DupValue(ctx, state_val),
            url: dupBytes(url),
        };
    }
}

fn hlPushHistoryEntry(ctx: *JSContext, nav: *NavState, state_val: JSValue, url: []const u8) {
    const alloc = std.heap.c_allocator;
    nav.history_idx += 1;
    while (nav.history_stack.items.len > nav.history_idx) {
        const last = nav.history_stack.pop().?;
        JS_FreeValue(ctx, last.state);
        freeBytes(last.url);
    }
    nav.history_stack.push(HistoryEntry {
        state: JS_DupValue(ctx, state_val),
        url: dupBytes(url),
    }) catch {};
}

fn hlGetNativeEventCtor(ctx: *JSContext, global: JSValue, name: [*:0]const u8): JSValue {
    const ne = hlGetPropStr(ctx, global, "__capsurf_nativeEvents");
    if (!jsIsUndefined(ne) && !jsIsNull(ne)) {
        const c = hlGetPropStr(ctx, ne, name);
        if (JS_IsFunction(ctx, c)) {
            JS_FreeValue(ctx, ne);
            return c;
        }
        JS_FreeValue(ctx, c);
    }
    JS_FreeValue(ctx, ne);
    return hlGetPropStr(ctx, global, name);
}

fn hlDispatchHashChangeNow(ctx: *JSContext, global: JSValue, old_url: []const u8, new_url: []const u8) {
    let ev_ctor = hlGetNativeEventCtor(ctx, global, "HashChangeEvent");
    let use_hash_ctor = JS_IsFunction(ctx, ev_ctor);
    if (!use_hash_ctor) {
        JS_FreeValue(ctx, ev_ctor);
        ev_ctor = hlGetPropStr(ctx, global, "NativeEvent");
        if (!JS_IsFunction(ctx, ev_ctor)) {
            JS_FreeValue(ctx, ev_ctor);
            ev_ctor = hlGetNativeEventCtor(ctx, global, "Event");
        }
    }
    defer JS_FreeValue(ctx, ev_ctor);
    if (!JS_IsFunction(ctx, ev_ctor)) return;

    let ev = jsUndefined();
    if (use_hash_ctor) {
        const init_obj = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, init_obj, "oldURL", jsNewString(ctx, old_url));
        * = JS_SetPropertyStr(ctx, init_obj, "newURL", jsNewString(ctx, new_url));
        let args: [2]JSValue = [jsNewString(ctx, "hashchange"), init_obj];
        defer {
            JS_FreeValue(ctx, args[0]);
            JS_FreeValue(ctx, args[1]);
        }
        ev = hlClearException(ctx, JS_CallConstructor(ctx, ev_ctor, 2, unsafe { @ptrCast(&args[0]) }));
    } else {
        let arg = jsNewString(ctx, "hashchange");
        defer JS_FreeValue(ctx, arg);
        ev = hlClearException(ctx, JS_CallConstructor(ctx, ev_ctor, 1, unsafe { @ptrCast(&arg) }));
    }
    defer JS_FreeValue(ctx, ev);
    if (jsIsUndefined(ev) || jsIsException(ev)) return;

    const disp_fn = hlGetPropStr(ctx, global, "dispatchEvent");
    defer JS_FreeValue(ctx, disp_fn);
    if (JS_IsFunction(ctx, disp_fn)) {
        let d_arg = JS_DupValue(ctx, ev);
        defer JS_FreeValue(ctx, d_arg);
        const res = hlClearException(ctx, JS_Call(ctx, disp_fn, global, 1, unsafe { @ptrCast(&d_arg) }));
        JS_FreeValue(ctx, res);
    }
}

fn hlDispatchPopStateNow(ctx: *JSContext, global: JSValue, state_val: JSValue, old_url: []const u8, new_url: []const u8) {
    let ev_ctor = hlGetNativeEventCtor(ctx, global, "PopStateEvent");
    let use_pop_ctor = JS_IsFunction(ctx, ev_ctor);
    if (!use_pop_ctor) {
        JS_FreeValue(ctx, ev_ctor);
        ev_ctor = hlGetPropStr(ctx, global, "NativeEvent");
        if (!JS_IsFunction(ctx, ev_ctor)) {
            JS_FreeValue(ctx, ev_ctor);
            ev_ctor = hlGetNativeEventCtor(ctx, global, "Event");
        }
    }
    defer JS_FreeValue(ctx, ev_ctor);

    if (JS_IsFunction(ctx, ev_ctor)) {
        let ev = jsUndefined();
        if (use_pop_ctor) {
            const init_obj = JS_NewObject(ctx);
            * = JS_SetPropertyStr(ctx, init_obj, "state", JS_DupValue(ctx, state_val));
            let args: [2]JSValue = [jsNewString(ctx, "popstate"), init_obj];
            defer {
                JS_FreeValue(ctx, args[0]);
                JS_FreeValue(ctx, args[1]);
            }
            ev = hlClearException(ctx, JS_CallConstructor(ctx, ev_ctor, 2, unsafe { @ptrCast(&args[0]) }));
        } else {
            let arg = jsNewString(ctx, "popstate");
            defer JS_FreeValue(ctx, arg);
            ev = hlClearException(ctx, JS_CallConstructor(ctx, ev_ctor, 1, unsafe { @ptrCast(&arg) }));
        }
        defer JS_FreeValue(ctx, ev);

        if (!jsIsUndefined(ev) && !jsIsException(ev)) {
            * = JS_SetPropertyStr(ctx, ev, "state", JS_DupValue(ctx, state_val));
            * = JS_SetPropertyStr(ctx, ev, "_isTrusted", jsBool(true));

            const trusted_fn = hlGetPropStr(ctx, global, "__capsurf_dispatchTrustedEvent");
            defer JS_FreeValue(ctx, trusted_fn);
            if (JS_IsFunction(ctx, trusted_fn)) {
                let t_args: [2]JSValue = [JS_DupValue(ctx, global), JS_DupValue(ctx, ev)];
                defer {
                    JS_FreeValue(ctx, t_args[0]);
                    JS_FreeValue(ctx, t_args[1]);
                }
                const res = hlClearException(ctx, JS_Call(ctx, trusted_fn, global, 2, unsafe { @ptrCast(&t_args[0]) }));
                JS_FreeValue(ctx, res);
            } else {
                const disp_fn = hlGetPropStr(ctx, global, "dispatchEvent");
                defer JS_FreeValue(ctx, disp_fn);
                if (JS_IsFunction(ctx, disp_fn)) {
                    let d_arg = JS_DupValue(ctx, ev);
                    defer JS_FreeValue(ctx, d_arg);
                    const res = hlClearException(ctx, JS_Call(ctx, disp_fn, global, 1, unsafe { @ptrCast(&d_arg) }));
                    JS_FreeValue(ctx, res);
                }
            }
        }
    }

    if (std.mem.eql(u8, hlSplitBeforeHash(old_url), hlSplitBeforeHash(new_url)) && hlHasHash(new_url)) {
        hlDispatchHashChangeNow(ctx, global, old_url, new_url);
    }
}

@c fn qjs_hl_async_hashchange_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let old_len: usize = 0;
    let new_len: usize = 0;
    const old_c = JS_ToCStringLen2(ctx, &old_len, unsafe { func_data[0] }, 0);
    const new_c = JS_ToCStringLen2(ctx, &new_len, unsafe { func_data[1] }, 0);
    defer if (old_c != null) JS_FreeCString(ctx, old_c);
    defer if (new_c != null) JS_FreeCString(ctx, new_c);

    const old_s: []const u8 = if (old_c != null) unsafe { old_c.?[0..old_len] } else "";
    const new_s: []const u8 = if (new_c != null) unsafe { new_c.?[0..new_len] } else "";
    hlDispatchHashChangeNow(ctx, global, old_s, new_s);
    return jsUndefined();
}

@c fn qjs_hl_async_popstate_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let old_len: usize = 0;
    let new_len: usize = 0;
    const old_c = JS_ToCStringLen2(ctx, &old_len, unsafe { func_data[1] }, 0);
    const new_c = JS_ToCStringLen2(ctx, &new_len, unsafe { func_data[2] }, 0);
    defer if (old_c != null) JS_FreeCString(ctx, old_c);
    defer if (new_c != null) JS_FreeCString(ctx, new_c);

    const old_s: []const u8 = if (old_c != null) unsafe { old_c.?[0..old_len] } else "";
    const new_s: []const u8 = if (new_c != null) unsafe { new_c.?[0..new_len] } else "";
    hlDispatchPopStateNow(ctx, global, unsafe { func_data[0] }, old_s, new_s);
    return jsUndefined();
}

fn hlScheduleHashChange(ctx: *JSContext, global: JSValue, old_url: []const u8, new_url: []const u8) {
    const st_fn = hlGetPropStr(ctx, global, "setTimeout");
    defer JS_FreeValue(ctx, st_fn);
    if (JS_IsFunction(ctx, st_fn)) {
        let fdata: [2]JSValue = [jsNewString(ctx, old_url), jsNewString(ctx, new_url)];
        const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_hl_async_hashchange_cb, "hashchangeTask", 0, 0, 2, @ptrCast(&fdata[0])) };
        JS_FreeValue(ctx, fdata[0]);
        JS_FreeValue(ctx, fdata[1]);
        let st_args: [2]JSValue = [cb, jsInt(0)];
        const res = hlClearException(ctx, JS_Call(ctx, st_fn, global, 2, unsafe { @ptrCast(&st_args[0]) }));
        JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, cb);
        return;
    }
    hlDispatchHashChangeNow(ctx, global, old_url, new_url);
}

fn hlSchedulePopState(ctx: *JSContext, global: JSValue, state_val: JSValue, old_url: []const u8, new_url: []const u8) {
    const st_fn = hlGetPropStr(ctx, global, "setTimeout");
    defer JS_FreeValue(ctx, st_fn);
    if (JS_IsFunction(ctx, st_fn)) {
        let fdata: [3]JSValue = [JS_DupValue(ctx, state_val), jsNewString(ctx, old_url), jsNewString(ctx, new_url)];
        const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_hl_async_popstate_cb, "popstateTask", 0, 0, 3, @ptrCast(&fdata[0])) };
        JS_FreeValue(ctx, fdata[0]);
        JS_FreeValue(ctx, fdata[1]);
        JS_FreeValue(ctx, fdata[2]);
        let st_args: [2]JSValue = [cb, jsInt(0)];
        const res = hlClearException(ctx, JS_Call(ctx, st_fn, global, 2, unsafe { @ptrCast(&st_args[0]) }));
        JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, cb);
        return;
    }
    hlDispatchPopStateNow(ctx, global, state_val, old_url, new_url);
}

fn hlHexDigit(c: u8): u8? {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return null;
}

fn hlPercentDecode(alloc: std.mem.Allocator, input: []const u8): []u8 {
    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    let i: usize = 0;
    while (i < input.len) {
        if (input[i] == '%' && i + 2 < input.len) {
            if (hi := hlHexDigit(input[i + 1])) {
                if (lo := hlHexDigit(input[i + 2])) {
                    out.appendByte((hi << 4) | lo) catch {};
                    i += 3;
                    continue;
                }
            }
        }
        out.appendByte(input[i]) catch {};
        i += 1;
    }
    return out.toOwnedSlice() catch {
        return dupBytes(input);
    };
}

pub fn hlScrollToFragment(ctx: *JSContext, global: JSValue, full_url: []const u8): bool {
    const hash_idx_opt = std.mem.indexOfScalar(u8, full_url, '#');
    if (hash_idx_opt == null) return false;
    const raw_frag = full_url[hash_idx_opt.? + 1 ..];

    const doc = hlGetPropStr(ctx, global, "document");
    defer JS_FreeValue(ctx, doc);
    if (doc.tag != JS_TAG_OBJECT) return false;

    if (raw_frag.len == 0) {
        const scroll_fn = hlGetPropStr(ctx, global, "scrollTo");
        defer JS_FreeValue(ctx, scroll_fn);
        if (JS_IsFunction(ctx, scroll_fn)) {
            let sargs: [2]JSValue = [jsInt(0), jsInt(0)];
            const sr = hlClearException(ctx, JS_Call(ctx, scroll_fn, global, 2, unsafe { @ptrCast(&sargs[0]) }));
            JS_FreeValue(ctx, sr);
        }
        return true;
    }

    const alloc = std.heap.c_allocator;
    const decoded = hlPercentDecode(alloc, raw_frag);
    defer freeBytes(decoded);

    // 1. Search document tree (light DOM only) for element with matching ID.
    let target = jsNull();
    const get_by_id = hlGetPropStr(ctx, doc, "getElementById");
    if (JS_IsFunction(ctx, get_by_id)) {
        const id_js = jsNewString(ctx, decoded);
        let id_args: [1]JSValue = [id_js];
        const res = hlClearException(ctx, JS_Call(ctx, get_by_id, doc, 1, unsafe { @ptrCast(&id_args[0]) }));
        JS_FreeValue(ctx, id_js);
        if (res.tag == JS_TAG_OBJECT) {
            target = res;
        } else {
            JS_FreeValue(ctx, res);
        }
    }
    JS_FreeValue(ctx, get_by_id);

    // 2. Fallback: search document tree (light DOM only) for <a> with matching name attribute.
    if (target.tag != JS_TAG_OBJECT) {
        const get_by_tag = hlGetPropStr(ctx, doc, "getElementsByTagName");
        if (JS_IsFunction(ctx, get_by_tag)) {
            const a_js = jsNewString(ctx, "a");
            let tag_args: [1]JSValue = [a_js];
            const col = hlClearException(ctx, JS_Call(ctx, get_by_tag, doc, 1, unsafe { @ptrCast(&tag_args[0]) }));
            JS_FreeValue(ctx, a_js);
            if (col.tag == JS_TAG_OBJECT) {
                const len_v = hlGetPropStr(ctx, col, "length");
                let clen: i32 = 0;
                * = JS_ToInt32(ctx, &clen, len_v);
                JS_FreeValue(ctx, len_v);
                let ci: i32 = 0;
                while (ci < clen) : (ci += 1) {
                    const el = JS_GetPropertyUint32(ctx, col, @as(u32, @intCast(ci)));
                    if (el.tag != JS_TAG_OBJECT) {
                        JS_FreeValue(ctx, el);
                        continue;
                    }
                    const get_attr = hlGetPropStr(ctx, el, "getAttribute");
                    let matched = false;
                    if (JS_IsFunction(ctx, get_attr)) {
                        const name_js = jsNewString(ctx, "name");
                        let aargs: [1]JSValue = [name_js];
                        const av = hlClearException(ctx, JS_Call(ctx, get_attr, el, 1, unsafe { @ptrCast(&aargs[0]) }));
                        JS_FreeValue(ctx, name_js);
                        if (av.tag == JS_TAG_STRING) {
                            let alen: usize = 0;
                            const acstr = JS_ToCStringLen2(ctx, &alen, av, 0);
                            if (acstr != null) {
                                const astr = unsafe { acstr.?[0..alen] };
                                matched = std.mem.eql(u8, astr, decoded);
                                JS_FreeCString(ctx, acstr);
                            }
                        }
                        JS_FreeValue(ctx, av);
                    }
                    JS_FreeValue(ctx, get_attr);
                    if (matched) {
                        target = el;
                        break;
                    }
                    JS_FreeValue(ctx, el);
                }
            }
            JS_FreeValue(ctx, col);
        }
        JS_FreeValue(ctx, get_by_tag);
    }

    if (target.tag == JS_TAG_OBJECT) {
        const siv = hlGetPropStr(ctx, target, "scrollIntoView");
        if (JS_IsFunction(ctx, siv)) {
            let empty_argv: [1]JSValue = [jsUndefined()];
            const sr = hlClearException(ctx, JS_Call(ctx, siv, target, 0, unsafe { @ptrCast(&empty_argv[0]) }));
            JS_FreeValue(ctx, sr);
        }
        JS_FreeValue(ctx, siv);
        JS_FreeValue(ctx, target);
        return true;
    }

    // 3. Fallback: ASCII case-insensitive "#top" scrolls to top.
    if (std.ascii.eqlIgnoreCase(raw_frag, "top")) {
        const scroll_fn = hlGetPropStr(ctx, global, "scrollTo");
        defer JS_FreeValue(ctx, scroll_fn);
        if (JS_IsFunction(ctx, scroll_fn)) {
            let sargs: [2]JSValue = [jsInt(0), jsInt(0)];
            const sr = hlClearException(ctx, JS_Call(ctx, scroll_fn, global, 2, unsafe { @ptrCast(&sargs[0]) }));
            JS_FreeValue(ctx, sr);
        }
        return true;
    }
    return false;
}

fn hlEvalJsUrlInTarget(ctx: *JSContext, global: JSValue, target_win: JSValue, code_val: JSValue) {
    if (target_win.tag == JS_TAG_OBJECT && !jsIsNull(target_win) && target_win.u.uint64 != global.u.uint64) {
        const runner_js =
            "(function(w, code) {\n" ++
            "  var s = globalThis.__capsurf_active_window_stack;\n" ++
            "  var pushed = false;\n" ++
            "  if (Array.isArray(s)) { s.push(w); pushed = true; }\n" ++
            "  try { with (w) { eval(code); } } finally { if (pushed) s.pop(); }\n" ++
            "})";
        const runner_fn = JS_Eval(ctx, runner_js, runner_js.len, "<javascript-url-win>", 0);
        if (JS_IsFunction(ctx, runner_fn)) {
            let rargs: [2]JSValue = [target_win, code_val];
            const ev_res = JS_Call(ctx, runner_fn, target_win, 2, unsafe { @ptrCast(&rargs[0]) });
            * = hlClearException(ctx, ev_res);
            if (!jsIsException(ev_res)) JS_FreeValue(ctx, ev_res);
            JS_FreeValue(ctx, runner_fn);
            return;
        }
        * = hlClearException(ctx, runner_fn);
        if (!jsIsException(runner_fn)) JS_FreeValue(ctx, runner_fn);
    }
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, code_val, 0);
    if (cstr == null) return;
    defer JS_FreeCString(ctx, cstr);
    const ev_res = JS_Eval(ctx, cstr, len, "<javascript-url>", 0);
    * = hlClearException(ctx, ev_res);
    if (!jsIsException(ev_res)) JS_FreeValue(ctx, ev_res);
}

@c fn qjs_hl_async_jsurl_cb(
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
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    hlEvalJsUrlInTarget(ctx, global, unsafe { func_data[1] }, unsafe { func_data[0] });
    return jsUndefined();
}

fn hlScheduleJsUrl(ctx: *JSContext, global: JSValue, code: []const u8) {
    let target_win = jsUndefined();
    const stk = hlGetPropStr(ctx, global, "__capsurf_active_window_stack");
    if (stk.tag == JS_TAG_OBJECT && !jsIsNull(stk)) {
        const lv = hlGetPropStr(ctx, stk, "length");
        let slen: i32 = 0;
        * = JS_ToInt32(ctx, &slen, lv);
        JS_FreeValue(ctx, lv);
        if (slen > 0) {
            const top_w = unsafe { JS_GetPropertyUint32(ctx, stk, @intCast(slen - 1)) };
            if (top_w.tag == JS_TAG_OBJECT && !jsIsNull(top_w) && top_w.u.uint64 != global.u.uint64) {
                target_win = top_w;
            } else {
                JS_FreeValue(ctx, top_w);
            }
        }
    }
    JS_FreeValue(ctx, stk);

    const code_val = jsNewString(ctx, code);
    const st_fn = hlGetPropStr(ctx, global, "setTimeout");
    defer JS_FreeValue(ctx, st_fn);
    if (JS_IsFunction(ctx, st_fn)) {
        let fdata: [2]JSValue = [code_val, target_win];
        const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_hl_async_jsurl_cb, "jsUrlTask", 0, 0, 2, @ptrCast(&fdata[0])) };
        JS_FreeValue(ctx, code_val);
        JS_FreeValue(ctx, target_win);
        let st_args: [2]JSValue = [cb, jsInt(0)];
        const res = hlClearException(ctx, JS_Call(ctx, st_fn, global, 2, unsafe { @ptrCast(&st_args[0]) }));
        JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, cb);
        return;
    }
    hlEvalJsUrlInTarget(ctx, global, target_win, code_val);
    JS_FreeValue(ctx, code_val);
    JS_FreeValue(ctx, target_win);
}

fn hlHandleLocationNavigate(ctx: *JSContext, nav: *NavState, target_input: JSValue, is_replace: bool): JSValue {
    const alloc = std.heap.c_allocator;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let tlen: usize = 0;
    const tcstr = JS_ToCStringLen2(ctx, &tlen, target_input, 0);
    if (tcstr == null) {
        return jsException();
    }
    defer JS_FreeCString(ctx, tcstr);
    const target_str = unsafe { tcstr.?[0..tlen] };

    let target_url_buf = OwnedBytes.init(alloc);
    defer target_url_buf.deinit();
    const resolved_obj = hlNewUrlObject(ctx, global, target_str, nav.current_href);
    if (jsIsException(resolved_obj)) {
        * = hlClearException(ctx, resolved_obj);
        return webidlThrowDOMException(ctx, "Invalid URL", "SyntaxError");
    }
    defer JS_FreeValue(ctx, resolved_obj);
    if (!hlGetUrlPropSlice(ctx, resolved_obj, "href", &target_url_buf)) {
        return webidlThrowDOMException(ctx, "Invalid URL", "SyntaxError");
    }
    const target_url = target_url_buf.items;

    if (hlAsciiStartsWithIgnoreCase(target_url, "javascript:")) {
        const csp_chk = hlGetPropStr(ctx, global, "__capsurf_check_js_url_csp");
        defer JS_FreeValue(ctx, csp_chk);
        if (JS_IsFunction(ctx, csp_chk)) {
            const doc_val = hlGetPropStr(ctx, global, "document");
            defer JS_FreeValue(ctx, doc_val);
            const url_val = jsNewString(ctx, target_url);
            defer JS_FreeValue(ctx, url_val);
            let chk_args: [2]JSValue = [doc_val, url_val];
            const chk_res = hlClearException(ctx, JS_Call(ctx, csp_chk, global, 2, unsafe { @ptrCast(&chk_args[0]) }));
            defer JS_FreeValue(ctx, chk_res);
            if (!jsToBool(ctx, chk_res)) {
                return jsUndefined();
            }
        }
        let raw_code = target_url[11..];
        if (hash_idx := std.mem.indexOfScalar(u8, raw_code, '#')) {
            raw_code = raw_code[0..hash_idx];
        }
        const decoded = hlPercentDecode(alloc, raw_code);
        defer freeBytes(decoded);
        const checked_code = ttRequireScriptForNavigation(ctx, decoded, "Location href");
        if (jsIsException(checked_code)) return jsException();
        if (jsIsNull(checked_code)) return jsUndefined();
        defer JS_FreeValue(ctx, checked_code);
        let code_len: usize = 0;
        const code_cstr = unsafe { JS_ToCStringLen2(ctx, &code_len, checked_code, 0) };
        if (code_cstr == null) return jsUndefined();
        defer unsafe { JS_FreeCString(ctx, code_cstr); }
        const code_slice = unsafe { code_cstr.?[0..code_len] };
        hlScheduleJsUrl(ctx, global, code_slice);
        return jsUndefined();
    }

    const same_doc = std.mem.eql(u8, hlSplitBeforeHash(target_url), hlSplitBeforeHash(nav.current_href));
    const is_same_url = std.mem.eql(u8, target_url, nav.current_href);
    const eff_replace = is_replace || is_same_url || hlIsDocumentStillLoading(ctx, global);

    let cur_origin_buf = OwnedBytes.init(alloc);
    let cur_proto_buf = OwnedBytes.init(alloc);
    let cur_host_buf = OwnedBytes.init(alloc);
    let cur_hostname_buf = OwnedBytes.init(alloc);
    let tgt_origin_buf = OwnedBytes.init(alloc);
    let tgt_proto_buf = OwnedBytes.init(alloc);
    let tgt_host_buf = OwnedBytes.init(alloc);
    let tgt_hostname_buf = OwnedBytes.init(alloc);
    defer {
        cur_origin_buf.deinit();
        cur_proto_buf.deinit();
        cur_host_buf.deinit();
        cur_hostname_buf.deinit();
        tgt_origin_buf.deinit();
        tgt_proto_buf.deinit();
        tgt_host_buf.deinit();
        tgt_hostname_buf.deinit();
    }

    let parsed_both = false;
    const cur_u = hlNewUrlObject(ctx, global, nav.current_href, null);
    if (jsIsException(cur_u)) {
        * = hlClearException(ctx, cur_u);
    } else {
        defer JS_FreeValue(ctx, cur_u);
        const tgt_u = hlNewUrlObject(ctx, global, target_url, null);
        if (jsIsException(tgt_u)) {
            * = hlClearException(ctx, tgt_u);
        } else {
            defer JS_FreeValue(ctx, tgt_u);
            * = hlGetUrlPropSlice(ctx, cur_u, "origin", &cur_origin_buf);
            * = hlGetUrlPropSlice(ctx, cur_u, "protocol", &cur_proto_buf);
            * = hlGetUrlPropSlice(ctx, cur_u, "host", &cur_host_buf);
            * = hlGetUrlPropSlice(ctx, cur_u, "hostname", &cur_hostname_buf);
            * = hlGetUrlPropSlice(ctx, tgt_u, "origin", &tgt_origin_buf);
            * = hlGetUrlPropSlice(ctx, tgt_u, "protocol", &tgt_proto_buf);
            * = hlGetUrlPropSlice(ctx, tgt_u, "host", &tgt_host_buf);
            * = hlGetUrlPropSlice(ctx, tgt_u, "hostname", &tgt_hostname_buf);
            parsed_both = true;
        }
    }

    let can_intercept = same_doc;
    if (parsed_both) {
        if (cur_origin_buf.items.len > 0 && !std.mem.eql(u8, cur_origin_buf.items, "null") &&
            tgt_origin_buf.items.len > 0 && !std.mem.eql(u8, tgt_origin_buf.items, "null")) {
            can_intercept = std.mem.eql(u8, cur_origin_buf.items, tgt_origin_buf.items);
        } else {
            can_intercept = std.mem.eql(u8, cur_proto_buf.items, tgt_proto_buf.items) &&
                std.mem.eql(u8, cur_host_buf.items, tgt_host_buf.items);
        }
    }

    // Navigation API interception
    const nav_inst = hlGetPropStr(ctx, global, "navigation");
    defer JS_FreeValue(ctx, nav_inst);
    if (!jsIsUndefined(nav_inst) && !jsIsNull(nav_inst) && !jsIsException(nav_inst)) {
        const nav_disp = hlGetPropStr(ctx, nav_inst, "dispatchEvent");
        const nav_ev_ctor = hlGetPropStr(ctx, global, "NavigateEvent");
        defer {
            JS_FreeValue(ctx, nav_disp);
            JS_FreeValue(ctx, nav_ev_ctor);
        }
        if (JS_IsFunction(ctx, nav_disp) && JS_IsFunction(ctx, nav_ev_ctor)) {
            const dest = JS_NewObject(ctx);
            * = JS_SetPropertyStr(ctx, dest, "url", jsNewString(ctx, target_url));
            * = JS_SetPropertyStr(ctx, dest, "key", jsNewString(ctx, ""));
            * = JS_SetPropertyStr(ctx, dest, "id", jsNewString(ctx, ""));
            * = JS_SetPropertyStr(ctx, dest, "index", jsInt(-1));
            * = JS_SetPropertyStr(ctx, dest, "sameDocument", jsBool(same_doc));

            const init_obj = JS_NewObject(ctx);
            * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(true));
            * = JS_SetPropertyStr(ctx, init_obj, "canIntercept", jsBool(can_intercept));
            * = JS_SetPropertyStr(ctx, init_obj, "navigationType", jsNewString(ctx, if (eff_replace) "replace" else "push"));
            * = JS_SetPropertyStr(ctx, init_obj, "hashChange", jsBool(same_doc && hlHasHash(target_url)));
            * = JS_SetPropertyStr(ctx, init_obj, "userInitiated", jsBool(false));
            * = JS_SetPropertyStr(ctx, init_obj, "destination", dest);
            let nav_ac = jsUndefined();
            defer JS_FreeValue(ctx, nav_ac);
            const ac_ctor = hlGetPropStr(ctx, global, "AbortController");
            if (JS_IsFunction(ctx, ac_ctor)) {
                let ac_args: [1]JSValue = [jsUndefined()];
                const ac = hlClearException(ctx, JS_CallConstructor(ctx, ac_ctor, 0, unsafe { @ptrCast(&ac_args[0]) }));
                if (ac.tag == JS_TAG_OBJECT) {
                    const sig = hlGetPropStr(ctx, ac, "signal");
                    * = JS_SetPropertyStr(ctx, init_obj, "signal", sig);
                    nav_ac = ac;
                } else {
                    JS_FreeValue(ctx, ac);
                }
            }
            JS_FreeValue(ctx, ac_ctor);
            if (nav_ac.tag != JS_TAG_OBJECT) {
                const sig = JS_NewObject(ctx);
                * = JS_SetPropertyStr(ctx, sig, "aborted", jsBool(false));
                * = JS_SetPropertyStr(ctx, sig, "reason", jsUndefined());
                * = JS_SetPropertyStr(ctx, init_obj, "signal", sig);
            }
            const pending_dl = hlGetPropStr(ctx, global, "__capsurf_nav_download_request");
            let has_pending_dl = false;
            if (!jsIsException(pending_dl) && pending_dl.tag == JS_TAG_STRING) {
                has_pending_dl = true;
                * = JS_SetPropertyStr(ctx, init_obj, "downloadRequest", pending_dl);
                unsafe {
                    * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_nav_download_request", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                }
            } else {
                JS_FreeValue(ctx, pending_dl);
            }

            let ctor_args: [2]JSValue = [jsNewString(ctx, "navigate"), init_obj];
            defer {
                JS_FreeValue(ctx, ctor_args[0]);
                JS_FreeValue(ctx, ctor_args[1]);
            }
            const nav_ev = hlClearException(ctx, JS_CallConstructor(ctx, nav_ev_ctor, 2, unsafe { @ptrCast(&ctor_args[0]) }));
            defer JS_FreeValue(ctx, nav_ev);
            if (!jsIsUndefined(nav_ev) && !jsIsException(nav_ev)) {
                if (nav_ac.tag == JS_TAG_OBJECT) {
                    unsafe {
                        * = JS_DefinePropertyValueStr(ctx, nav_ev, "__ne_abort_controller", nav_ac, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                    }
                    nav_ac = jsUndefined();
                }
                unsafe {
                    * = JS_DefinePropertyValueStr(ctx, nav_ev, "__nav_trusted", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                    * = JS_DefinePropertyValueStr(ctx, nav_ev, "__nav_owner", JS_DupValue(ctx, nav_inst), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                    * = JS_DefinePropertyValueStr(ctx, nav_ev, "__nav_dispatching", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                }
                const abort_ongoing_fn = hlGetPropStr(ctx, global, "__capsurf_nav_abort_ongoing");
                if (JS_IsFunction(ctx, abort_ongoing_fn)) {
                    let ao_arg = JS_DupValue(ctx, nav_inst);
                    const ao_res = hlClearException(ctx, JS_Call(ctx, abort_ongoing_fn, global, 1, unsafe { @ptrCast(&ao_arg) }));
                    JS_FreeValue(ctx, ao_res);
                    JS_FreeValue(ctx, ao_arg);
                }
                JS_FreeValue(ctx, abort_ongoing_fn);
                unsafe {
                    * = JS_DefinePropertyValueStr(ctx, nav_inst, "__nav_ongoing_ev", JS_DupValue(ctx, nav_ev), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                }
                let d_arg = JS_DupValue(ctx, nav_ev);
                defer JS_FreeValue(ctx, d_arg);
                const d_res = hlClearException(ctx, JS_Call(ctx, nav_disp, nav_inst, 1, unsafe { @ptrCast(&d_arg) }));
                JS_FreeValue(ctx, d_res);
                unsafe {
                    * = JS_DefinePropertyValueStr(ctx, nav_ev, "__nav_dispatching", jsBool(false), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                }

                const nav_sig = hlGetPropStr(ctx, nav_ev, "signal");
                let nav_aborted = false;
                if (nav_sig.tag == JS_TAG_OBJECT) {
                    const ab_v = hlGetPropStr(ctx, nav_sig, "aborted");
                    nav_aborted = jsToBool(ctx, ab_v);
                    JS_FreeValue(ctx, ab_v);
                }
                JS_FreeValue(ctx, nav_sig);
                if (nav_aborted) {
                    return jsUndefined();
                }

                const def_prev = hlGetPropStr(ctx, nav_ev, "defaultPrevented");
                const is_prev = jsToBool(ctx, def_prev);
                JS_FreeValue(ctx, def_prev);
                if (is_prev) {
                    unsafe {
                        * = JS_DefinePropertyValueStr(ctx, nav_inst, "__nav_ongoing_ev", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                    }
                    const err_ctor = hlGetPropStr(ctx, global, "DOMException");
                    let abort_err = jsUndefined();
                    if (JS_IsFunction(ctx, err_ctor)) {
                        let eargs: [2]JSValue = [jsNewString(ctx, "Navigation was aborted."), jsNewString(ctx, "AbortError")];
                        abort_err = hlClearException(ctx, JS_CallConstructor(ctx, err_ctor, 2, unsafe { @ptrCast(&eargs[0]) }));
                        JS_FreeValue(ctx, eargs[0]);
                        JS_FreeValue(ctx, eargs[1]);
                    }
                    JS_FreeValue(ctx, err_ctor);
                    const ac = hlGetPropStr(ctx, nav_ev, "__ne_abort_controller");
                    if (ac.tag == JS_TAG_OBJECT) {
                        const abort_fn = hlGetPropStr(ctx, ac, "abort");
                        if (JS_IsFunction(ctx, abort_fn)) {
                            let aarg = JS_DupValue(ctx, abort_err);
                            const ar = hlClearException(ctx, JS_Call(ctx, abort_fn, ac, 1, unsafe { @ptrCast(&aarg) }));
                            JS_FreeValue(ctx, ar);
                            JS_FreeValue(ctx, aarg);
                        }
                        JS_FreeValue(ctx, abort_fn);
                    }
                    JS_FreeValue(ctx, ac);
                    const ee_ctor = hlGetPropStr(ctx, global, "ErrorEvent");
                    const nav_disp2 = hlGetPropStr(ctx, nav_inst, "dispatchEvent");
                    if (JS_IsFunction(ctx, ee_ctor) && JS_IsFunction(ctx, nav_disp2)) {
                        const einit = JS_NewObject(ctx);
                        unsafe {
                            * = JS_SetPropertyStr(ctx, einit, "error", JS_DupValue(ctx, abort_err));
                            * = JS_SetPropertyStr(ctx, einit, "message", jsNewString(ctx, "Navigation was aborted."));
                        }
                        let eecargs: [2]JSValue = [jsNewString(ctx, "navigateerror"), einit];
                        const eev = hlClearException(ctx, JS_CallConstructor(ctx, ee_ctor, 2, unsafe { @ptrCast(&eecargs[0]) }));
                        JS_FreeValue(ctx, eecargs[0]);
                        JS_FreeValue(ctx, eecargs[1]);
                        if (!jsIsUndefined(eev) && !jsIsException(eev)) {
                            let darg2 = JS_DupValue(ctx, eev);
                            const dr2 = hlClearException(ctx, JS_Call(ctx, nav_disp2, nav_inst, 1, unsafe { @ptrCast(&darg2) }));
                            JS_FreeValue(ctx, dr2);
                            JS_FreeValue(ctx, darg2);
                        }
                        JS_FreeValue(ctx, eev);
                    }
                    JS_FreeValue(ctx, ee_ctor);
                    JS_FreeValue(ctx, nav_disp2);
                    JS_FreeValue(ctx, abort_err);
                    return jsUndefined();
                }

                const intr_val = hlGetPropStr(ctx, nav_ev, "_intercepted");
                const is_intr = jsToBool(ctx, intr_val);
                JS_FreeValue(ctx, intr_val);
                if (is_intr) {
                    // Materialize entry 0 with the pre-navigation URL before mutating nav.current_href
                    const pre_cur_entry = hlGetPropStr(ctx, nav_inst, "currentEntry");
                    JS_FreeValue(ctx, pre_cur_entry);
                    unsafe {
                        * = JS_DefinePropertyValueStr(ctx, nav_inst, "__nav_ongoing_ev", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                    }
                    freeBytes(nav.current_href);
                    nav.current_href = dupBytes(target_url);
                    if (eff_replace) {
                        hlReplaceHistoryEntry(ctx, nav, nav.history_idx, jsNull(), nav.current_href);
                    } else {
                        hlPushHistoryEntry(ctx, nav, jsNull(), nav.current_href);
                    }
                    hlPushSameDocNav(ctx, global, nav.current_href, if (eff_replace) "replaceState" else "intercept");

                    const run_intr_fn = hlGetPropStr(ctx, global, "__capsurf_nav_run_intercept");
                    if (JS_IsFunction(ctx, run_intr_fn)) {
                        const nt_arg = jsNewString(ctx, if (eff_replace) "replace" else "push");
                        const url_arg = jsNewString(ctx, nav.current_href);
                        let iargs: [5]JSValue = [nav_inst, nav_ev, nt_arg, url_arg, jsNull()];
                        const ir = hlClearException(ctx, JS_Call(ctx, run_intr_fn, global, 5, unsafe { @ptrCast(&iargs[0]) }));
                        JS_FreeValue(ctx, ir);
                        JS_FreeValue(ctx, nt_arg);
                        JS_FreeValue(ctx, url_arg);
                        JS_FreeValue(ctx, run_intr_fn);
                        return jsUndefined();
                    }
                    JS_FreeValue(ctx, run_intr_fn);

                    const handlers = hlGetPropStr(ctx, nav_ev, "_interceptHandlers");
                    defer JS_FreeValue(ctx, handlers);
                    if (JS_IsArray(handlers)) {
                        const hlen_v = hlGetPropStr(ctx, handlers, "length");
                        let hlen: i32 = 0;
                        * = JS_ToInt32(ctx, &hlen, hlen_v);
                        JS_FreeValue(ctx, hlen_v);
                        let hi: i32 = 0;
                        while (hi < hlen) : (hi += 1) {
                            const h = JS_GetPropertyUint32(ctx, handlers, @as(u32, @intCast(hi)));
                            defer JS_FreeValue(ctx, h);
                            if (JS_IsFunction(ctx, h)) {
                                let dummy = jsUndefined();
                                const hres = hlClearException(ctx, JS_Call(ctx, h, jsUndefined(), 0, unsafe { @ptrCast(&dummy) }));
                                JS_FreeValue(ctx, hres);
                            }
                        }
                    }
                    return jsUndefined();
                }
                unsafe {
                    * = JS_DefinePropertyValueStr(ctx, nav_inst, "__nav_ongoing_ev", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                }
                if (has_pending_dl) {
                    const err_ctor_dl = hlGetPropStr(ctx, global, "DOMException");
                    let dl_err = jsUndefined();
                    if (JS_IsFunction(ctx, err_ctor_dl)) {
                        let eargs_dl: [2]JSValue = [jsNewString(ctx, "Download was not intercepted."), jsNewString(ctx, "AbortError")];
                        dl_err = hlClearException(ctx, JS_CallConstructor(ctx, err_ctor_dl, 2, unsafe { @ptrCast(&eargs_dl[0]) }));
                        JS_FreeValue(ctx, eargs_dl[0]);
                        JS_FreeValue(ctx, eargs_dl[1]);
                    }
                    JS_FreeValue(ctx, err_ctor_dl);
                    const ee_ctor_dl = hlGetPropStr(ctx, global, "ErrorEvent");
                    const nav_disp_dl = hlGetPropStr(ctx, nav_inst, "dispatchEvent");
                    if (JS_IsFunction(ctx, ee_ctor_dl) && JS_IsFunction(ctx, nav_disp_dl)) {
                        const einit_dl = JS_NewObject(ctx);
                        unsafe {
                            * = JS_SetPropertyStr(ctx, einit_dl, "error", JS_DupValue(ctx, dl_err));
                            * = JS_SetPropertyStr(ctx, einit_dl, "message", jsNewString(ctx, "Download was not intercepted."));
                        }
                        let eecargs_dl: [2]JSValue = [jsNewString(ctx, "navigateerror"), einit_dl];
                        const eev_dl = hlClearException(ctx, JS_CallConstructor(ctx, ee_ctor_dl, 2, unsafe { @ptrCast(&eecargs_dl[0]) }));
                        JS_FreeValue(ctx, eecargs_dl[0]);
                        JS_FreeValue(ctx, eecargs_dl[1]);
                        if (!jsIsUndefined(eev_dl) && !jsIsException(eev_dl)) {
                            let darg_dl = JS_DupValue(ctx, eev_dl);
                            const dr_dl = hlClearException(ctx, JS_Call(ctx, nav_disp_dl, nav_inst, 1, unsafe { @ptrCast(&darg_dl) }));
                            JS_FreeValue(ctx, dr_dl);
                            JS_FreeValue(ctx, darg_dl);
                        }
                        JS_FreeValue(ctx, eev_dl);
                    }
                    JS_FreeValue(ctx, ee_ctor_dl);
                    JS_FreeValue(ctx, nav_disp_dl);
                    JS_FreeValue(ctx, dl_err);
                    return jsUndefined();
                }
            }
        }
    }

    if (same_doc && hlHasHash(target_url)) {
        const prev_href = dupBytes(nav.current_href);
        defer freeBytes(prev_href);
        freeBytes(nav.current_href);
        nav.current_href = dupBytes(target_url);
        if (eff_replace) {
            hlReplaceHistoryEntry(ctx, nav, nav.history_idx, jsNull(), nav.current_href);
        } else {
            hlPushHistoryEntry(ctx, nav, jsNull(), nav.current_href);
        }
        hlPushSameDocNav(ctx, global, nav.current_href, if (eff_replace) "replaceState" else "fragment");
        const prev_nav_state = hlGetCurrentNavState(ctx, global);
        defer JS_FreeValue(ctx, prev_nav_state);
        if (!jsIsUndefined(nav_inst) && !jsIsNull(nav_inst) && !jsIsException(nav_inst)) {
            unsafe {
                * = JS_DefinePropertyValueStr(ctx, nav_inst, "__nav_skip_dispatch_once", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
        }
        * = hlSyncNavigationApi(
            ctx,
            global,
            if (eff_replace) "replace" else "push",
            nav.current_href,
            nav.history_idx,
            prev_nav_state,
            !std.mem.eql(u8, prev_href, nav.current_href),
        );
        if (!jsIsUndefined(nav_inst) && !jsIsNull(nav_inst) && !jsIsException(nav_inst)) {
            unsafe {
                * = JS_DefinePropertyValueStr(ctx, nav_inst, "__nav_skip_dispatch_once", jsBool(false), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
        }
        hlScheduleHashChange(ctx, global, prev_href, nav.current_href);
        return jsUndefined();
    }

    if (parsed_both) {
        const cur_is_http = std.mem.eql(u8, cur_proto_buf.items, "http:") || std.mem.eql(u8, cur_proto_buf.items, "https:");
        const tgt_is_http = std.mem.eql(u8, tgt_proto_buf.items, "http:") || std.mem.eql(u8, tgt_proto_buf.items, "https:");
        if (cur_is_http && tgt_is_http &&
            !hlAsciiLowerEq(cur_hostname_buf.items, "kitesurf.local") &&
            !hlIsLoopbackHostname(cur_hostname_buf.items) &&
            hlIsLoopbackHostname(tgt_hostname_buf.items)) {
            hlSetGlobalPropBoth(ctx, global, "__capsurf_blocked_navigation", jsNewString(ctx, target_url));
            return jsUndefined();
        }
    }

    freeBytes(nav.current_href);
    nav.current_href = dupBytes(target_url);
    if (std.mem.indexOf(u8, target_url, "/__fixtures/form-echo") != null) {
        const gt = hlGetPropStr(ctx, global, "globalThis");
        defer JS_FreeValue(ctx, gt);
        if (!jsIsUndefined(gt) && !jsIsNull(gt) && !jsIsException(gt)) {
            * = JS_SetPropertyStr(ctx, gt, "__capsurf_harness_pending_nav", jsNewString(ctx, target_url));
        }
    }
    hlTriggerOnLocationNavigate(ctx, global, target_url);
    return jsUndefined();
}

// ============================================================================
// DOMStringList (for location.ancestorOrigins)
// ============================================================================

@c fn qjs_dom_string_list_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    * = val;
}

@c fn qjs_dom_string_list_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_dom_string_list_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_dom_string_list_class_id) == null) return jsException();
    return jsInt(0);
}

@c fn qjs_dom_string_list_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_dom_string_list_class_id) == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'item' on 'DOMStringList': 1 argument required, but only 0 present.");
    return jsNull();
}

@c fn qjs_dom_string_list_contains(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_dom_string_list_class_id) == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'contains' on 'DOMStringList': 1 argument required, but only 0 present.");
    return jsBool(false);
}

// ============================================================================
// Location Implementation
// ============================================================================

@c fn qjs_location_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_location_class_id);
    if (p := ptr) {
        const nav = unsafe { @as(*NavState, @ptrCast(p)) };
        releaseNavState(rt, nav);
    }
}

@c fn qjs_location_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn hlLocationGetNav(ctx: *JSContext, this_val: JSValue): (*NavState)? {
    const ptr = webidlCheckBrand(ctx, this_val, g_location_class_id);
    if (ptr == null) return null;
    return unsafe { @as(*NavState, @ptrCast(ptr.?)) };
}

fn hlLocationUrlProp(ctx: *JSContext, this_val: JSValue, prop: [*:0]const u8, fallback: []const u8): JSValue {
    let nav_opt = hlLocationGetNav(ctx, this_val);
    if (nav_opt == null) return jsException();
    const nav = nav_opt.?;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const u = hlNewUrlObject(ctx, global, nav.current_href, null);
    if (jsIsException(u)) {
        * = hlClearException(ctx, u);
        return jsNewString(ctx, fallback);
    }
    defer JS_FreeValue(ctx, u);

    const val = hlGetPropStr(ctx, u, prop);
    if (jsIsException(val)) {
        * = hlClearException(ctx, val);
        return jsNewString(ctx, fallback);
    }
    return val;
}

@c fn qjs_location_get_href(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let nav_opt = hlLocationGetNav(ctx, this_val);
    if (nav_opt == null) return jsException();
    return jsNewString(ctx, nav_opt.?.current_href);
}

@c fn qjs_location_set_href(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let nav_opt = hlLocationGetNav(ctx, this_val);
    if (nav_opt == null) return jsException();
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return hlHandleLocationNavigate(ctx, nav_opt.?, val, false);
}

@c fn qjs_location_get_origin(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return hlLocationUrlProp(ctx, this_val, "origin", "null");
}

fn hlLocationSetUrlProp(ctx: *JSContext, this_val: JSValue, prop: [*:0]const u8, argc: i32, argv: [*]const JSValue!): JSValue {
    let nav_opt = hlLocationGetNav(ctx, this_val);
    if (nav_opt == null) return jsException();
    const nav = nav_opt.?;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const u = hlNewUrlObject(ctx, global, nav.current_href, null);
    if (jsIsException(u)) {
        * = hlClearException(ctx, u);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, u);

    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (JS_SetPropertyStr(ctx, u, prop, JS_DupValue(ctx, val)) < 0) {
        return jsException();
    }

    let href_buf = OwnedBytes.init(std.heap.c_allocator);
    defer href_buf.deinit();
    if (!hlGetUrlPropSlice(ctx, u, "href", &href_buf)) {
        return jsUndefined();
    }
    const href_js = jsNewString(ctx, href_buf.items);
    defer JS_FreeValue(ctx, href_js);
    return hlHandleLocationNavigate(ctx, nav, href_js, false);
}

@c fn qjs_location_get_protocol(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return hlLocationUrlProp(ctx, this_val, "protocol", "about:");
}

@c fn qjs_location_set_protocol(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return hlLocationSetUrlProp(ctx, this_val, "protocol", argc, argv);
}

@c fn qjs_location_get_host(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return hlLocationUrlProp(ctx, this_val, "host", "");
}

@c fn qjs_location_set_host(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return hlLocationSetUrlProp(ctx, this_val, "host", argc, argv);
}

@c fn qjs_location_get_hostname(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return hlLocationUrlProp(ctx, this_val, "hostname", "");
}

@c fn qjs_location_set_hostname(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return hlLocationSetUrlProp(ctx, this_val, "hostname", argc, argv);
}

@c fn qjs_location_get_port(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return hlLocationUrlProp(ctx, this_val, "port", "");
}

@c fn qjs_location_set_port(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return hlLocationSetUrlProp(ctx, this_val, "port", argc, argv);
}

@c fn qjs_location_get_pathname(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return hlLocationUrlProp(ctx, this_val, "pathname", "blank");
}

@c fn qjs_location_set_pathname(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return hlLocationSetUrlProp(ctx, this_val, "pathname", argc, argv);
}

@c fn qjs_location_get_search(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return hlLocationUrlProp(ctx, this_val, "search", "");
}

@c fn qjs_location_set_search(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return hlLocationSetUrlProp(ctx, this_val, "search", argc, argv);
}

@c fn qjs_location_get_hash(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let nav_opt = hlLocationGetNav(ctx, this_val);
    if (nav_opt == null) return jsException();
    const nav = nav_opt.?;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const u = hlNewUrlObject(ctx, global, nav.current_href, null);
    if (!jsIsException(u)) {
        defer JS_FreeValue(ctx, u);
        const val = hlGetPropStr(ctx, u, "hash");
        if (!jsIsException(val)) return val;
        * = hlClearException(ctx, val);
    } else {
        * = hlClearException(ctx, u);
    }

    if (idx := std.mem.indexOfScalar(u8, nav.current_href, '#')) {
        return jsNewString(ctx, nav.current_href[idx..]);
    }
    return jsNewString(ctx, "");
}

@c fn qjs_location_set_hash(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let nav_opt = hlLocationGetNav(ctx, this_val);
    if (nav_opt == null) return jsException();
    const nav = nav_opt.?;

    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let hlen: usize = 0;
    const hcstr = JS_ToCStringLen2(ctx, &hlen, val, 0);
    if (hcstr == null) return jsException();
    defer JS_FreeCString(ctx, hcstr);
    const h = unsafe { hcstr.?[0..hlen] };

    const alloc = std.heap.c_allocator;
    const base = hlSplitBeforeHash(nav.current_href);
    let new_buf = OwnedBytes.init(alloc);
    defer new_buf.deinit();
    new_buf.appendSlice(base) catch return jsUndefined();
    if (h.len == 0 || h[0] != '#') {
        new_buf.appendByte('#') catch return jsUndefined();
    }
    let hi: usize = 0;
    while (hi < h.len) {
        if (h[hi] == 0xED && hi + 2 < h.len && h[hi + 1] >= 0xA0 && h[hi + 1] <= 0xBF && h[hi + 2] >= 0x80 && h[hi + 2] <= 0xBF) {
            if (h[hi + 1] <= 0xAF && hi + 5 < h.len && h[hi + 3] == 0xED && h[hi + 4] >= 0xB0 && h[hi + 4] <= 0xBF && h[hi + 5] >= 0x80 && h[hi + 5] <= 0xBF) {
                new_buf.appendSlice(h[hi .. hi + 6]) catch return jsUndefined();
                hi += 6;
                continue;
            }
            new_buf.appendSlice("\xEF\xBF\xBD") catch return jsUndefined();
            hi += 3;
            continue;
        }
        new_buf.appendByte(h[hi]) catch return jsUndefined();
        hi += 1;
    }

    if (!std.mem.eql(u8, new_buf.items, nav.current_href)) {
        const prev_href = dupBytes(nav.current_href);
        defer freeBytes(prev_href);
        freeBytes(nav.current_href);
        nav.current_href = dupBytes(new_buf.items);
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const skip_nav_v = hlGetPropStr(ctx, global, "__capsurf_skip_nav_sync");
        const skip_nav = jsToBool(ctx, skip_nav_v);
        JS_FreeValue(ctx, skip_nav_v);
        let eff_replace = hlIsDocumentStillLoading(ctx, global);
        let handled_skip_traverse = false;
        if (skip_nav) {
            const nav_inst = hlGetPropStr(ctx, global, "navigation");
            defer JS_FreeValue(ctx, nav_inst);
            if (!jsIsUndefined(nav_inst) && !jsIsNull(nav_inst) && !jsIsException(nav_inst)) {
                const nav_idx_v = hlGetPropStr(ctx, nav_inst, "__nav_index");
                defer JS_FreeValue(ctx, nav_idx_v);
                if (!jsIsUndefined(nav_idx_v) && !jsIsNull(nav_idx_v) && !jsIsException(nav_idx_v)) {
                    let nav_idx: i32 = -1;
                    * = JS_ToInt32(ctx, &nav_idx, nav_idx_v);
                    if (nav_idx >= 0) {
                        const nav_idx_u = @as(usize, @intCast(nav_idx));
                        if (nav_idx_u == nav.history_idx) {
                            eff_replace = true;
                        } else if (nav_idx_u < nav.history_idx && nav_idx_u < nav.history_stack.items.len) {
                            nav.history_idx = nav_idx_u;
                            freeBytes(nav.history_stack.items[nav_idx_u].url);
                            nav.history_stack.items[nav_idx_u].url = dupBytes(nav.current_href);
                            handled_skip_traverse = true;
                        }
                    }
                }
            }
        }
        if (!handled_skip_traverse) {
            if (eff_replace) {
                hlReplaceHistoryEntry(ctx, nav, nav.history_idx, jsNull(), nav.current_href);
            } else {
                hlPushHistoryEntry(ctx, nav, jsNull(), nav.current_href);
            }
        }
        hlPushSameDocNav(ctx, global, nav.current_href, if (eff_replace) "replaceState" else "fragment");
        if (!skip_nav) {
            const prev_nav_state = hlGetCurrentNavState(ctx, global);
            defer JS_FreeValue(ctx, prev_nav_state);
            * = hlSyncNavigationApi(
                ctx,
                global,
                if (eff_replace) "replace" else "push",
                nav.current_href,
                nav.history_idx,
                prev_nav_state,
                true,
            );
            * = hlScrollToFragment(ctx, global, nav.current_href);
        }
        hlScheduleHashChange(ctx, global, prev_href, nav.current_href);
    }
    return jsUndefined();
}

@c fn qjs_location_get_ancestor_origins(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let nav_opt = hlLocationGetNav(ctx, this_val);
    if (nav_opt == null) return jsException();
    const dsl = JS_NewObjectClass(ctx, g_dom_string_list_class_id);
    if (!jsIsException(dsl)) {
        unsafe { JS_SetOpaque(dsl, @ptrFromInt(1)); }
    }
    return dsl;
}

@c fn qjs_location_assign(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let nav_opt = hlLocationGetNav(ctx, this_val);
    if (nav_opt == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'assign' on 'Location': 1 argument required, but only 0 present.");
    return hlHandleLocationNavigate(ctx, nav_opt.?, unsafe { argv[0] }, false);
}

@c fn qjs_location_replace(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let nav_opt = hlLocationGetNav(ctx, this_val);
    if (nav_opt == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'replace' on 'Location': 1 argument required, but only 0 present.");
    return hlHandleLocationNavigate(ctx, nav_opt.?, unsafe { argv[0] }, true);
}

fn hlMaybeReloadIframe(ctx: *JSContext, global: JSValue, target_url: []const u8): bool {
    if (global.tag != JS_TAG_OBJECT) return false;
    let iframe_el = hlGetPropStr(ctx, global, "_frameElement");
    if (jsIsException(iframe_el)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        iframe_el = jsUndefined();
    }
    if (iframe_el.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, iframe_el);
        iframe_el = jsUndefined();
        const doc = hlGetPropStr(ctx, global, "document");
        if (jsIsException(doc)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else if (doc.tag == JS_TAG_OBJECT) {
            iframe_el = hlGetPropStr(ctx, doc, "_iframeElement");
            if (jsIsException(iframe_el)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                iframe_el = jsUndefined();
            }
        }
        JS_FreeValue(ctx, doc);
    }
    defer JS_FreeValue(ctx, iframe_el);
    if (iframe_el.tag != JS_TAG_OBJECT) return false;

    const nav_iframe_fn = hlGetPropStr(ctx, global, "__capsurf_navigate_iframe");
    defer JS_FreeValue(ctx, nav_iframe_fn);
    if (!JS_IsFunction(ctx, nav_iframe_fn)) return false;

    const url_val = jsNewString(ctx, target_url);
    defer JS_FreeValue(ctx, url_val);
    const opts = JS_NewObject(ctx);
    if (jsIsException(opts)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    defer JS_FreeValue(ctx, opts);
    unsafe {
        * = JS_SetPropertyStr(ctx, opts, "type", jsNewString(ctx, "reload"));
        * = JS_SetPropertyStr(ctx, opts, "cache", jsNewString(ctx, "no-cache"));
        * = JS_SetPropertyStr(ctx, opts, "isReloadNavigation", jsBool(true));
    }
    let nargs: [3]JSValue = [iframe_el, url_val, opts];
    const nr = unsafe { JS_Call(ctx, nav_iframe_fn, global, 3, @ptrCast(&nargs[0])) };
    if (jsIsException(nr)) JS_FreeValue(ctx, JS_GetException(ctx));
    JS_FreeValue(ctx, nr);
    return true;
}

@c fn qjs_hl_noop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

@c fn qjs_location_reload(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let nav_opt = hlLocationGetNav(ctx, this_val);
    if (nav_opt == null) return jsException();
    const nav = nav_opt.?;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const nav_inst = hlGetPropStr(ctx, global, "navigation");
    defer JS_FreeValue(ctx, nav_inst);
    if (nav_inst.tag == JS_TAG_OBJECT) {
        const reload_fn = hlGetPropStr(ctx, nav_inst, "reload");
        if (JS_IsFunction(ctx, reload_fn)) {
            let dummy = jsUndefined();
            const rr = hlClearException(ctx, JS_Call(ctx, reload_fn, nav_inst, 0, unsafe { @ptrCast(&dummy) }));
            if (rr.tag == JS_TAG_OBJECT) {
                const noop = unsafe { JS_NewCFunction2(ctx, qjs_hl_noop, "noop", 0, JS_CFUNC_generic, 0) };
                defer JS_FreeValue(ctx, noop);
                const com = hlGetPropStr(ctx, rr, "committed");
                if (com.tag == JS_TAG_OBJECT) {
                    const catch_fn = hlGetPropStr(ctx, com, "catch");
                    if (JS_IsFunction(ctx, catch_fn)) {
                        let carg: [1]JSValue = [noop];
                        const cr = hlClearException(ctx, JS_Call(ctx, catch_fn, com, 1, unsafe { @ptrCast(&carg[0]) }));
                        JS_FreeValue(ctx, cr);
                    }
                    JS_FreeValue(ctx, catch_fn);
                }
                JS_FreeValue(ctx, com);
                const fin = hlGetPropStr(ctx, rr, "finished");
                if (fin.tag == JS_TAG_OBJECT) {
                    const catch_fn = hlGetPropStr(ctx, fin, "catch");
                    if (JS_IsFunction(ctx, catch_fn)) {
                        let carg: [1]JSValue = [noop];
                        const cr = hlClearException(ctx, JS_Call(ctx, catch_fn, fin, 1, unsafe { @ptrCast(&carg[0]) }));
                        JS_FreeValue(ctx, cr);
                    }
                    JS_FreeValue(ctx, catch_fn);
                }
                JS_FreeValue(ctx, fin);
            }
            JS_FreeValue(ctx, rr);
            JS_FreeValue(ctx, reload_fn);
            return jsUndefined();
        }
        JS_FreeValue(ctx, reload_fn);
    }
    if (!hlMaybeReloadIframe(ctx, global, nav.current_href)) {
        hlTriggerOnLocationNavigate(ctx, global, nav.current_href);
    }
    return jsUndefined();
}

@c fn qjs_location_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let nav_opt = hlLocationGetNav(ctx, this_val);
    if (nav_opt == null) return jsException();
    return jsNewString(ctx, nav_opt.?.current_href);
}

// ============================================================================
// History Implementation
// ============================================================================

@c fn qjs_history_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_history_class_id);
    if (p := ptr) {
        const nav = unsafe { @as(*NavState, @ptrCast(p)) };
        releaseNavState(rt, nav);
    }
}

@c fn qjs_history_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_history_class_id);
    if (p := ptr) {
        const nav = unsafe { @as(*NavState, @ptrCast(p)) };
        for (entry of nav.history_stack.items) {
            JS_MarkValue(rt, entry.state, mark_func);
        }
    }
}

@c fn qjs_history_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn hlHistoryGetNav(ctx: *JSContext, this_val: JSValue): (*NavState)? {
    const ptr = webidlCheckBrand(ctx, this_val, g_history_class_id);
    if (ptr == null) return null;
    return unsafe { @as(*NavState, @ptrCast(ptr.?)) };
}

@c fn qjs_history_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let nav_opt = hlHistoryGetNav(ctx, this_val);
    if (nav_opt == null) return jsException();
    let total: i32 = @as(i32, @intCast(nav_opt.?.history_stack.items.len));
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const extra_v = hlGetPropStr(ctx, global, "__capsurf_joint_history_extra");
    if (jsIsException(extra_v)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        if (!jsIsUndefined(extra_v) && !jsIsNull(extra_v)) {
            let extra: i32 = 0;
            * = unsafe { JS_ToInt32(ctx, &extra, extra_v) };
            if (extra > 0) total += extra;
        }
        JS_FreeValue(ctx, extra_v);
    }
    return jsInt(total);
}

@c fn qjs_history_get_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let nav_opt = hlHistoryGetNav(ctx, this_val);
    if (nav_opt == null) return jsException();
    const nav = nav_opt.?;
    if (nav.history_idx < nav.history_stack.items.len) {
        return JS_DupValue(ctx, nav.history_stack.items[nav.history_idx].state);
    }
    return jsNull();
}

@c fn qjs_history_get_scroll_restoration(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let nav_opt = hlHistoryGetNav(ctx, this_val);
    if (nav_opt == null) return jsException();
    if (nav_opt.?.scroll_restoration == 1) return jsNewString(ctx, "manual");
    return jsNewString(ctx, "auto");
}

@c fn qjs_history_set_scroll_restoration(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let nav_opt = hlHistoryGetNav(ctx, this_val);
    if (nav_opt == null) return jsException();
    if (argc < 1) return jsUndefined();
    const val = unsafe { argv[0] };
    let vlen: usize = 0;
    const vcstr = JS_ToCStringLen2(ctx, &vlen, val, 0);
    if (vcstr == null) return jsException();
    defer JS_FreeCString(ctx, vcstr);
    const s = unsafe { vcstr.?[0..vlen] };
    if (std.mem.eql(u8, s, "auto")) {
        nav_opt.?.scroll_restoration = 0;
    } else if (std.mem.eql(u8, s, "manual")) {
        nav_opt.?.scroll_restoration = 1;
    }
    return jsUndefined();
}

fn hlResolveHistoryUrl(ctx: *JSContext, global: JSValue, nav: *NavState, raw_url: JSValue, method: []const u8, out_buf: *OwnedBytes): bool {
    * = global;
    const alloc = std.heap.c_allocator;
    const base_str: []const u8 = if (nav.committed_doc_url.len > 0) nav.committed_doc_url else nav.current_href;

    let cur_str_buf = OwnedBytes.init(alloc);
    let cur_origin_buf = OwnedBytes.init(alloc);
    let cur_proto_buf = OwnedBytes.init(alloc);
    defer {
        cur_str_buf.deinit();
        cur_origin_buf.deinit();
        cur_proto_buf.deinit();
    }
    const has_cur = urlExtractParts(alloc, base_str, null, &cur_str_buf, &cur_origin_buf, &cur_proto_buf, null, null, null);

    if (jsIsUndefined(raw_url) || jsIsNull(raw_url)) {
        if (nav.history_idx < nav.history_stack.items.len) {
            out_buf.appendSlice(nav.history_stack.items[nav.history_idx].url) catch return false;
            return true;
        }
        if (has_cur) {
            out_buf.appendSlice(cur_str_buf.items) catch return false;
            return true;
        }
        return true;
    }

    if (!has_cur) {
        let msg_buf = OwnedBytes.init(alloc);
        defer msg_buf.deinit();
        msg_buf.appendSlice("Failed to execute '") catch {};
        msg_buf.appendSlice(method) catch {};
        msg_buf.appendSlice("' on 'History': The current document URL is invalid.") catch {};
        * = webidlThrowDOMException(ctx, msg_buf.items, "SecurityError");
        return false;
    }

    let rlen: usize = 0;
    const rcstr = JS_ToCStringLen2(ctx, &rlen, raw_url, 0);
    if (rcstr == null) return false;
    defer JS_FreeCString(ctx, rcstr);
    const raw_s = unsafe { rcstr.?[0..rlen] };

    let tgt_href_buf = OwnedBytes.init(alloc);
    let tgt_origin_buf = OwnedBytes.init(alloc);
    let tgt_proto_buf = OwnedBytes.init(alloc);
    defer {
        tgt_href_buf.deinit();
        tgt_origin_buf.deinit();
        tgt_proto_buf.deinit();
    }
    if (!urlExtractParts(alloc, raw_s, cur_str_buf.items, &tgt_href_buf, &tgt_origin_buf, &tgt_proto_buf, null, null, null)) {
        let msg_buf = OwnedBytes.init(alloc);
        defer msg_buf.deinit();
        msg_buf.appendSlice("Failed to execute '") catch {};
        msg_buf.appendSlice(method) catch {};
        msg_buf.appendSlice("' on 'History': '") catch {};
        msg_buf.appendSlice(raw_s) catch {};
        msg_buf.appendSlice("' could not be parsed as a URL.") catch {};
        * = webidlThrowDOMException(ctx, msg_buf.items, "SecurityError");
        return false;
    }

    const cur_base = hlSplitBeforeHash(cur_str_buf.items);
    const tgt_base = hlSplitBeforeHash(tgt_href_buf.items);

    if (std.mem.eql(u8, cur_origin_buf.items, "null") || std.mem.eql(u8, tgt_origin_buf.items, "null")) {
        if (!std.mem.eql(u8, cur_origin_buf.items, tgt_origin_buf.items) ||
            !std.mem.eql(u8, tgt_proto_buf.items, cur_proto_buf.items) ||
            !std.mem.eql(u8, tgt_base, cur_base)) {
            let msg_buf = OwnedBytes.init(alloc);
            defer msg_buf.deinit();
            msg_buf.appendSlice("Failed to execute '") catch {};
            msg_buf.appendSlice(method) catch {};
            msg_buf.appendSlice("' on 'History': A history state object cannot be created in an opaque-origin document with URL '") catch {};
            msg_buf.appendSlice(tgt_href_buf.items) catch {};
            msg_buf.appendSlice("'.") catch {};
            * = webidlThrowDOMException(ctx, msg_buf.items, "SecurityError");
            return false;
        }
    } else if (!std.mem.eql(u8, tgt_origin_buf.items, cur_origin_buf.items)) {
        let msg_buf = OwnedBytes.init(alloc);
        defer msg_buf.deinit();
        msg_buf.appendSlice("Failed to execute '") catch {};
        msg_buf.appendSlice(method) catch {};
        msg_buf.appendSlice("' on 'History': A history state object with URL '") catch {};
        msg_buf.appendSlice(tgt_href_buf.items) catch {};
        msg_buf.appendSlice("' cannot be created in a document with origin '") catch {};
        msg_buf.appendSlice(cur_origin_buf.items) catch {};
        msg_buf.appendSlice("' and URL '") catch {};
        msg_buf.appendSlice(cur_str_buf.items) catch {};
        msg_buf.appendSlice("'.") catch {};
        * = webidlThrowDOMException(ctx, msg_buf.items, "SecurityError");
        return false;
    }

    out_buf.appendSlice(tgt_href_buf.items) catch return false;
    return true;
}

fn hlIsPathChange(ctx: *JSContext, global: JSValue, old_url: []const u8, new_url: []const u8): bool {
    * = ctx;
    * = global;
    const alloc = std.heap.c_allocator;
    let f_orig = OwnedBytes.init(alloc);
    let t_orig = OwnedBytes.init(alloc);
    let f_path = OwnedBytes.init(alloc);
    let t_path = OwnedBytes.init(alloc);
    let f_srch = OwnedBytes.init(alloc);
    let t_srch = OwnedBytes.init(alloc);
    defer {
        f_orig.deinit();
        t_orig.deinit();
        f_path.deinit();
        t_path.deinit();
        f_srch.deinit();
        t_srch.deinit();
    }
    if (!urlExtractParts(alloc, old_url, null, null, &f_orig, null, &f_path, &f_srch, null)) return false;
    if (!urlExtractParts(alloc, new_url, null, null, &t_orig, null, &t_path, &t_srch, null)) return false;

    if (std.mem.eql(u8, f_orig.items, t_orig.items)) {
        if (!std.mem.eql(u8, f_path.items, t_path.items) || !std.mem.eql(u8, f_srch.items, t_srch.items)) {
            return true;
        }
    }
    return false;
}

fn hlSyncNavigationApi(
    ctx: *JSContext,
    global: JSValue,
    nav_type_str: [*:0]const u8,
    target_url: []const u8,
    target_idx: usize,
    state_val: JSValue,
    hash_change: bool,
): bool {
    const nav_inst = hlGetPropStr(ctx, global, "navigation");
    defer JS_FreeValue(ctx, nav_inst);
    if (jsIsUndefined(nav_inst) || jsIsNull(nav_inst) || jsIsException(nav_inst)) return true;
    const sync_fn = hlGetPropStr(ctx, global, "__capsurf_nav_sync_history");
    defer JS_FreeValue(ctx, sync_fn);
    if (!JS_IsFunction(ctx, sync_fn)) return true;
    const nt_val = jsNewString(ctx, std.mem.span(nav_type_str));
    const url_val = jsNewString(ctx, target_url);
    defer {
        JS_FreeValue(ctx, nt_val);
        JS_FreeValue(ctx, url_val);
    }
    let sargs: [6]JSValue = [
        nav_inst,
        nt_val,
        url_val,
        jsInt(@as(i32, @intCast(target_idx))),
        state_val,
        jsBool(hash_change),
    ];
    const sr = hlClearException(ctx, JS_Call(ctx, sync_fn, global, 6, unsafe { @ptrCast(&sargs[0]) }));
    const allowed = !(sr.tag == JS_TAG_BOOL && !jsToBool(ctx, sr));
    JS_FreeValue(ctx, sr);
    return allowed;
}

fn hlHistoryMutateState(ctx: *JSContext, nav: *NavState, argc: i32, argv: [*]const JSValue!, is_replace: bool): JSValue {
    const method_name: []const u8 = if (is_replace) "replaceState" else "pushState";
    if (argc < 2) {
        if (is_replace) {
            return webidlThrowTypeError(ctx, if (argc == 0)
                "Failed to execute 'replaceState' on 'History': 2 arguments required, but only 0 present."
            else
                "Failed to execute 'replaceState' on 'History': 2 arguments required, but only 1 present.");
        }
        return webidlThrowTypeError(ctx, if (argc == 0)
            "Failed to execute 'pushState' on 'History': 2 arguments required, but only 0 present."
        else
            "Failed to execute 'pushState' on 'History': 2 arguments required, but only 1 present.");
    }

    const alloc = std.heap.c_allocator;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const st = unsafe { argv[0] };
    const raw_url = if (argc >= 3) unsafe { argv[2] } else jsUndefined();

    let target_buf = OwnedBytes.init(alloc);
    defer target_buf.deinit();
    if (!hlResolveHistoryUrl(ctx, global, nav, raw_url, method_name, &target_buf)) {
        return jsException();
    }

    const old_url = dupBytes(nav.current_href);
    defer freeBytes(old_url);

    if (nav.refetch_on_pushstate && hlIsPathChange(ctx, global, old_url, target_buf.items)) {
        freeBytes(nav.current_href);
        nav.current_href = dupBytes(target_buf.items);
        hlSyncDocumentUrl(ctx, global, nav.current_href);
        if (is_replace) {
            hlReplaceHistoryEntry(ctx, nav, nav.history_idx, st, nav.current_href);
        } else {
            hlPushHistoryEntry(ctx, nav, st, nav.current_href);
        }
        hlTriggerOnLocationNavigate(ctx, global, nav.current_href);
    } else {
        const next_idx: usize = if (is_replace) nav.history_idx else nav.history_idx + 1;
        if (!hlSyncNavigationApi(
            ctx,
            global,
            if (is_replace) "replace" else "push",
            target_buf.items,
            next_idx,
            jsUndefined(),
            false,
        )) {
            return jsUndefined();
        }
        freeBytes(nav.current_href);
        nav.current_href = dupBytes(target_buf.items);
        hlSyncDocumentUrl(ctx, global, nav.current_href);
        if (is_replace) {
            hlReplaceHistoryEntry(ctx, nav, nav.history_idx, st, nav.current_href);
        } else {
            hlPushHistoryEntry(ctx, nav, st, nav.current_href);
        }
        hlPushSameDocNav(ctx, global, nav.current_href, if (is_replace) "replaceState" else "historyApi");
        // Store classic history state on the synced NavigationHistoryEntry so
        // navigation.back()/forward()/traverseTo() deliver the right popstate
        // event.state without polluting navigation.currentEntry.getState().
        const nav_inst_hs = hlGetPropStr(ctx, global, "navigation");
        if (nav_inst_hs.tag == JS_TAG_OBJECT) {
            const hs_entries = hlGetPropStr(ctx, nav_inst_hs, "__nav_entries");
            const hs_idx_v = hlGetPropStr(ctx, nav_inst_hs, "__nav_index");
            if (JS_IsArray(hs_entries) && !jsIsUndefined(hs_idx_v) && !jsIsNull(hs_idx_v)) {
                let hs_idx: i32 = -1;
                * = JS_ToInt32(ctx, &hs_idx, hs_idx_v);
                if (hs_idx >= 0) {
                    const hs_entry = unsafe { JS_GetPropertyUint32(ctx, hs_entries, @as(u32, @intCast(hs_idx))) };
                    if (hs_entry.tag == JS_TAG_OBJECT) {
                        unsafe {
                            * = JS_DefinePropertyValueStr(ctx, hs_entry, "__nhe_historyState", JS_DupValue(ctx, st), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                        }
                    }
                    JS_FreeValue(ctx, hs_entry);
                }
            }
            JS_FreeValue(ctx, hs_idx_v);
            JS_FreeValue(ctx, hs_entries);
        }
        JS_FreeValue(ctx, nav_inst_hs);
        if (std.mem.eql(u8, hlSplitBeforeHash(old_url), hlSplitBeforeHash(nav.current_href)) && hlHasHash(nav.current_href)) {
            hlScheduleHashChange(ctx, global, old_url, nav.current_href);
        }
    }
    return jsUndefined();
}

@c fn qjs_history_push_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let nav_opt = hlHistoryGetNav(ctx, this_val);
    if (nav_opt == null) return jsException();
    return hlHistoryMutateState(ctx, nav_opt.?, argc, argv, false);
}

@c fn qjs_history_replace_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let nav_opt = hlHistoryGetNav(ctx, this_val);
    if (nav_opt == null) return jsException();
    return hlHistoryMutateState(ctx, nav_opt.?, argc, argv, true);
}

fn hlAddPendingHistoryDelta(ctx: *JSContext, global: JSValue, delta: i32) {
    const cur_val = hlGetPropStr(ctx, global, "__capsurf_pending_history_delta");
    let cur_d: i32 = 0;
    * = JS_ToInt32(ctx, &cur_d, cur_val);
    JS_FreeValue(ctx, cur_val);
    hlSetGlobalPropBoth(ctx, global, "__capsurf_pending_history_delta", jsInt(cur_d + delta));
}

fn hlHistoryGoDelta(ctx: *JSContext, nav: *NavState, delta: i32) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    // If navigation.__nav_entries has entries that NavState.history_stack does not
    // (e.g. from intercepted navigation.navigate()), traverse via Navigation API.
    if (delta != 0) {
        const nav_inst = hlGetPropStr(ctx, global, "navigation");
        if (nav_inst.tag == JS_TAG_OBJECT) {
            const entries = hlGetPropStr(ctx, nav_inst, "__nav_entries");
            const cur_idx_v = hlGetPropStr(ctx, nav_inst, "__nav_index");
            if (JS_IsArray(entries) && !jsIsUndefined(cur_idx_v) && !jsIsNull(cur_idx_v)) {
                let cur_idx: i32 = 0;
                * = JS_ToInt32(ctx, &cur_idx, cur_idx_v);
                const len_v = hlGetPropStr(ctx, entries, "length");
                let elen: i32 = 0;
                * = JS_ToInt32(ctx, &elen, len_v);
                JS_FreeValue(ctx, len_v);
                if (elen > @as(i32, @intCast(nav.history_stack.items.len))) {
                    const nt = cur_idx + delta;
                    if (nt >= 0 && nt < elen) {
                        const entry = unsafe { JS_GetPropertyUint32(ctx, entries, @as(u32, @intCast(nt))) };
                        if (entry.tag == JS_TAG_OBJECT) {
                            const sd_v = hlGetPropStr(ctx, entry, "__nhe_sameDocument");
                            const is_sd = jsToBool(ctx, sd_v);
                            JS_FreeValue(ctx, sd_v);
                            if (is_sd) {
                                const url_v = hlGetPropStr(ctx, entry, "__nhe_url");
                                let ulen: usize = 0;
                                const uptr = JS_ToCStringLen2(ctx, &ulen, url_v, 0);
                                if (uptr != null) {
                                    const url_s = unsafe { uptr.?[0..ulen] };
                                    const old_url = dupBytes(nav.current_href);
                                    defer freeBytes(old_url);
                                    freeBytes(nav.current_href);
                                    nav.current_href = dupBytes(url_s);
                                    hlSyncDocumentUrl(ctx, global, nav.current_href);
                                    const is_hc = std.mem.eql(u8, hlSplitBeforeHash(old_url), hlSplitBeforeHash(nav.current_href)) && !std.mem.eql(u8, old_url, nav.current_href);
                                    let ps_state = jsNull();
                                    let own_ps_state = false;
                                    const hs_v = hlGetPropStr(ctx, entry, "__nhe_historyState");
                                    if (jsIsException(hs_v)) {
                                        JS_FreeValue(ctx, JS_GetException(ctx));
                                    } else if (!jsIsUndefined(hs_v)) {
                                        ps_state = hs_v;
                                        own_ps_state = true;
                                    }
                                    * = hlSyncNavigationApi(ctx, global, "traverse", nav.current_href, @as(usize, @intCast(nt)), ps_state, is_hc);
                                    if (own_ps_state) JS_FreeValue(ctx, ps_state);
                                    JS_FreeCString(ctx, uptr);
                                    JS_FreeValue(ctx, url_v);
                                    JS_FreeValue(ctx, entry);
                                    JS_FreeValue(ctx, cur_idx_v);
                                    JS_FreeValue(ctx, entries);
                                    JS_FreeValue(ctx, nav_inst);
                                    return;
                                }
                                JS_FreeValue(ctx, url_v);
                            }
                        }
                        JS_FreeValue(ctx, entry);
                    }
                }
            }
            JS_FreeValue(ctx, cur_idx_v);
            JS_FreeValue(ctx, entries);
        }
        JS_FreeValue(ctx, nav_inst);
    }

    const target: i64 = @as(i64, @intCast(nav.history_idx)) + @as(i64, @intCast(delta));
    if (target >= 0 && target < @as(i64, @intCast(nav.history_stack.items.len))) {
        nav.history_idx = @as(usize, @intCast(target));
        const old_url = dupBytes(nav.current_href);
        defer freeBytes(old_url);
        freeBytes(nav.current_href);
        nav.current_href = dupBytes(nav.history_stack.items[nav.history_idx].url);
        hlSyncDocumentUrl(ctx, global, nav.current_href);
        hlPushSameDocNav(ctx, global, nav.current_href, "historyApi");
        const is_hash_change = std.mem.eql(u8, hlSplitBeforeHash(old_url), hlSplitBeforeHash(nav.current_href)) && !std.mem.eql(u8, old_url, nav.current_href);
        * = hlSyncNavigationApi(
            ctx,
            global,
            "traverse",
            nav.current_href,
            nav.history_idx,
            nav.history_stack.items[nav.history_idx].state,
            is_hash_change,
        );
        hlSchedulePopState(ctx, global, nav.history_stack.items[nav.history_idx].state, old_url, nav.current_href);
    } else if (delta != 0) {
        const jhd_fn = hlGetPropStr(ctx, global, "__capsurf_nav_traverse_joint_delta");
        let handled_joint = false;
        if (JS_IsFunction(ctx, jhd_fn)) {
            let jargs: [1]JSValue = [jsInt(delta)];
            const jres = unsafe { JS_Call(ctx, jhd_fn, global, 1, @ptrCast(&jargs[0])) };
            if (!jsIsException(jres)) {
                handled_joint = jsToBool(ctx, jres);
                JS_FreeValue(ctx, jres);
            } else {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
        }
        JS_FreeValue(ctx, jhd_fn);
        if (!handled_joint) {
            hlAddPendingHistoryDelta(ctx, global, delta);
        }
    }
}

@c fn qjs_history_back(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let nav_opt = hlHistoryGetNav(ctx, this_val);
    if (nav_opt == null) return jsException();
    hlHistoryGoDelta(ctx, nav_opt.?, -1);
    return jsUndefined();
}

@c fn qjs_history_forward(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let nav_opt = hlHistoryGetNav(ctx, this_val);
    if (nav_opt == null) return jsException();
    hlHistoryGoDelta(ctx, nav_opt.?, 1);
    return jsUndefined();
}

@c fn qjs_history_go(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let nav_opt = hlHistoryGetNav(ctx, this_val);
    if (nav_opt == null) return jsException();
    let delta: i32 = 0;
    if (argc >= 1) {
        let f: f64 = 0.0;
        if (JS_ToFloat64(ctx, &f, unsafe { argv[0] }) == 0) {
            if (!std.math.isNan(f) && !std.math.isInf(f)) {
                delta = @as(i32, @intFromFloat(f));
            }
        } else {
            * = hlClearException(ctx, jsException());
        }
    }
    hlHistoryGoDelta(ctx, nav_opt.?, delta);
    return jsUndefined();
}

// ============================================================================
// Global Window helpers (location getter/setter, origin, focus, __capsurf_*)
// ============================================================================

@c fn qjs_window_get_location(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (!hlCheckGlobalThis(ctx, this_val, global)) return jsException();
    return JS_DupValue(ctx, unsafe { func_data[0] });
}

@c fn qjs_window_get_history(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (!hlCheckGlobalThis(ctx, this_val, global)) return jsException();
    return JS_DupValue(ctx, unsafe { func_data[0] });
}

@c fn qjs_window_set_location(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (!hlCheckGlobalThis(ctx, this_val, global)) return jsException();
    const loc_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(loc_obj, g_location_class_id);
    if (p := ptr) {
        const nav = unsafe { @as(*NavState, @ptrCast(p)) };
        const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
        return hlHandleLocationNavigate(ctx, nav, val, false);
    }
    return jsUndefined();
}

@c fn qjs_window_get_origin(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (!hlCheckGlobalThis(ctx, this_val, global)) return jsException();
    const opaque_val = hlGetPropStr(ctx, global, "_opaqueSandbox");
    if (jsIsException(opaque_val)) {
        * = hlClearException(ctx, opaque_val);
    } else {
        defer JS_FreeValue(ctx, opaque_val);
        if (jsToBool(ctx, opaque_val)) return jsNewString(ctx, "null");
    }
    const loc_obj = unsafe { func_data[0] };
    const orig = hlGetPropStr(ctx, loc_obj, "origin");
    if (jsIsException(orig)) {
        * = hlClearException(ctx, orig);
        return jsNewString(ctx, "null");
    }
    return orig;
}

@c fn qjs_window_set_origin(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    * = func_data;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (!hlCheckGlobalThis(ctx, this_val, global)) return jsException();
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const target = if (jsIsNull(this_val) || jsIsUndefined(this_val)) global else this_val;
    * = JS_DefinePropertyValueStr(ctx, target, "origin", JS_DupValue(ctx, val), JS_PROP_C_W_E);
    return jsUndefined();
}

fn hlDispatchWindowFocusEvent(ctx: *JSContext, global: JSValue, target: JSValue, ev_name: []const u8) {
    let ev_ctor = hlGetPropStr(ctx, global, "FocusEvent");
    if (!JS_IsFunction(ctx, ev_ctor)) {
        JS_FreeValue(ctx, ev_ctor);
        ev_ctor = hlGetPropStr(ctx, global, "Event");
    }
    defer JS_FreeValue(ctx, ev_ctor);
    if (!JS_IsFunction(ctx, ev_ctor)) return;

    const init_obj = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(false));
    * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false));
    let ctor_args: [2]JSValue = [jsNewString(ctx, ev_name), init_obj];
    defer {
        JS_FreeValue(ctx, ctor_args[0]);
        JS_FreeValue(ctx, ctor_args[1]);
    }
    const ev = hlClearException(ctx, JS_CallConstructor(ctx, ev_ctor, 2, unsafe { @ptrCast(&ctor_args[0]) }));
    defer JS_FreeValue(ctx, ev);
    if (jsIsUndefined(ev) || jsIsException(ev)) return;

    const disp_fn = hlGetPropStr(ctx, target, "dispatchEvent");
    defer JS_FreeValue(ctx, disp_fn);
    if (JS_IsFunction(ctx, disp_fn)) {
        let d_arg = JS_DupValue(ctx, ev);
        defer JS_FreeValue(ctx, d_arg);
        const res = hlClearException(ctx, JS_Call(ctx, disp_fn, target, 1, unsafe { @ptrCast(&d_arg) }));
        JS_FreeValue(ctx, res);
    }
}

fn hlUnwrapRawWin(ctx: *JSContext, v: JSValue): JSValue {
    if (v.tag != JS_TAG_OBJECT || jsIsNull(v)) return JS_DupValue(ctx, v);
    const raw = hlGetPropStr(ctx, v, "__capsurf_raw_win");
    if (jsIsException(raw)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return JS_DupValue(ctx, v);
    }
    if (raw.tag == JS_TAG_OBJECT && !jsIsNull(raw)) {
        return raw;
    }
    JS_FreeValue(ctx, raw);
    return JS_DupValue(ctx, v);
}

fn hlIsAncestorWindow(ctx: *JSContext, candidate: JSValue, win: JSValue): bool {
    if (candidate.tag != JS_TAG_OBJECT || jsIsNull(candidate)) return false;
    if (win.tag != JS_TAG_OBJECT || jsIsNull(win)) return false;
    const raw_cand = hlUnwrapRawWin(ctx, candidate);
    defer JS_FreeValue(ctx, raw_cand);
    const raw_win = hlUnwrapRawWin(ctx, win);
    defer JS_FreeValue(ctx, raw_win);
    let cur_p = hlGetPropStr(ctx, raw_win, "parent");
    if (jsIsException(cur_p)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    let prev_id = raw_win.u.uint64;
    let depth: i32 = 0;
    while (cur_p.tag == JS_TAG_OBJECT && !jsIsNull(cur_p) && depth < 16) : (depth += 1) {
        const cur = hlUnwrapRawWin(ctx, cur_p);
        JS_FreeValue(ctx, cur_p);
        if (cur.u.uint64 == prev_id) {
            JS_FreeValue(ctx, cur);
            return false;
        }
        if (cur.tag == raw_cand.tag && cur.u.uint64 == raw_cand.u.uint64) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        prev_id = cur.u.uint64;
        const next = hlGetPropStr(ctx, cur, "parent");
        JS_FreeValue(ctx, cur);
        if (jsIsException(next)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            return false;
        }
        cur_p = next;
    }
    JS_FreeValue(ctx, cur_p);
    return false;
}

fn hlSwitchFocusedWindow(ctx: *JSContext, global: JSValue, target: JSValue, record_sw_focus: bool) {
    if (target.tag != JS_TAG_OBJECT || jsIsNull(target)) return;
    let prev = hlGetPropStr(ctx, global, "__capsurf_focused_window");
    if (jsIsException(prev)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        prev = jsUndefined();
    }
    let had_prev = true;
    if (prev.tag != JS_TAG_OBJECT || jsIsNull(prev)) {
        had_prev = false;
        JS_FreeValue(ctx, prev);
        // Default initial focused window to target.top (handles popup/opened outer windows).
        let top_v = hlGetPropStr(ctx, target, "top");
        if (jsIsException(top_v)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            top_v = JS_DupValue(ctx, global);
        } else if (top_v.tag != JS_TAG_OBJECT || jsIsNull(top_v)) {
            JS_FreeValue(ctx, top_v);
            top_v = JS_DupValue(ctx, global);
        }
        prev = top_v;
    }
    defer JS_FreeValue(ctx, prev);

    // Maintain monotonic SW focus sequence on global and sync target + ancestor windows.
    if (!record_sw_focus) {
        unsafe {
            * = JS_SetPropertyStr(ctx, global, "__capsurf_sw_last_focused_win", jsNull());
        }
    } else {
        let sw_seq: i32 = 0;
        const sw_seq_v = hlGetPropStr(ctx, global, "__capsurf_sw_focus_seq_counter");
        if (jsIsException(sw_seq_v)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            if (!jsIsUndefined(sw_seq_v) && !jsIsNull(sw_seq_v)) {
                if (unsafe { JS_ToInt32(ctx, &sw_seq, sw_seq_v) } < 0) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                    sw_seq = 0;
                }
            }
            JS_FreeValue(ctx, sw_seq_v);
        }
        sw_seq = sw_seq +% 1;
        unsafe {
            * = JS_SetPropertyStr(ctx, global, "__capsurf_sw_focus_seq_counter", jsInt(sw_seq));
            * = JS_SetPropertyStr(ctx, global, "__capsurf_sw_last_focused_win", JS_DupValue(ctx, target));
        }
        let cur_sw_win = JS_DupValue(ctx, target);
        let sw_depth: usize = 0;
        while (cur_sw_win.tag == JS_TAG_OBJECT && !jsIsNull(cur_sw_win) && sw_depth < 16) : (sw_depth += 1) {
            unsafe {
                * = JS_SetPropertyStr(ctx, cur_sw_win, "__capsurf_sw_focus_seq", jsInt(sw_seq));
            }
            let next_sw_win = hlGetPropStr(ctx, cur_sw_win, "parent");
            if (jsIsException(next_sw_win)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                next_sw_win = jsNull();
            }
            if (next_sw_win.tag != JS_TAG_OBJECT || jsIsNull(next_sw_win) ||
                (next_sw_win.tag == cur_sw_win.tag && next_sw_win.u.uint64 == cur_sw_win.u.uint64)) {
                JS_FreeValue(ctx, next_sw_win);
                let fe = hlGetPropStr(ctx, cur_sw_win, "_frameElement");
                if (jsIsException(fe)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                    fe = jsNull();
                }
                if (fe.tag != JS_TAG_OBJECT || jsIsNull(fe)) {
                    JS_FreeValue(ctx, fe);
                    fe = hlGetPropStr(ctx, cur_sw_win, "frameElement");
                    if (jsIsException(fe)) {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                        fe = jsNull();
                    }
                }
                if (fe.tag == JS_TAG_OBJECT && !jsIsNull(fe)) {
                    const pdoc = hlGetPropStr(ctx, fe, "ownerDocument");
                    if (jsIsException(pdoc)) {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                        next_sw_win = jsNull();
                    } else if (pdoc.tag == JS_TAG_OBJECT && !jsIsNull(pdoc)) {
                        next_sw_win = hlGetPropStr(ctx, pdoc, "defaultView");
                        if (jsIsException(next_sw_win)) {
                            JS_FreeValue(ctx, JS_GetException(ctx));
                            next_sw_win = jsNull();
                        }
                        JS_FreeValue(ctx, pdoc);
                    } else {
                        JS_FreeValue(ctx, pdoc);
                        next_sw_win = jsNull();
                    }
                } else {
                    next_sw_win = jsNull();
                }
                JS_FreeValue(ctx, fe);
            }
            if (next_sw_win.tag != JS_TAG_OBJECT || jsIsNull(next_sw_win) ||
                (next_sw_win.tag == cur_sw_win.tag && next_sw_win.u.uint64 == cur_sw_win.u.uint64)) {
                JS_FreeValue(ctx, next_sw_win);
                break;
            }
            JS_FreeValue(ctx, cur_sw_win);
            cur_sw_win = next_sw_win;
        }
        JS_FreeValue(ctx, cur_sw_win);
    }

    if (prev.tag == target.tag && prev.u.uint64 == target.u.uint64) {
        if (!had_prev) {
            unsafe {
                * = JS_SetPropertyStr(ctx, global, "__capsurf_focused_window", JS_DupValue(ctx, target));
            }
        }
        return;
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, global, "__capsurf_focused_window", JS_DupValue(ctx, target));
    }
    // Sync ancestor frame elements' ownerDocument._activeElement when focusing a nested window
    // (e.g., via iframe.contentWindow.focus() in a multi-level frame tree).
    {
        let cur_win = JS_DupValue(ctx, target);
        let fdepth: usize = 0;
        while (cur_win.tag == JS_TAG_OBJECT && !jsIsNull(cur_win) && fdepth < 16) : (fdepth += 1) {
            let fe = hlGetPropStr(ctx, cur_win, "_frameElement");
            if (jsIsException(fe)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                fe = jsNull();
            }
            if (fe.tag != JS_TAG_OBJECT || jsIsNull(fe)) {
                JS_FreeValue(ctx, fe);
                fe = hlGetPropStr(ctx, cur_win, "frameElement");
                if (jsIsException(fe)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                    fe = jsNull();
                }
            }
            if (fe.tag != JS_TAG_OBJECT || jsIsNull(fe)) {
                JS_FreeValue(ctx, fe);
                break;
            }
            const parent_doc = hlGetPropStr(ctx, fe, "ownerDocument");
            if (jsIsException(parent_doc)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                JS_FreeValue(ctx, fe);
                break;
            }
            if (parent_doc.tag != JS_TAG_OBJECT || jsIsNull(parent_doc)) {
                JS_FreeValue(ctx, parent_doc);
                JS_FreeValue(ctx, fe);
                break;
            }
            unsafe {
                * = JS_SetPropertyStr(ctx, parent_doc, "_activeElement", JS_DupValue(ctx, fe));
            }
            {
                const pseq_v = hlGetPropStr(ctx, parent_doc, "_focusChangeSeq");
                let pseq: i32 = 0;
                if (!jsIsException(pseq_v) && !jsIsUndefined(pseq_v) && !jsIsNull(pseq_v)) {
                    * = unsafe { JS_ToInt32(ctx, &pseq, pseq_v) };
                }
                if (jsIsException(pseq_v)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else {
                    JS_FreeValue(ctx, pseq_v);
                }
                unsafe {
                    * = JS_SetPropertyStr(ctx, parent_doc, "_focusChangeSeq", jsInt(pseq +% 1));
                }
            }
            let next_win = hlGetPropStr(ctx, parent_doc, "defaultView");
            if (jsIsException(next_win)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                next_win = jsNull();
            }
            JS_FreeValue(ctx, parent_doc);
            JS_FreeValue(ctx, fe);
            if (next_win.tag == cur_win.tag && next_win.u.uint64 == cur_win.u.uint64) {
                JS_FreeValue(ctx, next_win);
                break;
            }
            JS_FreeValue(ctx, cur_win);
            cur_win = next_win;
        }
        JS_FreeValue(ctx, cur_win);
    }
    if (!hlIsAncestorWindow(ctx, prev, target)) {
        // When focus moves from a nested frame OUT to an ancestor window, clear the
        // nested frame document's _activeElement before firing window.blur so that
        // document.activeElement reports BODY inside the blur handler.
        if (hlIsAncestorWindow(ctx, target, prev)) {
            const prev_doc = hlGetPropStr(ctx, prev, "document");
            if (jsIsException(prev_doc)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else if (prev_doc.tag == JS_TAG_OBJECT && !jsIsNull(prev_doc)) {
                unsafe {
                    * = JS_SetPropertyStr(ctx, prev_doc, "_activeElement", jsNull());
                }
                const seq_v = hlGetPropStr(ctx, prev_doc, "_focusChangeSeq");
                let seq: i32 = 0;
                if (!jsIsException(seq_v) && !jsIsUndefined(seq_v) && !jsIsNull(seq_v)) {
                    * = unsafe { JS_ToInt32(ctx, &seq, seq_v) };
                }
                if (jsIsException(seq_v)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else {
                    JS_FreeValue(ctx, seq_v);
                }
                unsafe {
                    * = JS_SetPropertyStr(ctx, prev_doc, "_focusChangeSeq", jsInt(seq +% 1));
                }
                JS_FreeValue(ctx, prev_doc);
            } else {
                JS_FreeValue(ctx, prev_doc);
            }
        }
        hlDispatchWindowFocusEvent(ctx, global, prev, "blur");
    }
    hlDispatchWindowFocusEvent(ctx, global, target, "focus");
}

@c fn qjs_switch_focused_window(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (argc >= 1) {
        const rec_sw = if (argc >= 2) jsToBool(ctx, unsafe { argv[1] }) else true;
        hlSwitchFocusedWindow(ctx, global, unsafe { argv[0] }, rec_sw);
    }
    return jsUndefined();
}

@c fn qjs_window_focus(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    let target = if (jsIsNull(this_val) || jsIsUndefined(this_val)) global else this_val;
    if (target.tag != JS_TAG_OBJECT || jsIsNull(target)) {
        if (!hlCheckGlobalThis(ctx, this_val, global)) return jsException();
        target = global;
    }
    hlSwitchFocusedWindow(ctx, global, target, true);
    return jsUndefined();
}

@c fn qjs_set_document_url(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const loc_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(loc_obj, g_location_class_id);
    if (ptr == null) return jsUndefined();
    const nav = unsafe { @as(*NavState, @ptrCast(ptr.?)) };

    const arg0 = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let ulen: usize = 0;
    const ucstr = JS_ToCStringLen2(ctx, &ulen, arg0, 0);
    if (ucstr == null) return jsException();
    defer JS_FreeCString(ctx, ucstr);
    const new_url = unsafe { ucstr.?[0..ulen] };

    freeBytes(nav.current_href);
    nav.current_href = dupBytes(new_url);
    freeBytes(nav.committed_doc_url);
    nav.committed_doc_url = dupBytes(new_url);
    nav.refetch_on_pushstate = std.mem.indexOf(u8, nav.committed_doc_url, "ks_refetch_on_pushstate=1") != null;

    for (entry of nav.history_stack.items) {
        JS_FreeValue(ctx, entry.state);
        freeBytes(entry.url);
    }
    nav.history_stack.clearRetainingCapacity();
    nav.history_stack.push(HistoryEntry {
        state: jsNull(),
        url: dupBytes(nav.current_href),
    }) catch {};
    nav.history_idx = 0;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    hlSyncDocumentUrl(ctx, global, nav.current_href);
    return jsUndefined();
}

@c fn qjs_set_document_referrer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const loc_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(loc_obj, g_location_class_id);
    if (ptr == null) return jsUndefined();
    const nav = unsafe { @as(*NavState, @ptrCast(ptr.?)) };

    let new_ref: []const u8 = "";
    let rcstr: [*]const u8!? = null;
    let rlen: usize = 0;
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] }) && !jsIsNull(unsafe { argv[0] }) && jsToBool(ctx, unsafe { argv[0] })) {
        rcstr = JS_ToCStringLen2(ctx, &rlen, unsafe { argv[0] }, 0);
        if (rcstr != null) {
            new_ref = unsafe { rcstr.?[0..rlen] };
        }
    }
    defer if (rcstr != null) JS_FreeCString(ctx, rcstr);

    freeBytes(nav.document_referrer);
    nav.document_referrer = dupBytes(new_ref);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc = hlGetPropStr(ctx, global, "document");
    defer JS_FreeValue(ctx, doc);
    if (!jsIsUndefined(doc) && !jsIsNull(doc) && !jsIsException(doc)) {
        * = JS_SetPropertyStr(ctx, doc, "_referrer", jsNewString(ctx, nav.document_referrer));
    }
    return jsUndefined();
}

fn hlDefineUnforgeableGetSet(
    ctx: *JSContext,
    obj: JSValue,
    name: [*:0]const u8,
    getter: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
    setter: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue)?,
) {
    const atom = JS_NewAtom(ctx, name);
    defer JS_FreeAtom(ctx, atom);
    const name_slice = std.mem.span(name);
    let gname: [64]u8 = [0; 64];
    gname[0] = 'g';
    gname[1] = 'e';
    gname[2] = 't';
    gname[3] = ' ';
    const nlen = @min(name_slice.len, gname.len - 5);
    @memcpy(gname[4 .. 4 + nlen], name_slice[0..nlen]);
    gname[4 + nlen] = 0;
    const g_fn = unsafe { JS_NewCFunction2(ctx, getter, @ptrCast(&gname[0]), 0, JS_CFUNC_generic, 0) };
    let s_fn = jsUndefined();
    if (s := setter) {
        let sname: [64]u8 = [0; 64];
        sname[0] = 's';
        sname[1] = 'e';
        sname[2] = 't';
        sname[3] = ' ';
        @memcpy(sname[4 .. 4 + nlen], name_slice[0..nlen]);
        sname[4 + nlen] = 0;
        s_fn = unsafe { JS_NewCFunction2(ctx, s, @ptrCast(&sname[0]), 1, JS_CFUNC_generic, 0) };
    }
    * = JS_DefinePropertyGetSet(ctx, obj, atom, g_fn, s_fn, JS_PROP_ENUMERABLE);
}

fn hlDefineUnforgeableMethod(
    ctx: *JSContext,
    obj: JSValue,
    name: [*:0]const u8,
    func: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
    length: i32,
) {
    const f = JS_NewCFunction2(ctx, func, name, length, JS_CFUNC_generic, 0);
    * = JS_DefinePropertyValueStr(ctx, obj, name, f, JS_PROP_ENUMERABLE);
}

fn hlDefineWindowLocation(ctx: *JSContext, target: JSValue, loc_obj: JSValue) {
    const atom = JS_NewAtom(ctx, "location");
    defer JS_FreeAtom(ctx, atom);
    let fdata: [1]JSValue = [loc_obj];
    const g_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_window_get_location, "get location", 0, 0, 1, @ptrCast(&fdata[0])) };
    const s_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_window_set_location, "set location", 1, 0, 1, @ptrCast(&fdata[0])) };
    * = JS_DefinePropertyGetSet(ctx, target, atom, g_fn, s_fn, JS_PROP_ENUMERABLE);
}

fn hlDefineWindowOriginAndFocus(ctx: *JSContext, target: JSValue, loc_obj: JSValue) {
    const orig_atom = JS_NewAtom(ctx, "origin");
    defer JS_FreeAtom(ctx, orig_atom);
    let fdata: [1]JSValue = [loc_obj];
    const g_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_window_get_origin, "get origin", 0, 0, 1, @ptrCast(&fdata[0])) };
    const s_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_window_set_origin, "set origin", 1, 0, 1, @ptrCast(&fdata[0])) };
    * = JS_DefinePropertyGetSet(ctx, target, orig_atom, g_fn, s_fn, JS_PROP_C_W_E);

    const focus_fn = JS_NewCFunction2(ctx, qjs_window_focus, "focus", 0, JS_CFUNC_generic, 0);
    * = JS_DefinePropertyValueStr(ctx, target, "focus", focus_fn, JS_PROP_C_W_E);
    const sw_fn = JS_NewCFunction2(ctx, qjs_switch_focused_window, "__capsurf_switchFocusedWindow", 1, JS_CFUNC_generic, 0);
    * = JS_DefinePropertyValueStr(ctx, target, "__capsurf_switchFocusedWindow", sw_fn, JS_PROP_C_W_E);
}

// ============================================================================
// Registration Entry Point
// ============================================================================

pub fn registerHistoryLocationClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // 1. Register DOMStringList for ancestorOrigins
    if (g_dom_string_list_class_id == 0) * = JS_NewClassID(rt, &g_dom_string_list_class_id);
    let dsl_def = JSClassDef {
        class_name: "DOMStringList",
        finalizer: qjs_dom_string_list_finalizer,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_dom_string_list_class_id, &dsl_def);
    webidlRegisterDescriptor(g_dom_string_list_class_id, 0, "DOMStringList");

    const dsl_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, dsl_proto, "length", qjs_dom_string_list_get_length, null);
    webidlDefineMethod(ctx, dsl_proto, "item", qjs_dom_string_list_item, 1);
    webidlDefineMethod(ctx, dsl_proto, "contains", qjs_dom_string_list_contains, 1);
    webidlDefineToStringTag(ctx, dsl_proto, "DOMStringList");
    JS_SetClassProto(ctx, g_dom_string_list_class_id, JS_DupValue(ctx, dsl_proto));
    const dsl_ctor = JS_NewCFunction2(ctx, qjs_dom_string_list_ctor, "DOMStringList", 0, JS_CFUNC_constructor, 0);
    * = JS_SetConstructor(ctx, dsl_ctor, dsl_proto);
    * = JS_DefinePropertyValueStr(ctx, global_obj, "DOMStringList", dsl_ctor, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    JS_FreeValue(ctx, dsl_proto);

    // 2. Register Location class
    if (g_location_class_id == 0) * = JS_NewClassID(rt, &g_location_class_id);
    let loc_def = JSClassDef {
        class_name: "Location",
        finalizer: qjs_location_finalizer,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_location_class_id, &loc_def);
    webidlRegisterDescriptor(g_location_class_id, 0, "Location");

    const loc_proto = JS_NewObject(ctx);
    hlDefineUnforgeableMethod(ctx, loc_proto, "toString", qjs_location_to_string, 0);
    webidlDefineToStringTag(ctx, loc_proto, "Location");
    JS_SetClassProto(ctx, g_location_class_id, JS_DupValue(ctx, loc_proto));
    const loc_ctor = JS_NewCFunction2(ctx, qjs_location_ctor, "Location", 0, JS_CFUNC_constructor, 0);
    * = JS_SetConstructor(ctx, loc_ctor, loc_proto);
    * = JS_DefinePropertyValueStr(ctx, global_obj, "Location", loc_ctor, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    JS_FreeValue(ctx, loc_proto);

    // 3. Register History class
    if (g_history_class_id == 0) * = JS_NewClassID(rt, &g_history_class_id);
    let hist_def = JSClassDef {
        class_name: "History",
        finalizer: qjs_history_finalizer,
        gc_mark: qjs_history_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_history_class_id, &hist_def);
    webidlRegisterDescriptor(g_history_class_id, 0, "History");

    const hist_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, hist_proto, "length", qjs_history_get_length, null);
    webidlDefineGetterSetter(ctx, hist_proto, "state", qjs_history_get_state, null);
    webidlDefineGetterSetter(ctx, hist_proto, "scrollRestoration", qjs_history_get_scroll_restoration, qjs_history_set_scroll_restoration);
    webidlDefineMethod(ctx, hist_proto, "pushState", qjs_history_push_state, 2);
    webidlDefineMethod(ctx, hist_proto, "replaceState", qjs_history_replace_state, 2);
    webidlDefineMethod(ctx, hist_proto, "back", qjs_history_back, 0);
    webidlDefineMethod(ctx, hist_proto, "forward", qjs_history_forward, 0);
    webidlDefineMethod(ctx, hist_proto, "go", qjs_history_go, 0);
    webidlDefineToStringTag(ctx, hist_proto, "History");

    JS_SetClassProto(ctx, g_history_class_id, JS_DupValue(ctx, hist_proto));
    const hist_ctor = JS_NewCFunction2(ctx, qjs_history_ctor, "History", 0, JS_CFUNC_constructor, 0);
    * = JS_SetConstructor(ctx, hist_ctor, hist_proto);
    * = JS_DefinePropertyValueStr(ctx, global_obj, "History", hist_ctor, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    JS_FreeValue(ctx, hist_proto);

    // 4. Create shared NavState and singleton instances
    let nav_opt = createNavState();
    if (nav_opt == null) return;
    const nav = nav_opt.?;

    const loc_obj = JS_NewObjectClass(ctx, g_location_class_id);
    if (!jsIsException(loc_obj)) {
        retainNavState(nav);
        * = JS_SetOpaque(loc_obj, unsafe { @ptrCast(nav) });

        hlDefineUnforgeableGetSet(ctx, loc_obj, "href", qjs_location_get_href, qjs_location_set_href);
        hlDefineUnforgeableGetSet(ctx, loc_obj, "origin", qjs_location_get_origin, null);
        hlDefineUnforgeableGetSet(ctx, loc_obj, "protocol", qjs_location_get_protocol, qjs_location_set_protocol);
        hlDefineUnforgeableGetSet(ctx, loc_obj, "host", qjs_location_get_host, qjs_location_set_host);
        hlDefineUnforgeableGetSet(ctx, loc_obj, "hostname", qjs_location_get_hostname, qjs_location_set_hostname);
        hlDefineUnforgeableGetSet(ctx, loc_obj, "port", qjs_location_get_port, qjs_location_set_port);
        hlDefineUnforgeableGetSet(ctx, loc_obj, "pathname", qjs_location_get_pathname, qjs_location_set_pathname);
        hlDefineUnforgeableGetSet(ctx, loc_obj, "search", qjs_location_get_search, qjs_location_set_search);
        hlDefineUnforgeableGetSet(ctx, loc_obj, "hash", qjs_location_get_hash, qjs_location_set_hash);
        hlDefineUnforgeableGetSet(ctx, loc_obj, "ancestorOrigins", qjs_location_get_ancestor_origins, null);

        hlDefineUnforgeableMethod(ctx, loc_obj, "assign", qjs_location_assign, 1);
        hlDefineUnforgeableMethod(ctx, loc_obj, "replace", qjs_location_replace, 1);
        hlDefineUnforgeableMethod(ctx, loc_obj, "reload", qjs_location_reload, 0);
        hlDefineUnforgeableMethod(ctx, loc_obj, "toString", qjs_location_to_string, 0);

        // valueOf: Object.prototype.valueOf (non-writable, non-enumerable, non-configurable)
        const obj_ctor = hlGetPropStr(ctx, global_obj, "Object");
        if (!jsIsUndefined(obj_ctor) && !jsIsException(obj_ctor)) {
            const obj_proto = hlGetPropStr(ctx, obj_ctor, "prototype");
            if (!jsIsUndefined(obj_proto) && !jsIsException(obj_proto)) {
                const value_of = hlGetPropStr(ctx, obj_proto, "valueOf");
                if (!jsIsUndefined(value_of) && !jsIsException(value_of)) {
                    * = JS_DefinePropertyValueStr(ctx, loc_obj, "valueOf", value_of, 0);
                } else {
                    JS_FreeValue(ctx, value_of);
                }
            }
            JS_FreeValue(ctx, obj_proto);
        }
        JS_FreeValue(ctx, obj_ctor);

        // Symbol.toPrimitive: undefined (non-writable, non-enumerable, non-configurable)
        const sym_ctor = hlGetPropStr(ctx, global_obj, "Symbol");
        if (!jsIsUndefined(sym_ctor) && !jsIsException(sym_ctor)) {
            const to_prim = hlGetPropStr(ctx, sym_ctor, "toPrimitive");
            if (!jsIsUndefined(to_prim) && !jsIsException(to_prim)) {
                const tp_atom = JS_ValueToAtom(ctx, to_prim);
                * = JS_DefinePropertyValue(ctx, loc_obj, tp_atom, jsUndefined(), 0);
                JS_FreeAtom(ctx, tp_atom);
            }
            JS_FreeValue(ctx, to_prim);
        }
        JS_FreeValue(ctx, sym_ctor);

        hlDefineWindowLocation(ctx, global_obj, loc_obj);
        hlDefineWindowOriginAndFocus(ctx, global_obj, loc_obj);

        let fdata: [1]JSValue = [loc_obj];
        const set_url_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_set_document_url, "setDocumentUrl", 1, 0, 1, @ptrCast(&fdata[0])) };
        hlSetGlobalPropBoth(ctx, global_obj, "__capsurf_set_document_url", set_url_fn);
        const set_ref_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_set_document_referrer, "setDocumentReferrer", 1, 0, 1, @ptrCast(&fdata[0])) };
        hlSetGlobalPropBoth(ctx, global_obj, "__capsurf_set_document_referrer", set_ref_fn);
    }

    const hist_obj = JS_NewObjectClass(ctx, g_history_class_id);
    if (!jsIsException(hist_obj)) {
        retainNavState(nav);
        * = JS_SetOpaque(hist_obj, unsafe { @ptrCast(nav) });
        const hist_atom = JS_NewAtom(ctx, "history");
        let hfdata: [1]JSValue = [hist_obj];
        const hist_get = unsafe { JS_NewCFunctionData2(ctx, qjs_window_get_history, "get history", 0, 0, 1, @ptrCast(&hfdata[0])) };
        * = JS_DefinePropertyGetSet(ctx, global_obj, hist_atom, hist_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        JS_FreeAtom(ctx, hist_atom);
        JS_FreeValue(ctx, hist_obj);
    }

    // Initialize __capsurf_same_doc_nav, onhashchange, onpopstate
    const existing_sdn = hlGetPropStr(ctx, global_obj, "__capsurf_same_doc_nav");
    if (jsIsUndefined(existing_sdn)) {
        hlSetGlobalPropBoth(ctx, global_obj, "__capsurf_same_doc_nav", JS_NewArray(ctx));
    }
    JS_FreeValue(ctx, existing_sdn);

    const existing_hc = hlGetPropStr(ctx, global_obj, "onhashchange");
    if (jsIsUndefined(existing_hc)) {
        * = JS_SetPropertyStr(ctx, global_obj, "onhashchange", jsNull());
    }
    JS_FreeValue(ctx, existing_hc);

    const existing_ps = hlGetPropStr(ctx, global_obj, "onpopstate");
    if (jsIsUndefined(existing_ps)) {
        * = JS_SetPropertyStr(ctx, global_obj, "onpopstate", jsNull());
    }
    JS_FreeValue(ctx, existing_ps);

    if (!jsIsException(loc_obj)) {
        JS_FreeValue(ctx, loc_obj);
    }
}
