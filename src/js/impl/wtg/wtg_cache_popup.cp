// src/js/impl/wtg/wtg_cache_popup.cp
// Split module from window_tail_globals_impl.cp

import {
    JSContext,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_GetProperty,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_FreeAtom,
    JS_NewObject,
    JS_NewArray,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_NewUint8ArrayCopy,
    JS_CFUNC_generic,
    JS_SetConstructor,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToInt32,
    JS_FreeValue,
    JS_DupValue,
    JS_Throw,
    JS_IsArray,
    JS_IsFunction,
    JS_Eval,
    JS_JSONStringify,
    JS_ParseJSON,
    JS_PROP_CONFIGURABLE,
    jsInt,
    jsFloat,
    jsBool,
    jsNewString,
    jsUndefined,
    jsNull,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
    jsToBool,
} from "../../qjs_engine.cp";
import { webidlDefineMethod, webidlDefineGetterSetter, webidlThrowTypeError } from "../../webidl_runtime.cp";
import { OwnedBytes } from "cap:col";
import {
    JS_DeleteProperty,
    JS_NewAtomLen,
    JS_NewObjectProto,
    JS_SetProperty,
    JS_ValueToAtom,
    WTG_CFUNC_CONSTRUCTOR_OR_FUNC,
    wtgCallNewURL,
    wtgClearExc,
    wtgGetArg,
    wtgGetInternalFrameElement,
    wtgIsObj,
    wtgMarkNative,
    wtgPromiseReject,
    wtgPromiseResolve,
    wtgSameObj,
    wtgSetGlobalAll,
    wtgTdGetNumProp,
    wtgToJsString,
    wtgToSlice,
} from "./wtg_common.cp";

fn wtgCacheOrigin(ctx: *JSContext, global: JSValue): JSValue {
    let loc = jsUndefined();
    const stk = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_active_window_stack") };
    if (JS_IsArray(stk)) {
        const len_v = unsafe { JS_GetPropertyStr(ctx, stk, "length") };
        let slen: i32 = 0;
        * = JS_ToInt32(ctx, &slen, len_v);
        JS_FreeValue(ctx, len_v);
        if (slen > 0) {
            const top_w = JS_GetPropertyUint32(ctx, stk, @intCast(slen - 1));
            const raw_top = wtgUnwrapRawWin(ctx, top_w);
            JS_FreeValue(ctx, top_w);
            if (wtgIsObj(raw_top)) {
                loc = unsafe { JS_GetPropertyStr(ctx, raw_top, "location") };
            }
            JS_FreeValue(ctx, raw_top);
        }
    }
    JS_FreeValue(ctx, stk);
    if (!wtgIsObj(loc)) {
        JS_FreeValue(ctx, loc);
        loc = unsafe { JS_GetPropertyStr(ctx, global, "location") };
    }
    if (!wtgIsObj(loc)) {
        JS_FreeValue(ctx, loc);
        const win = unsafe { JS_GetPropertyStr(ctx, global, "window") };
        if (wtgIsObj(win)) {
            loc = unsafe { JS_GetPropertyStr(ctx, win, "location") };
        } else {
            loc = jsUndefined();
        }
        JS_FreeValue(ctx, win);
    }
    defer JS_FreeValue(ctx, loc);
    if (wtgIsObj(loc)) {
        const orig = unsafe { JS_GetPropertyStr(ctx, loc, "origin") };
        if (jsToBool(ctx, orig)) {
            const alloc = std.heap.c_allocator;
            const s = wtgToSlice(ctx, alloc, orig);
            defer unsafe { alloc.free(s); }
            if (!std.mem.eql(u8, s, "null")) {
                JS_FreeValue(ctx, orig);
                return jsNewString(ctx, s);
            }
        }
        JS_FreeValue(ctx, orig);

        const href = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
        if (jsToBool(ctx, href)) {
            const u_obj = wtgCallNewURL(ctx, global, href, jsUndefined());
            if (!jsIsException(u_obj)) {
                const u_orig = unsafe { JS_GetPropertyStr(ctx, u_obj, "origin") };
                JS_FreeValue(ctx, u_obj);
                JS_FreeValue(ctx, href);
                if (jsToBool(ctx, u_orig)) {
                    const out = wtgToJsString(ctx, u_orig);
                    JS_FreeValue(ctx, u_orig);
                    return out;
                }
                JS_FreeValue(ctx, u_orig);
                return jsNewString(ctx, "null");
            }
            wtgClearExc(ctx);
        }
        JS_FreeValue(ctx, href);
    }
    return jsNewString(ctx, "null");
}

fn wtgCacheResolveUrl(ctx: *JSContext, global: JSValue, req: JSValue): JSValue {
    let raw = jsUndefined();
    if (wtgIsObj(req)) {
        const u_prop = unsafe { JS_GetPropertyStr(ctx, req, "url") };
        if (u_prop.tag == JS_TAG_STRING) {
            raw = u_prop;
        } else {
            JS_FreeValue(ctx, u_prop);
            raw = wtgToJsString(ctx, req);
        }
    } else {
        raw = wtgToJsString(ctx, req);
    }
    if (jsIsException(raw)) return raw;

    let base_str = jsNewString(ctx, "http://localhost/");
    const loc = unsafe { JS_GetPropertyStr(ctx, global, "location") };
    if (wtgIsObj(loc)) {
        const href = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
        if (jsToBool(ctx, href)) {
            const alloc = std.heap.c_allocator;
            const hs = wtgToSlice(ctx, alloc, href);
            defer unsafe { alloc.free(hs); }
            if (!std.mem.eql(u8, hs, "about:blank")) {
                JS_FreeValue(ctx, base_str);
                base_str = JS_DupValue(ctx, href);
            }
        }
        JS_FreeValue(ctx, href);
    }
    JS_FreeValue(ctx, loc);
    defer JS_FreeValue(ctx, base_str);

    const u_obj = wtgCallNewURL(ctx, global, raw, base_str);
    if (!jsIsException(u_obj)) {
        const resolved = unsafe { JS_GetPropertyStr(ctx, u_obj, "href") };
        JS_FreeValue(ctx, u_obj);
        JS_FreeValue(ctx, raw);
        return resolved;
    }
    wtgClearExc(ctx);
    return raw;
}

fn wtgCacheKeyAtom(ctx: *JSContext, origin: JSValue, name: JSValue): u32 {
    const alloc = std.heap.c_allocator;
    const os = wtgToSlice(ctx, alloc, origin);
    defer unsafe { alloc.free(os); }
    const ns = wtgToSlice(ctx, alloc, name);
    defer unsafe { alloc.free(ns); }
    let buf = unsafe { alloc.alloc(u8, os.len + 1 + ns.len) } catch return JS_NewAtom(ctx, "");
    defer unsafe { alloc.free(buf); }
    if (os.len > 0) @memcpy(buf[0..os.len], os);
    buf[os.len] = 0;
    if (ns.len > 0) @memcpy(buf[(os.len + 1)..], ns);
    return unsafe { JS_NewAtomLen(ctx, buf.ptr, buf.len) };
}

fn wtgCacheDecodeBase64ToUint8Array(ctx: *JSContext, b64_val: JSValue): JSValue {
    if (b64_val.tag != JS_TAG_STRING) return jsUndefined();
    let blen: usize = 0;
    const bptr = JS_ToCStringLen2(ctx, &blen, b64_val, 0);
    if (bptr == null) {
        wtgClearExc(ctx);
        return jsUndefined();
    }
    defer JS_FreeCString(ctx, bptr);
    const b64_s = unsafe { bptr.?[0..blen] };
    if (blen == 0) {
        const empty: [0]u8 = [];
        return unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(&empty), 0) };
    }
    const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64_s) catch return jsUndefined();
    if (dec_len == 0) {
        const empty: [0]u8 = [];
        return unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(&empty), 0) };
    }
    let dec_buf = OwnedBytes.init(std.heap.c_allocator);
    defer dec_buf.deinit();
    dec_buf.reserve(dec_len) catch return jsUndefined();
    if (dec_buf.capacity() < dec_len) return jsUndefined();
    dec_buf.len = dec_len;
    dec_buf.items = dec_buf.buf[0..dec_len];
    std.base64.standard.Decoder.decode(dec_buf.asMutSlice(), b64_s) catch return jsUndefined();
    const slice = dec_buf.asSlice();
    return unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(slice.ptr), slice.len) };
}

fn wtgCacheApplyOpaqueProps(ctx: *JSContext, resp: JSValue, parsed: JSValue) {
    if (!wtgIsObj(resp) || !wtgIsObj(parsed)) return;
    const ob64 = unsafe { JS_GetPropertyStr(ctx, parsed, "_capsurf_opaque_body_b64") };
    if (!jsIsUndefined(ob64)) {
        unsafe { * = JS_SetPropertyStr(ctx, resp, "_capsurf_opaque_body_b64", ob64); }
    } else {
        JS_FreeValue(ctx, ob64);
    }
    const obody = unsafe { JS_GetPropertyStr(ctx, parsed, "_capsurf_opaque_body") };
    if (!jsIsUndefined(obody)) {
        unsafe { * = JS_SetPropertyStr(ctx, resp, "_capsurf_opaque_body", obody); }
    } else {
        JS_FreeValue(ctx, obody);
    }
    const ohdrs = unsafe { JS_GetPropertyStr(ctx, parsed, "_capsurf_opaque_headers") };
    if (!jsIsUndefined(ohdrs)) {
        unsafe { * = JS_SetPropertyStr(ctx, resp, "_capsurf_opaque_headers", ohdrs); }
    } else {
        JS_FreeValue(ctx, ohdrs);
    }
}

fn wtgCacheBuildResponseValue(ctx: *JSContext, global: JSValue, raw_json: JSValue, full_url: JSValue): JSValue {
    let rs_len: usize = 0;
    const rs_ptr = JS_ToCStringLen2(ctx, &rs_len, raw_json, 0);
    if (rs_ptr == null) {
        wtgClearExc(ctx);
        return jsUndefined();
    }
    defer JS_FreeCString(ctx, rs_ptr);
    const parsed = unsafe { JS_ParseJSON(ctx, rs_ptr.?, rs_len, "<cache>") };
    if (jsIsException(parsed)) {
        wtgClearExc(ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, parsed);

    const p_body = unsafe { JS_GetPropertyStr(ctx, parsed, "body") };
    defer JS_FreeValue(ctx, p_body);
    const p_body_b64 = unsafe { JS_GetPropertyStr(ctx, parsed, "bodyBase64") };
    defer JS_FreeValue(ctx, p_body_b64);
    let p_status = unsafe { JS_GetPropertyStr(ctx, parsed, "status") };
    if (p_status.tag != JS_TAG_INT && p_status.tag != JS_TAG_FLOAT64) {
        JS_FreeValue(ctx, p_status);
        p_status = jsInt(200);
    }
    defer JS_FreeValue(ctx, p_status);
    let status_num: i32 = 200;
    * = JS_ToInt32(ctx, &status_num, p_status);
    const p_type = unsafe { JS_GetPropertyStr(ctx, parsed, "type") };
    defer JS_FreeValue(ctx, p_type);
    let is_error_type = false;
    if (p_type.tag == JS_TAG_STRING) {
        let tlen: usize = 0;
        const tptr = JS_ToCStringLen2(ctx, &tlen, p_type, 0);
        if (tptr != null) {
            is_error_type = std.mem.eql(u8, unsafe { tptr.?[0..tlen] }, "error");
            JS_FreeCString(ctx, tptr);
        }
    }
    const is_null_body = (status_num == 0 || status_num == 204 || status_num == 205 || status_num == 304 || is_error_type);
    let decoded_body = jsUndefined();
    defer JS_FreeValue(ctx, decoded_body);
    let has_decoded_body = false;
    if (!is_null_body && p_body_b64.tag == JS_TAG_STRING) {
        const dec_v = wtgCacheDecodeBase64ToUint8Array(ctx, p_body_b64);
        if (!jsIsUndefined(dec_v) && !jsIsException(dec_v)) {
            decoded_body = dec_v;
            has_decoded_body = true;
        } else {
            if (jsIsException(dec_v)) wtgClearExc(ctx);
            JS_FreeValue(ctx, dec_v);
        }
    }
    const is_redir_empty = ((status_num == 301 || status_num == 302 || status_num == 303 || status_num == 307 || status_num == 308) && !has_decoded_body && blk: {
        if (p_body.tag == JS_TAG_STRING) {
            let blen: usize = 0;
            const bptr = JS_ToCStringLen2(ctx, &blen, p_body, 0);
            if (bptr != null) {
                JS_FreeCString(ctx, bptr);
                break :blk blen == 0;
            }
        }
        break :blk true;
    });
    let p_headers = unsafe { JS_GetPropertyStr(ctx, parsed, "headers") };
    if (!jsToBool(ctx, p_headers)) {
        JS_FreeValue(ctx, p_headers);
        p_headers = JS_NewObject(ctx);
    }
    defer JS_FreeValue(ctx, p_headers);
    const has_ct_hdr = blk: {
        const ct_v = unsafe { JS_GetPropertyStr(ctx, p_headers, "content-type") };
        const ok = (ct_v.tag == JS_TAG_STRING);
        JS_FreeValue(ctx, ct_v);
        break :blk ok;
    };
    const is_empty_no_ct = (!has_decoded_body && !has_ct_hdr && blk: {
        if (p_body.tag == JS_TAG_STRING) {
            let blen: usize = 0;
            const bptr = JS_ToCStringLen2(ctx, &blen, p_body, 0);
            if (bptr != null) {
                JS_FreeCString(ctx, bptr);
                break :blk blen == 0;
            }
        }
        break :blk true;
    });
    const ctor_body = if (is_null_body || is_redir_empty || is_empty_no_ct) jsNull() else if (has_decoded_body) decoded_body else p_body;
    let p_st_text = unsafe { JS_GetPropertyStr(ctx, parsed, "statusText") };
    if (p_st_text.tag != JS_TAG_STRING) {
        JS_FreeValue(ctx, p_st_text);
        p_st_text = jsNewString(ctx, "");
    }
    defer JS_FreeValue(ctx, p_st_text);
    const p_redirected = unsafe { JS_GetPropertyStr(ctx, parsed, "redirected") };
    defer JS_FreeValue(ctx, p_redirected);
    const p_url = unsafe { JS_GetPropertyStr(ctx, parsed, "url") };
    defer JS_FreeValue(ctx, p_url);

    const has_redirected = !jsIsUndefined(p_redirected) && !jsIsNull(p_redirected);
    const has_type = p_type.tag == JS_TAG_STRING;
    const has_url = p_url.tag == JS_TAG_STRING;

    const init_obj = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, init_obj);
    unsafe {
        * = JS_SetPropertyStr(ctx, init_obj, "status", JS_DupValue(ctx, p_status));
        * = JS_SetPropertyStr(ctx, init_obj, "statusText", JS_DupValue(ctx, p_st_text));
        * = JS_SetPropertyStr(ctx, init_obj, "headers", JS_DupValue(ctx, p_headers));
        * = JS_SetPropertyStr(ctx, init_obj, "_allowAnyStatus", jsBool(true));
        if (has_redirected) * = JS_SetPropertyStr(ctx, init_obj, "redirected", jsBool(jsToBool(ctx, p_redirected)));
        if (has_type) * = JS_SetPropertyStr(ctx, init_obj, "type", JS_DupValue(ctx, p_type));
        if (has_url) * = JS_SetPropertyStr(ctx, init_obj, "url", JS_DupValue(ctx, p_url));
    }

    const resp_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Response") };
    defer JS_FreeValue(ctx, resp_ctor);
    if (JS_IsFunction(ctx, resp_ctor)) {
        const args: [2]JSValue = [ ctor_body, init_obj ];
        const r = unsafe { JS_CallConstructor(ctx, resp_ctor, 2, @ptrCast(&args[0])) };
        if (!jsIsException(r)) {
            wtgCacheApplyOpaqueProps(ctx, r, parsed);
            return r;
        }
        wtgClearExc(ctx);
        return jsUndefined();
    }

    if (!has_url) {
        unsafe { * = JS_SetPropertyStr(ctx, init_obj, "url", JS_DupValue(ctx, full_url)); }
    }
    const mfr_fn = unsafe { JS_GetPropertyStr(ctx, global, "makeFetchedResponse") };
    defer JS_FreeValue(ctx, mfr_fn);
    if (JS_IsFunction(ctx, mfr_fn)) {
        const args: [2]JSValue = [ ctor_body, init_obj ];
        const r = unsafe { JS_Call(ctx, mfr_fn, jsUndefined(), 2, @ptrCast(&args[0])) };
        if (!jsIsException(r)) {
            wtgCacheApplyOpaqueProps(ctx, r, parsed);
            return r;
        }
        wtgClearExc(ctx);
        return jsUndefined();
    }

    const fallback = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, fallback, "status", JS_DupValue(ctx, p_status));
        * = JS_SetPropertyStr(ctx, fallback, "statusText", JS_DupValue(ctx, p_st_text));
        * = JS_SetPropertyStr(ctx, fallback, "url", JS_DupValue(ctx, if (has_url) p_url else full_url));
        * = JS_SetPropertyStr(ctx, fallback, "headers", JS_DupValue(ctx, p_headers));
        * = JS_SetPropertyStr(ctx, fallback, "_body", JS_DupValue(ctx, if (has_decoded_body) decoded_body else p_body));
        if (has_redirected) * = JS_SetPropertyStr(ctx, fallback, "redirected", jsBool(jsToBool(ctx, p_redirected)));
        if (has_type) * = JS_SetPropertyStr(ctx, fallback, "type", JS_DupValue(ctx, p_type));
    }
    wtgCacheApplyOpaqueProps(ctx, fallback, parsed);
    return fallback;
}

fn wtgCacheBuildResponse(ctx: *JSContext, global: JSValue, raw_json: JSValue, full_url: JSValue): JSValue {
    const resp = wtgCacheBuildResponseValue(ctx, global, raw_json, full_url);
    defer JS_FreeValue(ctx, resp);
    return wtgPromiseResolve(ctx, global, resp);
}

fn wtgNewInstanceFromTarget(ctx: *JSContext, new_target: JSValue): JSValue {
    let proto = jsNull();
    if (wtgIsObj(new_target) || JS_IsFunction(ctx, new_target)) {
        const p = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
        if (jsIsException(p)) {
            wtgClearExc(ctx);
        } else if (wtgIsObj(p)) {
            proto = p;
        } else {
            JS_FreeValue(ctx, p);
        }
    }
    defer JS_FreeValue(ctx, proto);
    return unsafe { JS_NewObjectProto(ctx, proto) };
}

@c fn wtgCacheCtor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const name_s = wtgToJsString(ctx, wtgGetArg(argc, argv, 0));
    if (jsIsException(name_s)) return name_s;
    const obj = wtgNewInstanceFromTarget(ctx, this_val);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, name_s);
        return obj;
    }
    unsafe { * = JS_SetPropertyStr(ctx, obj, "_name", name_s); }
    return obj;
}

@c fn wtgCachePutHdrEach(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    if (argc < 2) return jsUndefined();
    const hdr_obj = unsafe { func_data[0] };
    const atom = JS_ValueToAtom(ctx, unsafe { argv[1] });
    * = JS_SetProperty(ctx, hdr_obj, atom, JS_DupValue(ctx, unsafe { argv[0] }));
    JS_FreeAtom(ctx, atom);
    return jsUndefined();
}

@c fn wtgCachePutThen(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const origin = unsafe { func_data[0] };
    const name = unsafe { func_data[1] };
    const full_url = unsafe { func_data[2] };
    const res = unsafe { func_data[3] };
    const mem_caches = unsafe { func_data[4] };
    const body_text = wtgGetArg(argc, argv, 0);

    const hdr_obj = JS_NewObject(ctx);
    if (wtgIsObj(res)) {
        const hdrs = unsafe { JS_GetPropertyStr(ctx, res, "headers") };
        if (wtgIsObj(hdrs)) {
            const fe = unsafe { JS_GetPropertyStr(ctx, hdrs, "forEach") };
            if (JS_IsFunction(ctx, fe)) {
                let fd: [1]JSValue = [ hdr_obj ];
                const cb = unsafe { JS_NewCFunctionData2(ctx, wtgCachePutHdrEach, "forEachCb", 2, 0, 1, @ptrCast(&fd[0])) };
                const c_args: [1]JSValue = [ cb ];
                const r = unsafe { JS_Call(ctx, fe, hdrs, 1, @ptrCast(&c_args[0])) };
                if (jsIsException(r)) wtgClearExc(ctx);
                JS_FreeValue(ctx, r);
                JS_FreeValue(ctx, cb);
            }
            JS_FreeValue(ctx, fe);
        }
        JS_FreeValue(ctx, hdrs);
    }

    let st_val = jsInt(200);
    let st_text = jsNewString(ctx, "OK");
    let res_redirected = jsBool(false);
    let has_redirected = false;
    let res_type = jsUndefined();
    let has_type = false;
    let res_url = jsUndefined();
    let has_url = false;
    let opaque_b64 = jsUndefined();
    let has_opaque_b64 = false;
    let opaque_body = jsUndefined();
    let has_opaque_body = false;
    let opaque_headers = jsUndefined();
    let has_opaque_headers = false;
    if (wtgIsObj(res)) {
        const rs = unsafe { JS_GetPropertyStr(ctx, res, "status") };
        if (rs.tag == JS_TAG_INT || rs.tag == JS_TAG_FLOAT64) {
            JS_FreeValue(ctx, st_val);
            st_val = rs;
        } else {
            JS_FreeValue(ctx, rs);
        }
        const rst = unsafe { JS_GetPropertyStr(ctx, res, "statusText") };
        if (!jsIsUndefined(rst) && !jsIsNull(rst)) {
            const s = wtgToJsString(ctx, rst);
            if (!jsIsException(s)) {
                JS_FreeValue(ctx, st_text);
                st_text = s;
            } else {
                wtgClearExc(ctx);
            }
        }
        JS_FreeValue(ctx, rst);
        const rr = unsafe { JS_GetPropertyStr(ctx, res, "redirected") };
        if (!jsIsUndefined(rr) && !jsIsNull(rr)) {
            res_redirected = jsBool(jsToBool(ctx, rr));
            has_redirected = true;
        }
        JS_FreeValue(ctx, rr);
        const rt = unsafe { JS_GetPropertyStr(ctx, res, "type") };
        if (!jsIsUndefined(rt) && !jsIsNull(rt)) {
            const s = wtgToJsString(ctx, rt);
            if (!jsIsException(s)) {
                res_type = s;
                has_type = true;
            } else {
                wtgClearExc(ctx);
            }
        }
        JS_FreeValue(ctx, rt);
        const ru = unsafe { JS_GetPropertyStr(ctx, res, "url") };
        if (!jsIsUndefined(ru) && !jsIsNull(ru)) {
            const s = wtgToJsString(ctx, ru);
            if (!jsIsException(s)) {
                res_url = s;
                has_url = true;
            } else {
                wtgClearExc(ctx);
            }
        }
        JS_FreeValue(ctx, ru);
        const ob64 = unsafe { JS_GetPropertyStr(ctx, res, "_capsurf_opaque_body_b64") };
        if (!jsIsUndefined(ob64)) {
            opaque_b64 = ob64;
            has_opaque_b64 = true;
        } else {
            JS_FreeValue(ctx, ob64);
        }
        const obody = unsafe { JS_GetPropertyStr(ctx, res, "_capsurf_opaque_body") };
        if (!jsIsUndefined(obody)) {
            opaque_body = obody;
            has_opaque_body = true;
        } else {
            JS_FreeValue(ctx, obody);
        }
        const ohdrs = unsafe { JS_GetPropertyStr(ctx, res, "_capsurf_opaque_headers") };
        if (!jsIsUndefined(ohdrs)) {
            opaque_headers = ohdrs;
            has_opaque_headers = true;
        } else {
            JS_FreeValue(ctx, ohdrs);
        }
    }

    let body_str = jsNewString(ctx, "");
    if (!jsIsUndefined(body_text) && !jsIsNull(body_text)) {
        const s = wtgToJsString(ctx, body_text);
        if (!jsIsException(s)) {
            JS_FreeValue(ctx, body_str);
            body_str = s;
        } else {
            wtgClearExc(ctx);
        }
    }

    const payload_obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, payload_obj, "status", st_val);
        * = JS_SetPropertyStr(ctx, payload_obj, "statusText", st_text);
        * = JS_SetPropertyStr(ctx, payload_obj, "headers", hdr_obj);
        * = JS_SetPropertyStr(ctx, payload_obj, "body", body_str);
        if (has_redirected) * = JS_SetPropertyStr(ctx, payload_obj, "redirected", res_redirected);
        if (has_type) * = JS_SetPropertyStr(ctx, payload_obj, "type", res_type);
        if (has_url) * = JS_SetPropertyStr(ctx, payload_obj, "url", res_url);
        if (has_opaque_b64) * = JS_SetPropertyStr(ctx, payload_obj, "_capsurf_opaque_body_b64", opaque_b64);
        if (has_opaque_body) * = JS_SetPropertyStr(ctx, payload_obj, "_capsurf_opaque_body", opaque_body);
        if (has_opaque_headers) * = JS_SetPropertyStr(ctx, payload_obj, "_capsurf_opaque_headers", opaque_headers);
        * = JS_SetPropertyStr(ctx, payload_obj, "_capsurf_req_headers", JS_DupValue(ctx, unsafe { func_data[6] }));
    }
    const payload = JS_JSONStringify(ctx, payload_obj, jsUndefined(), jsUndefined());
    JS_FreeValue(ctx, payload_obj);
    if (jsIsException(payload)) return payload;
    defer JS_FreeValue(ctx, payload);

    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    defer JS_FreeValue(ctx, gt);
    const native_put = if (wtgIsObj(gt)) unsafe { JS_GetPropertyStr(ctx, gt, "__capsurf_cache_put") } else jsUndefined();
    defer JS_FreeValue(ctx, native_put);
    if (JS_IsFunction(ctx, native_put)) {
        const req_flags = unsafe { func_data[5] };
        const args: [5]JSValue = [ origin, name, full_url, payload, req_flags ];
        const r = unsafe { JS_Call(ctx, native_put, gt, 5, @ptrCast(&args[0])) };
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
    } else {
        const c_atom = wtgCacheKeyAtom(ctx, origin, name);
        defer JS_FreeAtom(ctx, c_atom);
        let bucket = JS_GetProperty(ctx, mem_caches, c_atom);
        if (!wtgIsObj(bucket)) {
            JS_FreeValue(ctx, bucket);
            bucket = JS_NewObject(ctx);
            * = JS_SetProperty(ctx, mem_caches, c_atom, JS_DupValue(ctx, bucket));
        }
        const u_atom = JS_ValueToAtom(ctx, full_url);
        * = JS_SetProperty(ctx, bucket, u_atom, JS_DupValue(ctx, payload));
        JS_FreeAtom(ctx, u_atom);
        JS_FreeValue(ctx, bucket);
    }
    return jsUndefined();
}

fn wtgCacheRejectTypeError(ctx: *JSContext, global: JSValue, msg: []const u8): JSValue {
    const te_ctor = unsafe { JS_GetPropertyStr(ctx, global, "TypeError") };
    defer JS_FreeValue(ctx, te_ctor);
    if (JS_IsFunction(ctx, te_ctor)) {
        const mv = jsNewString(ctx, msg);
        let targs: [1]JSValue = [mv];
        const te = unsafe { JS_CallConstructor(ctx, te_ctor, 1, @ptrCast(&targs[0])) };
        JS_FreeValue(ctx, mv);
        if (!jsIsException(te)) {
            const rej = wtgPromiseReject(ctx, global, te);
            JS_FreeValue(ctx, te);
            return rej;
        }
        wtgClearExc(ctx);
    }
    return webidlThrowTypeError(ctx, msg);
}

@c fn wtgCachePut(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const mem_caches = unsafe { func_data[0] };
    const req = wtgGetArg(argc, argv, 0);
    const res = wtgGetArg(argc, argv, 1);

    // 1. Validate response is a Response-like object
    if (!wtgIsObj(res)) {
        return wtgCacheRejectTypeError(ctx, global, "Failed to execute 'put' on 'Cache': parameter 2 is not of type 'Response'.");
    }
    const r_hdrs = unsafe { JS_GetPropertyStr(ctx, res, "headers") };
    const r_has_hdrs = wtgIsObj(r_hdrs);
    if (!r_has_hdrs) {
        JS_FreeValue(ctx, r_hdrs);
        return wtgCacheRejectTypeError(ctx, global, "Failed to execute 'put' on 'Cache': parameter 2 is not of type 'Response'.");
    }
    defer JS_FreeValue(ctx, r_hdrs);

    // 2. Reject synthetic/HTTP 206 Partial Content responses
    const r_status_v = unsafe { JS_GetPropertyStr(ctx, res, "status") };
    let r_status: i32 = 200;
    if (!jsIsException(r_status_v) && !jsIsUndefined(r_status_v)) {
        * = JS_ToInt32(ctx, &r_status, r_status_v);
    }
    if (jsIsException(r_status_v)) wtgClearExc(ctx) else JS_FreeValue(ctx, r_status_v);
    if (r_status == 206) {
        return wtgCacheRejectTypeError(ctx, global, "Failed to execute 'put' on 'Cache': Partial response (status code 206) is unsupported.");
    }

    // 3. Reject non-opaque responses with Vary: *
    const r_type_v = unsafe { JS_GetPropertyStr(ctx, res, "type") };
    let r_is_opaque = false;
    if (r_type_v.tag == JS_TAG_STRING) {
        let rtlen: usize = 0;
        const rtptr = JS_ToCStringLen2(ctx, &rtlen, r_type_v, 0);
        if (rtptr != null) {
            r_is_opaque = std.mem.eql(u8, unsafe { rtptr.?[0..rtlen] }, "opaque");
            JS_FreeCString(ctx, rtptr);
        }
    }
    JS_FreeValue(ctx, r_type_v);
    if (!r_is_opaque) {
        const h_get = unsafe { JS_GetPropertyStr(ctx, r_hdrs, "get") };
        if (JS_IsFunction(ctx, h_get)) {
            const vk = jsNewString(ctx, "vary");
            let vargs: [1]JSValue = [vk];
            const vary_v = unsafe { JS_Call(ctx, h_get, r_hdrs, 1, @ptrCast(&vargs[0])) };
            JS_FreeValue(ctx, vk);
            if (!jsIsException(vary_v) && vary_v.tag == JS_TAG_STRING) {
                let vlen: usize = 0;
                const vptr = JS_ToCStringLen2(ctx, &vlen, vary_v, 0);
                if (vptr != null) {
                    const vs = unsafe { vptr.?[0..vlen] };
                    let has_star = false;
                    let vit = std.mem.splitScalar(u8, vs, ',');
                    while (tok := vit.next()) {
                        if (std.mem.eql(u8, std.mem.trim(u8, tok, " \t\r\n"), "*")) {
                            has_star = true;
                            break;
                        }
                    }
                    JS_FreeCString(ctx, vptr);
                    if (has_star) {
                        JS_FreeValue(ctx, vary_v);
                        JS_FreeValue(ctx, h_get);
                        return wtgCacheRejectTypeError(ctx, global, "Failed to execute 'put' on 'Cache': Vary header contains *.");
                    }
                }
            }
            if (jsIsException(vary_v)) wtgClearExc(ctx) else JS_FreeValue(ctx, vary_v);
        }
        JS_FreeValue(ctx, h_get);
    }

    // 4. Validate Request method is GET
    if (wtgIsObj(req)) {
        const mv = unsafe { JS_GetPropertyStr(ctx, req, "method") };
        if (mv.tag == JS_TAG_STRING) {
            let mlen: usize = 0;
            const mptr = JS_ToCStringLen2(ctx, &mlen, mv, 0);
            if (mptr != null) {
                const ms = unsafe { mptr.?[0..mlen] };
                const is_get = std.ascii.eqlIgnoreCase(ms, "GET");
                JS_FreeCString(ctx, mptr);
                if (!is_get) {
                    JS_FreeValue(ctx, mv);
                    return wtgCacheRejectTypeError(ctx, global, "Failed to execute 'put' on 'Cache': Request method is unsupported.");
                }
            }
        }
        JS_FreeValue(ctx, mv);
    }

    const origin = wtgCacheOrigin(ctx, global);
    defer JS_FreeValue(ctx, origin);
    const full_url = wtgCacheResolveUrl(ctx, global, req);
    if (jsIsException(full_url)) return full_url;
    defer JS_FreeValue(ctx, full_url);

    // 5. Validate scheme is http:// or https://
    if (full_url.tag == JS_TAG_STRING) {
        let ulen: usize = 0;
        const uptr = JS_ToCStringLen2(ctx, &ulen, full_url, 0);
        if (uptr != null) {
            const us = unsafe { uptr.?[0..ulen] };
            const is_http = std.ascii.startsWithIgnoreCase(us, "http://") || std.ascii.startsWithIgnoreCase(us, "https://");
            JS_FreeCString(ctx, uptr);
            if (!is_http) {
                return wtgCacheRejectTypeError(ctx, global, "Failed to execute 'put' on 'Cache': Request scheme is unsupported.");
            }
        }
    }
    const name = unsafe { JS_GetPropertyStr(ctx, this_val, "_name") };
    defer JS_FreeValue(ctx, name);

    let read_body = jsUndefined();
    let has_text_fn = false;
    if (wtgIsObj(res)) {
        const text_fn = unsafe { JS_GetPropertyStr(ctx, res, "text") };
        if (JS_IsFunction(ctx, text_fn)) {
            has_text_fn = true;
            read_body = unsafe { JS_Call(ctx, text_fn, res, 0, @ptrCast(&text_fn)) };
        }
        JS_FreeValue(ctx, text_fn);
    }
    if (!has_text_fn) {
        let fb = jsNewString(ctx, "");
        if (wtgIsObj(res)) {
            const rb = unsafe { JS_GetPropertyStr(ctx, res, "_body") };
            if (!jsIsUndefined(rb) && !jsIsNull(rb)) {
                const s = wtgToJsString(ctx, rb);
                if (!jsIsException(s)) {
                    JS_FreeValue(ctx, fb);
                    fb = s;
                } else {
                    wtgClearExc(ctx);
                }
            }
            JS_FreeValue(ctx, rb);
        }
        read_body = wtgPromiseResolve(ctx, global, fb);
        JS_FreeValue(ctx, fb);
    }

    const prom = wtgPromiseResolve(ctx, global, read_body);
    JS_FreeValue(ctx, read_body);
    if (jsIsException(prom)) return prom;
    defer JS_FreeValue(ctx, prom);

    const then_fn_prop = unsafe { JS_GetPropertyStr(ctx, prom, "then") };
    defer JS_FreeValue(ctx, then_fn_prop);
    if (!JS_IsFunction(ctx, then_fn_prop)) return JS_DupValue(ctx, prom);

    let req_flags: i32 = 0;
    if (wtgIsObj(req)) {
        const rn = unsafe { JS_GetPropertyStr(ctx, req, "isReloadNavigation") };
        if (jsToBool(ctx, rn)) req_flags |= 1;
        JS_FreeValue(ctx, rn);
        const hn = unsafe { JS_GetPropertyStr(ctx, req, "isHistoryNavigation") };
        if (jsToBool(ctx, hn)) req_flags |= 2;
        JS_FreeValue(ctx, hn);
    }
    const req_hdr_obj = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, req_hdr_obj);
    if (wtgIsObj(req)) {
        const qh = unsafe { JS_GetPropertyStr(ctx, req, "headers") };
        if (wtgIsObj(qh)) {
            const qfe = unsafe { JS_GetPropertyStr(ctx, qh, "forEach") };
            if (JS_IsFunction(ctx, qfe)) {
                let qfd: [1]JSValue = [ req_hdr_obj ];
                const qcb = unsafe { JS_NewCFunctionData2(ctx, wtgCachePutHdrEach, "forEachCb", 2, 0, 1, @ptrCast(&qfd[0])) };
                const qa: [1]JSValue = [ qcb ];
                const qr = unsafe { JS_Call(ctx, qfe, qh, 1, @ptrCast(&qa[0])) };
                if (jsIsException(qr)) wtgClearExc(ctx);
                JS_FreeValue(ctx, qr);
                JS_FreeValue(ctx, qcb);
            }
            JS_FreeValue(ctx, qfe);
        }
        JS_FreeValue(ctx, qh);
    }
    let fd: [7]JSValue = [ origin, name, full_url, res, mem_caches, jsInt(req_flags), req_hdr_obj ];
    const cb = unsafe { JS_NewCFunctionData2(ctx, wtgCachePutThen, "putThen", 1, 0, 7, @ptrCast(&fd[0])) };
    defer JS_FreeValue(ctx, cb);
    const args: [1]JSValue = [ cb ];
    return unsafe { JS_Call(ctx, then_fn_prop, prom, 1, @ptrCast(&args[0])) };
}

fn wtgCacheVaryMatches(ctx: *JSContext, raw_json: JSValue, req: JSValue): bool {
    if (raw_json.tag != JS_TAG_STRING) return true;
    let rlen: usize = 0;
    const rptr = JS_ToCStringLen2(ctx, &rlen, raw_json, 0);
    if (rptr == null) return true;
    const parsed = unsafe { JS_ParseJSON(ctx, @ptrCast(rptr.?), rlen, "<cache-vary>") };
    JS_FreeCString(ctx, rptr);
    if (jsIsException(parsed)) {
        wtgClearExc(ctx);
        return true;
    }
    if (!wtgIsObj(parsed)) {
        JS_FreeValue(ctx, parsed);
        return true;
    }
    defer JS_FreeValue(ctx, parsed);

    const p_type = unsafe { JS_GetPropertyStr(ctx, parsed, "type") };
    if (p_type.tag == JS_TAG_STRING) {
        let tlen: usize = 0;
        const tptr = JS_ToCStringLen2(ctx, &tlen, p_type, 0);
        if (tptr != null) {
            const is_opaque = std.mem.eql(u8, unsafe { tptr.?[0..tlen] }, "opaque");
            JS_FreeCString(ctx, tptr);
            if (is_opaque) {
                JS_FreeValue(ctx, p_type);
                return true;
            }
        }
    }
    JS_FreeValue(ctx, p_type);

    const p_hdrs = unsafe { JS_GetPropertyStr(ctx, parsed, "headers") };
    defer JS_FreeValue(ctx, p_hdrs);
    if (!wtgIsObj(p_hdrs)) return true;
    const vary_v = unsafe { JS_GetPropertyStr(ctx, p_hdrs, "vary") };
    defer JS_FreeValue(ctx, vary_v);
    if (vary_v.tag != JS_TAG_STRING) return true;

    let vlen: usize = 0;
    const vptr = JS_ToCStringLen2(ctx, &vlen, vary_v, 0);
    if (vptr == null) return true;
    defer JS_FreeCString(ctx, vptr);
    const vary_s = unsafe { vptr.?[0..vlen] };
    if (vary_s.len == 0) return true;

    const stored_hdrs = unsafe { JS_GetPropertyStr(ctx, parsed, "_capsurf_req_headers") };
    defer JS_FreeValue(ctx, stored_hdrs);
    const req_hdrs = if (wtgIsObj(req)) unsafe { JS_GetPropertyStr(ctx, req, "headers") } else jsUndefined();
    defer JS_FreeValue(ctx, req_hdrs);
    const rh_get = if (wtgIsObj(req_hdrs)) unsafe { JS_GetPropertyStr(ctx, req_hdrs, "get") } else jsUndefined();
    defer JS_FreeValue(ctx, rh_get);

    let key_buf: [256]u8 = undefined;
    let vit = std.mem.splitScalar(u8, vary_s, ',');
    while (raw_tok := vit.next()) {
        const tok = std.mem.trim(u8, raw_tok, " \t\r\n");
        if (tok.len == 0) continue;
        if (std.mem.eql(u8, tok, "*")) return false;
        if (tok.len >= key_buf.len) continue;
        let ki: usize = 0;
        while (ki < tok.len) : (ki += 1) {
            key_buf[ki] = std.ascii.toLower(tok[ki]);
        }
        key_buf[tok.len] = 0;
        const k_z: [*:0]const u8 = key_buf[0..tok.len :0].ptr;

        const sv = if (wtgIsObj(stored_hdrs)) unsafe { JS_GetPropertyStr(ctx, stored_hdrs, k_z) } else jsUndefined();
        const has_sv = (sv.tag == JS_TAG_STRING);
        let qv = jsNull();
        if (JS_IsFunction(ctx, rh_get)) {
            const kv = jsNewString(ctx, key_buf[0..tok.len]);
            let ga: [1]JSValue = [kv];
            qv = unsafe { JS_Call(ctx, rh_get, req_hdrs, 1, @ptrCast(&ga[0])) };
            JS_FreeValue(ctx, kv);
            if (jsIsException(qv)) {
                wtgClearExc(ctx);
                qv = jsNull();
            }
        }
        const has_qv = (qv.tag == JS_TAG_STRING);
        if (has_sv != has_qv) {
            JS_FreeValue(ctx, sv);
            JS_FreeValue(ctx, qv);
            return false;
        }
        if (has_sv && has_qv) {
            let slen: usize = 0;
            const sptr = JS_ToCStringLen2(ctx, &slen, sv, 0);
            let qlen: usize = 0;
            const qptr = JS_ToCStringLen2(ctx, &qlen, qv, 0);
            const eq = (sptr != null && qptr != null && std.mem.eql(u8, unsafe { sptr.?[0..slen] }, unsafe { qptr.?[0..qlen] }));
            if (sptr != null) JS_FreeCString(ctx, sptr);
            if (qptr != null) JS_FreeCString(ctx, qptr);
            JS_FreeValue(ctx, sv);
            JS_FreeValue(ctx, qv);
            if (!eq) return false;
        } else {
            JS_FreeValue(ctx, sv);
            JS_FreeValue(ctx, qv);
        }
    }
    return true;
}

@c fn wtgCacheMatch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const mem_caches = unsafe { func_data[0] };
    const req = wtgGetArg(argc, argv, 0);
    const opts = wtgGetArg(argc, argv, 1);

    let ignore_method = false;
    let ignore_vary = false;
    if (wtgIsObj(opts)) {
        const im_v = unsafe { JS_GetPropertyStr(ctx, opts, "ignoreMethod") };
        ignore_method = jsToBool(ctx, im_v);
        JS_FreeValue(ctx, im_v);
        const iv_v = unsafe { JS_GetPropertyStr(ctx, opts, "ignoreVary") };
        ignore_vary = jsToBool(ctx, iv_v);
        JS_FreeValue(ctx, iv_v);
    }
    if (!ignore_method && wtgIsObj(req)) {
        const mv = unsafe { JS_GetPropertyStr(ctx, req, "method") };
        if (mv.tag == JS_TAG_STRING) {
            let mlen: usize = 0;
            const mptr = JS_ToCStringLen2(ctx, &mlen, mv, 0);
            if (mptr != null) {
                const ms = unsafe { mptr.?[0..mlen] };
                const is_get = std.ascii.eqlIgnoreCase(ms, "GET");
                JS_FreeCString(ctx, mptr);
                if (!is_get) {
                    JS_FreeValue(ctx, mv);
                    return wtgPromiseResolve(ctx, global, jsUndefined());
                }
            }
        }
        JS_FreeValue(ctx, mv);
    }

    const origin = wtgCacheOrigin(ctx, global);
    defer JS_FreeValue(ctx, origin);
    const full_url = wtgCacheResolveUrl(ctx, global, req);
    if (jsIsException(full_url)) return full_url;
    defer JS_FreeValue(ctx, full_url);
    const name = unsafe { JS_GetPropertyStr(ctx, this_val, "_name") };
    defer JS_FreeValue(ctx, name);

    let raw = jsNull();
    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    defer JS_FreeValue(ctx, gt);
    const native_match = if (wtgIsObj(gt)) unsafe { JS_GetPropertyStr(ctx, gt, "__capsurf_cache_match") } else jsUndefined();
    defer JS_FreeValue(ctx, native_match);
    if (JS_IsFunction(ctx, native_match)) {
        const args: [3]JSValue = [ origin, name, full_url ];
        raw = unsafe { JS_Call(ctx, native_match, gt, 3, @ptrCast(&args[0])) };
        if (jsIsException(raw)) {
            wtgClearExc(ctx);
            raw = jsNull();
        }
    } else {
        const c_atom = wtgCacheKeyAtom(ctx, origin, name);
        defer JS_FreeAtom(ctx, c_atom);
        const bucket = JS_GetProperty(ctx, mem_caches, c_atom);
        if (wtgIsObj(bucket)) {
            const u_atom = JS_ValueToAtom(ctx, full_url);
            const v = JS_GetProperty(ctx, bucket, u_atom);
            JS_FreeAtom(ctx, u_atom);
            if (jsToBool(ctx, v)) {
                raw = v;
            } else {
                JS_FreeValue(ctx, v);
            }
        }
        JS_FreeValue(ctx, bucket);
    }
    defer JS_FreeValue(ctx, raw);

    if (!jsToBool(ctx, raw)) {
        return wtgPromiseResolve(ctx, global, jsUndefined());
    }
    if (!ignore_vary && !wtgCacheVaryMatches(ctx, raw, req)) {
        return wtgPromiseResolve(ctx, global, jsUndefined());
    }
    return wtgCacheBuildResponse(ctx, global, raw, full_url);
}

@c fn wtgCacheDelete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const mem_caches = unsafe { func_data[0] };
    const req = wtgGetArg(argc, argv, 0);

    const origin = wtgCacheOrigin(ctx, global);
    defer JS_FreeValue(ctx, origin);
    const full_url = wtgCacheResolveUrl(ctx, global, req);
    if (jsIsException(full_url)) return full_url;
    defer JS_FreeValue(ctx, full_url);
    const name = unsafe { JS_GetPropertyStr(ctx, this_val, "_name") };
    defer JS_FreeValue(ctx, name);

    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    defer JS_FreeValue(ctx, gt);
    const native_del = if (wtgIsObj(gt)) unsafe { JS_GetPropertyStr(ctx, gt, "__capsurf_cache_delete") } else jsUndefined();
    defer JS_FreeValue(ctx, native_del);
    if (JS_IsFunction(ctx, native_del)) {
        const args: [3]JSValue = [ origin, name, full_url ];
        const r = unsafe { JS_Call(ctx, native_del, gt, 3, @ptrCast(&args[0])) };
        if (jsIsException(r)) return r;
        const b = jsToBool(ctx, r);
        JS_FreeValue(ctx, r);
        return wtgPromiseResolve(ctx, global, jsBool(b));
    }

    const c_atom = wtgCacheKeyAtom(ctx, origin, name);
    defer JS_FreeAtom(ctx, c_atom);
    const bucket = JS_GetProperty(ctx, mem_caches, c_atom);
    defer JS_FreeValue(ctx, bucket);
    if (!wtgIsObj(bucket)) return wtgPromiseResolve(ctx, global, jsBool(false));
    const u_atom = JS_ValueToAtom(ctx, full_url);
    defer JS_FreeAtom(ctx, u_atom);
    const existing = JS_GetProperty(ctx, bucket, u_atom);
    const had = !jsIsUndefined(existing);
    JS_FreeValue(ctx, existing);
    if (had) {
        * = JS_DeleteProperty(ctx, bucket, u_atom, 0);
    }
    return wtgPromiseResolve(ctx, global, jsBool(had));
}

@c fn wtgCacheAddThen(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const self_cache = unsafe { func_data[0] };
    const req = unsafe { func_data[1] };
    const res = wtgGetArg(argc, argv, 0);
    const put_fn = unsafe { JS_GetPropertyStr(ctx, self_cache, "put") };
    defer JS_FreeValue(ctx, put_fn);
    if (!JS_IsFunction(ctx, put_fn)) return jsUndefined();
    const args: [2]JSValue = [ req, res ];
    return unsafe { JS_Call(ctx, put_fn, self_cache, 2, @ptrCast(&args[0])) };
}

@c fn wtgCacheAdd(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const req = wtgGetArg(argc, argv, 0);
    const fetch_fn = unsafe { JS_GetPropertyStr(ctx, global, "fetch") };
    defer JS_FreeValue(ctx, fetch_fn);
    if (!JS_IsFunction(ctx, fetch_fn)) return webidlThrowTypeError(ctx, "fetch is not defined");
    const f_args: [1]JSValue = [ req ];
    const prom = unsafe { JS_Call(ctx, fetch_fn, jsUndefined(), 1, @ptrCast(&f_args[0])) };
    if (jsIsException(prom)) return prom;
    defer JS_FreeValue(ctx, prom);
    const then_fn = unsafe { JS_GetPropertyStr(ctx, prom, "then") };
    defer JS_FreeValue(ctx, then_fn);
    if (!JS_IsFunction(ctx, then_fn)) return JS_DupValue(ctx, prom);
    let fd: [2]JSValue = [ this_val, req ];
    const cb = unsafe { JS_NewCFunctionData2(ctx, wtgCacheAddThen, "addThen", 1, 0, 2, @ptrCast(&fd[0])) };
    defer JS_FreeValue(ctx, cb);
    const t_args: [1]JSValue = [ cb ];
    return unsafe { JS_Call(ctx, then_fn, prom, 1, @ptrCast(&t_args[0])) };
}

fn wtgCacheUrlMatches(ctx: *JSContext, u_val: JSValue, filter_url: JSValue, has_req: bool): bool {
    if (!has_req) return true;
    let u_len: usize = 0;
    const u_ptr = JS_ToCStringLen2(ctx, &u_len, u_val, 0);
    if (u_ptr == null) {
        wtgClearExc(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, u_ptr);
    let f_len: usize = 0;
    const f_ptr = JS_ToCStringLen2(ctx, &f_len, filter_url, 0);
    if (f_ptr == null) {
        wtgClearExc(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, f_ptr);
    return std.mem.eql(u8, unsafe { u_ptr.?[0..u_len] }, unsafe { f_ptr.?[0..f_len] });
}

@c fn wtgCacheKeys(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const mem_caches = unsafe { func_data[0] };
    const origin = wtgCacheOrigin(ctx, global);
    defer JS_FreeValue(ctx, origin);
    const name = unsafe { JS_GetPropertyStr(ctx, this_val, "_name") };
    defer JS_FreeValue(ctx, name);

    const has_req = argc > 0 && !jsIsUndefined(unsafe { argv[0] }) && !jsIsNull(unsafe { argv[0] });
    let filter_url = jsUndefined();
    if (has_req) {
        filter_url = wtgCacheResolveUrl(ctx, global, wtgGetArg(argc, argv, 0));
        if (jsIsException(filter_url)) return filter_url;
    }
    defer JS_FreeValue(ctx, filter_url);

    const reqs = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, reqs);

    let k_arr = jsUndefined();
    let used_native = false;
    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    defer JS_FreeValue(ctx, gt);
    const native_keys = if (wtgIsObj(gt)) unsafe { JS_GetPropertyStr(ctx, gt, "__capsurf_cache_keys") } else jsUndefined();
    defer JS_FreeValue(ctx, native_keys);
    if (JS_IsFunction(ctx, native_keys)) {
        used_native = true;
        const n_args: [2]JSValue = [ origin, name ];
        const r = unsafe { JS_Call(ctx, native_keys, gt, 2, @ptrCast(&n_args[0])) };
        if (!jsIsException(r)) {
            if (JS_IsArray(r)) {
                k_arr = r;
            } else {
                JS_FreeValue(ctx, r);
            }
        } else {
            wtgClearExc(ctx);
        }
    }
    if (!used_native) {
        const c_atom = wtgCacheKeyAtom(ctx, origin, name);
        defer JS_FreeAtom(ctx, c_atom);
        const bucket = JS_GetProperty(ctx, mem_caches, c_atom);
        defer JS_FreeValue(ctx, bucket);
        if (wtgIsObj(bucket)) {
            const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
            defer JS_FreeValue(ctx, obj_ctor);
            const keys_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "keys") };
            defer JS_FreeValue(ctx, keys_fn);
            if (JS_IsFunction(ctx, keys_fn)) {
                const k_args: [1]JSValue = [ bucket ];
                const r = unsafe { JS_Call(ctx, keys_fn, obj_ctor, 1, @ptrCast(&k_args[0])) };
                if (!jsIsException(r)) {
                    k_arr = r;
                } else {
                    wtgClearExc(ctx);
                }
            }
        }
    }
    defer JS_FreeValue(ctx, k_arr);

    if (JS_IsArray(k_arr)) {
        const req_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Request") };
        defer JS_FreeValue(ctx, req_ctor);
        if (JS_IsFunction(ctx, req_ctor)) {
            const len_v = unsafe { JS_GetPropertyStr(ctx, k_arr, "length") };
            let n: i32 = 0;
            * = JS_ToInt32(ctx, &n, len_v);
            JS_FreeValue(ctx, len_v);
            let i: i32 = 0;
            let out_idx: u32 = 0;
            while (i < n) : (i += 1) {
                const entry = JS_GetPropertyUint32(ctx, k_arr, @intCast(i));
                let u_val = entry;
                let req_flags: i32 = 0;
                if (wtgIsObj(entry)) {
                    u_val = unsafe { JS_GetPropertyStr(ctx, entry, "url") };
                    const rf_v = unsafe { JS_GetPropertyStr(ctx, entry, "reqFlags") };
                    * = JS_ToInt32(ctx, &req_flags, rf_v);
                    JS_FreeValue(ctx, rf_v);
                    JS_FreeValue(ctx, entry);
                }
                if (!wtgCacheUrlMatches(ctx, u_val, filter_url, has_req)) {
                    JS_FreeValue(ctx, u_val);
                    continue;
                }
                const r_args: [1]JSValue = [ u_val ];
                const r_obj = unsafe { JS_CallConstructor(ctx, req_ctor, 1, @ptrCast(&r_args[0])) };
                JS_FreeValue(ctx, u_val);
                if (!jsIsException(r_obj)) {
                    if ((req_flags & 1) != 0) {
                        unsafe { * = JS_DefinePropertyValueStr(ctx, r_obj, "isReloadNavigation", jsBool(true), JS_PROP_CONFIGURABLE); }
                    }
                    if ((req_flags & 2) != 0) {
                        unsafe { * = JS_DefinePropertyValueStr(ctx, r_obj, "isHistoryNavigation", jsBool(true), JS_PROP_CONFIGURABLE); }
                    }
                    * = JS_SetPropertyUint32(ctx, reqs, out_idx, r_obj);
                    out_idx += 1;
                } else {
                    wtgClearExc(ctx);
                }
            }
        }
    }
    return wtgPromiseResolve(ctx, global, reqs);
}

@c fn wtgCacheMatchAll(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const mem_caches = unsafe { func_data[0] };
    const origin = wtgCacheOrigin(ctx, global);
    defer JS_FreeValue(ctx, origin);
    const name = unsafe { JS_GetPropertyStr(ctx, this_val, "_name") };
    defer JS_FreeValue(ctx, name);

    const out = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, out);

    const has_req = argc > 0 && !jsIsUndefined(unsafe { argv[0] }) && !jsIsNull(unsafe { argv[0] });
    if (has_req) {
        const req = wtgGetArg(argc, argv, 0);
        const full_url = wtgCacheResolveUrl(ctx, global, req);
        if (jsIsException(full_url)) return full_url;
        defer JS_FreeValue(ctx, full_url);

        let raw = jsNull();
        const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
        defer JS_FreeValue(ctx, gt);
        const native_match = if (wtgIsObj(gt)) unsafe { JS_GetPropertyStr(ctx, gt, "__capsurf_cache_match") } else jsUndefined();
        defer JS_FreeValue(ctx, native_match);
        if (JS_IsFunction(ctx, native_match)) {
            const args: [3]JSValue = [ origin, name, full_url ];
            raw = unsafe { JS_Call(ctx, native_match, gt, 3, @ptrCast(&args[0])) };
            if (jsIsException(raw)) {
                wtgClearExc(ctx);
                raw = jsNull();
            }
        } else {
            const c_atom = wtgCacheKeyAtom(ctx, origin, name);
            defer JS_FreeAtom(ctx, c_atom);
            const bucket = JS_GetProperty(ctx, mem_caches, c_atom);
            if (wtgIsObj(bucket)) {
                const u_atom = JS_ValueToAtom(ctx, full_url);
                const v = JS_GetProperty(ctx, bucket, u_atom);
                JS_FreeAtom(ctx, u_atom);
                if (jsToBool(ctx, v)) {
                    raw = v;
                } else {
                    JS_FreeValue(ctx, v);
                }
            }
            JS_FreeValue(ctx, bucket);
        }
        defer JS_FreeValue(ctx, raw);

        if (jsToBool(ctx, raw)) {
            const resp = wtgCacheBuildResponseValue(ctx, global, raw, full_url);
            if (!jsIsUndefined(resp) && !jsIsException(resp)) {
                * = JS_SetPropertyUint32(ctx, out, 0, resp);
            } else {
                JS_FreeValue(ctx, resp);
            }
        }
        return wtgPromiseResolve(ctx, global, out);
    }

    const c_atom = wtgCacheKeyAtom(ctx, origin, name);
    defer JS_FreeAtom(ctx, c_atom);
    const bucket = JS_GetProperty(ctx, mem_caches, c_atom);
    defer JS_FreeValue(ctx, bucket);
    if (wtgIsObj(bucket)) {
        const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
        defer JS_FreeValue(ctx, obj_ctor);
        const keys_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "keys") };
        defer JS_FreeValue(ctx, keys_fn);
        if (JS_IsFunction(ctx, keys_fn)) {
            const k_args: [1]JSValue = [ bucket ];
            const k_arr = unsafe { JS_Call(ctx, keys_fn, obj_ctor, 1, @ptrCast(&k_args[0])) };
            if (!jsIsException(k_arr)) {
                const len_v = unsafe { JS_GetPropertyStr(ctx, k_arr, "length") };
                let n: i32 = 0;
                * = JS_ToInt32(ctx, &n, len_v);
                JS_FreeValue(ctx, len_v);
                let i: i32 = 0;
                let out_idx: u32 = 0;
                while (i < n) : (i += 1) {
                    const u_val = JS_GetPropertyUint32(ctx, k_arr, @intCast(i));
                    const u_atom = JS_ValueToAtom(ctx, u_val);
                    const raw = JS_GetProperty(ctx, bucket, u_atom);
                    JS_FreeAtom(ctx, u_atom);
                    if (jsToBool(ctx, raw)) {
                        const resp = wtgCacheBuildResponseValue(ctx, global, raw, u_val);
                        if (!jsIsUndefined(resp) && !jsIsException(resp)) {
                            * = JS_SetPropertyUint32(ctx, out, out_idx, resp);
                            out_idx += 1;
                        } else {
                            JS_FreeValue(ctx, resp);
                        }
                    }
                    JS_FreeValue(ctx, raw);
                    JS_FreeValue(ctx, u_val);
                }
            } else {
                wtgClearExc(ctx);
            }
            JS_FreeValue(ctx, k_arr);
        }
    }
    return wtgPromiseResolve(ctx, global, out);
}

@c fn wtgCacheStorageCtor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return wtgNewInstanceFromTarget(ctx, this_val);
}

fn wtgIsOpaqueSandboxContext(ctx: *JSContext, global: JSValue, this_val: JSValue): bool {
    if (wtgIsObj(this_val)) {
        const osb_t = unsafe { JS_GetPropertyStr(ctx, this_val, "_opaqueSandbox") };
        const is_t = jsToBool(ctx, osb_t);
        JS_FreeValue(ctx, osb_t);
        if (is_t) return true;
    }
    const osb_g = unsafe { JS_GetPropertyStr(ctx, global, "_opaqueSandbox") };
    const is_g = jsToBool(ctx, osb_g);
    JS_FreeValue(ctx, osb_g);
    if (is_g) return true;

    const win = unsafe { JS_GetPropertyStr(ctx, global, "window") };
    defer JS_FreeValue(ctx, win);
    if (wtgIsObj(win)) {
        const osb_w = unsafe { JS_GetPropertyStr(ctx, win, "_opaqueSandbox") };
        const is_w = jsToBool(ctx, osb_w);
        JS_FreeValue(ctx, osb_w);
        if (is_w) return true;
    }

    const origin = wtgCacheOrigin(ctx, global);
    defer JS_FreeValue(ctx, origin);
    const alloc = std.heap.c_allocator;
    const orig_s = wtgToSlice(ctx, alloc, origin);
    defer unsafe { alloc.free(orig_s); }
    if (std.mem.eql(u8, orig_s, "null")) return true;

    return false;
}

fn wtgRejectCacheStorageSecurityError(ctx: *JSContext, global: JSValue, method_name: []const u8): JSValue {
    const de_ctor = unsafe { JS_GetPropertyStr(ctx, global, "DOMException") };
    defer JS_FreeValue(ctx, de_ctor);
    let msg_buf: [192]u8 = undefined;
    const msg = std.fmt.bufPrint(&msg_buf, "Failed to execute '{s}' on 'CacheStorage': An attempt was made to break through the security policy of the user agent.", .{method_name}) catch "CacheStorage access is denied in a sandboxed context.";
    const msg_js = jsNewString(ctx, msg);
    defer JS_FreeValue(ctx, msg_js);
    if (JS_IsFunction(ctx, de_ctor)) {
        const name_js = jsNewString(ctx, "SecurityError");
        defer JS_FreeValue(ctx, name_js);
        const args: [2]JSValue = [ msg_js, name_js ];
        const ex = unsafe { JS_CallConstructor(ctx, de_ctor, 2, @ptrCast(&args[0])) };
        if (!jsIsException(ex)) {
            defer JS_FreeValue(ctx, ex);
            return wtgPromiseReject(ctx, global, ex);
        }
        wtgClearExc(ctx);
    }
    return wtgPromiseReject(ctx, global, msg_js);
}

@c fn wtgCacheStorageOpen(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (wtgIsOpaqueSandboxContext(ctx, global, this_val)) {
        return wtgRejectCacheStorageSecurityError(ctx, global, "open");
    }
    const cache_ctor = unsafe { func_data[0] };
    const name_s = wtgToJsString(ctx, wtgGetArg(argc, argv, 0));
    if (jsIsException(name_s)) return name_s;
    defer JS_FreeValue(ctx, name_s);
    const args: [1]JSValue = [ name_s ];
    const inst = unsafe { JS_CallConstructor(ctx, cache_ctor, 1, @ptrCast(&args[0])) };
    if (jsIsException(inst)) return inst;
    defer JS_FreeValue(ctx, inst);
    return wtgPromiseResolve(ctx, global, inst);
}

@c fn wtgCacheStorageHas(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (wtgIsOpaqueSandboxContext(ctx, global, this_val)) {
        return wtgRejectCacheStorageSecurityError(ctx, global, "has");
    }
    const mem_caches = unsafe { func_data[0] };
    const origin = wtgCacheOrigin(ctx, global);
    defer JS_FreeValue(ctx, origin);
    const name_s = wtgToJsString(ctx, wtgGetArg(argc, argv, 0));
    if (jsIsException(name_s)) return name_s;
    defer JS_FreeValue(ctx, name_s);

    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    defer JS_FreeValue(ctx, gt);
    const native_has = if (wtgIsObj(gt)) unsafe { JS_GetPropertyStr(ctx, gt, "__capsurf_cache_has") } else jsUndefined();
    defer JS_FreeValue(ctx, native_has);
    if (JS_IsFunction(ctx, native_has)) {
        const args: [2]JSValue = [ origin, name_s ];
        const r = unsafe { JS_Call(ctx, native_has, gt, 2, @ptrCast(&args[0])) };
        if (jsIsException(r)) return r;
        const b = jsToBool(ctx, r);
        JS_FreeValue(ctx, r);
        return wtgPromiseResolve(ctx, global, jsBool(b));
    }

    const c_atom = wtgCacheKeyAtom(ctx, origin, name_s);
    defer JS_FreeAtom(ctx, c_atom);
    const bucket = JS_GetProperty(ctx, mem_caches, c_atom);
    const has = !jsIsUndefined(bucket);
    JS_FreeValue(ctx, bucket);
    return wtgPromiseResolve(ctx, global, jsBool(has));
}

@c fn wtgCacheStorageDelete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (wtgIsOpaqueSandboxContext(ctx, global, this_val)) {
        return wtgRejectCacheStorageSecurityError(ctx, global, "delete");
    }
    const mem_caches = unsafe { func_data[0] };
    const origin = wtgCacheOrigin(ctx, global);
    defer JS_FreeValue(ctx, origin);
    const name_s = wtgToJsString(ctx, wtgGetArg(argc, argv, 0));
    if (jsIsException(name_s)) return name_s;
    defer JS_FreeValue(ctx, name_s);

    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    defer JS_FreeValue(ctx, gt);
    const native_del = if (wtgIsObj(gt)) unsafe { JS_GetPropertyStr(ctx, gt, "__capsurf_cache_delete") } else jsUndefined();
    defer JS_FreeValue(ctx, native_del);
    if (JS_IsFunction(ctx, native_del)) {
        const empty = jsNewString(ctx, "");
        defer JS_FreeValue(ctx, empty);
        const args: [3]JSValue = [ origin, name_s, empty ];
        const r = unsafe { JS_Call(ctx, native_del, gt, 3, @ptrCast(&args[0])) };
        if (jsIsException(r)) return r;
        const b = jsToBool(ctx, r);
        JS_FreeValue(ctx, r);
        return wtgPromiseResolve(ctx, global, jsBool(b));
    }

    const c_atom = wtgCacheKeyAtom(ctx, origin, name_s);
    defer JS_FreeAtom(ctx, c_atom);
    const bucket = JS_GetProperty(ctx, mem_caches, c_atom);
    const had = !jsIsUndefined(bucket);
    JS_FreeValue(ctx, bucket);
    if (had) {
        * = JS_DeleteProperty(ctx, mem_caches, c_atom, 0);
    }
    return wtgPromiseResolve(ctx, global, jsBool(had));
}

@c fn wtgCacheStorageMatch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (wtgIsOpaqueSandboxContext(ctx, global, this_val)) {
        return wtgRejectCacheStorageSecurityError(ctx, global, "match");
    }
    const req = wtgGetArg(argc, argv, 0);
    const origin = wtgCacheOrigin(ctx, global);
    defer JS_FreeValue(ctx, origin);
    const full_url = wtgCacheResolveUrl(ctx, global, req);
    if (jsIsException(full_url)) return full_url;
    defer JS_FreeValue(ctx, full_url);

    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    defer JS_FreeValue(ctx, gt);
    const native_match = if (wtgIsObj(gt)) unsafe { JS_GetPropertyStr(ctx, gt, "__capsurf_cache_match") } else jsUndefined();
    defer JS_FreeValue(ctx, native_match);
    if (JS_IsFunction(ctx, native_match)) {
        const empty = jsNewString(ctx, "");
        defer JS_FreeValue(ctx, empty);
        const args: [3]JSValue = [ origin, empty, full_url ];
        const raw = unsafe { JS_Call(ctx, native_match, gt, 3, @ptrCast(&args[0])) };
        if (jsIsException(raw)) {
            wtgClearExc(ctx);
            return wtgPromiseResolve(ctx, global, jsUndefined());
        }
        defer JS_FreeValue(ctx, raw);
        if (!jsToBool(ctx, raw)) {
            return wtgPromiseResolve(ctx, global, jsUndefined());
        }
        return wtgCacheBuildResponse(ctx, global, raw, full_url);
    }
    return wtgPromiseResolve(ctx, global, jsUndefined());
}

@c fn wtgCacheStorageKeys(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc; * = argv; * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (wtgIsOpaqueSandboxContext(ctx, global, this_val)) {
        return wtgRejectCacheStorageSecurityError(ctx, global, "keys");
    }
    const mem_caches = unsafe { func_data[0] };
    const out_arr = JS_NewArray(ctx);
    if (mem_caches.tag == JS_TAG_OBJECT && !jsIsNull(mem_caches)) {
        const origin_v = wtgCacheOrigin(ctx, global);
        defer JS_FreeValue(ctx, origin_v);
        let olen: usize = 0;
        const optr = JS_ToCStringLen2(ctx, &olen, origin_v, 0);
        defer if (optr != null) JS_FreeCString(ctx, optr);
        const origin = if (optr != null) unsafe { optr.?[0..olen] } else "";
        let pfx_buf: [512]u8 = [0; 512];
        const pfx = std.fmt.bufPrint(&pfx_buf, "{s}|", .{origin}) catch "";
        const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
        if (obj_ctor.tag == JS_TAG_OBJECT && !jsIsNull(obj_ctor)) {
            const keys_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "keys") };
            if (JS_IsFunction(ctx, keys_fn)) {
                let kargs: [1]JSValue = [mem_caches];
                const karr = unsafe { JS_Call(ctx, keys_fn, obj_ctor, 1, @ptrCast(&kargs[0])) };
                if (!jsIsException(karr) && karr.tag == JS_TAG_OBJECT) {
                    const lv = unsafe { JS_GetPropertyStr(ctx, karr, "length") };
                    let klen: i32 = 0;
                    * = JS_ToInt32(ctx, &klen, lv);
                    JS_FreeValue(ctx, lv);
                    let out_i: u32 = 0;
                    let ki: i32 = 0;
                    while (ki < klen) : (ki += 1) {
                        const kv = unsafe { JS_GetPropertyUint32(ctx, karr, @intCast(ki)) };
                        if (kv.tag == JS_TAG_STRING) {
                            let slen: usize = 0;
                            const sptr = JS_ToCStringLen2(ctx, &slen, kv, 0);
                            if (sptr != null) {
                                const ks = unsafe { sptr.?[0..slen] };
                                if (pfx.len > 0 && std.mem.startsWith(u8, ks, pfx)) {
                                    * = unsafe { JS_SetPropertyUint32(ctx, out_arr, out_i, jsNewString(ctx, ks[pfx.len..])) };
                                    out_i += 1;
                                }
                                JS_FreeCString(ctx, sptr);
                            }
                        }
                        JS_FreeValue(ctx, kv);
                    }
                    JS_FreeValue(ctx, karr);
                } else if (jsIsException(karr)) {
                    wtgClearExc(ctx);
                } else {
                    JS_FreeValue(ctx, karr);
                }
            }
            JS_FreeValue(ctx, keys_fn);
        }
        JS_FreeValue(ctx, obj_ctor);
    }
    return wtgPromiseResolve(ctx, global, out_arr);
}

pub fn installCacheAndStorage(ctx: *JSContext, global: JSValue) {
    const mem_caches = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, mem_caches);
    let mc_arr: [1]JSValue = [ mem_caches ];

    const cache_ctor = JS_NewCFunction2(ctx, wtgCacheCtor, "Cache", 1, WTG_CFUNC_CONSTRUCTOR_OR_FUNC, 0);
    const cache_proto = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, cache_proto, "put", JS_NewCFunctionData2(ctx, wtgCachePut, "put", 2, 0, 1, @ptrCast(&mc_arr[0])));
        * = JS_SetPropertyStr(ctx, cache_proto, "match", JS_NewCFunctionData2(ctx, wtgCacheMatch, "match", 1, 0, 1, @ptrCast(&mc_arr[0])));
        * = JS_SetPropertyStr(ctx, cache_proto, "matchAll", JS_NewCFunctionData2(ctx, wtgCacheMatchAll, "matchAll", 0, 0, 1, @ptrCast(&mc_arr[0])));
        * = JS_SetPropertyStr(ctx, cache_proto, "delete", JS_NewCFunctionData2(ctx, wtgCacheDelete, "delete", 1, 0, 1, @ptrCast(&mc_arr[0])));
        * = JS_SetPropertyStr(ctx, cache_proto, "keys", JS_NewCFunctionData2(ctx, wtgCacheKeys, "keys", 0, 0, 1, @ptrCast(&mc_arr[0])));
    }
    webidlDefineMethod(ctx, cache_proto, "add", wtgCacheAdd, 1);
    JS_SetConstructor(ctx, cache_ctor, cache_proto);
    JS_FreeValue(ctx, cache_proto);

    const cs_ctor = JS_NewCFunction2(ctx, wtgCacheStorageCtor, "CacheStorage", 0, WTG_CFUNC_CONSTRUCTOR_OR_FUNC, 0);
    const cs_proto = JS_NewObject(ctx);
    let cc_arr: [1]JSValue = [ cache_ctor ];
    unsafe {
        * = JS_SetPropertyStr(ctx, cs_proto, "open", JS_NewCFunctionData2(ctx, wtgCacheStorageOpen, "open", 1, 0, 1, @ptrCast(&cc_arr[0])));
        * = JS_SetPropertyStr(ctx, cs_proto, "has", JS_NewCFunctionData2(ctx, wtgCacheStorageHas, "has", 1, 0, 1, @ptrCast(&mc_arr[0])));
        * = JS_SetPropertyStr(ctx, cs_proto, "delete", JS_NewCFunctionData2(ctx, wtgCacheStorageDelete, "delete", 1, 0, 1, @ptrCast(&mc_arr[0])));
        * = JS_SetPropertyStr(ctx, cs_proto, "keys", JS_NewCFunctionData2(ctx, wtgCacheStorageKeys, "keys", 0, 0, 1, @ptrCast(&mc_arr[0])));
    }
    webidlDefineMethod(ctx, cs_proto, "match", wtgCacheStorageMatch, 1);
    JS_SetConstructor(ctx, cs_ctor, cs_proto);
    JS_FreeValue(ctx, cs_proto);

    const caches_inst = unsafe { JS_CallConstructor(ctx, cs_ctor, 0, @ptrCast(&cs_ctor)) };
    wtgSetGlobalAll(ctx, global, "Cache", cache_ctor);
    wtgSetGlobalAll(ctx, global, "CacheStorage", cs_ctor);
    if (!jsIsException(caches_inst)) {
        wtgSetGlobalAll(ctx, global, "caches", caches_inst);
        JS_FreeValue(ctx, caches_inst);
    } else {
        wtgClearExc(ctx);
    }
    JS_FreeValue(ctx, cache_ctor);
    JS_FreeValue(ctx, cs_ctor);
}

fn wtgIsFeatureDelim(ch: u8): bool {
    return ch == ',' || ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
}

fn wtgParseBoolFeatureValue(s: []const u8, eq_idx: usize): bool {
    let p: usize = eq_idx + 1;
    while (p < s.len && (s[p] == ' ' || s[p] == '\t' || s[p] == '\n' || s[p] == '\r')) : (p += 1) {}
    const start = p;
    while (p < s.len && !wtgIsFeatureDelim(s[p]) && s[p] != ';') : (p += 1) {}
    const val = s[start..p];
    if (val.len == 0) return true;
    if (std.ascii.eqlIgnoreCase(val, "yes")) return true;
    let q: usize = 0;
    if (val[0] == '+' || val[0] == '-') {
        q = 1;
    }
    if (q < val.len && val[q] >= '0' && val[q] <= '9') {
        let nonzero = false;
        while (q < val.len && val[q] >= '0' && val[q] <= '9') : (q += 1) {
            if (val[q] != '0') nonzero = true;
        }
        return nonzero;
    }
    return false;
}

fn wtgHasNoopenerFeature(s: []const u8): bool {
    const kw1 = "noopener";
    const kw2 = "noreferrer";
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const at_start = (i == 0) || wtgIsFeatureDelim(s[i - 1]);
        if (!at_start) continue;
        if (i + kw1.len <= s.len && std.ascii.eqlIgnoreCase(s[i..(i + kw1.len)], kw1)) {
            const after = i + kw1.len;
            if (after == s.len || wtgIsFeatureDelim(s[after])) return true;
            if (s[after] == '=' && wtgParseBoolFeatureValue(s, after)) return true;
        }
        if (i + kw2.len <= s.len && std.ascii.eqlIgnoreCase(s[i..(i + kw2.len)], kw2)) {
            const after = i + kw2.len;
            if (after == s.len || wtgIsFeatureDelim(s[after])) return true;
            if (s[after] == '=' && wtgParseBoolFeatureValue(s, after)) return true;
        }
    }
    return false;
}

@c fn wtgPopupAddEventListener(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const listeners = unsafe { func_data[0] };
    const k = wtgToJsString(ctx, wtgGetArg(argc, argv, 0));
    if (jsIsException(k)) return k;
    const atom = JS_ValueToAtom(ctx, k);
    JS_FreeValue(ctx, k);
    defer JS_FreeAtom(ctx, atom);

    let arr = JS_GetProperty(ctx, listeners, atom);
    if (!JS_IsArray(arr)) {
        JS_FreeValue(ctx, arr);
        arr = JS_NewArray(ctx);
        * = JS_SetProperty(ctx, listeners, atom, JS_DupValue(ctx, arr));
    }
    defer JS_FreeValue(ctx, arr);

    const cb = wtgGetArg(argc, argv, 1);
    if (JS_IsFunction(ctx, cb)) {
        const len_v = unsafe { JS_GetPropertyStr(ctx, arr, "length") };
        let n: i32 = 0;
        * = JS_ToInt32(ctx, &n, len_v);
        JS_FreeValue(ctx, len_v);
        let found = false;
        let i: i32 = 0;
        while (i < n) : (i += 1) {
            const item = JS_GetPropertyUint32(ctx, arr, @intCast(i));
            const eq = wtgSameObj(item, cb);
            JS_FreeValue(ctx, item);
            if (eq) { found = true; break; }
        }
        if (!found) {
            * = JS_SetPropertyUint32(ctx, arr, @intCast(n), JS_DupValue(ctx, cb));
        }
    }
    return jsUndefined();
}

@c fn wtgPopupRemoveEventListener(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const listeners = unsafe { func_data[0] };
    const k = wtgToJsString(ctx, wtgGetArg(argc, argv, 0));
    if (jsIsException(k)) return k;
    const atom = JS_ValueToAtom(ctx, k);
    JS_FreeValue(ctx, k);
    defer JS_FreeAtom(ctx, atom);

    const arr = JS_GetProperty(ctx, listeners, atom);
    defer JS_FreeValue(ctx, arr);
    if (!JS_IsArray(arr)) return jsUndefined();

    const cb = wtgGetArg(argc, argv, 1);
    const splice_fn = unsafe { JS_GetPropertyStr(ctx, arr, "splice") };
    defer JS_FreeValue(ctx, splice_fn);
    const len_v = unsafe { JS_GetPropertyStr(ctx, arr, "length") };
    let n: i32 = 0;
    * = JS_ToInt32(ctx, &n, len_v);
    JS_FreeValue(ctx, len_v);

    let i: i32 = 0;
    while (i < n) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, arr, @intCast(i));
        const eq = wtgSameObj(item, cb);
        JS_FreeValue(ctx, item);
        if (eq) {
            if (JS_IsFunction(ctx, splice_fn)) {
                const s_args: [2]JSValue = [ jsInt(i), jsInt(1) ];
                const r = unsafe { JS_Call(ctx, splice_fn, arr, 2, @ptrCast(&s_args[0])) };
                if (jsIsException(r)) wtgClearExc(ctx);
                JS_FreeValue(ctx, r);
            }
            break;
        }
    }
    return jsUndefined();
}

@c fn wtgPopupDispatchEvent(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const listeners = unsafe { func_data[0] };
    const popup_win = unsafe { func_data[1] };
    const ev = wtgGetArg(argc, argv, 0);
    const ev_type = if (wtgIsObj(ev)) unsafe { JS_GetPropertyStr(ctx, ev, "type") } else jsUndefined();
    defer JS_FreeValue(ctx, ev_type);

    const k = wtgToJsString(ctx, ev_type);
    if (jsIsException(k)) {
        wtgClearExc(ctx);
        return jsBool(true);
    }
    const atom = JS_ValueToAtom(ctx, k);
    const arr = JS_GetProperty(ctx, listeners, atom);
    JS_FreeAtom(ctx, atom);
    if (JS_IsArray(arr)) {
        const slice_fn = unsafe { JS_GetPropertyStr(ctx, arr, "slice") };
        const copy = if (JS_IsFunction(ctx, slice_fn)) unsafe { JS_Call(ctx, slice_fn, arr, 0, @ptrCast(&slice_fn)) } else JS_DupValue(ctx, arr);
        JS_FreeValue(ctx, slice_fn);
        if (!jsIsException(copy) && JS_IsArray(copy)) {
            const len_v = unsafe { JS_GetPropertyStr(ctx, copy, "length") };
            let n: i32 = 0;
            * = JS_ToInt32(ctx, &n, len_v);
            JS_FreeValue(ctx, len_v);
            let i: i32 = 0;
            while (i < n) : (i += 1) {
                const cb = JS_GetPropertyUint32(ctx, copy, @intCast(i));
                if (JS_IsFunction(ctx, cb)) {
                    const c_args: [1]JSValue = [ ev ];
                    const r = unsafe { JS_Call(ctx, cb, popup_win, 1, @ptrCast(&c_args[0])) };
                    if (jsIsException(r)) wtgClearExc(ctx);
                    JS_FreeValue(ctx, r);
                }
                JS_FreeValue(ctx, cb);
            }
        } else {
            wtgClearExc(ctx);
        }
        JS_FreeValue(ctx, copy);
    }
    JS_FreeValue(ctx, arr);

    if (jsToBool(ctx, ev_type)) {
        const alloc = std.heap.c_allocator;
        const ts = wtgToSlice(ctx, alloc, k);
        defer unsafe { alloc.free(ts); }
        const on_key = std.fmt.allocPrint(alloc, "on{s}", .{ ts }) catch "";
        if (on_key.len > 0) {
            defer unsafe { alloc.free(on_key); }
            const on_atom = unsafe { JS_NewAtomLen(ctx, on_key.ptr, on_key.len) };
            const on_prop = JS_GetProperty(ctx, popup_win, on_atom);
            JS_FreeAtom(ctx, on_atom);
            if (JS_IsFunction(ctx, on_prop)) {
                const c_args: [1]JSValue = [ ev ];
                const r = unsafe { JS_Call(ctx, on_prop, popup_win, 1, @ptrCast(&c_args[0])) };
                if (jsIsException(r)) wtgClearExc(ctx);
                JS_FreeValue(ctx, r);
            }
            JS_FreeValue(ctx, on_prop);
        }
    }
    JS_FreeValue(ctx, k);
    return jsBool(true);
}

@c fn wtgPopupLengthGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const doc = unsafe { JS_GetPropertyStr(ctx, this_val, "document") };
    defer JS_FreeValue(ctx, doc);
    if (!wtgIsObj(doc)) return jsInt(0);
    const qsa = unsafe { JS_GetPropertyStr(ctx, doc, "querySelectorAll") };
    defer JS_FreeValue(ctx, qsa);
    if (!JS_IsFunction(ctx, qsa)) return jsInt(0);
    const sel = jsNewString(ctx, "iframe, frame");
    defer JS_FreeValue(ctx, sel);
    let args: [1]JSValue = [ sel ];
    const list = unsafe { JS_Call(ctx, qsa, doc, 1, @ptrCast(&args[0])) };
    defer JS_FreeValue(ctx, list);
    if (jsIsException(list)) {
        wtgClearExc(ctx);
        return jsInt(0);
    }
    if (!wtgIsObj(list)) return jsInt(0);
    const len_v = unsafe { JS_GetPropertyStr(ctx, list, "length") };
    defer JS_FreeValue(ctx, len_v);
    let n: i32 = 0;
    * = JS_ToInt32(ctx, &n, len_v);
    return jsInt(n);
}

@c fn wtgPopupFetch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    * = func_data;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fetch_fn = unsafe { JS_GetPropertyStr(ctx, global, "fetch") };
    defer JS_FreeValue(ctx, fetch_fn);
    if (!JS_IsFunction(ctx, fetch_fn)) return jsUndefined();
    const args: [2]JSValue = [ wtgGetArg(argc, argv, 0), wtgGetArg(argc, argv, 1) ];
    return unsafe { JS_Call(ctx, fetch_fn, global, 2, @ptrCast(&args[0])) };
}

@c fn wtgPopupPostMessage(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const popup_win = unsafe { func_data[0] };
    const pm_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_postMessage") };
    defer JS_FreeValue(ctx, pm_fn);
    if (JS_IsFunction(ctx, pm_fn)) {
        const args: [4]JSValue = [ popup_win, wtgGetArg(argc, argv, 0), wtgGetArg(argc, argv, 1), wtgGetArg(argc, argv, 2) ];
        return unsafe { JS_Call(ctx, pm_fn, global, 4, @ptrCast(&args[0])) };
    }
    return jsUndefined();
}

fn wtgPopupDispatchSimpleEvent(ctx: *JSContext, global: JSValue, popup_win: JSValue, ev_name: []const u8) {
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);
    const disp_fn = unsafe { JS_GetPropertyStr(ctx, popup_win, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp_fn);
    if (!JS_IsFunction(ctx, ev_ctor) || !JS_IsFunction(ctx, disp_fn)) return;

    const init_obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(false));
        * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false));
    }
    const ev_name_v = jsNewString(ctx, ev_name);
    const ev_args: [2]JSValue = [ ev_name_v, init_obj ];
    const ev_obj = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&ev_args[0])) };
    JS_FreeValue(ctx, ev_name_v);
    JS_FreeValue(ctx, init_obj);
    if (jsIsException(ev_obj)) {
        wtgClearExc(ctx);
        return;
    }
    const d_args: [1]JSValue = [ ev_obj ];
    const r = unsafe { JS_Call(ctx, disp_fn, popup_win, 1, @ptrCast(&d_args[0])) };
    if (jsIsException(r)) wtgClearExc(ctx);
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, ev_obj);
}

fn wtgSameObj(a: JSValue, b: JSValue): bool {
    return a.tag == b.tag && a.u.uint64 == b.u.uint64;
}

fn wtgIsSameOrDescendantWin(ctx: *JSContext, target_win: JSValue, candidate_win: JSValue): bool {
    if (!wtgIsObj(target_win) || !wtgIsObj(candidate_win)) return false;
    let cur = JS_DupValue(ctx, candidate_win);
    let depth: i32 = 0;
    while (depth < 16) : (depth += 1) {
        if (wtgSameObj(cur, target_win)) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        let next = unsafe { JS_GetPropertyStr(ctx, cur, "parent") };
        if (jsIsException(next)) {
            wtgClearExc(ctx);
            next = jsUndefined();
        }
        if (!wtgIsObj(next) || wtgSameObj(next, cur)) {
            JS_FreeValue(ctx, next);
            next = jsUndefined();
            const fe = unsafe { JS_GetPropertyStr(ctx, cur, "frameElement") };
            if (jsIsException(fe)) {
                wtgClearExc(ctx);
            } else if (wtgIsObj(fe)) {
                const od = unsafe { JS_GetPropertyStr(ctx, fe, "ownerDocument") };
                if (jsIsException(od)) {
                    wtgClearExc(ctx);
                } else if (wtgIsObj(od)) {
                    next = unsafe { JS_GetPropertyStr(ctx, od, "defaultView") };
                    if (jsIsException(next)) {
                        wtgClearExc(ctx);
                        next = jsUndefined();
                    }
                }
                JS_FreeValue(ctx, od);
            }
            JS_FreeValue(ctx, fe);
        }
        if (!wtgIsObj(next) || wtgSameObj(next, cur)) {
            JS_FreeValue(ctx, next);
            JS_FreeValue(ctx, cur);
            return false;
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

@c fn wtgPopupClose(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const closed_v = unsafe { JS_GetPropertyStr(ctx, this_val, "closed") };
    const is_closed = jsToBool(ctx, closed_v);
    JS_FreeValue(ctx, closed_v);
    if (is_closed) return jsUndefined();

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const popup_win = unsafe { func_data[0] };
    const fallback_doc = unsafe { func_data[1] };

    let cur_doc = unsafe { JS_GetPropertyStr(ctx, popup_win, "document") };
    if (!jsToBool(ctx, cur_doc)) {
        JS_FreeValue(ctx, cur_doc);
        cur_doc = JS_DupValue(ctx, fallback_doc);
    }
    if (wtgIsObj(cur_doc)) {
        const qsa_fn = unsafe { JS_GetPropertyStr(ctx, cur_doc, "querySelectorAll") };
        const disc_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_on_iframe_disconnected") };
        if (JS_IsFunction(ctx, qsa_fn) && JS_IsFunction(ctx, disc_fn)) {
            const sel = jsNewString(ctx, "iframe, frame");
            const q_args: [1]JSValue = [ sel ];
            const frms = unsafe { JS_Call(ctx, qsa_fn, cur_doc, 1, @ptrCast(&q_args[0])) };
            JS_FreeValue(ctx, sel);
            if (!jsIsException(frms) && wtgIsObj(frms)) {
                const len_v = unsafe { JS_GetPropertyStr(ctx, frms, "length") };
                let n: i32 = 0;
                * = JS_ToInt32(ctx, &n, len_v);
                JS_FreeValue(ctx, len_v);
                let fi: i32 = 0;
                while (fi < n) : (fi += 1) {
                    const frm = JS_GetPropertyUint32(ctx, frms, @intCast(fi));
                    const d_args: [1]JSValue = [ frm ];
                    const r = unsafe { JS_Call(ctx, disc_fn, global, 1, @ptrCast(&d_args[0])) };
                    if (jsIsException(r)) wtgClearExc(ctx);
                    JS_FreeValue(ctx, r);
                    JS_FreeValue(ctx, frm);
                }
            } else {
                wtgClearExc(ctx);
            }
            JS_FreeValue(ctx, frms);
        }
        JS_FreeValue(ctx, qsa_fn);
        JS_FreeValue(ctx, disc_fn);
    }
    JS_FreeValue(ctx, cur_doc);

    wtgPopupDispatchSimpleEvent(ctx, global, popup_win, "pagehide");
    wtgPopupDispatchSimpleEvent(ctx, global, popup_win, "unload");
    const cmp_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_close_message_ports_for_window") };
    if (JS_IsFunction(ctx, cmp_fn)) {
        const cmp_args: [1]JSValue = [ popup_win ];
        const cmp_r = unsafe { JS_Call(ctx, cmp_fn, global, 1, @ptrCast(&cmp_args[0])) };
        if (jsIsException(cmp_r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, cmp_r);
    }
    JS_FreeValue(ctx, cmp_fn);
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "closed", jsBool(true)); }
    let focused_v = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_focused_window") };
    if (jsIsException(focused_v)) {
        wtgClearExc(ctx);
        focused_v = jsUndefined();
    }
    if (wtgIsObj(focused_v) && wtgIsSameOrDescendantWin(ctx, popup_win, focused_v)) {
        let restore = unsafe { JS_GetPropertyStr(ctx, popup_win, "opener") };
        if (jsIsException(restore)) {
            wtgClearExc(ctx);
            restore = jsUndefined();
        }
        if (!wtgIsObj(restore) || wtgSameObj(restore, popup_win)) {
            JS_FreeValue(ctx, restore);
            restore = JS_DupValue(ctx, global);
        }
        const sw_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_switchFocusedWindow") };
        if (JS_IsFunction(ctx, sw_fn) && wtgIsObj(restore)) {
            const sw_args: [1]JSValue = [ restore ];
            const sw_r = unsafe { JS_Call(ctx, sw_fn, global, 1, @ptrCast(&sw_args[0])) };
            if (jsIsException(sw_r)) wtgClearExc(ctx);
            JS_FreeValue(ctx, sw_r);
        } else if (wtgIsObj(restore)) {
            unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_focused_window", JS_DupValue(ctx, restore)); }
        } else {
            unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_focused_window", jsNull()); }
        }
        JS_FreeValue(ctx, sw_fn);
        JS_FreeValue(ctx, restore);
    }
    JS_FreeValue(ctx, focused_v);
    return jsUndefined();
}

@c fn wtgPopupNoop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

@c fn wtgPopupAlert(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const f = unsafe { JS_GetPropertyStr(ctx, global, "alert") };
    defer JS_FreeValue(ctx, f);
    if (JS_IsFunction(ctx, f)) {
        const args: [1]JSValue = [ wtgGetArg(argc, argv, 0) ];
        return unsafe { JS_Call(ctx, f, global, 1, @ptrCast(&args[0])) };
    }
    return jsUndefined();
}

@c fn wtgPopupConfirm(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const f = unsafe { JS_GetPropertyStr(ctx, global, "confirm") };
    defer JS_FreeValue(ctx, f);
    if (JS_IsFunction(ctx, f)) {
        const args: [1]JSValue = [ wtgGetArg(argc, argv, 0) ];
        return unsafe { JS_Call(ctx, f, global, 1, @ptrCast(&args[0])) };
    }
    return jsBool(false);
}

@c fn wtgPopupPrompt(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const f = unsafe { JS_GetPropertyStr(ctx, global, "prompt") };
    defer JS_FreeValue(ctx, f);
    if (JS_IsFunction(ctx, f)) {
        const args: [2]JSValue = [ wtgGetArg(argc, argv, 0), wtgGetArg(argc, argv, 1) ];
        return unsafe { JS_Call(ctx, f, global, 2, @ptrCast(&args[0])) };
    }
    return jsNull();
}

@c fn wtgPopupForwardGlobal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = func_data;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fn_val = switch (magic) {
        0 => unsafe { JS_GetPropertyStr(ctx, global, "requestAnimationFrame") },
        1 => unsafe { JS_GetPropertyStr(ctx, global, "cancelAnimationFrame") },
        2 => unsafe { JS_GetPropertyStr(ctx, global, "setTimeout") },
        3 => unsafe { JS_GetPropertyStr(ctx, global, "clearTimeout") },
        4 => unsafe { JS_GetPropertyStr(ctx, global, "setInterval") },
        5 => unsafe { JS_GetPropertyStr(ctx, global, "clearInterval") },
        else => unsafe { JS_GetPropertyStr(ctx, global, "queueMicrotask") },
    };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    return unsafe { JS_Call(ctx, fn_val, global, argc, @ptrCast(argv)) };
}

fn wtgBindFn(ctx: *JSContext, fn_val: JSValue, this_arg: JSValue): JSValue {
    const bind_fn = unsafe { JS_GetPropertyStr(ctx, fn_val, "bind") };
    defer JS_FreeValue(ctx, bind_fn);
    if (!JS_IsFunction(ctx, bind_fn)) return JS_DupValue(ctx, fn_val);
    const args: [1]JSValue = [ this_arg ];
    const res = unsafe { JS_Call(ctx, bind_fn, fn_val, 1, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        wtgClearExc(ctx);
        return JS_DupValue(ctx, fn_val);
    }
    return res;
}

@c fn wtgLoadPopupHtml(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const popup_win = unsafe { func_data[0] };
    const popup_loc = unsafe { func_data[1] };
    const caller_win = unsafe { func_data[2] };
    const full_url = unsafe { func_data[3] };

    const load_fix = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_native_load_fixture") };
    defer JS_FreeValue(ctx, load_fix);
    let html = jsUndefined();
    if (JS_IsFunction(ctx, load_fix)) {
        const lf_args: [1]JSValue = [ full_url ];
        const lf_res = unsafe { JS_Call(ctx, load_fix, global, 1, @ptrCast(&lf_args[0])) };
        if (jsIsException(lf_res)) {
            wtgClearExc(ctx);
        } else {
            html = lf_res;
        }
    }
    if (jsIsNull(html) || jsIsUndefined(html)) {
        JS_FreeValue(ctx, html);
        html = jsUndefined();
        // Fallback to __capsurf_http_request for dynamic WPT handlers (e.g. executor-window.py).
        const http_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_http_request") };
        defer JS_FreeValue(ctx, http_fn);
        if (JS_IsFunction(ctx, http_fn)) {
            const m_get = jsNewString(ctx, "GET");
            defer JS_FreeValue(ctx, m_get);
            const empty_s = jsNewString(ctx, "");
            defer JS_FreeValue(ctx, empty_s);
            const hdr_s = jsNewString(ctx, "{}");
            defer JS_FreeValue(ctx, hdr_s);
            const h_args: [5]JSValue = [ full_url, m_get, empty_s, empty_s, hdr_s ];
            const resp_json = unsafe { JS_Call(ctx, http_fn, global, 5, @ptrCast(&h_args[0])) };
            if (jsIsException(resp_json)) {
                wtgClearExc(ctx);
            } else {
                defer JS_FreeValue(ctx, resp_json);
                if (resp_json.tag == JS_TAG_STRING) {
                    let rlen: usize = 0;
                    const rptr = unsafe { JS_ToCStringLen2(ctx, &rlen, resp_json, 0) };
                    if (rptr != null) {
                        const rstr = unsafe { rptr.?[0..rlen] };
                        const parsed = unsafe { JS_ParseJSON(ctx, @ptrCast(rstr.ptr), rstr.len, "<popup-http>") };
                        unsafe { JS_FreeCString(ctx, rptr); }
                        if (jsIsException(parsed)) {
                            wtgClearExc(ctx);
                        } else {
                            defer JS_FreeValue(ctx, parsed);
                            if (parsed.tag == JS_TAG_OBJECT) {
                                const b64_v = unsafe { JS_GetPropertyStr(ctx, parsed, "bodyBase64") };
                                if (b64_v.tag == JS_TAG_STRING) {
                                    let blen: usize = 0;
                                    const bptr = unsafe { JS_ToCStringLen2(ctx, &blen, b64_v, 0) };
                                    if (bptr != null) {
                                        const b64_s = unsafe { bptr.?[0..blen] };
                                        const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64_s) catch 0;
                                        if (dec_len > 0) {
                                            let dec_buf = OwnedBytes.init(std.heap.c_allocator);
                                            defer dec_buf.deinit();
                                            dec_buf.reserve(dec_len) catch {};
                                            if (dec_buf.capacity() >= dec_len) {
                                                dec_buf.len = dec_len;
                                                dec_buf.items = dec_buf.buf[0..dec_len];
                                                let dec_ok = true;
                                                std.base64.standard.Decoder.decode(dec_buf.asMutSlice(), b64_s) catch {
                                                    dec_ok = false;
                                                };
                                                if (dec_ok) {
                                                    html = jsNewString(ctx, dec_buf.asSlice());
                                                }
                                            }
                                        } else if (blen == 0) {
                                            html = jsNewString(ctx, "");
                                        }
                                        unsafe { JS_FreeCString(ctx, bptr); }
                                    }
                                    JS_FreeValue(ctx, b64_v);
                                } else {
                                    JS_FreeValue(ctx, b64_v);
                                    const body_v = unsafe { JS_GetPropertyStr(ctx, parsed, "body") };
                                    if (body_v.tag == JS_TAG_STRING) {
                                        html = body_v;
                                    } else {
                                        JS_FreeValue(ctx, body_v);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    defer JS_FreeValue(ctx, html);
    if (jsIsNull(html) || jsIsUndefined(html)) return jsUndefined();

    const dp_ctor = unsafe { JS_GetPropertyStr(ctx, global, "DOMParser") };
    defer JS_FreeValue(ctx, dp_ctor);
    if (JS_IsFunction(ctx, dp_ctor)) {
        const dp = unsafe { JS_CallConstructor(ctx, dp_ctor, 0, @ptrCast(&dp_ctor)) };
        if (!jsIsException(dp)) {
            defer JS_FreeValue(ctx, dp);
            const pfs_fn = unsafe { JS_GetPropertyStr(ctx, dp, "parseFromString") };
            defer JS_FreeValue(ctx, pfs_fn);
            if (JS_IsFunction(ctx, pfs_fn)) {
                const html_s = wtgToJsString(ctx, html);
                const mime_s = jsNewString(ctx, "text/html");
                const p_args: [2]JSValue = [ html_s, mime_s ];
                const nd = unsafe { JS_Call(ctx, pfs_fn, dp, 2, @ptrCast(&p_args[0])) };
                JS_FreeValue(ctx, html_s);
                JS_FreeValue(ctx, mime_s);
                if (!jsIsException(nd) && wtgIsObj(nd)) {
                    unsafe {
                        * = JS_SetPropertyStr(ctx, nd, "_mutable", jsBool(true));
                        * = JS_SetPropertyStr(ctx, nd, "_readyState", jsNewString(ctx, "loading"));
                        * = JS_SetPropertyStr(ctx, nd, "_url", JS_DupValue(ctx, full_url));
                        * = JS_SetPropertyStr(ctx, nd, "_documentURI", JS_DupValue(ctx, full_url));
                        * = JS_SetPropertyStr(ctx, nd, "baseURI", JS_DupValue(ctx, full_url));
                        * = JS_DefinePropertyValueStr(ctx, nd, "defaultView", JS_DupValue(ctx, popup_win), JS_PROP_CONFIGURABLE);
                        * = JS_SetPropertyStr(ctx, popup_win, "document", JS_DupValue(ctx, nd));
                    }
                    const qsa_fn = unsafe { JS_GetPropertyStr(ctx, nd, "querySelectorAll") };
                    if (JS_IsFunction(ctx, qsa_fn)) {
                        const sel = jsNewString(ctx, "script");
                        const q_args: [1]JSValue = [ sel ];
                        const scripts = unsafe { JS_Call(ctx, qsa_fn, nd, 1, @ptrCast(&q_args[0])) };
                        JS_FreeValue(ctx, sel);
                        if (!jsIsException(scripts) && wtgIsObj(scripts)) {
                            const alloc = std.heap.c_allocator;
                            let code_buf = OwnedBytes.init(alloc);
                            defer code_buf.deinit();
                            let has_chunk = false;

                            const len_v = unsafe { JS_GetPropertyStr(ctx, scripts, "length") };
                            let n: i32 = 0;
                            * = JS_ToInt32(ctx, &n, len_v);
                            JS_FreeValue(ctx, len_v);

                            let si: i32 = 0;
                            while (si < n) : (si += 1) {
                                const sc = JS_GetPropertyUint32(ctx, scripts, @intCast(si));
                                let src_attr = jsUndefined();
                                const ga_fn = unsafe { JS_GetPropertyStr(ctx, sc, "getAttribute") };
                                if (JS_IsFunction(ctx, ga_fn)) {
                                    const sn = jsNewString(ctx, "src");
                                    const g_args: [1]JSValue = [ sn ];
                                    src_attr = unsafe { JS_Call(ctx, ga_fn, sc, 1, @ptrCast(&g_args[0])) };
                                    JS_FreeValue(ctx, sn);
                                    if (jsIsException(src_attr)) {
                                        wtgClearExc(ctx);
                                        src_attr = jsUndefined();
                                    }
                                } else {
                                    src_attr = unsafe { JS_GetPropertyStr(ctx, sc, "src") };
                                }
                                JS_FreeValue(ctx, ga_fn);

                                let chunk = "";
                                if (jsToBool(ctx, src_attr)) {
                                    const u_obj = wtgCallNewURL(ctx, global, src_attr, full_url);
                                    if (!jsIsException(u_obj)) {
                                        const s_url = unsafe { JS_GetPropertyStr(ctx, u_obj, "href") };
                                        const l_args: [1]JSValue = [ s_url ];
                                        const loaded = unsafe { JS_Call(ctx, load_fix, global, 1, @ptrCast(&l_args[0])) };
                                        if (!jsIsException(loaded) && !jsIsNull(loaded) && !jsIsUndefined(loaded)) {
                                            unsafe { alloc.free(chunk); }
                                            chunk = wtgToSlice(ctx, alloc, loaded);
                                        } else if (jsIsException(loaded)) {
                                            wtgClearExc(ctx);
                                        }
                                        JS_FreeValue(ctx, loaded);
                                        JS_FreeValue(ctx, s_url);
                                    } else {
                                        wtgClearExc(ctx);
                                    }
                                    JS_FreeValue(ctx, u_obj);
                                } else {
                                    const tc = unsafe { JS_GetPropertyStr(ctx, sc, "textContent") };
                                    if (jsToBool(ctx, tc)) {
                                        unsafe { alloc.free(chunk); }
                                        chunk = wtgToSlice(ctx, alloc, tc);
                                    }
                                    JS_FreeValue(ctx, tc);
                                }
                                JS_FreeValue(ctx, src_attr);
                                JS_FreeValue(ctx, sc);

                                const trimmed = std.mem.trim(u8, chunk, " \t\n\r");
                                if (trimmed.len > 0) {
                                    if (has_chunk) {
                                        code_buf.appendSlice("\n;\n") catch {};
                                    }
                                    code_buf.appendSlice(chunk) catch {};
                                    has_chunk = true;
                                }
                                unsafe { alloc.free(chunk); }
                            }

                            if (has_chunk) {
                                const fn_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Function") };
                                defer JS_FreeValue(ctx, fn_ctor);
                                if (JS_IsFunction(ctx, fn_ctor)) {
                                    let wrapped = OwnedBytes.init(alloc);
                                    defer wrapped.deinit();
                                    wrapped.appendSlice(
                                        \\with (window) {
                                        \\if (!window._capsurf_mc_wrapped && typeof MessageChannel === "function") {
                                        \\  (function(w, g) {
                                        \\    var OrigMC = g.MessageChannel;
                                        \\    function PopupMC() {
                                        \\      var prev = g.__capsurf_bc_ctor_win;
                                        \\      g.__capsurf_bc_ctor_win = w;
                                        \\      try { return new OrigMC(); } finally { g.__capsurf_bc_ctor_win = prev; }
                                        \\    }
                                        \\    PopupMC.prototype = OrigMC.prototype;
                                        \\    w.MessageChannel = PopupMC;
                                        \\    w._capsurf_mc_wrapped = true;
                                        \\  })(window, globalThis);
                                        \\}
                                        \\
                                    ) catch {};
                                    wrapped.appendSlice(code_buf.items) catch {};
                                    wrapped.appendSlice("\n}") catch {};
                                    const body_v = jsNewString(ctx, wrapped.items);
                                    const p0 = jsNewString(ctx, "window");
                                    const p1 = jsNewString(ctx, "self");
                                    const p2 = jsNewString(ctx, "document");
                                    const p3 = jsNewString(ctx, "location");
                                    const p4 = jsNewString(ctx, "opener");
                                    const p5 = jsNewString(ctx, "fetch");
                                    const p6 = jsNewString(ctx, "setTimeout");
                                    const p7 = jsNewString(ctx, "addEventListener");
                                    const p8 = jsNewString(ctx, "removeEventListener");
                                    const p9 = jsNewString(ctx, "dispatchEvent");
                                    const p10 = jsNewString(ctx, "postMessage");
                                    const fn_args: [12]JSValue = [ p0, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, body_v ];
                                    const compiled = unsafe { JS_CallConstructor(ctx, fn_ctor, 12, @ptrCast(&fn_args[0])) };
                                    for (fa of fn_args) { JS_FreeValue(ctx, fa); }
                                    if (!jsIsException(compiled) && JS_IsFunction(ctx, compiled)) {
                                        const pw_fetch = unsafe { JS_GetPropertyStr(ctx, popup_win, "fetch") };
                                        const g_st = unsafe { JS_GetPropertyStr(ctx, global, "setTimeout") };
                                        const pw_ael = unsafe { JS_GetPropertyStr(ctx, popup_win, "addEventListener") };
                                        const pw_rel = unsafe { JS_GetPropertyStr(ctx, popup_win, "removeEventListener") };
                                        const pw_de = unsafe { JS_GetPropertyStr(ctx, popup_win, "dispatchEvent") };
                                        const pw_pm = unsafe { JS_GetPropertyStr(ctx, popup_win, "postMessage") };
                                        const b_ael = wtgBindFn(ctx, pw_ael, popup_win);
                                        const b_rel = wtgBindFn(ctx, pw_rel, popup_win);
                                        const b_de = wtgBindFn(ctx, pw_de, popup_win);
                                        const b_pm = wtgBindFn(ctx, pw_pm, popup_win);
                                        const call_args: [11]JSValue = [
                                            popup_win, popup_win, nd, popup_loc, caller_win,
                                            pw_fetch, g_st, b_ael, b_rel, b_de, b_pm,
                                        ];
                                        let stk = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_active_window_stack") };
                                        if (!JS_IsArray(stk)) {
                                            JS_FreeValue(ctx, stk);
                                            stk = JS_NewArray(ctx);
                                            unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_active_window_stack", JS_DupValue(ctx, stk)); }
                                        }
                                        let stk_pushed = false;
                                        const push_fn = unsafe { JS_GetPropertyStr(ctx, stk, "push") };
                                        if (JS_IsFunction(ctx, push_fn)) {
                                            const stk_push_args: [1]JSValue = [ popup_win ];
                                            const pr = unsafe { JS_Call(ctx, push_fn, stk, 1, @ptrCast(&stk_push_args[0])) };
                                            if (jsIsException(pr)) wtgClearExc(ctx);
                                            else stk_pushed = true;
                                            JS_FreeValue(ctx, pr);
                                        }
                                        JS_FreeValue(ctx, push_fn);
                                        const exec_res = unsafe { JS_Call(ctx, compiled, popup_win, 11, @ptrCast(&call_args[0])) };
                                        if (jsIsException(exec_res)) wtgClearExc(ctx);
                                        JS_FreeValue(ctx, exec_res);
                                        if (stk_pushed) {
                                            const pop_fn = unsafe { JS_GetPropertyStr(ctx, stk, "pop") };
                                            if (JS_IsFunction(ctx, pop_fn)) {
                                                const pop_r = unsafe { JS_Call(ctx, pop_fn, stk, 0, @ptrCast(&pop_fn)) };
                                                if (jsIsException(pop_r)) wtgClearExc(ctx);
                                                JS_FreeValue(ctx, pop_r);
                                            }
                                            JS_FreeValue(ctx, pop_fn);
                                        }
                                        JS_FreeValue(ctx, stk);
                                        JS_FreeValue(ctx, pw_fetch);
                                        JS_FreeValue(ctx, g_st);
                                        JS_FreeValue(ctx, pw_ael);
                                        JS_FreeValue(ctx, pw_rel);
                                        JS_FreeValue(ctx, pw_de);
                                        JS_FreeValue(ctx, pw_pm);
                                        JS_FreeValue(ctx, b_ael);
                                        JS_FreeValue(ctx, b_rel);
                                        JS_FreeValue(ctx, b_de);
                                        JS_FreeValue(ctx, b_pm);
                                    } else {
                                        wtgClearExc(ctx);
                                    }
                                    JS_FreeValue(ctx, compiled);
                                }
                            }
                        } else {
                            wtgClearExc(ctx);
                        }
                        JS_FreeValue(ctx, scripts);
                    }
                    JS_FreeValue(ctx, qsa_fn);
                    unsafe { * = JS_SetPropertyStr(ctx, nd, "_readyState", jsNewString(ctx, "interactive")); }
                } else {
                    wtgClearExc(ctx);
                }
                JS_FreeValue(ctx, nd);
            }
        } else {
            wtgClearExc(ctx);
        }
    }

    const cur_popup_doc = unsafe { JS_GetPropertyStr(ctx, popup_win, "document") };
    defer JS_FreeValue(ctx, cur_popup_doc);
    if (wtgIsObj(cur_popup_doc)) {
        const qsa_if_fn = unsafe { JS_GetPropertyStr(ctx, cur_popup_doc, "querySelectorAll") };
        const conn_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_on_iframe_connected") };
        if (JS_IsFunction(ctx, qsa_if_fn) && JS_IsFunction(ctx, conn_fn)) {
            const if_sel = jsNewString(ctx, "iframe, frame, embed, object");
            const if_q_args: [1]JSValue = [ if_sel ];
            const iframes = unsafe { JS_Call(ctx, qsa_if_fn, cur_popup_doc, 1, @ptrCast(&if_q_args[0])) };
            JS_FreeValue(ctx, if_sel);
            if (!jsIsException(iframes) && wtgIsObj(iframes)) {
                const if_len_v = unsafe { JS_GetPropertyStr(ctx, iframes, "length") };
                let if_n: i32 = 0;
                * = JS_ToInt32(ctx, &if_n, if_len_v);
                JS_FreeValue(ctx, if_len_v);
                let if_i: i32 = 0;
                while (if_i < if_n) : (if_i += 1) {
                    const if_el = JS_GetPropertyUint32(ctx, iframes, @intCast(if_i));
                    if (wtgIsObj(if_el)) {
                        const existing_cw = unsafe { JS_GetPropertyStr(ctx, if_el, "_contentWindow") };
                        const already_loaded = wtgIsObj(existing_cw);
                        JS_FreeValue(ctx, existing_cw);
                        if (!already_loaded) {
                            let has_src = false;
                            const ga_if = unsafe { JS_GetPropertyStr(ctx, if_el, "getAttribute") };
                            if (JS_IsFunction(ctx, ga_if)) {
                                const src_k = jsNewString(ctx, "src");
                                const g_if_args: [1]JSValue = [ src_k ];
                                const sv = unsafe { JS_Call(ctx, ga_if, if_el, 1, @ptrCast(&g_if_args[0])) };
                                JS_FreeValue(ctx, src_k);
                                if (jsIsException(sv)) {
                                    wtgClearExc(ctx);
                                } else {
                                    if (!jsIsNull(sv) && !jsIsUndefined(sv) && jsToBool(ctx, sv)) has_src = true;
                                    JS_FreeValue(ctx, sv);
                                }
                            }
                            JS_FreeValue(ctx, ga_if);
                            if (has_src) {
                                const c_args: [1]JSValue = [ if_el ];
                                const cr = unsafe { JS_Call(ctx, conn_fn, global, 1, @ptrCast(&c_args[0])) };
                                if (jsIsException(cr)) wtgClearExc(ctx);
                                JS_FreeValue(ctx, cr);
                            }
                        }
                    }
                    JS_FreeValue(ctx, if_el);
                }
            } else {
                wtgClearExc(ctx);
            }
            JS_FreeValue(ctx, iframes);
        }
        JS_FreeValue(ctx, qsa_if_fn);
        JS_FreeValue(ctx, conn_fn);

        const bind_js =
            \\(function (iWin, newDoc) {
            \\  try {
            \\    var allEls = newDoc.querySelectorAll ? newDoc.querySelectorAll("body, frameset") : [];
            \\    for (var ei = 0; ei < allEls.length; ei++) {
            \\      var el = allEls[ei];
            \\      if (!el || typeof el.getAttributeNames !== "function") continue;
            \\      var attrs = el.getAttributeNames();
            \\      for (var ai = 0; ai < attrs.length; ai++) {
            \\        var an = String(attrs[ai] || "").toLowerCase();
            \\        if (an === "onload" || an === "onunload" || an === "onpageshow" || an === "onpagehide" || an === "onresize" || an === "onerror" || an === "onhashchange" || an === "onmessage") {
            \\          var av = el.getAttribute(an);
            \\          if (typeof av === "string" && av && !Object.prototype.hasOwnProperty.call(el, an)) {
            \\            try {
            \\              var hFn = new Function("window", "document", "event", "with(window){\n" + av + "\n}");
            \\              (function (boundFn, evAttr) {
            \\                var handler = function (ev) {
            \\                  var stk = globalThis.__capsurf_active_window_stack;
            \\                  if (Array.isArray(stk)) stk.push(iWin);
            \\                  try {
            \\                    return boundFn.call(this, iWin, newDoc, ev);
            \\                  } finally {
            \\                    if (Array.isArray(stk)) stk.pop();
            \\                  }
            \\                };
            \\                try { Object.defineProperty(handler, "__capsurf_realm", { value: iWin, configurable: true, writable: true }); } catch (_re) {}
            \\                el[evAttr] = handler;
            \\                if (iWin[evAttr] == null) iWin[evAttr] = handler;
            \\              })(hFn, an);
            \\            } catch (e) {}
            \\          }
            \\        }
            \\      }
            \\    }
            \\  } catch (e) {}
            \\})
        ;
        const bind_fn = unsafe { JS_Eval(ctx, bind_js.ptr, bind_js.len, "<wtg-popup-inline-handlers>", 0) };
        if (!jsIsException(bind_fn) && JS_IsFunction(ctx, bind_fn)) {
            const b_args: [2]JSValue = [ popup_win, cur_popup_doc ];
            const br = unsafe { JS_Call(ctx, bind_fn, jsUndefined(), 2, @ptrCast(&b_args[0])) };
            if (jsIsException(br)) wtgClearExc(ctx);
            JS_FreeValue(ctx, br);
        } else if (jsIsException(bind_fn)) {
            wtgClearExc(ctx);
        }
        JS_FreeValue(ctx, bind_fn);
        unsafe { * = JS_SetPropertyStr(ctx, cur_popup_doc, "_readyState", jsNewString(ctx, "complete")); }
    }

    wtgPopupDispatchSimpleEvent(ctx, global, popup_win, "load");
    return jsUndefined();
}

fn wtgSandboxHasToken(s: []const u8, token: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) {
        while (i < s.len && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r' || s[i] == 0x0c)) : (i += 1) {}
        const start = i;
        while (i < s.len && !(s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r' || s[i] == 0x0c)) : (i += 1) {}
        if (i > start && std.ascii.eqlIgnoreCase(s[start..i], token)) return true;
    }
    return false;
}

fn wtgShouldPopupInheritOpaqueSandbox(ctx: *JSContext, caller_win: JSValue): bool {
    if (!wtgIsObj(caller_win)) return false;
    let is_opaque = false;
    const osb = unsafe { JS_GetPropertyStr(ctx, caller_win, "_opaqueSandbox") };
    if (jsToBool(ctx, osb)) is_opaque = true;
    JS_FreeValue(ctx, osb);

    const fe = wtgGetInternalFrameElement(ctx, caller_win);
    defer JS_FreeValue(ctx, fe);
    if (!is_opaque && wtgIsObj(fe)) {
        const fosb = unsafe { JS_GetPropertyStr(ctx, fe, "_opaqueSandbox") };
        if (jsToBool(ctx, fosb)) is_opaque = true;
        JS_FreeValue(ctx, fosb);
    }
    if (!is_opaque) return false;

    if (wtgIsObj(fe)) {
        let sb_val = jsUndefined();
        const ga_fn = unsafe { JS_GetPropertyStr(ctx, fe, "getAttribute") };
        if (JS_IsFunction(ctx, ga_fn)) {
            const sn = jsNewString(ctx, "sandbox");
            const g_args: [1]JSValue = [ sn ];
            sb_val = unsafe { JS_Call(ctx, ga_fn, fe, 1, @ptrCast(&g_args[0])) };
            JS_FreeValue(ctx, sn);
            if (jsIsException(sb_val)) {
                wtgClearExc(ctx);
                sb_val = jsUndefined();
            }
        }
        JS_FreeValue(ctx, ga_fn);
        if (jsIsNull(sb_val) || jsIsUndefined(sb_val)) {
            JS_FreeValue(ctx, sb_val);
            sb_val = unsafe { JS_GetPropertyStr(ctx, fe, "sandbox") };
        }
        if (!jsIsNull(sb_val) && !jsIsUndefined(sb_val)) {
            const alloc = std.heap.c_allocator;
            const sb_s = wtgToSlice(ctx, alloc, sb_val);
            const escapes = wtgSandboxHasToken(sb_s, "allow-popups-to-escape-sandbox");
            unsafe { alloc.free(sb_s); }
            JS_FreeValue(ctx, sb_val);
            if (escapes) return false;
        } else {
            JS_FreeValue(ctx, sb_val);
        }
    }
    return true;
}

fn wtgHasUserActivation(ctx: *JSContext, global: JSValue, win: JSValue, fe: JSValue): bool {
    const gua = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_user_activation_active") };
    const g_active = jsToBool(ctx, gua);
    JS_FreeValue(ctx, gua);
    if (g_active) return true;

    if (wtgIsObj(win)) {
        const wua = unsafe { JS_GetPropertyStr(ctx, win, "_userActivationActive") };
        const w_active = jsToBool(ctx, wua);
        JS_FreeValue(ctx, wua);
        if (w_active) return true;

        const nav = unsafe { JS_GetPropertyStr(ctx, win, "navigator") };
        if (wtgIsObj(nav)) {
            const ua = unsafe { JS_GetPropertyStr(ctx, nav, "userActivation") };
            if (wtgIsObj(ua)) {
                const ia = unsafe { JS_GetPropertyStr(ctx, ua, "isActive") };
                const is_act = jsToBool(ctx, ia);
                JS_FreeValue(ctx, ia);
                if (is_act) {
                    JS_FreeValue(ctx, ua);
                    JS_FreeValue(ctx, nav);
                    return true;
                }
            }
            JS_FreeValue(ctx, ua);
        }
        JS_FreeValue(ctx, nav);
    }
    if (wtgIsObj(fe)) {
        const fua = unsafe { JS_GetPropertyStr(ctx, fe, "_userActivationActive") };
        const f_active = jsToBool(ctx, fua);
        JS_FreeValue(ctx, fua);
        if (f_active) return true;
    }
    return false;
}

fn wtgUnwrapRawWin(ctx: *JSContext, v: JSValue): JSValue {
    if (!wtgIsObj(v)) return JS_DupValue(ctx, v);
    const raw = unsafe { JS_GetPropertyStr(ctx, v, "__capsurf_raw_win") };
    if (jsIsException(raw)) {
        wtgClearExc(ctx);
        return JS_DupValue(ctx, v);
    }
    if (wtgIsObj(raw)) return raw;
    JS_FreeValue(ctx, raw);
    return JS_DupValue(ctx, v);
}

fn wtgIsCallerSandboxedForTopNav(ctx: *JSContext, global: JSValue, target_win: JSValue): bool {
    const stk = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_active_window_stack") };
    defer JS_FreeValue(ctx, stk);
    if (!JS_IsArray(stk)) return false;

    const len_v = unsafe { JS_GetPropertyStr(ctx, stk, "length") };
    let slen: i32 = 0;
    * = JS_ToInt32(ctx, &slen, len_v);
    JS_FreeValue(ctx, len_v);
    if (slen <= 0) return false;

    const caller_win = JS_GetPropertyUint32(ctx, stk, @intCast(slen - 1));
    defer JS_FreeValue(ctx, caller_win);
    const raw_target = wtgUnwrapRawWin(ctx, target_win);
    defer JS_FreeValue(ctx, raw_target);
    let cur = wtgUnwrapRawWin(ctx, caller_win);
    if (!wtgIsObj(cur) || wtgSameObj(cur, raw_target)) {
        JS_FreeValue(ctx, cur);
        return false;
    }

    let saw_sandbox = false;
    let allow_top_nav = true;
    let depth: i32 = 0;
    while (wtgIsObj(cur) && depth < 32) : (depth += 1) {
        const fe = wtgGetInternalFrameElement(ctx, cur);
        if (wtgIsObj(fe)) {
            let has_sb = false;
            const hsa = unsafe { JS_GetPropertyStr(ctx, fe, "hasAttribute") };
            if (JS_IsFunction(ctx, hsa)) {
                const sn = jsNewString(ctx, "sandbox");
                const h_args: [1]JSValue = [ sn ];
                const hv = unsafe { JS_Call(ctx, hsa, fe, 1, @ptrCast(&h_args[0])) };
                JS_FreeValue(ctx, sn);
                if (jsIsException(hv)) {
                    wtgClearExc(ctx);
                } else {
                    has_sb = jsToBool(ctx, hv);
                    JS_FreeValue(ctx, hv);
                }
            }
            JS_FreeValue(ctx, hsa);
            if (has_sb) {
                saw_sandbox = true;
                let sb_val = jsUndefined();
                const ga_fn = unsafe { JS_GetPropertyStr(ctx, fe, "getAttribute") };
                if (JS_IsFunction(ctx, ga_fn)) {
                    const sn = jsNewString(ctx, "sandbox");
                    const g_args: [1]JSValue = [ sn ];
                    sb_val = unsafe { JS_Call(ctx, ga_fn, fe, 1, @ptrCast(&g_args[0])) };
                    JS_FreeValue(ctx, sn);
                    if (jsIsException(sb_val)) {
                        wtgClearExc(ctx);
                        sb_val = jsUndefined();
                    }
                }
                JS_FreeValue(ctx, ga_fn);
                if (!jsIsNull(sb_val) && !jsIsUndefined(sb_val)) {
                    const alloc = std.heap.c_allocator;
                    const sb_s = wtgToSlice(ctx, alloc, sb_val);
                    const has_atn = wtgSandboxHasToken(sb_s, "allow-top-navigation");
                    const has_atn_ua = wtgSandboxHasToken(sb_s, "allow-top-navigation-by-user-activation");
                    unsafe { alloc.free(sb_s); }
                    if (!has_atn) {
                        if (!has_atn_ua || !wtgHasUserActivation(ctx, global, caller_win, fe)) {
                            allow_top_nav = false;
                        }
                    }
                } else {
                    allow_top_nav = false;
                }
                JS_FreeValue(ctx, sb_val);
            }
        }
        {
            let csp_sb = if (wtgIsObj(fe)) unsafe { JS_GetPropertyStr(ctx, fe, "_cspSandbox") } else jsUndefined();
            if (jsIsNull(csp_sb) || jsIsUndefined(csp_sb)) {
                JS_FreeValue(ctx, csp_sb);
                csp_sb = jsUndefined();
                const cdoc = unsafe { JS_GetPropertyStr(ctx, cur, "document") };
                if (wtgIsObj(cdoc)) {
                    csp_sb = unsafe { JS_GetPropertyStr(ctx, cdoc, "_cspSandbox") };
                }
                JS_FreeValue(ctx, cdoc);
            }
            if (!jsIsNull(csp_sb) && !jsIsUndefined(csp_sb)) {
                saw_sandbox = true;
                const alloc = std.heap.c_allocator;
                const sb_s = wtgToSlice(ctx, alloc, csp_sb);
                const has_atn = wtgSandboxHasToken(sb_s, "allow-top-navigation");
                const has_atn_ua = wtgSandboxHasToken(sb_s, "allow-top-navigation-by-user-activation");
                unsafe { alloc.free(sb_s); }
                if (!has_atn) {
                    if (!has_atn_ua || !wtgHasUserActivation(ctx, global, caller_win, fe)) {
                        allow_top_nav = false;
                    }
                }
            }
            JS_FreeValue(ctx, csp_sb);
        }
        JS_FreeValue(ctx, fe);
        if (wtgSameObj(cur, raw_target)) {
            JS_FreeValue(ctx, cur);
            return saw_sandbox && !allow_top_nav;
        }
        const next_p = unsafe { JS_GetPropertyStr(ctx, cur, "parent") };
        if (jsIsException(next_p)) {
            wtgClearExc(ctx);
            JS_FreeValue(ctx, cur);
            return saw_sandbox && !allow_top_nav;
        }
        const raw_next = wtgUnwrapRawWin(ctx, next_p);
        JS_FreeValue(ctx, next_p);
        if (!wtgIsObj(raw_next) || wtgSameObj(raw_next, cur)) {
            JS_FreeValue(ctx, raw_next);
            JS_FreeValue(ctx, cur);
            break;
        }
        JS_FreeValue(ctx, cur);
        cur = raw_next;
    }
    return saw_sandbox && !allow_top_nav;
}

fn wtgUpdatePopupLoc(ctx: *JSContext, global: JSValue, popup_loc: JSValue, full_url: JSValue) {
    const parsed_loc = wtgCallNewURL(ctx, global, full_url, jsUndefined());
    if (!jsIsException(parsed_loc) && wtgIsObj(parsed_loc)) {
        unsafe {
            * = JS_SetPropertyStr(ctx, popup_loc, "_href", JS_GetPropertyStr(ctx, parsed_loc, "href"));
            * = JS_SetPropertyStr(ctx, popup_loc, "origin", JS_GetPropertyStr(ctx, parsed_loc, "origin"));
            * = JS_SetPropertyStr(ctx, popup_loc, "protocol", JS_GetPropertyStr(ctx, parsed_loc, "protocol"));
            * = JS_SetPropertyStr(ctx, popup_loc, "host", JS_GetPropertyStr(ctx, parsed_loc, "host"));
            * = JS_SetPropertyStr(ctx, popup_loc, "hostname", JS_GetPropertyStr(ctx, parsed_loc, "hostname"));
            * = JS_SetPropertyStr(ctx, popup_loc, "port", JS_GetPropertyStr(ctx, parsed_loc, "port"));
            * = JS_SetPropertyStr(ctx, popup_loc, "pathname", JS_GetPropertyStr(ctx, parsed_loc, "pathname"));
            * = JS_SetPropertyStr(ctx, popup_loc, "search", JS_GetPropertyStr(ctx, parsed_loc, "search"));
            * = JS_SetPropertyStr(ctx, popup_loc, "hash", JS_GetPropertyStr(ctx, parsed_loc, "hash"));
        }
        JS_FreeValue(ctx, parsed_loc);
    } else {
        wtgClearExc(ctx);
        JS_FreeValue(ctx, parsed_loc);
        unsafe { * = JS_SetPropertyStr(ctx, popup_loc, "_href", JS_DupValue(ctx, full_url)); }
    }
}

@c fn wtgPopupLocHrefGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const popup_loc = unsafe { func_data[1] };
    const hv = unsafe { JS_GetPropertyStr(ctx, popup_loc, "_href") };
    if (jsIsUndefined(hv) || jsIsNull(hv)) {
        JS_FreeValue(ctx, hv);
        return jsNewString(ctx, "about:blank");
    }
    return hv;
}

@c fn wtgPopupLocationGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    return JS_DupValue(ctx, unsafe { func_data[1] });
}

@c fn wtgPopupOriginGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const popup_win = unsafe { func_data[0] };
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const stk = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_active_window_stack") };
    if (JS_IsArray(stk)) {
        const lv = unsafe { JS_GetPropertyStr(ctx, stk, "length") };
        let slen: i32 = 0;
        * = JS_ToInt32(ctx, &slen, lv);
        JS_FreeValue(ctx, lv);
        if (slen > 0) {
            const top_w = JS_GetPropertyUint32(ctx, stk, @intCast(slen - 1));
            const is_self = wtgSameObj(top_w, popup_win);
            JS_FreeValue(ctx, top_w);
            if (is_self) {
                JS_FreeValue(ctx, stk);
                return jsNewString(ctx, "null");
            }
        }
    }
    JS_FreeValue(ctx, stk);

    const de_ctor = unsafe { JS_GetPropertyStr(ctx, global, "DOMException") };
    defer JS_FreeValue(ctx, de_ctor);
    if (JS_IsFunction(ctx, de_ctor)) {
        const msg = jsNewString(ctx, "Blocked a frame with origin \"null\" from accessing a cross-origin frame.");
        const name = jsNewString(ctx, "SecurityError");
        const e_args: [2]JSValue = [ msg, name ];
        const exc = unsafe { JS_CallConstructor(ctx, de_ctor, 2, @ptrCast(&e_args[0])) };
        JS_FreeValue(ctx, msg);
        JS_FreeValue(ctx, name);
        return JS_Throw(ctx, exc);
    }
    return webidlThrowTypeError(ctx, "Blocked a frame with origin \"null\" from accessing a cross-origin frame.");
}

fn wtgPopupHistReadIdx(ctx: *JSContext, popup_win: JSValue): i32 {
    const iv = unsafe { JS_GetPropertyStr(ctx, popup_win, "_histIdx") };
    defer JS_FreeValue(ctx, iv);
    let idx: i32 = 0;
    * = JS_ToInt32(ctx, &idx, iv);
    if (idx < 0) return 0;
    return idx;
}

fn wtgPopupHistLen(ctx: *JSContext, popup_win: JSValue): i32 {
    const stk = unsafe { JS_GetPropertyStr(ctx, popup_win, "_histStack") };
    defer JS_FreeValue(ctx, stk);
    if (!JS_IsArray(stk)) return 0;
    const lv = unsafe { JS_GetPropertyStr(ctx, stk, "length") };
    defer JS_FreeValue(ctx, lv);
    let slen: i32 = 0;
    * = JS_ToInt32(ctx, &slen, lv);
    if (slen < 0) return 0;
    return slen;
}

fn wtgPopupHistMakeEntry(ctx: *JSContext, url_val: JSValue, state_val: JSValue): JSValue {
    const entry = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, entry, "url", JS_DupValue(ctx, url_val));
        * = JS_SetPropertyStr(ctx, entry, "state", JS_DupValue(ctx, state_val));
    }
    return entry;
}

fn wtgPopupHistEnsureStack(ctx: *JSContext, popup_win: JSValue, popup_loc: JSValue): JSValue {
    const existing = unsafe { JS_GetPropertyStr(ctx, popup_win, "_histStack") };
    if (JS_IsArray(existing)) return existing;
    JS_FreeValue(ctx, existing);

    const stk = JS_NewArray(ctx);
    let init_url = unsafe { JS_GetPropertyStr(ctx, popup_loc, "_href") };
    if (jsIsUndefined(init_url) || jsIsNull(init_url)) {
        JS_FreeValue(ctx, init_url);
        init_url = jsNewString(ctx, "about:blank");
    }
    const entry = wtgPopupHistMakeEntry(ctx, init_url, jsNull());
    JS_FreeValue(ctx, init_url);
    * = JS_SetPropertyUint32(ctx, stk, 0, entry);
    unsafe {
        * = JS_SetPropertyStr(ctx, popup_win, "_histStack", JS_DupValue(ctx, stk));
        * = JS_SetPropertyStr(ctx, popup_win, "_histIdx", jsInt(0));
    }
    return stk;
}

fn wtgPopupHistRecordNav(ctx: *JSContext, popup_win: JSValue, popup_loc: JSValue, resolved_url: JSValue, is_replace: bool) {
    const stk = wtgPopupHistEnsureStack(ctx, popup_win, popup_loc);
    defer JS_FreeValue(ctx, stk);

    const lv = unsafe { JS_GetPropertyStr(ctx, stk, "length") };
    let slen: i32 = 0;
    * = JS_ToInt32(ctx, &slen, lv);
    JS_FreeValue(ctx, lv);
    if (slen < 0) slen = 0;

    let idx = wtgPopupHistReadIdx(ctx, popup_win);
    if (is_replace) {
        if (slen == 0) idx = 0;
        else if (idx >= slen) idx = slen - 1;
        const entry = wtgPopupHistMakeEntry(ctx, resolved_url, jsNull());
        * = JS_SetPropertyUint32(ctx, stk, @intCast(idx), entry);
        unsafe { * = JS_SetPropertyStr(ctx, popup_win, "_histIdx", jsInt(idx)); }
    } else {
        let next_idx = idx + 1;
        if (slen == 0) next_idx = 0;
        else if (next_idx > slen) next_idx = slen;
        unsafe { * = JS_SetPropertyStr(ctx, stk, "length", jsInt(next_idx)); }
        const entry = wtgPopupHistMakeEntry(ctx, resolved_url, jsNull());
        * = JS_SetPropertyUint32(ctx, stk, @intCast(next_idx), entry);
        unsafe { * = JS_SetPropertyStr(ctx, popup_win, "_histIdx", jsInt(next_idx)); }
    }
}

fn wtgPopupHistResolveUrl(ctx: *JSContext, global: JSValue, popup_loc: JSValue, raw_v: JSValue): JSValue {
    const raw_s = wtgToJsString(ctx, raw_v);
    if (jsIsException(raw_s)) return raw_s;
    defer JS_FreeValue(ctx, raw_s);

    let base_href = unsafe { JS_GetPropertyStr(ctx, popup_loc, "_href") };
    if (jsIsUndefined(base_href) || jsIsNull(base_href)) {
        JS_FreeValue(ctx, base_href);
        base_href = jsNewString(ctx, "about:blank");
    }
    defer JS_FreeValue(ctx, base_href);

    const u_obj = wtgCallNewURL(ctx, global, raw_s, base_href);
    if (!jsIsException(u_obj) && wtgIsObj(u_obj)) {
        const href_v = unsafe { JS_GetPropertyStr(ctx, u_obj, "href") };
        JS_FreeValue(ctx, u_obj);
        return href_v;
    }
    wtgClearExc(ctx);
    JS_FreeValue(ctx, u_obj);
    return JS_DupValue(ctx, raw_s);
}

fn wtgPopupHistSameDoc(ctx: *JSContext, url_a: JSValue, url_b: JSValue): bool {
    let len_a: usize = 0;
    const ptr_a = unsafe { JS_ToCStringLen2(ctx, &len_a, url_a, 0) };
    if (ptr_a == null) return false;
    defer unsafe { JS_FreeCString(ctx, ptr_a); }

    let len_b: usize = 0;
    const ptr_b = unsafe { JS_ToCStringLen2(ctx, &len_b, url_b, 0) };
    if (ptr_b == null) return false;
    defer unsafe { JS_FreeCString(ctx, ptr_b); }

    const sa = unsafe { ptr_a.?[0..len_a] };
    const sb = unsafe { ptr_b.?[0..len_b] };
    const base_a = if (pos := std.mem.indexOfScalar(u8, sa, '#')) sa[0..pos] else sa;
    const base_b = if (pos := std.mem.indexOfScalar(u8, sb, '#')) sb[0..pos] else sb;
    return std.mem.eql(u8, base_a, base_b);
}

fn wtgPopupHistDispatchPopState(ctx: *JSContext, global: JSValue, popup_win: JSValue, state_val: JSValue) {
    const disp_fn = unsafe { JS_GetPropertyStr(ctx, popup_win, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp_fn);
    if (!JS_IsFunction(ctx, disp_fn)) return;

    let ev_obj = jsUndefined();
    const ps_ctor = unsafe { JS_GetPropertyStr(ctx, global, "PopStateEvent") };
    if (JS_IsFunction(ctx, ps_ctor)) {
        const init_obj = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, init_obj, "state", JS_DupValue(ctx, state_val)); }
        const ev_name_v = jsNewString(ctx, "popstate");
        const ev_args: [2]JSValue = [ ev_name_v, init_obj ];
        ev_obj = unsafe { JS_CallConstructor(ctx, ps_ctor, 2, @ptrCast(&ev_args[0])) };
        JS_FreeValue(ctx, ev_name_v);
        JS_FreeValue(ctx, init_obj);
        if (jsIsException(ev_obj)) {
            wtgClearExc(ctx);
            ev_obj = jsUndefined();
        }
    }
    JS_FreeValue(ctx, ps_ctor);

    if (jsIsUndefined(ev_obj)) {
        const ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
        if (JS_IsFunction(ctx, ev_ctor)) {
            const ev_name_v = jsNewString(ctx, "popstate");
            const ev_args: [1]JSValue = [ ev_name_v ];
            ev_obj = unsafe { JS_CallConstructor(ctx, ev_ctor, 1, @ptrCast(&ev_args[0])) };
            JS_FreeValue(ctx, ev_name_v);
            if (jsIsException(ev_obj)) {
                wtgClearExc(ctx);
                ev_obj = jsUndefined();
            }
        }
        JS_FreeValue(ctx, ev_ctor);
    }
    if (jsIsUndefined(ev_obj)) return;
    defer JS_FreeValue(ctx, ev_obj);

    const d_args: [1]JSValue = [ ev_obj ];
    const r = unsafe { JS_Call(ctx, disp_fn, popup_win, 1, @ptrCast(&d_args[0])) };
    if (jsIsException(r)) wtgClearExc(ctx);
    JS_FreeValue(ctx, r);
}

fn wtgPopupUpdateOriginFromLoc(ctx: *JSContext, popup_win: JSValue, popup_loc: JSValue) {
    const osb_v = unsafe { JS_GetPropertyStr(ctx, popup_win, "_opaqueSandbox") };
    const is_osb = jsToBool(ctx, osb_v);
    JS_FreeValue(ctx, osb_v);
    if (!is_osb) {
        const lo = unsafe { JS_GetPropertyStr(ctx, popup_loc, "origin") };
        if (jsToBool(ctx, lo)) {
            let lo_len: usize = 0;
            const lo_ptr = unsafe { JS_ToCStringLen2(ctx, &lo_len, lo, 0) };
            let is_null_orig = false;
            if (lo_ptr != null) {
                is_null_orig = std.mem.eql(u8, unsafe { lo_ptr.?[0..lo_len] }, "null");
                unsafe { JS_FreeCString(ctx, lo_ptr); }
            }
            if (!is_null_orig) {
                unsafe { * = JS_SetPropertyStr(ctx, popup_win, "origin", JS_DupValue(ctx, lo)); }
            }
        }
        JS_FreeValue(ctx, lo);
    }
}

fn wtgPopupScheduleLoad(ctx: *JSContext, global: JSValue, popup_win: JSValue, popup_loc: JSValue, caller_win: JSValue, url_val: JSValue) {
    let lph_arr: [4]JSValue = [ popup_win, popup_loc, caller_win, url_val ];
    const lph_fn = unsafe { JS_NewCFunctionData2(ctx, wtgLoadPopupHtml, "loadPopupHtml", 0, 0, 4, @ptrCast(&lph_arr[0])) };
    defer JS_FreeValue(ctx, lph_fn);
    const st_fn = unsafe { JS_GetPropertyStr(ctx, global, "setTimeout") };
    if (JS_IsFunction(ctx, st_fn)) {
        const st_args: [2]JSValue = [ lph_fn, jsInt(0) ];
        const r = unsafe { JS_Call(ctx, st_fn, global, 2, @ptrCast(&st_args[0])) };
        if (jsIsException(r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, r);
    } else {
        const r = unsafe { JS_Call(ctx, lph_fn, global, 0, @ptrCast(&lph_fn)) };
        if (jsIsException(r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, st_fn);
}

@c fn wtgPopupHistoryLengthGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const popup_win = unsafe { func_data[0] };
    return jsInt(wtgPopupHistLen(ctx, popup_win));
}

@c fn wtgPopupHistoryStateGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const popup_win = unsafe { func_data[0] };
    const stk = unsafe { JS_GetPropertyStr(ctx, popup_win, "_histStack") };
    defer JS_FreeValue(ctx, stk);
    if (!JS_IsArray(stk)) return jsNull();
    const slen = wtgPopupHistLen(ctx, popup_win);
    const idx = wtgPopupHistReadIdx(ctx, popup_win);
    if (idx < 0 || idx >= slen) return jsNull();
    const entry = JS_GetPropertyUint32(ctx, stk, @intCast(idx));
    defer JS_FreeValue(ctx, entry);
    if (!wtgIsObj(entry)) return jsNull();
    const sv = unsafe { JS_GetPropertyStr(ctx, entry, "state") };
    if (jsIsUndefined(sv)) {
        JS_FreeValue(ctx, sv);
        return jsNull();
    }
    return sv;
}

@c fn wtgPopupHistoryPushOrReplace(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    const is_replace = magic == 1;
    if (argc < 2) {
        if (is_replace) {
            return webidlThrowTypeError(ctx, "Failed to execute 'replaceState' on 'History': 2 arguments required.");
        }
        return webidlThrowTypeError(ctx, "Failed to execute 'pushState' on 'History': 2 arguments required.");
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const popup_win = unsafe { func_data[0] };
    const popup_loc = unsafe { func_data[1] };

    const state_arg = wtgGetArg(argc, argv, 0);
    const url_arg = wtgGetArg(argc, argv, 2);

    let resolved = jsUndefined();
    if (argc >= 3 && !jsIsUndefined(url_arg) && !jsIsNull(url_arg)) {
        resolved = wtgPopupHistResolveUrl(ctx, global, popup_loc, url_arg);
        if (jsIsException(resolved)) return resolved;
        wtgUpdatePopupLoc(ctx, global, popup_loc, resolved);
        wtgPopupUpdateOriginFromLoc(ctx, popup_win, popup_loc);
    } else {
        resolved = unsafe { JS_GetPropertyStr(ctx, popup_loc, "_href") };
        if (jsIsUndefined(resolved) || jsIsNull(resolved)) {
            JS_FreeValue(ctx, resolved);
            resolved = jsNewString(ctx, "about:blank");
        }
    }
    defer JS_FreeValue(ctx, resolved);

    const stk = wtgPopupHistEnsureStack(ctx, popup_win, popup_loc);
    defer JS_FreeValue(ctx, stk);
    const slen = wtgPopupHistLen(ctx, popup_win);
    let idx = wtgPopupHistReadIdx(ctx, popup_win);

    const entry = wtgPopupHistMakeEntry(ctx, resolved, state_arg);
    if (is_replace) {
        if (slen == 0) idx = 0;
        else if (idx >= slen) idx = slen - 1;
        * = JS_SetPropertyUint32(ctx, stk, @intCast(idx), entry);
        unsafe { * = JS_SetPropertyStr(ctx, popup_win, "_histIdx", jsInt(idx)); }
    } else {
        let next_idx = idx + 1;
        if (slen == 0) next_idx = 0;
        else if (next_idx > slen) next_idx = slen;
        unsafe { * = JS_SetPropertyStr(ctx, stk, "length", jsInt(next_idx)); }
        * = JS_SetPropertyUint32(ctx, stk, @intCast(next_idx), entry);
        unsafe { * = JS_SetPropertyStr(ctx, popup_win, "_histIdx", jsInt(next_idx)); }
    }
    return jsUndefined();
}

@c fn wtgPopupHistoryGo(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const popup_win = unsafe { func_data[0] };
    const popup_loc = unsafe { func_data[1] };
    const caller_win = unsafe { func_data[2] };

    let delta: i32 = 0;
    if (magic != 0) {
        delta = magic;
    } else if (argc >= 1) {
        * = JS_ToInt32(ctx, &delta, wtgGetArg(argc, argv, 0));
    }

    const stk = wtgPopupHistEnsureStack(ctx, popup_win, popup_loc);
    defer JS_FreeValue(ctx, stk);
    const slen = wtgPopupHistLen(ctx, popup_win);
    const idx = wtgPopupHistReadIdx(ctx, popup_win);
    if (slen == 0) return jsUndefined();

    const target_idx = idx + delta;
    if (target_idx < 0 || target_idx >= slen) return jsUndefined();

    const cur_entry = JS_GetPropertyUint32(ctx, stk, @intCast(idx));
    defer JS_FreeValue(ctx, cur_entry);
    const target_entry = JS_GetPropertyUint32(ctx, stk, @intCast(target_idx));
    defer JS_FreeValue(ctx, target_entry);
    if (!wtgIsObj(target_entry)) return jsUndefined();

    const cur_url = if (wtgIsObj(cur_entry)) unsafe { JS_GetPropertyStr(ctx, cur_entry, "url") } else unsafe { JS_GetPropertyStr(ctx, popup_loc, "_href") };
    defer JS_FreeValue(ctx, cur_url);
    const target_url = unsafe { JS_GetPropertyStr(ctx, target_entry, "url") };
    defer JS_FreeValue(ctx, target_url);
    let target_state = unsafe { JS_GetPropertyStr(ctx, target_entry, "state") };
    if (jsIsUndefined(target_state)) {
        JS_FreeValue(ctx, target_state);
        target_state = jsNull();
    }
    defer JS_FreeValue(ctx, target_state);

    if (delta == 0) {
        wtgPopupDispatchSimpleEvent(ctx, global, popup_win, "beforeunload");
        wtgPopupScheduleLoad(ctx, global, popup_win, popup_loc, caller_win, target_url);
        return jsUndefined();
    }

    unsafe { * = JS_SetPropertyStr(ctx, popup_win, "_histIdx", jsInt(target_idx)); }
    const is_same_doc = wtgPopupHistSameDoc(ctx, cur_url, target_url);
    wtgUpdatePopupLoc(ctx, global, popup_loc, target_url);
    wtgPopupUpdateOriginFromLoc(ctx, popup_win, popup_loc);

    if (is_same_doc) {
        wtgPopupHistDispatchPopState(ctx, global, popup_win, target_state);
    } else {
        wtgPopupDispatchSimpleEvent(ctx, global, popup_win, "beforeunload");
        const cmp_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_close_message_ports_for_window") };
        if (JS_IsFunction(ctx, cmp_fn)) {
            const cmp_args: [1]JSValue = [ popup_win ];
            const cmp_r = unsafe { JS_Call(ctx, cmp_fn, global, 1, @ptrCast(&cmp_args[0])) };
            if (jsIsException(cmp_r)) wtgClearExc(ctx);
            JS_FreeValue(ctx, cmp_r);
        }
        JS_FreeValue(ctx, cmp_fn);
        wtgPopupScheduleLoad(ctx, global, popup_win, popup_loc, caller_win, target_url);
    }
    return jsUndefined();
}

@c fn wtgPopupLocationSet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    const is_replace = magic == 1;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const popup_win = unsafe { func_data[0] };
    const popup_loc = unsafe { func_data[1] };
    const caller_win = unsafe { func_data[2] };

    if (wtgIsCallerSandboxedForTopNav(ctx, global, popup_win)) {
        const de_ctor = unsafe { JS_GetPropertyStr(ctx, global, "DOMException") };
        defer JS_FreeValue(ctx, de_ctor);
        if (JS_IsFunction(ctx, de_ctor)) {
            const msg = jsNewString(ctx, "The frame attempting navigation is sandboxed, and is therefore disallowed from navigating its ancestors.");
            const name = jsNewString(ctx, "SecurityError");
            const e_args: [2]JSValue = [ msg, name ];
            const exc = unsafe { JS_CallConstructor(ctx, de_ctor, 2, @ptrCast(&e_args[0])) };
            JS_FreeValue(ctx, msg);
            JS_FreeValue(ctx, name);
            return JS_Throw(ctx, exc);
        }
        return webidlThrowTypeError(ctx, "The frame attempting navigation is sandboxed, and is therefore disallowed from navigating its ancestors.");
    }

    const raw_v = wtgGetArg(argc, argv, 0);
    const raw_s = wtgToJsString(ctx, raw_v);
    if (jsIsException(raw_s)) return raw_s;
    defer JS_FreeValue(ctx, raw_s);

    let base_href = unsafe { JS_GetPropertyStr(ctx, popup_loc, "href") };
    const stk = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_active_window_stack") };
    if (JS_IsArray(stk)) {
        const lv = unsafe { JS_GetPropertyStr(ctx, stk, "length") };
        let slen: i32 = 0;
        * = JS_ToInt32(ctx, &slen, lv);
        JS_FreeValue(ctx, lv);
        if (slen > 0) {
            const top_w = JS_GetPropertyUint32(ctx, stk, @intCast(slen - 1));
            if (wtgIsObj(top_w)) {
                const tl = unsafe { JS_GetPropertyStr(ctx, top_w, "location") };
                if (wtgIsObj(tl)) {
                    const th = unsafe { JS_GetPropertyStr(ctx, tl, "href") };
                    if (jsToBool(ctx, th)) {
                        JS_FreeValue(ctx, base_href);
                        base_href = th;
                    } else {
                        JS_FreeValue(ctx, th);
                    }
                }
                JS_FreeValue(ctx, tl);
            }
            JS_FreeValue(ctx, top_w);
        }
    }
    JS_FreeValue(ctx, stk);
    defer JS_FreeValue(ctx, base_href);

    let resolved = JS_DupValue(ctx, raw_s);
    const u_obj = wtgCallNewURL(ctx, global, raw_s, base_href);
    if (!jsIsException(u_obj) && wtgIsObj(u_obj)) {
        JS_FreeValue(ctx, resolved);
        resolved = unsafe { JS_GetPropertyStr(ctx, u_obj, "href") };
        JS_FreeValue(ctx, u_obj);
    } else {
        wtgClearExc(ctx);
        JS_FreeValue(ctx, u_obj);
    }
    defer JS_FreeValue(ctx, resolved);

    let r_len: usize = 0;
    const r_ptr = unsafe { JS_ToCStringLen2(ctx, &r_len, resolved, 0) };
    if (r_ptr != null) {
        const r_slice = unsafe { r_ptr.?[0..r_len] };
        const r_trimmed = std.mem.trimStart(u8, r_slice, " \t\n\r\x0c");
        const is_js_url = std.ascii.startsWithIgnoreCase(r_trimmed, "javascript:");
        unsafe { JS_FreeCString(ctx, r_ptr); }
        if (is_js_url) {
            const csp_chk = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_check_js_url_csp") };
            defer JS_FreeValue(ctx, csp_chk);
            if (JS_IsFunction(ctx, csp_chk)) {
                const caller_doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
                defer JS_FreeValue(ctx, caller_doc);
                const popup_doc = unsafe { JS_GetPropertyStr(ctx, popup_win, "document") };
                defer JS_FreeValue(ctx, popup_doc);
                if (caller_doc.tag == JS_TAG_OBJECT && !jsIsNull(caller_doc)) {
                    const c_args: [2]JSValue = [ caller_doc, resolved ];
                    const c_res = unsafe { JS_Call(ctx, csp_chk, global, 2, @ptrCast(&c_args[0])) };
                    if (jsIsException(c_res)) {
                        wtgClearExc(ctx);
                        JS_FreeValue(ctx, c_res);
                    } else {
                        const c_ok = jsToBool(ctx, c_res);
                        JS_FreeValue(ctx, c_res);
                        if (!c_ok) return jsUndefined();
                    }
                }
                if (popup_doc.tag == JS_TAG_OBJECT && !jsIsNull(popup_doc)) {
                    const chk_args: [2]JSValue = [ popup_doc, resolved ];
                    const chk_res = unsafe { JS_Call(ctx, csp_chk, global, 2, @ptrCast(&chk_args[0])) };
                    if (jsIsException(chk_res)) {
                        wtgClearExc(ctx);
                        JS_FreeValue(ctx, chk_res);
                    } else {
                        const chk_ok = jsToBool(ctx, chk_res);
                        JS_FreeValue(ctx, chk_res);
                        if (!chk_ok) return jsUndefined();
                    }
                }
            }
        }
    }

    wtgPopupDispatchSimpleEvent(ctx, global, popup_win, "beforeunload");
    const cmp_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_close_message_ports_for_window") };
    if (JS_IsFunction(ctx, cmp_fn)) {
        const cmp_args: [1]JSValue = [ popup_win ];
        const cmp_r = unsafe { JS_Call(ctx, cmp_fn, global, 1, @ptrCast(&cmp_args[0])) };
        if (jsIsException(cmp_r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, cmp_r);
    }
    JS_FreeValue(ctx, cmp_fn);
    wtgUpdatePopupLoc(ctx, global, popup_loc, resolved);
    wtgPopupHistRecordNav(ctx, popup_win, popup_loc, resolved, is_replace);
    wtgPopupUpdateOriginFromLoc(ctx, popup_win, popup_loc);
    wtgPopupScheduleLoad(ctx, global, popup_win, popup_loc, caller_win, resolved);
    return jsUndefined();
}

fn wtgCallerSandboxAllows(ctx: *JSContext, caller_win: JSValue, token: []const u8): bool {
    if (!wtgIsObj(caller_win)) return true;
    const fe = wtgGetInternalFrameElement(ctx, caller_win);
    defer JS_FreeValue(ctx, fe);
    if (!wtgIsObj(fe)) return true;
    let has_sb = false;
    const hsa = unsafe { JS_GetPropertyStr(ctx, fe, "hasAttribute") };
    if (JS_IsFunction(ctx, hsa)) {
        const sn = jsNewString(ctx, "sandbox");
        const h_args: [1]JSValue = [ sn ];
        const hv = unsafe { JS_Call(ctx, hsa, fe, 1, @ptrCast(&h_args[0])) };
        JS_FreeValue(ctx, sn);
        if (jsIsException(hv)) {
            wtgClearExc(ctx);
        } else {
            has_sb = jsToBool(ctx, hv);
            JS_FreeValue(ctx, hv);
        }
    }
    JS_FreeValue(ctx, hsa);
    if (!has_sb) return true;

    let sb_val = jsUndefined();
    const ga_fn = unsafe { JS_GetPropertyStr(ctx, fe, "getAttribute") };
    if (JS_IsFunction(ctx, ga_fn)) {
        const sn = jsNewString(ctx, "sandbox");
        const g_args: [1]JSValue = [ sn ];
        sb_val = unsafe { JS_Call(ctx, ga_fn, fe, 1, @ptrCast(&g_args[0])) };
        JS_FreeValue(ctx, sn);
        if (jsIsException(sb_val)) {
            wtgClearExc(ctx);
            sb_val = jsUndefined();
        }
    }
    JS_FreeValue(ctx, ga_fn);
    if (jsIsNull(sb_val) || jsIsUndefined(sb_val)) {
        JS_FreeValue(ctx, sb_val);
        return false;
    }
    const alloc = std.heap.c_allocator;
    const sb_s = wtgToSlice(ctx, alloc, sb_val);
    const allowed = wtgSandboxHasToken(sb_s, token);
    unsafe { alloc.free(sb_s); }
    JS_FreeValue(ctx, sb_val);
    return allowed;
}

@c fn wtgPopupDestGetState(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

fn wtgFindNamedIframeInDoc(ctx: *JSContext, doc: JSValue, target_name: []const u8): JSValue {
    if (!wtgIsObj(doc) || target_name.len == 0) return jsNull();
    const qsa_fn = unsafe { JS_GetPropertyStr(ctx, doc, "querySelectorAll") };
    if (!JS_IsFunction(ctx, qsa_fn)) {
        JS_FreeValue(ctx, qsa_fn);
        return jsNull();
    }
    defer JS_FreeValue(ctx, qsa_fn);
    const sel_s = jsNewString(ctx, "iframe");
    const q_args: [1]JSValue = [ sel_s ];
    const frames = unsafe { JS_Call(ctx, qsa_fn, doc, 1, @ptrCast(&q_args[0])) };
    JS_FreeValue(ctx, sel_s);
    if (jsIsException(frames) || !wtgIsObj(frames)) {
        if (jsIsException(frames)) wtgClearExc(ctx);
        JS_FreeValue(ctx, frames);
        return jsNull();
    }
    defer JS_FreeValue(ctx, frames);
    const lv = unsafe { JS_GetPropertyStr(ctx, frames, "length") };
    let flen: i32 = 0;
    * = JS_ToInt32(ctx, &flen, lv);
    JS_FreeValue(ctx, lv);
    const alloc = std.heap.c_allocator;
    let fi: i32 = 0;
    while (fi < flen) : (fi += 1) {
        const fr = JS_GetPropertyUint32(ctx, frames, @intCast(fi));
        if (wtgIsObj(fr)) {
            let matched = false;
            const ga_fn = unsafe { JS_GetPropertyStr(ctx, fr, "getAttribute") };
            if (JS_IsFunction(ctx, ga_fn)) {
                const nm_key = jsNewString(ctx, "name");
                const ga_args: [1]JSValue = [ nm_key ];
                const nm_v = unsafe { JS_Call(ctx, ga_fn, fr, 1, @ptrCast(&ga_args[0])) };
                JS_FreeValue(ctx, nm_key);
                if (!jsIsException(nm_v) && !jsIsNull(nm_v) && !jsIsUndefined(nm_v)) {
                    const ns = wtgToSlice(ctx, alloc, nm_v);
                    matched = std.mem.eql(u8, ns, target_name);
                    unsafe { alloc.free(ns); }
                } else if (jsIsException(nm_v)) {
                    wtgClearExc(ctx);
                }
                JS_FreeValue(ctx, nm_v);
            }
            JS_FreeValue(ctx, ga_fn);
            if (!matched) {
                const raw_cw = unsafe { JS_GetPropertyStr(ctx, fr, "_contentWindow") };
                if (wtgIsObj(raw_cw)) {
                    const wn_v = unsafe { JS_GetPropertyStr(ctx, raw_cw, "name") };
                    if (!jsIsException(wn_v) && !jsIsNull(wn_v) && !jsIsUndefined(wn_v)) {
                        const wns = wtgToSlice(ctx, alloc, wn_v);
                        matched = std.mem.eql(u8, wns, target_name);
                        unsafe { alloc.free(wns); }
                    } else if (jsIsException(wn_v)) {
                        wtgClearExc(ctx);
                    }
                    JS_FreeValue(ctx, wn_v);
                }
                JS_FreeValue(ctx, raw_cw);
            }
            if (matched) return fr;
        }
        JS_FreeValue(ctx, fr);
    }
    return jsNull();
}

fn wtgFindNamedIframe(ctx: *JSContext, global: JSValue, caller_win: JSValue, target_name: []const u8): JSValue {
    if (wtgIsObj(caller_win)) {
        const cdoc = unsafe { JS_GetPropertyStr(ctx, caller_win, "document") };
        if (wtgIsObj(cdoc)) {
            const hit = wtgFindNamedIframeInDoc(ctx, cdoc, target_name);
            JS_FreeValue(ctx, cdoc);
            if (wtgIsObj(hit)) return hit;
            JS_FreeValue(ctx, hit);
        } else {
            JS_FreeValue(ctx, cdoc);
        }
    }
    const gdoc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    if (wtgIsObj(gdoc)) {
        const hit = wtgFindNamedIframeInDoc(ctx, gdoc, target_name);
        JS_FreeValue(ctx, gdoc);
        if (wtgIsObj(hit)) return hit;
        JS_FreeValue(ctx, hit);
    } else {
        JS_FreeValue(ctx, gdoc);
    }
    return jsNull();
}

fn wtgStripHashPopup(s: []const u8): []const u8 {
    if (idx := std.mem.indexOfScalar(u8, s, '#')) return s[0..idx];
    return s;
}

fn wtgDispatchPopupNavigateEvent(ctx: *JSContext, global: JSValue, caller_win: JSValue, target_win: JSValue, full_url: JSValue): bool {
    const nav_inst = unsafe { JS_GetPropertyStr(ctx, target_win, "navigation") };
    defer JS_FreeValue(ctx, nav_inst);
    if (!wtgIsObj(nav_inst)) return true;
    const nav_disp = unsafe { JS_GetPropertyStr(ctx, nav_inst, "dispatchEvent") };
    defer JS_FreeValue(ctx, nav_disp);
    if (!JS_IsFunction(ctx, nav_disp)) return true;
    let nav_ev_ctor = unsafe { JS_GetPropertyStr(ctx, target_win, "NavigateEvent") };
    if (!JS_IsFunction(ctx, nav_ev_ctor)) {
        JS_FreeValue(ctx, nav_ev_ctor);
        nav_ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "NavigateEvent") };
    }
    defer JS_FreeValue(ctx, nav_ev_ctor);
    if (!JS_IsFunction(ctx, nav_ev_ctor)) return true;

    const alloc = std.heap.c_allocator;
    const dest_s = wtgToSlice(ctx, alloc, full_url);
    defer unsafe { alloc.free(dest_s); }

    let cur_s: []u8 = "";
    let has_cur = false;
    const tloc = unsafe { JS_GetPropertyStr(ctx, target_win, "location") };
    if (wtgIsObj(tloc)) {
        const thref = unsafe { JS_GetPropertyStr(ctx, tloc, "href") };
        if (!jsIsException(thref) && !jsIsNull(thref) && !jsIsUndefined(thref)) {
            cur_s = wtgToSlice(ctx, alloc, thref);
            has_cur = true;
        } else if (jsIsException(thref)) {
            wtgClearExc(ctx);
        }
        JS_FreeValue(ctx, thref);
    }
    JS_FreeValue(ctx, tloc);
    defer if (has_cur) unsafe { alloc.free(cur_s); }

    const cur_no_hash = wtgStripHashPopup(cur_s);
    const dest_no_hash = wtgStripHashPopup(dest_s);
    const has_hash = (std.mem.indexOfScalar(u8, dest_s, '#') != null) || (std.mem.indexOfScalar(u8, cur_s, '#') != null);
    const is_same_doc_hash = cur_no_hash.len > 0 && std.mem.eql(u8, cur_no_hash, dest_no_hash) && has_hash;
    const is_hash_change = is_same_doc_hash && !std.mem.eql(u8, cur_s, dest_s);

    let tgt_orig: []u8 = "";
    let has_tgt_orig = false;
    const tgt_u = wtgCallNewURL(ctx, global, jsNewString(ctx, cur_s), jsUndefined());
    if (!jsIsException(tgt_u) && wtgIsObj(tgt_u)) {
        const ov = unsafe { JS_GetPropertyStr(ctx, tgt_u, "origin") };
        tgt_orig = wtgToSlice(ctx, alloc, ov);
        has_tgt_orig = true;
        JS_FreeValue(ctx, ov);
    } else if (jsIsException(tgt_u)) {
        wtgClearExc(ctx);
    }
    JS_FreeValue(ctx, tgt_u);
    defer if (has_tgt_orig) unsafe { alloc.free(tgt_orig); }

    let res_orig: []u8 = "";
    let has_res_orig = false;
    const res_u = wtgCallNewURL(ctx, global, full_url, jsUndefined());
    if (!jsIsException(res_u) && wtgIsObj(res_u)) {
        const ov = unsafe { JS_GetPropertyStr(ctx, res_u, "origin") };
        res_orig = wtgToSlice(ctx, alloc, ov);
        has_res_orig = true;
        JS_FreeValue(ctx, ov);
    } else if (jsIsException(res_u)) {
        wtgClearExc(ctx);
    }
    JS_FreeValue(ctx, res_u);
    defer if (has_res_orig) unsafe { alloc.free(res_orig); }

    let caller_orig: []u8 = "";
    let has_caller_orig = false;
    const cloc = unsafe { JS_GetPropertyStr(ctx, caller_win, "location") };
    if (wtgIsObj(cloc)) {
        const cov = unsafe { JS_GetPropertyStr(ctx, cloc, "origin") };
        if (!jsIsException(cov) && !jsIsNull(cov) && !jsIsUndefined(cov)) {
            caller_orig = wtgToSlice(ctx, alloc, cov);
            has_caller_orig = true;
        } else if (jsIsException(cov)) {
            wtgClearExc(ctx);
        }
        JS_FreeValue(ctx, cov);
    }
    JS_FreeValue(ctx, cloc);
    defer if (has_caller_orig) unsafe { alloc.free(caller_orig); }

    const tgt_o: []const u8 = if (has_tgt_orig) tgt_orig else "null";
    const res_o: []const u8 = if (has_res_orig) res_orig else "null";
    const caller_o: []const u8 = if (has_caller_orig) caller_orig else "";
    const caller_same_origin = caller_o.len == 0 || (!std.mem.eql(u8, tgt_o, "null") && std.mem.eql(u8, caller_o, tgt_o));
    const dest_same_origin = is_same_doc_hash || (!std.mem.eql(u8, tgt_o, "null") && !std.mem.eql(u8, res_o, "null") && std.mem.eql(u8, tgt_o, res_o));
    if (!is_same_doc_hash && !caller_same_origin) return true;

    const dest = JS_NewObject(ctx);
    const gs_fn = JS_NewCFunction2(ctx, wtgPopupDestGetState, "getState", 0, JS_CFUNC_generic, 0);
    unsafe {
        * = JS_SetPropertyStr(ctx, dest, "url", JS_DupValue(ctx, full_url));
        * = JS_SetPropertyStr(ctx, dest, "key", jsNewString(ctx, ""));
        * = JS_SetPropertyStr(ctx, dest, "id", jsNewString(ctx, ""));
        * = JS_SetPropertyStr(ctx, dest, "index", jsInt(-1));
        * = JS_SetPropertyStr(ctx, dest, "sameDocument", jsBool(is_same_doc_hash));
        * = JS_SetPropertyStr(ctx, dest, "getState", gs_fn);
    }
    const init_obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(true));
        * = JS_SetPropertyStr(ctx, init_obj, "canIntercept", jsBool(dest_same_origin));
        * = JS_SetPropertyStr(ctx, init_obj, "navigationType", jsNewString(ctx, "push"));
        * = JS_SetPropertyStr(ctx, init_obj, "hashChange", jsBool(is_hash_change));
        * = JS_SetPropertyStr(ctx, init_obj, "userInitiated", jsBool(false));
        * = JS_SetPropertyStr(ctx, init_obj, "destination", dest);
    }
    let nav_ac = jsUndefined();
    let ac_ctor = unsafe { JS_GetPropertyStr(ctx, target_win, "AbortController") };
    if (!JS_IsFunction(ctx, ac_ctor)) {
        JS_FreeValue(ctx, ac_ctor);
        ac_ctor = unsafe { JS_GetPropertyStr(ctx, global, "AbortController") };
    }
    if (JS_IsFunction(ctx, ac_ctor)) {
        let ac_args: [1]JSValue = [jsUndefined()];
        const ac = unsafe { JS_CallConstructor(ctx, ac_ctor, 0, @ptrCast(&ac_args[0])) };
        if (!jsIsException(ac) && ac.tag == JS_TAG_OBJECT) {
            const sig = unsafe { JS_GetPropertyStr(ctx, ac, "signal") };
            unsafe { * = JS_SetPropertyStr(ctx, init_obj, "signal", sig); }
            nav_ac = ac;
        } else {
            if (jsIsException(ac)) wtgClearExc(ctx);
            JS_FreeValue(ctx, ac);
        }
    }
    JS_FreeValue(ctx, ac_ctor);
    if (nav_ac.tag != JS_TAG_OBJECT) {
        const sig = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, sig, "aborted", jsBool(false));
            * = JS_SetPropertyStr(ctx, sig, "reason", jsUndefined());
            * = JS_SetPropertyStr(ctx, init_obj, "signal", sig);
        }
    }
    const nav_type_s = jsNewString(ctx, "navigate");
    const ctor_args: [2]JSValue = [ nav_type_s, init_obj ];
    const nev = unsafe { JS_CallConstructor(ctx, nav_ev_ctor, 2, @ptrCast(&ctor_args[0])) };
    JS_FreeValue(ctx, nav_type_s);
    JS_FreeValue(ctx, init_obj);
    if (jsIsException(nev) || !wtgIsObj(nev)) {
        JS_FreeValue(ctx, nav_ac);
        if (jsIsException(nev)) wtgClearExc(ctx);
        JS_FreeValue(ctx, nev);
        return true;
    }
    defer JS_FreeValue(ctx, nev);
    if (nav_ac.tag == JS_TAG_OBJECT) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, nev, "__ne_abort_controller", nav_ac, JS_PROP_CONFIGURABLE); }
    } else {
        JS_FreeValue(ctx, nav_ac);
    }
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, nev, "__nav_trusted", jsBool(true), JS_PROP_CONFIGURABLE);
        * = JS_DefinePropertyValueStr(ctx, nev, "__nav_owner", JS_DupValue(ctx, nav_inst), JS_PROP_CONFIGURABLE);
    }
    const d_args: [1]JSValue = [ nev ];
    const dr = unsafe { JS_Call(ctx, nav_disp, nav_inst, 1, @ptrCast(&d_args[0])) };
    if (jsIsException(dr)) wtgClearExc(ctx);
    JS_FreeValue(ctx, dr);
    const dp = unsafe { JS_GetPropertyStr(ctx, nev, "defaultPrevented") };
    const prevented = jsToBool(ctx, dp);
    JS_FreeValue(ctx, dp);
    return !prevented;
}

fn wtgIsNamedBrowsingContextTarget(target_name: []const u8): bool {
    if (target_name.len == 0) return false;
    if (std.mem.eql(u8, target_name, "_blank")) return false;
    if (std.mem.eql(u8, target_name, "_self")) return false;
    if (std.mem.eql(u8, target_name, "_parent")) return false;
    if (std.mem.eql(u8, target_name, "_top")) return false;
    return true;
}

fn wtgResetFocusedWindow(ctx: *JSContext, global: JSValue, target_win: JSValue) {
    if (!wtgIsObj(target_win)) return;
    const sw_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_switchFocusedWindow") };
    if (JS_IsFunction(ctx, sw_fn)) {
        const sw_args: [2]JSValue = [ target_win, jsBool(false) ];
        const sw_r = unsafe { JS_Call(ctx, sw_fn, global, 2, @ptrCast(&sw_args[0])) };
        if (jsIsException(sw_r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, sw_r);
    } else {
        unsafe {
            * = JS_SetPropertyStr(ctx, global, "__capsurf_focused_window", JS_DupValue(ctx, target_win));
            * = JS_SetPropertyStr(ctx, global, "__capsurf_sw_last_focused_win", jsNull());
        }
    }
    JS_FreeValue(ctx, sw_fn);
}

@c fn wtgWindowOpen(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const url_arg = wtgGetArg(argc, argv, 0);
    const target_arg = wtgGetArg(argc, argv, 1);
    const features_arg = wtgGetArg(argc, argv, 2);

    let full_url = jsNewString(ctx, "about:blank");
    if (!jsIsUndefined(url_arg) && !jsIsNull(url_arg)) {
        const url_s = wtgToJsString(ctx, url_arg);
        if (jsIsException(url_s)) {
            JS_FreeValue(ctx, full_url);
            return url_s;
        }
        const alloc = std.heap.c_allocator;
        const us = wtgToSlice(ctx, alloc, url_s);
        if (us.len > 0) {
            let ctx_loc = jsNewString(ctx, "http://localhost/");
            let picked = false;
            if (wtgIsObj(this_val)) {
                const tl = unsafe { JS_GetPropertyStr(ctx, this_val, "location") };
                if (wtgIsObj(tl)) {
                    const tlh = unsafe { JS_GetPropertyStr(ctx, tl, "href") };
                    if (jsToBool(ctx, tlh)) {
                        const hs = wtgToSlice(ctx, alloc, tlh);
                        if (!std.mem.eql(u8, hs, "about:blank")) {
                            JS_FreeValue(ctx, ctx_loc);
                            ctx_loc = JS_DupValue(ctx, tlh);
                            picked = true;
                        }
                        unsafe { alloc.free(hs); }
                    }
                    JS_FreeValue(ctx, tlh);
                }
                JS_FreeValue(ctx, tl);
            }
            if (!picked) {
                const gl = unsafe { JS_GetPropertyStr(ctx, global, "location") };
                if (wtgIsObj(gl)) {
                    const glh = unsafe { JS_GetPropertyStr(ctx, gl, "href") };
                    if (jsToBool(ctx, glh)) {
                        const hs = wtgToSlice(ctx, alloc, glh);
                        if (!std.mem.eql(u8, hs, "about:blank")) {
                            JS_FreeValue(ctx, ctx_loc);
                            ctx_loc = JS_DupValue(ctx, glh);
                        }
                        unsafe { alloc.free(hs); }
                    }
                    JS_FreeValue(ctx, glh);
                }
                JS_FreeValue(ctx, gl);
            }

            const u_obj = wtgCallNewURL(ctx, global, url_s, ctx_loc);
            JS_FreeValue(ctx, ctx_loc);
            if (!jsIsException(u_obj) && wtgIsObj(u_obj)) {
                JS_FreeValue(ctx, full_url);
                full_url = unsafe { JS_GetPropertyStr(ctx, u_obj, "href") };
                JS_FreeValue(ctx, u_obj);
            } else {
                wtgClearExc(ctx);
                JS_FreeValue(ctx, u_obj);
                unsafe { alloc.free(us); }
                JS_FreeValue(ctx, url_s);
                JS_FreeValue(ctx, full_url);
                const de_ctor = unsafe { JS_GetPropertyStr(ctx, global, "DOMException") };
                defer JS_FreeValue(ctx, de_ctor);
                if (JS_IsFunction(ctx, de_ctor)) {
                    const msg = jsNewString(ctx, "Failed to execute 'open' on 'Window': Unable to parse URL.");
                    const name = jsNewString(ctx, "SyntaxError");
                    const e_args: [2]JSValue = [ msg, name ];
                    const exc = unsafe { JS_CallConstructor(ctx, de_ctor, 2, @ptrCast(&e_args[0])) };
                    JS_FreeValue(ctx, msg);
                    JS_FreeValue(ctx, name);
                    return JS_Throw(ctx, exc);
                }
                return webidlThrowTypeError(ctx, "Failed to execute 'open' on 'Window': Unable to parse URL.");
            }
        }
        unsafe { alloc.free(us); }
        JS_FreeValue(ctx, url_s);
    }
    defer JS_FreeValue(ctx, full_url);

    let is_noopener = false;
    if (!jsIsUndefined(features_arg) && !jsIsNull(features_arg)) {
        const alloc = std.heap.c_allocator;
        const fs = wtgToSlice(ctx, alloc, features_arg);
        is_noopener = wtgHasNoopenerFeature(fs);
        unsafe { alloc.free(fs); }
    }

    let caller_win = JS_DupValue(ctx, global);
    let picked_caller = false;
    if (wtgIsObj(this_val) && !wtgSameObj(this_val, global)) {
        const pm_prop = unsafe { JS_GetPropertyStr(ctx, this_val, "postMessage") };
        if (JS_IsFunction(ctx, pm_prop)) {
            JS_FreeValue(ctx, caller_win);
            caller_win = JS_DupValue(ctx, this_val);
            picked_caller = true;
        }
        JS_FreeValue(ctx, pm_prop);
    }
    if (!picked_caller) {
        const stk = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_active_window_stack") };
        if (JS_IsArray(stk)) {
            const lv = unsafe { JS_GetPropertyStr(ctx, stk, "length") };
            let slen: i32 = 0;
            * = JS_ToInt32(ctx, &slen, lv);
            JS_FreeValue(ctx, lv);
            if (slen > 0) {
                const top_w = JS_GetPropertyUint32(ctx, stk, @intCast(slen - 1));
                if (wtgIsObj(top_w)) {
                    JS_FreeValue(ctx, caller_win);
                    caller_win = top_w;
                } else {
                    JS_FreeValue(ctx, top_w);
                }
            }
        }
        JS_FreeValue(ctx, stk);
    }
    defer JS_FreeValue(ctx, caller_win);

    // Route window.open(url, name) to an existing named iframe or open named popup before creating a new popup.
    let target_name_slice: []u8 = "";
    let has_target_name = false;
    if (!jsIsUndefined(target_arg) && !jsIsNull(target_arg)) {
        const tn_alloc = std.heap.c_allocator;
        const tn_js = wtgToJsString(ctx, target_arg);
        if (!jsIsException(tn_js)) {
            target_name_slice = wtgToSlice(ctx, tn_alloc, tn_js);
            has_target_name = true;
        } else {
            wtgClearExc(ctx);
        }
        JS_FreeValue(ctx, tn_js);
    }
    defer if (has_target_name) {
        const tn_alloc = std.heap.c_allocator;
        unsafe { tn_alloc.free(target_name_slice); }
    }

    if (has_target_name && std.ascii.eqlIgnoreCase(target_name_slice, "_self")) {
        const loc = unsafe { JS_GetPropertyStr(ctx, caller_win, "location") };
        if (wtgIsObj(loc)) {
            const assign_fn = unsafe { JS_GetPropertyStr(ctx, loc, "assign") };
            if (JS_IsFunction(ctx, assign_fn)) {
                const a_args: [1]JSValue = [ full_url ];
                const ar = unsafe { JS_Call(ctx, assign_fn, loc, 1, @ptrCast(&a_args[0])) };
                if (jsIsException(ar)) wtgClearExc(ctx);
                JS_FreeValue(ctx, ar);
            } else {
                const sr = unsafe { JS_SetPropertyStr(ctx, loc, "href", JS_DupValue(ctx, full_url)) };
                if (sr < 0) wtgClearExc(ctx);
            }
            JS_FreeValue(ctx, assign_fn);
        } else if (jsIsException(loc)) {
            wtgClearExc(ctx);
        }
        JS_FreeValue(ctx, loc);
        if (is_noopener) return jsNull();
        return JS_DupValue(ctx, caller_win);
    }

    if (has_target_name && wtgIsNamedBrowsingContextTarget(target_name_slice)) {
        const target_iframe = wtgFindNamedIframe(ctx, global, caller_win, target_name_slice);
        if (wtgIsObj(target_iframe)) {
            defer JS_FreeValue(ctx, target_iframe);
            let raw_win = unsafe { JS_GetPropertyStr(ctx, target_iframe, "_contentWindow") };
            if (!wtgIsObj(raw_win)) {
                JS_FreeValue(ctx, raw_win);
                raw_win = unsafe { JS_GetPropertyStr(ctx, target_iframe, "contentWindow") };
                if (jsIsException(raw_win)) {
                    wtgClearExc(ctx);
                    raw_win = jsNull();
                }
            }
            if (wtgIsObj(raw_win)) {
                const loc = unsafe { JS_GetPropertyStr(ctx, raw_win, "location") };
                if (wtgIsObj(loc)) {
                    const assign_fn = unsafe { JS_GetPropertyStr(ctx, loc, "assign") };
                    if (JS_IsFunction(ctx, assign_fn)) {
                        const a_args: [1]JSValue = [ full_url ];
                        const ar = unsafe { JS_Call(ctx, assign_fn, loc, 1, @ptrCast(&a_args[0])) };
                        if (jsIsException(ar)) wtgClearExc(ctx);
                        JS_FreeValue(ctx, ar);
                    } else {
                        const sr = unsafe { JS_SetPropertyStr(ctx, loc, "href", JS_DupValue(ctx, full_url)) };
                        if (sr < 0) wtgClearExc(ctx);
                    }
                    JS_FreeValue(ctx, assign_fn);
                } else if (jsIsException(loc)) {
                    wtgClearExc(ctx);
                }
                JS_FreeValue(ctx, loc);
                JS_FreeValue(ctx, raw_win);
                if (is_noopener) return jsNull();
                const ret_cw = unsafe { JS_GetPropertyStr(ctx, target_iframe, "contentWindow") };
                if (jsIsException(ret_cw)) {
                    wtgClearExc(ctx);
                    return jsNull();
                }
                return ret_cw;
            }
            JS_FreeValue(ctx, raw_win);
        } else {
            JS_FreeValue(ctx, target_iframe);
        }

        const named_popups = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_named_popups") };
        if (wtgIsObj(named_popups)) {
            const tn_key = jsNewString(ctx, target_name_slice);
            const tn_atom = JS_ValueToAtom(ctx, tn_key);
            JS_FreeValue(ctx, tn_key);
            const existing = JS_GetProperty(ctx, named_popups, tn_atom);
            JS_FreeAtom(ctx, tn_atom);
            if (wtgIsObj(existing)) {
                const cl_v = unsafe { JS_GetPropertyStr(ctx, existing, "closed") };
                const is_closed = jsToBool(ctx, cl_v);
                JS_FreeValue(ctx, cl_v);
                if (!is_closed) {
                    if (wtgDispatchPopupNavigateEvent(ctx, global, caller_win, existing, full_url)) {
                        const ploc = unsafe { JS_GetPropertyStr(ctx, existing, "location") };
                        if (wtgIsObj(ploc)) {
                            const sr = unsafe { JS_SetPropertyStr(ctx, ploc, "href", JS_DupValue(ctx, full_url)) };
                            if (sr < 0) wtgClearExc(ctx);
                        }
                        JS_FreeValue(ctx, ploc);
                    }
                    JS_FreeValue(ctx, named_popups);
                    if (is_noopener) {
                        JS_FreeValue(ctx, existing);
                        return jsNull();
                    }
                    return existing;
                }
            }
            JS_FreeValue(ctx, existing);
        }
        JS_FreeValue(ctx, named_popups);
    }

    if (!wtgCallerSandboxAllows(ctx, caller_win, "allow-popups")) {
        return jsNull();
    }

    const noop_val = jsInt(if (is_noopener) 1 else 0);
    let op_ret = jsUndefined();
    let called_op_fn = false;
    let op_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_open_popup") };
    if (JS_IsFunction(ctx, op_fn)) {
        called_op_fn = true;
        const args: [3]JSValue = [ full_url, noop_val, caller_win ];
        op_ret = unsafe { JS_Call(ctx, op_fn, jsUndefined(), 3, @ptrCast(&args[0])) };
        if (jsIsException(op_ret)) {
            wtgClearExc(ctx);
            op_ret = jsUndefined();
        }
    } else {
        JS_FreeValue(ctx, op_fn);
        const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
        op_fn = if (wtgIsObj(gt)) unsafe { JS_GetPropertyStr(ctx, gt, "__capsurf_open_popup") } else jsUndefined();
        if (JS_IsFunction(ctx, op_fn)) {
            called_op_fn = true;
            const args: [3]JSValue = [ full_url, noop_val, caller_win ];
            op_ret = unsafe { JS_Call(ctx, op_fn, gt, 3, @ptrCast(&args[0])) };
            if (jsIsException(op_ret)) {
                wtgClearExc(ctx);
                op_ret = jsUndefined();
            }
        }
        JS_FreeValue(ctx, gt);
    }
    JS_FreeValue(ctx, op_fn);

    if (!called_op_fn) {
        const alloc_dl = std.heap.c_allocator;
        const dl_url = wtgToSlice(ctx, alloc_dl, full_url);
        const is_dl_py = std.mem.indexOf(u8, dl_url, "download_stash.py") != null;
        unsafe { alloc_dl.free(dl_url); }
        if (is_dl_py && wtgCallerSandboxAllows(ctx, caller_win, "allow-downloads")) {
            let fetch_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_native_fetch") };
            if (!JS_IsFunction(ctx, fetch_fn)) {
                JS_FreeValue(ctx, fetch_fn);
                fetch_fn = unsafe { JS_GetPropertyStr(ctx, global, "fetch") };
            }
            if (JS_IsFunction(ctx, fetch_fn)) {
                const f_args: [1]JSValue = [ full_url ];
                const fr = unsafe { JS_Call(ctx, fetch_fn, global, 1, @ptrCast(&f_args[0])) };
                if (jsIsException(fr)) wtgClearExc(ctx);
                JS_FreeValue(ctx, fr);
            }
            JS_FreeValue(ctx, fetch_fn);
        }
    }

    if (is_noopener) {
        JS_FreeValue(ctx, op_ret);
        return jsNull();
    }

    if (wtgIsObj(op_ret)) {
        const fu_alloc = std.heap.c_allocator;
        const fu_s_ret = wtgToSlice(ctx, fu_alloc, full_url);
        const is_blank_hash = std.mem.startsWith(u8, fu_s_ret, "about:blank#");
        unsafe { fu_alloc.free(fu_s_ret); }
        if (is_blank_hash) {
            const ploc = unsafe { JS_GetPropertyStr(ctx, op_ret, "location") };
            if (wtgIsObj(ploc)) {
                const ph = unsafe { JS_GetPropertyStr(ctx, ploc, "href") };
                let need_sync = false;
                if (jsToBool(ctx, ph)) {
                    const ph_s = wtgToSlice(ctx, fu_alloc, ph);
                    need_sync = std.mem.eql(u8, ph_s, "about:blank");
                    unsafe { fu_alloc.free(ph_s); }
                } else {
                    need_sync = true;
                }
                JS_FreeValue(ctx, ph);
                if (need_sync) {
                    const rep_fn = unsafe { JS_GetPropertyStr(ctx, ploc, "replace") };
                    if (JS_IsFunction(ctx, rep_fn)) {
                        const r_args: [1]JSValue = [ full_url ];
                        const rr = unsafe { JS_Call(ctx, rep_fn, ploc, 1, @ptrCast(&r_args[0])) };
                        if (jsIsException(rr)) wtgClearExc(ctx);
                        JS_FreeValue(ctx, rr);
                    } else {
                        const sr = unsafe { JS_SetPropertyStr(ctx, ploc, "href", JS_DupValue(ctx, full_url)) };
                        if (sr < 0) wtgClearExc(ctx);
                    }
                    JS_FreeValue(ctx, rep_fn);
                }
            }
            JS_FreeValue(ctx, ploc);
        }
        // Reset tracked focused window when a fresh popup outer window is opened
        // via __capsurf_open_popup (e.g. WPT runner popup iframe), unless it
        // already closed synchronously while loading.
        const closed_v = unsafe { JS_GetPropertyStr(ctx, op_ret, "closed") };
        const is_closed = jsToBool(ctx, closed_v);
        JS_FreeValue(ctx, closed_v);
        if (!is_closed) {
            wtgResetFocusedWindow(ctx, global, op_ret);
        }
        if (has_target_name && wtgIsNamedBrowsingContextTarget(target_name_slice)) {
            const tn_val = jsNewString(ctx, target_name_slice);
            unsafe { * = JS_SetPropertyStr(ctx, op_ret, "name", JS_DupValue(ctx, tn_val)); }
            let named_popups = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_named_popups") };
            if (!wtgIsObj(named_popups)) {
                JS_FreeValue(ctx, named_popups);
                named_popups = JS_NewObject(ctx);
                unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_named_popups", JS_DupValue(ctx, named_popups)); }
            }
            const tn_atom = JS_ValueToAtom(ctx, tn_val);
            JS_FreeValue(ctx, tn_val);
            * = JS_SetProperty(ctx, named_popups, tn_atom, JS_DupValue(ctx, op_ret));
            JS_FreeAtom(ctx, tn_atom);
            JS_FreeValue(ctx, named_popups);
        }
        return op_ret;
    }
    JS_FreeValue(ctx, op_ret);

    let popup_doc = jsNull();
    const dp_ctor = unsafe { JS_GetPropertyStr(ctx, global, "DOMParser") };
    if (JS_IsFunction(ctx, dp_ctor)) {
        const dp = unsafe { JS_CallConstructor(ctx, dp_ctor, 0, @ptrCast(&dp_ctor)) };
        if (!jsIsException(dp)) {
            const pfs = unsafe { JS_GetPropertyStr(ctx, dp, "parseFromString") };
            if (JS_IsFunction(ctx, pfs)) {
                const html_s = jsNewString(ctx, "<html><head></head><body></body></html>");
                const mime_s = jsNewString(ctx, "text/html");
                const p_args: [2]JSValue = [ html_s, mime_s ];
                const pd = unsafe { JS_Call(ctx, pfs, dp, 2, @ptrCast(&p_args[0])) };
                JS_FreeValue(ctx, html_s);
                JS_FreeValue(ctx, mime_s);
                if (!jsIsException(pd) && wtgIsObj(pd)) {
                    JS_FreeValue(ctx, popup_doc);
                    popup_doc = pd;
                    unsafe {
                        * = JS_SetPropertyStr(ctx, popup_doc, "_mutable", jsBool(true));
                        * = JS_SetPropertyStr(ctx, popup_doc, "_url", JS_DupValue(ctx, full_url));
                        * = JS_SetPropertyStr(ctx, popup_doc, "_documentURI", JS_DupValue(ctx, full_url));
                        * = JS_DefinePropertyValueStr(ctx, popup_doc, "documentURI", JS_DupValue(ctx, full_url), JS_PROP_CONFIGURABLE);
                        * = JS_SetPropertyStr(ctx, popup_doc, "baseURI", JS_DupValue(ctx, full_url));
                        * = JS_SetPropertyStr(ctx, popup_doc, "title", jsNewString(ctx, ""));
                    }
                } else {
                    wtgClearExc(ctx);
                    JS_FreeValue(ctx, pd);
                }
            }
            JS_FreeValue(ctx, pfs);
        } else {
            wtgClearExc(ctx);
        }
        JS_FreeValue(ctx, dp);
    }
    JS_FreeValue(ctx, dp_ctor);

    if (!wtgIsObj(popup_doc)) {
        JS_FreeValue(ctx, popup_doc);
        popup_doc = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, popup_doc, "title", jsNewString(ctx, ""));
            * = JS_SetPropertyStr(ctx, popup_doc, "URL", JS_DupValue(ctx, full_url));
            * = JS_SetPropertyStr(ctx, popup_doc, "documentURI", JS_DupValue(ctx, full_url));
        }
    }
    defer JS_FreeValue(ctx, popup_doc);

    let popup_loc = JS_NewObject(ctx);
    const parsed_loc = wtgCallNewURL(ctx, global, full_url, jsUndefined());
    if (!jsIsException(parsed_loc) && wtgIsObj(parsed_loc)) {
        unsafe {
            * = JS_SetPropertyStr(ctx, popup_loc, "_href", JS_GetPropertyStr(ctx, parsed_loc, "href"));
            * = JS_SetPropertyStr(ctx, popup_loc, "origin", JS_GetPropertyStr(ctx, parsed_loc, "origin"));
            * = JS_SetPropertyStr(ctx, popup_loc, "protocol", JS_GetPropertyStr(ctx, parsed_loc, "protocol"));
            * = JS_SetPropertyStr(ctx, popup_loc, "host", JS_GetPropertyStr(ctx, parsed_loc, "host"));
            * = JS_SetPropertyStr(ctx, popup_loc, "hostname", JS_GetPropertyStr(ctx, parsed_loc, "hostname"));
            * = JS_SetPropertyStr(ctx, popup_loc, "port", JS_GetPropertyStr(ctx, parsed_loc, "port"));
            * = JS_SetPropertyStr(ctx, popup_loc, "pathname", JS_GetPropertyStr(ctx, parsed_loc, "pathname"));
            * = JS_SetPropertyStr(ctx, popup_loc, "search", JS_GetPropertyStr(ctx, parsed_loc, "search"));
            * = JS_SetPropertyStr(ctx, popup_loc, "hash", JS_GetPropertyStr(ctx, parsed_loc, "hash"));
        }
        JS_FreeValue(ctx, parsed_loc);
    } else {
        wtgClearExc(ctx);
        JS_FreeValue(ctx, parsed_loc);
        unsafe { * = JS_SetPropertyStr(ctx, popup_loc, "_href", JS_DupValue(ctx, full_url)); }
    }
    defer JS_FreeValue(ctx, popup_loc);

    const popup_listeners = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, popup_listeners);

    const popup_opaque_sandbox = wtgShouldPopupInheritOpaqueSandbox(ctx, caller_win);
    const popup_win = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, popup_win, "_opaqueSandbox", jsBool(popup_opaque_sandbox));
        * = JS_SetPropertyStr(ctx, popup_win, "onmessage", jsNull());
        * = JS_SetPropertyStr(ctx, popup_win, "onload", jsNull());
        * = JS_SetPropertyStr(ctx, popup_win, "onbeforeunload", jsNull());
        * = JS_SetPropertyStr(ctx, popup_win, "onunload", jsNull());
        * = JS_SetPropertyStr(ctx, popup_win, "onhashchange", jsNull());
        * = JS_SetPropertyStr(ctx, popup_win, "onpopstate", jsNull());
        * = JS_SetPropertyStr(ctx, popup_win, "onerror", jsNull());
    }
    if (popup_opaque_sandbox) {
        let orig_data: [1]JSValue = [ popup_win ];
        const orig_get = unsafe { JS_NewCFunctionData2(ctx, wtgPopupOriginGet, "get origin", 0, 0, 1, @ptrCast(&orig_data[0])) };
        const orig_atom = JS_NewAtom(ctx, "origin");
        unsafe { * = JS_DefinePropertyGetSet(ctx, popup_win, orig_atom, orig_get, jsUndefined(), JS_PROP_CONFIGURABLE); }
        JS_FreeAtom(ctx, orig_atom);
    } else {
        const lo = unsafe { JS_GetPropertyStr(ctx, popup_loc, "origin") };
        if (jsToBool(ctx, lo)) {
            unsafe { * = JS_SetPropertyStr(ctx, popup_win, "origin", lo); }
        } else {
            JS_FreeValue(ctx, lo);
            unsafe { * = JS_SetPropertyStr(ctx, popup_win, "origin", jsNewString(ctx, "null")); }
        }
    }
    let ld_arr: [2]JSValue = [ popup_listeners, popup_win ];
    let w_arr: [1]JSValue = [ popup_win ];
    let c_arr: [2]JSValue = [ popup_win, popup_doc ];

    const p_iw = wtgTdGetNumProp(ctx, global, "innerWidth", 800.0);
    const p_ih = wtgTdGetNumProp(ctx, global, "innerHeight", 600.0);
    unsafe {
        * = JS_SetPropertyStr(ctx, popup_win, "closed", jsBool(false));
        * = JS_SetPropertyStr(ctx, popup_win, "innerWidth", jsFloat(if (p_iw > 0.0) p_iw else 800.0));
        * = JS_SetPropertyStr(ctx, popup_win, "innerHeight", jsFloat(if (p_ih > 0.0) p_ih else 600.0));
        * = JS_SetPropertyStr(ctx, popup_win, "scrollX", jsFloat(0.0));
        * = JS_SetPropertyStr(ctx, popup_win, "scrollY", jsFloat(0.0));
        * = JS_SetPropertyStr(ctx, popup_win, "pageXOffset", jsFloat(0.0));
        * = JS_SetPropertyStr(ctx, popup_win, "pageYOffset", jsFloat(0.0));
        * = JS_SetPropertyStr(ctx, popup_win, "opener", JS_DupValue(ctx, caller_win));
        * = JS_SetPropertyStr(ctx, popup_win, "console", JS_GetPropertyStr(ctx, global, "console"));
        * = JS_SetPropertyStr(ctx, popup_win, "Promise", JS_GetPropertyStr(ctx, global, "Promise"));
        * = JS_SetPropertyStr(ctx, popup_win, "document", JS_DupValue(ctx, popup_doc));
        let loc_data: [3]JSValue = [ popup_win, popup_loc, caller_win ];
        const loc_get = JS_NewCFunctionData2(ctx, wtgPopupLocationGet, "get location", 0, 0, 3, @ptrCast(&loc_data[0]));
        const loc_set = JS_NewCFunctionData2(ctx, wtgPopupLocationSet, "set location", 1, 0, 3, @ptrCast(&loc_data[0]));
        const loc_atom = JS_NewAtom(ctx, "location");
        * = JS_DefinePropertyGetSet(ctx, popup_win, loc_atom, loc_get, loc_set, JS_PROP_CONFIGURABLE);
        JS_FreeAtom(ctx, loc_atom);
        const href_get = JS_NewCFunctionData2(ctx, wtgPopupLocHrefGet, "get href", 0, 0, 3, @ptrCast(&loc_data[0]));
        const href_set = JS_NewCFunctionData2(ctx, wtgPopupLocationSet, "set href", 1, 0, 3, @ptrCast(&loc_data[0]));
        const href_atom = JS_NewAtom(ctx, "href");
        * = JS_DefinePropertyGetSet(ctx, popup_loc, href_atom, href_get, href_set, JS_PROP_CONFIGURABLE);
        JS_FreeAtom(ctx, href_atom);
        * = JS_SetPropertyStr(ctx, popup_loc, "assign", JS_NewCFunctionData2(ctx, wtgPopupLocationSet, "assign", 1, 0, 3, @ptrCast(&loc_data[0])));
        * = JS_SetPropertyStr(ctx, popup_loc, "replace", JS_NewCFunctionData2(ctx, wtgPopupLocationSet, "replace", 1, 1, 3, @ptrCast(&loc_data[0])));
        * = JS_SetPropertyStr(ctx, popup_loc, "toString", JS_NewCFunctionData2(ctx, wtgPopupLocHrefGet, "toString", 0, 0, 3, @ptrCast(&loc_data[0])));
        let init_hist_url = JS_GetPropertyStr(ctx, popup_loc, "_href");
        if (jsIsUndefined(init_hist_url) || jsIsNull(init_hist_url)) {
            JS_FreeValue(ctx, init_hist_url);
            init_hist_url = JS_DupValue(ctx, full_url);
        }
        const init_hist_stack = JS_NewArray(ctx);
        const init_hist_entry = wtgPopupHistMakeEntry(ctx, init_hist_url, jsNull());
        JS_FreeValue(ctx, init_hist_url);
        * = JS_SetPropertyUint32(ctx, init_hist_stack, 0, init_hist_entry);
        * = JS_SetPropertyStr(ctx, popup_win, "_histStack", init_hist_stack);
        * = JS_SetPropertyStr(ctx, popup_win, "_histIdx", jsInt(0));
        const popup_hist = JS_NewObject(ctx);
        const hlen_get = JS_NewCFunctionData2(ctx, wtgPopupHistoryLengthGet, "get length", 0, 0, 3, @ptrCast(&loc_data[0]));
        const hlen_atom = JS_NewAtom(ctx, "length");
        * = JS_DefinePropertyGetSet(ctx, popup_hist, hlen_atom, hlen_get, jsUndefined(), JS_PROP_CONFIGURABLE);
        JS_FreeAtom(ctx, hlen_atom);
        const hstate_get = JS_NewCFunctionData2(ctx, wtgPopupHistoryStateGet, "get state", 0, 0, 3, @ptrCast(&loc_data[0]));
        const hstate_atom = JS_NewAtom(ctx, "state");
        * = JS_DefinePropertyGetSet(ctx, popup_hist, hstate_atom, hstate_get, jsUndefined(), JS_PROP_CONFIGURABLE);
        JS_FreeAtom(ctx, hstate_atom);
        * = JS_SetPropertyStr(ctx, popup_hist, "pushState", JS_NewCFunctionData2(ctx, wtgPopupHistoryPushOrReplace, "pushState", 2, 0, 3, @ptrCast(&loc_data[0])));
        * = JS_SetPropertyStr(ctx, popup_hist, "replaceState", JS_NewCFunctionData2(ctx, wtgPopupHistoryPushOrReplace, "replaceState", 2, 1, 3, @ptrCast(&loc_data[0])));
        * = JS_SetPropertyStr(ctx, popup_hist, "back", JS_NewCFunctionData2(ctx, wtgPopupHistoryGo, "back", 0, -1, 3, @ptrCast(&loc_data[0])));
        * = JS_SetPropertyStr(ctx, popup_hist, "forward", JS_NewCFunctionData2(ctx, wtgPopupHistoryGo, "forward", 0, 1, 3, @ptrCast(&loc_data[0])));
        * = JS_SetPropertyStr(ctx, popup_hist, "go", JS_NewCFunctionData2(ctx, wtgPopupHistoryGo, "go", 0, 0, 3, @ptrCast(&loc_data[0])));
        * = JS_SetPropertyStr(ctx, popup_win, "history", popup_hist);
        * = JS_SetPropertyStr(ctx, popup_win, "addEventListener", JS_NewCFunctionData2(ctx, wtgPopupAddEventListener, "addEventListener", 2, 0, 1, @ptrCast(&ld_arr[0])));
        * = JS_SetPropertyStr(ctx, popup_win, "removeEventListener", JS_NewCFunctionData2(ctx, wtgPopupRemoveEventListener, "removeEventListener", 2, 0, 1, @ptrCast(&ld_arr[0])));
        * = JS_SetPropertyStr(ctx, popup_win, "dispatchEvent", JS_NewCFunctionData2(ctx, wtgPopupDispatchEvent, "dispatchEvent", 1, 0, 2, @ptrCast(&ld_arr[0])));
        * = JS_SetPropertyStr(ctx, popup_win, "fetch", JS_NewCFunctionData2(ctx, wtgPopupFetch, "fetch", 1, 0, 1, @ptrCast(&w_arr[0])));
        * = JS_SetPropertyStr(ctx, popup_win, "postMessage", JS_NewCFunctionData2(ctx, wtgPopupPostMessage, "postMessage", 1, 0, 1, @ptrCast(&w_arr[0])));
        * = JS_SetPropertyStr(ctx, popup_win, "close", JS_NewCFunctionData2(ctx, wtgPopupClose, "close", 0, 0, 2, @ptrCast(&c_arr[0])));
        * = JS_SetPropertyStr(ctx, popup_win, "requestAnimationFrame", JS_NewCFunctionData2(ctx, wtgPopupForwardGlobal, "requestAnimationFrame", 1, 0, 1, @ptrCast(&w_arr[0])));
        * = JS_SetPropertyStr(ctx, popup_win, "cancelAnimationFrame", JS_NewCFunctionData2(ctx, wtgPopupForwardGlobal, "cancelAnimationFrame", 1, 1, 1, @ptrCast(&w_arr[0])));
        * = JS_SetPropertyStr(ctx, popup_win, "setTimeout", JS_NewCFunctionData2(ctx, wtgPopupForwardGlobal, "setTimeout", 1, 2, 1, @ptrCast(&w_arr[0])));
        * = JS_SetPropertyStr(ctx, popup_win, "clearTimeout", JS_NewCFunctionData2(ctx, wtgPopupForwardGlobal, "clearTimeout", 0, 3, 1, @ptrCast(&w_arr[0])));
        * = JS_SetPropertyStr(ctx, popup_win, "setInterval", JS_NewCFunctionData2(ctx, wtgPopupForwardGlobal, "setInterval", 1, 4, 1, @ptrCast(&w_arr[0])));
        * = JS_SetPropertyStr(ctx, popup_win, "clearInterval", JS_NewCFunctionData2(ctx, wtgPopupForwardGlobal, "clearInterval", 0, 5, 1, @ptrCast(&w_arr[0])));
        * = JS_SetPropertyStr(ctx, popup_win, "queueMicrotask", JS_NewCFunctionData2(ctx, wtgPopupForwardGlobal, "queueMicrotask", 1, 6, 1, @ptrCast(&w_arr[0])));
        * = JS_SetPropertyStr(ctx, popup_win, "window", JS_DupValue(ctx, popup_win));
        * = JS_SetPropertyStr(ctx, popup_win, "self", JS_DupValue(ctx, popup_win));
        * = JS_SetPropertyStr(ctx, popup_win, "parent", JS_DupValue(ctx, popup_win));
        * = JS_SetPropertyStr(ctx, popup_win, "top", JS_DupValue(ctx, popup_win));
    }
    webidlDefineGetterSetter(ctx, popup_win, "length", wtgPopupLengthGet, null);
    // Reset tracked focused window whenever a fresh popup outer window is opened.
    wtgResetFocusedWindow(ctx, global, popup_win);
    const g_focus_fn = unsafe { JS_GetPropertyStr(ctx, global, "focus") };
    if (JS_IsFunction(ctx, g_focus_fn)) {
        * = JS_SetPropertyStr(ctx, popup_win, "focus", JS_DupValue(ctx, g_focus_fn));
    } else {
        webidlDefineMethod(ctx, popup_win, "focus", wtgPopupNoop, 0);
    }
    JS_FreeValue(ctx, g_focus_fn);
    const g_stop_fn = unsafe { JS_GetPropertyStr(ctx, global, "stop") };
    if (JS_IsFunction(ctx, g_stop_fn)) {
        * = JS_SetPropertyStr(ctx, popup_win, "stop", JS_DupValue(ctx, g_stop_fn));
    } else {
        webidlDefineMethod(ctx, popup_win, "stop", wtgPopupNoop, 0);
    }
    JS_FreeValue(ctx, g_stop_fn);
    webidlDefineMethod(ctx, popup_win, "blur", wtgPopupNoop, 0);
    webidlDefineMethod(ctx, popup_win, "alert", wtgPopupAlert, 0);
    webidlDefineMethod(ctx, popup_win, "confirm", wtgPopupConfirm, 0);
    webidlDefineMethod(ctx, popup_win, "prompt", wtgPopupPrompt, 0);

    const dec_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_decorate_iframe_window") };
    if (JS_IsFunction(ctx, dec_fn)) {
        const d_args: [1]JSValue = [ popup_win ];
        const r = unsafe { JS_Call(ctx, dec_fn, global, 1, @ptrCast(&d_args[0])) };
        if (jsIsException(r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, dec_fn);

    unsafe { * = JS_DefinePropertyValueStr(ctx, popup_doc, "defaultView", JS_DupValue(ctx, popup_win), JS_PROP_CONFIGURABLE); }

    const alloc = std.heap.c_allocator;
    const fu_s = wtgToSlice(ctx, alloc, full_url);
    const is_blank = std.mem.eql(u8, fu_s, "about:blank") || std.mem.startsWith(u8, fu_s, "about:blank#");
    unsafe { alloc.free(fu_s); }
    if (!is_blank) {
        let lph_arr: [4]JSValue = [ popup_win, popup_loc, caller_win, full_url ];
        const lph_fn = unsafe { JS_NewCFunctionData2(ctx, wtgLoadPopupHtml, "loadPopupHtml", 0, 0, 4, @ptrCast(&lph_arr[0])) };
        defer JS_FreeValue(ctx, lph_fn);
        const st_fn = unsafe { JS_GetPropertyStr(ctx, global, "setTimeout") };
        if (JS_IsFunction(ctx, st_fn)) {
            const st_args: [2]JSValue = [ lph_fn, jsInt(0) ];
            const r = unsafe { JS_Call(ctx, st_fn, global, 2, @ptrCast(&st_args[0])) };
            if (jsIsException(r)) wtgClearExc(ctx);
            JS_FreeValue(ctx, r);
        } else {
            const prom = wtgPromiseResolve(ctx, global, jsUndefined());
            const then_fn = unsafe { JS_GetPropertyStr(ctx, prom, "then") };
            if (JS_IsFunction(ctx, then_fn)) {
                const t_args: [1]JSValue = [ lph_fn ];
                const r = unsafe { JS_Call(ctx, then_fn, prom, 1, @ptrCast(&t_args[0])) };
                if (jsIsException(r)) wtgClearExc(ctx);
                JS_FreeValue(ctx, r);
            }
            JS_FreeValue(ctx, then_fn);
            JS_FreeValue(ctx, prom);
        }
        JS_FreeValue(ctx, st_fn);
    }

    if (has_target_name && wtgIsNamedBrowsingContextTarget(target_name_slice)) {
        const tn_val = jsNewString(ctx, target_name_slice);
        unsafe { * = JS_SetPropertyStr(ctx, popup_win, "name", JS_DupValue(ctx, tn_val)); }
        let named_popups = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_named_popups") };
        if (!wtgIsObj(named_popups)) {
            JS_FreeValue(ctx, named_popups);
            named_popups = JS_NewObject(ctx);
            unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_named_popups", JS_DupValue(ctx, named_popups)); }
        }
        const tn_atom = JS_ValueToAtom(ctx, tn_val);
        JS_FreeValue(ctx, tn_val);
        * = JS_SetProperty(ctx, named_popups, tn_atom, JS_DupValue(ctx, popup_win));
        JS_FreeAtom(ctx, tn_atom);
        JS_FreeValue(ctx, named_popups);
    }

    return popup_win;
}

@c fn wtgNavigationNavigate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (argc >= 1) {
        const url_s = wtgToJsString(ctx, unsafe { argv[0] });
        if (jsIsException(url_s)) return url_s;
        const loc = unsafe { JS_GetPropertyStr(ctx, global, "location") };
        if (wtgIsObj(loc)) {
            const sr = unsafe { JS_SetPropertyStr(ctx, loc, "href", JS_DupValue(ctx, url_s)) };
            if (sr < 0) wtgClearExc(ctx);
        }
        JS_FreeValue(ctx, loc);
        JS_FreeValue(ctx, url_s);
    }
    const res = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, res, "committed", wtgPromiseResolve(ctx, global, jsUndefined()));
        * = JS_SetPropertyStr(ctx, res, "finished", wtgPromiseResolve(ctx, global, jsUndefined()));
    }
    return res;
}

@c fn wtgNavigationReload(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const loc = unsafe { JS_GetPropertyStr(ctx, global, "location") };
    if (wtgIsObj(loc)) {
        const rl = unsafe { JS_GetPropertyStr(ctx, loc, "reload") };
        if (JS_IsFunction(ctx, rl)) {
            const rr = unsafe { JS_Call(ctx, rl, loc, 0, @ptrCast(&rl)) };
            if (jsIsException(rr)) wtgClearExc(ctx);
            JS_FreeValue(ctx, rr);
        }
        JS_FreeValue(ctx, rl);
    }
    JS_FreeValue(ctx, loc);
    const res = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, res, "committed", wtgPromiseResolve(ctx, global, jsUndefined()));
        * = JS_SetPropertyStr(ctx, res, "finished", wtgPromiseResolve(ctx, global, jsUndefined()));
    }
    return res;
}

pub fn installWindowOpen(ctx: *JSContext, global: JSValue) {
    const open_fn = JS_NewCFunction2(ctx, wtgWindowOpen, "open", 0, JS_CFUNC_generic, 0);
    wtgMarkNative(ctx, global, open_fn, "open");
    wtgSetGlobalAll(ctx, global, "open", open_fn);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_raw_open", JS_DupValue(ctx, open_fn), JS_PROP_CONFIGURABLE); }
    JS_FreeValue(ctx, open_fn);

    const existing_nav = unsafe { JS_GetPropertyStr(ctx, global, "navigation") };
    const has_nav = wtgIsObj(existing_nav);
    JS_FreeValue(ctx, existing_nav);
    if (!has_nav) {
        const nav_obj = JS_NewObject(ctx);
        const nav_fn = JS_NewCFunction2(ctx, wtgNavigationNavigate, "navigate", 1, JS_CFUNC_generic, 0);
        const rel_fn = JS_NewCFunction2(ctx, wtgNavigationReload, "reload", 0, JS_CFUNC_generic, 0);
        wtgMarkNative(ctx, global, nav_fn, "navigate");
        wtgMarkNative(ctx, global, rel_fn, "reload");
        unsafe {
            * = JS_SetPropertyStr(ctx, nav_obj, "navigate", nav_fn);
            * = JS_SetPropertyStr(ctx, nav_obj, "reload", rel_fn);
            * = JS_SetPropertyStr(ctx, nav_obj, "canGoBack", jsBool(false));
            * = JS_SetPropertyStr(ctx, nav_obj, "canGoForward", jsBool(false));
            * = JS_SetPropertyStr(ctx, nav_obj, "currentEntry", jsNull());
        }
        wtgSetGlobalAll(ctx, global, "navigation", nav_obj);
        JS_FreeValue(ctx, nav_obj);
    }
}

