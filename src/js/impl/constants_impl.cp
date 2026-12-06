// src/js/impl/constants_impl.cp
// Native CP implementation for DOM/NodeFilter/Namespace constants,
// Function.prototype.toString native masquerading, __CAP_RENDER_CONFIG,
// DOMException toStringTag, internals stubs, Error.prototype.stack V8 header,
// and DocumentFragment selector wiring (sunk from shim/constants.js & shim/selector.js).

import {
    JSContext,
    JSValue,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetProperty,
    JS_DefinePropertyValue,
    JS_DefinePropertyGetSet,
    JS_DefinePropertyValueStr,
    JS_NewObject,
    JS_NewArray,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_NewAtom,
    JS_FreeAtom,
    JS_ValueToAtom,
    JS_Call,
    JS_CallConstructor,
    JS_IsFunction,
    JS_IsArray,
    JS_DupValue,
    JS_FreeValue,
    JS_GetException,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToFloat64,
    JS_CFUNC_generic,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_C_W_E,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    jsNull,
    jsUndefined,
    jsTrue,
    jsFalse,
    jsInt,
    jsFloat,
    jsException,
    jsIsException,
    jsIsNull,
    jsIsUndefined,
    jsNewString,
    jsToBool,
} from "../qjs_engine.cp";

// ============================================================================
// Internal Helpers
// ============================================================================

fn cmIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn cmIsStr(v: JSValue): bool {
    return v.tag == JS_TAG_STRING;
}

fn cmClearExc(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn cmIsSpace(ch: u8): bool {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
}

// Matches /^function\s*([^\(]*)\(\)\s*\{\s*\[native code\]\s*\}$/
fn cmMatchNativeCodeFunc(raw: []const u8): ([]const u8)? {
    if (raw.len < 8) return null;
    if (!std.mem.eql(u8, raw[0..8], "function")) return null;
    let i: usize = 8;
    while (i < raw.len && cmIsSpace(raw[i])) : (i += 1) {}
    let name_start = i;
    while (i < raw.len && raw[i] != '(') : (i += 1) {}
    if (i >= raw.len) return null;
    let name_end = i;
    if (i + 1 >= raw.len || raw[i] != '(' || raw[i + 1] != ')') return null;
    i += 2;
    while (i < raw.len && cmIsSpace(raw[i])) : (i += 1) {}
    if (i >= raw.len || raw[i] != '{') return null;
    i += 1;
    while (i < raw.len && cmIsSpace(raw[i])) : (i += 1) {}
    const nc = "[native code]";
    if (i + nc.len > raw.len) return null;
    if (!std.mem.eql(u8, raw[i..(i + nc.len)], nc)) return null;
    i += nc.len;
    while (i < raw.len && cmIsSpace(raw[i])) : (i += 1) {}
    if (i >= raw.len || raw[i] != '}') return null;
    i += 1;
    if (i != raw.len) return null;
    while (name_start < name_end && cmIsSpace(raw[name_start])) : (name_start += 1) {}
    while (name_end > name_start && cmIsSpace(raw[name_end - 1])) : (name_end -= 1) {}
    return raw[name_start..name_end];
}

fn cmDefineGlobalIntIfMissing(ctx: *JSContext, global: JSValue, name: [*:0]const u8, val: i32) {
    const cur = JS_GetPropertyStr(ctx, global, name);
    if (jsIsUndefined(cur)) {
        * = JS_DefinePropertyValueStr(ctx, global, name, jsInt(val), JS_PROP_C_W_E);
    } else {
        JS_FreeValue(ctx, cur);
    }
}

fn cmDefineGlobalFloatIfMissing(ctx: *JSContext, global: JSValue, name: [*:0]const u8, val: f64) {
    const cur = JS_GetPropertyStr(ctx, global, name);
    if (jsIsUndefined(cur)) {
        * = JS_DefinePropertyValueStr(ctx, global, name, jsFloat(val), JS_PROP_C_W_E);
    } else {
        JS_FreeValue(ctx, cur);
    }
}

fn cmDefineGlobalStrIfMissing(ctx: *JSContext, global: JSValue, name: [*:0]const u8, val: []const u8) {
    const cur = JS_GetPropertyStr(ctx, global, name);
    if (jsIsUndefined(cur)) {
        * = JS_DefinePropertyValueStr(ctx, global, name, jsNewString(ctx, val), JS_PROP_C_W_E);
    } else {
        JS_FreeValue(ctx, cur);
    }
}

fn cmWeakMapSet(ctx: *JSContext, wm: JSValue, key: JSValue, val: JSValue) {
    if (!cmIsObj(wm)) return;
    const set_fn = JS_GetPropertyStr(ctx, wm, "set");
    defer JS_FreeValue(ctx, set_fn);
    if (!JS_IsFunction(ctx, set_fn)) return;
    let args: [2]JSValue = [key, val];
    const r = unsafe { JS_Call(ctx, set_fn, wm, 2, @ptrCast(&args[0])) };
    if (jsIsException(r)) {
        cmClearExc(ctx);
    } else {
        JS_FreeValue(ctx, r);
    }
}

fn cmWeakMapGet(ctx: *JSContext, wm: JSValue, key: JSValue): JSValue {
    if (!cmIsObj(wm)) return jsUndefined();
    const get_fn = JS_GetPropertyStr(ctx, wm, "get");
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return jsUndefined();
    let args: [1]JSValue = [key];
    const r = unsafe { JS_Call(ctx, get_fn, wm, 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) {
        cmClearExc(ctx);
        return jsUndefined();
    }
    return r;
}

fn cmDateNow(ctx: *JSContext): f64 {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const date_ctor = JS_GetPropertyStr(ctx, g, "Date");
    defer JS_FreeValue(ctx, date_ctor);
    const now_fn = JS_GetPropertyStr(ctx, date_ctor, "now");
    defer JS_FreeValue(ctx, now_fn);
    if (!JS_IsFunction(ctx, now_fn)) return 0.0;
    let dummy: [1]JSValue = [jsUndefined()];
    const r = unsafe { JS_Call(ctx, now_fn, date_ctor, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(r)) {
        cmClearExc(ctx);
        return 0.0;
    }
    defer JS_FreeValue(ctx, r);
    let out: f64 = 0.0;
    if (JS_ToFloat64(ctx, &out, r) != 0) return 0.0;
    return out;
}

fn cmReadFiniteNumber(ctx: *JSContext, val: JSValue): f64? {
    if (val.tag != 0 && val.tag != 8) return null;
    let num: f64 = 0.0;
    if (JS_ToFloat64(ctx, &num, val) != 0) return null;
    if (!std.math.isFinite(num)) return null;
    return num;
}

fn cmMarkNativeImpl(ctx: *JSContext, wm: JSValue, fn_val: JSValue, name_str: []const u8) {
    if (!JS_IsFunction(ctx, fn_val)) return;
    if (name_str.len > 0) {
        const name_js = jsNewString(ctx, name_str);
        const rc = JS_DefinePropertyValueStr(ctx, fn_val, "name", name_js, JS_PROP_CONFIGURABLE);
        if (rc < 0) cmClearExc(ctx);
    }
    const val_js = jsNewString(ctx, name_str);
    defer JS_FreeValue(ctx, val_js);
    cmWeakMapSet(ctx, wm, fn_val, val_js);
}

// ============================================================================
// Function.prototype.toString Masquerade & markNative
// ============================================================================

// func_data[0] = _nativeFunctionNames (WeakMap), func_data[1] = _origFunctionToString
@c fn qjs_cm_patched_to_string(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const wm = unsafe { func_data[0] };
    const orig_fn = unsafe { func_data[1] };

    if (!JS_IsFunction(ctx, this_val)) {
        let dummy: [1]JSValue = [jsUndefined()];
        return unsafe { JS_Call(ctx, orig_fn, this_val, 0, @ptrCast(&dummy[0])) };
    }

    const reg = cmWeakMapGet(ctx, wm, this_val);
    if (!jsIsUndefined(reg)) {
        defer JS_FreeValue(ctx, reg);
        let rlen: usize = 0;
        const rptr = JS_ToCStringLen2(ctx, &rlen, reg, 0);
        if (rptr != null) {
            defer JS_FreeCString(ctx, rptr);
            const rslice = unsafe { rptr.?[0..rlen] };
            const alloc = std.heap.c_allocator;
            const out = std.fmt.allocPrint(alloc, "function {s}() {{ [native code] }}", .{rslice}) catch return jsNewString(ctx, "function () { [native code] }");
            defer alloc.free(out);
            return jsNewString(ctx, out);
        }
        cmClearExc(ctx);
        return jsNewString(ctx, "function () { [native code] }");
    }

    let dummy2: [1]JSValue = [jsUndefined()];
    const raw_val = unsafe { JS_Call(ctx, orig_fn, this_val, 0, @ptrCast(&dummy2[0])) };
    if (jsIsException(raw_val)) return raw_val;

    if (cmIsStr(raw_val)) {
        let raw_len: usize = 0;
        const raw_ptr = JS_ToCStringLen2(ctx, &raw_len, raw_val, 0);
        if (raw_ptr != null) {
            defer JS_FreeCString(ctx, raw_ptr);
            const raw_slice = unsafe { raw_ptr.?[0..raw_len] };
            if (std.mem.indexOf(u8, raw_slice, "[native code]") != null) {
                if (nm := cmMatchNativeCodeFunc(raw_slice)) {
                    JS_FreeValue(ctx, raw_val);
                    if (nm.len > 0) {
                        const alloc = std.heap.c_allocator;
                        const out = std.fmt.allocPrint(alloc, "function {s}() {{ [native code] }}", .{nm}) catch return jsNewString(ctx, "function () { [native code] }");
                        defer alloc.free(out);
                        return jsNewString(ctx, out);
                    }
                    return jsNewString(ctx, "function () { [native code] }");
                }
            }
        }
    }
    return raw_val;
}

// func_data[0] = _nativeFunctionNames (WeakMap)
@c fn qjs_cm_mark_native(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    if (argc < 1) return jsUndefined();
    const fn_val = unsafe { argv[0] };
    if (!JS_IsFunction(ctx, fn_val)) return JS_DupValue(ctx, fn_val);

    const wm = unsafe { func_data[0] };

    if (argc >= 2) {
        const arg1 = unsafe { argv[1] };
        if (cmIsStr(arg1)) {
            let nlen: usize = 0;
            const nptr = JS_ToCStringLen2(ctx, &nlen, arg1, 0);
            if (nptr != null) {
                defer JS_FreeCString(ctx, nptr);
                const nslice = unsafe { nptr.?[0..nlen] };
                if (nslice.len > 0) {
                    const rc = JS_DefinePropertyValueStr(ctx, fn_val, "name", JS_DupValue(ctx, arg1), JS_PROP_CONFIGURABLE);
                    if (rc < 0) cmClearExc(ctx);
                }
                cmWeakMapSet(ctx, wm, fn_val, arg1);
                return JS_DupValue(ctx, fn_val);
            }
            cmClearExc(ctx);
        }
    }

    const fn_name = JS_GetPropertyStr(ctx, fn_val, "name");
    defer JS_FreeValue(ctx, fn_name);
    if (cmIsStr(fn_name)) {
        cmWeakMapSet(ctx, wm, fn_val, fn_name);
    } else {
        const empty_s = jsNewString(ctx, "");
        defer JS_FreeValue(ctx, empty_s);
        cmWeakMapSet(ctx, wm, fn_val, empty_s);
    }
    return JS_DupValue(ctx, fn_val);
}

// ============================================================================
// Internals Stubs (kitesurf.internals / capsurf.internals)
// ============================================================================

@c fn qjs_cm_noop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = this_val; * = argc; * = argv;
    return jsUndefined();
}

@c fn qjs_cm_zero(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = this_val; * = argc; * = argv;
    return jsInt(0);
}

@c fn qjs_cm_promise_resolve(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const p_ctor = JS_GetPropertyStr(ctx, g, "Promise");
    defer JS_FreeValue(ctx, p_ctor);
    const res_fn = JS_GetPropertyStr(ctx, p_ctor, "resolve");
    defer JS_FreeValue(ctx, res_fn);
    if (!JS_IsFunction(ctx, res_fn)) return jsUndefined();
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, res_fn, p_ctor, 0, @ptrCast(&dummy[0])) };
}

// func_data[0] = state array [clockFloorMs]
@c fn qjs_cm_clock_floor_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const state = unsafe { func_data[0] };
    const cur_v = JS_GetPropertyStr(ctx, state, "0");
    defer JS_FreeValue(ctx, cur_v);
    let floor_ms: f64 = 0.0;
    if (f := cmReadFiniteNumber(ctx, cur_v)) {
        floor_ms = f;
    }
    const now = cmDateNow(ctx);
    if (now > floor_ms) {
        floor_ms = now;
        * = JS_SetPropertyStr(ctx, state, "0", jsFloat(floor_ms));
    }
    return jsFloat(floor_ms);
}

// func_data[0] = state array [clockFloorMs]
@c fn qjs_cm_clock_floor_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val; * = magic;
    if (argc < 1) return jsUndefined();
    const state = unsafe { func_data[0] };
    const cur_v = JS_GetPropertyStr(ctx, state, "0");
    defer JS_FreeValue(ctx, cur_v);
    let floor_ms: f64 = 0.0;
    if (f := cmReadFiniteNumber(ctx, cur_v)) {
        floor_ms = f;
    }
    const new_v = unsafe { argv[0] };
    if (nv := cmReadFiniteNumber(ctx, new_v)) {
        if (nv > floor_ms) {
            * = JS_SetPropertyStr(ctx, state, "0", jsFloat(nv));
        }
    }
    return jsUndefined();
}

fn cmEnsureInternalsFields(ctx: *JSContext, obj: JSValue) {
    const cp_ms = JS_GetPropertyStr(ctx, obj, "canvasPushMs");
    if (jsIsUndefined(cp_ms)) {
        * = JS_SetPropertyStr(ctx, obj, "canvasPushMs", jsInt(0));
    } else {
        JS_FreeValue(ctx, cp_ms);
    }

    const fic = JS_GetPropertyStr(ctx, obj, "fontsInflightCount");
    if (!JS_IsFunction(ctx, fic)) {
        JS_FreeValue(ctx, fic);
        const fn_v = JS_NewCFunction2(ctx, qjs_cm_zero, "fontsInflightCount", 0, JS_CFUNC_generic, 0);
        * = JS_SetPropertyStr(ctx, obj, "fontsInflightCount", fn_v);
    } else {
        JS_FreeValue(ctx, fic);
    }

    const fr = JS_GetPropertyStr(ctx, obj, "fontsReady");
    if (!JS_IsFunction(ctx, fr)) {
        JS_FreeValue(ctx, fr);
        const fn_v = JS_NewCFunction2(ctx, qjs_cm_promise_resolve, "fontsReady", 0, JS_CFUNC_generic, 0);
        * = JS_SetPropertyStr(ctx, obj, "fontsReady", fn_v);
    } else {
        JS_FreeValue(ctx, fr);
    }

    const dfo = JS_GetPropertyStr(ctx, obj, "demandFontOutlines");
    if (!JS_IsFunction(ctx, dfo)) {
        JS_FreeValue(ctx, dfo);
        const fn_v = JS_NewCFunction2(ctx, qjs_cm_noop, "demandFontOutlines", 0, JS_CFUNC_generic, 0);
        * = JS_SetPropertyStr(ctx, obj, "demandFontOutlines", fn_v);
    } else {
        JS_FreeValue(ctx, dfo);
    }
}

fn cmInstallInternalsOnTarget(
    ctx: *JSContext,
    target: JSValue,
    ks_atom: u32,
    cs_atom: u32,
    rec: JSValue,
) {
    if (!cmIsObj(target)) return;
    const existing_ks = JS_GetProperty(ctx, target, ks_atom);
    if (!jsToBool(ctx, existing_ks)) {
        JS_FreeValue(ctx, existing_ks);
        * = JS_DefinePropertyValue(ctx, target, ks_atom, JS_DupValue(ctx, rec), JS_PROP_C_W_E);
    } else {
        cmEnsureInternalsFields(ctx, existing_ks);
        JS_FreeValue(ctx, existing_ks);
    }

    const existing_cs = JS_GetProperty(ctx, target, cs_atom);
    if (!jsToBool(ctx, existing_cs)) {
        JS_FreeValue(ctx, existing_cs);
        const cur_ks = JS_GetProperty(ctx, target, ks_atom);
        * = JS_DefinePropertyValue(ctx, target, cs_atom, cur_ks, JS_PROP_C_W_E);
    } else {
        JS_FreeValue(ctx, existing_cs);
    }
}

// ============================================================================
// Error.prototype.stack V8-compatible Header Patch
// ============================================================================

fn cmJsValToStringSlice(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let slen: usize = 0;
    const sptr = JS_ToCStringLen2(ctx, &slen, val, 0);
    if (sptr == null) {
        cmClearExc(ctx);
        return null;
    }
    defer JS_FreeCString(ctx, sptr);
    const slice = unsafe { sptr.?[0..slen] };
    return alloc.dupe(u8, slice) catch null;
}

// func_data[0] = origGet
@c fn qjs_cm_error_stack_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const orig_get = unsafe { func_data[0] };
    let dummy: [1]JSValue = [jsUndefined()];
    const raw = unsafe { JS_Call(ctx, orig_get, this_val, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(raw)) return raw;
    if (!cmIsStr(raw)) return raw;

    let raw_len: usize = 0;
    const raw_ptr = JS_ToCStringLen2(ctx, &raw_len, raw, 0);
    if (raw_ptr == null) {
        cmClearExc(ctx);
        return raw;
    }
    defer JS_FreeCString(ctx, raw_ptr);
    const raw_slice = unsafe { raw_ptr.?[0..raw_len] };

    const alloc = std.heap.c_allocator;
    let header: []u8 = alloc.dupe(u8, "Error") catch return raw;
    let header_owned = true;
    defer if (header_owned) alloc.free(header);

    const name_v = JS_GetPropertyStr(ctx, this_val, "name");
    if (jsIsException(name_v)) {
        cmClearExc(ctx);
    } else {
        defer JS_FreeValue(ctx, name_v);
        const msg_v = JS_GetPropertyStr(ctx, this_val, "message");
        if (jsIsException(msg_v)) {
            cmClearExc(ctx);
        } else {
            defer JS_FreeValue(ctx, msg_v);
            let name_buf: []u8 = alloc.dupe(u8, "Error") catch "";
            let ok = true;
            if (!jsIsUndefined(name_v)) {
                alloc.free(name_buf);
                if (ns := cmJsValToStringSlice(ctx, name_v, alloc)) {
                    name_buf = ns;
                } else {
                    name_buf = alloc.dupe(u8, "") catch "";
                    ok = false;
                }
            }
            defer if (name_buf.len > 0) alloc.free(name_buf);

            if (ok) {
                let msg_buf: []u8 = alloc.dupe(u8, "") catch "";
                if (!jsIsUndefined(msg_v)) {
                    alloc.free(msg_buf);
                    if (ms := cmJsValToStringSlice(ctx, msg_v, alloc)) {
                        msg_buf = ms;
                    } else {
                        msg_buf = alloc.dupe(u8, "") catch "";
                        ok = false;
                    }
                }
                defer if (msg_buf.len > 0) alloc.free(msg_buf);

                if (ok) {
                    if (name_buf.len == 0) {
                        alloc.free(header);
                        header = alloc.dupe(u8, msg_buf) catch "";
                        header_owned = header.len > 0;
                    } else if (msg_buf.len == 0) {
                        alloc.free(header);
                        header = alloc.dupe(u8, name_buf) catch "";
                        header_owned = header.len > 0;
                    } else {
                        alloc.free(header);
                        header = std.fmt.allocPrint(alloc, "{s}: {s}", .{name_buf, msg_buf}) catch "";
                        header_owned = header.len > 0;
                    }
                }
            }
        }
    }

    if (header.len == 0) return raw;
    if (std.mem.eql(u8, raw_slice, header)) return raw;
    if (raw_slice.len > header.len && std.mem.eql(u8, raw_slice[0..header.len], header) && raw_slice[header.len] == '\n') {
        return raw;
    }

    if (raw_slice.len == 0) {
        JS_FreeValue(ctx, raw);
        return jsNewString(ctx, header);
    }

    const out = std.fmt.allocPrint(alloc, "{s}\n{s}", .{header, raw_slice}) catch return raw;
    defer alloc.free(out);
    JS_FreeValue(ctx, raw);
    return jsNewString(ctx, out);
}

// ============================================================================
// DocumentFragment.prototype.querySelector / querySelectorAll
// ============================================================================

// func_data[0] = sel, func_data[1] = self
@c fn qjs_cm_df_match_pred(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    if (argc < 1) return jsFalse();
    const el = unsafe { argv[0] };
    const sel = unsafe { func_data[0] };
    const self_df = unsafe { func_data[1] };

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const match_fn = JS_GetPropertyStr(ctx, g, "matchesElementSelector");
    defer JS_FreeValue(ctx, match_fn);
    if (!JS_IsFunction(ctx, match_fn)) return jsFalse();

    let args: [3]JSValue = [el, sel, self_df];
    return unsafe { JS_Call(ctx, match_fn, g, 3, @ptrCast(&args[0])) };
}

@c fn qjs_cm_df_query_selector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const sel = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fis = JS_GetPropertyStr(ctx, g, "findInSubtree");
    defer JS_FreeValue(ctx, fis);
    if (!JS_IsFunction(ctx, fis)) return jsNull();

    let fdata: [2]JSValue = [sel, this_val];
    const pred = JS_NewCFunctionData2(ctx, qjs_cm_df_match_pred, "", 1, 0, 2, unsafe { @ptrCast(&fdata[0]) });
    defer JS_FreeValue(ctx, pred);

    let fargs: [3]JSValue = [this_val, pred, jsTrue()];
    const found = unsafe { JS_Call(ctx, fis, g, 3, @ptrCast(&fargs[0])) };
    if (jsIsException(found)) return found;
    if (!jsToBool(ctx, found)) {
        JS_FreeValue(ctx, found);
        return jsNull();
    }

    const upg = JS_GetPropertyStr(ctx, g, "upgradeElement");
    defer JS_FreeValue(ctx, upg);
    if (JS_IsFunction(ctx, upg)) {
        let uargs: [1]JSValue = [found];
        const upgraded = unsafe { JS_Call(ctx, upg, g, 1, @ptrCast(&uargs[0])) };
        JS_FreeValue(ctx, found);
        return upgraded;
    }
    return found;
}

@c fn qjs_cm_df_query_selector_all(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const sel = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fis = JS_GetPropertyStr(ctx, g, "findInSubtree");
    defer JS_FreeValue(ctx, fis);
    if (!JS_IsFunction(ctx, fis)) return JS_NewArray(ctx);

    let fdata: [2]JSValue = [sel, this_val];
    const pred = JS_NewCFunctionData2(ctx, qjs_cm_df_match_pred, "", 1, 0, 2, unsafe { @ptrCast(&fdata[0]) });
    defer JS_FreeValue(ctx, pred);

    let fargs: [3]JSValue = [this_val, pred, jsFalse()];
    const res = unsafe { JS_Call(ctx, fis, g, 3, @ptrCast(&fargs[0])) };
    if (jsIsException(res)) return res;
    if (!jsToBool(ctx, res)) {
        JS_FreeValue(ctx, res);
        return JS_NewArray(ctx);
    }
    return res;
}

// ============================================================================
// Main Registration Entry
// ============================================================================

pub fn registerConstantsAndMasquerade(ctx: *JSContext, global: JSValue) {
    // 1. DOM / NodeFilter / Namespace constants on global (if missing)
    cmDefineGlobalIntIfMissing(ctx, global, "ELEMENT_NODE", 1);
    cmDefineGlobalIntIfMissing(ctx, global, "ATTRIBUTE_NODE", 2);
    cmDefineGlobalIntIfMissing(ctx, global, "TEXT_NODE", 3);
    cmDefineGlobalIntIfMissing(ctx, global, "CDATA_SECTION_NODE", 4);
    cmDefineGlobalIntIfMissing(ctx, global, "ENTITY_REFERENCE_NODE", 5);
    cmDefineGlobalIntIfMissing(ctx, global, "ENTITY_NODE", 6);
    cmDefineGlobalIntIfMissing(ctx, global, "PROCESSING_INSTRUCTION_NODE", 7);
    cmDefineGlobalIntIfMissing(ctx, global, "COMMENT_NODE", 8);
    cmDefineGlobalIntIfMissing(ctx, global, "DOCUMENT_NODE", 9);
    cmDefineGlobalIntIfMissing(ctx, global, "DOCUMENT_TYPE_NODE", 10);
    cmDefineGlobalIntIfMissing(ctx, global, "DOCUMENT_FRAGMENT_NODE", 11);
    cmDefineGlobalIntIfMissing(ctx, global, "NOTATION_NODE", 12);

    cmDefineGlobalIntIfMissing(ctx, global, "DOCUMENT_POSITION_DISCONNECTED", 0x01);
    cmDefineGlobalIntIfMissing(ctx, global, "DOCUMENT_POSITION_PRECEDING", 0x02);
    cmDefineGlobalIntIfMissing(ctx, global, "DOCUMENT_POSITION_FOLLOWING", 0x04);
    cmDefineGlobalIntIfMissing(ctx, global, "DOCUMENT_POSITION_CONTAINS", 0x08);
    cmDefineGlobalIntIfMissing(ctx, global, "DOCUMENT_POSITION_CONTAINED_BY", 0x10);
    cmDefineGlobalIntIfMissing(ctx, global, "DOCUMENT_POSITION_IMPLEMENTATION_SPECIFIC", 0x20);

    cmDefineGlobalStrIfMissing(ctx, global, "HTML_NS", "http://www.w3.org/1999/xhtml");
    cmDefineGlobalStrIfMissing(ctx, global, "SVG_NS", "http://www.w3.org/2000/svg");
    cmDefineGlobalStrIfMissing(ctx, global, "MATHML_NS", "http://www.w3.org/1998/Math/MathML");
    cmDefineGlobalStrIfMissing(ctx, global, "XML_NS", "http://www.w3.org/XML/1998/namespace");
    cmDefineGlobalStrIfMissing(ctx, global, "XMLNS_NS", "http://www.w3.org/2000/xmlns/");

    cmDefineGlobalFloatIfMissing(ctx, global, "SHOW_ALL", 4294967295.0);
    cmDefineGlobalIntIfMissing(ctx, global, "SHOW_ELEMENT", 0x1);
    cmDefineGlobalIntIfMissing(ctx, global, "SHOW_ATTRIBUTE", 0x2);
    cmDefineGlobalIntIfMissing(ctx, global, "SHOW_TEXT", 0x4);
    cmDefineGlobalIntIfMissing(ctx, global, "SHOW_CDATA_SECTION", 0x8);
    cmDefineGlobalIntIfMissing(ctx, global, "SHOW_ENTITY_REFERENCE", 0x10);
    cmDefineGlobalIntIfMissing(ctx, global, "SHOW_ENTITY", 0x20);
    cmDefineGlobalIntIfMissing(ctx, global, "SHOW_PROCESSING_INSTRUCTION", 0x40);
    cmDefineGlobalIntIfMissing(ctx, global, "SHOW_COMMENT", 0x80);
    cmDefineGlobalIntIfMissing(ctx, global, "SHOW_DOCUMENT", 0x100);
    cmDefineGlobalIntIfMissing(ctx, global, "SHOW_DOCUMENT_TYPE", 0x200);
    cmDefineGlobalIntIfMissing(ctx, global, "SHOW_DOCUMENT_FRAGMENT", 0x400);
    cmDefineGlobalIntIfMissing(ctx, global, "SHOW_NOTATION", 0x800);

    cmDefineGlobalIntIfMissing(ctx, global, "FILTER_ACCEPT", 1);
    cmDefineGlobalIntIfMissing(ctx, global, "FILTER_REJECT", 2);
    cmDefineGlobalIntIfMissing(ctx, global, "FILTER_SKIP", 3);

    // 2. _nativeFunctionNames WeakMap + Function.prototype.toString + markNative
    let wm = JS_GetPropertyStr(ctx, global, "__capsurf_nativeFunctionNames");
    if (!cmIsObj(wm)) {
        JS_FreeValue(ctx, wm);
        const wm_ctor = JS_GetPropertyStr(ctx, global, "WeakMap");
        defer JS_FreeValue(ctx, wm_ctor);
        if (JS_IsFunction(ctx, wm_ctor)) {
            let dummy: [1]JSValue = [jsUndefined()];
            wm = unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) };
            if (jsIsException(wm)) {
                cmClearExc(ctx);
                wm = jsUndefined();
            } else {
                * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_nativeFunctionNames", JS_DupValue(ctx, wm), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
        } else {
            wm = jsUndefined();
        }
    }
    defer JS_FreeValue(ctx, wm);

    if (cmIsObj(wm)) {
        const fn_ctor = JS_GetPropertyStr(ctx, global, "Function");
        defer JS_FreeValue(ctx, fn_ctor);
        const fn_proto = JS_GetPropertyStr(ctx, fn_ctor, "prototype");
        defer JS_FreeValue(ctx, fn_proto);
        if (cmIsObj(fn_proto)) {
            const orig_tostr = JS_GetPropertyStr(ctx, fn_proto, "toString");
            defer JS_FreeValue(ctx, orig_tostr);
            if (JS_IsFunction(ctx, orig_tostr)) {
                let pdata: [2]JSValue = [wm, orig_tostr];
                const patched = JS_NewCFunctionData2(ctx, qjs_cm_patched_to_string, "toString", 0, 0, 2, unsafe { @ptrCast(&pdata[0]) });
                defer JS_FreeValue(ctx, patched);

                const ts_str = jsNewString(ctx, "toString");
                defer JS_FreeValue(ctx, ts_str);
                cmWeakMapSet(ctx, wm, patched, ts_str);

                const rc1 = JS_DefinePropertyValueStr(ctx, patched, "name", JS_DupValue(ctx, ts_str), JS_PROP_CONFIGURABLE);
                if (rc1 < 0) cmClearExc(ctx);

                const rc2 = JS_DefinePropertyValueStr(
                    ctx,
                    fn_proto,
                    "toString",
                    JS_DupValue(ctx, patched),
                    JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE,
                );
                if (rc2 < 0) cmClearExc(ctx);
            }
        }

        let mdata: [1]JSValue = [wm];
        const mark_fn = JS_NewCFunctionData2(ctx, qjs_cm_mark_native, "markNative", 2, 0, 1, unsafe { @ptrCast(&mdata[0]) });
        defer JS_FreeValue(ctx, mark_fn);

        const existing_cmn = JS_GetPropertyStr(ctx, global, "__capsurf_markNative");
        if (!JS_IsFunction(ctx, existing_cmn)) {
            * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_markNative", JS_DupValue(ctx, mark_fn), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
        JS_FreeValue(ctx, existing_cmn);

        const existing_mn = JS_GetPropertyStr(ctx, global, "markNative");
        if (!JS_IsFunction(ctx, existing_mn)) {
            * = JS_DefinePropertyValueStr(ctx, global, "markNative", JS_DupValue(ctx, mark_fn), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
        JS_FreeValue(ctx, existing_mn);
    }

    // 3. globalThis.__CAP_RENDER_CONFIG
    const cur_cfg = JS_GetPropertyStr(ctx, global, "__CAP_RENDER_CONFIG");
    if (jsIsUndefined(cur_cfg)) {
        const cfg = JS_NewObject(ctx);
        * = JS_DefinePropertyValueStr(ctx, cfg, "canvasRecording", jsFalse(), JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, cfg, "animations", jsFalse(), JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, global, "__CAP_RENDER_CONFIG", cfg, JS_PROP_C_W_E);
    } else {
        JS_FreeValue(ctx, cur_cfg);
    }

    // 4. DOMException.prototype[Symbol.toStringTag]
    const sym_ctor = JS_GetPropertyStr(ctx, global, "Symbol");
    defer JS_FreeValue(ctx, sym_ctor);
    if (!jsIsUndefined(sym_ctor)) {
        const de_ctor = JS_GetPropertyStr(ctx, global, "DOMException");
        defer JS_FreeValue(ctx, de_ctor);
        const de_proto = JS_GetPropertyStr(ctx, de_ctor, "prototype");
        defer JS_FreeValue(ctx, de_proto);
        const to_str_tag = JS_GetPropertyStr(ctx, sym_ctor, "toStringTag");
        defer JS_FreeValue(ctx, to_str_tag);
        if (cmIsObj(de_proto) && !jsIsUndefined(to_str_tag)) {
            const tag_atom = JS_ValueToAtom(ctx, to_str_tag);
            defer JS_FreeAtom(ctx, tag_atom);
            const rc = JS_DefinePropertyValue(ctx, de_proto, tag_atom, jsNewString(ctx, "DOMException"), JS_PROP_CONFIGURABLE);
            if (rc < 0) cmClearExc(ctx);
        }
    }

    // 5. Global kitesurf.internals & capsurf.internals stubs
    const sym_for = JS_GetPropertyStr(ctx, sym_ctor, "for");
    defer JS_FreeValue(ctx, sym_for);
    if (JS_IsFunction(ctx, sym_for)) {
        let ks_arg: [1]JSValue = [jsNewString(ctx, "kitesurf.internals")];
        const ks_sym = unsafe { JS_Call(ctx, sym_for, sym_ctor, 1, @ptrCast(&ks_arg[0])) };
        JS_FreeValue(ctx, ks_arg[0]);
        defer JS_FreeValue(ctx, ks_sym);

        let cs_arg: [1]JSValue = [jsNewString(ctx, "capsurf.internals")];
        const cs_sym = unsafe { JS_Call(ctx, sym_for, sym_ctor, 1, @ptrCast(&cs_arg[0])) };
        JS_FreeValue(ctx, cs_arg[0]);
        defer JS_FreeValue(ctx, cs_sym);

        if (!jsIsException(ks_sym) && !jsIsException(cs_sym)) {
            const ks_atom = JS_ValueToAtom(ctx, ks_sym);
            defer JS_FreeAtom(ctx, ks_atom);
            const cs_atom = JS_ValueToAtom(ctx, cs_sym);
            defer JS_FreeAtom(ctx, cs_atom);

            let rec = JS_GetProperty(ctx, global, ks_atom);
            if (!jsToBool(ctx, rec)) {
                JS_FreeValue(ctx, rec);
                rec = JS_NewObject(ctx);
                * = JS_SetPropertyStr(ctx, rec, "canvasPushMs", jsInt(0));
                * = JS_SetPropertyStr(ctx, rec, "demandFontOutlines", JS_NewCFunction2(ctx, qjs_cm_noop, "demandFontOutlines", 0, JS_CFUNC_generic, 0));
                * = JS_SetPropertyStr(ctx, rec, "fontsInflightCount", JS_NewCFunction2(ctx, qjs_cm_zero, "fontsInflightCount", 0, JS_CFUNC_generic, 0));
                * = JS_SetPropertyStr(ctx, rec, "fontsReady", JS_NewCFunction2(ctx, qjs_cm_promise_resolve, "fontsReady", 0, JS_CFUNC_generic, 0));
            }
            defer JS_FreeValue(ctx, rec);

            // Define clockFloorMs getter/setter if no own property descriptor exists
            const obj_ctor = JS_GetPropertyStr(ctx, global, "Object");
            defer JS_FreeValue(ctx, obj_ctor);
            const gopd_fn = JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor");
            defer JS_FreeValue(ctx, gopd_fn);
            let has_cf_desc = false;
            if (JS_IsFunction(ctx, gopd_fn)) {
                let dargs: [2]JSValue = [rec, jsNewString(ctx, "clockFloorMs")];
                const d_res = unsafe { JS_Call(ctx, gopd_fn, obj_ctor, 2, @ptrCast(&dargs[0])) };
                JS_FreeValue(ctx, dargs[1]);
                if (!jsIsException(d_res)) {
                    has_cf_desc = !jsIsUndefined(d_res);
                    JS_FreeValue(ctx, d_res);
                } else {
                    cmClearExc(ctx);
                }
            }
            if (!has_cf_desc) {
                const cur_cf = JS_GetPropertyStr(ctx, rec, "clockFloorMs");
                defer JS_FreeValue(ctx, cur_cf);
                let init_ms: f64 = cmDateNow(ctx);
                if (f := cmReadFiniteNumber(ctx, cur_cf)) {
                    init_ms = f;
                }
                const state_arr = JS_NewArray(ctx);
                defer JS_FreeValue(ctx, state_arr);
                * = JS_SetPropertyStr(ctx, state_arr, "0", jsFloat(init_ms));
                let sdata: [1]JSValue = [state_arr];
                const cf_get = JS_NewCFunctionData2(ctx, qjs_cm_clock_floor_get, "get", 0, 0, 1, unsafe { @ptrCast(&sdata[0]) });
                const cf_set = JS_NewCFunctionData2(ctx, qjs_cm_clock_floor_set, "set", 1, 0, 1, unsafe { @ptrCast(&sdata[0]) });
                const cf_atom = JS_NewAtom(ctx, "clockFloorMs");
                defer JS_FreeAtom(ctx, cf_atom);
                * = JS_DefinePropertyGetSet(ctx, rec, cf_atom, cf_get, cf_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
            }

            cmInstallInternalsOnTarget(ctx, global, ks_atom, cs_atom, rec);
            const win = JS_GetPropertyStr(ctx, global, "window");
            defer JS_FreeValue(ctx, win);
            if (cmIsObj(win)) {
                cmInstallInternalsOnTarget(ctx, win, ks_atom, cs_atom, rec);
            }
        } else {
            cmClearExc(ctx);
        }
    }

    // 6. V8-compatible Error.prototype.stack
    const err_ctor = JS_GetPropertyStr(ctx, global, "Error");
    defer JS_FreeValue(ctx, err_ctor);
    const err_proto = JS_GetPropertyStr(ctx, err_ctor, "prototype");
    defer JS_FreeValue(ctx, err_proto);
    if (cmIsObj(err_proto)) {
        const obj_ctor2 = JS_GetPropertyStr(ctx, global, "Object");
        defer JS_FreeValue(ctx, obj_ctor2);
        const gopd2 = JS_GetPropertyStr(ctx, obj_ctor2, "getOwnPropertyDescriptor");
        defer JS_FreeValue(ctx, gopd2);
        if (JS_IsFunction(ctx, gopd2)) {
            let sargs: [2]JSValue = [err_proto, jsNewString(ctx, "stack")];
            const desc = unsafe { JS_Call(ctx, gopd2, obj_ctor2, 2, @ptrCast(&sargs[0])) };
            JS_FreeValue(ctx, sargs[1]);
            if (!jsIsException(desc)) {
                defer JS_FreeValue(ctx, desc);
                if (cmIsObj(desc)) {
                    const orig_get = JS_GetPropertyStr(ctx, desc, "get");
                    defer JS_FreeValue(ctx, orig_get);
                    const cfg_v = JS_GetPropertyStr(ctx, desc, "configurable");
                    defer JS_FreeValue(ctx, cfg_v);
                    if (JS_IsFunction(ctx, orig_get) && jsToBool(ctx, cfg_v)) {
                        const enum_v = JS_GetPropertyStr(ctx, desc, "enumerable");
                        defer JS_FreeValue(ctx, enum_v);
                        const orig_set = JS_GetPropertyStr(ctx, desc, "set");
                        let edata: [1]JSValue = [orig_get];
                        const new_get = JS_NewCFunctionData2(ctx, qjs_cm_error_stack_get, "get", 0, 0, 1, unsafe { @ptrCast(&edata[0]) });
                        const stack_atom = JS_NewAtom(ctx, "stack");
                        defer JS_FreeAtom(ctx, stack_atom);
                        let flags: i32 = JS_PROP_CONFIGURABLE;
                        if (jsToBool(ctx, enum_v)) {
                            flags = flags | JS_PROP_ENUMERABLE;
                        }
                        * = JS_DefinePropertyGetSet(ctx, err_proto, stack_atom, new_get, orig_set, flags);
                    }
                }
            } else {
                cmClearExc(ctx);
            }
        }
    }

    // 7. selector.js remaining logic: __capsurf_install_docfrag_selectors & DocumentFragment.prototype.querySelector/All
    const install_df = JS_GetPropertyStr(ctx, global, "__capsurf_install_docfrag_selectors");
    defer JS_FreeValue(ctx, install_df);
    if (JS_IsFunction(ctx, install_df)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const ir = unsafe { JS_Call(ctx, install_df, global, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(ir)) {
            cmClearExc(ctx);
        } else {
            JS_FreeValue(ctx, ir);
        }
    }

    const df_ctor = JS_GetPropertyStr(ctx, global, "DocumentFragment");
    defer JS_FreeValue(ctx, df_ctor);
    const df_proto = JS_GetPropertyStr(ctx, df_ctor, "prototype");
    defer JS_FreeValue(ctx, df_proto);
    if (cmIsObj(df_proto)) {
        const raw_qs = JS_NewCFunction2(ctx, qjs_cm_df_query_selector, "querySelector", 1, JS_CFUNC_generic, 0);
        const wrap_qs = JS_GetPropertyStr(ctx, global, "wrapQuerySelector");
        defer JS_FreeValue(ctx, wrap_qs);
        let final_qs = raw_qs;
        if (JS_IsFunction(ctx, wrap_qs)) {
            let wargs: [1]JSValue = [raw_qs];
            const wrapped = unsafe { JS_Call(ctx, wrap_qs, global, 1, @ptrCast(&wargs[0])) };
            if (!jsIsException(wrapped) && JS_IsFunction(ctx, wrapped)) {
                JS_FreeValue(ctx, raw_qs);
                final_qs = wrapped;
            } else {
                if (jsIsException(wrapped)) cmClearExc(ctx) else JS_FreeValue(ctx, wrapped);
            }
        }
        * = JS_SetPropertyStr(ctx, df_proto, "querySelector", JS_DupValue(ctx, final_qs));
        if (cmIsObj(wm)) cmMarkNativeImpl(ctx, wm, final_qs, "querySelector");
        JS_FreeValue(ctx, final_qs);

        const raw_qsa = JS_NewCFunction2(ctx, qjs_cm_df_query_selector_all, "querySelectorAll", 1, JS_CFUNC_generic, 0);
        const wrap_qsa = JS_GetPropertyStr(ctx, global, "wrapQuerySelectorAll");
        defer JS_FreeValue(ctx, wrap_qsa);
        let final_qsa = raw_qsa;
        if (JS_IsFunction(ctx, wrap_qsa)) {
            let wargs2: [1]JSValue = [raw_qsa];
            const wrapped2 = unsafe { JS_Call(ctx, wrap_qsa, global, 1, @ptrCast(&wargs2[0])) };
            if (!jsIsException(wrapped2) && JS_IsFunction(ctx, wrapped2)) {
                JS_FreeValue(ctx, raw_qsa);
                final_qsa = wrapped2;
            } else {
                if (jsIsException(wrapped2)) cmClearExc(ctx) else JS_FreeValue(ctx, wrapped2);
            }
        }
        * = JS_SetPropertyStr(ctx, df_proto, "querySelectorAll", JS_DupValue(ctx, final_qsa));
        if (cmIsObj(wm)) cmMarkNativeImpl(ctx, wm, final_qsa, "querySelectorAll");
        JS_FreeValue(ctx, final_qsa);
    }
}
