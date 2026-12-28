// src/js/impl/element_style_dir_impl.cp
// Native CP implementation for Element style proxy, disabled state, and text directionality helpers

import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_BOOL,
    JS_TAG_NULL,
    JS_TAG_UNDEFINED,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_IsArray,
    JS_IsFunction,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetProperty,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_ValueToAtom,
    JS_FreeAtom,
    JS_NewCFunction2,
    JS_CFUNC_generic,
    JS_Call,
    JS_CallConstructor,
    JS_Eval,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_GetRuntime,
    JS_SetPrototype,
    JS_ToBool,
    JS_ToInt32,
    JS_ToFloat64,
    JS_GetException,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    JS_PROP_C_W_E,
    jsInt,
    jsFloat,
    jsBool,
    jsNewString,
    jsUndefined,
    jsNull,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
} from "../qjs_engine.cp";
import { webidlDefineMethod } from "../webidl_runtime.cp";

const JS_TAG_SYMBOL_VAL: i64 = -8;
let g_style_dir_state_class_id: u32 = 0;

struct ElementStyleDirState {
    style_target_wm: JSValue;
    wm_get: JSValue;
    wm_set: JSValue;
    inline_style_methods: JSValue;
    inline_style_proxy_handler: JSValue;
    proxy_ctor: JSValue;
    reflect_has: JSValue;
    reflect_set: JSValue;
    reflect_own_keys: JSValue;
    reflect_get_own_desc: JSValue;
    set_ctor: JSValue;
    set_has: JSValue;
    set_add: JSValue;
    symbol_iterator: JSValue;
    iter_helper_fn: JSValue;
    array_from: JSValue;
}

@c fn qjs_style_dir_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_style_dir_state_class_id)) {
        let s = unsafe { @as(*ElementStyleDirState, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, s.style_target_wm);
        JS_FreeValueRT(rt, s.wm_get);
        JS_FreeValueRT(rt, s.wm_set);
        JS_FreeValueRT(rt, s.inline_style_methods);
        JS_FreeValueRT(rt, s.inline_style_proxy_handler);
        JS_FreeValueRT(rt, s.proxy_ctor);
        JS_FreeValueRT(rt, s.reflect_has);
        JS_FreeValueRT(rt, s.reflect_set);
        JS_FreeValueRT(rt, s.reflect_own_keys);
        JS_FreeValueRT(rt, s.reflect_get_own_desc);
        JS_FreeValueRT(rt, s.set_ctor);
        JS_FreeValueRT(rt, s.set_has);
        JS_FreeValueRT(rt, s.set_add);
        JS_FreeValueRT(rt, s.symbol_iterator);
        JS_FreeValueRT(rt, s.iter_helper_fn);
        JS_FreeValueRT(rt, s.array_from);
        unsafe { std.heap.c_allocator.destroy(s); } // Managed by QuickJS opaque class finalizer
    }
}

@c fn qjs_style_dir_state_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_style_dir_state_class_id)) {
        const s = unsafe { @as(*ElementStyleDirState, @ptrCast(ptr)) };
        JS_MarkValue(rt, s.style_target_wm, mark_func);
        JS_MarkValue(rt, s.wm_get, mark_func);
        JS_MarkValue(rt, s.wm_set, mark_func);
        JS_MarkValue(rt, s.inline_style_methods, mark_func);
        JS_MarkValue(rt, s.inline_style_proxy_handler, mark_func);
        JS_MarkValue(rt, s.proxy_ctor, mark_func);
        JS_MarkValue(rt, s.reflect_has, mark_func);
        JS_MarkValue(rt, s.reflect_set, mark_func);
        JS_MarkValue(rt, s.reflect_own_keys, mark_func);
        JS_MarkValue(rt, s.reflect_get_own_desc, mark_func);
        JS_MarkValue(rt, s.set_ctor, mark_func);
        JS_MarkValue(rt, s.set_has, mark_func);
        JS_MarkValue(rt, s.set_add, mark_func);
        JS_MarkValue(rt, s.symbol_iterator, mark_func);
        JS_MarkValue(rt, s.iter_helper_fn, mark_func);
        JS_MarkValue(rt, s.array_from, mark_func);
    }
}

fn sdClearExc(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn getStyleDirState(ctx: *JSContext): (*ElementStyleDirState)? {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const holder = JS_GetPropertyStr(ctx, global, "__capsurf_element_style_dir_state");
    defer JS_FreeValue(ctx, holder);
    if (holder.tag != JS_TAG_OBJECT) return null;
    if (ptr := JS_GetOpaque(holder, g_style_dir_state_class_id)) {
        return unsafe { @as(*ElementStyleDirState, @ptrCast(ptr)) };
    }
    return null;
}

fn isSameJSObj(a: JSValue, b: JSValue): bool {
    return a.tag == b.tag && a.u.uint64 == b.u.uint64;
}

fn isTruthyObj(val: JSValue): bool {
    return val.tag == JS_TAG_OBJECT;
}

fn toJsStringVal(ctx: *JSContext, val: JSValue): JSValue {
    if (val.tag == JS_TAG_STRING) return JS_DupValue(ctx, val);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        sdClearExc(ctx);
        return jsNewString(ctx, "");
    }
    defer JS_FreeCString(ctx, ptr);
    return jsNewString(ctx, unsafe { ptr.?[0..len] });
}

fn jsValToU32(ctx: *JSContext, val: JSValue): u32 {
    let f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &f, val) < 0) {
        sdClearExc(ctx);
        return 0;
    }
    if (std.math.isNan(f) || std.math.isInf(f) || f == 0.0) return 0;
    const trunc = @trunc(f);
    const mod_val = @mod(trunc, 4294967296.0);
    const pos_val = if (mod_val < 0.0) mod_val + 4294967296.0 else mod_val;
    return @as(u32, @intFromFloat(pos_val));
}

fn wmGet(ctx: *JSContext, state: *ElementStyleDirState, key: JSValue): JSValue {
    if (!JS_IsFunction(ctx, state.wm_get) || state.style_target_wm.tag != JS_TAG_OBJECT) return jsUndefined();
    let args: [1]JSValue = [key];
    const res = JS_Call(ctx, state.wm_get, state.style_target_wm, 1, &args);
    if (jsIsException(res)) {
        sdClearExc(ctx);
        return jsUndefined();
    }
    return res;
}

fn wmSet(ctx: *JSContext, state: *ElementStyleDirState, key: JSValue, val: JSValue) {
    if (!JS_IsFunction(ctx, state.wm_set) || state.style_target_wm.tag != JS_TAG_OBJECT) return;
    let args: [2]JSValue = [key, val];
    const res = JS_Call(ctx, state.wm_set, state.style_target_wm, 2, &args);
    if (jsIsException(res)) {
        sdClearExc(ctx);
        return;
    }
    JS_FreeValue(ctx, res);
}

fn sdGetOrCreateStyleBaseUrlMap(ctx: *JSContext): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const existing = JS_GetPropertyStr(ctx, global, "__capsurf_styleAttrBaseURLMap");
    if (!jsIsException(existing) && isTruthyObj(existing)) return existing;
    if (jsIsException(existing)) sdClearExc(ctx) else JS_FreeValue(ctx, existing);
    const wm_ctor = JS_GetPropertyStr(ctx, global, "WeakMap");
    defer JS_FreeValue(ctx, wm_ctor);
    if (!JS_IsFunction(ctx, wm_ctor)) return jsUndefined();
    let dummy: [1]JSValue = [jsUndefined()];
    const wm = unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(wm)) {
        sdClearExc(ctx);
        return jsUndefined();
    }
    * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_styleAttrBaseURLMap", JS_DupValue(ctx, wm), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    return wm;
}

fn sdGetStyleAttrBaseURL(ctx: *JSContext, el: JSValue): JSValue {
    if (!isTruthyObj(el)) return jsUndefined();
    const wm = sdGetOrCreateStyleBaseUrlMap(ctx);
    defer JS_FreeValue(ctx, wm);
    if (!isTruthyObj(wm)) return jsUndefined();
    const get_fn = JS_GetPropertyStr(ctx, wm, "get");
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return jsUndefined();
    let args: [1]JSValue = [el];
    const r = unsafe { JS_Call(ctx, get_fn, wm, 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) {
        sdClearExc(ctx);
        return jsUndefined();
    }
    return r;
}

fn sdSetStyleAttrBaseURL(ctx: *JSContext, el: JSValue, val: JSValue) {
    if (!isTruthyObj(el)) return;
    const wm = sdGetOrCreateStyleBaseUrlMap(ctx);
    defer JS_FreeValue(ctx, wm);
    if (!isTruthyObj(wm)) return;
    const set_fn = JS_GetPropertyStr(ctx, wm, "set");
    defer JS_FreeValue(ctx, set_fn);
    if (!JS_IsFunction(ctx, set_fn)) return;
    let args: [2]JSValue = [el, val];
    const r = unsafe { JS_Call(ctx, set_fn, wm, 2, @ptrCast(&args[0])) };
    if (jsIsException(r)) sdClearExc(ctx) else JS_FreeValue(ctx, r);
}

fn getStyleBaseURL(ctx: *JSContext, el: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    if (isTruthyObj(el)) {
        const owner_doc = JS_GetPropertyStr(ctx, el, "ownerDocument");
        if (jsIsException(owner_doc)) {
            sdClearExc(ctx);
        } else {
            defer JS_FreeValue(ctx, owner_doc);
            if (isTruthyObj(owner_doc)) {
                const base_uri = JS_GetPropertyStr(ctx, owner_doc, "baseURI");
                if (jsIsException(base_uri)) {
                    sdClearExc(ctx);
                } else {
                    defer JS_FreeValue(ctx, base_uri);
                    if (JS_ToBool(ctx, base_uri) > 0) {
                        return toJsStringVal(ctx, base_uri);
                    }
                }
            }
        }
    }

    const doc = JS_GetPropertyStr(ctx, global, "document");
    if (jsIsException(doc)) {
        sdClearExc(ctx);
    } else {
        defer JS_FreeValue(ctx, doc);
        if (isTruthyObj(doc)) {
            const base_uri = JS_GetPropertyStr(ctx, doc, "baseURI");
            if (jsIsException(base_uri)) {
                sdClearExc(ctx);
            } else {
                defer JS_FreeValue(ctx, base_uri);
                if (JS_ToBool(ctx, base_uri) > 0) {
                    return toJsStringVal(ctx, base_uri);
                }
            }
        }
    }

    const loc = JS_GetPropertyStr(ctx, global, "location");
    if (jsIsException(loc)) {
        sdClearExc(ctx);
    } else {
        defer JS_FreeValue(ctx, loc);
        if (isTruthyObj(loc)) {
            const href = JS_GetPropertyStr(ctx, loc, "href");
            if (jsIsException(href)) {
                sdClearExc(ctx);
            } else {
                defer JS_FreeValue(ctx, href);
                if (JS_ToBool(ctx, href) > 0) {
                    return toJsStringVal(ctx, href);
                }
            }
        }
    }

    return jsNewString(ctx, "");
}

fn elStyleRaw(ctx: *JSContext, el: JSValue): JSValue {
    if (!isTruthyObj(el)) return jsNewString(ctx, "");
    const cascade_v = JS_GetPropertyStr(ctx, el, "_styleCascadeText");
    if (!jsIsException(cascade_v)) {
        if (cascade_v.tag == JS_TAG_STRING && JS_ToBool(ctx, cascade_v) > 0) {
            return cascade_v;
        }
        JS_FreeValue(ctx, cascade_v);
    } else {
        sdClearExc(ctx);
    }
    const get_attr = JS_GetPropertyStr(ctx, el, "getAttribute");
    if (jsIsException(get_attr)) {
        sdClearExc(ctx);
        return jsNewString(ctx, "");
    }
    defer JS_FreeValue(ctx, get_attr);
    if (!JS_IsFunction(ctx, get_attr)) return jsNewString(ctx, "");
    let args: [1]JSValue = [jsNewString(ctx, "style")];
    defer JS_FreeValue(ctx, args[0]);
    const res = JS_Call(ctx, get_attr, el, 1, &args);
    if (jsIsException(res)) {
        sdClearExc(ctx);
        return jsNewString(ctx, "");
    }
    if (JS_ToBool(ctx, res) <= 0) {
        JS_FreeValue(ctx, res);
        return jsNewString(ctx, "");
    }
    if (res.tag == JS_TAG_STRING) return res;
    defer JS_FreeValue(ctx, res);
    return toJsStringVal(ctx, res);
}

fn commitStyleUpdate(ctx: *JSContext, el: JSValue, css_text: JSValue, display_none_state: i32, cascade_text: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const snap_fn = JS_GetPropertyStr(ctx, global, "__capsurf_ensureBeforeChangeSnapshot");
    if (!jsIsException(snap_fn)) {
        if (JS_IsFunction(ctx, snap_fn)) {
            let sargs: [1]JSValue = [el];
            const sres = JS_Call(ctx, snap_fn, global, 1, &sargs);
            JS_FreeValue(ctx, sres);
        }
        JS_FreeValue(ctx, snap_fn);
    } else {
        sdClearExc(ctx);
    }

    const set_attr = JS_GetPropertyStr(ctx, el, "setAttribute");
    if (!jsIsException(set_attr)) {
        if (JS_IsFunction(ctx, set_attr)) {
            const val_arg = if (JS_ToBool(ctx, css_text) > 0) JS_DupValue(ctx, css_text) else jsNewString(ctx, "");
            let args: [2]JSValue = [jsNewString(ctx, "style"), val_arg];
            const res = JS_Call(ctx, set_attr, el, 2, &args);
            JS_FreeValue(ctx, args[0]);
            JS_FreeValue(ctx, args[1]);
            JS_FreeValue(ctx, res);
        }
        JS_FreeValue(ctx, set_attr);
    } else {
        sdClearExc(ctx);
    }

    if (display_none_state == 1) {
        * = JS_SetPropertyStr(ctx, el, "_displayNone", jsBool(true));
    } else if (display_none_state == 0) {
        * = JS_SetPropertyStr(ctx, el, "_displayNone", jsBool(false));
    }
    if (cascade_text.tag == JS_TAG_STRING && JS_ToBool(ctx, cascade_text) > 0) {
        * = JS_SetPropertyStr(ctx, el, "_styleCascadeText", JS_DupValue(ctx, cascade_text));
    } else {
        * = JS_SetPropertyStr(ctx, el, "_styleCascadeText", jsUndefined());
    }
}

fn containsUrlCallCI(s: []const u8): bool {
    if (s.len < 4) return false;
    let i: usize = 0;
    while (i + 4 <= s.len) : (i += 1) {
        if ((s[i] == 'u' || s[i] == 'U') &&
            (s[i + 1] == 'r' || s[i + 1] == 'R') &&
            (s[i + 2] == 'l' || s[i + 2] == 'L') &&
            s[i + 3] == '(')
        {
            return true;
        }
    }
    return false;
}

fn maybeUpdateStyleAttrBaseUrlForVal(ctx: *JSContext, element: JSValue, val_str: JSValue) {
    if (!isTruthyObj(element)) return;
    let vlen: usize = 0;
    const vptr = JS_ToCStringLen2(ctx, &vlen, val_str, 0);
    if (vptr == null) return;
    const has_url = containsUrlCallCI(unsafe { vptr.?[0..vlen] });
    JS_FreeCString(ctx, vptr);
    if (has_url) {
        const base_url = getStyleBaseURL(ctx, element);
        sdSetStyleAttrBaseURL(ctx, element, base_url);
        JS_FreeValue(ctx, base_url);
        * = JS_SetPropertyStr(ctx, element, "_liveComputedCache", jsUndefined());
    }
}

fn sdIsAsciiWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0c';
}

fn sdSwCssImageOpts(prop_name: []const u8): ([]const u8)? {
    if (std.mem.eql(u8, prop_name, "background-image") || std.mem.eql(u8, prop_name, "backgroundImage")) {
        return "{\"mode\":\"no-cors\",\"credentials\":\"include\",\"destination\":\"image\"}";
    }
    if (std.mem.eql(u8, prop_name, "shape-outside") || std.mem.eql(u8, prop_name, "shapeOutside")) {
        return "{\"mode\":\"cors\",\"credentials\":\"same-origin\",\"destination\":\"image\"}";
    }
    return null;
}

fn sdSwReadControllerWidFromObj(ctx: *JSContext, obj: JSValue): i32 {
    if (obj.tag != JS_TAG_OBJECT || jsIsNull(obj)) return 0;

    let sw_wid: i32 = 0;
    const cwid_v = JS_GetPropertyStr(ctx, obj, "__capsurf_sw_controller_wid");
    if (jsIsException(cwid_v)) {
        sdClearExc(ctx);
    } else {
        defer JS_FreeValue(ctx, cwid_v);
        if (!jsIsUndefined(cwid_v) && !jsIsNull(cwid_v)) {
            let cwid_f: f64 = 0.0;
            if (JS_ToFloat64(ctx, &cwid_f, cwid_v) == 0 && cwid_f > 0.0) {
                sw_wid = @as(i32, @intFromFloat(cwid_f));
            }
        }
    }
    if (sw_wid > 0) return sw_wid;

    const nav_v = JS_GetPropertyStr(ctx, obj, "navigator");
    if (jsIsException(nav_v)) {
        sdClearExc(ctx);
        return 0;
    }
    defer JS_FreeValue(ctx, nav_v);
    if (nav_v.tag != JS_TAG_OBJECT || jsIsNull(nav_v)) return 0;

    const swc_v = JS_GetPropertyStr(ctx, nav_v, "serviceWorker");
    if (jsIsException(swc_v)) {
        sdClearExc(ctx);
        return 0;
    }
    defer JS_FreeValue(ctx, swc_v);
    if (swc_v.tag != JS_TAG_OBJECT || jsIsNull(swc_v)) return 0;

    const ctrl_v = JS_GetPropertyStr(ctx, swc_v, "controller");
    if (jsIsException(ctrl_v)) {
        sdClearExc(ctx);
        return 0;
    }
    defer JS_FreeValue(ctx, ctrl_v);
    if (ctrl_v.tag != JS_TAG_OBJECT || jsIsNull(ctrl_v)) return 0;

    const wid_v = JS_GetPropertyStr(ctx, ctrl_v, "_sw_worker_id");
    if (jsIsException(wid_v)) {
        sdClearExc(ctx);
        return 0;
    }
    defer JS_FreeValue(ctx, wid_v);
    if (!jsIsUndefined(wid_v) && !jsIsNull(wid_v)) {
        let wid_f: f64 = 0.0;
        if (JS_ToFloat64(ctx, &wid_f, wid_v) == 0 && wid_f > 0.0) {
            sw_wid = @as(i32, @intFromFloat(wid_f));
        }
    }
    return sw_wid;
}

fn sdResolveSwCssUrl(ctx: *JSContext, global: JSValue, raw_url: []const u8, base_url: JSValue): JSValue {
    const raw_v = jsNewString(ctx, raw_url);
    const url_ctor = JS_GetPropertyStr(ctx, global, "URL");
    if (jsIsException(url_ctor)) {
        sdClearExc(ctx);
        return raw_v;
    }
    defer JS_FreeValue(ctx, url_ctor);
    if (JS_IsFunction(ctx, url_ctor)) {
        let has_base = false;
        if (base_url.tag == JS_TAG_STRING && JS_ToBool(ctx, base_url) > 0) {
            has_base = true;
        }
        let uargs: [2]JSValue = [raw_v, if (has_base) base_url else jsUndefined()];
        const uargc: i32 = if (has_base) 2 else 1;
        const uobj = JS_CallConstructor(ctx, url_ctor, uargc, &uargs);
        if (jsIsException(uobj)) {
            sdClearExc(ctx);
        } else {
            defer JS_FreeValue(ctx, uobj);
            const href_v = JS_GetPropertyStr(ctx, uobj, "href");
            if (jsIsException(href_v)) {
                sdClearExc(ctx);
            } else if (href_v.tag == JS_TAG_STRING && JS_ToBool(ctx, href_v) > 0) {
                JS_FreeValue(ctx, raw_v);
                return href_v;
            } else {
                JS_FreeValue(ctx, href_v);
            }
        }
    }
    return raw_v;
}

fn maybeTriggerSwCssImageFetch(ctx: *JSContext, element: JSValue, prop_name: []const u8, val_str: JSValue) {
    const opts_json = sdSwCssImageOpts(prop_name) ?? return;
    if (!isTruthyObj(element)) return;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let owner_win = jsUndefined();
    let has_owner_win = false;
    const owner_doc = JS_GetPropertyStr(ctx, element, "ownerDocument");
    if (jsIsException(owner_doc)) {
        sdClearExc(ctx);
    } else {
        if (isTruthyObj(owner_doc)) {
            const ow = JS_GetPropertyStr(ctx, owner_doc, "defaultView");
            if (jsIsException(ow)) {
                sdClearExc(ctx);
            } else {
                owner_win = ow;
                has_owner_win = isTruthyObj(owner_win);
            }
        }
        JS_FreeValue(ctx, owner_doc);
    }
    defer JS_FreeValue(ctx, owner_win);

    let sw_wid: i32 = 0;
    if (has_owner_win) {
        sw_wid = sdSwReadControllerWidFromObj(ctx, owner_win);
    }
    if (sw_wid <= 0) {
        sw_wid = sdSwReadControllerWidFromObj(ctx, global);
    }
    if (sw_wid <= 0) return;

    const sw_fn = JS_GetPropertyStr(ctx, global, "__capsurf_sw_host_fetch");
    if (jsIsException(sw_fn)) {
        sdClearExc(ctx);
        return;
    }
    defer JS_FreeValue(ctx, sw_fn);
    if (!JS_IsFunction(ctx, sw_fn)) return;

    let vlen: usize = 0;
    const vptr = JS_ToCStringLen2(ctx, &vlen, val_str, 0);
    if (vptr == null) {
        sdClearExc(ctx);
        return;
    }
    defer JS_FreeCString(ctx, vptr);
    const s = unsafe { vptr.?[0..vlen] };
    if (!containsUrlCallCI(s)) return;

    const base_url = getStyleBaseURL(ctx, element);
    defer JS_FreeValue(ctx, base_url);

    let cid_v = jsUndefined();
    let has_cid = false;
    if (has_owner_win) {
        const wcid_v = JS_GetPropertyStr(ctx, owner_win, "__capsurf_sw_client_id");
        if (jsIsException(wcid_v)) {
            sdClearExc(ctx);
        } else if (wcid_v.tag == JS_TAG_STRING && JS_ToBool(ctx, wcid_v) > 0) {
            cid_v = wcid_v;
            has_cid = true;
        } else {
            JS_FreeValue(ctx, wcid_v);
        }
    }
    if (!has_cid) {
        const gcid_v = JS_GetPropertyStr(ctx, global, "__capsurf_sw_client_id");
        if (jsIsException(gcid_v)) {
            sdClearExc(ctx);
        } else if (gcid_v.tag == JS_TAG_STRING) {
            cid_v = gcid_v;
            has_cid = true;
        } else {
            JS_FreeValue(ctx, gcid_v);
        }
    }
    if (!has_cid) {
        cid_v = jsNewString(ctx, "");
    }
    defer JS_FreeValue(ctx, cid_v);

    let i: usize = 0;
    while (i + 4 <= s.len) {
        if ((s[i] == 'u' || s[i] == 'U') &&
            (s[i + 1] == 'r' || s[i + 1] == 'R') &&
            (s[i + 2] == 'l' || s[i + 2] == 'L') &&
            s[i + 3] == '(')
        {
            let j: usize = i + 4;
            while (j < s.len && sdIsAsciiWs(s[j])) : (j += 1) {}
            if (j >= s.len) break;

            let quote: u8 = 0;
            if (s[j] == '\'' || s[j] == '"') {
                quote = s[j];
                j += 1;
            }
            const start = j;
            if (quote != 0) {
                while (j < s.len && s[j] != quote) : (j += 1) {}
            } else {
                while (j < s.len && s[j] != ')') : (j += 1) {}
            }
            let end = j;
            if (quote == 0) {
                while (end > start && sdIsAsciiWs(s[end - 1])) : (end -= 1) {}
            }
            if (end > start) {
                const raw_url = s[start..end];
                const abs_url_v = sdResolveSwCssUrl(ctx, global, raw_url, base_url);
                const method_v = jsNewString(ctx, "GET");
                const hdrs_v = jsNewString(ctx, "{}");
                const opts_v = jsNewString(ctx, opts_json);
                let sw_args: [6]JSValue = [jsInt(sw_wid), abs_url_v, method_v, hdrs_v, cid_v, opts_v];
                const sw_prom = JS_Call(ctx, sw_fn, global, 6, &sw_args);
                JS_FreeValue(ctx, abs_url_v);
                JS_FreeValue(ctx, method_v);
                JS_FreeValue(ctx, hdrs_v);
                JS_FreeValue(ctx, opts_v);
                if (jsIsException(sw_prom)) {
                    sdClearExc(ctx);
                } else {
                    JS_FreeValue(ctx, sw_prom);
                }
            }
            i = if (j < s.len) j + 1 else s.len;
        } else {
            i += 1;
        }
    }
}

fn callGlobalHelper(ctx: *JSContext, name: [*:0]const u8, argc: i32, argv: [*]const JSValue!): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const f = JS_GetPropertyStr(ctx, global, name);
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return jsUndefined();
    return JS_Call(ctx, f, global, argc, argv);
}

@c fn qjs_inline_style_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const state = getStyleDirState(ctx) ?? return jsNewString(ctx, "");
    const element = wmGet(ctx, state, this_val);
    defer JS_FreeValue(ctx, element);
    if (JS_ToBool(ctx, element) <= 0) return jsNewString(ctx, "");
    const raw = elStyleRaw(ctx, element);
    defer JS_FreeValue(ctx, raw);
    const idx_val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const u_idx = jsValToU32(ctx, idx_val);
    let args: [2]JSValue = [raw, jsFloat(@as(f64, @floatFromInt(u_idx)))];
    return callGlobalHelper(ctx, "__capsurf_style_item", 2, &args);
}

@c fn qjs_inline_style_get_prop_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const state = getStyleDirState(ctx) ?? return jsNewString(ctx, "");
    const element = wmGet(ctx, state, this_val);
    defer JS_FreeValue(ctx, element);
    if (JS_ToBool(ctx, element) <= 0) return jsNewString(ctx, "");
    const raw = elStyleRaw(ctx, element);
    defer JS_FreeValue(ctx, raw);
    const p_str = toJsStringVal(ctx, if (argc > 0) unsafe { argv[0] } else jsUndefined());
    defer JS_FreeValue(ctx, p_str);
    let args: [3]JSValue = [raw, p_str, jsBool(false)];
    return callGlobalHelper(ctx, "__capsurf_style_get_prop", 3, &args);
}

@c fn qjs_inline_style_get_priority(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const state = getStyleDirState(ctx) ?? return jsNewString(ctx, "");
    const element = wmGet(ctx, state, this_val);
    defer JS_FreeValue(ctx, element);
    if (JS_ToBool(ctx, element) <= 0) return jsNewString(ctx, "");
    const raw = elStyleRaw(ctx, element);
    defer JS_FreeValue(ctx, raw);
    const p_str = toJsStringVal(ctx, if (argc > 0) unsafe { argv[0] } else jsUndefined());
    defer JS_FreeValue(ctx, p_str);
    let args: [2]JSValue = [raw, p_str];
    return callGlobalHelper(ctx, "__capsurf_style_get_priority", 2, &args);
}

@c fn qjs_inline_style_set_property(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const state = getStyleDirState(ctx) ?? return jsUndefined();
    const element = wmGet(ctx, state, this_val);
    defer JS_FreeValue(ctx, element);
    if (JS_ToBool(ctx, element) <= 0) return jsUndefined();
    const raw = elStyleRaw(ctx, element);
    defer JS_FreeValue(ctx, raw);
    const p_str = toJsStringVal(ctx, if (argc > 0) unsafe { argv[0] } else jsUndefined());
    defer JS_FreeValue(ctx, p_str);
    const val_arg = if (argc > 1) unsafe { argv[1] } else jsUndefined();
    const val_str = if (jsIsNull(val_arg) || jsIsUndefined(val_arg)) jsNewString(ctx, "") else toJsStringVal(ctx, val_arg);
    defer JS_FreeValue(ctx, val_str);
    const prio_arg = if (argc > 2) unsafe { argv[2] } else jsUndefined();
    const prio_str = if (jsIsNull(prio_arg) || jsIsUndefined(prio_arg)) jsNewString(ctx, "") else toJsStringVal(ctx, prio_arg);
    defer JS_FreeValue(ctx, prio_str);

    maybeUpdateStyleAttrBaseUrlForVal(ctx, element, val_str);
    {
        let plen: usize = 0;
        const pptr = JS_ToCStringLen2(ctx, &plen, p_str, 0);
        if (pptr != null) {
            maybeTriggerSwCssImageFetch(ctx, element, unsafe { pptr.?[0..plen] }, val_str);
            JS_FreeCString(ctx, pptr);
        } else {
            sdClearExc(ctx);
        }
    }

    let args: [5]JSValue = [raw, p_str, val_str, prio_str, jsBool(false)];
    const res = callGlobalHelper(ctx, "__capsurf_style_set_prop", 5, &args);
    if (jsIsException(res)) return res;
    defer JS_FreeValue(ctx, res);
    if (isTruthyObj(res)) {
        const r0 = JS_GetPropertyUint32(ctx, res, 0);
        const r1 = JS_GetPropertyUint32(ctx, res, 1);
        const r2 = JS_GetPropertyUint32(ctx, res, 2);
        const r3 = JS_GetPropertyUint32(ctx, res, 3);
        defer JS_FreeValue(ctx, r0);
        defer JS_FreeValue(ctx, r1);
        defer JS_FreeValue(ctx, r2);
        defer JS_FreeValue(ctx, r3);
        let r2_int: i32 = -1;
        * = JS_ToInt32(ctx, &r2_int, r2);
        if (JS_ToBool(ctx, r0) > 0) {
            commitStyleUpdate(ctx, element, r1, r2_int, r3);
        } else if (r2_int == 0) {
            * = JS_SetPropertyStr(ctx, element, "_displayNone", jsBool(false));
        }
    }
    return jsUndefined();
}

@c fn qjs_inline_style_remove_property(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const state = getStyleDirState(ctx) ?? return jsNewString(ctx, "");
    const element = wmGet(ctx, state, this_val);
    defer JS_FreeValue(ctx, element);
    if (JS_ToBool(ctx, element) <= 0) return jsNewString(ctx, "");
    const raw = elStyleRaw(ctx, element);
    defer JS_FreeValue(ctx, raw);
    const p_str = toJsStringVal(ctx, if (argc > 0) unsafe { argv[0] } else jsUndefined());
    defer JS_FreeValue(ctx, p_str);

    let args: [2]JSValue = [raw, p_str];
    const res = callGlobalHelper(ctx, "__capsurf_style_remove_prop", 2, &args);
    if (jsIsException(res)) return res;
    defer JS_FreeValue(ctx, res);
    if (isTruthyObj(res)) {
        const r0 = JS_GetPropertyUint32(ctx, res, 0);
        const r1 = JS_GetPropertyUint32(ctx, res, 1);
        const r2 = JS_GetPropertyUint32(ctx, res, 2);
        const r3 = JS_GetPropertyUint32(ctx, res, 3);
        const r4 = JS_GetPropertyUint32(ctx, res, 4);
        defer JS_FreeValue(ctx, r0);
        defer JS_FreeValue(ctx, r2);
        defer JS_FreeValue(ctx, r3);
        defer JS_FreeValue(ctx, r4);
        if (JS_ToBool(ctx, r3) > 0) {
            * = JS_SetPropertyStr(ctx, element, "_displayNone", jsBool(false));
        }
        if (JS_ToBool(ctx, r0) > 0) {
            commitStyleUpdate(ctx, element, r2, -1, r4);
        }
        return r1;
    }
    return jsNewString(ctx, "");
}

fn isStyleDeclMember(s: []const u8): bool {
    return std.mem.eql(u8, s, "cssText") ||
        std.mem.eql(u8, s, "length") ||
        std.mem.eql(u8, s, "parentRule") ||
        std.mem.eql(u8, s, "item") ||
        std.mem.eql(u8, s, "setProperty") ||
        std.mem.eql(u8, s, "getPropertyValue") ||
        std.mem.eql(u8, s, "getPropertyPriority") ||
        std.mem.eql(u8, s, "removeProperty");
}

fn isInlineStyleMethodName(s: []const u8): bool {
    return std.mem.eql(u8, s, "item") ||
        std.mem.eql(u8, s, "getPropertyValue") ||
        std.mem.eql(u8, s, "getPropertyPriority") ||
        std.mem.eql(u8, s, "setProperty") ||
        std.mem.eql(u8, s, "removeProperty");
}

fn asciiLowerChar(c: u8): u8 {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

fn isAsciiSpaceChar(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0c';
}

fn isWordChar(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

fn eqlAsciiIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (asciiLowerChar(a[i]) != asciiLowerChar(b[i])) return false;
    }
    return true;
}

// Equivalent to /(?:^|;)\s*display\s*:\s*none\b/i.test(str)
fn hasDisplayNoneDecl(s: []const u8): bool {
    let i: usize = 0;
    while (i <= s.len) {
        let j = i;
        while (j < s.len && isAsciiSpaceChar(s[j])) : (j += 1) {}
        if (j + 7 <= s.len && eqlAsciiIgnoreCase(s[j..j + 7], "display")) {
            let k = j + 7;
            while (k < s.len && isAsciiSpaceChar(s[k])) : (k += 1) {}
            if (k < s.len && s[k] == ':') {
                k += 1;
                while (k < s.len && isAsciiSpaceChar(s[k])) : (k += 1) {}
                if (k + 4 <= s.len && eqlAsciiIgnoreCase(s[k..k + 4], "none")) {
                    if (k + 4 == s.len || !isWordChar(s[k + 4])) return true;
                }
            }
        }
        while (i < s.len && s[i] != ';') : (i += 1) {}
        if (i >= s.len) break;
        i += 1;
    }
    return false;
}

fn reflectHasProp(ctx: *JSContext, state: *ElementStyleDirState, target: JSValue, prop: JSValue): bool {
    if (!JS_IsFunction(ctx, state.reflect_has)) return false;
    let args: [2]JSValue = [target, prop];
    const res = JS_Call(ctx, state.reflect_has, jsUndefined(), 2, &args);
    if (jsIsException(res)) {
        sdClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, res);
    return JS_ToBool(ctx, res) > 0;
}

@c fn qjs_style_proxy_get(ctx: *JSContext, _this: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 2) return jsUndefined();
    const target = unsafe { argv[0] };
    const prop = unsafe { argv[1] };
    const state = getStyleDirState(ctx) ?? return jsUndefined();
    const element = wmGet(ctx, state, target);
    defer JS_FreeValue(ctx, element);

    if (prop.tag == JS_TAG_SYMBOL_VAL) {
        if (isSameJSObj(prop, state.symbol_iterator)) {
            const raw = elStyleRaw(ctx, element);
            defer JS_FreeValue(ctx, raw);
            let kargs: [1]JSValue = [raw];
            const keys = callGlobalHelper(ctx, "__capsurf_style_keys", 1, &kargs);
            if (jsIsException(keys)) return keys;
            defer JS_FreeValue(ctx, keys);
            if (JS_IsFunction(ctx, state.iter_helper_fn)) {
                let iargs: [1]JSValue = [keys];
                return JS_Call(ctx, state.iter_helper_fn, jsUndefined(), 1, &iargs);
            }
            return jsUndefined();
        }
        const atom = JS_ValueToAtom(ctx, prop);
        const res = JS_GetProperty(ctx, target, atom);
        JS_FreeAtom(ctx, atom);
        return res;
    }

    if (prop.tag != JS_TAG_STRING) return jsUndefined();

    let plen: usize = 0;
    const pptr = JS_ToCStringLen2(ctx, &plen, prop, 0);
    if (pptr == null) {
        sdClearExc(ctx);
        return jsUndefined();
    }
    defer JS_FreeCString(ctx, pptr);
    const p = unsafe { pptr.?[0..plen] };

    if (std.mem.eql(u8, p, "cssText")) {
        const g_obj = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g_obj);
        const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g_obj, "Object") };
        defer JS_FreeValue(ctx, obj_ctor);
        const gopd = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor") };
        defer JS_FreeValue(ctx, gopd);
        if (JS_IsFunction(ctx, gopd)) {
            let ga: [2]JSValue = [target, prop];
            const own_desc = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&ga[0])) };
            if (!jsIsException(own_desc) && own_desc.tag == JS_TAG_OBJECT) {
                defer JS_FreeValue(ctx, own_desc);
                const own_get = unsafe { JS_GetPropertyStr(ctx, own_desc, "get") };
                if (JS_IsFunction(ctx, own_get)) {
                    defer JS_FreeValue(ctx, own_get);
                    const recv = if (argc >= 3) unsafe { argv[2] } else target;
                    let empty_a: [1]JSValue = [jsUndefined()];
                    return unsafe { JS_Call(ctx, own_get, recv, 0, @ptrCast(&empty_a[0])) };
                }
                JS_FreeValue(ctx, own_get);
                const own_set = unsafe { JS_GetPropertyStr(ctx, own_desc, "set") };
                const is_acc = JS_IsFunction(ctx, own_set);
                JS_FreeValue(ctx, own_set);
                if (is_acc) return jsUndefined();
                return unsafe { JS_GetPropertyStr(ctx, own_desc, "value") };
            }
            if (jsIsException(own_desc)) sdClearExc(ctx) else JS_FreeValue(ctx, own_desc);
        }
        const raw = elStyleRaw(ctx, element);
        defer JS_FreeValue(ctx, raw);
        let args: [1]JSValue = [raw];
        return callGlobalHelper(ctx, "__capsurf_style_format", 1, &args);
    }
    if (std.mem.eql(u8, p, "length")) {
        const raw = elStyleRaw(ctx, element);
        defer JS_FreeValue(ctx, raw);
        let args: [1]JSValue = [raw];
        return callGlobalHelper(ctx, "__capsurf_style_length", 1, &args);
    }
    if (std.mem.eql(u8, p, "parentRule")) {
        return jsNull();
    }
    if (isInlineStyleMethodName(p)) {
        const atom = JS_ValueToAtom(ctx, prop);
        const m = JS_GetProperty(ctx, state.inline_style_methods, atom);
        JS_FreeAtom(ctx, atom);
        return m;
    }
    if (reflectHasProp(ctx, state, target, prop)) {
        const atom = JS_ValueToAtom(ctx, prop);
        const v = JS_GetProperty(ctx, target, atom);
        JS_FreeAtom(ctx, atom);
        return v;
    }

    const raw = elStyleRaw(ctx, element);
    defer JS_FreeValue(ctx, raw);
    let args: [3]JSValue = [raw, prop, jsBool(true)];
    return callGlobalHelper(ctx, "__capsurf_style_get_prop", 3, &args);
}

@c fn qjs_style_proxy_set(ctx: *JSContext, _this: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 3) return jsBool(true);
    const target = unsafe { argv[0] };
    const prop = unsafe { argv[1] };
    const value = unsafe { argv[2] };
    const state = getStyleDirState(ctx) ?? return jsBool(true);
    const element = wmGet(ctx, state, target);
    defer JS_FreeValue(ctx, element);

    if (prop.tag == JS_TAG_SYMBOL_VAL) {
        if (JS_IsFunction(ctx, state.reflect_set)) {
            let sargs: [3]JSValue = [target, prop, value];
            const sres = JS_Call(ctx, state.reflect_set, jsUndefined(), 3, &sargs);
            JS_FreeValue(ctx, sres);
        }
        return jsBool(true);
    }
    if (prop.tag != JS_TAG_STRING) return jsBool(true);

    let plen: usize = 0;
    const pptr = JS_ToCStringLen2(ctx, &plen, prop, 0);
    if (pptr == null) {
        sdClearExc(ctx);
        return jsBool(true);
    }
    defer JS_FreeCString(ctx, pptr);
    const p = unsafe { pptr.?[0..plen] };

    if (std.mem.eql(u8, p, "cssText")) {
        const g_obj = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g_obj);
        const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g_obj, "Object") };
        defer JS_FreeValue(ctx, obj_ctor);
        const gopd = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor") };
        defer JS_FreeValue(ctx, gopd);
        if (JS_IsFunction(ctx, gopd)) {
            let ga: [2]JSValue = [target, prop];
            const own_desc = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&ga[0])) };
            if (!jsIsException(own_desc) && own_desc.tag == JS_TAG_OBJECT) {
                defer JS_FreeValue(ctx, own_desc);
                const own_set = unsafe { JS_GetPropertyStr(ctx, own_desc, "set") };
                if (JS_IsFunction(ctx, own_set)) {
                    defer JS_FreeValue(ctx, own_set);
                    const recv = if (argc >= 4) unsafe { argv[3] } else target;
                    let sa: [1]JSValue = [value];
                    const sr = unsafe { JS_Call(ctx, own_set, recv, 1, @ptrCast(&sa[0])) };
                    if (jsIsException(sr)) return sr;
                    JS_FreeValue(ctx, sr);
                    return jsBool(true);
                }
                JS_FreeValue(ctx, own_set);
                const own_get = unsafe { JS_GetPropertyStr(ctx, own_desc, "get") };
                const is_acc = JS_IsFunction(ctx, own_get);
                JS_FreeValue(ctx, own_get);
                if (is_acc) return jsBool(false);
                const wr = unsafe { JS_GetPropertyStr(ctx, own_desc, "writable") };
                const is_wr = JS_ToBool(ctx, wr) > 0;
                JS_FreeValue(ctx, wr);
                if (!is_wr) return jsBool(false);
                * = JS_SetPropertyStr(ctx, target, "cssText", JS_DupValue(ctx, value));
                return jsBool(true);
            }
            if (jsIsException(own_desc)) sdClearExc(ctx) else JS_FreeValue(ctx, own_desc);
        }
        return sdSetCssTextOnElement(ctx, element, value);
    }

    const raw = elStyleRaw(ctx, element);
    defer JS_FreeValue(ctx, raw);
    const val_str = if (jsIsNull(value) || jsIsUndefined(value)) jsNewString(ctx, "") else toJsStringVal(ctx, value);
    defer JS_FreeValue(ctx, val_str);
    const empty_prio = jsNewString(ctx, "");
    defer JS_FreeValue(ctx, empty_prio);

    maybeUpdateStyleAttrBaseUrlForVal(ctx, element, val_str);
    maybeTriggerSwCssImageFetch(ctx, element, p, val_str);

    let args: [5]JSValue = [raw, prop, val_str, empty_prio, jsBool(true)];
    const res = callGlobalHelper(ctx, "__capsurf_style_set_prop", 5, &args);
    if (jsIsException(res)) return res;
    defer JS_FreeValue(ctx, res);
    if (isTruthyObj(res)) {
        const r0 = JS_GetPropertyUint32(ctx, res, 0);
        const r1 = JS_GetPropertyUint32(ctx, res, 1);
        const r2 = JS_GetPropertyUint32(ctx, res, 2);
        const r3 = JS_GetPropertyUint32(ctx, res, 3);
        defer JS_FreeValue(ctx, r0);
        defer JS_FreeValue(ctx, r1);
        defer JS_FreeValue(ctx, r2);
        defer JS_FreeValue(ctx, r3);
        let r2_int: i32 = -1;
        * = JS_ToInt32(ctx, &r2_int, r2);
        if (JS_ToBool(ctx, r0) > 0) {
            commitStyleUpdate(ctx, element, r1, r2_int, r3);
        } else if (r2_int == 0) {
            * = JS_SetPropertyStr(ctx, element, "_displayNone", jsBool(false));
        }
    }
    return jsBool(true);
}

fn hasPrefixStr(s: []const u8, pfx: []const u8): bool {
    if (s.len < pfx.len) return false;
    return std.mem.eql(u8, s[0..pfx.len], pfx);
}

fn containsDash(s: []const u8): bool {
    for (c of s) {
        if (c == '-') return true;
    }
    return false;
}

fn isVendorPrefixedUnsupported(p: []const u8): bool {
    if (hasPrefixStr(p, "--")) return true;
    if (hasPrefixStr(p, "webkit-") || hasPrefixStr(p, "moz-") || hasPrefixStr(p, "ms-") || hasPrefixStr(p, "o-")) return true;
    if (!containsDash(p)) {
        if (p.len >= 4 && hasPrefixStr(p, "moz") && p[3] >= 'A' && p[3] <= 'Z') return true;
        if (p.len >= 3 && hasPrefixStr(p, "ms") && p[2] >= 'A' && p[2] <= 'Z') return true;
        if (p.len >= 2 && hasPrefixStr(p, "o") && p[1] >= 'A' && p[1] <= 'Z') return true;
    }
    return false;
}

fn appendCamelToKebab(buf: []u8, pos_in: usize, s: []const u8, strip_leading_dash: bool): usize {
    let pos = pos_in;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c >= 'A' && c <= 'Z') {
            if (!(strip_leading_dash && i == 0)) {
                if (pos < buf.len) {
                    buf[pos] = '-';
                    pos += 1;
                }
            }
            if (pos < buf.len) {
                buf[pos] = c + 32;
                pos += 1;
            }
        } else {
            if (pos < buf.len) {
                buf[pos] = c;
                pos += 1;
            }
        }
    }
    return pos;
}

@c fn qjs_style_proxy_has(ctx: *JSContext, _this: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 2) return jsBool(false);
    const target = unsafe { argv[0] };
    const prop = unsafe { argv[1] };
    const state = getStyleDirState(ctx) ?? return jsBool(false);

    if (prop.tag == JS_TAG_SYMBOL_VAL) {
        if (isSameJSObj(prop, state.symbol_iterator)) return jsBool(true);
        return jsBool(reflectHasProp(ctx, state, target, prop));
    }

    const p_val = toJsStringVal(ctx, prop);
    defer JS_FreeValue(ctx, p_val);
    let plen: usize = 0;
    const pptr = JS_ToCStringLen2(ctx, &plen, p_val, 0);
    if (pptr == null) return jsBool(false);
    defer JS_FreeCString(ctx, pptr);
    const p = unsafe { pptr.?[0..plen] };

    if (std.mem.eql(u8, p, "cssFloat") || std.mem.eql(u8, p, "float")) return jsBool(true);
    if (isStyleDeclMember(p)) return jsBool(true);
    if (reflectHasProp(ctx, state, target, prop)) return jsBool(true);
    if (isVendorPrefixedUnsupported(p)) return jsBool(false);

    let kbuf: [256]u8 = undefined;
    let klen: usize = 0;
    if (hasPrefixStr(p, "webkit") || hasPrefixStr(p, "Webkit")) {
        const pfx = "-webkit-";
        let j: usize = 0;
        while (j < pfx.len) : (j += 1) {
            kbuf[j] = pfx[j];
        }
        klen = appendCamelToKebab(kbuf[0..], pfx.len, p[6..], true);
    } else if (hasPrefixStr(p, "Moz")) {
        const pfx = "-moz-";
        let j: usize = 0;
        while (j < pfx.len) : (j += 1) {
            kbuf[j] = pfx[j];
        }
        klen = appendCamelToKebab(kbuf[0..], pfx.len, p[3..], true);
    } else {
        klen = appendCamelToKebab(kbuf[0..], 0, p, false);
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const sup_fn = JS_GetPropertyStr(ctx, global, "__capsurf_isCssPropertySupported");
    defer JS_FreeValue(ctx, sup_fn);
    if (!JS_IsFunction(ctx, sup_fn)) return jsBool(false);
    const kjs = jsNewString(ctx, kbuf[0..klen]);
    defer JS_FreeValue(ctx, kjs);
    let sargs: [1]JSValue = [kjs];
    const sres = JS_Call(ctx, sup_fn, global, 1, &sargs);
    if (jsIsException(sres)) {
        sdClearExc(ctx);
        return jsBool(false);
    }
    return sres;
}

@c fn qjs_style_proxy_own_keys(ctx: *JSContext, _this: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return JS_NewArray(ctx);
    const target = unsafe { argv[0] };
    const state = getStyleDirState(ctx) ?? return JS_NewArray(ctx);
    const element = wmGet(ctx, state, target);
    defer JS_FreeValue(ctx, element);

    const raw = elStyleRaw(ctx, element);
    defer JS_FreeValue(ctx, raw);
    let kargs: [1]JSValue = [raw];
    const keys = callGlobalHelper(ctx, "__capsurf_style_keys", 1, &kargs);
    if (jsIsException(keys)) return keys;

    if (!JS_IsFunction(ctx, state.set_ctor) || !JS_IsFunction(ctx, state.reflect_own_keys)) {
        return keys;
    }

    let sargs: [1]JSValue = [keys];
    const seen = unsafe { JS_CallConstructor(ctx, state.set_ctor, 1, @ptrCast(&sargs[0])) };
    if (jsIsException(seen)) {
        sdClearExc(ctx);
        return keys;
    }
    defer JS_FreeValue(ctx, seen);

    let rargs: [1]JSValue = [target];
    const target_keys = JS_Call(ctx, state.reflect_own_keys, jsUndefined(), 1, &rargs);
    if (jsIsException(target_keys)) {
        sdClearExc(ctx);
        return keys;
    }
    defer JS_FreeValue(ctx, target_keys);

    const klen_val = JS_GetPropertyStr(ctx, keys, "length");
    let klen_i: i32 = 0;
    * = JS_ToInt32(ctx, &klen_i, klen_val);
    JS_FreeValue(ctx, klen_val);
    let out_idx: u32 = if (klen_i > 0) @as(u32, @intCast(klen_i)) else 0;

    const tlen_val = JS_GetPropertyStr(ctx, target_keys, "length");
    let tlen_i: i32 = 0;
    * = JS_ToInt32(ctx, &tlen_i, tlen_val);
    JS_FreeValue(ctx, tlen_val);

    let i: u32 = 0;
    const tlen_u: u32 = if (tlen_i > 0) @as(u32, @intCast(tlen_i)) else 0;
    while (i < tlen_u) : (i += 1) {
        const tk = JS_GetPropertyUint32(ctx, target_keys, i);
        defer JS_FreeValue(ctx, tk);
        let hargs: [1]JSValue = [tk];
        const has_res = JS_Call(ctx, state.set_has, seen, 1, &hargs);
        const already = JS_ToBool(ctx, has_res) > 0;
        JS_FreeValue(ctx, has_res);
        if (!already) {
            const add_res = JS_Call(ctx, state.set_add, seen, 1, &hargs);
            JS_FreeValue(ctx, add_res);
            * = JS_SetPropertyUint32(ctx, keys, out_idx, JS_DupValue(ctx, tk));
            out_idx += 1;
        }
    }
    return keys;
}

@c fn qjs_style_proxy_get_own_prop_desc(ctx: *JSContext, _this: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 2) return jsUndefined();
    const target = unsafe { argv[0] };
    const prop = unsafe { argv[1] };
    const state = getStyleDirState(ctx) ?? return jsUndefined();

    if (JS_IsFunction(ctx, state.reflect_get_own_desc)) {
        let rargs: [2]JSValue = [target, prop];
        const own_desc = JS_Call(ctx, state.reflect_get_own_desc, jsUndefined(), 2, &rargs);
        if (jsIsException(own_desc)) return own_desc;
        if (JS_ToBool(ctx, own_desc) > 0) return own_desc;
        JS_FreeValue(ctx, own_desc);
    }

    if (prop.tag == JS_TAG_STRING) {
        const element = wmGet(ctx, state, target);
        defer JS_FreeValue(ctx, element);
        const raw = elStyleRaw(ctx, element);
        defer JS_FreeValue(ctx, raw);
        let dargs: [2]JSValue = [raw, prop];
        const val = callGlobalHelper(ctx, "__capsurf_style_get_desc", 2, &dargs);
        if (jsIsException(val)) return val;
        if (!jsIsNull(val)) {
            const desc = JS_NewObject(ctx);
            * = JS_SetPropertyStr(ctx, desc, "value", val);
            * = JS_SetPropertyStr(ctx, desc, "writable", jsBool(true));
            * = JS_SetPropertyStr(ctx, desc, "enumerable", jsBool(true));
            * = JS_SetPropertyStr(ctx, desc, "configurable", jsBool(true));
            return desc;
        }
        JS_FreeValue(ctx, val);
    }
    return jsUndefined();
}

@c fn qjs_style_proxy_prevent_extensions(_ctx: *JSContext, _this: JSValue, _argc: i32, _argv: [*]const JSValue!): JSValue {
    return jsBool(false);
}

fn sdSetCssTextOnElement(ctx: *JSContext, element: JSValue, value: JSValue): JSValue {
    const val_str = toJsStringVal(ctx, value);
    defer JS_FreeValue(ctx, val_str);
    if (isTruthyObj(element)) {
        const base_url = getStyleBaseURL(ctx, element);
        sdSetStyleAttrBaseURL(ctx, element, base_url);
        JS_FreeValue(ctx, base_url);
    }
    let fargs: [1]JSValue = [val_str];
    const formatted = callGlobalHelper(ctx, "__capsurf_style_format", 1, &fargs);
    if (jsIsException(formatted)) return formatted;
    defer JS_FreeValue(ctx, formatted);

    let vlen: usize = 0;
    const vptr = JS_ToCStringLen2(ctx, &vlen, val_str, 0);
    let is_none: i32 = 0;
    if (vptr != null) {
        if (hasDisplayNoneDecl(unsafe { vptr.?[0..vlen] })) is_none = 1;
        JS_FreeCString(ctx, vptr);
    }
    commitStyleUpdate(ctx, element, formatted, is_none, jsUndefined());
    return jsBool(true);
}

@c fn qjs_style_proxy_set_css_text(ctx: *JSContext, _this: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 2) return jsBool(false);
    const target = unsafe { argv[0] };
    const value = unsafe { argv[1] };
    const state = getStyleDirState(ctx) ?? return jsBool(false);
    const element = wmGet(ctx, state, target);
    defer JS_FreeValue(ctx, element);
    if (!isTruthyObj(element)) return jsBool(false);
    return sdSetCssTextOnElement(ctx, element, value);
}

@c fn qjs_create_style_proxy(ctx: *JSContext, _this: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const element = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const state = getStyleDirState(ctx) ?? return jsUndefined();

    if (isTruthyObj(element)) {
        const cur_base = sdGetStyleAttrBaseURL(ctx, element);
        const has_base = !jsIsException(cur_base) && JS_ToBool(ctx, cur_base) > 0;
        if (jsIsException(cur_base)) sdClearExc(ctx) else JS_FreeValue(ctx, cur_base);
        if (!has_base) {
            const base_url = getStyleBaseURL(ctx, element);
            sdSetStyleAttrBaseURL(ctx, element, base_url);
            JS_FreeValue(ctx, base_url);
        }
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let proto = jsUndefined();
    const css_decl_ctor = JS_GetPropertyStr(ctx, global, "CSSStyleDeclaration");
    if (!jsIsException(css_decl_ctor)) {
        if (JS_ToBool(ctx, css_decl_ctor) > 0) {
            const p = JS_GetPropertyStr(ctx, css_decl_ctor, "prototype");
            if (!jsIsException(p) && isTruthyObj(p)) {
                proto = p;
            } else {
                if (jsIsException(p)) sdClearExc(ctx) else JS_FreeValue(ctx, p);
            }
        }
        JS_FreeValue(ctx, css_decl_ctor);
    } else {
        sdClearExc(ctx);
    }

    if (!isTruthyObj(proto)) {
        const obj_ctor = JS_GetPropertyStr(ctx, global, "Object");
        if (!jsIsException(obj_ctor)) {
            const p = JS_GetPropertyStr(ctx, obj_ctor, "prototype");
            if (!jsIsException(p)) proto = p else sdClearExc(ctx);
            JS_FreeValue(ctx, obj_ctor);
        } else {
            sdClearExc(ctx);
        }
    }
    defer JS_FreeValue(ctx, proto);

    const decl_target = JS_NewObject(ctx);
    if (isTruthyObj(proto)) {
        * = JS_SetPrototype(ctx, decl_target, proto);
    }
    wmSet(ctx, state, decl_target, element);

    let pargs: [2]JSValue = [decl_target, state.inline_style_proxy_handler];
    const style_proxy = unsafe { JS_CallConstructor(ctx, state.proxy_ctor, 2, @ptrCast(&pargs[0])) };
    JS_FreeValue(ctx, decl_target);
    if (jsIsException(style_proxy)) return style_proxy;

    wmSet(ctx, state, style_proxy, element);

    const lookup = JS_GetPropertyStr(ctx, global, "__capsurf_inlineStyleLookup");
    if (!jsIsException(lookup)) {
        if (isTruthyObj(lookup)) {
            const set_fn = JS_GetPropertyStr(ctx, lookup, "set");
            const get_pv = JS_GetPropertyStr(ctx, state.inline_style_methods, "getPropertyValue");
            if (JS_IsFunction(ctx, set_fn)) {
                let largs: [2]JSValue = [style_proxy, get_pv];
                const lres = JS_Call(ctx, set_fn, lookup, 2, &largs);
                JS_FreeValue(ctx, lres);
            }
            JS_FreeValue(ctx, set_fn);
            JS_FreeValue(ctx, get_pv);
        }
        JS_FreeValue(ctx, lookup);
    } else {
        sdClearExc(ctx);
    }

    return style_proxy;
}

// ============================================================================
// Disabled Element Helpers
// ============================================================================

fn getNodeTypeInt(ctx: *JSContext, node: JSValue): i32 {
    if (!isTruthyObj(node)) return 0;
    const nt = JS_GetPropertyStr(ctx, node, "nodeType");
    if (jsIsException(nt)) {
        sdClearExc(ctx);
        return 0;
    }
    defer JS_FreeValue(ctx, nt);
    let v: i32 = 0;
    if (JS_ToInt32(ctx, &v, nt) < 0) {
        sdClearExc(ctx);
        return 0;
    }
    return v;
}

fn getLowerTag(ctx: *JSContext, el: JSValue, buf: []u8): usize {
    if (!isTruthyObj(el)) return 0;
    let tag_val = JS_GetPropertyStr(ctx, el, "localName");
    if (jsIsException(tag_val)) {
        sdClearExc(ctx);
        tag_val = jsUndefined();
    }
    if (JS_ToBool(ctx, tag_val) <= 0) {
        JS_FreeValue(ctx, tag_val);
        tag_val = JS_GetPropertyStr(ctx, el, "tagName");
        if (jsIsException(tag_val)) {
            sdClearExc(ctx);
            return 0;
        }
    }
    defer JS_FreeValue(ctx, tag_val);
    if (JS_ToBool(ctx, tag_val) <= 0) return 0;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tag_val, 0);
    if (ptr == null) {
        sdClearExc(ctx);
        return 0;
    }
    defer JS_FreeCString(ctx, ptr);
    const raw = unsafe { ptr.?[0..len] };
    const n = if (raw.len < buf.len) raw.len else buf.len;
    let i: usize = 0;
    while (i < n) : (i += 1) {
        buf[i] = asciiLowerChar(raw[i]);
    }
    return n;
}

fn elHasAttr(ctx: *JSContext, el: JSValue, attr: [*:0]const u8): bool {
    if (!isTruthyObj(el)) return false;
    const f = JS_GetPropertyStr(ctx, el, "hasAttribute");
    if (jsIsException(f)) {
        sdClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return false;
    let args: [1]JSValue = [jsNewString(ctx, std.mem.span(attr))];
    defer JS_FreeValue(ctx, args[0]);
    const res = JS_Call(ctx, f, el, 1, &args);
    if (jsIsException(res)) {
        sdClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, res);
    return JS_ToBool(ctx, res) > 0;
}

fn elGetAttrStr(ctx: *JSContext, el: JSValue, attr: [*:0]const u8): JSValue {
    if (!isTruthyObj(el)) return jsNull();
    const f = JS_GetPropertyStr(ctx, el, "getAttribute");
    if (jsIsException(f)) {
        sdClearExc(ctx);
        return jsNull();
    }
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return jsNull();
    let args: [1]JSValue = [jsNewString(ctx, std.mem.span(attr))];
    defer JS_FreeValue(ctx, args[0]);
    const res = JS_Call(ctx, f, el, 1, &args);
    if (jsIsException(res)) {
        sdClearExc(ctx);
        return jsNull();
    }
    return res;
}

fn isElementCanBeDisabledNative(ctx: *JSContext, el: JSValue): bool {
    if (getNodeTypeInt(ctx, el) != 1) return false;
    let buf: [32]u8 = undefined;
    const tag_len = getLowerTag(ctx, el, buf[0..]);
    const tag = buf[0..tag_len];
    if (std.mem.eql(u8, tag, "button") ||
        std.mem.eql(u8, tag, "input") ||
        std.mem.eql(u8, tag, "select") ||
        std.mem.eql(u8, tag, "textarea") ||
        std.mem.eql(u8, tag, "fieldset") ||
        std.mem.eql(u8, tag, "optgroup") ||
        std.mem.eql(u8, tag, "option")) return true;
    if (std.mem.indexOfScalar(u8, tag, '-') != null) {
        const fv = JS_GetPropertyStr(ctx, el, "_capsurf_is_face");
        const is_face = JS_ToBool(ctx, fv) > 0;
        JS_FreeValue(ctx, fv);
        if (is_face) return true;
        const fi = JS_GetPropertyStr(ctx, el, "_capsurf_form_internals");
        const has_fi = fi.tag == JS_TAG_OBJECT;
        JS_FreeValue(ctx, fi);
        return has_fi;
    }
    return false;
}

fn isInFirstLegendOfFieldset(ctx: *JSContext, el: JSValue, fieldset: JSValue): bool {
    let first_legend = jsNull();
    let c = JS_GetPropertyStr(ctx, fieldset, "firstChild");
    if (jsIsException(c)) {
        sdClearExc(ctx);
        return false;
    }
    while (isTruthyObj(c)) {
        if (getNodeTypeInt(ctx, c) == 1) {
            let tbuf: [32]u8 = undefined;
            const ctag_len = getLowerTag(ctx, c, tbuf[0..]);
            const ctag = tbuf[0..ctag_len];
            if (std.mem.eql(u8, ctag, "legend")) {
                first_legend = c;
                break;
            }
        }
        const next = JS_GetPropertyStr(ctx, c, "nextSibling");
        JS_FreeValue(ctx, c);
        if (jsIsException(next)) {
            sdClearExc(ctx);
            c = jsNull();
            break;
        }
        c = next;
    }
    if (!isTruthyObj(first_legend)) {
        JS_FreeValue(ctx, c);
        return false;
    }
    defer JS_FreeValue(ctx, first_legend);

    let cur = JS_DupValue(ctx, el);
    while (isTruthyObj(cur) && !isSameJSObj(cur, fieldset)) {
        if (isSameJSObj(cur, first_legend)) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        const next = JS_GetPropertyStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        if (jsIsException(next)) {
            sdClearExc(ctx);
            return false;
        }
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn isElementActuallyDisabledNative(ctx: *JSContext, el: JSValue): bool {
    if (!isElementCanBeDisabledNative(ctx, el)) return false;
    if (elHasAttr(ctx, el, "disabled")) return true;
    let buf: [32]u8 = undefined;
    const tag_len = getLowerTag(ctx, el, buf[0..]);
    const tag = buf[0..tag_len];

    if (std.mem.eql(u8, tag, "button") || std.mem.eql(u8, tag, "input") ||
        std.mem.eql(u8, tag, "select") || std.mem.eql(u8, tag, "textarea") ||
        std.mem.indexOfScalar(u8, tag, '-') != null) {
        let cur = JS_GetPropertyStr(ctx, el, "parentNode");
        if (jsIsException(cur)) {
            sdClearExc(ctx);
            return false;
        }
        while (isTruthyObj(cur) && getNodeTypeInt(ctx, cur) == 1) {
            let cbuf: [32]u8 = undefined;
            const ctag_len = getLowerTag(ctx, cur, cbuf[0..]);
            const ctag = cbuf[0..ctag_len];
            if (std.mem.eql(u8, ctag, "fieldset") && elHasAttr(ctx, cur, "disabled")) {
                if (!isInFirstLegendOfFieldset(ctx, el, cur)) {
                    JS_FreeValue(ctx, cur);
                    return true;
                }
            }
            const next = JS_GetPropertyStr(ctx, cur, "parentNode");
            JS_FreeValue(ctx, cur);
            if (jsIsException(next)) {
                sdClearExc(ctx);
                return false;
            }
            cur = next;
        }
        JS_FreeValue(ctx, cur);
        return false;
    }

    if (std.mem.eql(u8, tag, "optgroup")) {
        let cur = JS_GetPropertyStr(ctx, el, "parentNode");
        if (jsIsException(cur)) {
            sdClearExc(ctx);
            return false;
        }
        while (isTruthyObj(cur) && getNodeTypeInt(ctx, cur) == 1) {
            let cbuf: [32]u8 = undefined;
            const ctag_len = getLowerTag(ctx, cur, cbuf[0..]);
            const ctag = cbuf[0..ctag_len];
            if (std.mem.eql(u8, ctag, "datalist")) {
                JS_FreeValue(ctx, cur);
                return false;
            }
            if (std.mem.eql(u8, ctag, "select")) {
                const res = isElementActuallyDisabledNative(ctx, cur);
                JS_FreeValue(ctx, cur);
                return res;
            }
            const next = JS_GetPropertyStr(ctx, cur, "parentNode");
            JS_FreeValue(ctx, cur);
            if (jsIsException(next)) {
                sdClearExc(ctx);
                return false;
            }
            cur = next;
        }
        JS_FreeValue(ctx, cur);
        return false;
    }

    if (std.mem.eql(u8, tag, "option")) {
        let cur = JS_GetPropertyStr(ctx, el, "parentNode");
        if (jsIsException(cur)) {
            sdClearExc(ctx);
            return false;
        }
        while (isTruthyObj(cur) && getNodeTypeInt(ctx, cur) == 1) {
            let cbuf: [32]u8 = undefined;
            const ctag_len = getLowerTag(ctx, cur, cbuf[0..]);
            const ctag = cbuf[0..ctag_len];
            if (std.mem.eql(u8, ctag, "datalist")) {
                JS_FreeValue(ctx, cur);
                return false;
            }
            if (std.mem.eql(u8, ctag, "optgroup") && elHasAttr(ctx, cur, "disabled")) {
                JS_FreeValue(ctx, cur);
                return true;
            }
            if (std.mem.eql(u8, ctag, "select")) {
                const res = isElementActuallyDisabledNative(ctx, cur);
                JS_FreeValue(ctx, cur);
                return res;
            }
            const next = JS_GetPropertyStr(ctx, cur, "parentNode");
            JS_FreeValue(ctx, cur);
            if (jsIsException(next)) {
                sdClearExc(ctx);
                return false;
            }
            cur = next;
        }
        JS_FreeValue(ctx, cur);
        return false;
    }

    return false;
}

@c fn qjs_is_element_actually_disabled(ctx: *JSContext, _this: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const el = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    return jsBool(isElementActuallyDisabledNative(ctx, el));
}

// ============================================================================
// Directionality Helpers
// ============================================================================

fn isStrongRtlCodePoint(cp: u32): bool {
    return (cp >= 0x0590 && cp <= 0x05FF) ||
        (cp >= 0x0600 && cp <= 0x06FF) ||
        (cp >= 0x0700 && cp <= 0x074F) ||
        (cp >= 0x0750 && cp <= 0x077F) ||
        (cp >= 0x0780 && cp <= 0x07BF) ||
        (cp >= 0x07C0 && cp <= 0x07FF) ||
        (cp >= 0x0800 && cp <= 0x085F) ||
        (cp >= 0x08A0 && cp <= 0x08FF) ||
        (cp >= 0xFB1D && cp <= 0xFDFF) ||
        (cp >= 0xFE70 && cp <= 0xFEFF) ||
        (cp >= 0x10800 && cp <= 0x10FFF) ||
        (cp >= 0x1E800 && cp <= 0x1EFFF);
}

fn isStrongLtrCodePoint(cp: u32): bool {
    return (cp >= 0x0041 && cp <= 0x005A) ||
        (cp >= 0x0061 && cp <= 0x007A) ||
        (cp >= 0x00C0 && cp <= 0x00D6) ||
        (cp >= 0x00D8 && cp <= 0x00F6) ||
        (cp >= 0x00F8 && cp <= 0x02B8) ||
        (cp >= 0x0370 && cp <= 0x058F) ||
        (cp >= 0x0900 && cp <= 0x1FFF) ||
        (cp >= 0x2C00 && cp <= 0x2DFF) ||
        (cp >= 0x3040 && cp <= 0xA4CF) ||
        (cp >= 0xAC00 && cp <= 0xD7AF);
}

// Returns 0 = none, 1 = ltr, 2 = rtl
fn firstStrongDirectionInText(s: []const u8): u8 {
    let i: usize = 0;
    while (i < s.len) {
        const b0 = s[i];
        let cp: u32 = 0;
        let step: usize = 1;
        if (b0 < 0x80) {
            cp = @as(u32, b0);
        } else if ((b0 & 0xE0) == 0xC0 && i + 1 < s.len) {
            cp = ((@as(u32, b0 & 0x1F)) << 6) | @as(u32, s[i + 1] & 0x3F);
            step = 2;
        } else if ((b0 & 0xF0) == 0xE0 && i + 2 < s.len) {
            cp = ((@as(u32, b0 & 0x0F)) << 12) | ((@as(u32, s[i + 1] & 0x3F)) << 6) | @as(u32, s[i + 2] & 0x3F);
            step = 3;
        } else if ((b0 & 0xF8) == 0xF0 && i + 3 < s.len) {
            cp = ((@as(u32, b0 & 0x07)) << 18) | ((@as(u32, s[i + 1] & 0x3F)) << 12) | ((@as(u32, s[i + 2] & 0x3F)) << 6) | @as(u32, s[i + 3] & 0x3F);
            step = 4;
        } else {
            cp = @as(u32, b0);
        }
        if (isStrongRtlCodePoint(cp)) return 2;
        if (isStrongLtrCodePoint(cp)) return 1;
        i += step;
    }
    return 0;
}

fn firstStrongDirectionInJsVal(ctx: *JSContext, val: JSValue): u8 {
    if (val.tag != JS_TAG_STRING) return 0;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        sdClearExc(ctx);
        return 0;
    }
    defer JS_FreeCString(ctx, ptr);
    return firstStrongDirectionInText(unsafe { ptr.?[0..len] });
}

fn dirCodeToJs(ctx: *JSContext, code: u8): JSValue {
    if (code == 2) return jsNewString(ctx, "rtl");
    return jsNewString(ctx, "ltr");
}

// Returns 0 = "", 1 = "ltr", 2 = "rtl", 3 = "auto"
fn getElementDirAttrCode(ctx: *JSContext, el: JSValue): u8 {
    if (getNodeTypeInt(ctx, el) != 1) return 0;
    const raw = elGetAttrStr(ctx, el, "dir");
    defer JS_FreeValue(ctx, raw);
    if (JS_ToBool(ctx, raw) <= 0) return 0;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, raw, 0);
    if (ptr == null) {
        sdClearExc(ctx);
        return 0;
    }
    defer JS_FreeCString(ctx, ptr);
    const trimmed = std.mem.trim(u8, unsafe { ptr.?[0..len] }, " \t\n\r\x0c\x0b");
    if (eqlAsciiIgnoreCase(trimmed, "ltr")) return 1;
    if (eqlAsciiIgnoreCase(trimmed, "rtl")) return 2;
    if (eqlAsciiIgnoreCase(trimmed, "auto")) return 3;
    return 0;
}

fn getLightChildrenArray(ctx: *JSContext, node: JSValue): JSValue {
    if (!isTruthyObj(node)) return JS_NewArray(ctx);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const ensure_fn = JS_GetPropertyStr(ctx, global, "ensureChildren");
    if (!jsIsException(ensure_fn)) {
        if (JS_IsFunction(ctx, ensure_fn)) {
            let args: [1]JSValue = [node];
            const res = JS_Call(ctx, ensure_fn, global, 1, &args);
            JS_FreeValue(ctx, ensure_fn);
            if (!jsIsException(res)) return res;
            sdClearExc(ctx);
        } else {
            JS_FreeValue(ctx, ensure_fn);
        }
    } else {
        sdClearExc(ctx);
    }

    const priv_kids = JS_GetPropertyStr(ctx, node, "_children");
    if (!jsIsException(priv_kids)) {
        if (JS_ToBool(ctx, priv_kids) > 0) return priv_kids;
        JS_FreeValue(ctx, priv_kids);
    } else {
        sdClearExc(ctx);
    }

    const child_nodes = JS_GetPropertyStr(ctx, node, "childNodes");
    if (!jsIsException(child_nodes)) {
        defer JS_FreeValue(ctx, child_nodes);
        if (JS_ToBool(ctx, child_nodes) > 0) {
            if (state := getStyleDirState(ctx)) {
                if (JS_IsFunction(ctx, state.array_from)) {
                    let fargs: [1]JSValue = [child_nodes];
                    const arr = JS_Call(ctx, state.array_from, jsUndefined(), 1, &fargs);
                    if (!jsIsException(arr)) return arr;
                    sdClearExc(ctx);
                }
            }
        }
    } else {
        sdClearExc(ctx);
    }

    return JS_NewArray(ctx);
}

fn getArrayLen(ctx: *JSContext, arr: JSValue): u32 {
    if (!isTruthyObj(arr)) return 0;
    const lv = JS_GetPropertyStr(ctx, arr, "length");
    if (jsIsException(lv)) {
        sdClearExc(ctx);
        return 0;
    }
    defer JS_FreeValue(ctx, lv);
    let n: i32 = 0;
    if (JS_ToInt32(ctx, &n, lv) < 0) {
        sdClearExc(ctx);
        return 0;
    }
    return if (n > 0) @as(u32, @intCast(n)) else 0;
}

fn getAttrStrOrEmpty(ctx: *JSContext, el: JSValue, attr: [*:0]const u8): JSValue {
    const raw = elGetAttrStr(ctx, el, attr);
    if (JS_ToBool(ctx, raw) <= 0) {
        JS_FreeValue(ctx, raw);
        return jsNewString(ctx, "");
    }
    if (raw.tag == JS_TAG_STRING) return raw;
    defer JS_FreeValue(ctx, raw);
    return toJsStringVal(ctx, raw);
}

fn sameJsString(ctx: *JSContext, a: JSValue, b: JSValue): bool {
    let alen: usize = 0;
    let blen: usize = 0;
    const aptr = JS_ToCStringLen2(ctx, &alen, a, 0);
    const bptr = JS_ToCStringLen2(ctx, &blen, b, 0);
    defer {
        if (aptr != null) JS_FreeCString(ctx, aptr);
        if (bptr != null) JS_FreeCString(ctx, bptr);
    }
    if (aptr == null || bptr == null) return false;
    return std.mem.eql(u8, unsafe { aptr.?[0..alen] }, unsafe { bptr.?[0..blen] });
}

fn walkSlotInSubtree(ctx: *JSContext, root: JSValue, slot_name: JSValue): JSValue {
    const kids = getLightChildrenArray(ctx, root);
    defer JS_FreeValue(ctx, kids);
    const klen = getArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < klen) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, i);
        if (!isTruthyObj(k)) {
            JS_FreeValue(ctx, k);
            continue;
        }
        if (getNodeTypeInt(ctx, k) != 1) {
            JS_FreeValue(ctx, k);
            continue;
        }
        let tbuf: [32]u8 = undefined;
        const tag_len = getLowerTag(ctx, k, tbuf[0..]);
        const tag = tbuf[0..tag_len];
        if (std.mem.eql(u8, tag, "slot")) {
            const name_val = getAttrStrOrEmpty(ctx, k, "name");
            const matched = sameJsString(ctx, name_val, slot_name);
            JS_FreeValue(ctx, name_val);
            if (matched) return k;
        }
        const nested = walkSlotInSubtree(ctx, k, slot_name);
        JS_FreeValue(ctx, k);
        if (isTruthyObj(nested)) return nested;
    }
    return jsNull();
}

fn findSlotForLightChild(ctx: *JSContext, host: JSValue, child: JSValue): JSValue {
    if (!isTruthyObj(host)) return jsNull();
    const sr = JS_GetPropertyStr(ctx, host, "_shadowRoot");
    if (jsIsException(sr)) {
        sdClearExc(ctx);
        return jsNull();
    }
    defer JS_FreeValue(ctx, sr);
    if (!isTruthyObj(sr)) return jsNull();

    const assign_mode = JS_GetPropertyStr(ctx, sr, "slotAssignment");
    let is_manual = false;
    if (!jsIsException(assign_mode)) {
        const m_str = jsNewString(ctx, "manual");
        is_manual = sameJsString(ctx, assign_mode, m_str);
        JS_FreeValue(ctx, m_str);
        JS_FreeValue(ctx, assign_mode);
    } else {
        sdClearExc(ctx);
    }

    if (is_manual) {
        if (!isTruthyObj(child)) return jsNull();
        const mslot = JS_GetPropertyStr(ctx, child, "_manualSlot");
        if (jsIsException(mslot)) {
            sdClearExc(ctx);
            return jsNull();
        }
        if (isTruthyObj(mslot)) {
            const grn = JS_GetPropertyStr(ctx, mslot, "getRootNode");
            if (!jsIsException(grn) && JS_IsFunction(ctx, grn)) {
                let gargs: [0]JSValue = undefined;
                const rnode = JS_Call(ctx, grn, mslot, 0, &gargs);
                JS_FreeValue(ctx, grn);
                if (!jsIsException(rnode)) {
                    const same = isSameJSObj(rnode, sr);
                    JS_FreeValue(ctx, rnode);
                    if (same) return mslot;
                } else {
                    sdClearExc(ctx);
                }
            } else {
                if (jsIsException(grn)) sdClearExc(ctx) else JS_FreeValue(ctx, grn);
            }
        }
        JS_FreeValue(ctx, mslot);
        return jsNull();
    }

    const slot_name = if (getNodeTypeInt(ctx, child) == 1) getAttrStrOrEmpty(ctx, child, "slot") else jsNewString(ctx, "");
    defer JS_FreeValue(ctx, slot_name);
    return walkSlotInSubtree(ctx, sr, slot_name);
}

fn getSlotAssignedNodes(ctx: *JSContext, slot_el: JSValue): JSValue {
    if (isTruthyObj(slot_el)) {
        const afn = JS_GetPropertyStr(ctx, slot_el, "assignedNodes");
        if (!jsIsException(afn) && JS_IsFunction(ctx, afn)) {
            let aargs: [0]JSValue = undefined;
            const an = JS_Call(ctx, afn, slot_el, 0, &aargs);
            JS_FreeValue(ctx, afn);
            if (!jsIsException(an)) {
                if (JS_IsArray(an)) return an;
                JS_FreeValue(ctx, an);
            } else {
                sdClearExc(ctx);
            }
        } else {
            if (jsIsException(afn)) sdClearExc(ctx) else JS_FreeValue(ctx, afn);
        }
    }

    let cur = JS_DupValue(ctx, slot_el);
    let shadow_root = jsNull();
    while (isTruthyObj(cur)) {
        if (getNodeTypeInt(ctx, cur) == 11) {
            const h = JS_GetPropertyStr(ctx, cur, "host");
            const has_h = !jsIsException(h) && isTruthyObj(h);
            if (jsIsException(h)) sdClearExc(ctx) else JS_FreeValue(ctx, h);
            if (has_h) {
                shadow_root = cur;
                break;
            }
        }
        let next = JS_GetPropertyStr(ctx, cur, "parentNode");
        if (jsIsException(next)) {
            sdClearExc(ctx);
            next = jsNull();
        }
        if (!isTruthyObj(next)) {
            JS_FreeValue(ctx, next);
            next = JS_GetPropertyStr(ctx, cur, "parentElement");
            if (jsIsException(next)) {
                sdClearExc(ctx);
                next = jsNull();
            }
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }

    if (!isTruthyObj(shadow_root)) {
        JS_FreeValue(ctx, cur);
        return JS_NewArray(ctx);
    }
    defer JS_FreeValue(ctx, shadow_root);

    const host = JS_GetPropertyStr(ctx, shadow_root, "host");
    if (jsIsException(host) || !isTruthyObj(host)) {
        if (jsIsException(host)) sdClearExc(ctx) else JS_FreeValue(ctx, host);
        return JS_NewArray(ctx);
    }
    defer JS_FreeValue(ctx, host);

    const assign_mode = JS_GetPropertyStr(ctx, shadow_root, "slotAssignment");
    let is_manual = false;
    if (!jsIsException(assign_mode)) {
        const m_str = jsNewString(ctx, "manual");
        is_manual = sameJsString(ctx, assign_mode, m_str);
        JS_FreeValue(ctx, m_str);
        JS_FreeValue(ctx, assign_mode);
    } else {
        sdClearExc(ctx);
    }

    if (is_manual) {
        const out = JS_NewArray(ctx);
        const manual = JS_GetPropertyStr(ctx, slot_el, "_manualAssignedNodes");
        if (jsIsException(manual) || !isTruthyObj(manual)) {
            if (jsIsException(manual)) sdClearExc(ctx) else JS_FreeValue(ctx, manual);
            return out;
        }
        defer JS_FreeValue(ctx, manual);
        const mlen = getArrayLen(ctx, manual);
        let oi: u32 = 0;
        let i: u32 = 0;
        while (i < mlen) : (i += 1) {
            const n = JS_GetPropertyUint32(ctx, manual, i);
            if (isTruthyObj(n)) {
                const np = JS_GetPropertyStr(ctx, n, "parentNode");
                const nms = JS_GetPropertyStr(ctx, n, "_manualSlot");
                const ok = !jsIsException(np) && !jsIsException(nms) && isSameJSObj(np, host) && isSameJSObj(nms, slot_el);
                if (jsIsException(np)) sdClearExc(ctx) else JS_FreeValue(ctx, np);
                if (jsIsException(nms)) sdClearExc(ctx) else JS_FreeValue(ctx, nms);
                if (ok) {
                    * = JS_SetPropertyUint32(ctx, out, oi, n);
                    oi += 1;
                    continue;
                }
            }
            JS_FreeValue(ctx, n);
        }
        return out;
    }

    const target_name = getAttrStrOrEmpty(ctx, slot_el, "name");
    defer JS_FreeValue(ctx, target_name);
    const empty_str = jsNewString(ctx, "");
    defer JS_FreeValue(ctx, empty_str);
    const target_is_empty = sameJsString(ctx, target_name, empty_str);

    const host_kids = getLightChildrenArray(ctx, host);
    defer JS_FreeValue(ctx, host_kids);
    const hlen = getArrayLen(ctx, host_kids);
    const assigned = JS_NewArray(ctx);
    let ai: u32 = 0;
    let i: u32 = 0;
    while (i < hlen) : (i += 1) {
        const c = JS_GetPropertyUint32(ctx, host_kids, i);
        if (!isTruthyObj(c)) {
            JS_FreeValue(ctx, c);
            continue;
        }
        const nt = getNodeTypeInt(ctx, c);
        if (nt == 1) {
            const cslot = getAttrStrOrEmpty(ctx, c, "slot");
            const eq = sameJsString(ctx, cslot, target_name);
            JS_FreeValue(ctx, cslot);
            if (eq) {
                * = JS_SetPropertyUint32(ctx, assigned, ai, c);
                ai += 1;
                continue;
            }
        } else if (nt == 3 && target_is_empty) {
            * = JS_SetPropertyUint32(ctx, assigned, ai, c);
            ai += 1;
            continue;
        }
        JS_FreeValue(ctx, c);
    }
    return assigned;
}

fn isHtmlNamespaceEl(ctx: *JSContext, el: JSValue): bool {
    const ns = JS_GetPropertyStr(ctx, el, "namespaceURI");
    if (jsIsException(ns)) {
        sdClearExc(ctx);
        return true;
    }
    defer JS_FreeValue(ctx, ns);
    if (jsIsNull(ns) || jsIsUndefined(ns)) return true;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, ns, 0);
    if (ptr == null) {
        sdClearExc(ctx);
        return true;
    }
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return s.len == 0 || std.mem.eql(u8, s, "http://www.w3.org/1999/xhtml");
}

fn getShadowHostOfNode(ctx: *JSContext, node: JSValue): JSValue {
    let cur = JS_DupValue(ctx, node);
    let steps: u32 = 0;
    while (isTruthyObj(cur) && steps < 512) : (steps += 1) {
        if (getNodeTypeInt(ctx, cur) == 11) {
            const h = JS_GetPropertyStr(ctx, cur, "host");
            JS_FreeValue(ctx, cur);
            if (jsIsException(h)) {
                sdClearExc(ctx);
                return jsNull();
            }
            if (isTruthyObj(h)) return h;
            JS_FreeValue(ctx, h);
            return jsNull();
        }
        let next = JS_GetPropertyStr(ctx, cur, "parentNode");
        if (jsIsException(next)) {
            sdClearExc(ctx);
            next = jsNull();
        }
        if (!isTruthyObj(next)) {
            JS_FreeValue(ctx, next);
            next = JS_GetPropertyStr(ctx, cur, "parentElement");
            if (jsIsException(next)) {
                sdClearExc(ctx);
                next = jsNull();
            }
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}

fn scanSubtreeForFirstStrong(ctx: *JSContext, node: JSValue, is_root: bool, depth: u32): u8 {
    if (!isTruthyObj(node) || depth > 32) return 0;
    const nt = getNodeTypeInt(ctx, node);
    if (nt == 3) {
        let txt = JS_GetPropertyStr(ctx, node, "data");
        if (jsIsException(txt) || jsIsUndefined(txt)) {
            if (jsIsException(txt)) sdClearExc(ctx) else JS_FreeValue(ctx, txt);
            txt = JS_GetPropertyStr(ctx, node, "textContent");
            if (jsIsException(txt)) {
                sdClearExc(ctx);
                return 0;
            }
        }
        defer JS_FreeValue(ctx, txt);
        return firstStrongDirectionInJsVal(ctx, txt);
    }
    if (nt != 1 && nt != 11) return 0;

    let tbuf: [32]u8 = undefined;
    const tag_len = if (nt == 1) getLowerTag(ctx, node, tbuf[0..]) else 0;
    const tag = tbuf[0..tag_len];
    const is_html = if (nt == 1) isHtmlNamespaceEl(ctx, node) else false;

    if (!is_root && nt == 1) {
        if (is_html && (std.mem.eql(u8, tag, "bdi") || std.mem.eql(u8, tag, "script") ||
            std.mem.eql(u8, tag, "style") || std.mem.eql(u8, tag, "textarea"))) {
            return 0;
        }
        if (getElementDirAttrCode(ctx, node) != 0) return 0;
    }

    if (nt == 1 && is_html && std.mem.eql(u8, tag, "slot")) {
        if (!is_root) {
            const host = getShadowHostOfNode(ctx, node);
            if (isTruthyObj(host)) {
                defer JS_FreeValue(ctx, host);
                return computeNodeDirectionalityCode(ctx, host, depth + 1);
            }
            JS_FreeValue(ctx, host);
        } else {
            const assigned = getSlotAssignedNodes(ctx, node);
            defer JS_FreeValue(ctx, assigned);
            const alen = getArrayLen(ctx, assigned);
            if (alen > 0) {
                let i: u32 = 0;
                while (i < alen) : (i += 1) {
                    const a = JS_GetPropertyUint32(ctx, assigned, i);
                    const d = scanSubtreeForFirstStrong(ctx, a, false, depth + 1);
                    JS_FreeValue(ctx, a);
                    if (d != 0) return d;
                }
                return 0;
            }
        }
    }

    const kids = getLightChildrenArray(ctx, node);
    defer JS_FreeValue(ctx, kids);
    const klen = getArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < klen) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, i);
        const d = scanSubtreeForFirstStrong(ctx, k, false, depth + 1);
        JS_FreeValue(ctx, k);
        if (d != 0) return d;
    }
    return 0;
}

fn getFlatTreeParent(ctx: *JSContext, el: JSValue): JSValue {
    if (!isTruthyObj(el)) return jsNull();
    let p = JS_GetPropertyStr(ctx, el, "parentNode");
    if (jsIsException(p)) {
        sdClearExc(ctx);
        p = jsNull();
    }
    if (!isTruthyObj(p)) {
        JS_FreeValue(ctx, p);
        p = JS_GetPropertyStr(ctx, el, "parentElement");
        if (jsIsException(p)) {
            sdClearExc(ctx);
            p = jsNull();
        }
    }
    if (!isTruthyObj(p)) {
        JS_FreeValue(ctx, p);
        return jsNull();
    }

    const pnt = getNodeTypeInt(ctx, p);
    if (pnt == 1) {
        const sr = JS_GetPropertyStr(ctx, p, "_shadowRoot");
        const has_sr = !jsIsException(sr) && isTruthyObj(sr);
        if (jsIsException(sr)) sdClearExc(ctx) else JS_FreeValue(ctx, sr);
        if (has_sr) {
            const slot = findSlotForLightChild(ctx, p, el);
            if (isTruthyObj(slot)) {
                JS_FreeValue(ctx, p);
                return slot;
            }
            JS_FreeValue(ctx, slot);
        }
        return p;
    }
    if (pnt == 11) {
        const host = JS_GetPropertyStr(ctx, p, "host");
        JS_FreeValue(ctx, p);
        if (jsIsException(host)) {
            sdClearExc(ctx);
            return jsNull();
        }
        if (isTruthyObj(host)) return host;
        JS_FreeValue(ctx, host);
        return jsNull();
    }
    JS_FreeValue(ctx, p);
    return jsNull();
}

fn getInputTypeLower(ctx: *JSContext, el: JSValue, buf: []u8): usize {
    const attr_val = elGetAttrStr(ctx, el, "type");
    defer JS_FreeValue(ctx, attr_val);
    let src = jsUndefined();
    if (JS_ToBool(ctx, attr_val) > 0) {
        src = JS_DupValue(ctx, attr_val);
    } else {
        const prop_val = JS_GetPropertyStr(ctx, el, "type");
        if (!jsIsException(prop_val) && JS_ToBool(ctx, prop_val) > 0) {
            src = prop_val;
        } else {
            if (jsIsException(prop_val)) sdClearExc(ctx) else JS_FreeValue(ctx, prop_val);
            src = jsNewString(ctx, "text");
        }
    }
    defer JS_FreeValue(ctx, src);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, src, 0);
    if (ptr == null) {
        sdClearExc(ctx);
        const def = "text";
        let j: usize = 0;
        while (j < def.len && j < buf.len) : (j += 1) {
            buf[j] = def[j];
        }
        return j;
    }
    defer JS_FreeCString(ctx, ptr);
    const trimmed = std.mem.trim(u8, unsafe { ptr.?[0..len] }, " \t\n\r\x0c\x0b");
    const n = if (trimmed.len < buf.len) trimmed.len else buf.len;
    let i: usize = 0;
    while (i < n) : (i += 1) {
        buf[i] = asciiLowerChar(trimmed[i]);
    }
    return n;
}

fn isInputDirAutoTextType(t: []const u8, include_buttons_hidden: bool): bool {
    if (std.mem.eql(u8, t, "text") || std.mem.eql(u8, t, "search") ||
        std.mem.eql(u8, t, "tel") || std.mem.eql(u8, t, "url") ||
        std.mem.eql(u8, t, "email") || std.mem.eql(u8, t, "password")) {
        return true;
    }
    if (include_buttons_hidden) {
        return std.mem.eql(u8, t, "submit") || std.mem.eql(u8, t, "reset") ||
            std.mem.eql(u8, t, "button") || std.mem.eql(u8, t, "hidden");
    }
    return false;
}

fn getPropAsStringVal(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8): JSValue {
    const v = JS_GetPropertyStr(ctx, obj, prop);
    if (jsIsException(v)) {
        sdClearExc(ctx);
        return jsNewString(ctx, "");
    }
    if (JS_ToBool(ctx, v) <= 0) {
        JS_FreeValue(ctx, v);
        return jsNewString(ctx, "");
    }
    if (v.tag == JS_TAG_STRING) return v;
    defer JS_FreeValue(ctx, v);
    return toJsStringVal(ctx, v);
}

fn computeNodeDirectionalityCode(ctx: *JSContext, el: JSValue, depth: u32): u8 {
    if (depth > 32) return 1;
    let cur = JS_DupValue(ctx, el);
    let steps: u32 = 0;
    while (isTruthyObj(cur) && steps < 512) : (steps += 1) {
        const nt = getNodeTypeInt(ctx, cur);
        if (nt == 1) {
            const dir_attr = getElementDirAttrCode(ctx, cur);
            if (dir_attr == 1 || dir_attr == 2) {
                JS_FreeValue(ctx, cur);
                return dir_attr;
            }
            const is_html = isHtmlNamespaceEl(ctx, cur);
            let tbuf: [32]u8 = undefined;
            const tag_len = getLowerTag(ctx, cur, tbuf[0..]);
            const tag = tbuf[0..tag_len];
            if (is_html && std.mem.eql(u8, tag, "input")) {
                let ibuf: [32]u8 = undefined;
                const in_type_len = getInputTypeLower(ctx, cur, ibuf[0..]);
                const in_type = ibuf[0..in_type_len];
                if (dir_attr == 3) {
                    if (isInputDirAutoTextType(in_type, true)) {
                        const val_s = getPropAsStringVal(ctx, cur, "value");
                        const d = firstStrongDirectionInJsVal(ctx, val_s);
                        JS_FreeValue(ctx, val_s);
                        JS_FreeValue(ctx, cur);
                        return if (d == 2) 2 else 1;
                    }
                    JS_FreeValue(ctx, cur);
                    return 1;
                }
                if (std.mem.eql(u8, in_type, "tel")) {
                    JS_FreeValue(ctx, cur);
                    return 1;
                }
            }
            if (is_html && std.mem.eql(u8, tag, "textarea") && dir_attr == 3) {
                const dirty_v = JS_GetPropertyStr(ctx, cur, "_valueDirty");
                const is_dirty = !jsIsException(dirty_v) && JS_ToBool(ctx, dirty_v) > 0;
                if (jsIsException(dirty_v)) sdClearExc(ctx) else JS_FreeValue(ctx, dirty_v);

                let tv = JS_GetPropertyStr(ctx, cur, "value");
                if (jsIsException(tv) || (!is_dirty && JS_ToBool(ctx, tv) <= 0)) {
                    if (jsIsException(tv)) sdClearExc(ctx) else JS_FreeValue(ctx, tv);
                    tv = if (!is_dirty) getPropAsStringVal(ctx, cur, "textContent") else jsNewString(ctx, "");
                } else if (tv.tag != JS_TAG_STRING) {
                    const tmp = toJsStringVal(ctx, tv);
                    JS_FreeValue(ctx, tv);
                    tv = tmp;
                }
                const d = firstStrongDirectionInJsVal(ctx, tv);
                JS_FreeValue(ctx, tv);
                JS_FreeValue(ctx, cur);
                return if (d == 2) 2 else 1;
            }
            if (dir_attr == 3 || (is_html && std.mem.eql(u8, tag, "bdi") && dir_attr == 0)) {
                const d = scanSubtreeForFirstStrong(ctx, cur, true, depth);
                if (d != 0) {
                    JS_FreeValue(ctx, cur);
                    return d;
                }
                JS_FreeValue(ctx, cur);
                return 1;
            }
        } else if (nt == 11) {
            const host = JS_GetPropertyStr(ctx, cur, "host");
            JS_FreeValue(ctx, cur);
            if (jsIsException(host)) {
                sdClearExc(ctx);
                return 1;
            }
            cur = host;
            continue;
        }
        let next = JS_GetPropertyStr(ctx, cur, "parentNode");
        if (jsIsException(next)) {
            sdClearExc(ctx);
            next = jsNull();
        }
        if (!isTruthyObj(next)) {
            JS_FreeValue(ctx, next);
            next = JS_GetPropertyStr(ctx, cur, "parentElement");
            if (jsIsException(next)) {
                sdClearExc(ctx);
                next = jsNull();
            }
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return 1;
}

@c fn qjs_get_node_directionality(ctx: *JSContext, _this: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = _this;
    const el = if (argc > 0) unsafe { argv[0] } else jsNull();
    return dirCodeToJs(ctx, computeNodeDirectionalityCode(ctx, el, 0));
}

@c fn qjs_get_computed_direction(ctx: *JSContext, _this: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const el = if (argc > 0) unsafe { argv[0] } else jsNull();
    let cur = JS_DupValue(ctx, el);
    while (isTruthyObj(cur) && getNodeTypeInt(ctx, cur) == 1) {
        // 1. Explicit inline style direction
        const st = JS_GetPropertyStr(ctx, cur, "style");
        if (!jsIsException(st)) {
            if (isTruthyObj(st)) {
                const gpv = JS_GetPropertyStr(ctx, st, "getPropertyValue");
                if (!jsIsException(gpv) && JS_IsFunction(ctx, gpv)) {
                    let pargs: [1]JSValue = [jsNewString(ctx, "direction")];
                    const dir_res = JS_Call(ctx, gpv, st, 1, &pargs);
                    JS_FreeValue(ctx, pargs[0]);
                    if (!jsIsException(dir_res)) {
                        if (JS_ToBool(ctx, dir_res) > 0) {
                            let dlen: usize = 0;
                            const dptr = JS_ToCStringLen2(ctx, &dlen, dir_res, 0);
                            if (dptr != null) {
                                const trimmed = std.mem.trim(u8, unsafe { dptr.?[0..dlen] }, " \t\n\r\x0c\x0b");
                                if (eqlAsciiIgnoreCase(trimmed, "ltr")) {
                                    JS_FreeCString(ctx, dptr);
                                    JS_FreeValue(ctx, dir_res);
                                    JS_FreeValue(ctx, gpv);
                                    JS_FreeValue(ctx, st);
                                    JS_FreeValue(ctx, cur);
                                    return jsNewString(ctx, "ltr");
                                }
                                if (eqlAsciiIgnoreCase(trimmed, "rtl")) {
                                    JS_FreeCString(ctx, dptr);
                                    JS_FreeValue(ctx, dir_res);
                                    JS_FreeValue(ctx, gpv);
                                    JS_FreeValue(ctx, st);
                                    JS_FreeValue(ctx, cur);
                                    return jsNewString(ctx, "rtl");
                                }
                                JS_FreeCString(ctx, dptr);
                            }
                        }
                        JS_FreeValue(ctx, dir_res);
                    } else {
                        sdClearExc(ctx);
                    }
                }
                if (jsIsException(gpv)) sdClearExc(ctx) else JS_FreeValue(ctx, gpv);
            }
            JS_FreeValue(ctx, st);
        } else {
            sdClearExc(ctx);
        }

        // 2. HTML dir attribute or <bdi>
        const dir_attr = getElementDirAttrCode(ctx, cur);
        if (dir_attr == 1 || dir_attr == 2) {
            JS_FreeValue(ctx, cur);
            return dirCodeToJs(ctx, dir_attr);
        }
        const is_html = isHtmlNamespaceEl(ctx, cur);
        let tbuf: [32]u8 = undefined;
        const tag_len = getLowerTag(ctx, cur, tbuf[0..]);
        const tag = tbuf[0..tag_len];
        if (is_html && std.mem.eql(u8, tag, "input")) {
            let ibuf: [32]u8 = undefined;
            const in_type_len = getInputTypeLower(ctx, cur, ibuf[0..]);
            const in_type = ibuf[0..in_type_len];
            if (dir_attr == 3) {
                if (isInputDirAutoTextType(in_type, false)) {
                    const val_s = getPropAsStringVal(ctx, cur, "value");
                    const d = firstStrongDirectionInJsVal(ctx, val_s);
                    JS_FreeValue(ctx, val_s);
                    JS_FreeValue(ctx, cur);
                    return dirCodeToJs(ctx, d);
                }
                JS_FreeValue(ctx, cur);
                return jsNewString(ctx, "ltr");
            }
            if (std.mem.eql(u8, in_type, "tel")) {
                JS_FreeValue(ctx, cur);
                return jsNewString(ctx, "ltr");
            }
        }
        if (dir_attr == 3 || (is_html && std.mem.eql(u8, tag, "bdi") && dir_attr == 0)) {
            const d = scanSubtreeForFirstStrong(ctx, cur, true, 0);
            if (d != 0) {
                JS_FreeValue(ctx, cur);
                return dirCodeToJs(ctx, d);
            }
            JS_FreeValue(ctx, cur);
            return jsNewString(ctx, "ltr");
        }
        const next = getFlatTreeParent(ctx, cur);
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return jsNewString(ctx, "ltr");
}

// ============================================================================
// Registration
// ============================================================================

pub fn registerElementStyleDirHelpers(ctx: *JSContext, global: JSValue) {
    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };
    if (g_style_dir_state_class_id == 0) {
        * = JS_NewClassID(rt, &g_style_dir_state_class_id);
    }
    const def = JSClassDef{
        class_name: "__CapsurfElementStyleDirState",
        finalizer: qjs_style_dir_state_finalizer,
        gc_mark: qjs_style_dir_state_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_style_dir_state_class_id, &def);

    const wm_ctor = JS_GetPropertyStr(ctx, global, "WeakMap");
    const wm_proto = JS_GetPropertyStr(ctx, wm_ctor, "prototype");
    const reflect_obj = JS_GetPropertyStr(ctx, global, "Reflect");
    const set_ctor = JS_GetPropertyStr(ctx, global, "Set");
    const set_proto = JS_GetPropertyStr(ctx, set_ctor, "prototype");
    const sym_ctor = JS_GetPropertyStr(ctx, global, "Symbol");
    const arr_ctor = JS_GetPropertyStr(ctx, global, "Array");

    const methods = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, methods, "item", JS_NewCFunction2(ctx, qjs_inline_style_item, "item", 1, JS_CFUNC_generic, 0));
    * = JS_SetPropertyStr(ctx, methods, "getPropertyValue", JS_NewCFunction2(ctx, qjs_inline_style_get_prop_value, "getPropertyValue", 1, JS_CFUNC_generic, 0));
    * = JS_SetPropertyStr(ctx, methods, "getPropertyPriority", JS_NewCFunction2(ctx, qjs_inline_style_get_priority, "getPropertyPriority", 1, JS_CFUNC_generic, 0));
    * = JS_SetPropertyStr(ctx, methods, "setProperty", JS_NewCFunction2(ctx, qjs_inline_style_set_property, "setProperty", 3, JS_CFUNC_generic, 0));
    * = JS_SetPropertyStr(ctx, methods, "removeProperty", JS_NewCFunction2(ctx, qjs_inline_style_remove_property, "removeProperty", 1, JS_CFUNC_generic, 0));

    const handler = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, handler, "get", JS_NewCFunction2(ctx, qjs_style_proxy_get, "get", 2, JS_CFUNC_generic, 0));
    * = JS_SetPropertyStr(ctx, handler, "set", JS_NewCFunction2(ctx, qjs_style_proxy_set, "set", 3, JS_CFUNC_generic, 0));
    * = JS_SetPropertyStr(ctx, handler, "has", JS_NewCFunction2(ctx, qjs_style_proxy_has, "has", 2, JS_CFUNC_generic, 0));
    * = JS_SetPropertyStr(ctx, handler, "ownKeys", JS_NewCFunction2(ctx, qjs_style_proxy_own_keys, "ownKeys", 1, JS_CFUNC_generic, 0));
    * = JS_SetPropertyStr(ctx, handler, "getOwnPropertyDescriptor", JS_NewCFunction2(ctx, qjs_style_proxy_get_own_prop_desc, "getOwnPropertyDescriptor", 2, JS_CFUNC_generic, 0));
    * = JS_SetPropertyStr(ctx, handler, "preventExtensions", JS_NewCFunction2(ctx, qjs_style_proxy_prevent_extensions, "preventExtensions", 0, JS_CFUNC_generic, 0));

    const iter_code = "(function(keys){return function*(){for(let i=0;i<keys.length;i++)yield keys[i];};})";
    const iter_fn = JS_Eval(ctx, iter_code.ptr, iter_code.len, "<style_iter>", 0);

    let dummy: [1]JSValue = [jsUndefined()];
    const alloc = std.heap.c_allocator;
    if (st := unsafe { alloc.create(ElementStyleDirState) } catch null) { // Lifetime owned by QuickJS opaque class finalizer
        st.* = ElementStyleDirState{
            style_target_wm: if (JS_IsFunction(ctx, wm_ctor)) unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),
            wm_get: JS_GetPropertyStr(ctx, wm_proto, "get"),
            wm_set: JS_GetPropertyStr(ctx, wm_proto, "set"),
            inline_style_methods: methods,
            inline_style_proxy_handler: handler,
            proxy_ctor: JS_GetPropertyStr(ctx, global, "Proxy"),
            reflect_has: JS_GetPropertyStr(ctx, reflect_obj, "has"),
            reflect_set: JS_GetPropertyStr(ctx, reflect_obj, "set"),
            reflect_own_keys: JS_GetPropertyStr(ctx, reflect_obj, "ownKeys"),
            reflect_get_own_desc: JS_GetPropertyStr(ctx, reflect_obj, "getOwnPropertyDescriptor"),
            set_ctor: JS_DupValue(ctx, set_ctor),
            set_has: JS_GetPropertyStr(ctx, set_proto, "has"),
            set_add: JS_GetPropertyStr(ctx, set_proto, "add"),
            symbol_iterator: JS_GetPropertyStr(ctx, sym_ctor, "iterator"),
            iter_helper_fn: iter_fn,
            array_from: JS_GetPropertyStr(ctx, arr_ctor, "from"),
        };
        const holder = JS_NewObjectClass(ctx, g_style_dir_state_class_id);
        * = unsafe { JS_SetOpaque(holder, @ptrCast(st)) };
        * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_element_style_dir_state", holder, JS_PROP_CONFIGURABLE);
    } else {
        JS_FreeValue(ctx, methods);
        JS_FreeValue(ctx, handler);
        JS_FreeValue(ctx, iter_fn);
    }

    JS_FreeValue(ctx, arr_ctor);
    JS_FreeValue(ctx, sym_ctor);
    JS_FreeValue(ctx, set_proto);
    JS_FreeValue(ctx, set_ctor);
    JS_FreeValue(ctx, reflect_obj);
    JS_FreeValue(ctx, wm_proto);
    JS_FreeValue(ctx, wm_ctor);

    webidlDefineMethod(ctx, global, "__capsurf_createStyleProxy", qjs_create_style_proxy, 1);
    webidlDefineMethod(ctx, global, "__capsurf_style_proxy_set_css_text", qjs_style_proxy_set_css_text, 2);
    webidlDefineMethod(ctx, global, "__capsurf_isElementActuallyDisabled", qjs_is_element_actually_disabled, 1);
    webidlDefineMethod(ctx, global, "__capsurf_isElementDisabled", qjs_is_element_actually_disabled, 1);
    webidlDefineMethod(ctx, global, "__capsurf_getComputedDirection", qjs_get_computed_direction, 1);
    webidlDefineMethod(ctx, global, "__capsurf_getNodeDirectionality", qjs_get_node_directionality, 1);
}
