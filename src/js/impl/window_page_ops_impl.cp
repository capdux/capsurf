// src/js/impl/window_page_ops_impl.cp
// Native CP implementation for index.js sections 14-15 & HTML*Element / HTMLDocument inheritance:
// - window.addEventListener / removeEventListener / dispatchEvent / getSelection
// - __treeSeq, __capsurf_find_node_by_id, __capsurf_setControlValueJson
// - HTML*Element constructor prototype chain & HTMLDocument subclass

import { OwnedBytes, ManagedVec } from "cap:col";
import {
    JSRuntime,
    JS_GetRuntime,
    JSContext,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_TAG_STRING,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_NewArray,
    JS_GetProperty,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyValue,
    JS_ValueToAtom,
    JS_FreeAtom,
    JS_NewObject,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_SetConstructorBit,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToInt32,
    JS_FreeValue,
    JS_DupValue,
    JS_GetException,
    JS_Throw,
    JS_IsArray,
    JS_IsFunction,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_WRITABLE,
    JS_PROP_C_W_E,
    jsInt,
    jsBool,
    jsNewString,
    jsUndefined,
    jsNull,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
    jsToBool,
} from "../qjs_engine.cp";

import {
    webidlDefineMethod,
    webidlDefineToStringTag,
    webidlThrowTypeError,
} from "../webidl_runtime.cp";

@c {
    fn JS_GetPrototype(ctx: *JSContext, val: JSValue): JSValue;
    fn JS_IsProxy(val: JSValue): bool;
}

fn poClearExc(ctx: *JSContext) {
    const ex = JS_GetException(ctx);
    JS_FreeValue(ctx, ex);
}

fn poIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT && !jsIsNull(v) && unsafe { v.u.uint64 != 0 };
}

fn poSameObj(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    return unsafe { a.u.uint64 == b.u.uint64 };
}

fn poInheritsFrom(ctx: *JSContext, obj: JSValue, target_proto: JSValue): bool {
    if (!poIsObj(obj) || !poIsObj(target_proto)) return false;
    let cur = JS_GetPrototype(ctx, obj);
    let depth: i32 = 0;
    while (poIsObj(cur) && depth < 16) : (depth += 1) {
        if (poSameObj(cur, target_proto)) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        const next = JS_GetPrototype(ctx, cur);
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn poToSlice(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): OwnedBytes {
    let out = OwnedBytes.init(alloc);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return out;
    defer JS_FreeCString(ctx, ptr);
    if (len > 0) unsafe { * = out.appendSlice(ptr.?[0..len]) catch {}; }
    return out;
}

fn poGetPropStrLower(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): OwnedBytes {
    const alloc = std.heap.c_allocator;
    const v = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return OwnedBytes.init(alloc);
    let s = poToSlice(ctx, alloc, v);
    let ms = s.asMutSlice();
    let i: usize = 0;
    while (i < ms.len) : (i += 1) ms[i] = std.ascii.toLower(ms[i]);
    return s;
}

fn poGetPropBool(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): bool {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    const b = jsToBool(ctx, v);
    JS_FreeValue(ctx, v);
    return b;
}

fn poHasAttr(ctx: *JSContext, el: JSValue, attr: [*:0]const u8): bool {
    const fn_v = unsafe { JS_GetPropertyStr(ctx, el, "hasAttribute") };
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return false;
    let args: [1]JSValue = [jsNewString(ctx, std.mem.span(attr))];
    const r = unsafe { JS_Call(ctx, fn_v, el, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, args[0]);
    if (jsIsException(r)) {
        poClearExc(ctx);
        return false;
    }
    const b = jsToBool(ctx, r);
    JS_FreeValue(ctx, r);
    return b;
}

fn poCheckWindowReceiver(ctx: *JSContext, this_val: JSValue): (JSValue)? {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    if (jsIsUndefined(this_val) || jsIsNull(this_val)) return JS_DupValue(ctx, g);
    if (!poIsObj(this_val)) return null;
    if (poSameObj(this_val, g)) return JS_DupValue(ctx, this_val);
    const g_win = unsafe { JS_GetPropertyStr(ctx, g, "window") };
    defer JS_FreeValue(ctx, g_win);
    if (poIsObj(g_win) && poSameObj(this_val, g_win)) return JS_DupValue(ctx, this_val);
    const g_self = unsafe { JS_GetPropertyStr(ctx, g, "self") };
    defer JS_FreeValue(ctx, g_self);
    if (poIsObj(g_self) && poSameObj(this_val, g_self)) return JS_DupValue(ctx, this_val);
    if (JS_IsProxy(this_val)) {
        const raw = unsafe { JS_GetPropertyStr(ctx, this_val, "__capsurf_raw_win") };
        if (jsIsException(raw)) {
            poClearExc(ctx);
            return null;
        }
        defer JS_FreeValue(ctx, raw);
        if (poIsObj(raw) && poSameObj(raw, g)) return JS_DupValue(ctx, this_val);
    }
    return null;
}

fn winEventMethodCommon(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32): JSValue {
    const target = poCheckWindowReceiver(ctx, this_val) orelse {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    };
    defer JS_FreeValue(ctx, target);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, g, "EventTarget") };
    defer JS_FreeValue(ctx, et_ctor);
    const et_proto = unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") };
    defer JS_FreeValue(ctx, et_proto);
    const fn_v = if (magic == 0)
        unsafe { JS_GetPropertyStr(ctx, et_proto, "addEventListener") }
    else if (magic == 1)
        unsafe { JS_GetPropertyStr(ctx, et_proto, "removeEventListener") }
    else
        unsafe { JS_GetPropertyStr(ctx, et_proto, "dispatchEvent") };
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return jsUndefined();
    return unsafe { JS_Call(ctx, fn_v, target, argc, argv) };
}

@c fn qjs_win_add_event_listener(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return winEventMethodCommon(ctx, this_val, argc, argv, 0);
}

@c fn qjs_win_remove_event_listener(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return winEventMethodCommon(ctx, this_val, argc, argv, 1);
}

@c fn qjs_win_dispatch_event(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return winEventMethodCommon(ctx, this_val, argc, argv, 2);
}

@c fn qjs_win_get_selection(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const target = poCheckWindowReceiver(ctx, this_val) orelse {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    };
    defer JS_FreeValue(ctx, target);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, doc);
    if (poIsObj(doc)) {
        const gs = unsafe { JS_GetPropertyStr(ctx, doc, "getSelection") };
        if (JS_IsFunction(ctx, gs)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const r = unsafe { JS_Call(ctx, gs, doc, 0, @ptrCast(&dummy[0])) };
            JS_FreeValue(ctx, gs);
            return r;
        }
        JS_FreeValue(ctx, gs);
    }
    const get_sel = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_getSelection") };
    defer JS_FreeValue(ctx, get_sel);
    if (JS_IsFunction(ctx, get_sel)) {
        let args: [1]JSValue = [doc];
        return unsafe { JS_Call(ctx, get_sel, g, 1, @ptrCast(&args[0])) };
    }
    return jsNull();
}

@c fn qjs_find_node_by_id_js(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const nat_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_native_find_node_by_id") };
    let el = jsNull();
    if (JS_IsFunction(ctx, nat_fn)) {
        const arg0 = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
        let args: [1]JSValue = [arg0];
        el = unsafe { JS_Call(ctx, nat_fn, g, 1, @ptrCast(&args[0])) };
        if (jsIsException(el)) {
            poClearExc(ctx);
            el = jsNull();
        }
    }
    JS_FreeValue(ctx, nat_fn);
    if (poIsObj(el)) {
        const up_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_upgradeElement") };
        if (JS_IsFunction(ctx, up_fn)) {
            let uargs: [1]JSValue = [el];
            const ur = unsafe { JS_Call(ctx, up_fn, g, 1, @ptrCast(&uargs[0])) };
            if (jsIsException(ur)) poClearExc(ctx) else JS_FreeValue(ctx, ur);
        }
        JS_FreeValue(ctx, up_fn);
    }
    return el;
}

fn poMakeErrorJson(ctx: *JSContext, msg: []const u8): JSValue {
    const obj = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, obj, "changed", jsBool(false)) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "error", jsNewString(ctx, msg)) };
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const json_obj = unsafe { JS_GetPropertyStr(ctx, g, "JSON") };
    defer JS_FreeValue(ctx, json_obj);
    const str_fn = unsafe { JS_GetPropertyStr(ctx, json_obj, "stringify") };
    defer JS_FreeValue(ctx, str_fn);
    let args: [1]JSValue = [obj];
    const r = unsafe { JS_Call(ctx, str_fn, json_obj, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, obj);
    return r;
}

fn poDispatchTrustedOrEl(ctx: *JSContext, g: JSValue, control: JSValue, evt_name: [*:0]const u8, use_input_ctor: bool) {
    let ctor = if (use_input_ctor) unsafe { JS_GetPropertyStr(ctx, g, "InputEvent") } else jsUndefined();
    if (!JS_IsFunction(ctx, ctor)) {
        JS_FreeValue(ctx, ctor);
        ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    }
    if (!JS_IsFunction(ctx, ctor)) {
        JS_FreeValue(ctx, ctor);
        return;
    }
    const init_obj = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(true)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false)) };
    let cargs: [2]JSValue = [jsNewString(ctx, std.mem.span(evt_name)), init_obj];
    const evt = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&cargs[0])) };
    JS_FreeValue(ctx, cargs[0]);
    JS_FreeValue(ctx, init_obj);
    JS_FreeValue(ctx, ctor);
    if (jsIsException(evt)) {
        poClearExc(ctx);
        return;
    }
    defer JS_FreeValue(ctx, evt);
    const dt_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_dispatchTrustedEvent") };
    if (JS_IsFunction(ctx, dt_fn)) {
        let dargs: [2]JSValue = [control, evt];
        const r = unsafe { JS_Call(ctx, dt_fn, g, 2, @ptrCast(&dargs[0])) };
        if (jsIsException(r)) poClearExc(ctx) else JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, dt_fn);
        return;
    }
    JS_FreeValue(ctx, dt_fn);
    const de_fn = unsafe { JS_GetPropertyStr(ctx, control, "dispatchEvent") };
    if (JS_IsFunction(ctx, de_fn)) {
        let dargs: [1]JSValue = [evt];
        const r = unsafe { JS_Call(ctx, de_fn, control, 1, @ptrCast(&dargs[0])) };
        if (jsIsException(r)) poClearExc(ctx) else JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, de_fn);
}

fn poIsNoUserValueType(t: []const u8): bool {
    return std.mem.eql(u8, t, "hidden") || std.mem.eql(u8, t, "file") ||
        std.mem.eql(u8, t, "button") || std.mem.eql(u8, t, "submit") ||
        std.mem.eql(u8, t, "reset") || std.mem.eql(u8, t, "image");
}

@c fn qjs_set_control_value_json(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return poMakeErrorJson(ctx, "bad nodeId");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const json_obj = unsafe { JS_GetPropertyStr(ctx, g, "JSON") };
    defer JS_FreeValue(ctx, json_obj);
    const parse_fn = unsafe { JS_GetPropertyStr(ctx, json_obj, "parse") };
    defer JS_FreeValue(ctx, parse_fn);
    const str_fn = unsafe { JS_GetPropertyStr(ctx, json_obj, "stringify") };
    defer JS_FreeValue(ctx, str_fn);

    let params = jsUndefined();
    const arg0 = unsafe { argv[0] };
    if (poIsObj(arg0)) {
        params = JS_DupValue(ctx, arg0);
    } else {
        let pargs: [1]JSValue = [arg0];
        params = unsafe { JS_Call(ctx, parse_fn, json_obj, 1, @ptrCast(&pargs[0])) };
        if (jsIsException(params)) {
            poClearExc(ctx);
            return poMakeErrorJson(ctx, "bad nodeId");
        }
    }
    defer JS_FreeValue(ctx, params);

    const p_inner = unsafe { JS_GetPropertyStr(ctx, params, "params") };
    let inner = jsUndefined();
    if (poIsObj(p_inner)) {
        inner = p_inner;
    } else {
        JS_FreeValue(ctx, p_inner);
        inner = JS_DupValue(ctx, params);
    }
    defer JS_FreeValue(ctx, inner);

    const nid_v = unsafe { JS_GetPropertyStr(ctx, inner, "nodeId") };
    let nid: i32 = 0;
    let is_num = false;
    if (nid_v.tag == JS_TAG_INT || nid_v.tag == JS_TAG_FLOAT64) {
        if (JS_ToInt32(ctx, &nid, nid_v) == 0 && nid > 0) {
            is_num = true;
        }
    }
    JS_FreeValue(ctx, nid_v);
    if (!is_num) return poMakeErrorJson(ctx, "bad nodeId");

    let fargs: [1]JSValue = [jsInt(nid)];
    const control = qjs_find_node_by_id_js(ctx, g, 1, unsafe { @ptrCast(&fargs[0]) });
    if (!poIsObj(control)) {
        JS_FreeValue(ctx, control);
        return poMakeErrorJson(ctx, "bad nodeId");
    }
    defer JS_FreeValue(ctx, control);

    const alloc = std.heap.c_allocator;
    let tag_ob = poGetPropStrLower(ctx, control, "localName");
    if (tag_ob.len == 0) {
        tag_ob.deinit();
        tag_ob = poGetPropStrLower(ctx, control, "tagName");
    }
    const tag = tag_ob.asSlice();
    const ctype_ob = poGetPropStrLower(ctx, control, "type");
    const ctype = ctype_ob.asSlice();

    const toggle = std.mem.eql(u8, tag, "input") && (std.mem.eql(u8, ctype, "checkbox") || std.mem.eql(u8, ctype, "radio"));
    const entry = std.mem.eql(u8, tag, "textarea") || (std.mem.eql(u8, tag, "input") && !toggle && !poIsNoUserValueType(ctype));
    if (!std.mem.eql(u8, tag, "select") && !toggle && !entry) {
        const res_obj = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, res_obj, "changed", jsBool(false)) };
        let sargs: [1]JSValue = [res_obj];
        const r = unsafe { JS_Call(ctx, str_fn, json_obj, 1, @ptrCast(&sargs[0])) };
        JS_FreeValue(ctx, res_obj);
        return r;
    }
    if (poGetPropBool(ctx, control, "disabled") || poHasAttr(ctx, control, "disabled")) {
        return poMakeErrorJson(ctx, "control is disabled");
    }
    if (entry && (poGetPropBool(ctx, control, "readOnly") || poHasAttr(ctx, control, "readonly"))) {
        return poMakeErrorJson(ctx, "control is read-only");
    }

    const val_v = unsafe { JS_GetPropertyStr(ctx, inner, "value") };
    defer JS_FreeValue(ctx, val_v);
    const is_mult = poGetPropBool(ctx, control, "multiple");

    if (std.mem.eql(u8, tag, "select")) {
        const opts = unsafe { JS_GetPropertyStr(ctx, control, "options") };
        defer JS_FreeValue(ctx, opts);
        const olen_v = unsafe { JS_GetPropertyStr(ctx, opts, "length") };
        let olen: i32 = 0;
        * = JS_ToInt32(ctx, &olen, olen_v);
        JS_FreeValue(ctx, olen_v);

        let offered = ManagedVec<OwnedBytes>.init(alloc);
        defer {
            for (*os of offered.items) os.deinit();
            offered.deinit();
        }
        let oi: u32 = 0;
        while (oi < @as(u32, @intCast(if (olen > 0) olen else 0))) : (oi += 1) {
            const opt = JS_GetPropertyUint32(ctx, opts, oi);
            let en = !(poGetPropBool(ctx, opt, "disabled") || poHasAttr(ctx, opt, "disabled"));
            if (en) {
                const grp = unsafe { JS_GetPropertyStr(ctx, opt, "parentNode") };
                if (poIsObj(grp)) {
                    let gtag = poGetPropStrLower(ctx, grp, "localName");
                    if (gtag.len == 0) { gtag.deinit(); gtag = poGetPropStrLower(ctx, grp, "tagName"); }
                    if (std.mem.eql(u8, gtag.asSlice(), "optgroup") && (poGetPropBool(ctx, grp, "disabled") || poHasAttr(ctx, grp, "disabled"))) en = false;
                    gtag.deinit();
                }
                JS_FreeValue(ctx, grp);
            }
            if (en) {
                const ov = unsafe { JS_GetPropertyStr(ctx, opt, "value") };
                let os = if (jsIsUndefined(ov) || jsIsNull(ov)) OwnedBytes.init(alloc) else poToSlice(ctx, alloc, ov);
                JS_FreeValue(ctx, ov);
                offered.push(move os) catch {};
            }
            JS_FreeValue(ctx, opt);
        }

        let wanted = ManagedVec<OwnedBytes>.init(alloc);
        defer {
            for (*ws of wanted.items) ws.deinit();
            wanted.deinit();
        }
        if (is_mult && JS_IsArray(val_v)) {
            const wlen_v = unsafe { JS_GetPropertyStr(ctx, val_v, "length") };
            let wlen: i32 = 0;
            * = JS_ToInt32(ctx, &wlen, wlen_v);
            JS_FreeValue(ctx, wlen_v);
            let wi: u32 = 0;
            while (wi < @as(u32, @intCast(if (wlen > 0) wlen else 0))) : (wi += 1) {
                const wv = JS_GetPropertyUint32(ctx, val_v, wi);
                let ws_item = poToSlice(ctx, alloc, wv);
                wanted.push(move ws_item) catch {};
                JS_FreeValue(ctx, wv);
            }
        } else {
            let ws = if (jsIsUndefined(val_v) || jsIsNull(val_v)) OwnedBytes.init(alloc) else poToSlice(ctx, alloc, val_v);
            wanted.push(move ws) catch {};
        }

        for (w of wanted.items) {
            let found = false;
            for (o of offered.items) {
                if (std.mem.eql(u8, w.asSlice(), o.asSlice())) { found = true; break; }
            }
            if (!found) return poMakeErrorJson(ctx, "no such option");
        }
    }

    let changed = false;
    if (std.mem.eql(u8, ctype, "checkbox")) {
        const want = val_v.tag == 1 && jsToBool(ctx, val_v);
        if (poGetPropBool(ctx, control, "checked") != want) {
            * = unsafe { JS_SetPropertyStr(ctx, control, "checked", jsBool(want)) };
            changed = true;
        }
    } else if (std.mem.eql(u8, ctype, "radio")) {
        const cv_v = unsafe { JS_GetPropertyStr(ctx, control, "value") };
        const cv_s = if (jsIsUndefined(cv_v) || jsIsNull(cv_v) || !jsToBool(ctx, cv_v)) (OwnedBytes.fromSlice(alloc, "on") catch OwnedBytes.init(alloc)) else poToSlice(ctx, alloc, cv_v);
        JS_FreeValue(ctx, cv_v);
        const ws = poToSlice(ctx, alloc, val_v);
        const want = std.mem.eql(u8, cv_s.asSlice(), ws.asSlice());
        if (poGetPropBool(ctx, control, "checked") != want) {
            * = unsafe { JS_SetPropertyStr(ctx, control, "checked", jsBool(want)) };
            changed = true;
        }
    } else if (std.mem.eql(u8, tag, "select") && is_mult && JS_IsArray(val_v)) {
        const wlen_v = unsafe { JS_GetPropertyStr(ctx, val_v, "length") };
        let wlen: i32 = 0;
        * = JS_ToInt32(ctx, &wlen, wlen_v);
        JS_FreeValue(ctx, wlen_v);
        let wanted = ManagedVec<OwnedBytes>.init(alloc);
        defer {
            for (*ws of wanted.items) ws.deinit();
            wanted.deinit();
        }
        let wi: u32 = 0;
        while (wi < @as(u32, @intCast(if (wlen > 0) wlen else 0))) : (wi += 1) {
            const wv = JS_GetPropertyUint32(ctx, val_v, wi);
            let ws_item = poToSlice(ctx, alloc, wv);
            wanted.push(move ws_item) catch {};
            JS_FreeValue(ctx, wv);
        }
        const opts = unsafe { JS_GetPropertyStr(ctx, control, "options") };
        defer JS_FreeValue(ctx, opts);
        const olen_v = unsafe { JS_GetPropertyStr(ctx, opts, "length") };
        let olen: i32 = 0;
        * = JS_ToInt32(ctx, &olen, olen_v);
        JS_FreeValue(ctx, olen_v);
        let oi: u32 = 0;
        while (oi < @as(u32, @intCast(if (olen > 0) olen else 0))) : (oi += 1) {
            const opt = JS_GetPropertyUint32(ctx, opts, oi);
            const ov = unsafe { JS_GetPropertyStr(ctx, opt, "value") };
            const os = poToSlice(ctx, alloc, ov);
            JS_FreeValue(ctx, ov);
            let want = false;
            for (w of wanted.items) { if (std.mem.eql(u8, os.asSlice(), w.asSlice())) { want = true; break; } }
            if (poGetPropBool(ctx, opt, "selected") != want) {
                * = unsafe { JS_SetPropertyStr(ctx, opt, "selected", jsBool(want)) };
                changed = true;
            }
            JS_FreeValue(ctx, opt);
        }
    } else {
        const want = if (jsIsUndefined(val_v) || jsIsNull(val_v)) OwnedBytes.init(alloc) else poToSlice(ctx, alloc, val_v);
        const cur_v = unsafe { JS_GetPropertyStr(ctx, control, "value") };
        const cur_s = if (jsIsUndefined(cur_v) || jsIsNull(cur_v)) OwnedBytes.init(alloc) else poToSlice(ctx, alloc, cur_v);
        JS_FreeValue(ctx, cur_v);
        if (!std.mem.eql(u8, cur_s.asSlice(), want.asSlice())) {
            * = unsafe { JS_SetPropertyStr(ctx, control, "value", jsNewString(ctx, want.asSlice())) };
            changed = true;
        }
    }

    if (changed) {
        poDispatchTrustedOrEl(ctx, g, control, "input", true);
        poDispatchTrustedOrEl(ctx, g, control, "change", false);
    }

    const res_obj = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, res_obj, "changed", jsBool(changed)) };
    const out_v = unsafe { JS_GetPropertyStr(ctx, control, "value") };
    * = unsafe { JS_SetPropertyStr(ctx, res_obj, "value", if (jsIsUndefined(out_v)) jsNewString(ctx, "") else out_v) };
    let sargs: [1]JSValue = [res_obj];
    const r = unsafe { JS_Call(ctx, str_fn, json_obj, 1, @ptrCast(&sargs[0])) };
    JS_FreeValue(ctx, res_obj);
    return r;
}

fn poGetPrototype(ctx: *JSContext, g: JSValue, obj: JSValue): JSValue {
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const gpo = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "getPrototypeOf") };
    defer JS_FreeValue(ctx, gpo);
    if (!JS_IsFunction(ctx, gpo)) return jsNull();
    let args: [1]JSValue = [obj];
    const r = unsafe { JS_Call(ctx, gpo, obj_ctor, 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) {
        poClearExc(ctx);
        return jsNull();
    }
    return r;
}

@c fn qjs_html_document_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_install_window_page_ops(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    // 1. window EventTarget methods + getSelection
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, g, "EventTarget") };
    const et_proto = if (poIsObj(et_ctor) || JS_IsFunction(ctx, et_ctor))
        unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") }
    else
        jsUndefined();
    JS_FreeValue(ctx, et_ctor);

    let add_from_proto = false;
    let add_fn = if (poIsObj(et_proto)) unsafe { JS_GetPropertyStr(ctx, et_proto, "addEventListener") } else jsUndefined();
    if (JS_IsFunction(ctx, add_fn)) {
        add_from_proto = true;
    } else {
        JS_FreeValue(ctx, add_fn);
        add_fn = unsafe { JS_NewCFunction2(ctx, qjs_win_add_event_listener, "addEventListener", 3, JS_CFUNC_generic, 0) };
    }
    let rem_from_proto = false;
    let rem_fn = if (poIsObj(et_proto)) unsafe { JS_GetPropertyStr(ctx, et_proto, "removeEventListener") } else jsUndefined();
    if (JS_IsFunction(ctx, rem_fn)) {
        rem_from_proto = true;
    } else {
        JS_FreeValue(ctx, rem_fn);
        rem_fn = unsafe { JS_NewCFunction2(ctx, qjs_win_remove_event_listener, "removeEventListener", 3, JS_CFUNC_generic, 0) };
    }
    let disp_from_proto = false;
    let disp_fn = if (poIsObj(et_proto)) unsafe { JS_GetPropertyStr(ctx, et_proto, "dispatchEvent") } else jsUndefined();
    if (JS_IsFunction(ctx, disp_fn)) {
        disp_from_proto = true;
    } else {
        JS_FreeValue(ctx, disp_fn);
        disp_fn = unsafe { JS_NewCFunction2(ctx, qjs_win_dispatch_event, "dispatchEvent", 1, JS_CFUNC_generic, 0) };
    }
    const g_inherits_et = poInheritsFrom(ctx, g, et_proto);

    const sel_fn = unsafe { JS_NewCFunction2(ctx, qjs_win_get_selection, "getSelection", 0, JS_CFUNC_generic, 0) };
    if (!(g_inherits_et && add_from_proto)) * = unsafe { JS_SetPropertyStr(ctx, g, "addEventListener", JS_DupValue(ctx, add_fn)) };
    if (!(g_inherits_et && rem_from_proto)) * = unsafe { JS_SetPropertyStr(ctx, g, "removeEventListener", JS_DupValue(ctx, rem_fn)) };
    if (!(g_inherits_et && disp_from_proto)) * = unsafe { JS_SetPropertyStr(ctx, g, "dispatchEvent", JS_DupValue(ctx, disp_fn)) };
    * = unsafe { JS_SetPropertyStr(ctx, g, "getSelection", JS_DupValue(ctx, sel_fn)) };
    const win = unsafe { JS_GetPropertyStr(ctx, g, "window") };
    if (poIsObj(win) && !poSameObj(win, g)) {
        const win_inherits_et = poInheritsFrom(ctx, win, et_proto);
        if (!(win_inherits_et && add_from_proto)) * = unsafe { JS_SetPropertyStr(ctx, win, "addEventListener", JS_DupValue(ctx, add_fn)) };
        if (!(win_inherits_et && rem_from_proto)) * = unsafe { JS_SetPropertyStr(ctx, win, "removeEventListener", JS_DupValue(ctx, rem_fn)) };
        if (!(win_inherits_et && disp_from_proto)) * = unsafe { JS_SetPropertyStr(ctx, win, "dispatchEvent", JS_DupValue(ctx, disp_fn)) };
        * = unsafe { JS_SetPropertyStr(ctx, win, "getSelection", JS_DupValue(ctx, sel_fn)) };
    }
    JS_FreeValue(ctx, et_proto);
    JS_FreeValue(ctx, win);
    JS_FreeValue(ctx, add_fn);
    JS_FreeValue(ctx, rem_fn);
    JS_FreeValue(ctx, disp_fn);
    JS_FreeValue(ctx, sel_fn);

    // 2. __treeSeq, __capsurf_find_node_by_id, __capsurf_setControlValueJson
    const ts = unsafe { JS_GetPropertyStr(ctx, g, "__treeSeq") };
    if (jsIsUndefined(ts)) * = unsafe { JS_SetPropertyStr(ctx, g, "__treeSeq", jsInt(1)) };
    JS_FreeValue(ctx, ts);
    webidlDefineMethod(ctx, g, "__capsurf_find_node_by_id", qjs_find_node_by_id_js, 1);
    webidlDefineMethod(ctx, g, "__capsurf_setControlValueJson", qjs_set_control_value_json, 1);

    // 3. HTML*Element constructor prototype chain
    const html_el = unsafe { JS_GetPropertyStr(ctx, g, "HTMLElement") };
    defer JS_FreeValue(ctx, html_el);
    const el = unsafe { JS_GetPropertyStr(ctx, g, "Element") };
    defer JS_FreeValue(ctx, el);
    if (JS_IsFunction(ctx, html_el)) {
        if (JS_IsFunction(ctx, el)) * = JS_SetPrototype(ctx, html_el, el);
        const html_proto = unsafe { JS_GetPropertyStr(ctx, html_el, "prototype") };
        defer JS_FreeValue(ctx, html_proto);
        const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
        defer JS_FreeValue(ctx, obj_ctor);
        const keys_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "keys") };
        defer JS_FreeValue(ctx, keys_fn);
        if (JS_IsFunction(ctx, keys_fn) && poIsObj(html_proto)) {
            let kargs: [1]JSValue = [g];
            const keys = unsafe { JS_Call(ctx, keys_fn, obj_ctor, 1, @ptrCast(&kargs[0])) };
            if (!jsIsException(keys)) {
                const klen_v = unsafe { JS_GetPropertyStr(ctx, keys, "length") };
                let klen: i32 = 0;
                * = JS_ToInt32(ctx, &klen, klen_v);
                JS_FreeValue(ctx, klen_v);
                const alloc = std.heap.c_allocator;
                let ki: u32 = 0;
                while (ki < @as(u32, @intCast(if (klen > 0) klen else 0))) : (ki += 1) {
                    const kv = JS_GetPropertyUint32(ctx, keys, ki);
                    const ks_ob = poToSlice(ctx, alloc, kv);
                    const ks = ks_ob.asSlice();
                    JS_FreeValue(ctx, kv);
                    if (!std.mem.eql(u8, ks, "HTMLElement") &&
                        std.mem.startsWith(u8, ks, "HTML") &&
                        std.mem.endsWith(u8, ks, "Element") &&
                        ks.len > 11)
                    {
                        let kz = OwnedBytes.fromSlice(alloc, ks) catch { continue; };
                        kz.appendByte(0) catch { continue; };
                        const ctor = unsafe { JS_GetPropertyStr(ctx, g, @as([*:0]const u8, @ptrCast(kz.asSlice().ptr))) };
                        if (JS_IsFunction(ctx, ctor)) {
                            const cproto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
                            if (poIsObj(cproto)) {
                                let cur = poGetPrototype(ctx, g, cproto);
                                let is_sub = false;
                                while (poIsObj(cur)) {
                                    if (poSameObj(cur, html_proto)) { is_sub = true; break; }
                                    const nxt = poGetPrototype(ctx, g, cur);
                                    JS_FreeValue(ctx, cur);
                                    cur = nxt;
                                }
                                JS_FreeValue(ctx, cur);
                                if (is_sub) {
                                    if (std.mem.eql(u8, ks, "HTMLVideoElement") || std.mem.eql(u8, ks, "HTMLAudioElement")) {
                                        const media_el = unsafe { JS_GetPropertyStr(ctx, g, "HTMLMediaElement") };
                                        if (JS_IsFunction(ctx, media_el)) {
                                            * = JS_SetPrototype(ctx, ctor, media_el);
                                        } else {
                                            * = JS_SetPrototype(ctx, ctor, html_el);
                                        }
                                        JS_FreeValue(ctx, media_el);
                                    } else {
                                        * = JS_SetPrototype(ctx, ctor, html_el);
                                    }
                                }
                            }
                            JS_FreeValue(ctx, cproto);
                        }
                        JS_FreeValue(ctx, ctor);
                    }
                }
                JS_FreeValue(ctx, keys);
            } else {
                poClearExc(ctx);
            }
        }
    }

    // 4. HTMLDocument subclass
    const doc_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Document") };
    defer JS_FreeValue(ctx, doc_ctor);
    if (JS_IsFunction(ctx, doc_ctor)) {
        const cur_hd = unsafe { JS_GetPropertyStr(ctx, g, "HTMLDocument") };
        const needs_hd = !JS_IsFunction(ctx, cur_hd) || poSameObj(cur_hd, doc_ctor);
        JS_FreeValue(ctx, cur_hd);
        if (needs_hd) {
            const doc_proto = unsafe { JS_GetPropertyStr(ctx, doc_ctor, "prototype") };
            defer JS_FreeValue(ctx, doc_proto);
            const hd_proto = JS_NewObject(ctx);
            if (poIsObj(doc_proto)) * = JS_SetPrototype(ctx, hd_proto, doc_proto);
            webidlDefineToStringTag(ctx, hd_proto, "HTMLDocument");
            const hd_ctor = unsafe { JS_NewCFunction2(ctx, qjs_html_document_ctor, "HTMLDocument", 0, JS_CFUNC_constructor, 0) };
            * = JS_SetConstructor(ctx, hd_ctor, hd_proto);
            * = JS_SetPrototype(ctx, hd_ctor, doc_ctor);
            unsafe { * = JS_DefinePropertyValueStr(ctx, g, "HTMLDocument", JS_DupValue(ctx, hd_ctor), JS_PROP_C_W_E); }
            const win2 = unsafe { JS_GetPropertyStr(ctx, g, "window") };
            if (poIsObj(win2) && !poSameObj(win2, g)) {
                unsafe { * = JS_DefinePropertyValueStr(ctx, win2, "HTMLDocument", JS_DupValue(ctx, hd_ctor), JS_PROP_C_W_E); }
            }
            JS_FreeValue(ctx, win2);
            const doc_inst = unsafe { JS_GetPropertyStr(ctx, g, "document") };
            if (poIsObj(doc_inst)) {
                const dp = poGetPrototype(ctx, g, doc_inst);
                if (poSameObj(dp, doc_proto)) * = JS_SetPrototype(ctx, doc_inst, hd_proto);
                JS_FreeValue(ctx, dp);
            }
            JS_FreeValue(ctx, doc_inst);
            JS_FreeValue(ctx, hd_ctor);
            JS_FreeValue(ctx, hd_proto);
        }
    }
    return jsUndefined();
}

pub fn registerWindowPageOps(ctx: *JSContext, global: JSValue) {
    webidlDefineMethod(ctx, global, "__capsurf_install_window_page_ops", qjs_install_window_page_ops, 0);
    webidlDefineMethod(ctx, global, "__capsurf_install_index_tail", qjs_install_index_tail, 0);
    webidlDefineMethod(ctx, global, "__capsurf_makeTagCollection", qjs_po_make_tag_collection, 2);
    webidlDefineMethod(ctx, global, "__capsurf_makeTagNSCollection", qjs_po_make_tag_ns_collection, 3);
    webidlDefineMethod(ctx, global, "__capsurf_makeClassCollection", qjs_po_make_class_collection, 2);
    webidlDefineMethod(ctx, global, "__capsurf_install_proxy_fmt_hook", qjs_po_install_proxy_fmt_hook, 0);
    webidlDefineMethod(ctx, global, "__capsurf_escapeHtml", qjs_po_escape_html, 1);
    webidlDefineMethod(ctx, global, "__capsurf_unescapeHtml", qjs_po_unescape_html, 1);
    webidlDefineMethod(ctx, global, "__capsurf_normalizeAttributeName", qjs_po_norm_attr_name, 1);
    webidlDefineMethod(ctx, global, "__capsurf_normalizeErrorMessage", qjs_po_norm_err_msg, 1);
    webidlDefineMethod(ctx, global, "__capsurf_install_error_tostr", qjs_po_install_error_tostr, 0);
    webidlDefineMethod(ctx, global, "__capsurf_getSelectOptionsCollection", qjs_po_get_select_options_coll, 1);
    webidlDefineMethod(ctx, global, "__capsurf_getElementChildren", qjs_po_get_element_children, 1);
    webidlDefineMethod(ctx, global, "__capsurf_getElementChildrenCollection", qjs_po_get_element_children_coll, 1);
    webidlDefineMethod(ctx, global, "__capsurf_isXmlName", qjs_po_is_xml_name, 1);
    webidlDefineMethod(ctx, global, "__capsurf_validateName", qjs_po_validate_name, 1);
    webidlDefineMethod(ctx, global, "__capsurf_validateAttributeName", qjs_po_validate_attr_name, 1);
    webidlDefineMethod(ctx, global, "__capsurf_install_docfrag_selectors", qjs_po_install_docfrag_selectors, 0);
}

// ============================================================================
// Index Tail (__ks_import, __ks_resolve_import_map, Object.prototype.fetch, eval wrap, PascalCase non-enum)
// ============================================================================

@c fn qjs_it_noop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = this_val; * = argc; * = argv;
    return jsUndefined();
}

@c fn qjs_it_zero(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = this_val; * = argc; * = argv;
    return jsInt(0);
}

@c fn qjs_it_promise_undef(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const p_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Promise") };
    defer JS_FreeValue(ctx, p_ctor);
    const res_fn = unsafe { JS_GetPropertyStr(ctx, p_ctor, "resolve") };
    defer JS_FreeValue(ctx, res_fn);
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, res_fn, p_ctor, 0, @ptrCast(&dummy[0])) };
}

@c fn qjs_it_ks_import(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const alloc = std.heap.c_allocator;
    const spec = if (argc >= 1) poToSlice(ctx, alloc, unsafe { argv[0] }) else (OwnedBytes.fromSlice(alloc, "undefined") catch OwnedBytes.init(alloc));
    let msg_ob = OwnedBytes.init(alloc);
    msg_ob.appendFmt("Dynamic import not supported: {s}", .{spec.asSlice()}) catch {};
    const msg = if (msg_ob.len > 0) msg_ob.asSlice() else "Dynamic import not supported";
    const te_ctor = unsafe { JS_GetPropertyStr(ctx, g, "TypeError") };
    defer JS_FreeValue(ctx, te_ctor);
    let targs: [1]JSValue = [jsNewString(ctx, msg)];
    const err_obj = unsafe { JS_CallConstructor(ctx, te_ctor, 1, @ptrCast(&targs[0])) };
    JS_FreeValue(ctx, targs[0]);
    const p_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Promise") };
    defer JS_FreeValue(ctx, p_ctor);
    const rej_fn = unsafe { JS_GetPropertyStr(ctx, p_ctor, "reject") };
    defer JS_FreeValue(ctx, rej_fn);
    let rargs: [1]JSValue = [err_obj];
    const r = unsafe { JS_Call(ctx, rej_fn, p_ctor, 1, @ptrCast(&rargs[0])) };
    JS_FreeValue(ctx, err_obj);
    return r;
}

@c fn qjs_it_ks_resolve_import_map(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = this_val;
    if (argc >= 1) return JS_DupValue(ctx, unsafe { argv[0] });
    return jsUndefined();
}

@c fn qjs_it_obj_fetch_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = this_val; * = argc; * = argv;
    return jsUndefined();
}

@c fn qjs_it_obj_fetch_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const obj_proto = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "prototype") };
    defer JS_FreeValue(ctx, obj_proto);
    if (!poSameObj(this_val, obj_proto)) {
        const dp = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "defineProperty") };
        defer JS_FreeValue(ctx, dp);
        const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
        const desc = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, desc, "value", JS_DupValue(ctx, v)) };
        * = unsafe { JS_SetPropertyStr(ctx, desc, "writable", jsBool(true)) };
        * = unsafe { JS_SetPropertyStr(ctx, desc, "enumerable", jsBool(true)) };
        * = unsafe { JS_SetPropertyStr(ctx, desc, "configurable", jsBool(true)) };
        let dargs: [3]JSValue = [this_val, jsNewString(ctx, "fetch"), desc];
        const r = unsafe { JS_Call(ctx, dp, obj_ctor, 3, @ptrCast(&dargs[0])) };
        if (jsIsException(r)) poClearExc(ctx) else JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, dargs[1]);
        JS_FreeValue(ctx, desc);
    }
    return jsUndefined();
}

@c fn qjs_it_wrapped_eval(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const orig_eval = unsafe { func_data[0] };
    let code = if (argc >= 1) JS_DupValue(ctx, unsafe { argv[0] }) else jsUndefined();
    if (code.tag == JS_TAG_STRING) {
        const g = JS_GetGlobalObject(ctx);
        const on_eval = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_on_eval") };
        if (JS_IsFunction(ctx, on_eval)) {
            let eargs: [1]JSValue = [code];
            const nc = unsafe { JS_Call(ctx, on_eval, g, 1, @ptrCast(&eargs[0])) };
            if (jsIsException(nc)) {
                poClearExc(ctx);
            } else {
                JS_FreeValue(ctx, code);
                code = nc;
            }
        }
        JS_FreeValue(ctx, on_eval);
        JS_FreeValue(ctx, g);
    }
    let cargs: [1]JSValue = [code];
    const r = unsafe { JS_Call(ctx, orig_eval, this_val, if (argc >= 1) 1 else 0, @ptrCast(&cargs[0])) };
    JS_FreeValue(ctx, code);
    return r;
}

@c fn qjs_install_index_tail(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const gopd = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor") };
    defer JS_FreeValue(ctx, gopd);
    const dp = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "defineProperty") };
    defer JS_FreeValue(ctx, dp);
    const gopn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyNames") };
    defer JS_FreeValue(ctx, gopn);

    // 1. kitesurf.internals sealing + pumpDueTimers + __ks_import + __ks_resolve_import_map
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") };
    defer JS_FreeValue(ctx, sym_ctor);
    if (JS_IsFunction(ctx, sym_ctor)) {
        const for_fn = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "for") };
        defer JS_FreeValue(ctx, for_fn);
        if (JS_IsFunction(ctx, for_fn)) {
            let sargs: [1]JSValue = [jsNewString(ctx, "kitesurf.internals")];
            const sym = unsafe { JS_Call(ctx, for_fn, sym_ctor, 1, @ptrCast(&sargs[0])) };
            JS_FreeValue(ctx, sargs[0]);
            if (!jsIsException(sym)) {
                const atom = JS_ValueToAtom(ctx, sym);
                let rec = JS_GetProperty(ctx, g, atom);
                if (!poIsObj(rec)) {
                    JS_FreeValue(ctx, rec);
                    rec = JS_NewObject(ctx);
                    * = unsafe { JS_SetPropertyStr(ctx, rec, "canvasPushMs", jsInt(0)) };
                    webidlDefineMethod(ctx, rec, "demandFontOutlines", qjs_it_noop, 0);
                    webidlDefineMethod(ctx, rec, "fontsInflightCount", qjs_it_zero, 0);
                    webidlDefineMethod(ctx, rec, "fontsReady", qjs_it_promise_undef, 0);
                }
                const pdt = unsafe { JS_GetPropertyStr(ctx, rec, "pumpDueTimers") };
                if (!JS_IsFunction(ctx, pdt)) {
                    const nat_pdt = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_pump_timers") };
                    if (JS_IsFunction(ctx, nat_pdt)) {
                        * = unsafe { JS_SetPropertyStr(ctx, rec, "pumpDueTimers", JS_DupValue(ctx, nat_pdt)) };
                    }
                    JS_FreeValue(ctx, nat_pdt);
                }
                JS_FreeValue(ctx, pdt);
                let gargs: [2]JSValue = [g, sym];
                const cur_d = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&gargs[0])) };
                let can_def = true;
                if (!jsIsException(cur_d) && poIsObj(cur_d)) {
                    can_def = poGetPropBool(ctx, cur_d, "configurable");
                } else if (jsIsException(cur_d)) {
                    poClearExc(ctx);
                }
                JS_FreeValue(ctx, cur_d);
                if (can_def) {
                    const nd = JS_NewObject(ctx);
                    * = unsafe { JS_SetPropertyStr(ctx, nd, "value", JS_DupValue(ctx, rec)) };
                    * = unsafe { JS_SetPropertyStr(ctx, nd, "enumerable", jsBool(false)) };
                    * = unsafe { JS_SetPropertyStr(ctx, nd, "writable", jsBool(false)) };
                    * = unsafe { JS_SetPropertyStr(ctx, nd, "configurable", jsBool(false)) };
                    let dargs: [3]JSValue = [g, sym, nd];
                    const dr = unsafe { JS_Call(ctx, dp, obj_ctor, 3, @ptrCast(&dargs[0])) };
                    if (jsIsException(dr)) poClearExc(ctx) else JS_FreeValue(ctx, dr);
                    JS_FreeValue(ctx, nd);
                }
                JS_FreeValue(ctx, rec);
                JS_FreeAtom(ctx, atom);
            } else {
                poClearExc(ctx);
            }
            JS_FreeValue(ctx, sym);
        }
    }

    const ks_imp = unsafe { JS_NewCFunction2(ctx, qjs_it_ks_import, "__ks_import", 1, JS_CFUNC_generic, 0) };
    unsafe { * = JS_DefinePropertyValueStr(ctx, g, "__ks_import", ks_imp, 0); }
    const ks_res = unsafe { JS_NewCFunction2(ctx, qjs_it_ks_resolve_import_map, "__ks_resolve_import_map", 1, JS_CFUNC_generic, 0) };
    unsafe { * = JS_DefinePropertyValueStr(ctx, g, "__ks_resolve_import_map", ks_res, 0); }

    // 2. Object.prototype.fetch
    const obj_proto = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "prototype") };
    if (poIsObj(obj_proto)) {
        const refl = unsafe { JS_GetPropertyStr(ctx, g, "Reflect") };
        const del_p = unsafe { JS_GetPropertyStr(ctx, refl, "deleteProperty") };
        if (JS_IsFunction(ctx, del_p)) {
            let rargs: [2]JSValue = [obj_proto, jsNewString(ctx, "fetch")];
            const rr = unsafe { JS_Call(ctx, del_p, refl, 2, @ptrCast(&rargs[0])) };
            if (jsIsException(rr)) poClearExc(ctx) else JS_FreeValue(ctx, rr);
            JS_FreeValue(ctx, rargs[1]);
        }
        JS_FreeValue(ctx, del_p);
        JS_FreeValue(ctx, refl);
        const fget = unsafe { JS_NewCFunction2(ctx, qjs_it_obj_fetch_get, "get fetch", 0, JS_CFUNC_generic, 0) };
        const fset = unsafe { JS_NewCFunction2(ctx, qjs_it_obj_fetch_set, "set fetch", 1, JS_CFUNC_generic, 0) };
        const fdesc = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, fdesc, "get", fget) };
        * = unsafe { JS_SetPropertyStr(ctx, fdesc, "set", fset) };
        * = unsafe { JS_SetPropertyStr(ctx, fdesc, "enumerable", jsBool(false)) };
        * = unsafe { JS_SetPropertyStr(ctx, fdesc, "configurable", jsBool(true)) };
        let dargs: [3]JSValue = [obj_proto, jsNewString(ctx, "fetch"), fdesc];
        const dr = unsafe { JS_Call(ctx, dp, obj_ctor, 3, @ptrCast(&dargs[0])) };
        if (jsIsException(dr)) poClearExc(ctx) else JS_FreeValue(ctx, dr);
        JS_FreeValue(ctx, dargs[1]);
        JS_FreeValue(ctx, fdesc);
    }
    JS_FreeValue(ctx, obj_proto);

    // 2b. Ensure global/window.fetch is a data property (not an accessor) for WebIDL compliance
    const cur_fetch = unsafe { JS_GetPropertyStr(ctx, g, "fetch") };
    if (JS_IsFunction(ctx, cur_fetch)) {
        const wdesc = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, wdesc, "value", JS_DupValue(ctx, cur_fetch)) };
        * = unsafe { JS_SetPropertyStr(ctx, wdesc, "writable", jsBool(true)) };
        * = unsafe { JS_SetPropertyStr(ctx, wdesc, "enumerable", jsBool(true)) };
        * = unsafe { JS_SetPropertyStr(ctx, wdesc, "configurable", jsBool(true)) };
        let wargs: [3]JSValue = [g, jsNewString(ctx, "fetch"), wdesc];
        const wr = unsafe { JS_Call(ctx, dp, obj_ctor, 3, @ptrCast(&wargs[0])) };
        if (jsIsException(wr)) poClearExc(ctx) else JS_FreeValue(ctx, wr);
        JS_FreeValue(ctx, wargs[1]);
        const win_obj = unsafe { JS_GetPropertyStr(ctx, g, "window") };
        if (poIsObj(win_obj) && !poSameObj(win_obj, g)) {
            let wargs2: [3]JSValue = [win_obj, jsNewString(ctx, "fetch"), wdesc];
            const wr2 = unsafe { JS_Call(ctx, dp, obj_ctor, 3, @ptrCast(&wargs2[0])) };
            if (jsIsException(wr2)) poClearExc(ctx) else JS_FreeValue(ctx, wr2);
            JS_FreeValue(ctx, wargs2[1]);
        }
        JS_FreeValue(ctx, win_obj);
        JS_FreeValue(ctx, wdesc);
    }
    JS_FreeValue(ctx, cur_fetch);

    // 3. Wrap global.eval only when an eval hook is explicitly active so
    // intrinsic %eval% preserves ECMAScript direct-eval scoping (e.g. `with (window)` popups).
    if (poGetPropBool(ctx, g, "__capsurf_has_eval_hook")) {
        const orig_eval = unsafe { JS_GetPropertyStr(ctx, g, "eval") };
        if (JS_IsFunction(ctx, orig_eval) && !poGetPropBool(ctx, orig_eval, "__capsurf_wrapped")) {
            let fd: [1]JSValue = [orig_eval];
            const wrap_eval = unsafe { JS_NewCFunctionData2(ctx, qjs_it_wrapped_eval, "_capsurfEval", 1, 0, 1, @ptrCast(&fd[0])) };
            * = unsafe { JS_SetPropertyStr(ctx, wrap_eval, "__capsurf_wrapped", jsBool(true)) };
            * = unsafe { JS_SetPropertyStr(ctx, g, "eval", wrap_eval) };
        }
        JS_FreeValue(ctx, orig_eval);
    }

    // 4. Make PascalCase constructors non-enumerable
    const alloc = std.heap.c_allocator;
    let kargs: [1]JSValue = [g];
    const keys = unsafe { JS_Call(ctx, gopn, obj_ctor, 1, @ptrCast(&kargs[0])) };
    if (!jsIsException(keys)) {
        const klen_v = unsafe { JS_GetPropertyStr(ctx, keys, "length") };
        let klen: i32 = 0;
        * = JS_ToInt32(ctx, &klen, klen_v);
        JS_FreeValue(ctx, klen_v);
        let ki: u32 = 0;
        while (ki < @as(u32, @intCast(if (klen > 0) klen else 0))) : (ki += 1) {
            const kv = JS_GetPropertyUint32(ctx, keys, ki);
            const ks_ob = poToSlice(ctx, alloc, kv);
            const ks = ks_ob.asSlice();
            if (ks.len > 0 && ks[0] >= 'A' && ks[0] <= 'Z') {
                let gargs: [2]JSValue = [g, kv];
                const d = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&gargs[0])) };
                if (!jsIsException(d) && poIsObj(d)) {
                    const dv = unsafe { JS_GetPropertyStr(ctx, d, "value") };
                    if (JS_IsFunction(ctx, dv) && poGetPropBool(ctx, d, "enumerable") && poGetPropBool(ctx, d, "configurable")) {
                        const nd = JS_NewObject(ctx);
                        * = unsafe { JS_SetPropertyStr(ctx, nd, "value", JS_DupValue(ctx, dv)) };
                        const w_prop = unsafe { JS_GetPropertyStr(ctx, d, "writable") };
                        * = unsafe { JS_SetPropertyStr(ctx, nd, "writable", w_prop) };
                        * = unsafe { JS_SetPropertyStr(ctx, nd, "enumerable", jsBool(false)) };
                        * = unsafe { JS_SetPropertyStr(ctx, nd, "configurable", jsBool(true)) };
                        let dargs: [3]JSValue = [g, kv, nd];
                        const dr = unsafe { JS_Call(ctx, dp, obj_ctor, 3, @ptrCast(&dargs[0])) };
                        if (jsIsException(dr)) poClearExc(ctx) else JS_FreeValue(ctx, dr);
                        JS_FreeValue(ctx, nd);
                    }
                    JS_FreeValue(ctx, dv);
                } else if (jsIsException(d)) {
                    poClearExc(ctx);
                }
                JS_FreeValue(ctx, d);
            }
            JS_FreeValue(ctx, kv);
        }
        JS_FreeValue(ctx, keys);
    } else {
        poClearExc(ctx);
    }
    return jsUndefined();
}

// ============================================================================
// Live HTMLCollection Helpers (_makeTagCollection, _makeTagNSCollection, _makeClassCollection)
// ============================================================================

fn poGetOwnerDocHtmlFlag(ctx: *JSContext, root: JSValue): bool {
    const od = unsafe { JS_GetPropertyStr(ctx, root, "ownerDocument") };
    const doc = if (poIsObj(od)) od else JS_DupValue(ctx, root);
    if (poIsObj(od)) {} else JS_FreeValue(ctx, od);
    defer JS_FreeValue(ctx, doc);
    const ct_v = unsafe { JS_GetPropertyStr(ctx, doc, "contentType") };
    defer JS_FreeValue(ctx, ct_v);
    if (jsIsUndefined(ct_v) || jsIsNull(ct_v)) return true;
    const alloc = std.heap.c_allocator;
    const ct = poToSlice(ctx, alloc, ct_v);
    const cts = ct.asSlice();
    return !std.mem.eql(u8, cts, "application/xml") && !std.mem.eql(u8, cts, "text/xml") && !std.mem.eql(u8, cts, "application/xhtml+xml") && !std.mem.eql(u8, cts, "image/svg+xml");
}

fn poGetOwnerDocQuirksFlag(ctx: *JSContext, root: JSValue): bool {
    const od = unsafe { JS_GetPropertyStr(ctx, root, "ownerDocument") };
    const doc = if (poIsObj(od)) od else JS_DupValue(ctx, root);
    if (poIsObj(od)) {} else JS_FreeValue(ctx, od);
    defer JS_FreeValue(ctx, doc);
    const cm_v = unsafe { JS_GetPropertyStr(ctx, doc, "compatMode") };
    defer JS_FreeValue(ctx, cm_v);
    if (jsIsUndefined(cm_v) || jsIsNull(cm_v)) return false;
    const alloc = std.heap.c_allocator;
    const cm = poToSlice(ctx, alloc, cm_v);
    return std.mem.eql(u8, cm.asSlice(), "BackCompat");
}

fn poWalkElementsUpgrade(ctx: *JSContext, g: JSValue, node: JSValue, arr: JSValue, idx: *u32, mode: i32, q: []const u8, ns: []const u8, has_ns: bool, cls_tokens: []const []const u8, is_html_doc: bool) {
    if (!poIsObj(node)) return;
    const alloc = std.heap.c_allocator;
    const up_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_upgradeElement") };
    defer JS_FreeValue(ctx, up_fn);

    let stack = ManagedVec<JSValue>.init(alloc);
    defer {
        for (sv of stack.items) JS_FreeValue(ctx, sv);
        stack.deinit();
    }
    let q_lower_buf = OwnedBytes.init(alloc);
    let q_lower: []const u8 = q;
    if (mode == 0 && is_html_doc && !std.mem.eql(u8, q, "*")) {
        q_lower_buf.appendSlice(q) catch {};
        let qbs = q_lower_buf.asMutSlice();
        let qi: usize = 0;
        while (qi < qbs.len) : (qi += 1) qbs[qi] = std.ascii.toLower(qbs[qi]);
        q_lower = q_lower_buf.asSlice();
    }
    let cur = unsafe { JS_GetPropertyStr(ctx, node, "firstChild") };
    if (jsIsException(cur)) { poClearExc(ctx); cur = jsNull(); }
    while (poIsObj(cur)) {
        let matched = false;
        const nt_v = unsafe { JS_GetPropertyStr(ctx, cur, "nodeType") };
        let nt: i32 = 0;
        if (jsIsException(nt_v)) {
            poClearExc(ctx);
        } else {
            if (JS_ToInt32(ctx, &nt, nt_v) < 0) poClearExc(ctx);
            JS_FreeValue(ctx, nt_v);
        }
        if (nt == 1) {
            if (mode == 0) {
                if (std.mem.eql(u8, q, "*")) {
                    matched = true;
                } else {
                    let ns_v = unsafe { JS_GetPropertyStr(ctx, cur, "namespaceURI") };
                    if (jsIsException(ns_v)) { poClearExc(ctx); ns_v = jsUndefined(); }
                    let is_html_el = jsIsUndefined(ns_v);
                    if (!is_html_el && !jsIsNull(ns_v)) {
                        const nss = poToSlice(ctx, alloc, ns_v);
                        is_html_el = std.mem.eql(u8, nss.asSlice(), "http://www.w3.org/1999/xhtml");
                    }
                    JS_FreeValue(ctx, ns_v);
                    if (is_html_doc && is_html_el) {
                        let ln_v = unsafe { JS_GetPropertyStr(ctx, cur, "localName") };
                        if (jsIsException(ln_v)) { poClearExc(ctx); ln_v = jsUndefined(); }
                        if (!jsIsUndefined(ln_v) && !jsIsNull(ln_v) && jsToBool(ctx, ln_v)) {
                            const lns_ob = poToSlice(ctx, alloc, ln_v);
                            const lns = lns_ob.asSlice();
                            let px_v = unsafe { JS_GetPropertyStr(ctx, cur, "prefix") };
                            if (jsIsException(px_v)) { poClearExc(ctx); px_v = jsUndefined(); }
                            if (!jsIsUndefined(px_v) && !jsIsNull(px_v) && jsToBool(ctx, px_v)) {
                                const pxs_ob = poToSlice(ctx, alloc, px_v);
                                const pxs = pxs_ob.asSlice();
                                if (pxs.len > 0) {
                                    if (q_lower.len == pxs.len + 1 + lns.len && q_lower[pxs.len] == ':') {
                                        matched = std.mem.eql(u8, q_lower[0..pxs.len], pxs) && std.mem.eql(u8, q_lower[pxs.len + 1 ..], lns);
                                    }
                                } else {
                                    matched = std.mem.eql(u8, lns, q_lower);
                                }
                            } else {
                                matched = std.mem.eql(u8, lns, q_lower);
                            }
                            JS_FreeValue(ctx, px_v);
                        } else {
                            let tn = unsafe { JS_GetPropertyStr(ctx, cur, "tagName") };
                            if (jsIsException(tn)) { poClearExc(ctx); tn = jsUndefined(); }
                            if (jsIsUndefined(tn) || jsIsNull(tn)) {
                                JS_FreeValue(ctx, tn);
                                tn = unsafe { JS_GetPropertyStr(ctx, cur, "nodeName") };
                                if (jsIsException(tn)) { poClearExc(ctx); tn = jsUndefined(); }
                            }
                            let ts_ob = poToSlice(ctx, alloc, tn);
                            JS_FreeValue(ctx, tn);
                            let ts = ts_ob.asMutSlice();
                            let li: usize = 0;
                            while (li < ts.len) : (li += 1) ts[li] = std.ascii.toLower(ts[li]);
                            matched = std.mem.eql(u8, ts, q_lower);
                        }
                        JS_FreeValue(ctx, ln_v);
                    } else {
                        let tn = unsafe { JS_GetPropertyStr(ctx, cur, "tagName") };
                        if (jsIsException(tn)) { poClearExc(ctx); tn = jsUndefined(); }
                        if (jsIsUndefined(tn) || jsIsNull(tn)) {
                            JS_FreeValue(ctx, tn);
                            tn = unsafe { JS_GetPropertyStr(ctx, cur, "nodeName") };
                            if (jsIsException(tn)) { poClearExc(ctx); tn = jsUndefined(); }
                        }
                        const ts = poToSlice(ctx, alloc, tn);
                        JS_FreeValue(ctx, tn);
                        matched = std.mem.eql(u8, ts.asSlice(), q);
                    }
                }
            } else if (mode == 1) {
                let ns_v = unsafe { JS_GetPropertyStr(ctx, cur, "namespaceURI") };
                if (jsIsException(ns_v)) { poClearExc(ctx); ns_v = jsUndefined(); }
                let ns_match = false;
                if (has_ns && std.mem.eql(u8, ns, "*")) {
                    ns_match = true;
                } else if (!has_ns) {
                    ns_match = jsIsNull(ns_v);
                } else if (jsIsUndefined(ns_v)) {
                    ns_match = std.mem.eql(u8, ns, "http://www.w3.org/1999/xhtml");
                } else if (!jsIsNull(ns_v)) {
                    const nss = poToSlice(ctx, alloc, ns_v);
                    ns_match = std.mem.eql(u8, nss.asSlice(), ns);
                }
                JS_FreeValue(ctx, ns_v);
                if (ns_match) {
                    if (std.mem.eql(u8, q, "*")) {
                        matched = true;
                    } else {
                        let ln_v = unsafe { JS_GetPropertyStr(ctx, cur, "localName") };
                        if (jsIsException(ln_v)) { poClearExc(ctx); ln_v = jsUndefined(); }
                        let lns_ob = OwnedBytes.init(alloc);
                        if (!jsIsUndefined(ln_v) && !jsIsNull(ln_v) && jsToBool(ctx, ln_v)) {
                            lns_ob = poToSlice(ctx, alloc, ln_v);
                        } else {
                            let tn = unsafe { JS_GetPropertyStr(ctx, cur, "tagName") };
                            if (jsIsException(tn)) { poClearExc(ctx); tn = jsUndefined(); }
                            if (jsIsUndefined(tn) || jsIsNull(tn)) {
                                JS_FreeValue(ctx, tn);
                                tn = unsafe { JS_GetPropertyStr(ctx, cur, "nodeName") };
                                if (jsIsException(tn)) { poClearExc(ctx); tn = jsUndefined(); }
                            }
                            lns_ob = poToSlice(ctx, alloc, tn);
                            JS_FreeValue(ctx, tn);
                            let lms = lns_ob.asMutSlice();
                            let li: usize = 0;
                            while (li < lms.len) : (li += 1) lms[li] = std.ascii.toLower(lms[li]);
                        }
                        JS_FreeValue(ctx, ln_v);
                        matched = std.mem.eql(u8, lns_ob.asSlice(), q);
                    }
                }
            } else {
                const ga = unsafe { JS_GetPropertyStr(ctx, cur, "getAttribute") };
                let cv = jsUndefined();
                if (jsIsException(ga)) {
                    poClearExc(ctx);
                } else if (JS_IsFunction(ctx, ga)) {
                    let gargs: [1]JSValue = [jsNewString(ctx, "class")];
                    cv = unsafe { JS_Call(ctx, ga, cur, 1, @ptrCast(&gargs[0])) };
                    JS_FreeValue(ctx, gargs[0]);
                    if (jsIsException(cv)) { poClearExc(ctx); cv = jsUndefined(); }
                } else {
                    cv = unsafe { JS_GetPropertyStr(ctx, cur, "className") };
                    if (jsIsException(cv)) { poClearExc(ctx); cv = jsUndefined(); }
                }
                JS_FreeValue(ctx, ga);
                if (!jsIsUndefined(cv) && !jsIsNull(cv)) {
                    const cs_ob = poToSlice(ctx, alloc, cv);
                    const cs = cs_ob.asSlice();
                    if (cs.len > 0) {
                        matched = true;
                        for (tok of cls_tokens) {
                            let found_t = false;
                            let it = std.mem.tokenizeAny(u8, cs, " \t\r\n\x0c");
                            while (et := it.next()) {
                                const eq = if (is_html_doc) std.ascii.eqlIgnoreCase(et, tok) else std.mem.eql(u8, et, tok);
                                if (eq) { found_t = true; break; }
                            }
                            if (!found_t) { matched = false; break; }
                        }
                    }
                }
                JS_FreeValue(ctx, cv);
            }
        }

        if (matched) {
            let item = JS_DupValue(ctx, cur);
            if (JS_IsFunction(ctx, up_fn)) {
                let uargs: [1]JSValue = [item];
                const ur = unsafe { JS_Call(ctx, up_fn, g, 1, @ptrCast(&uargs[0])) };
                if (!jsIsException(ur)) { JS_FreeValue(ctx, item); item = ur; } else poClearExc(ctx);
            }
            * = unsafe { JS_SetPropertyUint32(ctx, arr, idx.*, item) };
            idx.* += 1;
        }

        const cur_hold = JS_DupValue(ctx, cur);
        let fc = jsNull();
        let nsib = jsNull();
        if (poIsObj(cur_hold)) {
            fc = unsafe { JS_GetPropertyStr(ctx, cur_hold, "firstChild") };
            if (jsIsException(fc)) { poClearExc(ctx); fc = jsNull(); }
            if (poIsObj(cur_hold)) {
                nsib = unsafe { JS_GetPropertyStr(ctx, cur_hold, "nextSibling") };
                if (jsIsException(nsib)) { poClearExc(ctx); nsib = jsNull(); }
            }
        }
        JS_FreeValue(ctx, cur_hold);
        JS_FreeValue(ctx, cur);
        if (poIsObj(fc)) {
            if (poIsObj(nsib)) {
                stack.push(nsib) catch JS_FreeValue(ctx, nsib);
            } else {
                JS_FreeValue(ctx, nsib);
            }
            cur = fc;
        } else {
            JS_FreeValue(ctx, fc);
            if (poIsObj(nsib)) {
                cur = nsib;
            } else {
                JS_FreeValue(ctx, nsib);
                cur = jsNull();
                while (stack.items.len > 0) {
                    const popped = stack.pop().?;
                    if (poIsObj(popped)) {
                        cur = popped;
                        break;
                    }
                    JS_FreeValue(ctx, popped);
                }
            }
        }
    }
    JS_FreeValue(ctx, cur);
}

@c fn qjs_po_col_get_list(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const root = unsafe { func_data[0] };
    const arg1 = unsafe { func_data[1] };
    const arg2 = unsafe { func_data[2] };
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const arr = JS_NewArray(ctx);
    if (!poIsObj(root)) return arr;

    const alloc = std.heap.c_allocator;
    let idx: u32 = 0;
    const empty_toks: [0][]const u8 = [];
    if (magic == 0) {
        const q = poToSlice(ctx, alloc, arg1);
        const is_html_doc = poGetOwnerDocHtmlFlag(ctx, root);
        poWalkElementsUpgrade(ctx, g, root, arr, &idx, 0, q.asSlice(), "", false, empty_toks[0..], is_html_doc);
    } else if (magic == 1) {
        const has_ns = !jsIsNull(arg1) && !jsIsUndefined(arg1) && jsToBool(ctx, arg1);
        const ns = if (has_ns) poToSlice(ctx, alloc, arg1) else OwnedBytes.init(alloc);
        const ln = poToSlice(ctx, alloc, arg2);
        poWalkElementsUpgrade(ctx, g, root, arr, &idx, 1, ln.asSlice(), ns.asSlice(), has_ns, empty_toks[0..], false);
    } else {
        const cs = poToSlice(ctx, alloc, arg1);
        let toks = ManagedVec<[]const u8>.init(alloc);
        let it = std.mem.tokenizeAny(u8, cs.asSlice(), " \t\r\n\x0c");
        while (t := it.next()) {
            toks.push(t) catch {};
        }
        if (toks.items.len > 0) {
            const is_quirks = poGetOwnerDocQuirksFlag(ctx, root);
            poWalkElementsUpgrade(ctx, g, root, arr, &idx, 2, "", "", false, toks.items, is_quirks);
        }
    }
    return arr;
}

fn poWrapHtmlCollection(ctx: *JSContext, g: JSValue, get_list_fn: JSValue): JSValue {
    const mhc = unsafe { JS_GetPropertyStr(ctx, g, "makeHtmlCollection") };
    defer JS_FreeValue(ctx, mhc);
    if (JS_IsFunction(ctx, mhc)) {
        let args: [1]JSValue = [get_list_fn];
        const r = unsafe { JS_Call(ctx, mhc, g, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, get_list_fn);
        return r;
    }
    let dummy: [1]JSValue = [jsUndefined()];
    const r = unsafe { JS_Call(ctx, get_list_fn, g, 0, @ptrCast(&dummy[0])) };
    JS_FreeValue(ctx, get_list_fn);
    return r;
}

@c fn qjs_po_make_tag_collection(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const root = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const q = if (argc >= 2) unsafe { argv[1] } else jsNewString(ctx, "");
    let fdata: [3]JSValue = [root, q, jsUndefined()];
    const gfn = unsafe { JS_NewCFunctionData2(ctx, qjs_po_col_get_list, "getList", 0, 0, 3, @ptrCast(&fdata[0])) };
    if (argc < 2) JS_FreeValue(ctx, q);
    return poWrapHtmlCollection(ctx, g, gfn);
}

@c fn qjs_po_make_tag_ns_collection(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const root = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const ns = if (argc >= 2) unsafe { argv[1] } else jsNull();
    const ln = if (argc >= 3) unsafe { argv[2] } else jsNewString(ctx, "");
    let fdata: [3]JSValue = [root, ns, ln];
    const gfn = unsafe { JS_NewCFunctionData2(ctx, qjs_po_col_get_list, "getList", 0, 1, 3, @ptrCast(&fdata[0])) };
    if (argc < 3) JS_FreeValue(ctx, ln);
    return poWrapHtmlCollection(ctx, g, gfn);
}

@c fn qjs_po_make_class_collection(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const root = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const cls = if (argc >= 2) unsafe { argv[1] } else jsNewString(ctx, "");
    let fdata: [3]JSValue = [root, cls, jsUndefined()];
    const gfn = unsafe { JS_NewCFunctionData2(ctx, qjs_po_col_get_list, "getList", 0, 2, 3, @ptrCast(&fdata[0])) };
    if (argc < 2) JS_FreeValue(ctx, cls);
    return poWrapHtmlCollection(ctx, g, gfn);
}

// ============================================================================
// Proxy Tracking Wrapper & DevTools __capsurf_fmt_hook
// ============================================================================

@c fn qjs_po_wrapped_proxy(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = new_target; * = magic;
    const orig_proxy = unsafe { func_data[0] };
    const wm = unsafe { func_data[1] };
    const t = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const h = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    let args: [2]JSValue = [t, h];
    const p = unsafe { JS_CallConstructor(ctx, orig_proxy, 2, @ptrCast(&args[0])) };
    if (jsIsException(p)) return p;
    const set_fn = unsafe { JS_GetPropertyStr(ctx, wm, "set") };
    if (JS_IsFunction(ctx, set_fn)) {
        let sargs: [2]JSValue = [p, t];
        const sr = unsafe { JS_Call(ctx, set_fn, wm, 2, @ptrCast(&sargs[0])) };
        if (jsIsException(sr)) poClearExc(ctx) else JS_FreeValue(ctx, sr);
    }
    JS_FreeValue(ctx, set_fn);
    return p;
}

@c fn qjs_po_proxy_revocable(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const orig_proxy = unsafe { func_data[0] };
    const wm = unsafe { func_data[1] };
    const rev_fn = unsafe { JS_GetPropertyStr(ctx, orig_proxy, "revocable") };
    defer JS_FreeValue(ctx, rev_fn);
    const t = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const h = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    let args: [2]JSValue = [t, h];
    const res = unsafe { JS_Call(ctx, rev_fn, orig_proxy, 2, @ptrCast(&args[0])) };
    if (jsIsException(res)) return res;
    if (poIsObj(res)) {
        const p = unsafe { JS_GetPropertyStr(ctx, res, "proxy") };
        if (poIsObj(p)) {
            const set_fn = unsafe { JS_GetPropertyStr(ctx, wm, "set") };
            if (JS_IsFunction(ctx, set_fn)) {
                let sargs: [2]JSValue = [p, t];
                const sr = unsafe { JS_Call(ctx, set_fn, wm, 2, @ptrCast(&sargs[0])) };
                if (jsIsException(sr)) poClearExc(ctx) else JS_FreeValue(ctx, sr);
            }
            JS_FreeValue(ctx, set_fn);
        }
        JS_FreeValue(ctx, p);
    }
    return res;
}

@c fn qjs_po_fmt_hook(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return if (argc >= 1) JS_DupValue(ctx, unsafe { argv[0] }) else jsUndefined();
    const obj = unsafe { argv[0] };
    const val = unsafe { argv[1] };
    if (!poIsObj(obj)) return JS_DupValue(ctx, obj);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const pt = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_proxy_targets") };
    if (poIsObj(pt)) {
        const has_fn = unsafe { JS_GetPropertyStr(ctx, pt, "has") };
        let is_proxy = false;
        if (JS_IsFunction(ctx, has_fn)) {
            let hargs: [1]JSValue = [val];
            const hr = unsafe { JS_Call(ctx, has_fn, pt, 1, @ptrCast(&hargs[0])) };
            if (!jsIsException(hr)) is_proxy = jsToBool(ctx, hr) else poClearExc(ctx);
            JS_FreeValue(ctx, hr);
        }
        JS_FreeValue(ctx, has_fn);
        if (is_proxy) {
            * = unsafe { JS_SetPropertyStr(ctx, obj, "subtype", jsNewString(ctx, "proxy")) };
            * = unsafe { JS_SetPropertyStr(ctx, obj, "className", jsNewString(ctx, "Proxy")) };
            const get_fn = unsafe { JS_GetPropertyStr(ctx, pt, "get") };
            let tgt = jsUndefined();
            if (JS_IsFunction(ctx, get_fn)) {
                let gargs: [1]JSValue = [val];
                tgt = unsafe { JS_Call(ctx, get_fn, pt, 1, @ptrCast(&gargs[0])) };
                if (jsIsException(tgt)) { poClearExc(ctx); tgt = jsUndefined(); }
            }
            JS_FreeValue(ctx, get_fn);
            const alloc = std.heap.c_allocator;
            let tname = OwnedBytes.fromSlice(alloc, "Object") catch OwnedBytes.init(alloc);
            if (poIsObj(tgt)) {
                const ctor = unsafe { JS_GetPropertyStr(ctx, tgt, "constructor") };
                if (JS_IsFunction(ctx, ctor) || poIsObj(ctor)) {
                    const nm = unsafe { JS_GetPropertyStr(ctx, ctor, "name") };
                    if (!jsIsUndefined(nm) && !jsIsNull(nm) && jsToBool(ctx, nm)) {
                        tname.deinit();
                        tname = poToSlice(ctx, alloc, nm);
                    }
                    JS_FreeValue(ctx, nm);
                }
                JS_FreeValue(ctx, ctor);
            }
            JS_FreeValue(ctx, tgt);
            let desc_ob = OwnedBytes.init(alloc);
            desc_ob.appendFmt("Proxy({s})", .{tname.asSlice()}) catch {};
            const desc = if (desc_ob.len > 0) desc_ob.asSlice() else "Proxy(Object)";
            * = unsafe { JS_SetPropertyStr(ctx, obj, "description", jsNewString(ctx, desc)) };
            const refl = unsafe { JS_GetPropertyStr(ctx, g, "Reflect") };
            const del_p = unsafe { JS_GetPropertyStr(ctx, refl, "deleteProperty") };
            if (JS_IsFunction(ctx, del_p)) {
                let dargs: [2]JSValue = [obj, jsNewString(ctx, "preview")];
                const dr = unsafe { JS_Call(ctx, del_p, refl, 2, @ptrCast(&dargs[0])) };
                if (jsIsException(dr)) poClearExc(ctx) else JS_FreeValue(ctx, dr);
                JS_FreeValue(ctx, dargs[1]);
            }
            JS_FreeValue(ctx, del_p);
            JS_FreeValue(ctx, refl);
            JS_FreeValue(ctx, pt);
            return JS_DupValue(ctx, obj);
        }
    }
    JS_FreeValue(ctx, pt);

    const alloc = std.heap.c_allocator;
    const sub_v = unsafe { JS_GetPropertyStr(ctx, obj, "subtype") };
    const sub_ob = if (jsIsUndefined(sub_v) || jsIsNull(sub_v)) OwnedBytes.init(alloc) else poToSlice(ctx, alloc, sub_v);
    const sub_s = sub_ob.asSlice();
    JS_FreeValue(ctx, sub_v);

    if (std.mem.eql(u8, sub_s, "array") && JS_IsArray(val)) {
        const lv = unsafe { JS_GetPropertyStr(ctx, val, "length") };
        let alen: i32 = 0;
        * = JS_ToInt32(ctx, &alen, lv);
        JS_FreeValue(ctx, lv);
        let adesc_ob = OwnedBytes.init(alloc);
        adesc_ob.appendFmt("Array({d})", .{alen}) catch {};
        const adesc = if (adesc_ob.len > 0) adesc_ob.asSlice() else "Array(0)";
        * = unsafe { JS_SetPropertyStr(ctx, obj, "description", jsNewString(ctx, adesc)) };
        if (alen == 0) return JS_DupValue(ctx, obj);
    }

    if (sub_s.len == 0 || std.mem.eql(u8, sub_s, "array")) {
        const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
        const keys_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "keys") };
        if (JS_IsFunction(ctx, keys_fn)) {
            let kargs: [1]JSValue = [val];
            const keys = unsafe { JS_Call(ctx, keys_fn, obj_ctor, 1, @ptrCast(&kargs[0])) };
            if (!jsIsException(keys) && poIsObj(keys)) {
                const klv = unsafe { JS_GetPropertyStr(ctx, keys, "length") };
                let klen: i32 = 0;
                * = JS_ToInt32(ctx, &klen, klv);
                JS_FreeValue(ctx, klv);
                const props = JS_NewArray(ctx);
                const limit: u32 = @as(u32, @intCast(if (klen > 5) 5 else if (klen > 0) klen else 0));
                let pi: u32 = 0;
                while (pi < limit) : (pi += 1) {
                    const pk = JS_GetPropertyUint32(ctx, keys, pi);
                    const pks = poToSlice(ctx, alloc, pk);
                    let pkz = OwnedBytes.fromSlice(alloc, pks.asSlice()) catch { JS_FreeValue(ctx, pk); continue; };
                    pkz.appendByte(0) catch { JS_FreeValue(ctx, pk); continue; };
                    const pv = unsafe { JS_GetPropertyStr(ctx, val, @as([*:0]const u8, @ptrCast(pkz.asSlice().ptr))) };
                    const item = JS_NewObject(ctx);
                    * = unsafe { JS_SetPropertyStr(ctx, item, "name", pk) };
                    if (jsIsNull(pv)) {
                        * = unsafe { JS_SetPropertyStr(ctx, item, "type", jsNewString(ctx, "object")) };
                        * = unsafe { JS_SetPropertyStr(ctx, item, "subtype", jsNewString(ctx, "null")) };
                        * = unsafe { JS_SetPropertyStr(ctx, item, "value", jsNewString(ctx, "null")) };
                    } else if (jsIsUndefined(pv)) {
                        * = unsafe { JS_SetPropertyStr(ctx, item, "type", jsNewString(ctx, "undefined")) };
                        * = unsafe { JS_SetPropertyStr(ctx, item, "value", jsNewString(ctx, "undefined")) };
                    } else if (pv.tag == 1) {
                        * = unsafe { JS_SetPropertyStr(ctx, item, "type", jsNewString(ctx, "boolean")) };
                        * = unsafe { JS_SetPropertyStr(ctx, item, "value", jsNewString(ctx, if (jsToBool(ctx, pv)) "true" else "false")) };
                    } else if (pv.tag == 0 || pv.tag == 7) {
                        * = unsafe { JS_SetPropertyStr(ctx, item, "type", jsNewString(ctx, "number")) };
                        const nvs = poToSlice(ctx, alloc, pv);
                        * = unsafe { JS_SetPropertyStr(ctx, item, "value", jsNewString(ctx, nvs.asSlice())) };
                    } else if (pv.tag == JS_TAG_STRING) {
                        * = unsafe { JS_SetPropertyStr(ctx, item, "type", jsNewString(ctx, "string")) };
                        const svs = poToSlice(ctx, alloc, pv);
                        * = unsafe { JS_SetPropertyStr(ctx, item, "value", jsNewString(ctx, svs.asSlice())) };
                    } else if (JS_IsFunction(ctx, pv)) {
                        * = unsafe { JS_SetPropertyStr(ctx, item, "type", jsNewString(ctx, "function")) };
                        * = unsafe { JS_SetPropertyStr(ctx, item, "value", jsNewString(ctx, "\u{0192}")) };
                    } else {
                        * = unsafe { JS_SetPropertyStr(ctx, item, "type", jsNewString(ctx, "object")) };
                        * = unsafe { JS_SetPropertyStr(ctx, item, "value", jsNewString(ctx, "Object")) };
                    }
                    JS_FreeValue(ctx, pv);
                    * = unsafe { JS_SetPropertyUint32(ctx, props, pi, item) };
                }
                const prev = JS_NewObject(ctx);
                * = unsafe { JS_SetPropertyStr(ctx, prev, "type", jsNewString(ctx, "object")) };
                const dsc = unsafe { JS_GetPropertyStr(ctx, obj, "description") };
                * = unsafe { JS_SetPropertyStr(ctx, prev, "description", dsc) };
                * = unsafe { JS_SetPropertyStr(ctx, prev, "overflow", jsBool(klen > 5)) };
                * = unsafe { JS_SetPropertyStr(ctx, prev, "properties", props) };
                if (std.mem.eql(u8, sub_s, "array")) {
                    * = unsafe { JS_SetPropertyStr(ctx, prev, "subtype", jsNewString(ctx, "array")) };
                }
                * = unsafe { JS_SetPropertyStr(ctx, obj, "preview", prev) };
                JS_FreeValue(ctx, keys);
            } else {
                if (jsIsException(keys)) poClearExc(ctx);
                JS_FreeValue(ctx, keys);
            }
        }
        JS_FreeValue(ctx, keys_fn);
        JS_FreeValue(ctx, obj_ctor);
    }
    return JS_DupValue(ctx, obj);
}

@c fn qjs_po_install_proxy_fmt_hook(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const orig_proxy = unsafe { JS_GetPropertyStr(ctx, g, "Proxy") };
    if (JS_IsFunction(ctx, orig_proxy)) {
        const wm_ctor = unsafe { JS_GetPropertyStr(ctx, g, "WeakMap") };
        let dummy: [1]JSValue = [jsUndefined()];
        const wm = unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) };
        JS_FreeValue(ctx, wm_ctor);
        let fd: [2]JSValue = [orig_proxy, wm];
        const wp = unsafe { JS_NewCFunctionData2(ctx, qjs_po_wrapped_proxy, "Proxy", 2, 0, 2, @ptrCast(&fd[0])) };
        * = unsafe { JS_SetConstructorBit(ctx, wp, true) };
        const rev = unsafe { JS_NewCFunctionData2(ctx, qjs_po_proxy_revocable, "revocable", 2, 0, 2, @ptrCast(&fd[0])) };
        * = unsafe { JS_SetPropertyStr(ctx, wp, "revocable", rev) };
        * = unsafe { JS_SetPropertyStr(ctx, g, "Proxy", wp) };
        * = unsafe { JS_SetPropertyStr(ctx, g, "__capsurf_proxy_targets", wm) };
    }
    JS_FreeValue(ctx, orig_proxy);
    webidlDefineMethod(ctx, g, "__capsurf_fmt_hook", qjs_po_fmt_hook, 2);
    return jsUndefined();
}

// ============================================================================
// String & Error Normalization Utilities (from util/strings.js)
// ============================================================================

@c fn qjs_po_escape_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.c_allocator;
    const s = if (argc >= 1) poToSlice(ctx, alloc, unsafe { argv[0] }) else (OwnedBytes.fromSlice(alloc, "undefined") catch OwnedBytes.init(alloc));
    let out = OwnedBytes.init(alloc);
    for (c of s.asSlice()) {
        if (c == '&') * = out.appendSlice("&amp;") catch {}
        else if (c == '<') * = out.appendSlice("&lt;") catch {}
        else if (c == '>') * = out.appendSlice("&gt;") catch {}
        else if (c == '"') * = out.appendSlice("&quot;") catch {}
        else if (c == '\'') * = out.appendSlice("&#39;") catch {}
        else * = out.appendByte(c) catch {};
    }
    return jsNewString(ctx, out.asSlice());
}

@c fn qjs_po_unescape_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.c_allocator;
    const s_ob = if (argc >= 1) poToSlice(ctx, alloc, unsafe { argv[0] }) else (OwnedBytes.fromSlice(alloc, "undefined") catch OwnedBytes.init(alloc));
    const s = s_ob.asSlice();
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        if (i + 6 <= s.len && std.mem.eql(u8, s[i .. i + 6], "&quot;")) { * = out.appendByte('"') catch {}; i += 6; }
        else if (i + 5 <= s.len && std.mem.eql(u8, s[i .. i + 5], "&#39;")) { * = out.appendByte('\'') catch {}; i += 5; }
        else if (i + 4 <= s.len && std.mem.eql(u8, s[i .. i + 4], "&lt;")) { * = out.appendByte('<') catch {}; i += 4; }
        else if (i + 4 <= s.len && std.mem.eql(u8, s[i .. i + 4], "&gt;")) { * = out.appendByte('>') catch {}; i += 4; }
        else if (i + 5 <= s.len && std.mem.eql(u8, s[i .. i + 5], "&amp;")) { * = out.appendByte('&') catch {}; i += 5; }
        else { * = out.appendByte(s[i]) catch {}; i += 1; }
    }
    return jsNewString(ctx, out.asSlice());
}

@c fn qjs_po_norm_attr_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.c_allocator;
    const s = if (argc >= 1) poToSlice(ctx, alloc, unsafe { argv[0] }) else (OwnedBytes.fromSlice(alloc, "undefined") catch OwnedBytes.init(alloc));
    const tr = std.mem.trim(u8, s.asSlice(), " \t\r\n\x0c");
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < tr.len) : (i += 1) out.appendByte(std.ascii.toLower(tr[i])) catch return jsNewString(ctx, "");
    return jsNewString(ctx, out.asSlice());
}

fn poNormErrMsgAlloc(alloc: std.mem.Allocator, s: []const u8): OwnedBytes {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        const is_read_lo = i + 22 <= s.len && std.mem.eql(u8, s[i .. i + 22], "cannot read property '");
        const is_read_hi = i + 22 <= s.len && std.mem.eql(u8, s[i .. i + 22], "Cannot read property '");
        const is_set_lo = i + 21 <= s.len && std.mem.eql(u8, s[i .. i + 21], "cannot set property '");
        const is_set_hi = i + 21 <= s.len && std.mem.eql(u8, s[i .. i + 21], "Cannot set property '");
        if (is_read_lo || is_read_hi || is_set_lo || is_set_hi) {
            const prefix_len: usize = if (is_read_lo || is_read_hi) 22 else 21;
            const p_start = i + prefix_len;
            if (q_idx := std.mem.indexOfScalarPos(u8, s, p_start, '\'')) {
                const after_q = s[q_idx + 1 ..];
                let tgt_len: usize = 0;
                let tgt_str: []const u8 = "";
                if (std.mem.startsWith(u8, after_q, " of null")) {
                    tgt_len = 8;
                    tgt_str = "null";
                } else if (std.mem.startsWith(u8, after_q, " of undefined")) {
                    tgt_len = 13;
                    tgt_str = "undefined";
                }
                if (tgt_len > 0) {
                    const prop_name = s[p_start..q_idx];
                    if (is_read_lo) * = out.appendSlice("cannot read properties of ") catch {}
                    else if (is_read_hi) * = out.appendSlice("Cannot read properties of ") catch {}
                    else if (is_set_lo) * = out.appendSlice("cannot set properties of ") catch {}
                    else * = out.appendSlice("Cannot set properties of ") catch {};
                    * = out.appendSlice(tgt_str) catch {};
                    * = out.appendSlice(if (is_read_lo || is_read_hi) " (reading '" else " (setting '") catch {};
                    * = out.appendSlice(prop_name) catch {};
                    * = out.appendSlice("')") catch {};
                    i = q_idx + 1 + tgt_len;
                    continue;
                }
            }
        }
        * = out.appendByte(s[i]) catch {};
        i += 1;
    }
    return out;
}

@c fn qjs_po_norm_err_msg(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const v = unsafe { argv[0] };
    if (v.tag != JS_TAG_STRING) return JS_DupValue(ctx, v);
    const alloc = std.heap.c_allocator;
    const s = poToSlice(ctx, alloc, v);
    const out = poNormErrMsgAlloc(alloc, s.asSlice());
    return jsNewString(ctx, out.asSlice());
}

@c fn qjs_po_err_tostr_wrap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc; * = argv; * = magic;
    const orig_fn = unsafe { func_data[0] };
    const alloc = std.heap.c_allocator;
    if (poIsObj(this_val)) {
        const mv = unsafe { JS_GetPropertyStr(ctx, this_val, "message") };
        if (mv.tag == JS_TAG_STRING) {
            const ms = poToSlice(ctx, alloc, mv);
            const nm = poNormErrMsgAlloc(alloc, ms.asSlice());
            * = unsafe { JS_SetPropertyStr(ctx, this_val, "message", jsNewString(ctx, nm.asSlice())) };
        }
        JS_FreeValue(ctx, mv);
    }
    let res = jsUndefined();
    if (JS_IsFunction(ctx, orig_fn)) {
        let dummy: [1]JSValue = [jsUndefined()];
        res = unsafe { JS_Call(ctx, orig_fn, this_val, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(res)) return res;
    } else {
        const nv = unsafe { JS_GetPropertyStr(ctx, this_val, "name") };
        const mv = unsafe { JS_GetPropertyStr(ctx, this_val, "message") };
        const ns = poToSlice(ctx, alloc, nv);
        const ms = poToSlice(ctx, alloc, mv);
        JS_FreeValue(ctx, nv);
        JS_FreeValue(ctx, mv);
        let comb = OwnedBytes.init(alloc);
        comb.appendFmt("{s}: {s}", .{ ns.asSlice(), ms.asSlice() }) catch {};
        res = jsNewString(ctx, comb.asSlice());
    }
    if (res.tag == JS_TAG_STRING) {
        const rs = poToSlice(ctx, alloc, res);
        const nr = poNormErrMsgAlloc(alloc, rs.asSlice());
        JS_FreeValue(ctx, res);
        res = jsNewString(ctx, nr.asSlice());
    }
    return res;
}

@c fn qjs_po_install_error_tostr(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const names: [7][*:0]const u8 = [
        @as([*:0]const u8, "Error"),
        @as([*:0]const u8, "TypeError"),
        @as([*:0]const u8, "RangeError"),
        @as([*:0]const u8, "SyntaxError"),
        @as([*:0]const u8, "ReferenceError"),
        @as([*:0]const u8, "URIError"),
        @as([*:0]const u8, "EvalError"),
    ];
    for (n of names) {
        const ctor = unsafe { JS_GetPropertyStr(ctx, g, n) };
        if (JS_IsFunction(ctx, ctor) || poIsObj(ctor)) {
            const proto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
            if (poIsObj(proto)) {
                const orig = unsafe { JS_GetPropertyStr(ctx, proto, "toString") };
                let fd: [1]JSValue = [orig];
                const wrap = unsafe { JS_NewCFunctionData2(ctx, qjs_po_err_tostr_wrap, "toString", 0, 0, 1, @ptrCast(&fd[0])) };
                * = unsafe { JS_SetPropertyStr(ctx, proto, "toString", wrap) };
                JS_FreeValue(ctx, orig);
            }
            JS_FreeValue(ctx, proto);
        }
        JS_FreeValue(ctx, ctor);
    }
    return jsUndefined();
}

// ============================================================================
// Collection Caches (getSelectOptionsCollection, getElementChildren, getElementChildrenCollection)
// ============================================================================

fn poGetOrCreateWm(ctx: *JSContext, g: JSValue, prop: [*:0]const u8): JSValue {
    const cur = unsafe { JS_GetPropertyStr(ctx, g, prop) };
    if (poIsObj(cur)) return cur;
    JS_FreeValue(ctx, cur);
    const wm_ctor = unsafe { JS_GetPropertyStr(ctx, g, "WeakMap") };
    defer JS_FreeValue(ctx, wm_ctor);
    let dummy: [1]JSValue = [jsUndefined()];
    const wm = unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) };
    unsafe { * = JS_DefinePropertyValueStr(ctx, g, prop, JS_DupValue(ctx, wm), 0); }
    return wm;
}

@c fn qjs_po_get_select_options_coll(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1 || !poIsObj(unsafe { argv[0] })) return jsNull();
    const sel = unsafe { argv[0] };
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const wm = poGetOrCreateWm(ctx, g, "__capsurf_selectOptionsCache");
    defer JS_FreeValue(ctx, wm);
    const get_fn = unsafe { JS_GetPropertyStr(ctx, wm, "get") };
    let gargs: [1]JSValue = [sel];
    const cached = unsafe { JS_Call(ctx, get_fn, wm, 1, @ptrCast(&gargs[0])) };
    JS_FreeValue(ctx, get_fn);
    if (!jsIsUndefined(cached) && !jsIsNull(cached) && jsToBool(ctx, cached)) return cached;
    JS_FreeValue(ctx, cached);

    const make_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_makeHtmlOptionsCollection") };
    defer JS_FreeValue(ctx, make_fn);
    if (!JS_IsFunction(ctx, make_fn)) return jsNull();
    let margs: [1]JSValue = [sel];
    const coll = unsafe { JS_Call(ctx, make_fn, g, 1, @ptrCast(&margs[0])) };
    if (!jsIsException(coll)) {
        const set_fn = unsafe { JS_GetPropertyStr(ctx, wm, "set") };
        let sargs: [2]JSValue = [sel, coll];
        const sr = unsafe { JS_Call(ctx, set_fn, wm, 2, @ptrCast(&sargs[0])) };
        JS_FreeValue(ctx, sr);
        JS_FreeValue(ctx, set_fn);
    }
    return coll;
}

@c fn qjs_po_get_element_children(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const kids = JS_NewArray(ctx);
    if (argc < 1 || !poIsObj(unsafe { argv[0] })) return kids;
    const parent = unsafe { argv[0] };
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const up_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_upgradeElement") };
    defer JS_FreeValue(ctx, up_fn);

    const nt_v = unsafe { JS_GetPropertyStr(ctx, parent, "nodeType") };
    let nt: i32 = 0;
    * = JS_ToInt32(ctx, &nt, nt_v);
    JS_FreeValue(ctx, nt_v);

    if (nt == 9) {
        const de = unsafe { JS_GetPropertyStr(ctx, parent, "documentElement") };
        if (poIsObj(de)) {
            const dnt_v = unsafe { JS_GetPropertyStr(ctx, de, "nodeType") };
            let dnt: i32 = 0;
            * = JS_ToInt32(ctx, &dnt, dnt_v);
            JS_FreeValue(ctx, dnt_v);
            if (dnt == 1) {
                if (JS_IsFunction(ctx, up_fn)) {
                    let uargs: [1]JSValue = [de];
                    const ur = unsafe { JS_Call(ctx, up_fn, g, 1, @ptrCast(&uargs[0])) };
                    if (jsIsException(ur)) poClearExc(ctx) else JS_FreeValue(ctx, ur);
                }
                * = unsafe { JS_SetPropertyUint32(ctx, kids, 0, JS_DupValue(ctx, de)) };
            }
        }
        JS_FreeValue(ctx, de);
        return kids;
    }

    let out_idx: u32 = 0;
    const fc = unsafe { JS_GetPropertyStr(ctx, parent, "firstChild") };
    if (!jsIsUndefined(fc)) {
        let child = fc;
        while (poIsObj(child)) {
            const cnt_v = unsafe { JS_GetPropertyStr(ctx, child, "nodeType") };
            let cnt: i32 = 0;
            * = JS_ToInt32(ctx, &cnt, cnt_v);
            JS_FreeValue(ctx, cnt_v);
            if (cnt == 1) {
                if (JS_IsFunction(ctx, up_fn)) {
                    let uargs: [1]JSValue = [child];
                    const ur = unsafe { JS_Call(ctx, up_fn, g, 1, @ptrCast(&uargs[0])) };
                    if (jsIsException(ur)) poClearExc(ctx) else JS_FreeValue(ctx, ur);
                }
                * = unsafe { JS_SetPropertyUint32(ctx, kids, out_idx, JS_DupValue(ctx, child)) };
                out_idx += 1;
            }
            const nxt = unsafe { JS_GetPropertyStr(ctx, child, "nextSibling") };
            JS_FreeValue(ctx, child);
            child = nxt;
        }
        JS_FreeValue(ctx, child);
        return kids;
    }
    JS_FreeValue(ctx, fc);

    const ch_arr = unsafe { JS_GetPropertyStr(ctx, parent, "_children") };
    if (poIsObj(ch_arr)) {
        const lv = unsafe { JS_GetPropertyStr(ctx, ch_arr, "length") };
        let clen: i32 = 0;
        * = JS_ToInt32(ctx, &clen, lv);
        JS_FreeValue(ctx, lv);
        let i: u32 = 0;
        while (i < @as(u32, @intCast(if (clen > 0) clen else 0))) : (i += 1) {
            const c = JS_GetPropertyUint32(ctx, ch_arr, i);
            if (poIsObj(c)) {
                const cnt_v = unsafe { JS_GetPropertyStr(ctx, c, "nodeType") };
                let cnt: i32 = 0;
                * = JS_ToInt32(ctx, &cnt, cnt_v);
                JS_FreeValue(ctx, cnt_v);
                if (cnt == 1) {
                    if (JS_IsFunction(ctx, up_fn)) {
                        let uargs: [1]JSValue = [c];
                        const ur = unsafe { JS_Call(ctx, up_fn, g, 1, @ptrCast(&uargs[0])) };
                        if (jsIsException(ur)) poClearExc(ctx) else JS_FreeValue(ctx, ur);
                    }
                    * = unsafe { JS_SetPropertyUint32(ctx, kids, out_idx, JS_DupValue(ctx, c)) };
                    out_idx += 1;
                }
            }
            JS_FreeValue(ctx, c);
        }
    }
    JS_FreeValue(ctx, ch_arr);
    return kids;
}

@c fn qjs_po_el_children_getter(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    let args: [1]JSValue = [unsafe { func_data[0] }];
    return qjs_po_get_element_children(ctx, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
}

@c fn qjs_po_get_element_children_coll(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1 || !poIsObj(unsafe { argv[0] })) return jsNull();
    const el = unsafe { argv[0] };
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const wm = poGetOrCreateWm(ctx, g, "__capsurf_elementChildrenCache");
    defer JS_FreeValue(ctx, wm);
    const get_fn = unsafe { JS_GetPropertyStr(ctx, wm, "get") };
    let gargs: [1]JSValue = [el];
    const cached = unsafe { JS_Call(ctx, get_fn, wm, 1, @ptrCast(&gargs[0])) };
    JS_FreeValue(ctx, get_fn);
    if (!jsIsUndefined(cached) && !jsIsNull(cached) && jsToBool(ctx, cached)) return cached;
    JS_FreeValue(ctx, cached);

    const make_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_makeHtmlCollection") };
    defer JS_FreeValue(ctx, make_fn);
    if (!JS_IsFunction(ctx, make_fn)) return jsNull();
    let fdata: [1]JSValue = [el];
    const gfn = unsafe { JS_NewCFunctionData2(ctx, qjs_po_el_children_getter, "getChildren", 0, 0, 1, @ptrCast(&fdata[0])) };
    let margs: [1]JSValue = [gfn];
    const coll = unsafe { JS_Call(ctx, make_fn, g, 1, @ptrCast(&margs[0])) };
    JS_FreeValue(ctx, gfn);
    if (!jsIsException(coll)) {
        const set_fn = unsafe { JS_GetPropertyStr(ctx, wm, "set") };
        let sargs: [2]JSValue = [el, coll];
        const sr = unsafe { JS_Call(ctx, set_fn, wm, 2, @ptrCast(&sargs[0])) };
        JS_FreeValue(ctx, sr);
        JS_FreeValue(ctx, set_fn);
    }
    return coll;
}

// ============================================================================
// XML Name Validation & DocumentFragment Selectors (util/validation.js + selector.js)
// ============================================================================

fn poIsXmlNameStartCp(cp: u21): bool {
    return (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') || cp == '_' || cp == ':' ||
        (cp >= 0xC0 && cp <= 0xD6) || (cp >= 0xD8 && cp <= 0xF6) || (cp >= 0xF8 && cp <= 0x2FF) ||
        (cp >= 0x370 && cp <= 0x1FFF) ||
        cp == 0x200C || cp == 0x200D || (cp >= 0x2070 && cp <= 0x218F) ||
        (cp >= 0x2C00 && cp <= 0x2FEF) || (cp >= 0x3001 && cp <= 0xD7FF) ||
        (cp >= 0xF900 && cp <= 0xFDCF) || (cp >= 0xFDF0 && cp <= 0xFFFD);
}

fn poIsXmlNameCharCp(cp: u21): bool {
    return poIsXmlNameStartCp(cp) || (cp >= '0' && cp <= '9') || cp == '.' || cp == '-' || cp == 0xB7;
}

fn poCheckXmlName(s: []const u8): bool {
    if (s.len == 0) return false;
    let view = std.unicode.Utf8View.init(s) catch return false;
    let it = view.iterator();
    const first = it.nextCodepoint() orelse return false;
    if (!poIsXmlNameStartCp(first)) return false;
    while (cp := it.nextCodepoint()) {
        if (!poIsXmlNameCharCp(cp)) return false;
    }
    return true;
}

fn poIsValidElementLocalName(s: []const u8): bool {
    if (s.len == 0) return false;
    let view = std.unicode.Utf8View.init(s) catch return false;
    let it = view.iterator();
    const first = it.nextCodepoint() orelse return false;
    const first_ok = (first >= 'a' && first <= 'z') || (first >= 'A' && first <= 'Z') || first == '_' || first == ':' || first >= 0x80;
    if (!first_ok) return false;
    while (cp := it.nextCodepoint()) {
        if (cp == 0 || cp == '\t' || cp == '\n' || cp == 0x0C || cp == '\r' || cp == ' ' || cp == '/' || cp == '>') return false;
    }
    return true;
}

@c fn qjs_po_is_xml_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1 || unsafe { argv[0].tag != JS_TAG_STRING }) return jsBool(false);
    const alloc = std.heap.c_allocator;
    const s = poToSlice(ctx, alloc, unsafe { argv[0] });
    return jsBool(poCheckXmlName(s.asSlice()));
}

fn poThrowErrorMsg(ctx: *JSContext, msg: []const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const err_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Error") };
    defer JS_FreeValue(ctx, err_ctor);
    let args: [1]JSValue = [jsNewString(ctx, msg)];
    const err_obj = unsafe { JS_CallConstructor(ctx, err_ctor, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, args[0]);
    return unsafe { JS_Throw(ctx, err_obj) };
}

@c fn qjs_po_validate_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.c_allocator;
    const s = if (argc >= 1) poToSlice(ctx, alloc, unsafe { argv[0] }) else (OwnedBytes.fromSlice(alloc, "undefined") catch OwnedBytes.init(alloc));
    if (argc < 1 || unsafe { argv[0].tag != JS_TAG_STRING } || !poCheckXmlName(s.asSlice())) {
        let msg_ob = OwnedBytes.init(alloc);
        msg_ob.appendFmt("InvalidCharacterError: '{s}' is not a valid XML name.", .{s.asSlice()}) catch {};
        const msg = if (msg_ob.len > 0) msg_ob.asSlice() else "InvalidCharacterError";
        return poThrowErrorMsg(ctx, msg);
    }
    return jsUndefined();
}

@c fn qjs_po_validate_attr_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1 || unsafe { argv[0].tag != JS_TAG_STRING }) {
        return poThrowErrorMsg(ctx, "InvalidCharacterError: Empty attribute name.");
    }
    const alloc = std.heap.c_allocator;
    const s = poToSlice(ctx, alloc, unsafe { argv[0] });
    if (s.len == 0) return poThrowErrorMsg(ctx, "InvalidCharacterError: Empty attribute name.");
    if (!poCheckXmlName(s.asSlice())) {
        let msg_ob = OwnedBytes.init(alloc);
        msg_ob.appendFmt("InvalidCharacterError: '{s}' is not a valid attribute name.", .{s.asSlice()}) catch {};
        const msg = if (msg_ob.len > 0) msg_ob.asSlice() else "InvalidCharacterError";
        return poThrowErrorMsg(ctx, msg);
    }
    return jsUndefined();
}

fn poFindByIdInSubtree(ctx: *JSContext, node: JSValue, target_id: []const u8): JSValue {
    if (!poIsObj(node)) return jsNull();
    let c = unsafe { JS_GetPropertyStr(ctx, node, "firstChild") };
    const alloc = std.heap.c_allocator;
    while (poIsObj(c)) {
        const nt_v = unsafe { JS_GetPropertyStr(ctx, c, "nodeType") };
        let nt: i32 = 0;
        * = JS_ToInt32(ctx, &nt, nt_v);
        JS_FreeValue(ctx, nt_v);
        if (nt == 1) {
            let id_v = unsafe { JS_GetPropertyStr(ctx, c, "id") };
            let is_match = false;
            if (id_v.tag == JS_TAG_STRING) {
                const ids = poToSlice(ctx, alloc, id_v);
                is_match = std.mem.eql(u8, ids.asSlice(), target_id);
            }
            JS_FreeValue(ctx, id_v);
            if (!is_match) {
                const ga = unsafe { JS_GetPropertyStr(ctx, c, "getAttribute") };
                if (JS_IsFunction(ctx, ga)) {
                    let gargs: [1]JSValue = [jsNewString(ctx, "id")];
                    const av = unsafe { JS_Call(ctx, ga, c, 1, @ptrCast(&gargs[0])) };
                    JS_FreeValue(ctx, gargs[0]);
                    if (!jsIsException(av) && av.tag == JS_TAG_STRING) {
                        const avs = poToSlice(ctx, alloc, av);
                        is_match = std.mem.eql(u8, avs.asSlice(), target_id);
                    } else if (jsIsException(av)) poClearExc(ctx);
                    JS_FreeValue(ctx, av);
                }
                JS_FreeValue(ctx, ga);
            }
            if (is_match) return c;
        }
        const sub = poFindByIdInSubtree(ctx, c, target_id);
        if (poIsObj(sub)) {
            JS_FreeValue(ctx, c);
            return sub;
        }
        JS_FreeValue(ctx, sub);
        const nxt = unsafe { JS_GetPropertyStr(ctx, c, "nextSibling") };
        JS_FreeValue(ctx, c);
        c = nxt;
    }
    JS_FreeValue(ctx, c);
    return jsNull();
}

@c fn qjs_po_df_get_element_by_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    const tid = if (argc >= 1) poToSlice(ctx, alloc, unsafe { argv[0] }) else (OwnedBytes.fromSlice(alloc, "undefined") catch OwnedBytes.init(alloc));
    if (tid.len == 0) return jsNull();
    const found = poFindByIdInSubtree(ctx, this_val, tid.asSlice());
    if (!poIsObj(found)) return found;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const up_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_upgradeElement") };
    defer JS_FreeValue(ctx, up_fn);
    if (JS_IsFunction(ctx, up_fn)) {
        let uargs: [1]JSValue = [found];
        const ur = unsafe { JS_Call(ctx, up_fn, g, 1, @ptrCast(&uargs[0])) };
        if (!jsIsException(ur)) { JS_FreeValue(ctx, found); return ur; }
        poClearExc(ctx);
    }
    return found;
}

@c fn qjs_po_df_query_selector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const sel_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_matchesElementSelector") };
    const fis = unsafe { JS_GetPropertyStr(ctx, g, "findInSubtree") };
    * = fis;
    // Delegate via __capsurf_querySelector on DocumentFragment if available, else fallback JS walk
    const qsa_native = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_native_querySelector") };
    * = sel_fn;
    if (JS_IsFunction(ctx, qsa_native) && argc >= 1) {
        let args: [1]JSValue = [unsafe { argv[0] }];
        const r = unsafe { JS_Call(ctx, qsa_native, this_val, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, qsa_native);
        JS_FreeValue(ctx, sel_fn);
        JS_FreeValue(ctx, fis);
        if (!jsIsException(r)) return r;
        poClearExc(ctx);
        return jsNull();
    }
    JS_FreeValue(ctx, qsa_native);
    JS_FreeValue(ctx, sel_fn);
    JS_FreeValue(ctx, fis);
    return jsNull();
}

@c fn qjs_po_df_query_selector_all(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const qsa_native = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_native_querySelectorAll") };
    if (JS_IsFunction(ctx, qsa_native) && argc >= 1) {
        let args: [1]JSValue = [unsafe { argv[0] }];
        const r = unsafe { JS_Call(ctx, qsa_native, this_val, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, qsa_native);
        if (!jsIsException(r)) return r;
        poClearExc(ctx);
    } else {
        JS_FreeValue(ctx, qsa_native);
    }
    return JS_NewArray(ctx);
}

@c fn qjs_po_install_docfrag_selectors(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const df_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DocumentFragment") };
    defer JS_FreeValue(ctx, df_ctor);
    const df_proto = unsafe { JS_GetPropertyStr(ctx, df_ctor, "prototype") };
    defer JS_FreeValue(ctx, df_proto);
    if (poIsObj(df_proto)) {
        webidlDefineMethod(ctx, df_proto, "getElementById", qjs_po_df_get_element_by_id, 1);
    }
    return jsUndefined();
}
